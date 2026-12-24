#include <unordered_map>
#include "../bridge/gpu.h"
#include "draw.inc"

// Direct3D commands. Textures live here and the PE names them by number. The work of one
// batch shares a command buffer. Reads wait for it, everything else is asynchronous.
static id<MTLLibrary> gpuLibrary;
static NSMutableDictionary<NSNumber *,id<MTLRenderPipelineState>> *gpuPipelines;
enum { DRAW_SOLID=0, DRAW_EXACT=1, DRAW_LINEAR=2 };
static GpuGamma gamma9; // The brightness curve of a fullscreen program

static MTLPixelFormat gpuFormat(uint32_t format) {
    switch (format) {
        case GPU_B5G6R5: return MTLPixelFormatB5G6R5Unorm;
        case GPU_BGR5A1: case GPU_BGR5X1: return MTLPixelFormatBGR5A1Unorm;
        case GPU_BGR10A2: return MTLPixelFormatBGR10A2Unorm;
        case GPU_RGBA8: case GPU_RGBX8: return MTLPixelFormatRGBA8Unorm;
        case GPU_RG16: return MTLPixelFormatRG16Unorm;
        case GPU_RGBA16: return MTLPixelFormatRGBA16Unorm;
        case GPU_R16F: return MTLPixelFormatR16Float;
        case GPU_RG16F: return MTLPixelFormatRG16Float;
        case GPU_RGBA16F: return MTLPixelFormatRGBA16Float;
        case GPU_R32F: return MTLPixelFormatR32Float;
        case GPU_RG32F: return MTLPixelFormatRG32Float;
        case GPU_RGBA32F: return MTLPixelFormatRGBA32Float;
        case GPU_DEPTH: return MTLPixelFormatDepth32Float;
        case GPU_DEPTH_STENCIL: return MTLPixelFormatDepth32Float_Stencil8;
        case GPU_BGRA4: case GPU_BGRX4: return MTLPixelFormatABGR4Unorm;
        case GPU_A8: return MTLPixelFormatA8Unorm;
        case GPU_L8: return MTLPixelFormatR8Unorm;
        case GPU_LA8: return MTLPixelFormatRG8Unorm;
        case GPU_L16: return MTLPixelFormatR16Unorm;
        case GPU_RG8S: return MTLPixelFormatRG8Snorm;
        case GPU_RGBA8S: return MTLPixelFormatRGBA8Snorm;
        case GPU_RG16S: return MTLPixelFormatRG16Snorm;
        case GPU_RGB10A2: return MTLPixelFormatRGB10A2Unorm;
        case GPU_RGBA16S: return MTLPixelFormatRGBA16Snorm;
        case GPU_BC4: return MTLPixelFormatBC4_RUnorm;
        case GPU_BC5: return MTLPixelFormatBC5_RGUnorm;
        case GPU_BC1: return MTLPixelFormatBC1_RGBA;
        case GPU_BC2: return MTLPixelFormatBC2_RGBA;
        case GPU_BC3: return MTLPixelFormatBC3_RGBA;
        default: return MTLPixelFormatBGRA8Unorm;
    }
}
static bool gpuCreate(const GpuCreate &c) {
    if (textures.count(c.id)) return false;
    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:gpuFormat(c.format) width:c.width height:c.height mipmapped:NO];
    desc.textureType = c.kind==GPU_CUBE ? MTLTextureTypeCube : c.kind==GPU_VOLUME ? MTLTextureType3D : MTLTextureType2D;
    desc.depth = c.depth;
    desc.mipmapLevelCount = c.levels;
    if (c.samples>1) {
        desc.textureType = MTLTextureType2DMultisample;
        desc.sampleCount = c.samples;
    }
    desc.usage = MTLTextureUsageShaderRead | (c.format<=GPU_DEPTH_STENCIL ? MTLTextureUsageRenderTarget : 0);
    desc.storageMode = MTLStorageModePrivate;
    auto base = [device newTextureWithDescriptor:desc], sampled = base;
    // Samplers see missing alpha as one, and gray in all three colors.
    MTLTextureSwizzleChannels map = MTLTextureSwizzleChannelsDefault;
    const auto R = MTLTextureSwizzleRed, G = MTLTextureSwizzleGreen, B = MTLTextureSwizzleBlue, A = MTLTextureSwizzleAlpha, one = MTLTextureSwizzleOne;
    bool mapped = true;
    switch (c.format) {
        case GPU_BGRX8: case GPU_BGR5X1: case GPU_RGBX8: map.alpha = one; break;
        case GPU_BGRA4: map = MTLTextureSwizzleChannelsMake(G,B,A,R); break;
        case GPU_BGRX4: map = MTLTextureSwizzleChannelsMake(G,B,A,one); break;
        case GPU_RG8S: case GPU_RG16S: map = MTLTextureSwizzleChannelsMake(R,G,one,one); break;
        case GPU_BC4: map = MTLTextureSwizzleChannelsMake(R,MTLTextureSwizzleZero,MTLTextureSwizzleZero,one); break;
        case GPU_BC5: map = MTLTextureSwizzleChannelsMake(G,R,one,one); break; // Stored the other way around
        case GPU_DEPTH: case GPU_DEPTH_STENCIL: map = MTLTextureSwizzleChannelsMake(R,R,R,R); mapped = c.kind!=GPU_SHADOW && c.samples==1; break;
        case GPU_L8: case GPU_L16: map = MTLTextureSwizzleChannelsMake(R,R,R,one); break;
        case GPU_R16F: case GPU_R32F: map = MTLTextureSwizzleChannelsMake(R,one,one,one); break;
        case GPU_RG16: case GPU_RG16F: case GPU_RG32F: map = MTLTextureSwizzleChannelsMake(R,G,one,one); break;
        case GPU_LA8: map = MTLTextureSwizzleChannelsMake(R,R,R,G); break;
        default: mapped = false;
    }
    if (base && mapped)
        sampled = [base newTextureViewWithPixelFormat:base.pixelFormat textureType:base.textureType levels:NSMakeRange(0,c.levels)
                                               slices:NSMakeRange(0,c.kind==GPU_CUBE ? 6 : 1) swizzle:map];
    if (sampled) textures[c.id] = {base,sampled,nil,nil,nil,c.kind==GPU_SHADOW,1,0};
    return sampled;
}
static bool openGpu() {
    if (!device) device = MTLCreateSystemDefaultDevice();
    if (!queue) queue = [device newCommandQueue];
    if (!queue) return false;
    if (gpuLibrary) return true;
    NSError *error = nil;
    gpuLibrary = [device newLibraryWithSource:@R"msl(
        #include <metal_stdlib>
        using namespace metal;
        struct Point { float4 position [[position]]; float2 uv; };
        // Both rectangles are left, top, right, bottom. The first is in clip space and the
        // second in source pixels.
        vertex Point corner(uint i [[vertex_id]], constant float4 *r [[buffer(0)]]) {
            float2 at = float2(i&1, i>>1);
            return {float4(mix(r[0].xy,r[0].zw,at),0,1), mix(r[1].xy,r[1].zw,at)};
        }
        fragment float4 solid(constant float4 &color [[buffer(0)]]) { return color; }
        constant bool opaque [[function_constant(0)]];
        constant bool curved [[function_constant(1)]];
        constant bool linear [[function_constant(2)]];
        static float4 encoded(float4 c) { return float4(select(1.055f*pow(max(c.rgb,0.0f),1/2.4f)-0.055f,c.rgb*12.92f,c.rgb<=0.0031308f),c.a); }
        static float4 bent(float4 c, constant ushort *curve) {
            uint3 i = uint3(round(saturate(c.rgb)*255));
            return float4(curve[i.r]/65535.0f, curve[256+i.g]/65535.0f, curve[512+i.b]/65535.0f, c.a);
        }
        fragment float4 exact(Point p [[stage_in]], texture2d<float> t [[texture(0)]], constant ushort *curve [[buffer(1), function_constant(curved)]]) {
            float4 c = t.read(uint2(p.uv));
            if (linear) c = encoded(c);
            if (curved) c = bent(c,curve);
            return opaque ? float4(c.rgb,1) : c;
        }
        fragment float4 smooth(Point p [[stage_in]], texture2d<float> t [[texture(0)]], constant ushort *curve [[buffer(1), function_constant(curved)]]) {
            constexpr sampler s(filter::linear, coord::pixel);
            float4 c = t.sample(s,p.uv);
            if (linear) c = encoded(c);
            if (curved) c = bent(c,curve);
            return opaque ? float4(c.rgb,1) : c;
        }
        vertex float4 cornerAt(uint i [[vertex_id]], constant float4 *r [[buffer(0)]]) {
            float2 at = float2(i&1, i>>1);
            return float4(mix(r[0].xy,r[0].zw,at),r[1].x,1);
        }
    )msl" options:nil error:&error];
    if (!gpuLibrary) NSLog(@"LegacyMetal %@",error);
    gpuPipelines = [NSMutableDictionary dictionary];
    return gpuLibrary;
}
static id<MTLRenderPipelineState> gpuPipeline(int kind, MTLPixelFormat format, bool opaque, NSUInteger samples, bool curved, bool linear) {
    NSNumber *key = @(uint64_t(format)<<8 | uint64_t(curved)<<40 | uint64_t(linear)<<41 | samples<<4 | kind<<1 | opaque);
    auto made = gpuPipelines[key];
    if (made) return made;
    NSError *error = nil;
    auto constants = [MTLFunctionConstantValues new];
    [constants setConstantValue:&opaque type:MTLDataTypeBool atIndex:0];
    [constants setConstantValue:&curved type:MTLDataTypeBool atIndex:1];
    [constants setConstantValue:&linear type:MTLDataTypeBool atIndex:2];
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [gpuLibrary newFunctionWithName:@"corner"];
    desc.fragmentFunction = kind==DRAW_SOLID ? [gpuLibrary newFunctionWithName:@"solid"]
        : [gpuLibrary newFunctionWithName:kind==DRAW_EXACT ? @"exact" : @"smooth" constantValues:constants error:&error];
    desc.colorAttachments[0].pixelFormat = format;
    desc.rasterSampleCount = samples;
    made = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!made) NSLog(@"LegacyMetal %@",error);
    else gpuPipelines[key] = made;
    return made;
}
static id<MTLTexture> gpuTexture(uint32_t id) {
    auto found = textures.find(id);
    return found==textures.end() ? nil : found->second.base;
}
// The picture of a surface with several samples, with their average in each pixel.
static id<MTLTexture> singleOf(uint32_t id) {
    auto found = textures.find(id);
    if (found==textures.end()) return nil;
    auto &t = found->second;
    if (t.base.sampleCount<2) return t.base;
    if (t.base.pixelFormat>=MTLPixelFormatDepth16Unorm) return nil;
    if (!t.single) {
        auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:t.base.pixelFormat width:t.base.width height:t.base.height mipmapped:NO];
        desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        desc.storageMode = MTLStorageModePrivate;
        t.single = [device newTextureWithDescriptor:desc];
    }
    endPass();
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = t.base;
    pass.colorAttachments[0].resolveTexture = t.single;
    pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
    pass.colorAttachments[0].storeAction = MTLStoreActionStoreAndMultisampleResolve;
    auto encoder = t.single ? [work renderCommandEncoderWithDescriptor:pass] : nil;
    [encoder endEncoding];
    return encoder ? t.single : nil;
}
static uint32_t across(id<MTLTexture> t, uint32_t level) { return uint32_t(std::max<NSUInteger>(t.width>>(level&255),1)); }
static uint32_t down(id<MTLTexture> t, uint32_t level) { return uint32_t(std::max<NSUInteger>(t.height>>(level&255),1)); }
static bool holds(id<MTLTexture> t, Box b, uint32_t level=0) {
    const uint32_t slices = !t ? 0 : t.textureType==MTLTextureTypeCube ? 6 : uint32_t(std::max<NSUInteger>(t.depth>>(level&255),1));
    return t && (level&255)<t.mipmapLevelCount && level>>8<slices && inside_box(b,across(t,level),down(t,level));
}

