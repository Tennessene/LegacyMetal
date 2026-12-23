#include <vector>
#include <algorithm>
#include <mutex>

// Stage 1. One window and one submitting thread per process for now.
static id<MTLLibrary> frameLibrary;
static id<MTLRenderPipelineState> pipelines[5][LM_FORMAT_COUNT]; // By color keys, and the last ones with a brightness curve
static struct { bool on; uint16_t ramp[3][256]; } curve; // Of a fullscreen program. Retained pictures do not have it.
struct Upload {
    id<MTLBuffer> buffer;
    id<MTLCommandBuffer> last;
    bool finish() {
        if (!last) return true;
        [last waitUntilCompleted];
        bool ok = last.status == MTLCommandBufferStatusCompleted;
        if (!ok) NSLog(@"LegacyMetal %@",last.error);
        last = nil;
        return ok;
    }
};
static Upload uploads[3];
// Pictures that Direct3D drew. The graphics card copies them here, in the layout of an upload, and nobody waits.
// A frame with one of them has this bit and its number in place of the offset.
static Upload pictures[3];
enum : uint32_t { CAPTURED=1u<<31 };
static unsigned uploaded; // Pixel bytes copied by the latest draw
static unsigned cursor;

static bool createFrameLibrary() {
    NSString *source = @R"msl(
        #include <metal_stdlib>
        using namespace metal;
        vertex float4 fullscreen(uint i [[vertex_id]]) {
            return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1);
        }
        constant bool keyed [[function_constant(0)]];
        constant bool destKeyed [[function_constant(1)]];
        constant bool curved [[function_constant(2)]];
        float4 bend(float3 c, constant ushort *ramp) {
            if (!curved) return float4(c,1);
            uint3 i = uint3(round(c*255.0f));
            return float4(float3(ramp[i.r],ramp[256+i.g],ramp[512+i.b])/65535.0f,1);
        }
        void test_key(uint value, constant uint4 *params, float4 prior) {
            if (destKeyed) {
                uint3 rgb = uint3(round(prior.rgb*255.0f));
                uint dest = (rgb.r<<16) | (rgb.g<<8) | rgb.b;
                if (dest<params[2].z || dest>params[2].w) discard_fragment();
            }
            if (keyed && value>=params[2].x && value<=params[2].y) discard_fragment();
        }
        uint source_index(float4 p, constant uint4 *params) {
            uint4 size = params[0], box = params[1];
            uint2 xy = box.z ? ((uint2(p.xy) - box.xy) * box.zw) >> 16
                             : (uint2(p.xy) - box.xy) * size.zw / size.xy;
            return xy.y * size.z + xy.x;
        }
        fragment float4 indexedStretch(float4 p [[position]], float4 prior [[color(0),function_constant(destKeyed)]],
                                device const uchar *indices [[buffer(0)]],
                                       constant uint4 *params [[buffer(1)]], constant uchar4 *palette [[buffer(2)]],
                                constant ushort *ramp [[buffer(3),function_constant(curved)]]) {
            uchar i = indices[source_index(p,params)];
            test_key(i,params,destKeyed ? prior : float4(0));
            return bend(float3(palette[i].rgb)/255.0f,ramp);
        }
        fragment float4 bgr24(float4 p [[position]], float4 prior [[color(0),function_constant(destKeyed)]],
                                device const uchar *src [[buffer(0)]],
                              constant uint4 *params [[buffer(1)]], constant ushort *ramp [[buffer(3),function_constant(curved)]]) {
            uint i = 3 * source_index(p,params);
            test_key(uint(src[i]) | uint(src[i+1])<<8 | uint(src[i+2])<<16,params,destKeyed ? prior : float4(0));
            return bend(float3(src[i+2],src[i+1],src[i]) / 255.0f,ramp);
        }
        fragment float4 rgb555(float4 p [[position]], float4 prior [[color(0),function_constant(destKeyed)]],
                                device const ushort *src [[buffer(0)]],
                               constant uint4 *params [[buffer(1)]], constant ushort *ramp [[buffer(3),function_constant(curved)]]) {
            uint c = src[source_index(p,params)];
            test_key(c & 0xffffffu,params,destKeyed ? prior : float4(0));
            return bend(float3((c >> 10) & 31, (c >> 5) & 31, c & 31) / 31.0f,ramp);
        }
        fragment float4 rgb565(float4 p [[position]], float4 prior [[color(0),function_constant(destKeyed)]],
                                device const ushort *src [[buffer(0)]],
                               constant uint4 *params [[buffer(1)]], constant ushort *ramp [[buffer(3),function_constant(curved)]]) {
            uint c = src[source_index(p,params)];
            test_key(c & 0xffffffu,params,destKeyed ? prior : float4(0));
            return bend(float3(c >> 11, (c >> 5) & 63, c & 31) / float3(31,63,31),ramp);
        }
        fragment float4 stretch(float4 p [[position]], float4 prior [[color(0),function_constant(destKeyed)]],
                                device const uint *src [[buffer(0)]],
                                constant uint4 *params [[buffer(1)]], constant ushort *ramp [[buffer(3),function_constant(curved)]]) {
            uint c = src[source_index(p,params)];
            test_key(c & 0xffffffu,params,destKeyed ? prior : float4(0));
            return bend(float3((c >> 16) & 255, (c >> 8) & 255, c & 255) / 255.0f,ramp);
        }
    )msl";
    NSError *error = nil;
    frameLibrary = [device newLibraryWithSource:source options:nil error:&error];
    if (!frameLibrary) NSLog(@"LegacyMetal %@",error);
    return frameLibrary != nil;
}

