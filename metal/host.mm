#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <dlfcn.h>
#include <dispatch/dispatch.h>
#include "../bridge/protocol.h"

// CrossOver 26.3 private macdrv ABI, x86_64. macdrv owns AppKit dispatch.
struct WindowData { void *hwnd, *window, *view, *client; };
struct Driver {
    void *init;
    WindowData *(*acquire)(void *);
    void (*release)(WindowData *);
    void *window, *device, *releaseDevice;
    void *(*attach)(void *, void *);
    void *(*layer)(void *);
    void (*detach)(void *);
};

static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static Driver *driver;
static void *view;
static CAMetalLayer *layer;
static uint32_t owner;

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

static void closeView() {
    layer = nil;
    if (view) driver->detach(view);
    view = nullptr;
    owner = 0;
}

static bool present(Request *r) {
    unsigned w = r->width, h = r->height;
    if (!queue || !r->hwnd || !w || !h || w>4096 || h>4096) return false;
    if (!view) {
        driver = (Driver *)dlsym(RTLD_DEFAULT, "macdrv_functions");
        if (!driver || !driver->attach || !driver->layer || !driver->detach) return false;
        auto data = driver->acquire((void *)(uintptr_t)r->hwnd);
        if (!data) return false;
        if (data->client) view = driver->attach(data->client, (__bridge void *)device);
        driver->release(data);
        if (!view) return false;
        layer = (__bridge CAMetalLayer *)driver->layer(view);
        if (!layer) { closeView(); return false; }
        owner = r->hwnd;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly = NO;
    }
    if (owner != r->hwnd) return false;
    layer.drawableSize = CGSizeMake(w,h);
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
    if (dispatch_semaphore_wait(shown, dispatch_time(DISPATCH_TIME_NOW, 2*NSEC_PER_SEC))
        || timestamp <= 0) {
        fprintf(stderr, "No drawable presentation timestamp\n");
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

static int handle(void *arg) {
    @autoreleasepool {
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
int main() {
    Request r;
    init_request(&r);
    r.version++;
    if (handle(&r) != -1) return 1;
    r.version--;
    if (handle(&r) || r.reply != ~r.nonce) return 2;
    r.op = LM_CLOSE;
    return handle(&r);
}
#endif