// Draw one rectangle, either a color or part of a texture.
static bool drawBox(id<MTLTexture> target, Box to, MTLLoadAction load, const float *color,
                    id<MTLTexture> source, Box from, uint32_t flags, uint32_t level=0, uint32_t sourceLevel=0, bool curved=false, bool linear=false) {
    if (!(target.usage&MTLTextureUsageRenderTarget)) return false;
    endPass();
    const bool scaled = source && (from.width!=to.width || from.height!=to.height);
    auto pipeline = gpuPipeline(!source ? DRAW_SOLID : scaled && (flags&GPU_LINEAR) ? DRAW_LINEAR : DRAW_EXACT,
                                target.pixelFormat,flags&GPU_OPAQUE,target.sampleCount,curved,linear);
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].level = level&255;
    pass.colorAttachments[0].slice = level>>8;
    pass.colorAttachments[0].loadAction = load;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0,0,0,1);
    auto encoder = pipeline ? [work renderCommandEncoderWithDescriptor:pass] : nil;
    if (!encoder) return false;
    const float w = across(target,level), h = down(target,level);
    const float corners[2][4] = {{to.x/w*2-1,1-to.y/h*2,(to.x+to.width)/w*2-1,1-(to.y+to.height)/h*2},
        {float(from.x),float(from.y),float(from.x+from.width),float(from.y+from.height)}};
    [encoder setRenderPipelineState:pipeline];
    [encoder setScissorRect:MTLScissorRect{to.x,to.y,to.width,to.height}];
    [encoder setVertexBytes:corners length:sizeof corners atIndex:0];
    if (source && (sourceLevel || source.textureType!=MTLTextureType2D)) source = [source newTextureViewWithPixelFormat:source.pixelFormat textureType:MTLTextureType2D
                                                levels:NSMakeRange(sourceLevel&255,1) slices:NSMakeRange(sourceLevel>>8,1)];
    if (curved) [encoder setFragmentBytes:gamma9.ramp length:sizeof gamma9.ramp atIndex:1];
    if (source) [encoder setFragmentTexture:source atIndex:0];
    else [encoder setFragmentBytes:color length:16 atIndex:0];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    [encoder endEncoding];
    return true;
}
static bool gpuClear(const GpuClear &c) {
    auto target = gpuTexture(c.id);
    if (!holds(target,c.box,c.level) || !(target.usage&MTLTextureUsageRenderTarget)) return false;
    if (c.box.width!=across(target,c.level) || c.box.height!=down(target,c.level))
        return drawBox(target,c.box,MTLLoadActionLoad,c.color,nil,{},0,c.level);
    endPass();
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = target;
    pass.colorAttachments[0].level = c.level&255;
    pass.colorAttachments[0].slice = c.level>>8;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(c.color[0],c.color[1],c.color[2],c.color[3]);
    auto encoder = [work renderCommandEncoderWithDescriptor:pass];
    [encoder endEncoding];
    return encoder;
}
static bool gpuClearDepth(const GpuClearDepth &c) {
    auto target = gpuTexture(c.id);
    if (!holds(target,c.box)) return false;
    textures[c.id].writes++;
    const bool stencil = target.pixelFormat==MTLPixelFormatDepth32Float_Stencil8;
    if (!stencil && target.pixelFormat!=MTLPixelFormatDepth32Float) return false;
    endPass();
    const bool whole = c.box.width==target.width && c.box.height==target.height;
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.depthAttachment.texture = target;
    pass.depthAttachment.loadAction = whole && (c.flags&1) ? MTLLoadActionClear : MTLLoadActionLoad;
    pass.depthAttachment.storeAction = MTLStoreActionStore;
    pass.depthAttachment.clearDepth = c.depth;
    if (stencil) {
        pass.stencilAttachment.texture = target;
        pass.stencilAttachment.loadAction = whole && (c.flags&2) ? MTLLoadActionClear : MTLLoadActionLoad;
        pass.stencilAttachment.storeAction = MTLStoreActionStore;
        pass.stencilAttachment.clearStencil = c.stencil&255;
    }
    id<MTLRenderPipelineState> pipeline = nil;
    if (!whole) {
        NSNumber *key = @(~uint64_t(target.pixelFormat | target.sampleCount<<16));
        if (!(pipeline = gpuPipelines[key])) {
            auto desc = [MTLRenderPipelineDescriptor new];
            desc.vertexFunction = [gpuLibrary newFunctionWithName:@"cornerAt"];
            desc.depthAttachmentPixelFormat = target.pixelFormat;
            desc.rasterSampleCount = target.sampleCount;
            if (stencil) desc.stencilAttachmentPixelFormat = target.pixelFormat;
            NSError *error = nil;
            pipeline = [device newRenderPipelineStateWithDescriptor:desc error:&error];
            if (!pipeline) { NSLog(@"LegacyMetal %@",error); return false; }
            gpuPipelines[key] = pipeline;
        }
    }
    auto encoder = [work renderCommandEncoderWithDescriptor:pass];
    if (!encoder) return false;
    if (!whole) {
        const float w = target.width, h = target.height;
        const float corners[2][4] = {{c.box.x/w*2-1,1-c.box.y/h*2,(c.box.x+c.box.width)/w*2-1,1-(c.box.y+c.box.height)/h*2},{c.depth}};
        // Always passes, and writes only what was asked for.
        GpuDepth all = {c.flags&1,1,8,c.flags>>1,{8,1,1,3},{8,1,1,3},255,255,0,0};
        [encoder setRenderPipelineState:pipeline];
        [encoder setDepthStencilState:depthStateFor(all,target.pixelFormat)];
        [encoder setStencilReferenceValue:c.stencil&255];
        [encoder setScissorRect:MTLScissorRect{c.box.x,c.box.y,c.box.width,c.box.height}];
        [encoder setVertexBytes:corners length:sizeof corners atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
    }
    [encoder endEncoding];
    return true;
}
static id<MTLBuffer> pixelsOf(id<MTLTexture> texture, Box box, NSUInteger pitch, uint32_t level=0) {
    endPass();
    auto buffer = [device newBufferWithLength:pitch*box.height options:MTLResourceStorageModeShared];
    auto blit = buffer ? [work blitCommandEncoder] : nil;
    [blit copyFromTexture:texture sourceSlice:level>>8 sourceLevel:level&255 sourceOrigin:MTLOriginMake(box.x,box.y,0)
               sourceSize:MTLSizeMake(box.width,box.height,1) toBuffer:buffer destinationOffset:0
      destinationBytesPerRow:pitch destinationBytesPerImage:pitch*box.height];
    [blit endEncoding];
    return blit ? buffer : nil;
}
static bool gpuRead(GpuPixels &p) {
    auto source = gpuTexture(p.id);
    // Rows are exact here, so the reply fits the command.
    if (!holds(source,p.box,p.level) || source.sampleCount>1 || !(source.usage&MTLTextureUsageRenderTarget) ||
        p.head.size!=sizeof p+p.pitch*p.box.height) return false;
    const NSUInteger pitch = (p.pitch+255)&~255u;
    auto buffer = pixelsOf(source,p.box,pitch,p.level);
    if (!buffer || !finishWork()) return false;
    for (uint32_t y=0;y<p.box.height;y++)
        memcpy((uint8_t *)(&p+1)+y*p.pitch,(const uint8_t *)buffer.contents+y*pitch,p.pitch);
    return startWork();
}
static bool gpuUpload(const GpuPixels &p) {
    auto target = gpuTexture(p.id);
    if (!holds(target,p.box,p.level) || target.sampleCount>1) return false;
    const NSUInteger length = p.head.size-sizeof p;
    const bool volume = target.textureType==MTLTextureType3D;
    const bool blocks = target.pixelFormat>=MTLPixelFormatBC1_RGBA && target.pixelFormat<=MTLPixelFormatBC5_RGSnorm;
    if (target.pixelFormat==MTLPixelFormatDepth32Float) textures[p.id].writes++;
    if (length!=p.pitch*(blocks ? (p.box.height+3)/4 : p.box.height)) return false;
    endPass();
    auto buffer = [device newBufferWithBytes:&p+1 length:length options:MTLResourceStorageModeShared];
    auto blit = buffer ? [work blitCommandEncoder] : nil;
    [blit copyFromBuffer:buffer sourceOffset:0 sourceBytesPerRow:p.pitch sourceBytesPerImage:length
              sourceSize:MTLSizeMake(p.box.width,p.box.height,1) toTexture:target destinationSlice:volume ? 0 : p.level>>8
        destinationLevel:p.level&255 destinationOrigin:MTLOriginMake(p.box.x,p.box.y,volume ? p.level>>8 : 0)];
    [blit endEncoding];
    return blit;
}
static bool gpuMips(const GpuMips &m) {
    auto target = gpuTexture(m.id);
    if (!target || !(target.usage&MTLTextureUsageRenderTarget)) return false;
    if (target.mipmapLevelCount<2) return true;
    endPass();
    auto blit = [work blitCommandEncoder];
    [blit generateMipmapsForTexture:target];
    [blit endEncoding];
    return blit;
}
static bool gpuCopy(const GpuCopy &c) {
    auto from = gpuTexture(c.source), to = gpuTexture(c.target);
    if (from && to && (to.pixelFormat==MTLPixelFormatDepth32Float || to.pixelFormat==MTLPixelFormatDepth32Float_Stencil8)) {
        // Depth goes over as a whole.
        if (from==to || from.pixelFormat!=to.pixelFormat || from.width!=to.width || from.height!=to.height || from.sampleCount!=to.sampleCount) return false;
        endPass();
        auto blit = [work blitCommandEncoder];
        [blit copyFromTexture:from toTexture:to];
        [blit endEncoding];
        textures[c.target].writes++;
        return blit;
    }
    auto source = singleOf(c.source), target = gpuTexture(c.target);
    return source!=target && holds(source,c.from,c.sourceLevel) && holds(target,c.to,c.targetLevel) &&
           drawBox(target,c.to,MTLLoadActionLoad,nullptr,source,c.from,c.flags,c.targetLevel,c.sourceLevel);
}
static id<MTLTexture> gpuTarget(uint32_t width, uint32_t height) {
    auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                      width:width height:height mipmapped:NO];
    desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModePrivate;
    return [device newTextureWithDescriptor:desc];
}
static bool showPicture(const GpuPresent &p, id<MTLTexture> source, id<MTLTexture> target) {
    return drawBox(target,p.to,MTLLoadActionClear,nullptr,source,p.from,GPU_LINEAR|GPU_OPAQUE,0,0,gamma9.on,p.linear);
}