// Only create pipelines for formats the application actually presents.
static id<MTLRenderPipelineState> pipelineFor(uint32_t format,uint32_t flags,bool curved) {
    bool keyed=flags & LM_SOURCE_KEY, destKeyed=flags & LM_DEST_KEY;
    if (curved) flags = 4; // Whole pictures have no keys
    if (pipelines[flags][format]) return pipelines[flags][format];
    static NSString *const names[] = {@"stretch",@"indexedStretch",@"rgb555",@"rgb565",@"bgr24"};
    static_assert(sizeof(names)/sizeof(names[0])==LM_FORMAT_COUNT);
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [frameLibrary newFunctionWithName:@"fullscreen"];
    NSError *error = nil;
    auto values = [MTLFunctionConstantValues new];
    [values setConstantValue:&keyed type:MTLDataTypeBool atIndex:0];
    [values setConstantValue:&destKeyed type:MTLDataTypeBool atIndex:1];
    [values setConstantValue:&curved type:MTLDataTypeBool atIndex:2];
    desc.fragmentFunction = [frameLibrary newFunctionWithName:names[format] constantValues:values error:&error];
    if (!desc.fragmentFunction) { NSLog(@"LegacyMetal %@",error); return nil; }
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pipelines[flags][format] = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!pipelines[flags][format]) NSLog(@"LegacyMetal %@",error);
    return pipelines[flags][format];
}

// A full draw keeps its last upload slot until another draw replaces it.
// Only partial updates and explicit reads need a persistent client texture.
static id<MTLTexture> history;
static Upload *lastFull;
static Frame lastLayout;
static uint8_t lastPalette[LM_PALETTE_BYTES];
static std::vector<uint32_t> reference;
static unsigned refWidth, refHeight;

static bool letterboxed(const Frame &f) {
    return f.op==LM_BLIT && f.dest.width && (f.dest.width!=f.width || f.dest.height!=f.height);
}
static Box targetBox(const Frame &f) {
    return f.op==LM_PATCH || letterboxed(f) ? f.dest : Box{0,0,f.width,f.height};
}

