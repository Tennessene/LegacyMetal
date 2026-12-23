#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#include <dlfcn.h>
#include <dispatch/dispatch.h>
#include "../bridge/protocol.h"

#include "../bridge/frame.h"
#include <vector>
#include "../bridge/macdrv.h"

static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static bool completed(id<MTLCommandBuffer> cmd) {
    if (!cmd) return false;
    [cmd commit];
    [cmd waitUntilCompleted];
    if (cmd.error) NSLog(@"LegacyMetal %@", cmd.error);
    return cmd.status == MTLCommandBufferStatusCompleted;
}

static bool check() {
    device = MTLCreateSystemDefaultDevice();
    queue = [device newCommandQueue];
    if (!queue) return false;
    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                              width:8 height:8 mipmapped:NO];
    desc.storageMode = MTLStorageModeShared;
    desc.usage = MTLTextureUsageRenderTarget;
    auto texture = [device newTextureWithDescriptor:desc];
    if (!texture) return false;
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    auto color = pass.colorAttachments[0];
    color.texture = texture;
    color.loadAction = MTLLoadActionClear;
    color.storeAction = MTLStoreActionStore;
    color.clearColor = MTLClearColorMake(1,0,1,1);
    auto cmd = [queue commandBuffer];
    [[cmd renderCommandEncoderWithDescriptor:pass] endEncoding];
    if (!completed(cmd)) return false;
    uint32_t pixels[64] = {};
    [texture getBytes:pixels bytesPerRow:32 fromRegion:MTLRegionMake2D(0,0,8,8) mipmapLevel:0];
    for (auto c : pixels) if (c != 0xffff00ff) return false;
    fprintf(stderr, "Metal %s host=%s clear=%08x (64/64)\n", device.name.UTF8String,
#ifdef __x86_64__
            "x86_64",
#else
            "arm64",
#endif
            pixels[0]);
    return true;
}

static void sizeDrawable(unsigned width, unsigned height) {
    CGSize size = CGSizeMake(width,height);
    if (CGSizeEqualToSize(size,layer.drawableSize)) return;
    layer.drawableSize = size;
    // The Wine submitting thread need not run a Core Animation event loop.
    // Commit pending geometry before requesting the first drawable at this size.
    [CATransaction flush];
    placeView(size,layer);
}
// The view was just attached or had a pause, so macOS may not show the next picture.
static void resumeView(unsigned width, unsigned height, id<MTLTexture> (^last)(void)) {
#ifdef __x86_64__
    static double previous;
    double now = CACurrentMediaTime();
    bool paused = view && ((previous && now-previous > 0.5) || newView);
    previous = now;
    if (view && newView) sizeDrawable(width,height);
    newView = false;
    if (paused) primeView(layer,last ? last() : nil);
#else
    (void)width;
    (void)height;
    (void)last;
#endif
}