// Verification compares the shown pixels with the back buffer when nothing was scaled or
// converted, and checks that everything outside the picture is black.
static bool checkPicture(const GpuPresent &p, id<MTLBuffer> shown, id<MTLBuffer> source, NSUInteger pitch, NSUInteger from,
                         const char *kind, double time) {
    const bool direct = source && p.from.width==p.to.width && p.from.height==p.to.height;
    unsigned exact = 0;
    for (uint32_t y=0;y<p.height;y++) {
        auto row = (const uint32_t *)((const uint8_t *)shown.contents+y*pitch);
        for (uint32_t x=0;x<p.width;x++) {
            const bool inside = x-p.to.x<p.to.width && y-p.to.y<p.to.height;
            uint32_t expected = 0xff000000;
            if (inside) {
                if (!direct) continue;
                expected |= ((const uint32_t *)((const uint8_t *)source.contents+(y-p.to.y)*from))[x-p.to.x];
            }
            if (inside && p.linear) {
                // Worked out again, with one step for rounding
                bool near = true;
                for (int i=0;i<3;i++) {
                    const double c = (expected>>(16-8*i)&255)/255.0, e = c<=0.0031308 ? c*12.92 : 1.055*pow(c,1/2.4)-0.055;
                    near &= abs(int(row[x]>>(16-8*i)&255)-int(e*255+0.5))<=1;
                }
                if (near && !gamma9.on) expected = row[x];
            } else if (inside && gamma9.on) {
                // The same curve, with one step for rounding
                bool near = true;
                for (int i=0;i<3;i++) near &= abs(int(row[x]>>(16-8*i)&255)-int((gamma9.ramp[i][expected>>(16-8*i)&255]*255u+32767)/65535))<=1;
                if (near) expected = row[x];
            }
            if (row[x]!=expected) {
                fprintf(stderr,"Mismatch at %u,%u shown %08x expected %08x\n",x,y,row[x],expected);
                return false;
            }
            exact++;
        }
    }
    auto first = ((const uint32_t *)((const uint8_t *)shown.contents+p.to.y*pitch))[p.to.x];
    fprintf(stderr,"%s %.6f %ux%u exact=%u picture=%u,%u,%ux%u first=%08x\n",kind,time,p.width,p.height,exact,
            p.to.x,p.to.y,p.to.width,p.to.height,first);
    return true;
}
#if !defined(LM_NATIVE) && !defined(LM_OFFSCREEN_TEST)
// Metal hands out three drawables, so a program that presents faster than the display
// refreshes would wait for one. Keep its newest picture and show one per refresh. A timer
// shows the last one if the program goes quiet. All of this runs under the gate.
static id<MTLTexture> heldPicture;
static GpuPresent held;
static uint32_t heldWindow; // Zero when nothing is held
static bool heldTimer;
static double lastPresent;
static unsigned picturesShown, picturesSkipped;