static bool draw(id<MTLCommandBuffer> cmd, id<MTLTexture> target, id<MTLBuffer> buffer,
                 const Frame &f, const uint8_t *palette, MTLLoadAction load, bool curved=false) {
    auto pipeline = pipelineFor(f.format,f.keys.flags,curved);
    if (!pipeline) return false;
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    auto color = pass.colorAttachments[0];
    color.texture = target;
    color.loadAction = load;
    color.clearColor = MTLClearColorMake(0,0,0,1);
    color.storeAction = MTLStoreActionStore;
    auto encoder = [cmd renderCommandEncoderWithDescriptor:pass];
    if (!encoder) return false;
    bool patch = f.op==LM_PATCH;
    Box box = targetBox(f);
    // A retained frame can be redrawn into a smaller client after a resize.
    if (box.x>=target.width || box.y>=target.height) { [encoder endEncoding]; return true; }
    uint32_t sizes[] = {box.width,box.height,f.src_width,f.src_height,
                        box.x,box.y,patch ? (f.source.width<<16)/box.width : 0,
                        patch ? (f.source.height<<16)/box.height : 0,
                        f.keys.low,f.keys.high,f.keys.destLow,f.keys.destHigh};
    bool indexed = f.format==LM_INDEX8;
    [encoder setRenderPipelineState:pipeline];
    [encoder setScissorRect:MTLScissorRect{box.x,box.y,
        std::min<NSUInteger>(box.width,target.width-box.x),std::min<NSUInteger>(box.height,target.height-box.y)}];
    [encoder setFragmentBuffer:buffer offset:0 atIndex:0];
    // Metal copies inline bytes at encode time. Palette updates never overwrite in-flight indices.
    if (indexed) [encoder setFragmentBytes:palette length:LM_PALETTE_BYTES atIndex:2];
    [encoder setFragmentBytes:sizes length:sizeof sizes atIndex:1];
    if (curved) [encoder setFragmentBytes:curve.ramp length:sizeof curve.ramp atIndex:3];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
    return true;
}

static bool transfer(id<MTLCommandBuffer> cmd,id<MTLTexture> src,id<MTLTexture> dst) {
    auto blit = [cmd blitCommandEncoder];
    if (!blit) return false;
    auto extent = MTLSizeMake(std::min(src.width,dst.width),std::min(src.height,dst.height),1);
    [blit copyFromTexture:src sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
               sourceSize:extent toTexture:dst destinationSlice:0 destinationLevel:0
        destinationOrigin:MTLOriginMake(0,0,0)];
    [blit endEncoding];
    return true;
}

static id<MTLTexture> materialize(id<MTLCommandBuffer> cmd,const Frame &f) {
    if (history && history.width==f.width && history.height==f.height) return history;
    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                      width:f.width height:f.height mipmapped:NO];
    desc.storageMode = MTLStorageModePrivate;
    desc.usage = MTLTextureUsageRenderTarget;
    auto texture = [device newTextureWithDescriptor:desc];
    if (!texture) return nil;
    // After readback, resize the retained client pixels instead of stretching
    // the original upload again at the new dimensions.
    if (!history && lastFull) {
        if (!draw(cmd,texture,lastFull->buffer,lastLayout,lastPalette,MTLLoadActionClear)) return nil;
    } else {
        auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
        auto color = pass.colorAttachments[0];
        color.texture = texture;
        color.loadAction = MTLLoadActionClear;
        color.clearColor = MTLClearColorMake(0,0,0,1);
        color.storeAction = MTLStoreActionStore;
        auto clear = [cmd renderCommandEncoderWithDescriptor:pass];
        if (!clear) return nil;
        [clear endEncoding];
        if (history && !transfer(cmd,history,texture)) return nil;
    }
    return texture;
}

// The retained picture as a texture, without changing what is retained.
[[maybe_unused]] static id<MTLTexture> lastPicture(const Frame &f) {
    if (!history && !lastFull) return nil;
    auto cmd = [queue commandBuffer];
    auto texture = materialize(cmd,f);
    return texture && completed(cmd) ? texture : nil;
}

static void remember(id<MTLTexture> texture,id<MTLCommandBuffer> cmd) {
    // Materialization consumes the saved upload again. Protect it through this submission.
    if (lastFull) lastFull->last = cmd;
    lastFull = nullptr;
    history = texture;
}

static bool readPrimary(Frame *f) {
    auto cmd = [queue commandBuffer];
    auto texture = materialize(cmd,*f);
    if (!texture) return false;
    unsigned stride = (f->pitch+255)&~255u;
    auto result = [device newBufferWithLength:stride*f->dest.height options:MTLResourceStorageModeShared];
    if (!result) return false;
    auto blit = [cmd blitCommandEncoder];
    if (!blit) return false;
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0
             sourceOrigin:MTLOriginMake(f->dest.x,f->dest.y,0)
               sourceSize:MTLSizeMake(f->dest.width,f->dest.height,1) toBuffer:result
        destinationOffset:0 destinationBytesPerRow:stride destinationBytesPerImage:stride*f->dest.height];
    [blit endEncoding];
    if (!completed(cmd)) return false;
    // The synchronous read finished without modifying the source upload.
    // Preserve it for a matching full draw, including a palette-only change.
    history = texture;
    for (unsigned y=0;y<f->dest.height;++y)
        memcpy((uint8_t *)f+f->offset+y*f->pitch,(uint8_t *)result.contents+y*stride,f->pitch);
    return true;
}

