// The functions that Glide 2 and 3 have in common.

// Start and end
API(void) grGlideInit() {}
API(void) grGlideShutdown() { glide.close(); }
// How large the record of early programs is, is not known. Theirs only gets a number, and the states stay here.
struct Kept { uint32_t mark, number; };
static std::vector<State> kept;
API(void) grGlideGetState(GrState *out) {
    if (!out) return;
    if (!EARLY) { memcpy(out,&glide.state,sizeof(State)); return; }
    static uint32_t next=0;
    if (kept.size()<256) kept.push_back(glide.state);
    else kept[next%256]=glide.state;
    const Kept k{0x6c6d4b31,next++%256};
    memcpy(out,&k,sizeof k);
}
API(void) grGlideSetState(const GrState *from) {
    if (!from) return;
    if (EARLY) {
        Kept k;
        memcpy(&k,from,sizeof k);
        if (k.mark!=0x6c6d4b31 || k.number>=kept.size()) return;
        from=reinterpret_cast<const GrState *>(&kept[k.number]);
    }
    const int before=glide.state.buffer;
    glide.change([&](State &s) { memcpy(static_cast<void *>(&s),from,sizeof s); });
    if (glide.device && glide.state.buffer!=before) glide.target();
}
API(void) grSplash(float,float,float,float,uint32_t) {}
typedef void (*ErrorCallback)(const char *,int);
static ErrorCallback errorCallback; // Kept for the program. Nothing here ends it.
API(void) grErrorSetCallback(ErrorCallback f) { errorCallback=f; }
API(void) grSstSelect(int) {}
API(void) grSstOrigin(int origin) { glide.change([&](State &s) { s.lowerLeft=origin==ORIGIN_LOWER; }); }
static D3DRASTER_STATUS raster() {
    D3DRASTER_STATUS r{};
    if (glide.device) glide.device->GetRasterStatus(0,&r);
    return r;
}
API(void) grCheckForRoom(int) {}

// Pictures
API(void) grBufferClear(uint32_t color,int alpha,int depth) { glide.clear(color,alpha&255,uint16_t(depth)); }
API(void) grBufferSwap(int interval) { glide.swap(interval); }
API(void) grRenderBuffer(int buffer) {
    if (buffer!=BUFFER_FRONT && buffer!=BUFFER_BACK && buffer!=BUFFER_TRIPLE) { missing("drawing into the aux buffer"); return; }
    if (!glide.device) return;
    glide.showFront();
    glide.change([&](State &s) { s.buffer=buffer; });
    glide.target();
}
API(void) grClipWindow(uint32_t left,uint32_t top,uint32_t right,uint32_t bottom) {
    glide.change([&](State &s) { s.clip[0]=left; s.clip[1]=top; s.clip[2]=right; s.clip[3]=bottom; });
}
API(void) grDitherMode(int) {} // Pictures have 8 bits for each color here, so there is nothing to hide.

// States
API(void) grAlphaBlendFunction(int from,int to,int alphaFrom,int alphaTo) {
    glide.change([&](State &s) { s.blend[0]=from; s.blend[1]=to; s.blend[2]=alphaFrom; s.blend[3]=alphaTo; });
}
API(void) grColorCombine(int function,int factor,int local,int other,int invert) {
    glide.change([&](State &s) { s.function=function; s.factor=factor; s.local=local; s.other=other; s.invert=invert!=0; s.flat=0; });
}
API(void) grAlphaCombine(int function,int factor,int local,int other,int invert) {
    glide.change([&](State &s) { s.alphaFunction=function; s.alphaFactor=factor; s.alphaLocal=local; s.alphaOther=other; s.alphaInvert=invert!=0; });
}
API(void) grAlphaControlsITRGBLighting(int on) { glide.change([&](State &s) { s.lit=on!=0; }); }
API(void) grAlphaTestFunction(int f) { glide.change([&](State &s) { s.alphaTest=f&7; }); }
API(void) grAlphaTestReferenceValue(int v) { glide.change([&](State &s) { s.reference=uint8_t(v); }); }
API(void) grChromakeyMode(int on) { glide.change([&](State &s) { s.chroma=on!=0; }); }
API(void) grChromakeyValue(uint32_t v) { glide.change([&](State &s) { s.chromaColor=glide.color(v); }); }
API(void) grColorMask(int color,int alpha) { glide.change([&](State &s) { s.colorMask=color!=0; s.alphaMask=alpha!=0; }); }
API(void) grCullMode(int mode) { glide.change([&](State &s) { s.cull=uint8_t(mode); }); }
API(void) grConstantColorValue(uint32_t v) { glide.change([&](State &s) { s.color=glide.color(v); }); }
API(void) grDepthBiasLevel(int level) { glide.change([&](State &s) { s.bias=int16_t(level); }); }
API(void) grDepthBufferFunction(int f) { glide.change([&](State &s) { s.depthTest=f&7; }); }
API(void) grDepthBufferMode(int mode) {
    if (mode<DEPTH_OFF || mode>DEPTH_W_BIAS) return;
    glide.change([&](State &s) { s.depthMode=mode; });
}
API(void) grDepthMask(int on) { glide.change([&](State &s) { s.depthMask=on!=0; }); }
API(void) grDisableAllEffects() {
    glide.change([&](State &s) {
        s.blend[0]=s.blend[2]=BLEND_ONE;
        s.blend[1]=s.blend[3]=BLEND_ZERO;
        s.alphaTest=7;
        s.chroma=s.depthMask=0;
        s.depthMode=DEPTH_OFF;
        s.fogMode=0;
    });
}
API(void) grFogColorValue(uint32_t v) { glide.change([&](State &s) { s.fogColor=glide.color(v); }); }
API(void) grFogTable(const uint8_t *t) { if (t) glide.change([&](State &s) { memcpy(s.fog,t,FOG_STEPS); }); }
API(float) guFogTableIndexToW(int i) { return std::exp2(float(3+(i>>2)))/(8-(i&3)); }
template<class F> static void fogOf(uint8_t *out,F f) {
    if (out) for (int i=0;i<FOG_STEPS;i++) out[i]=uint8_t(std::clamp(f(guFogTableIndexToW(i)),0.f,1.f)*255);
}
API(void) guFogGenerateExp(uint8_t *out,float density) {
    const float most=1-std::exp(-density*guFogTableIndexToW(FOG_STEPS-1));
    fogOf(out,[&](float w) { return (1-std::exp(-density*w))/most; });
}
API(void) guFogGenerateExp2(uint8_t *out,float density) {
    const auto f=[&](float w) { return 1-std::exp(-density*w*density*w); };
    const float most=f(guFogTableIndexToW(FOG_STEPS-1));
    fogOf(out,[&](float w) { return f(w)/most; });
}
API(void) guFogGenerateLinear(uint8_t *out,float near_,float far_) { fogOf(out,[&](float w) { return (w-near_)/(far_-near_); }); }

