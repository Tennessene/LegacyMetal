#include <atomic>
#include "../shaders/dxso.h"
#include <map>
#include <memory>
#include <string>

// Direct3D draws. A draw carries all its state, so this side only caches what is slow to
// create: shaders, pipelines and samplers.
struct Texture {
    id<MTLTexture> base, sampled; // The second one maps old channel layouts
    id<MTLTexture> decoded, encoded; // The same as sRGB, to sample and to draw into. Made when needed.
    id<MTLTexture> single; // One sample for each pixel, for a surface with several, or a copy of a depth buffer in use
    bool shadow; // Sampling compares
    uint64_t writes, copied; // How often the depth changed, and when it was copied
};
struct Buffer {
    id<MTLBuffer> data;
    uint64_t used; // The newest work that needs it
    uint64_t written; // The newest work that writes it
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
static struct { GpuPlace targets[4], depth; uint32_t srgb; } passPlaces;

// Occlusion queries. Metal counts into one slot at a time, and a slot belongs to one pass. So
// each stretch of draws with the same open queries has its own, and a query adds up its slots.
struct Counter {
    std::vector<std::pair<id<MTLBuffer>,uint32_t>> parts;
    uint64_t work; // The newest work that counts for it
};
static std::unordered_map<uint32_t,Counter> &counters = *new std::unordered_map<uint32_t,Counter>;
static std::vector<uint32_t> &counting = *new std::vector<uint32_t>; // The open ones
static id<MTLBuffer> passCounts; // Slots of the current pass, or nil
static uint32_t passSlots;
static bool sameCounters; // The current slot fits the open queries
enum { COUNT_SLOTS=64 };
static std::unordered_map<uint32_t,uint64_t> &events = *new std::unordered_map<uint32_t,uint64_t>; // The work that has to end first
static std::unordered_map<uint32_t,std::shared_ptr<std::atomic<uint64_t>>> &stamps = *new std::unordered_map<uint32_t,std::shared_ptr<std::atomic<uint64_t>>>; // Zero until known
static void endPass() {
    [pass endEncoding];
    pass = nil;
    passCounts = nil;
    sameCounters = false;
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

static MTLPixelFormat srgbOf(MTLPixelFormat format) {
    switch (format) {
        case MTLPixelFormatBGRA8Unorm: return MTLPixelFormatBGRA8Unorm_sRGB;
        case MTLPixelFormatRGBA8Unorm: return MTLPixelFormatRGBA8Unorm_sRGB;
        case MTLPixelFormatR8Unorm: return MTLPixelFormatR8Unorm_sRGB;
        case MTLPixelFormatBC1_RGBA: return MTLPixelFormatBC1_RGBA_sRGB;
        case MTLPixelFormatBC2_RGBA: return MTLPixelFormatBC2_RGBA_sRGB;
        case MTLPixelFormatBC3_RGBA: return MTLPixelFormatBC3_RGBA_sRGB;
        default: return format;
    }
}
static id<MTLTexture> decodedOf(Texture &t) {
    if (t.decoded) return t.decoded;
    const auto format = srgbOf(t.base.pixelFormat);
    if (format==t.base.pixelFormat) return t.decoded = t.sampled;
    return t.decoded = [t.base newTextureViewWithPixelFormat:format textureType:t.base.textureType levels:NSMakeRange(0,t.base.mipmapLevelCount)
                                                      slices:NSMakeRange(0,t.base.textureType==MTLTextureTypeCube ? 6 : 1) swizzle:t.sampled.swizzle];
}
static id<MTLTexture> encodedOf(Texture &t) {
    if (t.encoded) return t.encoded;
    const auto format = srgbOf(t.base.pixelFormat);
    return t.encoded = format==t.base.pixelFormat ? t.base : [t.base newTextureViewWithPixelFormat:format];
}

// Mostly the CPU writes buffers. Only processed vertices come from Metal. A write that could
// disturb a draw in flight goes to new memory instead of waiting.
static bool gpuBuffer(const GpuBuffer &b) {
    if (buffers.count(b.id)) return false;
    auto data = [device newBufferWithLength:(b.size+3)&~3u options:MTLResourceStorageModeShared];
    if (data) buffers[b.id] = {data,0,0};
    return data;
}
static bool gpuWrite(const GpuWrite &w) {
    auto found = buffers.find(w.id);
    if (found==buffers.end()) return false;
    auto &b = found->second;
    const NSUInteger length = b.data.length;
    if (w.offset>length || w.size>length-w.offset) return false;
    if (b.written>finishedWork && w.mode!=GPU_DISCARD && !(finishWork() && startWork())) return false;
    b.written = 0;
    if (w.mode!=GPU_APPEND && b.used>finishedWork) {
        auto fresh = [device newBufferWithLength:length options:MTLResourceStorageModeShared];
        if (!fresh) return false;
        if (w.mode!=GPU_DISCARD && w.size<length) memcpy(fresh.contents,b.data.contents,length);
        b = {fresh,0,0};
    }
    memcpy(static_cast<uint8_t *>(b.data.contents)+w.offset,&w+1,w.size);
    return true;
}

static bool gpuFetch(GpuFetch &f) {
    auto found = buffers.find(f.id);
    if (found==buffers.end() || f.size>found->second.data.length || !finishWork()) return false;
    found->second.written = 0;
    memcpy(&f+1,found->second.data.contents,f.size);
    return startWork();
}

static id<MTLSamplerState> samplerFor(uint32_t key, bool compares) {
    key &= ~(1u<<26);
    auto &made = samplers[key|(compares ? 1u<<27 : 0)];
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
    if (compares) desc.compareFunction = MTLCompareFunctionLessEqual;
    const uint32_t border = key>>24&3;
    desc.borderColor = !border ? MTLSamplerBorderColorTransparentBlack : border==1 ? MTLSamplerBorderColorOpaqueBlack : MTLSamplerBorderColorOpaqueWhite;
    return made = [device newSamplerStateWithDescriptor:desc];
}

// Shaders read opaque black where no texture is bound. The kind is that of the declaration.
static id<MTLTexture> blackTexture(int kind) {
    static std::map<int,id<MTLTexture>> &made = *new std::map<int,id<MTLTexture>>;
    auto &t = made[kind];
    if (t && t.device==device) return t;
    auto desc = kind==3 ? [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm size:1 mipmapped:NO]
                        : [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:1 height:1 mipmapped:NO];
    if (kind==4) desc.textureType = MTLTextureType3D;
    desc.storageMode = MTLStorageModeShared;
    t = [device newTextureWithDescriptor:desc];
    const uint32_t black = 0xff000000;
    for (int i=0;i<(kind==3 ? 6 : 1);i++)
        [t replaceRegion:MTLRegionMake3D(0,0,0,1,1,1) mipmapLevel:0 slice:i withBytes:&black bytesPerRow:4 bytesPerImage:4];
    return t;
}

// Attribute formats by D3DDECLTYPE. Metal only fetches the plain integer ones as integers.
static const struct { MTLVertexFormat format; const char *type; } fetches[] = {
    {MTLVertexFormatFloat,"float4"}, {MTLVertexFormatFloat2,"float4"}, {MTLVertexFormatFloat3,"float4"}, {MTLVertexFormatFloat4,"float4"},
    {MTLVertexFormatUChar4Normalized_BGRA,"float4"}, {MTLVertexFormatUChar4,"uint4"}, {MTLVertexFormatShort2,"int4"}, {MTLVertexFormatShort4,"int4"},
    {MTLVertexFormatUChar4Normalized,"float4"}, {MTLVertexFormatShort2Normalized,"float4"}, {MTLVertexFormatShort4Normalized,"float4"},
    {MTLVertexFormatUShort2Normalized,"float4"}, {MTLVertexFormatUShort4Normalized,"float4"}, {MTLVertexFormatUInt1010102Normalized,"wholeTen"},
    {MTLVertexFormatInt1010102Normalized,"normalTen"}, {MTLVertexFormatHalf2,"float4"}, {MTLVertexFormatHalf4,"float4"},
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
        case 17: return a; // Premodulate. The next stage multiplies its texture.
        case 24: return "float4(4*dot("+a+".rgb-0.5f,"+b+".rgb-0.5f))";
        case 25: return c+"+"+a+"*"+b;
        case 26: return "mix("+b+","+a+","+c+")";
        default: return "current";
    }
}

static void stopCounting(uint32_t id) {
    auto open = std::find(counting.begin(),counting.end(),id);
    if (open==counting.end()) return;
    counting.erase(open);
    sameCounters = false;
}
static bool gpuCount(const GpuCount &c) {
    if (c.what==GPU_COUNT_EVENT) { // The picture stays in one piece unless somebody asks before its end
        events[c.id] = workNumber;
        return true;
    }
    if (c.what==GPU_COUNT_TIME) {
        // The work so far becomes a buffer of its own, and Metal tells when that one ended.
        auto time = stamps[c.id] = std::make_shared<std::atomic<uint64_t>>(0);
        endPass();
        [work addCompletedHandler:^(id<MTLCommandBuffer> done) {
            const double end = done.GPUEndTime>0 ? done.GPUEndTime : CACurrentMediaTime();
            *time = std::max<uint64_t>(uint64_t(end*1e9),1);
        }];
        [work commit];
        work = nil;
        return startWork();
    }
    stopCounting(c.id);
    if (c.what==GPU_COUNT_BEGIN) {
        counters[c.id] = {};
        counting.push_back(c.id);
        sameCounters = false;
    }
    return true;
}
static bool gpuCounted(GpuCounted &c) {
    c.pixels = c.high = 0;
    if (auto event = events.find(c.id); event!=events.end()) {
        if (work && event->second==workNumber) {
            endPass();
            [work commit];
            work = nil;
            if (!startWork()) return false;
        }
        c.ready = event->second<=finishedWork;
        return true;
    }
    if (auto stamp = stamps.find(c.id); stamp!=stamps.end()) {
        const uint64_t time = *stamp->second;
        c.ready = time!=0;
        c.pixels = uint32_t(time);
        c.high = uint32_t(time>>32);
        return true;
    }
    auto found = counters.find(c.id);
    c.ready = found==counters.end() || found->second.work<=finishedWork;
    if (!c.ready || found==counters.end()) return true;
    uint64_t sum = 0;
    for (auto &p : found->second.parts) sum += static_cast<const uint64_t *>(p.first.contents)[p.second];
    c.pixels = uint32_t(std::min<uint64_t>(sum,~0u));
    return true;
}

// Shader programs and the constants that draws read. Constants stay until changed.
static std::unordered_map<uint32_t,dxso::Program> &programs = *new std::unordered_map<uint32_t,dxso::Program>;
static struct { float floats[2][GPU_FLOAT_ROWS][4]; int32_t integers[2][GPU_INTEGER_ROWS][4]; uint32_t flags[2][GPU_FLAG_WORDS]; } registers;

static GpuLighting lighting;
static float worlds[GPU_WORLD_COUNT][16];
static id<MTLBuffer> worldMemory; // A copy for draws, or nil after a change

static bool gpuShader(const GpuShader &s) {
    if (programs.count(s.id)) return false;
    dxso::Program p;
    auto why = dxso::parse(reinterpret_cast<const uint32_t *>(&s+1),(s.head.size-sizeof s)/4,p);
    if (!why.empty() || p.vertex==(s.pixel!=0)) {
        fprintf(stderr,"LegacyMetal shader refused: %s\n",why.empty() ? "wrong stage" : why.c_str());
        return false;
    }
    programs.emplace(s.id,std::move(p));
    return true;
}
static bool gpuConstants(const GpuConstants &c) {
    if (c.kind==GPU_FLOATS) memcpy(registers.floats[c.pixel][c.first],&c+1,c.count*16);
    else if (c.kind==GPU_INTEGERS) memcpy(registers.integers[c.pixel][c.first],&c+1,c.count*16);
    else memcpy(&registers.flags[c.pixel][c.first],&c+1,c.count*4);
    return true;
}
static const dxso::Program *programFor(uint32_t id) {
    auto found = programs.find(id);
    return found==programs.end() ? nullptr : &found->second;
}

// Attribute numbers. A vertex shader names its inputs, the fixed pipeline has its own list.
enum { AT_POSITION=0, AT_DIFFUSE, AT_SPECULAR, AT_POINT_SIZE, AT_TEXCOORD, AT_NORMAL=12, AT_WEIGHTS, AT_INDICES, AT_POSITION2, AT_NORMAL2 };
static int attributeOf(const GpuElement &e, const dxso::Program *vertex) {
    const int usage = e.usage&255, index = e.usage>>8&255;
    if (vertex) {
        for (auto &d : vertex->declarations)
            if (d.reg.kind==dxso::INPUT && d.usage==usage && d.index==index) return d.reg.index;
        return -1;
    }
    switch (usage) {
        case dxso::USAGE_POSITION: case 9: // Also positions on the screen
            return index==1 && usage==dxso::USAGE_POSITION ? AT_POSITION2 : index ? -1 : AT_POSITION;
        case 1: return index ? -1 : AT_WEIGHTS;
        case 2: return index ? -1 : AT_INDICES;
        case dxso::USAGE_COLOR: return index<2 ? AT_DIFFUSE+index : -1;
        case 3: return index==1 ? AT_NORMAL2 : index ? -1 : AT_NORMAL;
        case dxso::USAGE_PSIZE: return index ? -1 : AT_POINT_SIZE;
        case dxso::USAGE_TEXCOORD: return index<8 ? AT_TEXCOORD+index : -1;
        default: return -1;
    }
}

// The kind of texture at each sampler, two bits each and zero for flat ones. What is bound
// decides, since model 1 shaders and the fixed pipeline do not say.
static uint32_t kindOf(const Texture &whole) {
    if (whole.shadow) return GPU_SHADOW;
    auto t = whole.base;
     return t.textureType==MTLTextureTypeCube ? GPU_CUBE : t.textureType==MTLTextureType3D ? GPU_VOLUME : GPU_FLAT_TEXTURE; }
static bool samples(const GpuDraw &d, const dxso::Program *pixel, int i) {
    return pixel ? pixel->samplers.count(i) : i<GPU_STAGES && (d.fixed.coord[i]&256);
}
static uint32_t kindsOf(const GpuDraw &d, const dxso::Program *pixel) {
    uint32_t kinds = 0;
    for (int i=0;i<GPU_SAMPLERS;i++) {
        if (!samples(d,pixel,i)) continue;
        auto found = textures.find(d.textures[i].id);
        uint32_t kind = found!=textures.end() ? kindOf(found->second) : pixel ? pixel->samplers.at(i) : 2;
        if (kind<GPU_FLAT_TEXTURE || kind>GPU_SHADOW) kind = GPU_FLAT_TEXTURE;
        kinds |= (kind-GPU_FLAT_TEXTURE)<<i*2;
    }
    return kinds;
}
// The same for the four of a vertex shader.
static uint32_t vertexKindsOf(const GpuDraw &d, const dxso::Program *vertex) {
    uint32_t kinds = 0;
    if (vertex) for (auto &x : vertex->samplers) {
        if (x.first>3) continue;
        auto found = textures.find(d.textures[GPU_SAMPLERS+x.first].id);
        const uint32_t kind = found!=textures.end() ? kindOf(found->second) : x.second;
        kinds |= (std::min(std::max(kind,2u),4u)-2)<<x.first*2;
    }
    return kinds;
}
// Where the second sampler of each border goes. Metal has sixteen places, and one without a place keeps a plain border.
static std::map<int,int> borderSlots(const GpuDraw &d, const dxso::Program *vertex, const dxso::Program *pixel, bool forVertex) {
    std::map<int,int> list;
    if (!d.fixed.borders) return list;
    auto used = [&](int i) { return forVertex ? vertex && vertex->samplers.count(i) : samples(d,pixel,i); };
    int slot = 0;
    for (int i=0;i<(forVertex ? 4 : GPU_SAMPLERS);i++) {
        if (!used(i) || !(d.fixed.borders>>(forVertex ? GPU_SAMPLERS+i : i)&1)) continue;
        while (slot<GPU_SAMPLERS && used(slot)) slot++;
        if (slot==GPU_SAMPLERS) break;
        list[i] = slot++;
    }
    return list;
}
static const char *typeOf(uint32_t kind) { return kind==GPU_CUBE ? "texturecube<float>" : kind==GPU_VOLUME ? "texture3d<float>" : kind==GPU_SHADOW ? "depth2d<float>" : "texture2d<float>"; }
static uint32_t kindAt(uint32_t kinds, int i) { return (kinds>>i*2&3)+GPU_FLAT_TEXTURE; }

// What the fixed pixel pipeline reads, and its code up to the color in "current".
static std::set<dxso::Semantic> fixedReads(const GpuFixed &f) {
    std::set<dxso::Semantic> list = {{dxso::USAGE_COLOR,0},{dxso::USAGE_COLOR,1}};
    for (int i=0;i<GPU_STAGES && (f.color[i]&255)>1;i++) if (f.coord[i]&256) list.insert({dxso::USAGE_TEXCOORD,i});
    return list;
}
static std::string fixedPixel(const GpuFixed &f, uint32_t kinds, const std::map<int,int> &borders) {
    std::string s = "float4 diffuse = saturate(in.v10_0), specular = saturate(in.v10_1), current = diffuse, temp = float4(0);\nfloat2 moved = 0;\nfloat brighter = 1;\n";
    for (unsigned i=0;i<GPU_STAGES && (f.color[i]&255)>1;i++) {
        const bool textured = f.coord[i]&256;
        auto n = std::to_string(i);
        s += "{\n";
        const uint32_t before = i ? f.color[i-1]&255 : 0;
        const bool moved = before==22 || before==23;
        if (textured) {
            const bool shadow = kindAt(kinds,i)==GPU_SHADOW, flat = shadow || kindAt(kinds,i)==GPU_FLAT_TEXTURE;
            const uint32_t count = f.coord[i]>>GPU_COORD_COUNT&7;
            std::string at = "in.v5_"+n+(flat ? ".xy" : ".xyz");
            if (f.coord[i]&GPU_COORD_DIVIDE) at = "("+at+"/in.v5_"+n+"."+"wxyzw"[count<5 ? count : 0]+")";
            if (moved && flat) at = "("+at+"+moved)";
            if (shadow) {
                const std::string by = f.coord[i]&GPU_COORD_DIVIDE ? std::string("/in.v5_")+n+"."+"wxyzw"[count<5 ? count : 0] : "";
                s += "float4 texel = float4(x"+n+".sample_compare(s"+n+","+at+",saturate(in.v5_"+n+".z"+by+")));\n";
                if (borders.count(int(i))) s += "texel = edged(texel,float4(x"+n+".sample_compare(e"+n+","+at+",saturate(in.v5_"+n+".z"+by+"))),float4(step(saturate(in.v5_"+n+".z"+by+"),l.borders["+n+"].r)));\n";
            } else {
                s += "float4 texel = x"+n+".sample(s"+n+","+at+",bias(c.bias["+n+"]));\n";
                if (borders.count(int(i))) s += "texel = edged(texel,x"+n+".sample(e"+n+","+at+",bias(c.bias["+n+"])),l.borders["+n+"]);\n";
            }
            // Texels of the key count nothing in a filtered color.
            if (f.coord[i]&GPU_COORD_KEYED) s += "if (texel.a<0.5f) discard_fragment();\ntexel = float4(texel.rgb/max(texel.a,0.5f),1);\n";
            if (before==23) s += "texel.rgb *= brighter;\n";
            // The stage before asked to have its color multiplied with this texture.
            if (before==17) s += "texel.rgb *= current.rgb;\n";
            if (i && (f.alpha[i-1]&255)==17) s += "texel.a *= current.a;\n";
        }
        if ((f.color[i]&255)==22 || (f.color[i]&255)==23) {
            // The next stage reads its texture at a place moved by this one.
            if (textured) s += "moved = texel.x*c.bump["+n+"].xy+texel.y*c.bump["+n+"].zw;\nbrighter = saturate(texel.z*c.light["+n+"].x+c.light["+n+"].y);\n";
            s += "}\n";
            continue;
        }
        // DOTPRODUCT3 writes all four channels. Otherwise a disabled alpha keeps the value.
        s += "float4 result = "+operation(f.color[i],i,textured)+";\n";
        if ((f.color[i]&255)!=24) s += "result.a = ("+((f.alpha[i]&255)>1 ? operation(f.alpha[i],i,textured) : std::string("current"))+").a;\n";
        s += std::string(f.coord[i]&512 ? "temp" : "current")+" = saturate(result);\n}\n";
    }
    if (f.flags&GPU_ADD_SPECULAR) s += "current.rgb = saturate(current.rgb+specular.rgb);\n";
    return s;
}

// Direct3D's lighting, one vertex at a time and in view space, where the viewer looks along +z.
template<class F> static std::string litVertex(const GpuFixed &f, F source) {
    std::string s = R"msl(
        float3 allAmbient = l.ambient.xyz, allDiffuse = 0, allSpecular = 0;
        for (int i=0;i<int(l.power.y);i++) {
            constant Light &s = l.lights[i];
            float3 to = -s.direction.xyz;
            float part = 1;
            if (s.fade.w<3) {
                float3 way = s.position.xyz-eye.xyz;
                float far = length(way);
                if (far>s.position.w) continue;
                to = far>0 ? way/far : float3(0);
                // Before Direct3D 7 a light faded by how much of its range was left.
                float left = (s.position.w-far)/s.position.w;
                part = s.cone.z!=0 ? max(s.fade.x+s.fade.y*left+s.fade.z*left*left,0.0f) : 1/max(s.fade.x+s.fade.y*far+s.fade.z*far*far,1e-9f);
                if (s.fade.w==2) {
                    float inside = dot(-to,s.direction.xyz);
                    if (inside<=s.cone.y) part = 0;
                    else if (inside<s.cone.x) part *= pow((inside-s.cone.y)/(s.cone.x-s.cone.y),s.direction.w);
                }
            }
            allAmbient += s.ambient.xyz*part;
            float facing = dot(n,to);
            if (facing<=0) continue;
            allDiffuse += s.diffuse.xyz*facing*part;
    )msl";
    if (f.flags&GPU_LIT_SPECULAR) {
        s += std::string("float3 viewer = ")+(f.flags&GPU_LOCAL_VIEWER ? "-normalize(eye.xyz)" : "float3(0,0,-1)")+";\n";
        s += "float shine = dot(n,normalize(to+viewer));\nif (shine>0) allSpecular += s.specular.xyz*part*pow(shine,l.power.x);\n";
    }
    s += "}\nfloat4 own = "+source(0,"l.diffuse")+";\n";
    s += "float4 madeDiffuse = saturate(float4("+source(3,"l.emissive")+".xyz+"+source(1,"l.materialAmbient")+".xyz*allAmbient+own.xyz*allDiffuse,own.w));\n";
    s += "float4 madeSpecular = saturate(float4("+source(2,"l.specular")+".xyz*allSpecular,0));\n";
    return s;
}
// The coordinate of one stage: from the vertex or generated, then transformed.
static std::string fixedCoordinate(const GpuFixed &f, int stage, const std::string &own, int given) {
    const uint32_t source = f.coord[stage]>>GPU_COORD_SOURCE&7, count = f.coord[stage]>>GPU_COORD_COUNT&7;
    const bool changed = count && !(f.flags&GPU_PRETRANSFORMED);
    std::string v = own;
    if (source==1) v = "float4(n,1)";
    else if (source==2) v = "float4(eye.xyz,1)";
    else if (source==3) v = "float4(reflect(normalize(eye.xyz),n),1)";
    else if (source==4) v = "sphere(reflect(normalize(eye.xyz),n))";
    // Direct3D puts a one after the last value and not always at the end.
    else if (changed && given==1) v = "float4(("+own+").x,1,0,0)";
    else if (changed && given==2) v = "float4(("+own+").xy,1,0)";
    return changed ? "l.textures["+std::to_string(stage)+"]*"+v : v;
}

static id<MTLLibrary> compiled(std::string s) {
    // The member name constant is reserved.
    for (size_t at=0;(at=s.find("c.constant[",at))!=std::string::npos;) s.replace(at,11,"c.constants[");
    NSError *problem = nil;
    auto made = [device newLibraryWithSource:@(s.c_str()) options:nil error:&problem];
    if (!made) fprintf(stderr,"LegacyMetal shader failed: %s\n%s\n",problem.localizedDescription.UTF8String,s.c_str());
    return made;
}

// Both stages of a draw in one library.
static std::string fogFactor(uint32_t mode, const std::string &distance) {
    return mode==1 ? "exp(-c.fog.z*"+distance+")" : mode==2 ? "exp(-pow(c.fog.z*"+distance+",2))" :
           "(c.fog.y==c.fog.x ? step("+distance+",c.fog.y) : (c.fog.y-"+distance+")/(c.fog.y-c.fog.x))";
}
// With a capture the vertex function writes its outputs into a buffer and nothing is drawn.
static id<MTLLibrary> shadersFor(const GpuDraw &d, const dxso::Program *vertex, const dxso::Program *pixel, uint32_t kinds, uint32_t vertexKinds, const GpuProcess *capture=nullptr) {
    const auto &f = d.fixed;
    std::string key(reinterpret_cast<const char *>(&f),sizeof f);
    std::map<int,const char *> types;
    for (uint32_t i=0;i<d.elementCount;i++) {
        const int at = attributeOf(d.elements[i],vertex);
        if (at>=0) types[at] = fetches[d.elements[i].type].type;
    }
    for (auto &t : types) (key += char(t.first)) += t.second[0];
    // A texture transform fills missing values by how many there are.
    int given[8] = {};
    for (uint32_t i=0;i<d.elementCount && !vertex;i++) {
        const int at = attributeOf(d.elements[i],vertex)-AT_TEXCOORD;
        if (at>=0 && at<8) given[at] = d.elements[i].type<4 ? int(d.elements[i].type)+1 : 4;
    }
    for (int i=0;i<GPU_STAGES;i++) if (f.coord[i]>>GPU_COORD_COUNT&7) key += char('0'+given[f.coord[i]&7]);
    const uint32_t blend = vertex ? 0 : f.flags>>GPU_BLEND&7;
    bool smallIndices = false; // Fetched as parts of one
    for (uint32_t i=0;i<d.elementCount && blend;i++)
        if (attributeOf(d.elements[i],vertex)==AT_INDICES) key += (smallIndices = d.elements[i].type==4 || d.elements[i].type==8) ? 's' : 'w';
    const bool points = d.primitive==1 && !capture;
    // Colors that both the shader writes and the pass takes.
    uint32_t colors = 0;
    for (int i=0;i<4;i++) if (d.targets[i].id && (pixel ? pixel->colors : 1)>>i&1) colors |= 1u<<i;
    const bool depthOut = pixel && pixel->writesDepth && d.depth.id;
    const uint32_t ids[] = {d.vertexShader,d.pixelShader,points,colors,depthOut,kinds,vertexKinds};
    key.append(reinterpret_cast<const char *>(ids),sizeof ids);
    if (capture) key.append(reinterpret_cast<const char *>(capture->usages),capture->outputs*4);
    if (capture && capture->target) {
        key.append(reinterpret_cast<const char *>(&capture->stride),4);
        key.append(reinterpret_cast<const char *>(capture->stored),capture->stores*sizeof *capture->stored);
    }
    auto found = shaders.find(key);
    if (found!=shaders.end()) return found->second;
    auto &made = shaders[key]; // A failure is remembered and not tried again

    const auto borders = capture ? std::map<int,int>() : borderSlots(d,vertex,pixel,false), vertexBorders = borderSlots(d,vertex,pixel,true);
    dxso::Program typed;
    if (pixel) {
        typed = *pixel;
        for (auto &x : typed.samplers) x.second = int(kindAt(kinds,x.first));
        for (int i=0;i<GPU_STAGES;i++) if (f.coord[i]&GPU_COORD_DIVIDE) typed.divides[i] = "wxyzw"[std::min(f.coord[i]>>GPU_COORD_COUNT&7,4u)];
        for (auto &b : borders) typed.bordered.insert(b.first);
        pixel = &typed;
    }
    dxso::Program typedVertex;
    if (vertex && !vertex->samplers.empty()) {
        typedVertex = *vertex;
        for (auto &x : typedVertex.samplers) x.second = int(kindAt(vertexKinds,x.first&3));
        for (auto &b : vertexBorders) typedVertex.bordered.insert(b.first);
        vertex = &typedVertex;
    }
    std::string error;
    auto wanted = pixel ? dxso::readsOf(*pixel) : fixedReads(f);
    const uint32_t table = f.flags>>GPU_FOG_TABLE&3, vertexFog = f.flags>>GPU_FOG_VERTEX&3;
    const bool fog = f.flags&GPU_FOG;
    if (fog && !table) wanted.insert({dxso::USAGE_FOG,0});
    if (capture) {
        wanted.clear();
        for (uint32_t i=0;i<capture->outputs;i++) {
            const dxso::Semantic w = {int(capture->usages[i]&255),int(capture->usages[i]>>8)};
            if ((w.usage!=dxso::USAGE_POSITION && w.usage!=dxso::USAGE_PSIZE) || w.index) wanted.insert(w);
        }
    }
    std::string stored; // The end of a capture
    const std::string result = capture ? std::string("vertex void vs(uint number [[vertex_id]], constant uint &first [[buffer(5)]], ")+
        (capture->target ? "device uint *into [[buffer(6)]], constant float *screen [[buffer(24)]], " : "device float4 *stored [[buffer(6)]], ") : "vertex Made vs(";
    auto store = [&](const std::string &pointSize) {
        const auto n = std::to_string(capture->outputs);
        for (uint32_t i=0;i<capture->outputs;i++) {
            const dxso::Semantic w = {int(capture->usages[i]&255),int(capture->usages[i]>>8)};
            stored += (capture->target ? "float4 r"+std::to_string(i) : "stored[(number-first)*"+n+"+"+std::to_string(i)+"]")+" = "+(w.index ? "out."+w.name() : w.usage==dxso::USAGE_POSITION ? "out.position" :
                      w.usage==dxso::USAGE_PSIZE ? "float4("+pointSize+")" : "out."+w.name())+";\n";
        }
        if (!capture->target) return;
        stored += "device uint *at = into+(number-first)*"+std::to_string(capture->stride/4)+";\n";
        for (uint32_t i=0;i<capture->stores;i++) {
            const auto &p = capture->stored[i];
            stored += "{ float4 v = r"+std::to_string(p.output)+";\n";
            if (p.screen) stored += "float w = v.w!=0 ? 1/v.w : 1;\nv = float4(screen[0]+(v.x*w+1)*screen[2],screen[1]+(1-v.y*w)*screen[3],screen[4]+v.z*w*screen[5],w);\n";
            if (p.fog) stored += "v.w = r"+std::to_string(p.fog-1)+".x;\n";
            if (p.type==4) stored += "uint4 c = uint4(floor(saturate(v)*255+0.5f));\nat["+std::to_string(p.offset/4)+"] = c.z|c.y<<8|c.x<<16|c.w<<24;\n";
            else for (uint32_t n=0;n<=p.type;n++) stored += "at["+std::to_string(p.offset/4+n)+"] = as_type<uint>(v."+"xyzw"[n]+");\n";
            stored += "}\n";
        }
    };
    std::string s = R"msl(
        #include <metal_stdlib>
        using namespace metal;
        struct Constants { float4x4 transform; float4 factor; float2 origin, half_, size; float alphaRef, pointSize, bias[16];
                           float4 constants[8], bump[8]; float2 light[8]; float4 fogColor, fog, eyeDepth, depthBias; };
        struct Light { float4 diffuse, specular, ambient, position, direction, fade, cone; };
        struct Lighting { float4x4 view; float4 normal[3]; float4x4 textures[8]; float4 ambient, diffuse, materialAmbient, specular, emissive,
                          power, points, pointScale, planes[6], borders[20]; uint stipple[32]; Light lights[8]; };
        static float4 sphere(float3 r) { float m = 2*length(float3(r.xy,r.z-1)); return float4(m>0 ? r.xy/m+0.5f : float2(0.5f),0,1); }
        // The same sample with a black and a white border. What differs is the part of the border.
        static float4 edged(float4 a, float4 b, float4 color) { return a+(b-a)*color; }
        static float3 mirrored(float3 n, float3 e) { return 2*dot(n,e)/dot(n,n)*n-e; }
        // Three values of ten bits. The two bits that are left mean nothing.
        typedef float4 wholeTen;
        typedef float4 normalTen;
        struct In {)msl";
    for (auto &t : types) s += std::string(" ")+t.second+" a"+std::to_string(t.first)+" [[attribute("+std::to_string(t.first)+")]];";
    s += " };\nstruct Out { float4 position [[position, invariant]];";
    for (auto &w : wanted) s += " float4 "+w.name()+(f.flags&GPU_FLAT && w.usage==dxso::USAGE_COLOR ? " [[flat]];" : ";");
    s += " };\n";
    const uint32_t planes = f.flags>>GPU_PLANES&7;
    const bool extra = f.flags&GPU_LIGHTING_USED;
    s += "struct Made { float4 position [[position, invariant]];";
    for (auto &w : wanted) s += " float4 "+w.name()+(f.flags&GPU_FLAT && w.usage==dxso::USAGE_COLOR ? " [[flat]];" : ";");
    if (points) s += " float size [[point_size]];";
    if (planes) s += " float clip [[clip_distance]] ["+std::to_string(planes)+"];";
    s += " };\n";
    const std::string lightingOf = extra ? ", constant Lighting &l [[buffer(4)]]" : "";
    const std::string registersOf = ", constant float4 *k [[buffer(1)]], constant int4 *ki [[buffer(2)]], constant uint *kb [[buffer(3)]]";
    auto value = [&](int at, const char *missing) {
        if (!types.count(at)) return std::string(missing);
        const std::string name = "in.a"+std::to_string(at);
        return types[at][0]=='w' ? "float4(round("+name+".xyz*1023),1)" : types[at][0]=='n' ? "float4("+name+".xyz,1)" : "float4("+name+")";
    };

    if (vertex) {
        std::string sampled;
        for (auto &x : vertex->samplers) {
            auto n = std::to_string(x.first);
            if (x.first>3) error = "a vertex sampler beyond the last one";
            sampled += std::string(", ")+typeOf(x.second)+" x"+n+" [[texture("+n+")]], sampler s"+n+" [[sampler("+n+")]]";
        }
        for (auto &b : vertexBorders) sampled += ", sampler e"+std::to_string(b.first)+" [[sampler("+std::to_string(b.second)+")]]";
        std::map<int,std::string> inputs;
        for (auto &t : types) inputs[t.first] = value(t.first,"");
        s += dxso::constantAt(*vertex)+result+(types.empty() ? "" : "In in [[stage_in]], ")+"constant Constants &c [[buffer(0)]]"+registersOf+lightingOf+sampled+") {\nMade out;\n";
        s += dxso::vertexBody(*vertex,inputs,error)+"out.position = oPos;\n";
        for (auto &w : wanted) s += "out."+w.name()+" = "+dxso::valueOf(*vertex,w)+";\n";
        if (capture) store("oPts.x");
        if (points) s += extra ? "out.size = clamp(oPts.x,l.points.x,l.points.y);\n" : "out.size = max(oPts.x,1.0f);\n";
    } else {
        s += result+"In in [[stage_in]], constant Constants &c [[buffer(0)]]"+lightingOf+(blend && blend!=GPU_TWEEN ? ", constant float4x4 *worlds [[buffer(7)]]" : "")+") {\nMade out;\n";
        s += "float4 p = "+value(AT_POSITION,"float4(0,0,0,1)")+";\nfloat3 raw = "+value(AT_NORMAL,"float4(0)")+".xyz;\n(void)raw;\n";
        if (blend==GPU_TWEEN) {
            if (types.count(AT_POSITION2)) s += "p.xyz = mix(p.xyz,"+value(AT_POSITION2,"")+".xyz,l.power.z);\n";
            if (types.count(AT_NORMAL2)) s += "raw = mix(raw,"+value(AT_NORMAL2,"")+".xyz,l.power.z);\n";
        } else if (blend) {
            // The last matrix gets what the weights leave. Everything after this is in the world.
            s += "float4 weights = "+value(AT_WEIGHTS,"float4(0)")+", place = 0;\nfloat3 turned = 0;\nfloat left = 1;\n";
            s += std::string("int4 which = ")+(!(f.flags&GPU_BLEND_INDEXED) ? "int4(0,1,2,3)" : !types.count(AT_INDICES) ? "int4(0)" :
                 "clamp(int4("+value(AT_INDICES,"")+(smallIndices ? "*255" : "")+"+0.5f),0,255)")+";\n";
            for (uint32_t i=0;i<blend;i++) {
                const auto n = std::string(1,"xyzw"[i]), by = i+1<blend ? "weights."+n : std::string("left");
                s += "{ constant float4x4 &m = worlds[which."+n+"]; place += "+by+"*(m*float4(p.xyz,1)); turned += "+by+"*(float3x3(m[0].xyz,m[1].xyz,m[2].xyz)*raw); }\n";
                if (i+1<blend) s += "left -= weights."+n+";\n";
            }
            s += "p = float4(place.xyz,1);\nraw = turned;\n";
        }
        if (f.flags&GPU_PRETRANSFORMED)
            s += "float w = p.w ? 1/p.w : 1;\nfloat2 at = (p.xy-c.origin)/c.size*2-1;\nout.position = float4(float2(at.x,-at.y)*w,p.z*w,w);\n";
        else s += "out.position = c.transform*float4(p.xyz,1);\n";
        const bool lit = f.flags&GPU_LIT;
        if (extra) {
            s += "float4 eye = l.view*float4(p.xyz,1);\nfloat3 n = float3(dot(l.normal[0].xyz,raw),dot(l.normal[1].xyz,raw),dot(l.normal[2].xyz,raw));\n";
            if (f.flags&GPU_NORMALIZE) s += "n = dot(n,n)>0 ? normalize(n) : n;\n";
        }
        if (lit) s += litVertex(f,[&](int which, const char *material) {
            const uint32_t from = f.flags>>(GPU_SOURCES+which*2)&3;
            return from && types.count(AT_DIFFUSE+from-1) ? value(AT_DIFFUSE+from-1,"") : std::string(material);
        });
        for (auto &w : wanted) {
            std::string v = "float4(0)";
            if (w.usage==dxso::USAGE_COLOR && w.index<2) v = value(AT_DIFFUSE+w.index,w.index ? "float4(0)" : "float4(1)");
            if (w.usage==dxso::USAGE_COLOR && w.index<2 && lit) v = w.index ? "madeSpecular" : "madeDiffuse";
            if (w.usage==dxso::USAGE_TEXCOORD && w.index<8) v = fixedCoordinate(f,w.index,value(AT_TEXCOORD+(f.coord[w.index]&7),"float4(0)"),given[f.coord[w.index]&7]);
            if (w.usage==dxso::USAGE_FOG && !w.index)
                v = !vertexFog || (f.flags&GPU_PRETRANSFORMED) ? "float4("+value(AT_SPECULAR,"float4(0)")+".w)"
                    : "float4("+fogFactor(vertexFog,f.flags&GPU_RANGE_FOG ? "length(eye.xyz)" : "abs(dot(float4(p.xyz,1),c.eyeDepth))")+")";
            s += "out."+w.name()+" = "+v+";\n";
        }
        if (points || capture) {
            std::string size = types.count(AT_POINT_SIZE) ? "float(in.a3.x)" : "c.pointSize";
            if (f.flags&GPU_POINT_SCALE) s += "float far = length(eye.xyz);\n";
            if (f.flags&GPU_POINT_SCALE) size = "("+size+"*l.points.z*rsqrt(max(l.pointScale.x+l.pointScale.y*far+l.pointScale.z*far*far,1e-12f)))";
            if (capture) store(size);
            else s += "out.size = "+(extra ? "clamp("+size+",l.points.x,l.points.y)" : "max("+size+",1.0f)")+";\n";
        }
    }
    if (capture) {
        s += stored+"}\n";
        if (!error.empty()) {
            fprintf(stderr,"LegacyMetal shader not translated: %s\n",error.c_str());
            return nil;
        }
        return made = compiled(s);
    }
    for (uint32_t i=0;i<planes;i++) s += "out.clip["+std::to_string(i)+"] = dot(l.planes["+std::to_string(i)+"],out.position);\n";
    // Pixel centers are at whole numbers in Direct3D 9 and halfway in Metal. The shift is a
    // little less than half a pixel, so that edges on a center fall to the same side.
    s += "out.position.xy += c.half_*out.position.w;\nout.position.z += c.depthBias.x*out.position.w;\nreturn out;\n}\n";
    s += "struct Colors {";
    for (int i=0;i<4;i++) if (colors>>i&1) s += " float4 c"+std::to_string(i)+" [[color("+std::to_string(i)+")]];";
    if (depthOut) s += " float depth [[depth(any)]];";
    if (f.masked) s += " uint samples [[sample_mask]];";
    s += " };\n";
    const char *returned = colors || depthOut || f.masked ? "Colors" : "void";

    // Both stages may define it, each with its own constants.
    if (pixel) s += "#define constantAt pixelConstantAt\n"+dxso::constantAt(*pixel);
    s += std::string("fragment ")+returned+" fs(Out in [[stage_in]], constant Constants &c [[buffer(0)]]"+registersOf;
    if (!borders.empty() || (f.borders&GPU_STIPPLE)) s += ", constant Lighting &l [[buffer(4)]]";
    for (auto &b : borders) s += ", sampler e"+std::to_string(b.first)+" [[sampler("+std::to_string(b.second)+")]]";
    // A sprite shows the whole texture, whatever coordinates its point has.
    std::string sprite;
    if (points && f.flags&GPU_POINT_SPRITE) {
        s += ", float2 spot [[point_coord]]";
        for (auto &w : wanted) if (w.usage==dxso::USAGE_TEXCOORD) sprite += "in."+w.name()+" = float4(spot,0,1);\n";
    }
    if (pixel) {
        if (pixel->readsFace) s += ", bool front [[front_facing]]";
        for (auto &x : pixel->samplers) {
            auto n = std::to_string(x.first);
            s += std::string(", ")+typeOf(x.second)+" x"+n+" [[texture("+n+")]], sampler s"+n+" [[sampler("+n+")]]";
        }
        s += ") {\n"+sprite;
        if (pixel->readsFace) s += "float face = front ? 1.0 : -1.0;\n";
        s += dxso::pixelBody(*pixel,error)+"float4 current = oC[0];\n";
    } else {
        for (unsigned i=0;i<GPU_STAGES && (f.color[i]&255)>1;i++) if (f.coord[i]&256) {
            auto n = std::to_string(i);
            const uint32_t kind = kindAt(kinds,int(i));
            s += std::string(", ")+typeOf(kind)+" x"+n+" [[texture("+n+")]], sampler s"+n+" [[sampler("+n+")]]";
        }
        s += ") {\n"+sprite+fixedPixel(f,kinds,borders);
    }
    if (f.borders&GPU_STIPPLE) s += "{ uint2 at = uint2(in.position.xy)&31; if (!(l.stipple[at.y]>>(31-at.x)&1)) discard_fragment(); }\n";
    // Sixteen steps in a square of four by four pixels
    if (f.borders&GPU_STIPPLE_ALPHA) s += "{ const float order[16] = {0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5}; uint2 at = uint2(in.position.xy)&3;\n"
        "if (saturate(current.a)<=(order[at.y*4+at.x]+0.5f)/16) discard_fragment(); }\n";
    static const char *const passes[] = {"","false","a<r","a==r","a<=r","a>r","a!=r","a>=r"};
    if (f.alphaTest && f.alphaTest<8)
        s += std::string("{ float a = round(saturate(current.a)*255), r = c.alphaRef; if (!(")+passes[f.alphaTest]+")) discard_fragment(); }\n";
    if (fog) s += "current.rgb = mix(c.fogColor.rgb,current.rgb,saturate("+
        (table ? fogFactor(table,f.flags&GPU_FOG_W ? "(1/in.position.w)" : "in.position.z") : std::string("in.v11_0.x"))+"));\n";
    if (colors || depthOut || f.masked) {
        s += "Colors made;\n";
        if (f.masked) s += "made.samples = as_type<uint>(c.depthBias.y);\n";
        for (int i=0;i<4;i++) if (colors>>i&1) s += "made.c"+std::to_string(i)+" = "+(i ? "oC["+std::to_string(i)+"]" : std::string("current"))+";\n";
        if (depthOut) s += "made.depth = oDepth.x;\n";
        s += "return made;\n";
    }
    s += "}\n";
    if (!error.empty()) {
        fprintf(stderr,"LegacyMetal shader not translated: %s\n",error.c_str());
        return nil;
    }
    return made = compiled(s);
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
static MTLVertexDescriptor *layoutFor(const GpuDraw &d, const dxso::Program *vertex) {
    auto layout = [MTLVertexDescriptor vertexDescriptor];
    for (uint32_t i=0;i<d.elementCount;i++) {
        const auto &e = d.elements[i];
        const int at = attributeOf(e,vertex);
        if (at<0) continue;
        const uint32_t stride = d.streams[e.stream].stride;
        layout.attributes[at].format = fetches[e.type].format;
        layout.attributes[at].offset = e.offset;
        layout.attributes[at].bufferIndex = STREAM_SLOT+e.stream;
        auto slot = layout.layouts[STREAM_SLOT+e.stream];
        slot.stride = stride ? stride : 256;
        // Without a stride every vertex reads the same one.
        slot.stepFunction = stride ? MTLVertexStepFunctionPerVertex : MTLVertexStepFunctionConstant;
        slot.stepRate = stride ? 1 : 0;
        if (const uint32_t step = d.streams[e.stream].step; step && stride) {
            slot.stepFunction = MTLVertexStepFunctionPerInstance;
            slot.stepRate = step;
        }
    }
    return layout;
}
static id<MTLRenderPipelineState> pipelineFor(const GpuDraw &d, const MTLPixelFormat (&formats)[5], uint32_t samples, const dxso::Program *vertex, const dxso::Program *pixel, uint32_t kinds, uint32_t vertexKinds) {
    // Everything that Metal bakes into a pipeline.
    std::string key(reinterpret_cast<const char *>(&d.fixed),sizeof d.fixed);
    auto add = [&](const void *p, size_t n) { key.append(static_cast<const char *>(p),n); };
    add(d.elements,d.elementCount*sizeof *d.elements);
    for (uint32_t i=0;i<d.elementCount;i++) add(&d.streams[d.elements[i].stream].stride,8);
    if (d.blend[0]) add(d.blend,sizeof d.blend);
    const uint32_t rest[] = {d.primitive==1,d.vertexShader,d.pixelShader,kinds,samples,vertexKinds};
    add(rest,sizeof rest);
    add(formats,sizeof formats);
    add(d.masks,sizeof d.masks);
    auto found = drawPipelines.find(key);
    if (found!=drawPipelines.end()) return found->second;

    auto library = shadersFor(d,vertex,pixel,kinds,vertexKinds);
    if (!library) return drawPipelines[key] = nil;
    auto desc = [MTLRenderPipelineDescriptor new];
    desc.vertexFunction = [library newFunctionWithName:@"vs"];
    desc.fragmentFunction = [library newFunctionWithName:@"fs"];
    desc.vertexDescriptor = layoutFor(d,vertex);
    for (int i=0;i<4;i++) {
        if (formats[i]==MTLPixelFormatInvalid) continue;
        auto color = desc.colorAttachments[i];
        color.pixelFormat = formats[i];
        // Targets that the shader does not write keep what they hold.
        const uint32_t mask = (pixel ? pixel->colors : 1)>>i&1 ? d.masks[i] : 0;
        color.writeMask = (mask&1 ? MTLColorWriteMaskRed : 0) | (mask&2 ? MTLColorWriteMaskGreen : 0) |
                          (mask&4 ? MTLColorWriteMaskBlue : 0) | (mask&8 ? MTLColorWriteMaskAlpha : 0);
        // Metal cannot blend 32-bit floats on every device, and neither could the cards of the time.
        const bool wide = formats[i]==MTLPixelFormatR32Float || formats[i]==MTLPixelFormatRG32Float || formats[i]==MTLPixelFormatRGBA32Float;
        if (!d.blend[0] || wide) continue;
        color.blendingEnabled = YES;
        color.sourceRGBBlendFactor = blendFactor(d.blend[1],false);
        color.destinationRGBBlendFactor = blendFactor(d.blend[2],false);
        color.rgbBlendOperation = blendOperation(d.blend[3]);
        color.sourceAlphaBlendFactor = blendFactor(d.blend[4],true);
        color.destinationAlphaBlendFactor = blendFactor(d.blend[5],true);
        color.alphaBlendOperation = blendOperation(d.blend[6]);
    }
    desc.rasterSampleCount = samples;
    desc.depthAttachmentPixelFormat = formats[4];
    if (formats[4]==MTLPixelFormatDepth32Float_Stencil8) desc.stencilAttachmentPixelFormat = formats[4];
    NSError *error = nil;
    auto made = [device newRenderPipelineStateWithDescriptor:desc error:&error];
    if (!made) NSLog(@"LegacyMetal %@",error);
    return drawPipelines[key] = made;
}

static std::map<std::string,id<MTLDepthStencilState>> &depthStates = *new std::map<std::string,id<MTLDepthStencilState>>;
static id<MTLDepthStencilState> depthStateFor(const GpuDepth &d, MTLPixelFormat format) {
    GpuDepth k = d;
    k.reference = 0;
    k.slope = 0;
    if (format==MTLPixelFormatInvalid) k = {};
    if (format!=MTLPixelFormatDepth32Float_Stencil8) k.stencil = 0;
    auto &made = depthStates[std::string(reinterpret_cast<const char *>(&k),sizeof k)];
    if (made) return made;
    // Both sides number comparisons and operations alike, one apart.
    auto compare = [](uint32_t c) { return c>=1 && c<=8 ? MTLCompareFunction(c-1) : MTLCompareFunctionAlways; };
    auto operation = [](uint32_t o) { return o>=1 && o<=8 ? MTLStencilOperation(o-1) : MTLStencilOperationKeep; };
    auto desc = [MTLDepthStencilDescriptor new];
    desc.depthCompareFunction = k.test ? compare(k.compare) : MTLCompareFunctionAlways;
    desc.depthWriteEnabled = k.test && k.write;
    if (k.stencil) for (int i=0;i<2;i++) {
        const uint32_t *from = i ? k.back : k.front;
        auto side = [MTLStencilDescriptor new];
        side.stencilCompareFunction = compare(from[0]);
        side.stencilFailureOperation = operation(from[1]);
        side.depthFailureOperation = operation(from[2]);
        side.depthStencilPassOperation = operation(from[3]);
        side.readMask = k.readMask;
        side.writeMask = k.writeMask;
        if (i) desc.backFaceStencil = side;
        else desc.frontFaceStencil = side;
    }
    return made = [device newDepthStencilStateWithDescriptor:desc];
}
static id<MTLBuffer> inlineData(const uint8_t *from, uint32_t size) {
    return [device newBufferWithBytes:from length:size options:MTLResourceStorageModeShared];
}
// The memory of every stream that the draw reads.
static bool streamsOf(const GpuDraw &d, id<MTLBuffer> __strong (&bound)[GPU_STREAMS]) {
    auto vertices = reinterpret_cast<const uint8_t *>(&d+1);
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
    return true;
}
// Metal takes up to 4 KB directly.
static void setVertexRows(id<MTLRenderCommandEncoder> pass, const void *from, NSUInteger size, NSUInteger slot) {
    if (size<=4096) [pass setVertexBytes:from length:size atIndex:slot];
    else [pass setVertexBuffer:[device newBufferWithBytes:from length:size options:MTLResourceStorageModeShared] offset:0 atIndex:slot];
}
// Everything that the vertex side reads, apart from the pipeline.
static void setVertexSide(id<MTLRenderCommandEncoder> pass, const GpuDraw &d, const dxso::Program *vertex, uint32_t vertexKinds, id<MTLBuffer> __strong (&bound)[GPU_STREAMS]) {
    [pass setVertexBytes:&d.uniforms length:sizeof d.uniforms atIndex:0];
    for (unsigned i=0;i<GPU_STREAMS;i++) if (bound[i]) [pass setVertexBuffer:bound[i] offset:d.streams[i].offset atIndex:STREAM_SLOT+i];
    if (const uint32_t blend = vertex ? 0 : d.fixed.flags>>GPU_BLEND&7; blend && blend!=GPU_TWEEN) {
        if (!worldMemory) worldMemory = [device newBufferWithBytes:worlds length:sizeof worlds options:MTLResourceStorageModeShared];
        [pass setVertexBuffer:worldMemory offset:0 atIndex:7];
    }
    if (d.fixed.flags&GPU_LIGHTING_USED) [pass setVertexBytes:lighting.view length:sizeof lighting-sizeof lighting.head atIndex:4];
    if (vertex) {
        if (vertex->constants) setVertexRows(pass,registers.floats[0],vertex->constants*16,1);
        if (vertex->usesIntegers) setVertexRows(pass,registers.integers[0],vertex->processor() ? sizeof registers.integers[0] : 256,2);
        if (vertex->usesFlags) [pass setVertexBytes:registers.flags[0] length:sizeof registers.flags[0] atIndex:3];
    }
    if (vertex) for (auto &x : vertex->samplers) {
        const auto &from = d.textures[GPU_SAMPLERS+x.first];
        auto found = textures.find(from.id);
        [pass setVertexTexture:found!=textures.end() ? found->second.sampled : blackTexture(int(kindAt(vertexKinds,x.first))) atIndex:x.first];
        [pass setVertexSamplerState:samplerFor(from.sampler,false) atIndex:x.first];
    }
    for (auto &b : borderSlots(d,vertex,nullptr,true))
        [pass setVertexSamplerState:samplerFor((d.textures[GPU_SAMPLERS+b.first].sampler&~(3u<<24))|2u<<24,false) atIndex:b.second];
}
static bool gpuProcess(GpuProcess &p) {
    const GpuDraw &d = p.draw;
    auto vertex = programFor(d.vertexShader);
    if (d.vertexShader && (!vertex || !vertex->vertex)) return false;
    const uint32_t vertexKinds = vertexKindsOf(d,vertex);
    std::string key = "process";
    auto add = [&](const void *p, size_t n) { key.append(static_cast<const char *>(p),n); };
    add(&d.fixed,sizeof d.fixed);
    add(d.elements,d.elementCount*sizeof *d.elements);
    for (uint32_t i=0;i<d.elementCount;i++) add(&d.streams[d.elements[i].stream].stride,8);
    add(&d.vertexShader,4);
    add(&vertexKinds,4);
    add(p.usages,p.outputs*4);
    if (p.target) {
        add(&p.stride,4);
        add(p.stored,p.stores*sizeof *p.stored);
    }
    auto found = drawPipelines.find(key);
    if (found==drawPipelines.end()) {
        id<MTLRenderPipelineState> made = nil;
        if (auto library = shadersFor(d,vertex,nullptr,0,vertexKinds,&p)) {
            auto desc = [MTLRenderPipelineDescriptor new];
            desc.vertexFunction = [library newFunctionWithName:@"vs"];
            desc.vertexDescriptor = layoutFor(d,vertex);
            desc.rasterizationEnabled = NO;
            NSError *error = nil;
            made = [device newRenderPipelineStateWithDescriptor:desc error:&error];
            if (!made) NSLog(@"LegacyMetal %@",error);
        }
        found = drawPipelines.emplace(key,made).first;
    }
    id<MTLBuffer> bound[GPU_STREAMS] = {};
    if (!found->second || !streamsOf(d,bound)) return false;
    const NSUInteger size = NSUInteger(d.count)*p.outputs*16;
    auto target = buffers.find(p.target);
    if (p.target && (target==buffers.end() || p.start+uint64_t(d.count)*p.stride>target->second.data.length)) return false;
    auto stored = p.target ? target->second.data : [device newBufferWithLength:size options:MTLResourceStorageModeShared];
    if (!stored) return false;
    endPass();
    // Nothing is drawn, so the pass has a size and no picture.
    auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
    desc.renderTargetWidth = desc.renderTargetHeight = 1;
    desc.defaultRasterSampleCount = 1;
    auto encoder = [work renderCommandEncoderWithDescriptor:desc];
    if (!encoder) return false;
    [encoder setRenderPipelineState:found->second];
    setVertexSide(encoder,d,vertex,vertexKinds,bound);
    [encoder setVertexBytes:&d.first length:4 atIndex:5];
    [encoder setVertexBuffer:stored offset:p.start atIndex:6];
    [encoder setVertexBytes:p.screen length:sizeof p.screen atIndex:24];
    [encoder drawPrimitives:MTLPrimitiveTypePoint vertexStart:d.first vertexCount:d.count];
    [encoder endEncoding];
    if (p.target) {
        target->second.used = target->second.written = workNumber;
        return true;
    }
    if (!finishWork()) return false;
    memcpy(&p+1,stored.contents,size);
    return startWork();
}
static bool gpuDraw(const GpuDraw &d) {
    id<MTLTexture> attached[5] = {};
    MTLPixelFormat formats[5] = {};
    static_assert(MTLPixelFormatInvalid==0);
    NSUInteger density = 0; // Samples for each pixel
    for (int i=0;i<5;i++) {
        const GpuPlace &p = i<4 ? d.targets[i] : d.depth;
        if (!p.id) continue;
        auto found = textures.find(p.id);
        if (found==textures.end()) return false;
        auto t = attached[i] = i<4 && d.srgb ? encodedOf(found->second) : found->second.base;
        const uint32_t level = p.level&255;
        if (level>=t.mipmapLevelCount || p.level>>8>=(t.textureType==MTLTextureTypeCube ? 6u : 1u) || !(t.usage&MTLTextureUsageRenderTarget) ||
            !inside_box(d.scissor,uint32_t(std::max<NSUInteger>(t.width>>level,1)),uint32_t(std::max<NSUInteger>(t.height>>level,1)))) return false;
        formats[i] = t.pixelFormat;
        const bool depth = t.pixelFormat==MTLPixelFormatDepth32Float || t.pixelFormat==MTLPixelFormatDepth32Float_Stencil8;
        if (depth!=(i==4)) return false;
        // All attachments need the same number of samples. Direct3D draws nothing otherwise.
        if (density && t.sampleCount!=density) return true;
        density = t.sampleCount;
    }
    if (!attached[0]) return false;
    auto vertex = programFor(d.vertexShader), pixel = programFor(d.pixelShader);
    if ((d.vertexShader && (!vertex || !vertex->vertex)) || (d.pixelShader && (!pixel || pixel->vertex))) return false;
    const uint32_t kinds = kindsOf(d,pixel), vertexKinds = vertexKindsOf(d,vertex);
    auto pipeline = pipelineFor(d,formats,uint32_t(density),vertex,pixel,kinds,vertexKinds);
    if (!pipeline) return true; // Reported when it was first tried. The rest of the batch goes on.

    // A depth buffer that is read while it is tested needs a copy. It is made again after a change.
    id<MTLTexture> ownDepth = nil;
    for (int i=0;i<GPU_SAMPLERS && attached[4];i++) if (samples(d,pixel,i) && d.textures[i].id==d.depth.id) {
        auto &t = textures[d.depth.id];
        if (t.base.sampleCount>1) break;
        if (!t.single) {
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:t.base.pixelFormat width:t.base.width height:t.base.height mipmapped:NO];
            desc.usage = MTLTextureUsageShaderRead;
            desc.storageMode = MTLStorageModePrivate;
            t.single = [device newTextureWithDescriptor:desc];
            t.copied = 0;
        }
        if (!t.single) return false;
        if (t.copied!=t.writes) {
            endPass();
            auto blit = [work blitCommandEncoder];
            [blit copyFromTexture:t.base toTexture:t.single];
            [blit endEncoding];
            t.copied = t.writes;
        }
        ownDepth = t.shadow ? t.single : [t.single newTextureViewWithPixelFormat:t.single.pixelFormat textureType:MTLTextureType2D levels:NSMakeRange(0,1)
                                                                       slices:NSMakeRange(0,1) swizzle:t.sampled.swizzle];
        break;
    }
    if (attached[4] && d.depthState.test && d.depthState.write) textures[d.depth.id].writes++;

    // Collect the memory first, so a refused draw leaves no half-set pass.
    auto vertices = reinterpret_cast<const uint8_t *>(&d+1), inlineIndices = vertices+d.vertexBytes;
    id<MTLBuffer> bound[GPU_STREAMS] = {}, indices = nil;
    if (!streamsOf(d,bound)) return false;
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

    decltype(passPlaces) places = {};
    memcpy(places.targets,d.targets,sizeof places.targets);
    places.depth = d.depth;
    places.srgb = d.srgb;
    // A pass needs room for a count from its start.
    const bool newSlot = !counting.empty() && !sameCounters;
    if (!pass || memcmp(&places,&passPlaces,sizeof places) || (newSlot && (!passCounts || passSlots==COUNT_SLOTS))) {
        endPass();
        auto desc = [MTLRenderPassDescriptor renderPassDescriptor];
        for (int i=0;i<4;i++) if (attached[i]) {
            desc.colorAttachments[i].texture = attached[i];
            desc.colorAttachments[i].level = d.targets[i].level&255;
            desc.colorAttachments[i].slice = d.targets[i].level>>8;
            desc.colorAttachments[i].loadAction = MTLLoadActionLoad;
            desc.colorAttachments[i].storeAction = MTLStoreActionStore;
        }
        if (attached[4]) {
            desc.depthAttachment.texture = attached[4];
            desc.depthAttachment.loadAction = MTLLoadActionLoad;
            desc.depthAttachment.storeAction = MTLStoreActionStore;
            if (formats[4]==MTLPixelFormatDepth32Float_Stencil8) {
                desc.stencilAttachment.texture = attached[4];
                desc.stencilAttachment.loadAction = MTLLoadActionLoad;
                desc.stencilAttachment.storeAction = MTLStoreActionStore;
            }
        }
        id<MTLBuffer> counts = nil;
        if (!counters.empty()) {
            counts = [device newBufferWithLength:COUNT_SLOTS*8 options:MTLResourceStorageModeShared];
            if (!counts) return false;
            desc.visibilityResultBuffer = counts;
        }
        pass = [work renderCommandEncoderWithDescriptor:desc];
        if (!pass) return false;
        passCounts = counts;
        passSlots = 0;
        passPlaces = places;
    }
    if (!sameCounters && passCounts) {
        if (counting.empty()) [pass setVisibilityResultMode:MTLVisibilityResultModeDisabled offset:0];
        else {
            [pass setVisibilityResultMode:MTLVisibilityResultModeCounting offset:passSlots*8];
            for (auto id : counting) counters[id].parts.push_back({passCounts,passSlots});
            passSlots++;
        }
        sameCounters = true;
    }
    for (auto id : counting) counters[id].work = workNumber;
    [pass setDepthStencilState:depthStateFor(d.depthState,formats[4])];
    [pass setStencilReferenceValue:d.depthState.reference];
    [pass setDepthBias:0 slopeScale:d.depthState.slope clamp:0];
    [pass setRenderPipelineState:pipeline];
    [pass setViewport:MTLViewport{d.viewport[0],d.viewport[1],d.viewport[2],d.viewport[3],d.viewport[4],d.viewport[5]}];
    [pass setScissorRect:MTLScissorRect{d.scissor.x,d.scissor.y,d.scissor.width,d.scissor.height}];
    [pass setFrontFacingWinding:MTLWindingClockwise];
    [pass setCullMode:d.cull==2 ? MTLCullModeFront : d.cull==3 ? MTLCullModeBack : MTLCullModeNone];
    [pass setTriangleFillMode:d.fill==2 ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
    // Vertices in screen coordinates keep any depth.
    [pass setDepthClipMode:d.fixed.flags&GPU_PRETRANSFORMED ? MTLDepthClipModeClamp : MTLDepthClipModeClip];
    [pass setBlendColorRed:d.blendFactor[0] green:d.blendFactor[1] blue:d.blendFactor[2] alpha:d.blendFactor[3]];
    setVertexSide(pass,d,vertex,vertexKinds,bound);
    [pass setFragmentBytes:&d.uniforms length:sizeof d.uniforms atIndex:0];
    if (pixel) {
        if (pixel->constants) [pass setFragmentBytes:registers.floats[1] length:pixel->constants*16 atIndex:1];
        if (pixel->usesIntegers) [pass setFragmentBytes:registers.integers[1] length:256 atIndex:2];
        if (pixel->usesFlags) [pass setFragmentBytes:registers.flags[1] length:sizeof registers.flags[1] atIndex:3];
    }
    for (int i=0;i<GPU_SAMPLERS;i++) {
        if (!samples(d,pixel,i)) continue;
        auto found = textures.find(d.textures[i].id);
        // A shader reads black where no texture is bound.
        [pass setFragmentTexture:ownDepth && d.textures[i].id==d.depth.id ? ownDepth : found!=textures.end() ? (d.textures[i].sampler>>26&1 ? decodedOf(found->second) : found->second.sampled) : blackTexture(int(kindAt(kinds,i))) atIndex:i];
        [pass setFragmentSamplerState:samplerFor(d.textures[i].sampler,kindAt(kinds,i)==GPU_SHADOW) atIndex:i];
    }
    const auto borders = borderSlots(d,vertex,pixel,false);
    if (!borders.empty() || (d.fixed.borders&GPU_STIPPLE)) [pass setFragmentBytes:lighting.view length:sizeof lighting-sizeof lighting.head atIndex:4];
    for (auto &b : borders)
        [pass setFragmentSamplerState:samplerFor((d.textures[b.first].sampler&~(3u<<24))|2u<<24,kindAt(kinds,b.first)==GPU_SHADOW) atIndex:b.second];
    static const MTLPrimitiveType primitives[] = {MTLPrimitiveTypePoint,MTLPrimitiveTypeLine,MTLPrimitiveTypeLineStrip,
                                             MTLPrimitiveTypeTriangle,MTLPrimitiveTypeTriangleStrip,MTLPrimitiveTypeTriangle};
    const auto kind = primitives[d.primitive-1];
    if (indexBytes) [pass drawIndexedPrimitives:kind indexCount:count indexType:indexBytes==2 ? MTLIndexTypeUInt16 : MTLIndexTypeUInt32
                                    indexBuffer:indices indexBufferOffset:offset instanceCount:d.copies baseVertex:base baseInstance:0];
    else [pass drawPrimitives:kind vertexStart:d.first vertexCount:count instanceCount:d.copies];
    return true;
}