// Copy bytes [first,last) of the source as if its rows had no padding.
static void packRows(uint8_t *out,const uint8_t *pixels,unsigned pitch,unsigned rowBytes,
                     unsigned first,unsigned last) {
    if (rowBytes==pitch) { memcpy(out,pixels+first,last-first); return; }
    while (first<last) {
        unsigned x=first%rowBytes, count=std::min(rowBytes-x,last-first);
        memcpy(out,pixels+first/rowBytes*pitch+x,count);
        out+=count;
        first+=count;
    }
}

static bool encodeFrame(Frame *f, id<MTLTexture> target, id<CAMetalDrawable> drawable) {
    const bool patch = f->op==LM_PATCH;
    Box src = patch ? f->source : Box{0,0,f->src_width,f->src_height};
    const bool indexed = f->format==LM_INDEX8;
    unsigned bpp = pixel_bytes(f->format), pitch = f->pitch;
    Upload *captured = f->offset&CAPTURED ? &pictures[f->offset&~CAPTURED] : nullptr;
    auto pixels = captured ? nullptr : (const uint8_t *)f + f->offset + src.y*pitch + src.x*bpp;
    auto palette = indexed ? (const uint8_t *)f + f->size - LM_PALETTE_BYTES : nullptr;
    unsigned rowBytes = src.width*bpp, length = rowBytes*src.height;
    // An immutable upload can be read repeatedly on the same queue. Only writers wait.
    bool sameLayout = !patch && lastFull && f->format==lastLayout.format &&
                      f->src_width==lastLayout.src_width && f->src_height==lastLayout.src_height;
    auto retained = [&](uint32_t lo,uint32_t hi) {
        return sameLayout && (lo || hi) && lo==lastLayout.stampLo && hi==lastLayout.stampHi;
    };
    bool reuse = captured || retained(f->stampLo,f->stampHi);
    unsigned first = 0, last = length;
    if (!reuse && retained(f->baseLo,f->baseHi)) {
        // One contiguous run keeps the update to a single copy command. Metal
        // requires four-byte copies on macOS, so round outward. The extra bytes
        // are current source pixels too.
        const Box &d = f->dirty;
        first = (d.y*rowBytes+d.x*bpp) & ~3u;
        last = std::min(length,((d.y+d.height-1)*rowBytes+(d.x+d.width)*bpp+3) & ~3u);
    }
    bool bounded = last-first<length;
    // Bounded updates leave the retained upload in place while the cursor moves on.
    if (!reuse && lastFull==&uploads[cursor]) cursor = (cursor+1)%3;
    auto &fresh = uploads[cursor];
    auto &slot = captured ? *captured : reuse || bounded ? *lastFull : fresh;
    if (!reuse) {
        unsigned bytes = (last-first+3) & ~3u;
        if (!fresh.finish()) {
            // A bounded update may have been lost. Force the next draw to replace it.
            lastLayout.stampLo = lastLayout.stampHi = 0;
            return false;
        }
        if (fresh.buffer.length < bytes)
            fresh.buffer = [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        if (!fresh.buffer) return false;
        packRows((uint8_t *)fresh.buffer.contents,pixels,pitch,rowBytes,first,last);
    }
    uploaded = reuse ? 0 : last-first;
    auto cmd = [queue commandBuffer];
    if (bounded) {
        // Earlier draws may still read the retained upload. The GPU applies the
        // edit after them, so the CPU neither waits nor copies untouched pixels.
        auto edit = [cmd blitCommandEncoder];
        if (!edit) return false;
        [edit copyFromBuffer:fresh.buffer sourceOffset:0 toBuffer:slot.buffer
           destinationOffset:first size:(last-first+3) & ~3u];
        [edit endEncoding];
    }
    auto renderTarget = patch ? materialize(cmd,*f) : target;
    if (!renderTarget) return false;
    Frame packed = *f;
    packed.src_width=src.width;
    packed.src_height=src.height;
    if (!draw(cmd,renderTarget,slot.buffer,packed,palette,patch ? MTLLoadActionLoad :
              letterboxed(*f) ? MTLLoadActionClear : MTLLoadActionDontCare,!patch && curve.on))
        return false;
    if (patch && !transfer(cmd,renderTarget,target)) return false;

    auto submitted = [&] {
        if (!reuse) cursor = (cursor+1)%3;
        if (patch) remember(renderTarget,cmd);
        else {
            history = nil;
            lastFull = &slot;
            lastLayout = *f;
            if (indexed) memcpy(lastPalette,palette,sizeof lastPalette);
        }
    };
    // Until this submission is known to be accepted, the retained bytes are uncertain.
    if (bounded) lastLayout.stampLo = lastLayout.stampHi = 0;
    if (!f->verify) {
        slot.last = cmd;
        if (bounded) fresh.last = cmd;
        if (drawable) [cmd presentDrawable:drawable];
        [cmd commit];
        submitted();
        return true;
    }
    unsigned stride = (f->width+63)&~63u;
    auto result = [device newBufferWithLength:stride*f->height*4 options:MTLResourceStorageModeShared];
    if (!result) return false;
    auto blit = [cmd blitCommandEncoder];
    if (!blit) return false;
    [blit copyFromTexture:target sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
              sourceSize:MTLSizeMake(f->width,f->height,1) toBuffer:result destinationOffset:0
      destinationBytesPerRow:stride*4 destinationBytesPerImage:stride*f->height*4];
    [blit endEncoding];
    auto shown = dispatch_semaphore_create(0);
    __block double time = 0;
    if (drawable) {
        [drawable addPresentedHandler:^(id<MTLDrawable> d) {
            time = d.presentedTime;
            dispatch_semaphore_signal(shown);
        }];
        [cmd presentDrawable:drawable];
    }
    if (!completed(cmd)) return false;
    bool timeout = drawable && dispatch_semaphore_wait(shown,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC));
    if (drawable && (timeout || time <= 0)) {
        fprintf(stderr,"No drawable presentation timestamp (%s, %ux%u)\n",
                timeout ? "callback timeout" : "nonpositive time",f->width,f->height);
        return false;
    }
    submitted();
    if (captured) { pixels = (const uint8_t *)slot.buffer.contents; pitch = rowBytes; }
    auto actual = (const uint32_t *)result.contents;
    // Verification only. Compare the complete drawable, including untouched pixels.
    Box box = targetBox(*f);
    if (letterboxed(*f)) {
        static Box shown{};
        if (memcmp(&shown,&box,sizeof box)) {
            shown=box;
            fprintf(stderr,"picture %ux%u at %u,%u in %ux%u\n",box.width,box.height,box.x,box.y,f->width,f->height);
        }
    }
    std::vector<uint32_t> plain(f->width*f->height); // Without the curve, as later partial draws find it
    unsigned stepX=(src.width<<16)/box.width, stepY=(src.height<<16)/box.height;
    for (unsigned y=0;y<f->height;y++) {
        for (unsigned x=0;x<f->width;x++) {
            // Partial draws keep the earlier picture. Full draws leave black bars.
            uint32_t expected = patch && x<refWidth && y<refHeight ? reference[y*refWidth+x] : 0xff000000;
            if (x>=box.x && x-box.x<box.width && y>=box.y && y-box.y<box.height) {
                unsigned u=patch ? ((x-box.x)*stepX)>>16 : (x-box.x)*src.width/box.width;
                unsigned v=patch ? ((y-box.y)*stepY)>>16 : (y-box.y)*src.height/box.height;
                auto row = pixels+v*pitch;
                uint32_t background=expected;
                if (indexed) {
                    auto rgb = palette+4*row[u];
                    expected = 0xff000000u | (rgb[0]<<16) | (rgb[1]<<8) | rgb[2];
                } else if (bpp==3) {
                    auto c = row+3*u;
                    expected = 0xff000000u | (c[2]<<16) | (c[1]<<8) | c[0];
                } else if (bpp==2) {
                    uint16_t c = ((const uint16_t *)row)[u];
                    bool six = f->format==LM_RGB565;
                    unsigned mask = six ? 63 : 31;
                    auto expand = [](unsigned n,unsigned max) { return (n*255+max/2)/max; };
                    expected = 0xff000000u | (expand((c>>(10+six))&31,31)<<16)
                               | (expand((c>>5)&mask,mask)<<8) | expand(c&31,31);
                } else expected = ((const uint32_t *)row)[u] | 0xff000000;
                if (f->keys.flags & LM_SOURCE_KEY) {
                    uint32_t raw=0;
                    memcpy(&raw,row+u*bpp,bpp);
                    raw &= 0xffffff;
                    if (raw>=f->keys.low && raw<=f->keys.high) expected=background;
                }
                if (f->keys.flags & LM_DEST_KEY) {
                    uint32_t dest=background&0xffffff;
                    if (dest<f->keys.destLow || dest>f->keys.destHigh) expected=background;
                }
            }
            plain[y*f->width+x] = expected;
            if (!patch && curve.on && x>=box.x && x-box.x<box.width && y>=box.y && y-box.y<box.height) {
                // Worked out on its own, with one step for rounding
                const uint32_t got = actual[y*stride+x];
                bool near = true;
                for (int i=0;i<3;i++) near &= abs(int(got>>(16-8*i)&255)-int((curve.ramp[i][expected>>(16-8*i)&255]*255u+32767)/65535))<=1;
                if (near) expected = got;
            }
            if (actual[y*stride+x]!=expected) {
                fprintf(stderr,"Mismatched pixel %u,%u: %08x expected %08x\n",x,y,actual[y*stride+x],expected);
                return false;
            }
        }
    }
    refWidth=f->width;
    refHeight=f->height;
    reference.swap(plain);
    fprintf(stderr,"%s %.6f %ux%u exact=%u first=%08x upload=%u\n",
            !drawable?"offscreen":patch?"updated":"presented",
            time,f->width,f->height,f->width*f->height,actual[patch ? 0 : box.y*stride+box.x],uploaded+(indexed ? LM_PALETTE_BYTES : 0));
    return true;
}

