// Stage 1. One window and one submitting thread per process for now.
static id<MTLRenderPipelineState> pipeline;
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
static unsigned cursor;

static bool createPipeline() {
    NSString *source = @R"msl(
        #include <metal_stdlib>
        using namespace metal;
        vertex float4 fullscreen(uint i [[vertex_id]]) {
            return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1);
        }
        fragment float4 stretch(float4 p [[position]], device const uint *src [[buffer(0)]],
                                constant uint4 &size [[buffer(1)]]) {
            uint2 xy = uint2(p.xy) * size.zw / size.xy;
            uint c = src[xy.y * size.z + xy.x];
            return float4((c >> 16) & 255, (c >> 8) & 255, c & 255, 255) / 255.0f;
        }
    )msl";
    NSError *error = nil;
    auto lib = [device newLibraryWithSource:source options:nil error:&error];
    if (!lib) { NSLog(@"LegacyMetal %@",error); return false; }
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [lib newFunctionWithName:@"fullscreen"];
    desc.fragmentFunction = [lib newFunctionWithName:@"stretch"];
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pipeline = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!pipeline) NSLog(@"LegacyMetal %@",error);
    return pipeline != nil;
}

static bool encodeFrame(Frame *f, id<MTLTexture> target, id<CAMetalDrawable> drawable) {
    auto &slot = uploads[cursor++ % 3];
    if (!slot.finish()) return false;
    unsigned length = f->size - f->offset;
    if (slot.buffer.length < length)
        slot.buffer = [device newBufferWithLength:length options:MTLResourceStorageModeShared];
    if (!slot.buffer) return false;
    auto pixels = (const uint8_t *)f + f->offset;
    memcpy(slot.buffer.contents, pixels, length);
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    auto color = pass.colorAttachments[0];
    color.texture = target;
    color.loadAction = MTLLoadActionDontCare;
    color.storeAction = MTLStoreActionStore;
    auto cmd = [queue commandBuffer];
    auto encoder = [cmd renderCommandEncoderWithDescriptor:pass];
    if (!encoder) return false;
    uint32_t sizes[] = {f->width,f->height,f->src_width,f->src_height};
    [encoder setRenderPipelineState:pipeline];
    [encoder setFragmentBuffer:slot.buffer offset:0 atIndex:0];
    [encoder setFragmentBytes:sizes length:sizeof sizes atIndex:1];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [encoder endEncoding];
    if (!f->verify) {
        slot.last = cmd;
        [cmd presentDrawable:drawable];
        [cmd commit];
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
    if (drawable && (dispatch_semaphore_wait(shown,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))
                     || time <= 0)) {
        fprintf(stderr,"No drawable presentation timestamp\n");
        return false;
    }
    auto actual = (const uint32_t *)result.contents;
    for (unsigned y=0; y<f->height; y++) {
        auto row = (const uint32_t *)(pixels + (y*f->src_height/f->height)*f->pitch);
        for (unsigned x=0; x<f->width; x++)
            if (actual[y*stride+x] != (row[x*f->src_width/f->width] | 0xff000000u)) {
                fprintf(stderr,"Mismatched pixel %u,%u: %08x\n",x,y,actual[y*stride+x]);
                return false;
            }
    }
    fprintf(stderr,"%s %.6f %ux%u exact=%u first=%08x\n",drawable?"presented":"offscreen",
            time,f->width,f->height,f->width*f->height,actual[0]);
    return true;
}

static bool submitFrame(Frame *f) {
    if (owner && owner != f->hwnd) return false;
    if (f->op == LM_DETACH) {
        bool ok = true;
        for (auto &slot : uploads) {
            ok &= slot.finish();
            slot.buffer = nil;
        }
        closeView();
        pipeline = nil;
        queue = nil;
        device = nil;
        fprintf(stderr,"LegacyMetal drained=%d\n",ok);
        return ok;
    }
    if (!pipeline) {
        device = MTLCreateSystemDefaultDevice();
        queue = [device newCommandQueue];
        if (!queue || !createPipeline()) return false;
        fprintf(stderr,"LegacyMetal %s host=%s verify=%u\n",device.name.UTF8String,
#ifdef __x86_64__
                "x86_64",
#else
                "arm64",
#endif
                f->verify);
    }
    if (!attachView(f->hwnd,device)) return false;
    if (layer.framebufferOnly != !f->verify) layer.framebufferOnly = !f->verify;
    CGSize size = CGSizeMake(f->width,f->height);
    if (!CGSizeEqualToSize(size,layer.drawableSize)) layer.drawableSize = size;
    auto drawable = [layer nextDrawable];
    if (!drawable || drawable.texture.width!=f->width || drawable.texture.height!=f->height) return false;
    return encodeFrame(f,drawable.texture,drawable);
}
