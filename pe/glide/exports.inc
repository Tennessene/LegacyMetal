// The functions of glide2x.dll. Their names in the DLL come from glide2x.def.

// Start and end
API(void) grGlideInit() {}
API(void) grGlideShutdown() { glide.close(); }
API(void) grGlideGetVersion(char *out) { if (out) strcpy(out,"Glide Version 2.56"); }
API(void) grGlideGetState(GrState *out) { if (out) memcpy(out,&glide.state,sizeof(State)); }
API(void) grGlideSetState(const GrState *from) {
    if (!from) return;
    const int before=glide.state.buffer;
    glide.change([&](State &s) { memcpy(static_cast<void *>(&s),from,sizeof s); });
    if (glide.device && glide.state.buffer!=before) glide.target();
}
API(void) grGlideShamelessPlug(int) {}
API(void) grSplash(float,float,float,float,uint32_t) {}
typedef void (*ErrorCallback)(const char *,int);
static ErrorCallback errorCallback; // Kept for the program. Nothing here ends it.
API(void) grErrorSetCallback(ErrorCallback f) { errorCallback=f; }
API(int) grSstQueryBoards(GrHwConfiguration *out) { if (out) out->count=1; return 1; }
API(int) grSstQueryHardware(GrHwConfiguration *out) {
    if (!out) return 0;
    // A Voodoo2 with two texture units
    out->count=1;
    out->boards[0]={3,4,4,TMUS,0,{{4,TEXTURE_MEMORY>>20},{4,TEXTURE_MEMORY>>20}}};
    return 1;
}
API(void) grSstSelect(int) {}
API(int) grSstWinOpen(uint32_t window,int resolution,int,int colors,int origin,int buffers,int) {
    static constexpr short sizes[][2]={{320,200},{320,240},{400,256},{512,384},{640,200},{640,350},{640,400},{640,480},{800,600},{960,720},
                                       {856,480},{512,256},{1024,768},{1280,1024},{1600,1200},{400,300}};
    if ((resolution<0 || resolution>15) && resolution!=255) return 0;
    const bool named=resolution!=255;
    return glide.open(reinterpret_cast<HWND>(uintptr_t(window)),named ? sizes[resolution][0] : 0,named ? sizes[resolution][1] : 0,colors&3,origin,buffers);
}
API(void) grSstWinClose() { glide.close(); }
API(int) grSstControl(uint32_t) { return 1; }
API(uint32_t) grSstScreenWidth() { return glide.width; }
API(uint32_t) grSstScreenHeight() { return glide.height; }
API(void) grSstOrigin(int origin) { glide.change([&](State &s) { s.lowerLeft=origin==ORIGIN_LOWER; }); }
API(void) grSstIdle() { if (glide.device) glide.showFront(); }
API(int) grSstIsBusy() { return 0; }
static D3DRASTER_STATUS raster() {
    D3DRASTER_STATUS r{};
    if (glide.device) glide.device->GetRasterStatus(0,&r);
    return r;
}
API(uint32_t) grSstVideoLine() { return raster().ScanLine; }
API(int) grSstVRetraceOn() { return raster().InVBlank!=0; }
API(uint32_t) grSstStatus() { return 0x0ffff03fu|(raster().InVBlank ? 0 : 64); } // Idle, with free queues
API(void) grSstPerfStats(GrPerfStats *out) { missing("counted pixels"); if (out) *out={}; }
API(void) grSstResetPerfStats() {}
API(void) grResetTriStats() { glide.trianglesIn=glide.trianglesOut=0; }
API(void) grTriStats(uint32_t *in,uint32_t *out) { if (in) *in=glide.trianglesIn; if (out) *out=glide.trianglesOut; }
API(void) grHints(uint32_t type,uint32_t mask) { if (type==HINT_STW) glide.change([&](State &s) { s.hints=mask; }); }
API(void) grCheckForRoom(int) {}

// Pictures
API(void) grBufferClear(uint32_t color,int alpha,int depth) { glide.clear(color,alpha&255,uint16_t(depth)); }
API(void) grBufferSwap(int interval) { glide.swap(interval); }
API(int) grBufferNumPending() { return 0; }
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
API(void) grGammaCorrectionValue(float value) { glide.gamma(value); }
API(void) grDitherMode(int) {} // Pictures have 8 bits for each color here, so there is nothing to hide.

