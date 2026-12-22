#include <atomic>
#include <map>
#include <string>

// Direct3D draws. A draw carries all its state, so this side only caches what is slow to
// create: shaders, pipelines and samplers.
struct Texture {
    id<MTLTexture> base, sampled; // The second one maps old channel layouts
};
struct Buffer {
    id<MTLBuffer> data;
    uint64_t used; // The newest work that reads it
};
static std::unordered_map<uint32_t,Texture> &textures = *new std::unordered_map<uint32_t,Texture>;
static std::unordered_map<uint32_t,Buffer> &buffers = *new std::unordered_map<uint32_t,Buffer>;
static std::map<std::string,id<MTLLibrary>> &shaders = *new std::map<std::string,id<MTLLibrary>>;
static std::map<std::string,id<MTLRenderPipelineState>> &drawPipelines = *new std::map<std::string,id<MTLRenderPipelineState>>;
static std::unordered_map<uint32_t,id<MTLSamplerState>> &samplers = *new std::unordered_map<uint32_t,id<MTLSamplerState>>;

static id<MTLCommandBuffer> work;
static uint64_t workNumber;
static std::atomic<uint64_t> finishedWork;
// Draws into one target share a pass. Everything else ends it first.
static id<MTLRenderCommandEncoder> pass;
static uint32_t passTarget, passLevel;
static void endPass() {
    [pass endEncoding];
    pass = nil;
}
static bool startWork() {
    if (work) return true;
    work = [queue commandBuffer];
    const uint64_t number = ++workNumber;
    [work addCompletedHandler:^(id<MTLCommandBuffer> done) {
        if (done.error) NSLog(@"LegacyMetal %@",done.error);
        finishedWork = number;
    }];
    return work;
}
static bool finishWork() {
    endPass();
    auto done = work;
    work = nil;
    return completed(done);
}

// Only the CPU writes buffers, so their memory is always current. A write that could
// disturb a draw in flight goes to new memory instead of waiting.
static bool gpuBuffer(const GpuBuffer &b) {
    if (buffers.count(b.id)) return false;
    auto data = [device newBufferWithLength:(b.size+3)&~3u options:MTLResourceStorageModeShared];
    if (data) buffers[b.id] = {data,0};
    return data;
}
static bool gpuWrite(const GpuWrite &w) {
    auto found = buffers.find(w.id);
    if (found==buffers.end()) return false;
    auto &b = found->second;
    const NSUInteger length = b.data.length;
    if (w.offset>length || w.size>length-w.offset) return false;
    if (w.mode!=GPU_APPEND && b.used>finishedWork) {
        auto fresh = [device newBufferWithLength:length options:MTLResourceStorageModeShared];
        if (!fresh) return false;
        if (w.mode!=GPU_DISCARD && w.size<length) memcpy(fresh.contents,b.data.contents,length);
        b = {fresh,0};
    }
    memcpy(static_cast<uint8_t *>(b.data.contents)+w.offset,&w+1,w.size);
    return true;
}

static id<MTLSamplerState> samplerFor(uint32_t key) {
    auto &made = samplers[key];
    if (made) return made;
    auto address = [](uint32_t mode) {
        switch (mode) {
            case 2: return MTLSamplerAddressModeMirrorRepeat;
            case 3: return MTLSamplerAddressModeClampToEdge;
            case 4: return MTLSamplerAddressModeClampToBorderColor;
            case 5: return MTLSamplerAddressModeMirrorClampToEdge;
            default: return MTLSamplerAddressModeRepeat;
        }
    };
    auto desc = [MTLSamplerDescriptor new];
    desc.sAddressMode = address(key&7);
    desc.tAddressMode = address(key>>3&7);
    desc.rAddressMode = address(key>>6&7);
    const uint32_t mag = key>>9&3, min = key>>11&3, mip = key>>13&3, anisotropy = key>>19&31;
    desc.magFilter = mag>1 ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    desc.minFilter = min>1 ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
    desc.mipFilter = !mip ? MTLSamplerMipFilterNotMipmapped : mip>1 ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest;
    desc.lodMinClamp = key>>15&15;
    if (min==3 || mag==3) desc.maxAnisotropy = std::min(std::max(anisotropy,1u),16u);
    const uint32_t border = key>>24&3;
    desc.borderColor = !border ? MTLSamplerBorderColorTransparentBlack : border==1 ? MTLSamplerBorderColorOpaqueBlack : MTLSamplerBorderColorOpaqueWhite;
    return made = [device newSamplerStateWithDescriptor:desc];
}