static unsigned shownFrames, skippedFrames;

static bool submitFrame(Frame *f) {
    if (owner && owner != f->hwnd) return false;
    if (f->op == LM_SUSPEND_VIEW) {
        // A minimized Wine client can lose its presentation view. Keep its
        // queue, upload slots, retained pixels and ownership for restoration.
        if (view) {
            closeView();
            owner = f->hwnd;
        }
        return true;
    }
    if (f->op == LM_SHAPE) {
        auto boxes = reinterpret_cast<const Box *>(f+1);
        shape.assign(boxes,boxes+f->src_width);
        shapeSize = {double(f->width),double(f->height)};
        shapeChanged = true;
        fprintf(stderr,"shape %u:",f->src_width);
        for (auto &b : shape) fprintf(stderr," %u,%u,%ux%u",b.x,b.y,b.width,b.height);
        fputc('\n',stderr);
        if (view) applyShape();
        return true;
    }
    if (f->op == LM_GAMMA) {
        curve.on = f->src_width;
        memcpy(curve.ramp,f+1,sizeof curve.ramp);
        return true;
    }
    if (f->op == LM_RESET_PRIMARY) {
        // In-flight commands retain their resources. The next primary starts
        // with no readable history, but can reuse this window's view and queue.
        lastFull = nullptr;
        history = nil;
        refWidth = refHeight = 0;
        reference.clear();
        return true;
    }
    if (f->op == LM_DETACH) {
        bool ok = true;
        for (auto group : {uploads,pictures}) for (int i=0;i<3;i++) {
            ok &= group[i].finish();
            group[i].buffer = nil;
        }
        lastFull = nullptr;
        history = nil;
        refWidth = refHeight = 0;
        std::vector<uint32_t>().swap(reference);
        closeView();
        shape.clear();
        shapeChanged = false;
        curve.on = false;
        for (auto &group : pipelines) for (auto &pipeline : group) pipeline = nil;
        frameLibrary = nil;
        queue = nil;
        device = nil;
        if (skippedFrames) fprintf(stderr,"LegacyMetal pictures shown=%u skipped=%u\n",shownFrames,skippedFrames);
        shownFrames = skippedFrames = 0;
        fprintf(stderr,"LegacyMetal drained=%d\n",ok);
        return ok;
    }
    if (!frameLibrary) {
        // Direct3D may have made them. Both sides need the same queue, so that the order of their work is kept.
        if (!device) device = MTLCreateSystemDefaultDevice();
        if (!queue) queue = [device newCommandQueue];
        if (!queue || !createFrameLibrary()) return false;
        fprintf(stderr,"LegacyMetal %s host=%s verify=%u\n",device.name.UTF8String,
#ifdef __x86_64__
                "x86_64",
#else
                "arm64",
#endif
                f->verify);
    }
    shownFrames += f->op==LM_BLIT;
#if defined(LM_OFFSCREEN_TEST) || defined(LM_NATIVE)
    // Test-only host. Never request a drawable or report a presentation timestamp.
    if (f->op==LM_READ) return readPrimary(f);
    auto desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                        width:f->width height:f->height mipmapped:NO];
    desc.usage=MTLTextureUsageRenderTarget;
    desc.storageMode=MTLStorageModePrivate;
    auto target=[device newTextureWithDescriptor:desc];
    return target && encodeFrame(f,target,nil);