// Leave the finished picture in a drawable. The caller commits the work.
static id<CAMetalDrawable> drawableFor(const GpuPresent &p, uint32_t hwnd, bool verify, id<MTLTexture> source) {
    if (view && owner!=hwnd) closeView();
    if (!attachView(hwnd,device)) return nil;
    // The new picture itself stands in while macOS confirms the view again.
    resumeView(p.width,p.height,^id<MTLTexture>{
        auto copy = gpuTarget(p.width,p.height);
        return copy && showPicture(p,source,copy) && finishWork() && startWork() ? copy : nil;
    });
    sizeDrawable(p.width,p.height);
    if (layer.framebufferOnly==verify) layer.framebufferOnly = !verify;
    BOOL sync = verify || p.interval;
    if (layer.displaySyncEnabled!=sync) {
        layer.displaySyncEnabled = sync;
        [CATransaction flush];
    }
    auto drawable = [layer nextDrawable];
    if (!drawable || drawable.texture.width!=p.width || drawable.texture.height!=p.height ||
        !showPicture(p,source,drawable.texture)) return nil;
    lastPresent = CACurrentMediaTime();
    picturesShown++;
    return drawable;
}
static void showHeld(double delay) {
    heldTimer = true;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,int64_t(delay*NSEC_PER_SEC)),
                   dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{
        std::lock_guard<std::mutex> hold(gate);
        heldTimer = false;
        if (!heldWindow) return;
        double early = lastPresent+refreshInterval()-CACurrentMediaTime();
        if (early>0.0005) return showHeld(early);
        @autoreleasepool {
            auto drawable = startWork() ? drawableFor(held,heldWindow,false,heldPicture) : nil;
            heldWindow = 0;
            if (drawable) [work presentDrawable:drawable];
            [work commit];
            work = nil;
        }
    });
}
static bool holdPicture(const GpuPresent &p, uint32_t hwnd, id<MTLTexture> source, bool *ok) {
    const double delay = lastPresent+refreshInterval()-CACurrentMediaTime();
    if (p.interval || !view || owner!=hwnd || delay<=0) return false;
    if (heldPicture.width!=p.width || heldPicture.height!=p.height) heldPicture = gpuTarget(p.width,p.height);
    *ok = heldPicture && showPicture(p,source,heldPicture);
    picturesSkipped += heldWindow!=0;
    held = p;
    held.from = held.to = {0,0,p.width,p.height};
    heldWindow = *ok ? hwnd : 0;
    if (heldWindow && !heldTimer) showHeld(delay);
    return true;
}
// Without a drawable to wait for, let the program run at most three pictures ahead.
static bool endPicture() {
    static dispatch_semaphore_t ahead = dispatch_semaphore_create(3);
    dispatch_semaphore_wait(ahead,DISPATCH_TIME_FOREVER);
    endPass();
    [work addCompletedHandler:^(id<MTLCommandBuffer>) { dispatch_semaphore_signal(ahead); }];
    [work commit];
    work = nil;
    return startWork();
}
#endif
static bool gpuPresent(const GpuPresent &p, uint32_t hwnd, bool verify) {
    auto source = singleOf(p.id);
    if (!holds(source,p.from)) return false;
    const NSUInteger pitch = (p.width*4+255)&~255u, from = (p.from.width*4+255)&~255u;
    id<MTLBuffer> original = verify && source.pixelFormat==MTLPixelFormatBGRA8Unorm ? pixelsOf(source,p.from,from) : nil;
#if defined(LM_NATIVE) || defined(LM_OFFSCREEN_TEST)
    (void)hwnd;
    auto target = gpuTarget(p.width,p.height);
    if (!target || !showPicture(p,source,target)) return false;
    auto shown = pixelsOf(target,{0,0,p.width,p.height},pitch);
    return shown && finishWork() && startWork() && (!verify || checkPicture(p,shown,original,pitch,from,"offscreen",0));
#else
    bool ok;
    if (!verify && holdPicture(p,hwnd,source,&ok)) return ok && endPicture();
    picturesSkipped += heldWindow!=0;
    heldWindow = 0;
    auto drawable = drawableFor(p,hwnd,verify,source);
    if (!drawable) return false;
    if (!verify) {
        if (p.interval>1) [work presentDrawable:drawable afterMinimumDuration:p.interval*refreshInterval()];
        else [work presentDrawable:drawable];
        return endPicture();
    }
    auto shown = pixelsOf(drawable.texture,{0,0,p.width,p.height},pitch);
    auto finished = dispatch_semaphore_create(0);
    __block double time = 0;
    [drawable addPresentedHandler:^(id<MTLDrawable> d) {
        time = d.presentedTime;
        dispatch_semaphore_signal(finished);
    }];
    [work presentDrawable:drawable];
    if (!shown || !finishWork()) return false;
    if (dispatch_semaphore_wait(finished,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC)) || time<=0) {
        fprintf(stderr,"No drawable presentation timestamp (Direct3D, %ux%u)\n",p.width,p.height);
        return false;
    }
    return startWork() && checkPicture(p,shown,original,pitch,from,"presented",time);