static bool present(Request *r) {
    unsigned w = r->width, h = r->height;
    if (!queue || !r->hwnd || !w || !h || w>4096 || h>4096) return false;
    if (!attachView(r->hwnd,device)) return false;
    resumeView(w,h,nil);
    sizeDrawable(w,h);
    auto drawable = [layer nextDrawable];
    if (!drawable || drawable.texture.width != w || drawable.texture.height != h) return false;
    // Stage 0 uses CPU expansion for exact integer texel selection.
    unsigned stride = (w+63)&~63u;
    auto buffer = [device newBufferWithLength:stride*h*4 options:MTLResourceStorageModeShared];
    if (!buffer) return false;
    auto dst = (uint32_t *)buffer.contents;
    for (unsigned y=0; y<h; y++)
        for (unsigned x=0; x<w; x++)
            dst[y*stride+x] = r->pixels[y*HEIGHT/h][x*WIDTH/w];
    auto cmd = [queue commandBuffer];
    auto blit = [cmd blitCommandEncoder];
    if (!blit) return false;
    [blit copyFromBuffer:buffer sourceOffset:0 sourceBytesPerRow:stride*4 sourceBytesPerImage:stride*h*4
              sourceSize:MTLSizeMake(w,h,1) toTexture:drawable.texture destinationSlice:0
        destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
    auto readback = [device newBufferWithLength:stride*h*4 options:MTLResourceStorageModeShared];
    if (!readback) { [blit endEncoding]; return false; }
    [blit copyFromTexture:drawable.texture sourceSlice:0 sourceLevel:0
             sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(w,h,1)
                 toBuffer:readback destinationOffset:0 destinationBytesPerRow:stride*4
            destinationBytesPerImage:stride*h*4];
    [blit endEncoding];
    auto shown = dispatch_semaphore_create(0);
    __block double timestamp = 0;
    [drawable addPresentedHandler:^(id<MTLDrawable> frame) {
        timestamp = frame.presentedTime;
        dispatch_semaphore_signal(shown);
    }];
    [cmd presentDrawable:drawable];
    if (!completed(cmd)) return false;
    long timeout = dispatch_semaphore_wait(shown, dispatch_time(DISPATCH_TIME_NOW, 2*NSEC_PER_SEC));
    if (timeout || timestamp <= 0) {
        fprintf(stderr, "No drawable presentation timestamp (%s, %ux%u)\n",
                timeout ? "callback timeout" : "nonpositive time",w,h);
        return false;
    }
    auto actual = (const uint32_t *)readback.contents;
    const uint32_t expected[] = {0xffff0000,0xff00ff00,0xff0000ff,0xffffff00};
    for (unsigned y=0; y<h; y++) {
        for (unsigned x=0; x<w; x++) {
            unsigned index = (x*160 >= 53*w) + 2*(y*120 >= 48*h);
            if (actual[y*stride+x] != expected[index]) {
                fprintf(stderr, "Mismatch at %u,%u\n", x,y);
                return false;
            }
        }
    }
    fprintf(stderr, "presented %.6f %ux%u exact=%u\n",timestamp,w,h,w*h);
    return true;
}

#include "frame.inc"
#include "gpu.inc"

static int handle(void *arg) {
    @autoreleasepool {
        if (arg && *(uint32_t *)arg == LM_FRAME_VERSION) {
            Frame *frame = (Frame *)arg;
            if (!valid_frame(frame)) return -5;
            std::lock_guard<std::mutex> hold(gate);
            if (frame->op==LM_PICTURE && !capturePicture(frame)) return -5;
            return keepForLater(frame) || submitFrame(frame) ? 0 : -5;
        }
        if (arg && *(uint32_t *)arg == LM_GPU_VERSION) {
            auto batch = (GpuBatch *)arg;
            if (!valid_batch(batch)) return -6;
            std::lock_guard<std::mutex> hold(gate);
            return runBatch(batch) ? 0 : -6;
        }
        Request *r = (Request *)arg;
        if (!r || r->version != LM_VERSION || r->size != sizeof(*r)) return -1;
        switch (r->op) {
        case LM_CHECK: if (view || !check()) return -2; break;
        case LM_PRESENT: if (!present(r)) return -3; break;
        case LM_CLOSE: closeView(); queue = nil; device = nil; break;
        default: return -4;
        }
        r->reply = ~r->nonce;
        return 0;
    }
}

extern "C" {
    int (*__wine_unix_call_funcs[])(void *) = {handle};
    int (*__wine_unix_call_wow64_funcs[])(void *) = {handle};
}

#ifdef LM_NATIVE
// Follow the PE protocol. Writes touch the frame and each full draw stamps it once.
struct Source {
    enum { W=13, H=7 };
    Frame header;
    uint8_t bytes[W*4*H+LM_PALETTE_BYTES+16];
    static uint32_t serial;
    Box picture{};
    explicit Source(uint32_t format) : header{}, bytes{} {
        unsigned pitch=row_pitch(format,W);
        header={LM_FRAME_VERSION,uint32_t(sizeof(Frame)+pitch*H+(format==LM_INDEX8 ? LM_PALETTE_BYTES : 0)),
                LM_BLIT,1,137,91,W,H,sizeof(Frame),pitch,1,format,{},{},{},0,0,0,0,{},0};
        for (unsigned i=0;i<header.size-sizeof(Frame);i++) bytes[i]=uint8_t(i*37+format);
    }
    void write(Box b,uint8_t value) {
        touch_box(&header,b);
        unsigned bpp=pixel_bytes(header.format);
        for (unsigned y=b.y;y<b.y+b.height;y++)
            memset(bytes+y*header.pitch+b.x*bpp,value,b.width*bpp);
    }
    bool draw(id<MTLTexture> target,uint32_t verify=1) {
        if (!header.stampLo) header.stampLo=++serial;
        header.op=LM_BLIT;
        header.dest=picture;
        header.verify=verify;
        return valid_frame(&header) && encodeFrame(&header,target,nil);
    }
};
uint32_t Source::serial=1000;
static_assert(offsetof(Source,bytes)==sizeof(Frame));

static int pictureTests(id<MTLTexture> target) {
    struct { uint32_t mw,mh,w,h; Box want; } cases[]={
        {640,480,1470,956,{97,0,1275,956}}, {320,200,1470,956,{97,0,1275,956}},
        {640,400,800,600,{0,0,800,600}},    {1280,800,1280,800,{0,0,1280,800}},
        {640,480,600,900,{0,225,600,450}},  {800,600,800,600,{0,0,800,600}},
        {1,4096,1,1,{0,0,1,1}},             {4096,1,1,4096,{0,2047,1,1}}};
    for (auto &c : cases) {
        Box b=picture_box(c.mw,c.mh,c.w,c.h);
        if (memcmp(&b,&c.want,sizeof b)) {
            fprintf(stderr,"FAIL picture %ux%u in %ux%u: %ux%u at %u,%u\n",c.mw,c.mh,c.w,c.h,b.width,b.height,b.x,b.y);
            return 41;
        }
    }
    for (uint32_t format=0;format<LM_FORMAT_COUNT;format++) {
        Source s(format);
        if (!s.draw(target)) return 42;
        // Bars must replace the previous full picture, on the sides and then above and below.
        for (Box b : {Box{8,0,121,91},Box{0,10,137,70},Box{31,17,40,33}}) {
            s.picture=b;
            s.write({4,2,3,2},uint8_t(b.x+90));
            if (!s.draw(target)) return 43;
        }
        // Reads rebuild the retained picture with its bars, also after the client shrinks.
        struct { Frame header; uint32_t pixel; } read={
            {LM_FRAME_VERSION,sizeof(read),LM_READ,1,137,91,1,1,sizeof(Frame),4,1,LM_XRGB32,{},{30,17,1,1},{},0,0,0,0,{},0},1};
        if (!valid_frame(&read.header) || !readPrimary(&read.header) || read.pixel!=0xff000000) return 44;
        if (!s.draw(target)) return 45;
        read.header.width=20;
        read.header.height=12;
        read.header.dest={19,11,1,1};
        if (!valid_frame(&read.header) || !readPrimary(&read.header) || read.pixel!=0xff000000) return 46;
        s.header.paced=2;
        if (valid_frame(&s.header)) return 48;
        s.header.paced=1;
        if (!s.draw(target)) return 49;
        s.picture={100,0,38,91};
        if (s.draw(target)) return 47; // One pixel outside the client
    }
    fprintf(stderr,"PASS picture shapes, black bars and retained reads\n");
    return 0;
}

static int boundedTests(id<MTLTexture> target) {
    for (uint32_t format=0;format<LM_FORMAT_COUNT;format++) {
        Source s(format), other(format);
        const unsigned bpp=pixel_bytes(format), row=s.W*bpp, full=row*s.H;
        // Metal copies whole words, so the expected run rounds outward.
        auto span=[&](unsigned x0,unsigned y0,unsigned x1,unsigned y1) {
            return std::min(full,((y1*row+(x1+1)*bpp+3)&~3u))-((y0*row+x0*bpp)&~3u);
        };
        #define EXPECT(e) do { if (!(e)) { fprintf(stderr,"FAIL bounded format=%u line=%d upload=%u\n",format,__LINE__,uploaded); return 40; } } while (0)
        EXPECT(s.draw(target) && uploaded==full);
        EXPECT(s.draw(target) && uploaded==0);
        s.write({5,3,1,1},91);
        EXPECT(s.draw(target) && uploaded==span(5,3,5,3));
        s.write({12,6,1,1},17); // The last pixel exercises the unaligned tail.
        EXPECT(s.draw(target) && uploaded==span(12,6,12,6));
        s.write({9,1,2,1},55);
        s.write({2,4,3,2},56);
        EXPECT(s.header.dirty.x==2 && s.header.dirty.y==1 && s.header.dirty.width==9 && s.header.dirty.height==5);
        EXPECT(s.draw(target) && uploaded==span(2,1,10,5));
        EXPECT(s.draw(target) && uploaded==0);
        if (format==LM_INDEX8) {
            s.bytes[s.header.pitch*s.H+5]^=99;
            EXPECT(s.draw(target) && uploaded==0);
        }
        // Rejected frames leave the edit pending.
        s.write({7,2,1,1},33);
        s.header.stampLo=++Source::serial;
        s.header.dirty.x=13;
        EXPECT(!valid_frame(&s.header));
        s.header.dirty.x=7;
        EXPECT(s.draw(target) && uploaded==span(7,2,7,2));
        // An abandoned version never reached the host. Its successor needs a full copy.
        s.write({1,1,1,1},34);
        s.header.stampLo=++Source::serial;
        s.write({8,5,1,1},35);
        EXPECT(s.draw(target) && uploaded==full);
        // Alternating storage, as in a flip chain.
        EXPECT(other.draw(target) && uploaded==full);
        s.write({3,3,1,1},36);
        EXPECT(s.draw(target) && uploaded==full);
        // A box cannot narrow an earlier write of unknown extent.
        touch_all(&s.header);
        s.write({3,3,1,1},37);
        EXPECT(s.draw(target) && uploaded==full);
        // A partial client draw ends reuse, and must see the edited upload first.
        s.write({0,0,1,1},38);
        EXPECT(s.draw(target,0) && uploaded==span(0,0,0,0));
        s.header.op=LM_PATCH;
        s.header.verify=0;
        s.header.source={1,1,2,2};
        s.header.dest={20,20,4,4};
        EXPECT(valid_frame(&s.header) && encodeFrame(&s.header,target,nil));
        s.write({4,4,1,1},39);
        EXPECT(s.draw(target) && uploaded==full);
        Frame reset{};
        reset.version=LM_FRAME_VERSION;
        reset.op=LM_RESET_PRIMARY;
        reset.hwnd=1;
        reset.size=sizeof reset;
        EXPECT(!handle(&reset));
        s.write({4,4,1,1},40);
        EXPECT(s.draw(target) && uploaded==full);
        // Most draws stay in flight. Every fifth one waits and checks all pixels.
        uint32_t seed=format+1;
        auto next=[&](uint32_t limit) { seed=seed*1664525+1013904223; return (seed>>16)%limit; };
        unsigned partial=0;
        for (unsigned step=0;step<200;step++) {
            for (unsigned n=next(3);n;n--) {
                uint32_t x=next(s.W),y=next(s.H);
                s.write({x,y,1+next(s.W-x),1+next(s.H-y)},uint8_t(next(256)));
            }
            if (next(17)==0) EXPECT(other.draw(target,0));
            EXPECT(s.draw(target,step%5==4));
            partial+=uploaded && uploaded<full;
        }
        EXPECT(partial>50);
        for (auto &slot : uploads) EXPECT(slot.finish());
        #undef EXPECT
    }
    fprintf(stderr,"PASS bounded uploads, fallbacks and in-flight edits in %u formats\n",unsigned(LM_FORMAT_COUNT));
    return 0;
}

static int skipTests() {
    Source s(LM_XRGB32);
    s.header.hwnd=1;
    auto send=[&](uint8_t value,uint32_t paced=0) {
        s.write({5,3,1,1},value);
        s.header.stampLo=++Source::serial;
        s.header.op=LM_BLIT;
        s.header.dest={};
        s.header.verify=0;
        s.header.paced=paced;
        return !handle(&s.header);
    };
    struct { Frame header; uint32_t pixel; } read={
        {LM_FRAME_VERSION,sizeof(read),LM_READ,1,137,91,1,1,sizeof(Frame),4,0,LM_XRGB32,{},{56,42,1,1},{},0,0,0,0,{},0},0};
    auto pixel=[&] { return handle(&read.header) ? 1 : read.pixel; };
    auto idle=[] { std::lock_guard<std::mutex> hold(gate); return waiting.empty(); };
    usleep(useconds_t(refreshInterval()*2e6));
    unsigned before=shownFrames;
    double start=CACurrentMediaTime();
    for (int i=0;i<300;i++) {
        if (!send(uint8_t(i))) return 50;
        usleep(300);
    }
    if (!send(0x5a)) return 51;
    usleep(useconds_t(refreshInterval()*4e6));
    double refreshes=(CACurrentMediaTime()-start)/refreshInterval();
    unsigned shown=shownFrames-before;
    fprintf(stderr,"direct writes=301 shown=%u refreshes=%.1f\n",shown,refreshes);
    // The timer must have shown the last write without another call from the game.
    if (!idle() || shown<3 || shown>refreshes+1) return 52;
    if (pixel()!=0xff5a5a5a) return 53;
    // A read, a partial draw and a reset each see the newest write at once.
    if (!send(1) || !send(2) || pixel()!=0xff020202) return 54;
    if (!send(3) || !send(4)) return 55;
    s.header.op=LM_PATCH;
    s.header.source={0,0,1,1};
    s.header.dest={0,0,2,2};
    if (handle(&s.header) || !idle() || pixel()!=0xff040404) return 56;
    // A flip replaces a delayed picture and is never delayed itself.
    if (!send(5) || !send(6)) return 57;
    before=shownFrames;
    if (!send(7,1) || !send(8,1) || shownFrames!=before+2 || !idle() || pixel()!=0xff080808) return 58;
    fprintf(stderr,"PASS newest direct write shown once per refresh\n");
    return 0;
}

int main() {
    Request r;
    init_request(&r);
    r.version = 99;
    if (handle(&r) != -1) return 1;
    r.version = LM_VERSION;
    if (handle(&r) || r.reply != ~r.nonce) return 2;
    @autoreleasepool {
        struct { Frame header; uint32_t pixels[6]; } test = {
            {LM_FRAME_VERSION,sizeof(test),LM_BLIT,1,137,91,3,2,sizeof(Frame),12,1,0,{},{},{},0,0,0,0,{},0},
            {0x123456,0xabcdef,0xff,0x102030,0xabcdef00,0}
        };
        auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                 width:137 height:91 mipmapped:NO];
        desc.usage = MTLTextureUsageRenderTarget;
        auto target = [device newTextureWithDescriptor:desc];
        if (!valid_frame(&test.header) || !createFrameLibrary() || !target ||
            !encodeFrame(&test.header,target,nil)) return 3;
        test.header.stampLo=1;
        if (!encodeFrame(&test.header,target,nil)) return 28;
        auto saved=cursor;
        if (!encodeFrame(&test.header,target,nil) || cursor!=saved) return 29;
        test.header.stampHi=1;
        if (!encodeFrame(&test.header,target,nil) || cursor==saved) return 30;
        test.header.op=LM_PATCH;
        test.header.source={1,0,2,2};
        test.header.dest={132,88,5,3};
        if (!valid_frame(&test.header) || !encodeFrame(&test.header,target,nil)) return 6;
        test.header.keys.flags=LM_SOURCE_KEY;
        test.header.keys.low=0x100000;
        test.header.keys.high=0xabcdef;
        test.header.dest={12,4,11,9};
        if (!valid_frame(&test.header) || !encodeFrame(&test.header,target,nil)) return 22;
        test.header.keys.high=0;
        if (valid_frame(&test.header)) return 23;
        test.header.keys={LM_DEST_KEY,0,0,0,0x123456};
        if (!valid_frame(&test.header) || !encodeFrame(&test.header,target,nil)) return 27;
        test.header.keys={};
        test.header.dest={132,88,5,3};
        test.header.dest.x=UINT32_MAX;
        if (valid_frame(&test.header)) return 7;
        test.header.dest.x=132;
        test.header.source.width=UINT32_MAX;
        if (valid_frame(&test.header)) return 8;
        test.header.source.width=2;
        test.header.op=LM_READ;
        if (valid_frame(&test.header)) return 9;
        test.header.dest={132,88,3,2};
        if (!valid_frame(&test.header) || !readPrimary(&test.header) ||
            test.pixels[0]!=0xffabcdef || test.pixels[5]!=0xffabcdef) return 10;
        Frame reset{};
        reset.version=LM_FRAME_VERSION;
        reset.op=LM_RESET_PRIMARY;
        reset.hwnd=test.header.hwnd;
        reset.size=sizeof reset+1;
        if (valid_frame(&reset)) return 31;
        reset.size=sizeof reset;
        auto activeQueue=queue;
        Frame suspend=reset;
        suspend.op=LM_SUSPEND_VIEW;
        suspend.size++;
        if (valid_frame(&suspend)) return 34;
        suspend.size--;
        auto retained=history;
        if (!retained || handle(&suspend) || queue!=activeQueue || history!=retained ||
            !readPrimary(&test.header) || test.pixels[0]!=0xffabcdef) return 35;
        struct { Frame header; Box boxes[2]; } parts = {reset,{{0,0,8,2},{0,2,3,6}}};
        parts.header.op=LM_SHAPE;
        parts.header.size=sizeof parts;
        parts.header.width=parts.header.height=8;
        parts.header.src_width=2;
        if (!valid_frame(&parts.header) || handle(&parts) || shape.size()!=2 || shape[1].height!=6) return 49;
        parts.boxes[1].x=6;
        if (valid_frame(&parts.header)) return 50;
        parts.header.src_width=0;
        parts.header.size=sizeof parts.header;
        if (handle(&parts) || !shape.empty()) return 51;
        fprintf(stderr,"PASS view suspension preserves retained pixels and queue\n");
        if (handle(&reset) || history || lastFull || !reference.empty() ||
            !queue || queue!=activeQueue || !readPrimary(&test.header)) return 32;
        for (auto pixel : test.pixels) if (pixel!=0xff000000) return 33;
        fprintf(stderr,"PASS primary reset clears pixels and retains queue\n");
        test.header.offset++;
        if (valid_frame(&test.header)) return 4;
        test.header.offset--;
        test.header.size--;
        if (valid_frame(&test.header)) return 5;

        struct { Frame header; uint8_t indices[8], palette[256][4]; } indexed = {
            {LM_FRAME_VERSION,sizeof(indexed),LM_BLIT,1,137,91,3,2,sizeof(Frame),4,1,LM_INDEX8,{},{},{},0,0,0,0,{},0},
            {0,1,255,239,2,0,1,239}, {{1,2,3,0},{50,60,70,0},{100,110,120,0}}
        };
        indexed.palette[255][0]=237;
        auto &f = indexed.header;
        f.stampLo=2;
        if (!valid_frame(&f) || !encodeFrame(&f,target,nil)) return 11;
        saved=cursor;
        if (!encodeFrame(&f,target,nil) || cursor!=saved) return 31;
        struct { Frame header; uint32_t pixel; } readback = {
            {LM_FRAME_VERSION,sizeof(readback),LM_READ,1,137,91,1,1,sizeof(Frame),4,1,
             LM_XRGB32,{},{0,0,1,1},{},0,0,0,0,{},0},0
        };
        if (!valid_frame(&readback.header) || !readPrimary(&readback.header) ||
            readback.pixel!=0xff010203) return 36;
        // A read followed by a resize must preserve the old client intersection.
        readback.header.width=138;
        readback.header.dest.x=137;
        if (!readPrimary(&readback.header) || readback.pixel!=0xff000000) return 37;
        readback.header.dest.x=136;
        if (!readPrimary(&readback.header) || readback.pixel!=0xffed0000) return 38;
        indexed.palette[1][0]=238;
        if (!encodeFrame(&f,target,nil) || cursor!=saved) return 32;
        fprintf(stderr,"PASS indexed upload reused after primary readback\n");
        f.op=LM_PATCH;
        f.source={1,0,2,2};
        f.dest={2,3,7,5};
        indexed.palette[1][2]=201;
        if (!valid_frame(&f) || !encodeFrame(&f,target,nil)) return 12;
        f.keys.flags=LM_SOURCE_KEY;
        f.keys.low=f.keys.high=1;
        f.dest={8,8,7,5};
        if (!valid_frame(&f) || !encodeFrame(&f,target,nil)) return 24;
        f.size--;
        if (valid_frame(&f)) return 13;
        f.size++;
        f.pitch=3;
        if (valid_frame(&f)) return 14;
        f.pitch=4;
        f.format=LM_FORMAT_COUNT;
        if (valid_frame(&f)) return 15;
        f.format=LM_INDEX8;
        f.op=LM_READ;
        f.dest={0,0,3,2};
        if (valid_frame(&f)) return 16;

        struct { Frame header; uint16_t pixels[8]; } rgb = {
            {LM_FRAME_VERSION,sizeof(rgb),LM_BLIT,1,137,91,3,2,sizeof(Frame),8,1,LM_RGB555,{},{},{},0,0,0,0,{},0},
            {0x8000,0x7c00,0xffff,0xdead,0x1234,0x07e0,0x001f,0xbeef}
        };
        auto &r16 = rgb.header;
        for (auto format : {LM_RGB555,LM_RGB565}) {
            r16.format=format;
            r16.keys={};
            r16.op=LM_BLIT;
            if (!valid_frame(&r16) || !encodeFrame(&r16,target,nil)) return 17;
            r16.op=LM_PATCH;
            r16.source={1,0,2,2};
            r16.dest={3,5,11,7};
            if (!valid_frame(&r16) || !encodeFrame(&r16,target,nil)) return 18;
            r16.keys.flags=LM_SOURCE_KEY;
            r16.keys.low=r16.keys.high=0x7c00;
            r16.dest={19,14,13,11};
            if (!valid_frame(&r16) || !encodeFrame(&r16,target,nil)) return 25;
            r16.pitch=6;
            r16.size-=4;
            if (valid_frame(&r16)) return 19;
            r16.pitch=8;
            r16.size+=4;
        }
        struct { Frame header; uint8_t pixels[32]; } bgr = {
            {LM_FRAME_VERSION,sizeof(bgr),LM_BLIT,1,137,91,3,2,sizeof(Frame),16,1,LM_BGR24,{},{},{},0,0,0,0,{},0},{}
        };
        for (unsigned i=0;i<sizeof bgr.pixels;i++) bgr.pixels[i]=i*7;
        auto &f24=bgr.header;
        if (!valid_frame(&f24) || !encodeFrame(&f24,target,nil)) return 20;
        f24.op=LM_PATCH;
        f24.source={1,0,2,2};
        f24.dest={3,4,11,7};
        if (!valid_frame(&f24) || !encodeFrame(&f24,target,nil)) return 21;
        f24.keys.flags=LM_SOURCE_KEY;
        f24.keys.low=f24.keys.high=0x231c15;
        f24.dest={17,3,11,7};
        if (!valid_frame(&f24) || !encodeFrame(&f24,target,nil)) return 26;
        if (int failed=boundedTests(target)) return failed;
        if (int failed=pictureTests(target)) return failed;
        if (int failed=skipTests()) return failed;
        if (int failed=gpuTest()) return failed;
    }
    r.op = LM_CLOSE;
    return handle(&r);
}
#endif
