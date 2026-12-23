// The functions that only glide3x.dll has, or has in its own way. Their names in the DLL come from glide3x.def.

// Start and end
API(uint32_t) grSstWinOpen(uint32_t window,int resolution,int,int colors,int origin,int buffers,int) {
    if ((resolution<0 || resolution>=int(std::size(resolutions))) && resolution!=255) return 0;
    const bool named=resolution!=255;
    if (!glide.open(reinterpret_cast<HWND>(uintptr_t(window)),named ? resolutions[resolution][0] : 0,named ? resolutions[resolution][1] : 0,colors&3,origin,buffers)) return 0;
    // Each unit has numbers of its own here, see vertex().
    glide.change([](State &s) { s.hints=W_DIFF_TMU0|ST_DIFF_TMU1|W_DIFF_TMU1; });
    layout={};
    space={};
    space.width=float(glide.width);
    space.height=float(glide.height);
    last.any=false;
    return 1;
}
API(int) grSstWinClose(uint32_t context) {
    if (context!=1 || !glide.device) return 0;
    glide.close();
    return 1;
}
API(int) grSelectContext(uint32_t context) { return context==1 && glide.device; }
API(void) grSetNumPendingBuffers(int) {}
struct Resolution { int32_t resolution, refresh, colors, aux; };
API(int) grQueryResolutions(const Resolution *wanted,Resolution *out) {
    int count=0;
    for (int r=0;r<int(std::size(resolutions));r++) for (int colors=2;colors<=3;colors++) for (int aux=0;aux<=1;aux++) {
        const Resolution one{r,0,colors,aux}; // All with 60 Hz
        const auto fits=[](int want,int have) { return want==-1 || want==have; };
        if (wanted && !(fits(wanted->resolution,r) && fits(wanted->refresh,0) && fits(wanted->colors,colors) && fits(wanted->aux,aux))) continue;
        if (out) out[count]=one;
        count++;
    }
    return count*int(sizeof(Resolution));
}
API(void) grFinish() { if (glide.device) glide.showFront(); }
API(void) grFlush() { if (glide.device) glide.showFront(); }