#endif
}

// Copies a drawn picture into a buffer that the frames of DirectDraw can use like an upload.
static bool capturePicture(Frame *f) {
    auto source = gpuTexture(f->offset);
    const unsigned bytes = pixel_bytes(f->format), row = f->src_width*bytes, length = (row*f->src_height+3)&~3u;
    const bool wide = source.pixelFormat==MTLPixelFormatBGRA8Unorm;
    if (!source || source.sampleCount>1 || source.width!=f->src_width || source.height!=f->src_height || wide!=(bytes==4) || !startWork()) return false;
    // One can be on the display, and one can wait for its turn.
    const uint32_t busy = waiting.empty() ? 0 : ((const Frame *)waiting.data())->offset;
    unsigned free = 0;
    while (free<2 && (lastFull==&pictures[free] || busy==(CAPTURED|free))) free++;
    auto &slot = pictures[free];
    if (slot.buffer.length<length) slot.buffer = [device newBufferWithLength:length options:MTLResourceStorageModeShared];
    endPass();
    auto blit = slot.buffer ? [work blitCommandEncoder] : nil;
    if (!blit) return false;
    [blit copyFromTexture:source sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(f->src_width,f->src_height,1)
                 toBuffer:slot.buffer destinationOffset:0 destinationBytesPerRow:row destinationBytesPerImage:row*f->src_height];
    [blit endEncoding];
    slot.last = work;
#if defined(LM_NATIVE) || defined(LM_OFFSCREEN_TEST)
    [work commit];
    work = nil;
    if (!startWork()) return false;
#else
    if (!endPicture()) return false;
#endif
    f->op = LM_BLIT;
    f->offset = CAPTURED|free;
    return true;
}