// Attribute formats by D3DDECLTYPE. Metal only fetches the plain integer ones as integers.
static const struct { MTLVertexFormat format; const char *type; } fetches[] = {
    {MTLVertexFormatFloat,"float4"}, {MTLVertexFormatFloat2,"float4"}, {MTLVertexFormatFloat3,"float4"}, {MTLVertexFormatFloat4,"float4"},
    {MTLVertexFormatUChar4Normalized_BGRA,"float4"}, {MTLVertexFormatUChar4,"uint4"}, {MTLVertexFormatShort2,"int4"}, {MTLVertexFormatShort4,"int4"},
    {MTLVertexFormatUChar4Normalized,"float4"}, {MTLVertexFormatShort2Normalized,"float4"}, {MTLVertexFormatShort4Normalized,"float4"},
    {MTLVertexFormatUShort2Normalized,"float4"}, {MTLVertexFormatUShort4Normalized,"float4"}, {MTLVertexFormatUInt1010102Normalized,"float4"},
    {MTLVertexFormatInt1010102Normalized,"float4"}, {MTLVertexFormatHalf2,"float4"}, {MTLVertexFormatHalf4,"float4"},
};

static std::string argument(uint32_t arg, unsigned stage, bool textured) {
    std::string s;
    switch (arg&15) {
        case 0: s = "diffuse"; break;
        case 1: s = "current"; break;
        case 2: s = textured ? "texel" : "float4(1)"; break;
        case 3: s = "c.factor"; break;
        case 4: s = "specular"; break;
        case 5: s = "temp"; break;
        case 6: s = "c.constant["+std::to_string(stage)+"]"; break;
        default: s = "float4(0)";
    }
    if (arg&32) s = "float4("+s+".a)";
    if (arg&16) s = "(1-"+s+")";
    return s;
}
// One operation on four channels. The caller takes the color or the alpha part.
static std::string operation(uint32_t packed, unsigned stage, bool textured) {
    const std::string a = argument(packed>>8&255,stage,textured), b = argument(packed>>16&255,stage,textured),
                      c = argument(packed>>24,stage,textured), texel = textured ? "texel.a" : "1.0f";
    auto blend = [&](const std::string &by) { return "mix("+b+","+a+","+by+")"; };
    switch (packed&255) {
        case 2: return a;
        case 3: return b;
        case 4: return a+"*"+b;
        case 5: return "2*"+a+"*"+b;
        case 6: return "4*"+a+"*"+b;
        case 7: return a+"+"+b;
        case 8: return a+"+"+b+"-0.5f";
        case 9: return "2*("+a+"+"+b+"-0.5f)";
        case 10: return a+"-"+b;
        case 11: return a+"+"+b+"-"+a+"*"+b;
        case 12: return blend("diffuse.a");
        case 13: return blend(texel);
        case 14: return blend("c.factor.a");
        case 15: return a+"+"+b+"*(1-"+texel+")";
        case 16: return blend("current.a");
        case 18: return "float4("+a+".rgb+"+a+".a*"+b+".rgb,1)";
        case 19: return "float4("+a+".rgb*"+b+".rgb+"+a+".a,1)";
        case 20: return "float4("+a+".rgb+(1-"+a+".a)*"+b+".rgb,1)";
        case 21: return "float4((1-"+a+".rgb)*"+b+".rgb+"+a+".a,1)";
        case 24: return "float4(4*dot("+a+".rgb-0.5f,"+b+".rgb-0.5f))";
        case 25: return c+"+"+a+"*"+b;
        case 26: return "mix("+b+","+a+","+c+")";
        default: return "current";
    }
}
static id<MTLLibrary> fixedShaders(const GpuDraw &d) {
    const auto &f = d.fixed;
    std::string key(reinterpret_cast<const char *>(&f),sizeof f);
    const char *types[GPU_LOCATIONS] = {};
    for (uint32_t i=0;i<d.elementCount;i++) types[d.elements[i].location] = fetches[d.elements[i].type].type;
    for (auto t : types) key += t ? t[0] : '-';
    const bool points = d.primitive==1;
    key += points;
    auto found = shaders.find(key);
    if (found!=shaders.end()) return found->second;

    unsigned stages = 0, coords = 0;
    while (stages<GPU_STAGES && (f.color[stages]&255)>1) {
        if (f.coord[stages]&256) coords |= 1u<<(f.coord[stages]&7);
        stages++;
    }
    std::string s = R"msl(
        #include <metal_stdlib>
        using namespace metal;
        struct Constants { float4x4 transform; float4 factor; float2 origin, half_, size; float alphaRef, pointSize, bias[8]; float4 constants[8]; };
        struct In {)msl";
    for (unsigned i=0;i<GPU_LOCATIONS;i++)
        if (types[i]) s += std::string(" ")+types[i]+" a"+std::to_string(i)+" [[attribute("+std::to_string(i)+")]];";
    const std::string flat = f.flags&GPU_FLAT ? " [[flat]]" : "";
    s += " };\nstruct Out { float4 position [[position]]; float4 diffuse"+flat+"; float4 specular"+flat+";";
    for (unsigned i=0;i<8;i++) if (coords>>i&1) s += " float4 t"+std::to_string(i)+";";
    if (points) s += " float size [[point_size]];";
    s += " };\nvertex Out vs(In in [[stage_in]], constant Constants &c [[buffer(0)]]) {\nOut o;\n";
    auto value = [&](unsigned i, const char *missing) {
        return types[i] ? "float4(in.a"+std::to_string(i)+")" : std::string(missing);
    };
    s += "float4 p = "+value(GPU_POSITION,"float4(0,0,0,1)")+";\n";
    // Pixel centers are at whole numbers in Direct3D 9 and halfway in Metal. The shift is a
    // little less than half a pixel, so that edges on a center fall to the same side.
    if (f.flags&GPU_PRETRANSFORMED)
        s += "float w = p.w ? 1/p.w : 1;\nfloat2 at = (p.xy-c.origin)/c.size*2-1;\no.position = float4(float2(at.x,-at.y)*w,p.z*w,w);\n";
    else s += "o.position = c.transform*float4(p.xyz,1);\n";
    s += "o.position.xy += c.half_*o.position.w;\n";
    s += "o.diffuse = "+value(GPU_DIFFUSE,"float4(1)")+";\no.specular = "+value(GPU_SPECULAR,"float4(0)")+";\n";
    for (unsigned i=0;i<8;i++) if (coords>>i&1) s += "o.t"+std::to_string(i)+" = "+value(GPU_TEXCOORD+i,"float4(0)")+";\n";
    if (points) s += types[GPU_POINT_SIZE] ? "o.size = max(float(in.a4.x),1.0f);\n" : "o.size = max(c.pointSize,1.0f);\n";
    s += "return o;\n}\nfragment float4 fs(Out in [[stage_in]], constant Constants &c [[buffer(0)]]";
    for (unsigned i=0;i<stages;i++) if (f.coord[i]&256) {
        auto n = std::to_string(i);
        s += ", texture2d<float> x"+n+" [[texture("+n+")]], sampler s"+n+" [[sampler("+n+")]]";
    }
    s += ") {\nfloat4 diffuse = saturate(in.diffuse), specular = saturate(in.specular), current = diffuse, temp = float4(0);\n";
    for (unsigned i=0;i<stages;i++) {
        const bool textured = f.coord[i]&256;
        auto n = std::to_string(i);
        s += "{\n";
        if (textured) s += "float4 texel = x"+n+".sample(s"+n+",in.t"+std::to_string(f.coord[i]&7)+".xy,bias(c.bias["+n+"]));\n";
        // DOTPRODUCT3 writes all four channels. Otherwise a disabled alpha keeps the value.
        const bool dot = (f.color[i]&255)==24;
        s += "float4 result = "+operation(f.color[i],i,textured)+";\n";
        if (!dot) s += "result.a = ("+((f.alpha[i]&255)>1 ? operation(f.alpha[i],i,textured) : std::string("current"))+").a;\n";
        s += std::string(f.coord[i]&512 ? "temp" : "current")+" = saturate(result);\n}\n";
    }
    if (f.flags&GPU_ADD_SPECULAR) s += "current.rgb = saturate(current.rgb+specular.rgb);\n";
    static const char *const passes[] = {"","false","a<r","a==r","a<=r","a>r","a!=r","a>=r"};
    if (f.alphaTest && f.alphaTest<8) s += std::string("{ float a = round(current.a*255), r = c.alphaRef; if (!(")+passes[f.alphaTest]+")) discard_fragment(); }\n";
    s += "return current;\n}\n";
    // The member name constant is reserved.
    for (size_t at=0;(at=s.find("c.constant[",at))!=std::string::npos;) s.replace(at,11,"c.constants[");
    NSError *error = nil;
    auto library = [device newLibraryWithSource:@(s.c_str()) options:nil error:&error];
    if (!library) NSLog(@"LegacyMetal %@\n%s",error,s.c_str());
    return shaders[key] = library;
}