#else
    if (!attachView(f->hwnd,device)) return false;
    if (shapeChanged) applyShape();
    if (f->op==LM_READ) return readPrimary(f);
    bool framebufferOnly = !f->verify && f->op==LM_BLIT;
    resumeView(f->width,f->height,^{ return lastPicture(*f); });
    sizeDrawable(f->width,f->height);
    if (layer.framebufferOnly != framebufferOnly) layer.framebufferOnly = framebufferOnly;
    // Verification needs a timestamp for every frame, so nothing may be replaced.
    BOOL sync = f->paced || f->verify;
    if (layer.displaySyncEnabled != sync) {
        layer.displaySyncEnabled = sync;
        [CATransaction flush];
    }
    auto drawable = [layer nextDrawable];
    if (!drawable || drawable.texture.width!=f->width || drawable.texture.height!=f->height) return false;
    return encodeFrame(f,drawable.texture,drawable);
#endif
}

// A game can write to the visible surface far more often than the display refreshes.
// Presenting every write makes it wait for a free drawable. Show at most one direct
// write per refresh and keep only the newest of the others. A timer shows the last one
// if the game goes quiet. The gate serializes that timer with the submitting thread.
// These objects are never destroyed because a timer can outlive static destruction. The
// library stays loaded for the same reason, since dyld never unloads Objective-C classes.
static std::mutex &gate = *new std::mutex;
static std::vector<uint8_t> &waiting = *new std::vector<uint8_t>, &sending = *new std::vector<uint8_t>;
static bool timerSet;
static double lastShown;