static bool runBatch(GpuBatch *batch) {
    // Asking for a count alone leaves the work of the picture together. Games ask a hundred times for one picture.
    auto question = reinterpret_cast<GpuCounted *>(batch+1);
    if (batch->size==sizeof *batch+sizeof *question && question->head.op==GPU_COUNTED) return gpuCounted(*question);
    if (!openGpu() || !startWork()) return false;
    auto at = reinterpret_cast<uint8_t *>(batch+1), end = reinterpret_cast<uint8_t *>(batch)+batch->size;
    bool ok = true;
    uint32_t op = 0;
    for (;ok && at<end;at+=reinterpret_cast<GpuHead *>(at)->size) switch (op = reinterpret_cast<GpuHead *>(at)->op) {
        case GPU_CREATE: ok = gpuCreate(*reinterpret_cast<GpuCreate *>(at)); break;
        case GPU_BUFFER: ok = gpuBuffer(*reinterpret_cast<GpuBuffer *>(at)); break;
        case GPU_WRITE: ok = gpuWrite(*reinterpret_cast<GpuWrite *>(at)); break;
        case GPU_SHADER: ok = gpuShader(*reinterpret_cast<GpuShader *>(at)); break;
        case GPU_CONSTANTS: ok = gpuConstants(*reinterpret_cast<GpuConstants *>(at)); break;
        case GPU_FETCH: ok = gpuFetch(*reinterpret_cast<GpuFetch *>(at)); break;
        case GPU_PROCESS: ok = gpuProcess(*reinterpret_cast<GpuProcess *>(at)); break;
        case GPU_DRAW: ok = gpuDraw(*reinterpret_cast<GpuDraw *>(at)); break;
        case GPU_DESTROY: {
            const uint32_t gone = reinterpret_cast<GpuDestroy *>(at)->id;
            stopCounting(gone);
            ok = textures.erase(gone) || buffers.erase(gone) || programs.erase(gone) || counters.erase(gone) || stamps.erase(gone) || events.erase(gone);
            break;
        }
        case GPU_COUNT: ok = gpuCount(*reinterpret_cast<GpuCount *>(at)); break;
        case GPU_WORLDS: {
            auto &w = *reinterpret_cast<GpuWorlds *>(at);
            memcpy(worlds[w.first],&w+1,w.count*64);
            worldMemory = nil;
            break;
        }
        case GPU_LIGHTING: lighting = *reinterpret_cast<GpuLighting *>(at); break;
        case GPU_GAMMA: gamma9 = *reinterpret_cast<GpuGamma *>(at); break;
        case GPU_COUNTED: ok = gpuCounted(*reinterpret_cast<GpuCounted *>(at)); break;
        case GPU_CLEAR: ok = gpuClear(*reinterpret_cast<GpuClear *>(at)); break;
        case GPU_MIPS: ok = gpuMips(*reinterpret_cast<GpuMips *>(at)); break;
        case GPU_CLEAR_DEPTH: ok = gpuClearDepth(*reinterpret_cast<GpuClearDepth *>(at)); break;
        case GPU_UPLOAD: ok = gpuUpload(*reinterpret_cast<GpuPixels *>(at)); break;
        case GPU_READ: ok = gpuRead(*reinterpret_cast<GpuPixels *>(at)); break;
        case GPU_COPY: ok = gpuCopy(*reinterpret_cast<GpuCopy *>(at)); break;
        case GPU_PRESENT: ok = gpuPresent(*reinterpret_cast<GpuPresent *>(at),batch->hwnd,batch->verify); break;
        case GPU_CLOSE:
            ok = finishWork();
            fprintf(stderr,"LegacyMetal Direct3D closed, textures left=%zu buffers left=%zu shaders=%zu pipelines=%zu\n",
                    textures.size(),buffers.size(),shaders.size(),drawPipelines.size());
            textures.clear();
            buffers.clear();
            programs.clear();
            counters.clear();
            stamps.clear();
            events.clear();
            counting.clear();
            shaders.clear();
            drawPipelines.clear();
            samplers.clear();
            depthStates.clear();
#if !defined(LM_NATIVE) && !defined(LM_OFFSCREEN_TEST)
            fprintf(stderr,"LegacyMetal pictures shown=%u skipped=%u waiting=%d\n",picturesShown,picturesSkipped,heldWindow!=0);
            picturesShown = picturesSkipped = 0;
            heldPicture = nil;
            heldWindow = 0;
#endif
            gamma9 = {};
            worldMemory = nil;
            closeView();
            gpuPipelines = nil;
            gpuLibrary = nil;
            queue = nil;
            device = nil;
            return ok;
    }
    if (!ok) fprintf(stderr,"LegacyMetal Direct3D command %u failed\n",op);
    // Work before a failed command still counts.
    endPass();
    if (work) [work commit];
    work = nil;
    return ok;
}