static MTLBlendFactor blendFactor(uint32_t factor, bool alpha) {
    switch (factor) {
        case 1: return MTLBlendFactorZero;
        case 3: return MTLBlendFactorSourceColor;
        case 4: return MTLBlendFactorOneMinusSourceColor;
        case 5: return MTLBlendFactorSourceAlpha;
        case 6: return MTLBlendFactorOneMinusSourceAlpha;
        case 7: return MTLBlendFactorDestinationAlpha;
        case 8: return MTLBlendFactorOneMinusDestinationAlpha;
        case 9: return MTLBlendFactorDestinationColor;
        case 10: return MTLBlendFactorOneMinusDestinationColor;
        case 11: return alpha ? MTLBlendFactorOne : MTLBlendFactorSourceAlphaSaturated;
        case 14: return MTLBlendFactorBlendColor;
        case 15: return MTLBlendFactorOneMinusBlendColor;
        default: return MTLBlendFactorOne;
    }
}
static MTLBlendOperation blendOperation(uint32_t op) {
    return op==2 ? MTLBlendOperationSubtract : op==3 ? MTLBlendOperationReverseSubtract :
           op==4 ? MTLBlendOperationMin : op==5 ? MTLBlendOperationMax : MTLBlendOperationAdd;
}
enum { STREAM_SLOT=8 }; // Constants use the first buffer index
static id<MTLRenderPipelineState> pipelineFor(const GpuDraw &d, MTLPixelFormat format) {
    // Everything that Metal bakes into a pipeline.
    std::string key(reinterpret_cast<const char *>(&d.fixed),sizeof d.fixed);
    auto add = [&](const void *p, size_t n) { key.append(static_cast<const char *>(p),n); };
    add(d.elements,d.elementCount*sizeof *d.elements);
    for (uint32_t i=0;i<d.elementCount;i++) add(&d.streams[d.elements[i].stream].stride,4);
    if (d.blend[0]) add(d.blend,sizeof d.blend);
    const uint32_t rest[] = {uint32_t(format),d.mask,d.primitive==1};
    add(rest,sizeof rest);
    auto found = drawPipelines.find(key);
    if (found!=drawPipelines.end()) return found->second;

    auto library = fixedShaders(d);
    if (!library) return nil;
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [library newFunctionWithName:@"vs"];
    desc.fragmentFunction = [library newFunctionWithName:@"fs"];
    auto layout = [MTLVertexDescriptor vertexDescriptor];
    for (uint32_t i=0;i<d.elementCount;i++) {
        const auto &e = d.elements[i];
        const uint32_t stride = d.streams[e.stream].stride;
        layout.attributes[e.location].format = fetches[e.type].format;
        layout.attributes[e.location].offset = e.offset;
        layout.attributes[e.location].bufferIndex = STREAM_SLOT+e.stream;
        auto slot = layout.layouts[STREAM_SLOT+e.stream];
        slot.stride = stride ? stride : 256;
        // Without a stride every vertex reads the same one.
        slot.stepFunction = stride ? MTLVertexStepFunctionPerVertex : MTLVertexStepFunctionConstant;
        slot.stepRate = stride ? 1 : 0;
    }
    desc.vertexDescriptor = layout;
    auto color = desc.colorAttachments[0];
    color.pixelFormat = format;
    color.writeMask = (d.mask&1 ? MTLColorWriteMaskRed : 0) | (d.mask&2 ? MTLColorWriteMaskGreen : 0) |
                      (d.mask&4 ? MTLColorWriteMaskBlue : 0) | (d.mask&8 ? MTLColorWriteMaskAlpha : 0);
    if (d.blend[0]) {
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = blendFactor(d.blend[1],false);
        color.destinationRGBBlendFactor = blendFactor(d.blend[2],false);
        color.rgbBlendOperation = blendOperation(d.blend[3]);
        color.sourceAlphaBlendFactor = blendFactor(d.blend[4],true);
        color.destinationAlphaBlendFactor = blendFactor(d.blend[5],true);
        color.alphaBlendOperation = blendOperation(d.blend[6]);
    }
    NSError *error = nil;
    auto made = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!made) NSLog(@"LegacyMetal %@",error);
    return drawPipelines[key] = made;
}