// Textures
API(uint32_t) grTexMinAddress(int) { return 0; }
API(uint32_t) grTexMaxAddress(int) { return TEXTURE_MEMORY-8; }
#define UNIT(...) if (Glide::unitOk(n)) glide.change([&](State &s) { auto &u=s.units[n]; __VA_ARGS__ })
API(void) grTexFilterMode(int n,int minify,int magnify) { UNIT(u.minify=minify!=0; u.magnify=magnify!=0;); }
API(void) grTexMipMapMode(int n,int mode,int blend) { UNIT(u.mipmap=uint8_t(mode); u.trilinear=blend!=0;); }
API(void) grTexLodBiasValue(int n,float bias) { UNIT(u.lodBias=std::clamp(bias,-8.f,7.75f);); }
API(void) grTexDetailControl(int n,int bias,int scale,float most) { UNIT(u.detailBias=int8_t(bias); u.detailScale=scale&7; u.detailMost=most;); }
API(void) grTexCombine(int n,int function,int factor,int alphaFunction,int alphaFactor,int invert,int alphaInvert) {
    UNIT(u.function=function; u.factor=factor; u.alphaFunction=alphaFunction; u.alphaFactor=alphaFactor; u.invert=invert!=0; u.alphaInvert=alphaInvert!=0;);
}
API(void) grTexMultibase(int n,int on) { UNIT(u.multibase=on!=0;); }

// Textures by number. Glide hands out the memory.
// The first function tells how much memory the levels need, and the program puts it into data for the second.
API(int) gu3dfGetInfo(const char *name,Gu3dfInfo *out) {
    TextureFile f;
    if (!out || !f.read(name)) return 0;
    out->header={uint32_t(levelWidth(f.large,f.shape)),uint32_t(levelHeight(f.large,f.shape)),POWERS ? 8-f.small : f.small,POWERS ? 8-f.large : f.large,
                 POWERS ? 3-f.shape : f.shape,f.format};
    out->size=f.bytes;
    return 1;
}
API(int) gu3dfLoad(const char *name,Gu3dfInfo *out) {
    TextureFile f;
    if (!out || !out->data || !f.read(name)) return 0;
    f.table(*out);
    f.levels(out->data);
    return 1;
}

// The frame buffer
API(int) grLfbLock(int type,int buffer,int mode,int origin,int pipeline,GrLfbInfo *info) { return glide.lock(type,buffer,mode,origin,pipeline,info); }
API(int) grLfbUnlock(int type,int buffer) { return glide.unlock(type,buffer); }
API(void) grLfbConstantAlpha(int v) { glide.change([&](State &s) { s.lfbAlpha=uint8_t(v); }); }
API(void) grLfbConstantDepth(int v) { glide.change([&](State &s) { s.lfbDepth=uint16_t(v); }); }
API(void) grLfbWriteColorSwizzle(int bytes,int words) { glide.change([&](State &s) { s.lfbOrder=(bytes ? 1 : 0)|(words ? 2 : 0); }); }
API(void) grLfbWriteColorFormat(int format) { glide.change([&](State &s) { s.lfbFormat=format&3; }); }
API(int) grLfbReadRegion(int buffer,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t stride,void *to) { return glide.readRegion(buffer,x,y,w,h,stride,to); }