// Drawing
API(void) grDrawTriangle(const GrVertex *a,const GrVertex *b,const GrVertex *c) { glide.triangle(*a,*b,*c,*a); }
API(void) grDrawPolygon(int count,const int *list,const GrVertex *v) { glide.polygon(count,list,v); }
API(void) grDrawPlanarPolygon(int count,const int *list,const GrVertex *v) { glide.polygon(count,list,v); }
API(void) grDrawPolygonVertexList(int count,const GrVertex *v) { glide.polygon(count,nullptr,v); }
API(void) grDrawPlanarPolygonVertexList(int count,const GrVertex *v) { glide.polygon(count,nullptr,v); }
API(void) grDrawLine(const GrVertex *a,const GrVertex *b) { glide.line(*a,*b); }
API(void) grDrawPoint(const GrVertex *p) { glide.point(*p); }
// Without smoothed edges for now
API(void) grAADrawTriangle(const GrVertex *a,const GrVertex *b,const GrVertex *c,int,int,int) { missing("smoothed edges"); glide.triangle(*a,*b,*c,*a); }
API(void) grAADrawPolygon(int count,const int *list,const GrVertex *v) { missing("smoothed edges"); glide.polygon(count,list,v); }
API(void) grAADrawPolygonVertexList(int count,const GrVertex *v) { missing("smoothed edges"); glide.polygon(count,nullptr,v); }
API(void) grAADrawLine(const GrVertex *a,const GrVertex *b) { missing("smoothed edges"); glide.line(*a,*b); }
API(void) grAADrawPoint(const GrVertex *p) { missing("smoothed edges"); glide.point(*p); }
// The clip window cuts every triangle here, so these do the same as the plain ones.
API(void) guDrawTriangleWithClip(const GrVertex *a,const GrVertex *b,const GrVertex *c) { glide.triangle(*a,*b,*c,*a); }
API(void) guAADrawTriangleWithClip(const GrVertex *a,const GrVertex *b,const GrVertex *c) { missing("smoothed edges"); glide.triangle(*a,*b,*c,*a); }
API(void) guDrawPolygonVertexListWithClip(int count,const GrVertex *v) { glide.polygon(count,nullptr,v); }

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
API(void) guColorCombineFunction(int name) {
    constexpr int C=LOCAL_CONSTANT, I=LOCAL_ITERATED, T=OTHER_TEXTURE, N=OTHER_CONSTANT;
    static constexpr uint8_t list[][5]={
        {FN_ZERO,BY_ZERO,C,N}, {FN_LOCAL,BY_ZERO,C,N}, {FN_LOCAL,BY_ZERO,I,N}, {FN_LOCAL,BY_ZERO,I,N}, {FN_OTHER,BY_ONE,C,T}, {FN_OTHER,BY_LOCAL,C,T},
        {FN_OTHER,BY_LOCAL,I,T}, {FN_OTHER,BY_LOCAL,I,T}, {FN_OTHER_ADD_ALPHA,BY_LOCAL,I,T}, {FN_OTHER,BY_LOCAL_ALPHA,C,T},
        {FN_OTHER_ADD_LOCAL,BY_LOCAL_ALPHA,I,T}, {FN_OTHER_ADD_LOCAL,BY_ONE,I,T}, {FN_DIFFERENCE,BY_ONE,I,T}, {FN_BLEND,BY_TEXTURE_ALPHA,I,N},
        {FN_OTHER_ADD_LOCAL,BY_LOCAL_ALPHA,I,T}, {FN_OTHER_ADD_ALPHA,BY_LOCAL,I,T}, {FN_ZERO,BY_ZERO,C,N,1}};
    if (name<0 || name>16) return;
    auto &c=list[name];
    grColorCombine(c[0],c[1],c[2],c[3],c[4]);
    if (name==3 || name==7) glide.change([&](State &s) { s.flat=1; });
}
API(void) guAlphaSource(int name) {
    if (name==0) grAlphaCombine(FN_LOCAL,BY_ZERO,LOCAL_CONSTANT,OTHER_CONSTANT,0);
    if (name==1) grAlphaCombine(FN_LOCAL,BY_ZERO,LOCAL_ITERATED,OTHER_CONSTANT,0);
    if (name==2) grAlphaCombine(FN_OTHER,BY_ONE,LOCAL_CONSTANT,OTHER_TEXTURE,0);
    if (name==3) grAlphaCombine(FN_OTHER,BY_LOCAL,LOCAL_ITERATED,OTHER_TEXTURE,0);
}
API(void) grAlphaControlsITRGBLighting(int on) { glide.change([&](State &s) { s.lit=on!=0; }); }
API(void) grAlphaTestFunction(int f) { glide.change([&](State &s) { s.alphaTest=f&7; }); }
API(void) grAlphaTestReferenceValue(int v) { glide.change([&](State &s) { s.reference=uint8_t(v); }); }
API(void) grChromakeyMode(int on) { glide.change([&](State &s) { s.chroma=on!=0; }); }
API(void) grChromakeyValue(uint32_t v) { glide.change([&](State &s) { s.chromaColor=glide.color(v); }); }
API(void) grColorMask(int color,int alpha) { glide.change([&](State &s) { s.colorMask=color!=0; s.alphaMask=alpha!=0; }); }
API(void) grCullMode(int mode) { glide.change([&](State &s) { s.cull=uint8_t(mode); }); }
API(void) grConstantColorValue(uint32_t v) { glide.change([&](State &s) { s.color=glide.color(v); }); }
API(void) grConstantColorValue4(float a,float r,float g,float b) {
    const auto part=[](float v) { return uint32_t(std::clamp(v,0.f,255.f)); };
    glide.change([&](State &s) { s.color=argb(part(a),part(r),part(g),part(b)); });
}
API(void) grDepthBiasLevel(int level) { glide.change([&](State &s) { s.bias=int16_t(level); }); }
API(void) grDepthBufferFunction(int f) { glide.change([&](State &s) { s.depthTest=f&7; }); }
API(void) grDepthBufferMode(int mode) {
    if (mode<DEPTH_OFF || mode>DEPTH_W_BIAS) return;
    if (mode>=DEPTH_Z_BIAS) missing("a depth test against the bias");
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
API(void) grFogMode(int mode) { glide.change([&](State &s) { s.fogMode=mode; }); }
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
API(uint32_t) grTexCalcMemRequired(int small,int large,int shape,int format) {
    return sound(small,large,shape,format) ? (levelOffset(large,small+1,shape,format,3)+7)&~7u : 0;
}
API(uint32_t) grTexTextureMemRequired(uint32_t evenOdd,GrTexInfo *t) {
    return t && sound(t->small,t->large,t->aspect,t->format) ? (levelOffset(t->large,t->small+1,t->aspect,t->format,evenOdd)+7)&~7u : 0;
}
API(void) grTexSource(int n,uint32_t address,uint32_t evenOdd,GrTexInfo *t) {
    if (!Glide::unitOk(n) || !t) return;
    if (!sound(t->small,t->large,t->aspect,t->format)) { missing("a texture of this kind"); return; }
    glide.change([&](State &s) {
        auto &u=s.units[n];
        u.address=address; u.evenOdd=evenOdd&3; u.small=t->small; u.large=t->large; u.shape=t->aspect; u.format=t->format; u.sourced=1;
    });
}
#define UNIT(...) if (Glide::unitOk(n)) glide.change([&](State &s) { auto &u=s.units[n]; __VA_ARGS__ })
API(void) grTexClampMode(int n,int across,int down) { UNIT(u.clampS=across!=0; u.clampT=down!=0;); }
API(void) grTexFilterMode(int n,int minify,int magnify) { UNIT(u.minify=minify!=0; u.magnify=magnify!=0;); }
API(void) grTexMipMapMode(int n,int mode,int blend) { UNIT(u.mipmap=uint8_t(mode); u.trilinear=blend!=0;); }
API(void) grTexLodBiasValue(int n,float bias) { UNIT(u.lodBias=std::clamp(bias,-8.f,7.75f);); }
API(void) grTexNCCTable(int n,uint32_t table) { UNIT(u.ncc=table&1;); }
API(void) grTexDetailControl(int n,int bias,int scale,float most) { UNIT(u.detailBias=int8_t(bias); u.detailScale=scale&7; u.detailMost=most;); }
API(void) grTexCombine(int n,int function,int factor,int alphaFunction,int alphaFactor,int invert,int alphaInvert) {
    UNIT(u.function=function; u.factor=factor; u.alphaFunction=alphaFunction; u.alphaFactor=alphaFactor; u.invert=invert!=0; u.alphaInvert=alphaInvert!=0;);
}
API(void) grTexCombineFunction(int n,int name) {
    static constexpr uint8_t list[][3]={{FN_ZERO,0}, {FN_LOCAL,0}, {FN_OTHER,BY_ONE}, {FN_OTHER_ADD_LOCAL,BY_ONE}, {FN_OTHER,BY_LOCAL}, {FN_DIFFERENCE,BY_ONE},
        {FN_BLEND,BY_ONE|BY_DETAIL}, {FN_BLEND,BY_DETAIL}, {FN_BLEND,BY_ONE|BY_LOD}, {FN_BLEND,BY_LOD}, {FN_ZERO,0,1}};
    if (name<0 || name>10) return;
    auto &c=list[name];
    grTexCombine(n,c[0],c[1],c[0],c[1],c[2],c[2]);
}
API(void) guTexCombineFunction(int n,int name) { grTexCombineFunction(n,name); }
API(void) grTexMultibase(int n,int on) { UNIT(u.multibase=on!=0;); }
API(void) grTexMultibaseAddress(int n,uint32_t range,uint32_t address,uint32_t,GrTexInfo *) { if (range<4) { UNIT(u.bases[range]=address;); } }
API(void) grTexDownloadMipMapLevelPartial(int n,uint32_t start,int level,int large,int shape,int format,uint32_t evenOdd,void *data,int first,int last) {
    glide.download(n,start,level,large,shape,format,evenOdd,data,first,last);
}
API(void) grTexDownloadMipMapLevel(int n,uint32_t start,int level,int large,int shape,int format,uint32_t evenOdd,void *data) {
    glide.download(n,start,level,large,shape,format,evenOdd,data,0,255);
}
API(void) grTexDownloadMipMap(int n,uint32_t start,uint32_t evenOdd,GrTexInfo *t) {
    if (!t || !t->data || !sound(t->small,t->large,t->aspect,t->format)) return;
    auto from=static_cast<const char *>(t->data);
    for (int i=t->large;i<=t->small;i++) {
        glide.download(n,start,i,t->large,t->aspect,t->format,evenOdd,from,0,255);
        from+=levelBytes(i,t->aspect,t->format);
    }
}
API(void) grTexDownloadTable(int n,uint32_t type,void *data) { glide.table(n,type,data,0,255); }
API(void) grTexDownloadTablePartial(int n,uint32_t type,void *data,int first,int last) { glide.table(n,type,data,first,last); }
API(void) ConvertAndDownloadRle(int,uint32_t,int,int,int,int,uint32_t,uint8_t *,int,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint16_t *) {
    missing("packed textures");
}

// Textures by number. Glide hands out the memory.
static std::vector<GrMipMapInfo> numbered;
static uint32_t taken[TMUS];
static uint32_t current[TMUS]={~0u,~0u};
static GrMipMapInfo *numberedAt(uint32_t id) { return id<numbered.size() ? &numbered[id] : nullptr; }
API(void) guTexMemReset() {
    numbered.clear();
    for (int i=0;i<TMUS;i++) { taken[i]=0; current[i]=~0u; }
}
API(uint32_t) guTexMemQueryAvail(int n) { return Glide::unitOk(n) ? TEXTURE_MEMORY-taken[n] : 0; }
API(uint32_t) guTexAllocateMemory(int n,int evenOdd,int width,int height,int format,int mipmap,int small,int large,int shape,int clampS,int clampT,
                                  int minify,int magnify,float bias,int trilinear) {
    evenOdd&=3;
    if (!Glide::unitOk(n) || !sound(small,large,shape,format) || numbered.size()>=1024) return ~0u;
    // The program can hold pointers to records, so they never move.
    numbered.reserve(1024);
    const uint32_t size=(levelOffset(large,small+1,shape,format,evenOdd)+7)&~7u;
    uint32_t at=taken[n];
    if ((at^(at+size-1))>>21) at=(at+(2<<20)-1)&~((2u<<20)-1); // A texture stays inside one half of the memory.
    if (at+size>TEXTURE_MEMORY) return ~0u;
    taken[n]=at+size;
    GrMipMapInfo m{};
    m.valid=1; m.width=width; m.height=height; m.aspect=shape; m.format=format; m.mipmap=mipmap; m.magnify=magnify; m.minify=minify;
    m.clampS=clampS; m.clampT=clampT; m.lodBias=uint32_t(int(bias*4))&63; m.largest=large; m.smallest=small; m.tmu=n; m.evenOdd=evenOdd; m.address=at; m.trilinear=trilinear;
    numbered.push_back(m);
    return uint32_t(numbered.size()-1);
}
API(int) guTexChangeAttributes(uint32_t id,int width,int height,int format,int mipmap,int small,int large,int shape,int clampS,int clampT,int minify,int magnify) {
    auto m=numberedAt(id);
    if (!m) return 0;
    // Minus one keeps the old value.
    const auto set=[](int32_t &to,int v) { if (v!=-1) to=v; };
    set(m->width,width); set(m->height,height); set(m->format,format); set(m->mipmap,mipmap); set(m->smallest,small); set(m->largest,large);
    set(m->aspect,shape); set(m->clampS,clampS); set(m->clampT,clampT); set(m->minify,minify); set(m->magnify,magnify);
    return 1;
}
API(uint32_t) guTexGetCurrentMipMap(int n) { return Glide::unitOk(n) ? current[n] : ~0u; }
API(GrMipMapInfo *) guTexGetMipMapInfo(uint32_t id) { return numberedAt(id); }
API(void) guTexDownloadMipMapLevel(uint32_t id,int level,const void **from) {
    auto m=numberedAt(id);
    if (!m || !from || !sound(level,m->largest,m->aspect,m->format)) return;
    glide.download(m->tmu,m->address,level,m->largest,m->aspect,m->format,m->evenOdd,*from,0,255);
    *from=static_cast<const char *>(*from)+levelBytes(level,m->aspect,m->format);
}
API(void) guTexDownloadMipMap(uint32_t id,const void *from,const GuNccTable *table) {
    auto m=numberedAt(id);
    if (!m) return;
    m->data=const_cast<void *>(from);
    if (table) m->ncc=*table;
    for (int i=m->largest;i<=m->smallest;i++) guTexDownloadMipMapLevel(id,i,&from);
}
API(void) guTexSource(uint32_t id) {
    auto m=numberedAt(id);
    if (!m) return;
    current[m->tmu]=id;
    GrTexInfo t{m->smallest,m->largest,m->aspect,m->format,nullptr};
    if (m->format==TEX_YIQ || m->format==TEX_AYIQ) {
        grTexDownloadTable(m->tmu,TABLE_NCC0,&m->ncc);
        grTexNCCTable(m->tmu,0);
    }
    grTexSource(m->tmu,m->address,m->evenOdd,&t);
    grTexClampMode(m->tmu,m->clampS,m->clampT);
    grTexFilterMode(m->tmu,m->minify,m->magnify);
    grTexMipMapMode(m->tmu,m->mipmap,m->trilinear);
    grTexLodBiasValue(m->tmu,float(int(m->lodBias^32)-32)/4);
}
API(uint16_t *) guTexCreateColorMipMap() { missing("guTexCreateColorMipMap"); return nullptr; }
API(int) gu3dfGetInfo(const char *,void *) { missing("files with textures"); return 0; }
API(int) gu3dfLoad(const char *,void *) { missing("files with textures"); return 0; }

// The frame buffer
API(int) grLfbLock(int type,int buffer,int mode,int origin,int pipeline,GrLfbInfo *info) { return glide.lock(type,buffer,mode,origin,pipeline,info); }
API(int) grLfbUnlock(int type,int buffer) { return glide.unlock(type,buffer); }
API(void) grLfbConstantAlpha(int v) { glide.change([&](State &s) { s.lfbAlpha=uint8_t(v); }); }
API(void) grLfbConstantDepth(int v) { glide.change([&](State &s) { s.lfbDepth=uint16_t(v); }); }
API(void) grLfbWriteColorSwizzle(int bytes,int words) { if (bytes || words) missing("frame buffer writes in another byte order"); }
API(void) grLfbWriteColorFormat(int format) { glide.change([&](State &s) { s.lfbFormat=format&3; }); }
API(int) grLfbReadRegion(int buffer,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t stride,void *to) { return glide.readRegion(buffer,x,y,w,h,stride,to); }
API(int) grLfbWriteRegion(int buffer,uint32_t x,uint32_t y,int mode,uint32_t w,uint32_t h,int stride,void *from) {
    return glide.writeRegion(buffer,x,y,mode,w,h,stride,from);
}
API(int) guEncodeRLE16(void *,void *,uint32_t,uint32_t) { missing("packing pixels"); return 0; }
API(uint32_t) guEndianSwapWords(uint32_t v) { return __builtin_bswap32(v); }
API(uint16_t) guEndianSwapBytes(int v) { return __builtin_bswap16(uint16_t(v)); }

// Not in the published header. The numbers in programs of the time show that glide2x.dll has nine more names, and these fit.
API(void) grSstConfigPipeline(int,uint32_t,uint32_t) { missing("grSstConfigPipeline"); }
API(void) grSstVidMode(uint32_t,void *) { missing("grSstVidMode"); }
API(void) guMPInit() {}
API(void) guMPTexCombineFunction(int n,int name) { grTexCombineFunction(n,name); }
API(void) guMPTexSource(int n,uint32_t id) { if (auto m=numberedAt(id); m && m->tmu==n) guTexSource(id); else missing("guMPTexSource across units"); }
API(void) guMPDrawTriangle(const GrVertex *a,const GrVertex *b,const GrVertex *c) { glide.triangle(*a,*b,*c,*a); }
API(void) guMovieSetName(const char *) { missing("guMovieSetName"); }
API(void) guMovieStart() { missing("guMovieStart"); }
API(void) guMovieStop() { missing("guMovieStop"); }