static id<MTLBuffer> inlineData(const uint8_t *from, uint32_t size) {
    return [device newBufferWithBytes:from length:size options:MTLResourceStorageModeShared];
}
static bool gpuDraw(const GpuDraw &d) {
    auto target = textures.find(d.target);
    if (target==textures.end()) return false;
    auto texture = target->second.base;
    if (d.targetLevel>=texture.mipmapLevelCount) return false;
    const auto width = std::max<NSUInteger>(texture.width>>d.targetLevel,1), height = std::max<NSUInteger>(texture.height>>d.targetLevel,1);
    if (!inside_box(d.scissor,uint32_t(width),uint32_t(height)) || !(texture.usage&MTLTextureUsageRenderTarget)) return false;
    auto pipeline = pipelineFor(d,texture.pixelFormat);
    if (!pipeline) return false;

    // Collect the memory first, so a refused draw leaves no half-set pass.
    auto vertices = reinterpret_cast<const uint8_t *>(&d+1), inlineIndices = vertices+d.vertexBytes;
    id<MTLBuffer> bound[GPU_STREAMS] = {}, indices = nil;
    for (uint32_t i=0;i<d.elementCount;i++) {
        const uint32_t n = d.elements[i].stream;
        const auto &s = d.streams[n];
        if (bound[n]) continue;
        if (!s.buffer) bound[n] = d.vertexBytes ? inlineData(vertices,d.vertexBytes) : nil;
        else {
            auto found = buffers.find(s.buffer);
            if (found==buffers.end()) return false;
            found->second.used = workNumber;
            bound[n] = found->second.data;
        }
        if (!bound[n] || s.offset>=bound[n].length) return false;
    }
    uint32_t count = gpu_vertices(d.primitive,d.count), indexBytes = d.indexBytes;
    NSUInteger offset = 0;
    if (indexBytes) {
        if (d.indices) {
            auto found = buffers.find(d.indices);
            if (found==buffers.end()) return false;
            found->second.used = workNumber;
            indices = found->second.data;
            offset = NSUInteger(d.first)*indexBytes;
        } else indices = d.inlineIndexBytes ? inlineData(inlineIndices,d.inlineIndexBytes) : nil;
        if (!indices || offset+NSUInteger(count)*indexBytes>indices.length) return false;
    }
    NSInteger base = d.base;
    if (d.primitive==6) {
        // Metal has no fans. The vertex that decides flat colors comes first in both.
        auto list = [device newBufferWithLength:NSUInteger(d.count)*12 options:MTLResourceStorageModeShared];
        if (!list) return false;
        auto out = static_cast<uint32_t *>(list.contents);
        auto from = static_cast<const uint8_t *>(indices.contents)+offset;
        auto vertex = [&](uint32_t i) -> uint32_t {
            return !indexBytes ? d.first+i : indexBytes==2 ? reinterpret_cast<const uint16_t *>(from)[i] : reinterpret_cast<const uint32_t *>(from)[i];
        };
        for (uint32_t i=0;i<d.count;i++) {
            *out++ = vertex(i+1);
            *out++ = vertex(i+2);
            *out++ = vertex(0);
        }
        if (!indexBytes) base = 0;
        indices = list;
        indexBytes = 4;
        offset = 0;
        count = d.count*3;
    }

    if (!pass || passTarget!=d.target || passLevel!=d.targetLevel) {
        endPass();
        auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
        desc.colorAttachments[0].texture = texture;
        desc.colorAttachments[0].level = d.targetLevel;
        desc.colorAttachments[0].loadAction = MTLLoadActionLoad;
        desc.colorAttachments[0].storeAction = MTLStoreActionStore;
        pass = [work renderCommandEncoderWithDescriptor:desc];
        if (!pass) return false;
        passTarget = d.target;
        passLevel = d.targetLevel;
    }
    [pass setRenderPipelineState:pipeline];
    [pass setViewport:MTLViewport{d.viewport[0],d.viewport[1],d.viewport[2],d.viewport[3],d.viewport[4],d.viewport[5]}];
    [pass setScissorRect:MTLScissorRect{d.scissor.x,d.scissor.y,d.scissor.width,d.scissor.height}];
    [pass setFrontFacingWinding:MTLWindingClockwise];
    [pass setCullMode:d.cull==2 ? MTLCullModeFront : d.cull==3 ? MTLCullModeBack : MTLCullModeNone];
    [pass setTriangleFillMode:d.fill==2 ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
    // Vertices in screen coordinates keep any depth.
    [pass setDepthClipMode:d.fixed.flags&GPU_PRETRANSFORMED ? MTLDepthClipModeClamp : MTLDepthClipModeClip];
    [pass setBlendColorRed:d.blendFactor[0] green:d.blendFactor[1] blue:d.blendFactor[2] alpha:d.blendFactor[3]];
    [pass setVertexBytes:&d.constants length:sizeof d.constants atIndex:0];
    [pass setFragmentBytes:&d.constants length:sizeof d.constants atIndex:0];
    for (unsigned i=0;i<GPU_STREAMS;i++) if (bound[i]) [pass setVertexBuffer:bound[i] offset:d.streams[i].offset atIndex:STREAM_SLOT+i];
    for (unsigned i=0;i<GPU_STAGES;i++) if (d.fixed.coord[i]&256) {
        auto found = textures.find(d.textures[i].id);
        if (found==textures.end()) return false;
        [pass setFragmentTexture:found->second.sampled atIndex:i];
        [pass setFragmentSamplerState:samplerFor(d.textures[i].sampler) atIndex:i];
    }
    static const MTLPrimitiveType kinds[] = {MTLPrimitiveTypePoint,MTLPrimitiveTypeLine,MTLPrimitiveTypeLineStrip,
                                             MTLPrimitiveTypeTriangle,MTLPrimitiveTypeTriangleStrip,MTLPrimitiveTypeTriangle};
    const auto kind = kinds[d.primitive-1];
    if (indexBytes) [pass drawIndexedPrimitives:kind indexCount:count indexType:indexBytes==2 ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32
                                    indexBuffer:indices indexBufferOffset:offset instanceCount:1 baseVertex:base baseInstance:0];
    else [pass drawPrimitives:kind vertexStart:d.first vertexCount:count];
    return true;
}