#ifdef LM_NATIVE
// Every pixel of a small scene, on this Mac's own architecture and without Wine.
static int gpuTest() {
    enum { W=13, H=7 };
    struct { GpuBatch batch; uint8_t bytes[8192]; } b;
    uint8_t *at = nullptr;
    auto begin = [&] { memset(&b,0,sizeof b); b.batch = {LM_GPU_VERSION,sizeof(GpuBatch),1,1}; at = b.bytes; };
    auto add = [&](auto command, uint32_t op, uint32_t extra=0) {
        command.head = {op,uint32_t(sizeof command)+extra};
        memcpy(at,&command,sizeof command);
        auto where = at;
        at += command.head.size;
        b.batch.size += command.head.size;
        return where;
    };
    #define NEED(e) do { if (!(e)) { fprintf(stderr,"FAIL gpu line %d %s\n",__LINE__,#e); return 60; } } while (0)
    begin();
    add(GpuCreate{{},1,GPU_BGRA8,W,H,1,GPU_FLAT_TEXTURE,1,1},GPU_CREATE);
    add(GpuCreate{{},2,GPU_B5G6R5,W,H,1,GPU_FLAT_TEXTURE,1,1},GPU_CREATE);
    add(GpuCreate{{},3,GPU_BGRX8,2*W,H,1,GPU_FLAT_TEXTURE,1,1},GPU_CREATE);
    add(GpuClear{{},1,0,{0,0,W,H},{1,0,0,0.2f}},GPU_CLEAR);
    add(GpuClear{{},1,0,{2,1,3,4},{0,1,0,1}},GPU_CLEAR);
    auto up = reinterpret_cast<GpuPixels *>(add(GpuPixels{{},1,0,{8,3,2,2},8},GPU_UPLOAD,16));
    const uint32_t sprite[] = {0x11223344,0x55667788,0x99aabbcc,0xddeeff01};
    memcpy(up+1,sprite,sizeof sprite);
    add(GpuCopy{{},1,0,2,0,0,{0,0,W,H},{0,0,W,H}},GPU_COPY);
    add(GpuCopy{{},1,0,3,0,GPU_OPAQUE,{0,0,W,H},{0,0,2*W,H}},GPU_COPY);
    auto one = reinterpret_cast<GpuPixels *>(add(GpuPixels{{},1,0,{0,0,W,H},W*4},GPU_READ,W*4*H));
    auto two = reinterpret_cast<GpuPixels *>(add(GpuPixels{{},2,0,{0,0,W,H},(W*2+3)&~3},GPU_READ,((W*2+3)&~3)*H));
    auto wide = reinterpret_cast<GpuPixels *>(add(GpuPixels{{},3,0,{0,0,2*W,H},2*W*4},GPU_READ,2*W*4*H));
    add(GpuPresent{{},1,40,30,0,{0,0,W,H},{5,6,W,H},0},GPU_PRESENT);
    add(GpuPresent{{},2,40,30,1,{0,0,W,H},{0,3,40,24},0},GPU_PRESENT);
    NEED(valid_batch(&b.batch) && runBatch(&b.batch));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        uint32_t expected = x>=2 && x<5 && y>=1 && y<5 ? 0xff00ff00 : 0x33ff0000;
        if (x>=8 && x<10 && y>=3 && y<5) expected = sprite[(y-3)*2+x-8];
        NEED(reinterpret_cast<uint32_t *>(one+1)[y*W+x]==expected);
        NEED(reinterpret_cast<uint32_t *>(wide+1)[y*2*W+2*x+1]==(expected|0xff000000));
        uint16_t packed = reinterpret_cast<uint16_t *>(two+1)[y*(((W*2+3)&~3)/2)+x];
        auto near = [](int value,int part,int max) { return abs(value*max-part*255)<=255; };
        NEED(near(expected>>16&255,packed>>11,31) && near(expected>>8&255,packed>>5&63,63) && near(expected&255,packed&31,31));
    }
    // A brightness curve. The check of the picture works it out on its own.
    begin();
    GpuGamma curve{};
    curve.on = 1;
    for (int i=0;i<256;i++) for (int c=0;c<3;c++) curve.ramp[c][i] = uint16_t(c==0 ? 65535-i*257 : c==1 ? i*i*65535/65025 : i*257/2);
    add(curve,GPU_GAMMA);
    add(GpuPresent{{},1,40,30,0,{0,0,W,H},{5,6,W,H},0},GPU_PRESENT);
    NEED(valid_batch(&b.batch) && runBatch(&b.batch));
    gamma9.on = 0;
    begin();
    add(GpuPresent{{},1,40,30,0,{0,0,W,H},{5,6,W,H},0},GPU_PRESENT);
    NEED(runBatch(&b.batch));
    begin();
    add(GpuClear{{},1,0,{W-1,0,2,1},{}},GPU_CLEAR); // Outside the texture
    NEED(valid_batch(&b.batch) && !runBatch(&b.batch));
    begin();
    add(GpuDestroy{{},9},GPU_DESTROY);
    NEED(valid_batch(&b.batch) && !runBatch(&b.batch));
    begin();
    add(GpuClear{{},1,0,{0,0,W,H},{}},GPU_CLEAR);
    b.batch.size -= 4;
    NEED(!valid_batch(&b.batch));
    begin();
    for (uint32_t i=1;i<4;i++) add(GpuDestroy{{},i},GPU_DESTROY);
    add(GpuDestroy{},GPU_CLOSE);
    NEED(!valid_batch(&b.batch)); // Close carries nothing
    reinterpret_cast<GpuHead *>(at-sizeof(GpuDestroy))->size = sizeof(GpuHead);
    b.batch.size -= 4;
    NEED(valid_batch(&b.batch) && runBatch(&b.batch) && textures.empty());
    #undef NEED
    fprintf(stderr,"PASS Direct3D clears, uploads, copies, reads, presents and refused batches\n");
    return 0;
}
#endif