static double refreshInterval() {
    static double interval = [] {
        auto mode = CGDisplayCopyDisplayMode(CGMainDisplayID());
        double hz = mode ? CGDisplayModeGetRefreshRate(mode) : 0;
        CGDisplayModeRelease(mode);
        return 1/(hz>1 ? hz : 60);
    }();
    return interval;
}

static bool showWaiting() {
    if (waiting.empty()) return true;
    sending.swap(waiting);
    waiting.clear();
    lastShown = CACurrentMediaTime();
    bool ok = submitFrame((Frame *)sending.data());
    static bool reported;
    if (!ok && !reported) {
        reported = true;
        fprintf(stderr,"LegacyMetal could not show a delayed picture\n");
    }
    return ok;
}

// The game can show a picture itself before a late timer runs. The waiting one is then
// newer than the time this timer was set for, so wait again for its own refresh.
static void startTimer(double delay) {
    timerSet = true;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,int64_t(delay*NSEC_PER_SEC)),
                   dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{
        std::lock_guard<std::mutex> hold(gate);
        timerSet = false;
        if (waiting.empty()) return;
        double early = lastShown+refreshInterval()-CACurrentMediaTime();
        if (early>0.0005) startTimer(early);
        else @autoreleasepool { showWaiting(); }
    });
}

// Returns true when the frame was kept for later.
static bool keepForLater(const Frame *f) {
    if (f->op!=LM_BLIT) {
        // Reads, partial draws and teardown build on the newest picture.
        showWaiting();
        return false;
    }
    if (!waiting.empty()) skippedFrames++;
    waiting.clear();
    double now = CACurrentMediaTime(), delay = lastShown+refreshInterval()-now;
    bool ready = frameLibrary && (!owner || owner==f->hwnd);
#if !defined(LM_OFFSCREEN_TEST) && !defined(LM_NATIVE)
    ready = ready && view;
#endif
    if (f->verify || f->paced || !ready || delay<=0) {
        lastShown = now;
        return false;
    }
    auto bytes = (const uint8_t *)f;
    waiting.assign(bytes,bytes+f->size);
    if (!timerSet) startTimer(delay);
    return true;
}