// Questions
API(uint32_t) grGet(uint32_t name,uint32_t size,int32_t *out) {
    int32_t v[4]={};
    uint32_t count=1;
    switch (name) {
        case 0x01: v[0]=16; break; // Bits of depth
        case 0x02: v[0]=v[2]=5; v[1]=6; count=4; break; // Bits of the colors
        case 0x03: v[0]=0xffff; break; // Room in the queue
        case 0x04: v[0]=FOG_STEPS; break;
        case 0x05: v[0]=256; break; // Steps of the gamma table
        case 0x06: v[0]=sizeof(State); break;
        case 0x07: v[0]=sizeof(Layout); break;
        case 0x08: break; // Busy
        case 0x09: break; // Whether locks can go through the pixel units
        case 0x0a: v[0]=256; break; // The largest texture
        case 0x0b: v[0]=3; break; // And its longest shape, 8 to 1
        case 0x0c: v[0]=4<<20; break; // Memory for pictures, for each texture unit and for both together
        case 0x0d: v[0]=TEXTURE_MEMORY; break;
        case 0x0e: break;
        case 0x0f: v[0]=1; break; // Cards
        case 0x10: break; // Textures of any size
        case 0x11: v[0]=1; break;
        case 0x12: break; // Remembered swaps
        case 0x13: v[0]=TMUS; break;
        case 0x14: break; // Pictures that wait
        case 0x15: case 0x16: v[0]=4; break; // Revisions
        case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1e: missing("counted pixels"); break;
        case 0x1f: v[0]=glide.trianglesIn; break;
        case 0x20: v[0]=glide.trianglesOut; break;
        case 0x23: v[0]=1; break; // Can hand the display back
        case 0x24: v[0]=8; break; // Textures start at multiples of this
        case 0x25: v[0]=raster().ScanLine; break;
        case 0x26: v[0]=int(space.left); v[1]=int(space.top); v[2]=int(space.width); v[3]=int(space.height); count=4; break;
        case 0x27: case 0x28: v[1]=65535; count=2; break; // Depth from and to
        case 0x2a: v[0]=8; break; // Bits of gamma
        default: return 0;
    }
    if (!out || size<count*4) return 0;
    memcpy(out,v,count*4);
    return count*4;
}
API(const char *) grGetString(uint32_t name) {
    switch (name) {
        case 0xa0: return " "; // Extensions, none so far
        case 0xa1: return "Voodoo2";
        case 0xa2: return "Glide";
        case 0xa3: return "3Dfx Interactive";
        case 0xa4: return "3.10";
    }
    return "ERROR";
}
API(int) grReset(uint32_t what) {
    if (what==0x21) glide.trianglesIn=glide.trianglesOut=0;
    else if (what==0x29) layout={};
    else return what==0x1d;
    return 1;
}
typedef int (__stdcall *Function)();
// Programs ask with the plain name, and the list of this DLL has the decorated ones.
API(Function) grGetProcAddress(const char *name) {
    if (!name) return nullptr;
    HMODULE self=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&__ImageBase),&self);
    if (!self) return nullptr;
    const auto base=reinterpret_cast<const char *>(self);
    const auto head=reinterpret_cast<const IMAGE_NT_HEADERS *>(base+reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    const auto list=reinterpret_cast<const IMAGE_EXPORT_DIRECTORY *>(base+head->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    const auto names=reinterpret_cast<const DWORD *>(base+list->AddressOfNames), code=reinterpret_cast<const DWORD *>(base+list->AddressOfFunctions);
    const auto order=reinterpret_cast<const WORD *>(base+list->AddressOfNameOrdinals);
    const size_t length=strlen(name);
    for (DWORD i=0;i<list->NumberOfNames;i++) {
        const char *one=base+names[i];
        if (!strcmp(one,name) || (*one=='_' && !strncmp(one+1,name,length) && one[1+length]=='@'))
            return reinterpret_cast<Function>(reinterpret_cast<uintptr_t>(base+code[order[i]]));
    }
    std::fprintf(stderr,"LegacyMetal Glide has no %s\n",name);
    return nullptr;
}
API(void) grEnable(uint32_t what) { if (what==1) missing("smoothed edges"); } // The others choose dithering, the logo and how the display smooths
API(void) grDisable(uint32_t) {}

// Vertices
API(void) grVertexLayout(uint32_t name,int offset,uint32_t on) {
    const int part=Layout::part(name);
    if (part<0) { if (on) missing("a part of the vertex layout"); return; }
    layout.at[part]=offset;
    layout.used=(layout.used & ~(1u<<part))|(on ? 1u<<part : 0);
}
API(void) grGlideGetVertexLayout(void *out) { if (out) memcpy(out,&layout,sizeof layout); }
API(void) grGlideSetVertexLayout(const void *from) { if (from) memcpy(&layout,from,sizeof layout); }
API(void) grCoordinateSpace(int mode) { space.clip=mode==1; }
API(void) grDepthRange(float from,float to) { space.from=from; space.to=to; }
API(void) grViewport(int x,int y,int width,int height) { space.left=float(x); space.top=float(y); space.width=float(width); space.height=float(height); }
API(void) grDrawTriangle(const void *a,const void *b,const void *c) { corners(vertex(a),vertex(b),vertex(c)); }
API(void) grAADrawTriangle(const void *a,const void *b,const void *c,int,int,int) { missing("smoothed edges"); corners(vertex(a),vertex(b),vertex(c)); }
API(void) grDrawLine(const void *a,const void *b) { glide.line(vertex(a),vertex(b)); }
API(void) grDrawPoint(const void *p) { glide.point(vertex(p)); }
API(void) grDrawVertexArray(uint32_t mode,int count,const void *const *list) { if (list) primitives(mode,count,[&](int i) { return vertex(list[i]); }); }
API(void) grDrawVertexArrayContiguous(uint32_t mode,int count,const void *first,uint32_t stride) {
    if (first) primitives(mode,count,[&](int i) { return vertex(static_cast<const char *>(first)+size_t(i)*stride); });
}

// States
API(void) grFogMode(int mode) {
    int kind=mode&0xff;
    if (kind==1) { missing("fog by a coordinate of its own"); kind=FOG_OFF; }
    if (kind==4) kind=FOG_ALPHA;
    glide.change([&](State &s) { s.fogMode=kind|(mode&(FOG_MULT2|FOG_ADD2)); });
}
API(void) grLoadGammaTable(uint32_t count,const uint32_t *red,const uint32_t *green,const uint32_t *blue) {
    if (!count || !red || !green || !blue) return;
    const uint32_t *const parts[]={red,green,blue};
    glide.gamma([&](int n,int i) { return (parts[n][std::min<uint32_t>(i*count/256,count-1)]&255)/255.; });
}
API(void) guGammaCorrectionRGB(float red,float green,float blue) {
    const float parts[]={red,green,blue};
    if (red>0 && green>0 && blue>0) glide.gamma([&](int n,int i) { return std::pow(i/255.,1./parts[n]); });
}

// Textures. Sizes and shapes are powers of two here: 8 for 256 pixels, and from 3 for 8 to 1 down to -3 for 1 to 8.
static int levelOf(int power) { return 8-power; }
static int shapeOf(int power) { return 3-power; }
static GrTexInfo converted(const GrTexInfo &t) { return {levelOf(t.small),levelOf(t.large),shapeOf(t.aspect),t.format,t.data}; }
API(uint32_t) grTexCalcMemRequired(int small,int large,int shape,int format) {
    small=levelOf(small); large=levelOf(large); shape=shapeOf(shape);
    return sound(small,large,shape,format) ? (levelOffset(large,small+1,shape,format,3)+7)&~7u : 0;
}
API(uint32_t) grTexTextureMemRequired(uint32_t evenOdd,const GrTexInfo *given) {
    if (!given) return 0;
    const auto t=converted(*given);
    return sound(t.small,t.large,t.aspect,t.format) ? (levelOffset(t.large,t.small+1,t.aspect,t.format,evenOdd)+7)&~7u : 0;
}
API(void) grTexSource(int n,uint32_t address,uint32_t evenOdd,const GrTexInfo *given) {
    if (!given) return;
    const auto t=converted(*given);
    if (!sound(t.small,t.large,t.aspect,t.format)) { missing("a texture of this kind"); return; }
    UNIT(u.address=address; u.evenOdd=evenOdd&3; u.small=t.small; u.large=t.large; u.shape=t.aspect; u.format=t.format; u.sourced=1;);
}
API(void) grTexClampMode(int n,int across,int down) { UNIT(u.clampS=across&3; u.clampT=down&3;); } // 2 mirrors
API(void) grTexNCCTable(uint32_t table) { for (int n=0;n<TMUS;n++) { UNIT(u.ncc=table&1;); } }
API(void) grTexMultibaseAddress(int n,uint32_t range,uint32_t address,uint32_t,const GrTexInfo *) { if (range<4) { UNIT(u.bases[3-range]=address;); } }
API(int) grTexDownloadMipMapLevelPartial(int n,uint32_t start,int level,int large,int shape,int format,uint32_t evenOdd,const void *data,int first,int last_) {
    glide.download(n,start,levelOf(level),levelOf(large),shapeOf(shape),format,evenOdd,data,first,last_);
    return 1;
}
API(void) grTexDownloadMipMapLevel(int n,uint32_t start,int level,int large,int shape,int format,uint32_t evenOdd,const void *data) {
    glide.download(n,start,levelOf(level),levelOf(large),shapeOf(shape),format,evenOdd,data,0,255);
}
API(void) grTexDownloadMipMap(int n,uint32_t start,uint32_t evenOdd,const GrTexInfo *given) {
    if (given) glide.downloadAll(n,start,evenOdd,converted(*given));
}
// Both units get the same tables.
API(void) grTexDownloadTablePartial(uint32_t type,const void *data,int first,int last_) {
    if (type>TABLE_PALETTE) missing("palettes with alpha");
    for (int n=0;n<TMUS;n++) glide.table(n,type,data,first,last_);
}
API(void) grTexDownloadTable(uint32_t type,const void *data) { grTexDownloadTablePartial(type,data,0,255); }

// The frame buffer
API(int) grLfbWriteRegion(int buffer,uint32_t x,uint32_t y,int mode,uint32_t w,uint32_t h,int pipeline,int stride,const void *from) {
    if (pipeline) missing("frame buffer writes through the pixel units");
    return glide.writeRegion(buffer,x,y,mode,w,h,stride,from);
}
