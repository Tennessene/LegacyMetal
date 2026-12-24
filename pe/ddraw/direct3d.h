// Direct3D 7 on the core of Direct3D 9. Included by ddraw.cpp.
// A DirectDraw object has one device of the core, whatever the program creates. DirectDraw keeps the pixels of
// every surface in memory. Surfaces that Direct3D uses have a twin on the graphics card, see SurfacePixels.

HRESULT said(HRESULT hr) { return SUCCEEDED(hr) ? hr : hr==E_OUTOFMEMORY ? DDERR_OUTOFMEMORY : DDERR_INVALIDPARAMS; }
void missing(const char *name) {
    static std::vector<const char *> seen;
    if (std::find(seen.begin(),seen.end(),name)!=seen.end()) return;
    seen.push_back(name);
    std::fprintf(stderr,"LegacyMetal unsupported %s\n",name);
}

struct Device7;
struct Direct3D final : IDirect3D7 {
    Draw *const draw;
    nine::IDirect3D9 *parent=nullptr;
    nine::IDirect3DDevice9 *real=nullptr;
    HWND window=nullptr; // The core wants one. Pictures go through DirectDraw.
    Device7 *current=nullptr, *devices=nullptr; // Whose states the core has, and all of them
    std::map<nine::IDirect3DBaseTexture9 *,Surface *> owners;
    std::map<DWORD,nine::IDirect3DVertexDeclaration9 *> layouts;
    nine::IDirect3DIndexBuffer9 *indices=nullptr; // Indices that come with a call for vertices in a buffer
    enum { INDEX_ROOM=1<<17 };
    UINT indexAt=0;
    explicit Direct3D(Draw *owner) : draw(owner) {}
    ~Direct3D();
    bool start();
    nine::IDirect3DVertexDeclaration9 *layout(DWORD fvf);
    bool fit(Surface *);
    void refresh(Surface *);

    HRESULT make(REFGUID,Surface *,Device7 **);
    void rekey(Surface *);
    // Direct3D 1 to 3 name textures, materials and matrices by numbers.
    enum Kind { NOTHING, TEXTURE, MATERIAL, MATRIX };
    struct Named { Kind kind; void *object; };
    std::vector<Named> named;
    DWORD name(Kind kind,void *object) {
        for (size_t i=0;i<named.size();i++) if (named[i].kind==NOTHING) { named[i]={kind,object}; return DWORD(i+1); }
        named.push_back({kind,object});
        return DWORD(named.size());
    }
    void *find(Kind kind,DWORD handle) const { return handle && handle<=named.size() && named[handle-1].kind==kind ? named[handle-1].object : nullptr; }
    void forget(DWORD handle) { if (handle && handle<=named.size()) named[handle-1]={NOTHING,nullptr}; }
    struct OldDirect3D *old[3]={}; // One for each version
    void dropOld();

    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return draw->QueryInterface(id,out); }
    ULONG WINAPI AddRef() override { return draw->AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return draw->Release(); }
    HRESULT WINAPI EnumDevices(LPD3DENUMDEVICESCALLBACK7,void *) override;
    HRESULT WINAPI CreateDevice(REFCLSID,IDirectDrawSurface7 *,IDirect3DDevice7 **) override;
    HRESULT WINAPI CreateVertexBuffer(D3DVERTEXBUFFERDESC *,IDirect3DVertexBuffer7 **,DWORD) override;
    HRESULT WINAPI EnumZBufferFormats(REFCLSID,LPD3DENUMPIXELFORMATSCALLBACK,void *) override;
    HRESULT WINAPI EvictManagedTextures() override { return D3D_OK; } // Memory is shared, nothing has to go
};
IDirect3D7 *Draw::direct3D() {
    if (!early) early=new Direct3D(this);
    return early;
}
void Draw::dropDirect3D() {
    delete early;
    early=nullptr;
}
bool Direct3D::start() {
    if (real) return true;
    linePatterns=true;
    window=CreateWindowExA(0,"STATIC","",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleA(nullptr),nullptr);
    parent=nine::Direct3DCreate9(D3D_SDK_VERSION);
    if (!window || !parent) return false;
    nine::D3DPRESENT_PARAMETERS p{};
    p.BackBufferWidth=p.BackBufferHeight=1;
    p.BackBufferFormat=nine::D3DFMT_X8R8G8B8;
    p.SwapEffect=nine::D3DSWAPEFFECT_DISCARD;
    p.Windowed=TRUE;
    if (FAILED(parent->CreateDevice(0,nine::D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&real))) return false;
    return SUCCEEDED(real->CreateIndexBuffer(INDEX_ROOM,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,nine::D3DFMT_INDEX16,nine::D3DPOOL_DEFAULT,&indices,nullptr));
}
Direct3D::~Direct3D() {
    dropOld();
    for (auto &n : named) if (n.kind==MATRIX) delete static_cast<D3DMATRIX *>(n.object);
    for (auto &l : layouts) if (l.second) l.second->Release();
    if (indices) indices->Release();
    if (real) real->Release();
    if (parent) parent->Release();
    if (window) DestroyWindow(window);
}

// Vertex layouts
UINT strideOf(DWORD fvf) {
    const DWORD position=fvf & D3DFVF_POSITION_MASK;
    UINT size=position==D3DFVF_XYZRHW ? 16 : position ? 12 : 0;
    if (position>=D3DFVF_XYZB1) size+=(position-D3DFVF_XYZB1)/2*4+4;
    if (fvf & D3DFVF_NORMAL) size+=12;
    for (DWORD bit : {DWORD(D3DFVF_RESERVED1),DWORD(D3DFVF_DIFFUSE),DWORD(D3DFVF_SPECULAR)}) if (fvf & bit) size+=4;
    static constexpr BYTE floats[]={2,3,4,1};
    const DWORD count=(fvf & D3DFVF_TEXCOUNT_MASK)>>D3DFVF_TEXCOUNT_SHIFT;
    for (DWORD i=0;i<count;i++) size+=floats[fvf>>(16+i*2)&3]*4;
    return size;
}
bool validLayout(DWORD fvf) { return (fvf & D3DFVF_POSITION_MASK) && ((fvf & D3DFVF_TEXCOUNT_MASK)>>D3DFVF_TEXCOUNT_SHIFT)<=8; }
nine::IDirect3DVertexDeclaration9 *Direct3D::layout(DWORD fvf) {
    auto found=layouts.find(fvf);
    if (found!=layouts.end()) return found->second;
    std::vector<nine::D3DVERTEXELEMENT9> list;
    WORD at=0;
    auto add=[&](int type,WORD size,int usage,int index=0) {
        list.push_back({0,at,BYTE(type),nine::D3DDECLMETHOD_DEFAULT,BYTE(usage),BYTE(index)});
        at+=size;
    };
    const DWORD position=fvf & D3DFVF_POSITION_MASK;
    if (position==D3DFVF_XYZRHW) add(nine::D3DDECLTYPE_FLOAT4,16,nine::D3DDECLUSAGE_POSITIONT);
    else add(nine::D3DDECLTYPE_FLOAT3,12,nine::D3DDECLUSAGE_POSITION);
    if (position>=D3DFVF_XYZB1) {
        const int weights=(position-D3DFVF_XYZB1)/2+1;
        add(nine::D3DDECLTYPE_FLOAT1+std::min(weights,4)-1,WORD(weights*4),nine::D3DDECLUSAGE_BLENDWEIGHT);
    }
    if (fvf & D3DFVF_NORMAL) add(nine::D3DDECLTYPE_FLOAT3,12,nine::D3DDECLUSAGE_NORMAL);
    if (fvf & D3DFVF_RESERVED1) at+=4;
    if (fvf & D3DFVF_DIFFUSE) add(nine::D3DDECLTYPE_D3DCOLOR,4,nine::D3DDECLUSAGE_COLOR);
    if (fvf & D3DFVF_SPECULAR) add(nine::D3DDECLTYPE_D3DCOLOR,4,nine::D3DDECLUSAGE_COLOR,1);
    const DWORD count=(fvf & D3DFVF_TEXCOUNT_MASK)>>D3DFVF_TEXCOUNT_SHIFT;
    static constexpr BYTE floats[]={2,3,4,1};
    for (DWORD i=0;i<count;i++) {
        const BYTE n=floats[fvf>>(16+i*2)&3];
        add(nine::D3DDECLTYPE_FLOAT1+n-1,n*4,nine::D3DDECLUSAGE_TEXCOORD,i);
    }
    list.push_back({0xff,0,nine::D3DDECLTYPE_UNUSED,0,0,0});
    nine::IDirect3DVertexDeclaration9 *made=nullptr;
    real->CreateVertexDeclaration(list.data(),&made);
    return layouts[fvf]=made;
}
// How many triangles, lines or points so many corners make. Zero when they do not fit.
DWORD partsOf(D3DPRIMITIVETYPE type,DWORD corners) {
    switch (type) {
        case D3DPT_POINTLIST: return corners;
        case D3DPT_LINELIST: return corners/2;
        case D3DPT_LINESTRIP: return corners>1 ? corners-1 : 0;
        case D3DPT_TRIANGLELIST: return corners/3;
        case D3DPT_TRIANGLESTRIP: case D3DPT_TRIANGLEFAN: return corners>2 ? corners-2 : 0;
        default: return 0;
    }
}

// Twins
nine::D3DFORMAT twinFormat(const SurfacePixels &p) {
    if (p.special) return nine::D3DFORMAT(p.special);
    if (p.keyed) return nine::D3DFMT_A8R8G8B8;
    switch (p.frame->format) {
        case LM_XRGB32: return p.alpha ? nine::D3DFMT_A8R8G8B8 : nine::D3DFMT_X8R8G8B8;
        case LM_RGB565: return nine::D3DFMT_R5G6B5;
        case LM_RGB555: return p.alpha ? nine::D3DFMT_A1R5G5B5 : nine::D3DFMT_X1R5G5B5;
        case LM_ARGB4444: return nine::D3DFMT_A4R4G4B4;
        default: return nine::D3DFMT_X8R8G8B8; // Converted on the way
    }
}
bool converts(const SurfacePixels &p) { return p.converted(); }
// Gives a surface its twin. A texture gets one for each level.
bool Direct3D::fit(Surface *s) {
    if (s->pixels->twin) return true;
    if (!start() || !s->pixels->frame) return false;
    const DWORD caps=s->desc.ddsCaps.dwCaps;
    if (caps & DDSCAPS_ZBUFFER) {
        const auto &f=s->desc.ddpfPixelFormat;
        const auto format=f.dwZBufferBitDepth==16 ? nine::D3DFMT_D16 : f.dwFlags & DDPF_STENCILBUFFER ? nine::D3DFMT_D24S8 : nine::D3DFMT_D24X8;
        if (FAILED(real->CreateDepthStencilSurface(s->desc.dwWidth,s->desc.dwHeight,format,nine::D3DMULTISAMPLE_NONE,0,FALSE,&s->pixels->twin,nullptr))) return false;
        return SUCCEEDED(s->fillDepth(s->bounds(),s->depthFill));
    }
    const bool target=caps & DDSCAPS_3DDEVICE;
    if (!(caps & DDSCAPS_TEXTURE))
        return SUCCEEDED(real->CreateRenderTarget(s->desc.dwWidth,s->desc.dwHeight,twinFormat(*s->pixels),nine::D3DMULTISAMPLE_NONE,0,FALSE,&s->pixels->twin,nullptr));
    Surface *first=s->top();
    if (target && first->pixels->special) return false;
    UINT levels=0;
    for (auto l=first;l;l=l->smaller) levels++;
    first->eachLevel([&](Surface *l) { l->pixels->keyed=first->keyWanted && !target; });
    const DWORD usage=target ? D3DUSAGE_RENDERTARGET : 0;
    if (first->more.dwCaps2 & DDSCAPS2_CUBEMAP) {
        nine::IDirect3DCubeTexture9 *made=nullptr;
        if (FAILED(real->CreateCubeTexture(first->desc.dwWidth,levels,usage,twinFormat(*first->pixels),nine::D3DPOOL_DEFAULT,&made,nullptr))) return false;
        first->texture=made;
        for (auto side=first;side;side=side->side) {
            UINT n=0;
            for (auto l=side;l;l=l->smaller) made->GetCubeMapSurface(nine::D3DCUBEMAP_FACES(side->sideNumber()),n++,&l->pixels->twin);
        }
    } else {
        nine::IDirect3DTexture9 *made=nullptr;
        if (FAILED(real->CreateTexture(first->desc.dwWidth,first->desc.dwHeight,levels,usage,twinFormat(*first->pixels),nine::D3DPOOL_DEFAULT,&made,nullptr))) return false;
        first->texture=made;
        UINT n=0;
        for (auto l=first;l;l=l->smaller) made->GetSurfaceLevel(n++,&l->pixels->twin);
    }
    owners[first->texture]=first;
    return true;
}
// A texture whose color key counts needs a twin in another format.
void Direct3D::rekey(Surface *s) {
    if (!s->texture || s->keyWanted==s->pixels->keyed || (s->desc.ddsCaps.dwCaps & DDSCAPS_3DDEVICE)) return;
    s->eachLevel([](Surface *l) { l->pixels->part(); });
    owners.erase(s->texture);
    s->texture->Release();
    s->texture=nullptr;
    fit(s);
}
// The palette that a drawn surface is seen with. Hidden pictures of a chain follow the visible one.
Palette *Surface::targetColors() const {
    auto found=palette ? palette : root && root->palette ? root->palette : draw->primary ? draw->primary->palette : nullptr;
    return static_cast<Palette *>(found);
}
// Turns drawn colors into numbers of the nearest color, or into three bytes.
void SurfacePixels::fold(const DWORD *in) {
    const DWORD w=frame->src_width, h=frame->src_height;
    auto row=[&](DWORD y) { return reinterpret_cast<BYTE *>(frame+1)+y*frame->pitch; };
    if (frame->format==LM_BGR24) {
        for (DWORD y=0;y<h;y++) for (DWORD x=0;x<w;x++) reinterpret_cast<BGR24 *>(row(y))[x]=in[size_t(y)*w+x];
        return;
    }
    // One answer for each step of four in every color. The colors of the palette itself come first.
    static std::vector<short> table;
    static DWORD known=0;
    const auto cell=[](DWORD r,DWORD g,DWORD b) { return (r>>2)<<12|(g>>2)<<6|b>>2; };
    if (table.empty() || known!=shownVersion) {
        known=shownVersion;
        table.assign(1<<18,-1);
        for (int i=255;i>=0;i--) table[cell(shown[i].peRed,shown[i].peGreen,shown[i].peBlue)]=short(i);
    }
    for (DWORD y=0;y<h;y++) for (DWORD x=0;x<w;x++) {
        const DWORD c=in[size_t(y)*w+x];
        const int r=c>>16&255, g=c>>8&255, b=c&255;
        // Several numbers can have one color. A pixel that did not change keeps its own.
        const auto &old=shown[row(y)[x]];
        if (old.peRed==r && old.peGreen==g && old.peBlue==b) continue;
        short &answer=table[cell(r,g,b)];
        if (answer<0) {
            const int red=(r&~3)+2, green=(g&~3)+2, blue=(b&~3)+2;
            int least=INT_MAX;
            for (int i=0;i<256;i++) {
                const int dr=shown[i].peRed-red, dg=shown[i].peGreen-green, db=shown[i].peBlue-blue, away=dr*dr+dg*dg+db*db;
                if (away<least) { least=away; answer=short(i); }
            }
        }
        row(y)[x]=BYTE(answer);
    }
}
// The color of a pixel with alpha
DWORD fullColor(const SurfacePixels &p,const Palette *colors,const BYTE *row,DWORD x) {
    const auto wide=[](DWORD v,DWORD most) { return (v*255+most/2)/most; };
    switch (p.frame->format) {
        case LM_INDEX8: {
            if (!colors) return 0xff000000;
            const auto &c=colors->colors[row[x]];
            return 0xff000000|c.peRed<<16|c.peGreen<<8|c.peBlue;
        }
        case LM_BGR24: return 0xff000000|row[x*3+2]<<16|row[x*3+1]<<8|row[x*3];
        case LM_RGB565: { const DWORD c=reinterpret_cast<const WORD *>(row)[x]; return 0xff000000|wide(c>>11,31)<<16|wide(c>>5&63,63)<<8|wide(c&31,31); }
        case LM_RGB555: {
            const DWORD c=reinterpret_cast<const WORD *>(row)[x];
            return (!p.alpha || c>>15 ? 0xff000000 : 0)|wide(c>>10&31,31)<<16|wide(c>>5&31,31)<<8|wide(c&31,31);
        }
        case LM_ARGB4444: { const DWORD c=reinterpret_cast<const WORD *>(row)[x]; return ((c&0xf000)<<12|(c&0xf00)<<8|(c&0xf0)<<4|(c&15))*17; }
        default: { const DWORD c=reinterpret_cast<const DWORD *>(row)[x]; return p.alpha ? c : c|0xff000000; }
    }
}
// The number that a color key is compared with
DWORD rawColor(const SurfacePixels &p,const BYTE *row,DWORD x) {
    switch (pixel_bytes(p.frame->format)) {
        case 1: return row[x];
        case 2: return reinterpret_cast<const WORD *>(row)[x] & (p.alpha && p.frame->format==LM_RGB555 ? 0x7fff : 0xffff);
        case 3: return row[x*3+2]<<16|row[x*3+1]<<8|row[x*3];
        default: return reinterpret_cast<const DWORD *>(row)[x]&0xffffff;
    }
}
// Brings the twin up to date with what the program wrote.
void Direct3D::refresh(Surface *s) {
    auto &p=*s->pixels;
    if (p.ahead) return;
    if (p.client) { p.pull(); p.version=SurfacePixels::nextVersion(); } // It may have changed without a word
    Surface *first=s->top();
    auto colors=p.frame->format!=LM_INDEX8 ? nullptr : first->desc.ddsCaps.dwCaps & DDSCAPS_3DDEVICE ? first->targetColors() : static_cast<Palette *>(first->palette);
    const DWORD key=first->desc.ddckCKSrcBlt.dwColorSpaceLowValue;
    if (p.sent==p.version && (!colors || s->paletteSent==colors->version) && (!p.keyed || s->keySent==key)) return;
    p.sent=p.version;
    if (!converts(p) && !p.keyed) { corePut(p.twin,p.frame+1,p.frame->pitch); return; }
    const DWORD w=s->desc.dwWidth, h=s->desc.dwHeight;
    std::vector<DWORD> wide(size_t(w)*h);
    for (DWORD y=0;y<h;y++) {
        const BYTE *in=s->pixel<BYTE>(0,y);
        DWORD *to=&wide[size_t(y)*w];
        for (DWORD x=0;x<w;x++) to[x]=p.keyed && rawColor(p,in,x)==key ? 0 : fullColor(p,colors,in,x)|(p.keyed ? 0xff000000 : 0);
    }
    s->keySent=key;
    if (colors) s->paletteSent=colors->version;
    corePut(p.twin,wide.data(),w*4);
}
HRESULT Surface::fillDepth(const RECT &area,DWORD value) {
    const auto &f=desc.ddpfPixelFormat;
    for (LONG y=area.top;y<area.bottom;y++) {
        if (f.dwZBufferBitDepth==16) std::fill_n(pixel<WORD>(area.left,y),area.right-area.left,WORD(value));
        else std::fill_n(pixel<DWORD>(area.left,y),area.right-area.left,value);
    }
    if (!pixels->twin) {
        depthFill=value;
        return DD_OK;
    }
    const bool stencil=f.dwFlags & DDPF_STENCILBUFFER;
    const double z=f.dwZBufferBitDepth==16 ? (value & 0xffff)/65535. : f.dwZBitMask==0xffffff ? (value & 0xffffff)/16777215. : value/4294967295.;
    coreFillDepth(pixels->twin,area,float(z),value>>24,stencil ? 3 : 1);
    return DD_OK;
}

// What programs learn about the device
void describe(REFGUID id,D3DDEVICEDESC7 *out) {
    *out={};
    const bool transforms=id==IID_IDirect3DTnLHalDevice, card=transforms || id==IID_IDirect3DHALDevice;
    out->dwDevCaps=D3DDEVCAPS_FLOATTLVERTEX|D3DDEVCAPS_EXECUTESYSTEMMEMORY|D3DDEVCAPS_TLVERTEXSYSTEMMEMORY|D3DDEVCAPS_DRAWPRIMTLVERTEX|
        D3DDEVCAPS_DRAWPRIMITIVES2|D3DDEVCAPS_DRAWPRIMITIVES2EX|D3DDEVCAPS_CANRENDERAFTERFLIP;
    if (card) out->dwDevCaps|=D3DDEVCAPS_EXECUTEVIDEOMEMORY|D3DDEVCAPS_TLVERTEXVIDEOMEMORY|D3DDEVCAPS_TEXTUREVIDEOMEMORY|D3DDEVCAPS_HWRASTERIZATION;
    else out->dwDevCaps|=D3DDEVCAPS_TEXTURESYSTEMMEMORY|D3DDEVCAPS_TEXTUREVIDEOMEMORY;
    if (transforms) out->dwDevCaps|=D3DDEVCAPS_HWTRANSFORMANDLIGHT;
    D3DPRIMCAPS &t=out->dpcTriCaps;
    t.dwSize=sizeof t;
    t.dwMiscCaps=D3DPMISCCAPS_MASKZ|D3DPMISCCAPS_LINEPATTERNREP|D3DPMISCCAPS_CULLNONE|D3DPMISCCAPS_CULLCW|D3DPMISCCAPS_CULLCCW;
    t.dwRasterCaps=D3DPRASTERCAPS_DITHER|D3DPRASTERCAPS_PAT|D3DPRASTERCAPS_ZTEST|D3DPRASTERCAPS_FOGVERTEX|D3DPRASTERCAPS_FOGTABLE|D3DPRASTERCAPS_MIPMAPLODBIAS|
        D3DPRASTERCAPS_ZBIAS|D3DPRASTERCAPS_ANISOTROPY|D3DPRASTERCAPS_WFOG|D3DPRASTERCAPS_ZFOG|D3DPRASTERCAPS_FOGRANGE;
    t.dwZCmpCaps=t.dwAlphaCmpCaps=0xff;
    t.dwSrcBlendCaps=0x1fff;
    t.dwDestBlendCaps=0x3ff;
    t.dwShadeCaps=D3DPSHADECAPS_COLORFLATRGB|D3DPSHADECAPS_COLORGOURAUDRGB|D3DPSHADECAPS_SPECULARFLATRGB|D3DPSHADECAPS_SPECULARGOURAUDRGB|
        D3DPSHADECAPS_ALPHAFLATBLEND|D3DPSHADECAPS_ALPHAGOURAUDBLEND|D3DPSHADECAPS_FOGFLAT|D3DPSHADECAPS_FOGGOURAUD;
    t.dwTextureCaps=D3DPTEXTURECAPS_PERSPECTIVE|D3DPTEXTURECAPS_ALPHA|D3DPTEXTURECAPS_BORDER|D3DPTEXTURECAPS_PROJECTED|D3DPTEXTURECAPS_CUBEMAP;
    t.dwTextureFilterCaps=D3DPTFILTERCAPS_NEAREST|D3DPTFILTERCAPS_LINEAR|D3DPTFILTERCAPS_MIPNEAREST|D3DPTFILTERCAPS_MIPLINEAR|D3DPTFILTERCAPS_LINEARMIPNEAREST|
        D3DPTFILTERCAPS_LINEARMIPLINEAR|D3DPTFILTERCAPS_MINFPOINT|D3DPTFILTERCAPS_MINFLINEAR|D3DPTFILTERCAPS_MINFANISOTROPIC|D3DPTFILTERCAPS_MIPFPOINT|
        D3DPTFILTERCAPS_MIPFLINEAR|D3DPTFILTERCAPS_MAGFPOINT|D3DPTFILTERCAPS_MAGFLINEAR|D3DPTFILTERCAPS_MAGFANISOTROPIC;
    t.dwTextureBlendCaps=D3DPTBLENDCAPS_DECAL|D3DPTBLENDCAPS_MODULATE|D3DPTBLENDCAPS_DECALALPHA|D3DPTBLENDCAPS_MODULATEALPHA|D3DPTBLENDCAPS_COPY|D3DPTBLENDCAPS_ADD;
    t.dwTextureAddressCaps=D3DPTADDRESSCAPS_WRAP|D3DPTADDRESSCAPS_MIRROR|D3DPTADDRESSCAPS_CLAMP|D3DPTADDRESSCAPS_BORDER|D3DPTADDRESSCAPS_INDEPENDENTUV;
    out->dpcLineCaps=t;
    out->dwDeviceRenderBitDepth=DDBD_16|DDBD_32|(card ? 0 : DDBD_8);
    out->dwDeviceZBufferBitDepth=DDBD_16|DDBD_24|DDBD_32;
    out->dwMinTextureWidth=out->dwMinTextureHeight=1;
    out->dwMaxTextureWidth=out->dwMaxTextureHeight=LM_MAX_DIM;
    out->dwMaxTextureRepeat=8192;
    out->dwMaxTextureAspectRatio=LM_MAX_DIM;
    out->dwMaxAnisotropy=16;
    out->dvGuardBandLeft=out->dvGuardBandTop=-32768;
    out->dvGuardBandRight=out->dvGuardBandBottom=32768;
    out->dwStencilCaps=0xff;
    out->dwFVFCaps=8;
    out->dwTextureOpCaps=0x03ffffff & ~(D3DTEXOPCAPS_PREMODULATE);
    out->wMaxTextureBlendStages=out->wMaxSimultaneousTextures=8;
    out->dwMaxActiveLights=8;
    out->dvMaxVertexW=1e10f;
    out->deviceGUID=id;
    out->wMaxUserClipPlanes=6;
    out->wMaxVertexBlendMatrices=4;
    out->dwVertexProcessingCaps=D3DVTXPCAPS_TEXGEN|D3DVTXPCAPS_MATERIALSOURCE7|D3DVTXPCAPS_VERTEXFOG|D3DVTXPCAPS_DIRECTIONALLIGHTS|
        D3DVTXPCAPS_POSITIONALLIGHTS|D3DVTXPCAPS_LOCALVIEWER;
}
DDPIXELFORMAT colorFormat(DWORD bits,DWORD alpha,DWORD r,DWORD g,DWORD b) {
    DDPIXELFORMAT p{};
    p.dwSize=sizeof p;
    p.dwFlags=DDPF_RGB|(alpha ? DDPF_ALPHAPIXELS : 0);
    p.dwRGBBitCount=bits;
    p.dwRBitMask=r; p.dwGBitMask=g; p.dwBBitMask=b; p.dwRGBAlphaBitMask=alpha;
    return p;
}
DDPIXELFORMAT plainFormat(DWORD flags,DWORD fourcc,DWORD bits=0,DWORD a=0,DWORD b=0,DWORD c=0,DWORD alpha=0) {
    DDPIXELFORMAT p=colorFormat(bits,alpha,a,b,c);
    p.dwFlags=flags;
    p.dwFourCC=fourcc;
    return p;
}
DDPIXELFORMAT depthFormat(DWORD bits,DWORD stencil) {
    DDPIXELFORMAT p{};
    p.dwSize=sizeof p;
    p.dwFlags=DDPF_ZBUFFER|(stencil ? DDPF_STENCILBUFFER : 0);
    p.dwZBufferBitDepth=bits;
    p.dwStencilBitDepth=stencil;
    p.dwZBitMask=bits==16 ? 0xffff : 0xffffff;
    p.dwStencilBitMask=stencil ? 0xff000000 : 0;
    return p;
}
HRESULT WINAPI Direct3D::EnumDevices(LPD3DENUMDEVICESCALLBACK7 callback,void *context) { Hold turn;
    if (!callback) return DDERR_INVALIDPARAMS;
    static const struct { const GUID *id; const char *text, *name; } all[]={
        {&IID_IDirect3DRGBDevice,"LegacyMetal without hardware features","RGB Emulation"},
        {&IID_IDirect3DHALDevice,"LegacyMetal on the graphics card","Direct3D HAL"},
        {&IID_IDirect3DTnLHalDevice,"LegacyMetal with transform and lighting","Direct3D T&L HAL"}};
    for (auto &d : all) {
        D3DDEVICEDESC7 desc;
        char text[60], name[40]; // Programs may write into them
        describe(*d.id,&desc);
        lstrcpyA(text,d.text);
        lstrcpyA(name,d.name);
        if (callback(text,name,&desc,context)!=D3DENUMRET_OK) break;
    }
    return D3D_OK;
}
HRESULT WINAPI Direct3D::EnumZBufferFormats(REFCLSID id,LPD3DENUMPIXELFORMATSCALLBACK callback,void *context) { Hold turn;
    if (!callback) return DDERR_INVALIDPARAMS;
    if (id!=IID_IDirect3DTnLHalDevice && id!=IID_IDirect3DHALDevice && id!=IID_IDirect3DRGBDevice) return DDERR_INVALIDPARAMS;
    for (DDPIXELFORMAT f : {depthFormat(16,0),depthFormat(32,0),depthFormat(32,8)}) if (callback(&f,context)!=D3DENUMRET_OK) break;
    return D3D_OK;
}

struct VertexBuffer7 final : Object<VertexBuffer7,IDirect3DVertexBuffer7,&IID_IDirect3DVertexBuffer7> {
    Direct3D *const parent;
    const D3DVERTEXBUFFERDESC desc;
    nine::IDirect3DVertexBuffer9 *const real;
    const UINT stride;
    bool optimized=false;
    LONG locks=0;
    VertexBuffer7(Direct3D *p,const D3DVERTEXBUFFERDESC &d,nine::IDirect3DVertexBuffer9 *r) : parent(p), desc(d), real(r), stride(strideOf(d.dwFVF)) { parent->AddRef(); }
    ~VertexBuffer7() { real->Release(); parent->Release(); }
    HRESULT WINAPI Lock(DWORD flags,void **data,DWORD *size) override { Hold turn;
        if (!data) return DDERR_INVALIDPARAMS;
        if (optimized) return D3DERR_VERTEXBUFFEROPTIMIZED;
        // The core keeps the bytes in memory as well, so reading is cheap.
        DWORD how=0;
        if (flags & DDLOCK_READONLY) how=D3DLOCK_READONLY;
        else if (flags & DDLOCK_DISCARDCONTENTS) how=D3DLOCK_DISCARD;
        else if (flags & DDLOCK_NOOVERWRITE) how=D3DLOCK_NOOVERWRITE;
        const HRESULT hr=real->Lock(0,0,data,how);
        if (FAILED(hr)) return said(hr);
        locks++;
        if (size) *size=desc.dwNumVertices*stride;
        return D3D_OK;
    }
    HRESULT WINAPI Unlock() override { Hold turn;
        if (!locks) return D3DERR_VERTEXBUFFERUNLOCKFAILED;
        locks--;
        return said(real->Unlock());
    }
    HRESULT WINAPI GetVertexBufferDesc(D3DVERTEXBUFFERDESC *out) override { Hold turn;
        if (!out || out->dwSize!=sizeof *out) return DDERR_INVALIDPARAMS;
        *out=desc;
        if (optimized) out->dwCaps|=D3DVBCAPS_OPTIMIZED;
        return D3D_OK;
    }
    HRESULT WINAPI Optimize(IDirect3DDevice7 *device,DWORD) override { Hold turn;
        if (!device) return DDERR_INVALIDPARAMS;
        if (locks) return D3DERR_VERTEXBUFFERLOCKED;
        if (optimized) return D3DERR_VERTEXBUFFEROPTIMIZED;
        optimized=true;
        return D3D_OK;
    }
    HRESULT WINAPI ProcessVertices(DWORD,DWORD,DWORD,IDirect3DVertexBuffer7 *,DWORD,IDirect3DDevice7 *,DWORD) override;
    HRESULT WINAPI ProcessVerticesStrided(DWORD,DWORD,DWORD,D3DDRAWPRIMITIVESTRIDEDDATA *,DWORD,IDirect3DDevice7 *,DWORD) override;
    HRESULT process(DWORD op,DWORD at,DWORD count,nine::IDirect3DVertexBuffer9 *from,UINT stride,DWORD fvf,DWORD first,Device7 *);
};
HRESULT WINAPI Direct3D::CreateVertexBuffer(D3DVERTEXBUFFERDESC *d,IDirect3DVertexBuffer7 **out,DWORD flags) { Hold turn;
    if (!out) return DDERR_INVALIDPARAMS;
    *out=nullptr;
    if (!d || d->dwSize!=sizeof *d || flags || !validLayout(d->dwFVF) || !d->dwNumVertices || d->dwNumVertices>D3DMAXNUMVERTICES) return DDERR_INVALIDPARAMS;
    if (!start()) return DDERR_GENERIC;
    nine::IDirect3DVertexBuffer9 *made=nullptr;
    // ProcessVertices needs to know the layout of its target.
    const HRESULT hr=real->CreateVertexBuffer(d->dwNumVertices*strideOf(d->dwFVF),D3DUSAGE_DYNAMIC,d->dwFVF & D3DFVF_RESERVED1 ? 0 : d->dwFVF,nine::D3DPOOL_DEFAULT,&made,nullptr);
    if (FAILED(hr)) return said(hr);
    *out=new VertexBuffer7(this,*d,made);
    return D3D_OK;
}

struct Device7 final : Object<Device7,IDirect3DDevice7,&IID_IDirect3DDevice7> {
    Direct3D *const parent;
    nine::IDirect3DDevice9 *const real;
    const GUID kind;
    Surface *target;
    Device7 *following;
    Surface *bound[8]={}; // With a reference
    nine::IDirect3DStateBlock9 *rest=nullptr; // Our states while another device has the core
    std::map<DWORD,nine::IDirect3DStateBlock9 *> blocks;
    DWORD nextBlock=1;
    bool recording=false, scene=false;
    bool old=false; // Made for Direct3D 1 to 3
    const DWORD *stipple=nullptr; // Their pattern for triangles, when it is on
    nine::D3DVIEWPORT9 view{};
    POINT room; // The size that the program counts in, which is that of the target or of the window
    D3DCLIPSTATUS clipped{};
    Device7(Direct3D *p,REFGUID id,Surface *t) : parent(p), real(p->real), kind(id), target(t), following(p->devices), room{LONG(t->desc.dwWidth),LONG(t->desc.dwHeight)} {
        parent->AddRef();
        target->AddRef();
        parent->devices=this;
        clipped.dwFlags=D3DCLIPSTATUS_STATUS;
        clipped.dwStatus=0;
    }
    ~Device7() {
        take();
        for (DWORD i=0;i<8;i++) { real->SetTexture(i,nullptr); if (bound[i]) bound[i]->Release(); }
        for (auto &b : blocks) b.second->Release();
        if (rest) rest->Release();
        real->SetDepthStencilSurface(nullptr);
        nine::IDirect3DSurface9 *own=nullptr; // The core lets go of our target when it gets its own back.
        if (SUCCEEDED(real->GetBackBuffer(0,0,nine::D3DBACKBUFFER_TYPE_MONO,&own))) { real->SetRenderTarget(0,own); own->Release(); }
        Device7 **at=&parent->devices;
        while (*at!=this) at=&(*at)->following;
        *at=following;
        parent->current=nullptr;
        target->Release();
        parent->Release();
    }
    // Makes the core hold the states of this device.
    void take() {
        if (parent->current==this) return;
        if (parent->current) {
            auto &other=*parent->current;
            if (other.rest) other.rest->Release();
            other.rest=nullptr;
            real->CreateStateBlock(nine::D3DSBT_ALL,&other.rest);
        }
        parent->current=this;
        if (rest) rest->Apply();
        else defaults();
    }
    void state(DWORD n,DWORD value) { real->SetRenderState(nine::D3DRENDERSTATETYPE(n),value); }
    void defaults() {
        for (DWORD s=0;s<256;s++) {
            DWORD v=0;
            switch (s) {
                case D3DRENDERSTATE_TEXTUREPERSPECTIVE: case D3DRENDERSTATE_ZWRITEENABLE: case D3DRENDERSTATE_LASTPIXEL: case D3DRENDERSTATE_CLIPPING:
                case D3DRENDERSTATE_LIGHTING: case D3DRENDERSTATE_COLORVERTEX: case D3DRENDERSTATE_LOCALVIEWER: v=TRUE; break;
                case D3DRENDERSTATE_ZENABLE: v=target->depth!=nullptr; break;
                case D3DRENDERSTATE_FILLMODE: v=D3DFILL_SOLID; break;
                case D3DRENDERSTATE_SHADEMODE: v=D3DSHADE_GOURAUD; break;
                case D3DRENDERSTATE_SRCBLEND: v=D3DBLEND_ONE; break;
                case D3DRENDERSTATE_DESTBLEND: v=D3DBLEND_ZERO; break;
                case D3DRENDERSTATE_CULLMODE: v=D3DCULL_CCW; break;
                case D3DRENDERSTATE_ZFUNC: v=D3DCMP_LESSEQUAL; break;
                case D3DRENDERSTATE_ALPHAFUNC: case D3DRENDERSTATE_STENCILFUNC: v=D3DCMP_ALWAYS; break;
                case D3DRENDERSTATE_STENCILFAIL: case D3DRENDERSTATE_STENCILZFAIL: case D3DRENDERSTATE_STENCILPASS: v=D3DSTENCILOP_KEEP; break;
                case D3DRENDERSTATE_STENCILMASK: case D3DRENDERSTATE_STENCILWRITEMASK: case D3DRENDERSTATE_TEXTUREFACTOR: v=~0u; break;
                case D3DRENDERSTATE_FOGTABLEEND: case D3DRENDERSTATE_FOGTABLEDENSITY: v=0x3f800000; break;
                case D3DRENDERSTATE_DIFFUSEMATERIALSOURCE: v=D3DMCS_COLOR1; break;
                case D3DRENDERSTATE_SPECULARMATERIALSOURCE: v=D3DMCS_COLOR2; break;
                case nine::D3DRS_COLORWRITEENABLE: v=15; break;
                case nine::D3DRS_MULTISAMPLEMASK: v=~0u; break;
                case nine::D3DRS_MULTISAMPLEANTIALIAS: v=TRUE; break;
                case nine::D3DRS_POINTSIZE: case nine::D3DRS_POINTSIZE_MIN: v=0x3f800000; break;
                case nine::D3DRS_POINTSIZE_MAX: v=0x42800000; break;
                case nine::D3DRS_BLENDOP: v=nine::D3DBLENDOP_ADD; break;
            }
            state(s,v);
        }
        for (DWORD i=0;i<8;i++) {
            real->SetTexture(i,nullptr);
            for (DWORD s=D3DTSS_COLOROP;s<=D3DTSS_TEXTURETRANSFORMFLAGS;s++) {
                DWORD v=0;
                switch (s) {
                    case D3DTSS_COLOROP: v=i ? D3DTOP_DISABLE : D3DTOP_MODULATE; break;
                    case D3DTSS_ALPHAOP: v=i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1; break;
                    case D3DTSS_COLORARG1: case D3DTSS_ALPHAARG1: v=D3DTA_TEXTURE; break;
                    case D3DTSS_COLORARG2: case D3DTSS_ALPHAARG2: v=D3DTA_CURRENT; break;
                    case D3DTSS_TEXCOORDINDEX: v=i; break;
                    case D3DTSS_ADDRESSU: case D3DTSS_ADDRESSV: v=D3DTADDRESS_WRAP; break;
                    case D3DTSS_MAGFILTER: v=D3DTFG_POINT; break;
                    case D3DTSS_MINFILTER: v=D3DTFN_POINT; break;
                    case D3DTSS_MIPFILTER: v=D3DTFP_NONE; break;
                    case D3DTSS_MAXANISOTROPY: v=1; break;
                }
                if (s!=D3DTSS_ADDRESS) stage(i,s,v);
            }
        }
        nine::D3DMATRIX one{};
        for (int i=0;i<4;i++) one.m[i][i]=1;
        for (DWORD t : {nine::D3DTS_VIEW,nine::D3DTS_PROJECTION}) real->SetTransform(nine::D3DTRANSFORMSTATETYPE(t),&one);
        for (DWORD t=0;t<8;t++) real->SetTransform(nine::D3DTRANSFORMSTATETYPE(nine::D3DTS_TEXTURE0+t),&one);
        for (DWORD t=0;t<4;t++) real->SetTransform(nine::D3DTRANSFORMSTATETYPE(256+t),&one);
        const nine::D3DMATERIAL9 plain{};
        real->SetMaterial(&plain);
        const float flat[4]={};
        for (DWORD i=0;i<6;i++) real->SetClipPlane(i,flat);
        view={0,0,target->desc.dwWidth,target->desc.dwHeight,0,1};
    }

    HRESULT WINAPI GetCaps(D3DDEVICEDESC7 *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        describe(kind,out);
        return D3D_OK;
    }
    HRESULT WINAPI EnumTextureFormats(LPD3DENUMPIXELFORMATSCALLBACK callback,void *context) override { Hold turn;
        if (!callback) return DDERR_INVALIDPARAMS;
        DDPIXELFORMAT indexed=colorFormat(8,0,0,0,0);
        indexed.dwFlags|=DDPF_PALETTEINDEXED8;
        for (DDPIXELFORMAT f : {colorFormat(32,0,0xff0000,0xff00,0xff),colorFormat(32,0xff000000,0xff0000,0xff00,0xff),colorFormat(16,0,0xf800,0x7e0,31),
                                colorFormat(16,0,0x7c00,0x3e0,31),colorFormat(16,0x8000,0x7c00,0x3e0,31),colorFormat(16,0xf000,0xf00,0xf0,15),indexed,
                                plainFormat(DDPF_FOURCC,MAKEFOURCC('D','X','T','1')),plainFormat(DDPF_FOURCC,MAKEFOURCC('D','X','T','2')),
                                plainFormat(DDPF_FOURCC,MAKEFOURCC('D','X','T','3')),plainFormat(DDPF_FOURCC,MAKEFOURCC('D','X','T','4')),
                                plainFormat(DDPF_FOURCC,MAKEFOURCC('D','X','T','5')),plainFormat(DDPF_LUMINANCE,0,8,0xff),
                                plainFormat(DDPF_LUMINANCE|DDPF_ALPHAPIXELS,0,16,0xff,0,0,0xff00),plainFormat(DDPF_ALPHA,0,8),
                                plainFormat(DDPF_BUMPDUDV,0,16,0xff,0xff00),plainFormat(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,0,16,0x1f,0x3e0,0xfc00),
                                plainFormat(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,0,32,0xff,0xff00,0xff0000)})
            if (callback(&f,context)!=D3DENUMRET_OK) break;
        return D3D_OK;
    }
    HRESULT WINAPI BeginScene() override { Hold turn;
        if (scene) return D3DERR_SCENE_IN_SCENE;
        if (target->surfaceLost()) return DDERR_SURFACELOST;
        scene=true;
        return D3D_OK;
    }
    HRESULT WINAPI EndScene() override { Hold turn;
        if (!scene) return D3DERR_SCENE_NOT_IN_SCENE;
        scene=false;
        // A picture drawn on the visible surface shows without a flip.
        return parent->draw->primary==target && target->pixels->ahead ? target->publish() : D3D_OK;
    }
    HRESULT WINAPI GetDirect3D(IDirect3D7 **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        parent->AddRef();
        *out=parent;
        return D3D_OK;
    }
    HRESULT WINAPI SetRenderTarget(IDirectDrawSurface7 *surface,DWORD) override { Hold turn;
        Surface *next=parent->draw->find(surface);
        if (!next) return DDERR_INVALIDPARAMS;
        const HRESULT hr=usable(next);
        if (FAILED(hr)) return hr;
        next->AddRef();
        target->Release();
        target=next;
        room={LONG(next->desc.dwWidth),LONG(next->desc.dwHeight)};
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderTarget(IDirectDrawSurface7 **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        target->AddRef();
        target->view(out);
        return D3D_OK;
    }
    static HRESULT usable(Surface *s) {
        if (!(s->desc.ddsCaps.dwCaps & DDSCAPS_3DDEVICE) || !s->pixels->frame || s->isDepth()) return DDERR_INVALIDCAPS;
        return s->pixels->special || s->pixels->frame->format==LM_ARGB4444 ? DDERR_INVALIDPIXELFORMAT : D3D_OK;
    }
    // Everything that a clear or a draw needs on the graphics card
    HRESULT ready(bool textures) {
        take();
        if (target->surfaceLost()) return DDERR_SURFACELOST;
        if (target->busy()) return DDERR_SURFACEBUSY;
        if (!parent->fit(target)) return DDERR_GENERIC;
        if (target->indexed()) {
            auto &p=*target->pixels;
            auto colors=target->targetColors();
            if (!colors) return DDERR_NOPALETTEATTACHED;
            if (!p.shown || p.shownVersion!=colors->version) {
                p.arrive(); // Drawn with the colors before
                if (!p.shown) p.shown.reset(new PALETTEENTRY[256]);
                memcpy(p.shown.get(),colors->colors,sizeof colors->colors);
                p.shownVersion=colors->version;
            }
        }
        parent->refresh(target);
        nine::IDirect3DSurface9 *now=nullptr;
        real->GetRenderTarget(0,&now);
        if (now) now->Release();
        if (now!=target->pixels->twin && FAILED(real->SetRenderTarget(0,target->pixels->twin))) return DDERR_GENERIC;
        real->SetViewport(&view); // A new target resets it
        coreStretch(real,float(target->desc.dwWidth)/room.x,float(target->desc.dwHeight)/room.y);
        Surface *depth=target->depth;
        if (depth && !parent->fit(depth)) return DDERR_GENERIC;
        real->SetDepthStencilSurface(depth ? depth->pixels->twin : nullptr);
        if (!textures) return D3D_OK;
        DWORD keys=0, on=0, dotted=0, blended=0;
        real->GetRenderState(nine::D3DRENDERSTATETYPE(D3DRENDERSTATE_STIPPLEDALPHA),&dotted);
        real->GetRenderState(nine::D3DRS_ALPHABLENDENABLE,&blended);
        real->GetRenderState(nine::D3DRENDERSTATETYPE(D3DRENDERSTATE_COLORKEYENABLE),&on);
        for (DWORD i=0;i<8;i++) {
            Surface *t=bound[i];
            if (!t) continue;
            t->keyWanted=on && t->hasKey() && !t->pixels->special;
            if (t->keyWanted!=t->pixels->keyed) {
                parent->rekey(t);
                real->SetTexture(i,t->texture);
            }
            t->eachLevel([&](Surface *l) { if (!l->busy()) parent->refresh(l); });
            if (t->pixels->keyed) keys|=1u<<i;
        }
        coreOld(real,keys,old,stipple,dotted && !blended);
        return D3D_OK;
    }
    HRESULT done(HRESULT hr) {
        if (SUCCEEDED(hr)) target->pixels->drawnOn();
        return said(hr);
    }
    HRESULT WINAPI Clear(DWORD count,D3DRECT *rects,DWORD flags,D3DCOLOR color,D3DVALUE z,DWORD stencil) override { Hold turn;
        if ((count && !rects) || (flags & ~DWORD(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL)) || !flags) return DDERR_INVALIDPARAMS;
        if ((flags & D3DCLEAR_ZBUFFER) && !target->depth) return D3DERR_ZBUFFER_NOTPRESENT;
        if ((flags & D3DCLEAR_STENCIL) && (!target->depth || !(target->depth->desc.ddpfPixelFormat.dwFlags & DDPF_STENCILBUFFER))) return D3DERR_STENCILBUFFER_NOTPRESENT;
        HRESULT hr=ready(false);
        if (FAILED(hr)) return hr;
        std::vector<nine::D3DRECT> areas(reinterpret_cast<const nine::D3DRECT *>(rects),reinterpret_cast<const nine::D3DRECT *>(rects)+count);
        const LONG w=target->desc.dwWidth, h=target->desc.dwHeight;
        if (room.x!=w || room.y!=h) {
            // Clears take pixels of the target.
            for (auto &a : areas) a={MulDiv(a.x1,w,room.x),MulDiv(a.y1,h,room.y),MulDiv(a.x2,w,room.x),MulDiv(a.y2,h,room.y)};
            const LONG x=MulDiv(view.X,w,room.x), y=MulDiv(view.Y,h,room.y);
            const nine::D3DVIEWPORT9 scaled={DWORD(x),DWORD(y),DWORD(MulDiv(view.X+view.Width,w,room.x)-x),DWORD(MulDiv(view.Y+view.Height,h,room.y)-y),0,1};
            real->SetViewport(&scaled);
        }
        hr=real->Clear(count,count ? areas.data() : nullptr,flags,color,z,stencil);
        return flags & D3DCLEAR_TARGET ? done(hr) : said(hr);
    }
    // Copies depths of 16 bits into the depth buffer, for the clears of Direct3D 1 to 3. The picture begins in the
    // upper left corner of the target. Only what programs wrote into it counts, not what was drawn with it.
    HRESULT copyDepth(DWORD count,const D3DRECT *rects,Surface *from) {
        HRESULT hr=ready(false);
        if (FAILED(hr) || !target->depth) return hr;
        const DWORD w=from->desc.dwWidth, h=from->desc.dwHeight;
        nine::IDirect3DTexture9 *depths=nullptr;
        nine::IDirect3DPixelShader9 *shader=nullptr;
        nine::IDirect3DStateBlock9 *states=nullptr;
        // Reads the texture and gives its red part out as depth: ps_2_0, dcl t0.xy, dcl_2d s0, texld, mov oC0, mov oDepth
        static constexpr DWORD code[]={0xffff0200,0x0200001f,0x80000000,0xb0030000,0x0200001f,0x90000000,0xa00f0800,
            0x03000042,0x800f0000,0xb0e40000,0xa0e40800,0x02000001,0x800f0800,0x80e40000,0x02000001,0x90010800,0x80000000,0xffff};
        if (SUCCEEDED(hr=real->CreateTexture(w,h,1,D3DUSAGE_DYNAMIC,nine::D3DFMT_R32F,nine::D3DPOOL_DEFAULT,&depths,nullptr)) &&
            SUCCEEDED(hr=real->CreatePixelShader(code,&shader)) && SUCCEEDED(hr=real->CreateStateBlock(nine::D3DSBT_ALL,&states))) {
            nine::D3DLOCKED_RECT l;
            if (SUCCEEDED(depths->LockRect(0,&l,nullptr,0))) {
                for (DWORD y=0;y<h;y++) {
                    const WORD *in=from->pixel<WORD>(0,y);
                    auto to=reinterpret_cast<float *>(static_cast<BYTE *>(l.pBits)+y*l.Pitch);
                    for (DWORD x=0;x<w;x++) to[x]=in[x]/65535.f;
                }
                depths->UnlockRect(0);
            }
            coreOld(real,0,false,nullptr,false);
            for (int i=1;i<8;i++) real->SetTexture(i,nullptr);
            real->SetTexture(0,depths);
            real->SetVertexShader(nullptr);
            real->SetPixelShader(shader);
            real->SetVertexDeclaration(parent->layout(D3DFVF_XYZRHW|D3DFVF_TEX1));
            const struct { nine::D3DRENDERSTATETYPE name; DWORD value; } plain[]={
                {nine::D3DRS_ZENABLE,1}, {nine::D3DRS_ZWRITEENABLE,TRUE}, {nine::D3DRS_ZFUNC,nine::D3DCMP_ALWAYS}, {nine::D3DRS_COLORWRITEENABLE,0},
                {nine::D3DRS_ALPHATESTENABLE,FALSE}, {nine::D3DRS_ALPHABLENDENABLE,FALSE}, {nine::D3DRS_STENCILENABLE,FALSE}, {nine::D3DRS_FOGENABLE,FALSE},
                {nine::D3DRS_CULLMODE,nine::D3DCULL_NONE}, {nine::D3DRS_FILLMODE,nine::D3DFILL_SOLID}, {nine::D3DRS_CLIPPING,FALSE}, {nine::D3DRS_CLIPPLANEENABLE,0},
                {nine::D3DRS_SCISSORTESTENABLE,FALSE}, {nine::D3DRS_DEPTHBIAS,0}, {nine::D3DRS_SLOPESCALEDEPTHBIAS,0}, {nine::D3DRS_WRAP0,0}};
            for (auto &s : plain) real->SetRenderState(s.name,s.value);
            for (auto s : {nine::D3DSAMP_MINFILTER,nine::D3DSAMP_MAGFILTER}) real->SetSamplerState(0,s,nine::D3DTEXF_POINT);
            real->SetSamplerState(0,nine::D3DSAMP_MIPFILTER,nine::D3DTEXF_NONE);
            const RECT seen={LONG(view.X),LONG(view.Y),LONG(view.X+view.Width),LONG(view.Y+view.Height)}, picture={0,0,LONG(w),LONG(h)};
            for (DWORD i=0;i<count;i++) {
                RECT r={rects[i].x1,rects[i].y1,rects[i].x2,rects[i].y2};
                if (!IntersectRect(&r,&r,&seen) || !IntersectRect(&r,&r,&picture)) continue;
                const float a=float(r.left), b=float(r.top), c=float(r.right), d=float(r.bottom);
                const float corners[4][6]={{a-0.5f,b-0.5f,0,1,a/w,b/h},{c-0.5f,b-0.5f,0,1,c/w,b/h},{a-0.5f,d-0.5f,0,1,a/w,d/h},{c-0.5f,d-0.5f,0,1,c/w,d/h}};
                hr=real->DrawPrimitiveUP(nine::D3DPT_TRIANGLESTRIP,2,corners,sizeof *corners);
            }
            states->Apply();
        }
        if (states) states->Release();
        if (shader) shader->Release();
        if (depths) depths->Release();
        return said(hr);
    }

    // Matrices
    static nine::D3DTRANSFORMSTATETYPE matrix(D3DTRANSFORMSTATETYPE t) {
        const DWORD n=t;
        if (n==D3DTRANSFORMSTATE_WORLD) return nine::D3DTRANSFORMSTATETYPE(256);
        if (n>=D3DTRANSFORMSTATE_WORLD1 && n<=D3DTRANSFORMSTATE_WORLD3) return nine::D3DTRANSFORMSTATETYPE(257+n-D3DTRANSFORMSTATE_WORLD1);
        return nine::D3DTRANSFORMSTATETYPE(n); // The others kept their numbers.
    }
    static bool known(D3DTRANSFORMSTATETYPE t) { const DWORD n=t; return (n>=1 && n<=6) || (n>=16 && n<=23); }
    HRESULT WINAPI SetTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        if (!m || !known(t)) return DDERR_INVALIDPARAMS;
        take();
        return said(real->SetTransform(matrix(t),reinterpret_cast<const nine::D3DMATRIX *>(m)));
    }
    HRESULT WINAPI GetTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        if (!m || !known(t)) return DDERR_INVALIDPARAMS;
        take();
        return said(real->GetTransform(matrix(t),reinterpret_cast<nine::D3DMATRIX *>(m)));
    }
    HRESULT WINAPI MultiplyTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        if (!m || !known(t)) return DDERR_INVALIDPARAMS;
        take();
        return said(real->MultiplyTransform(matrix(t),reinterpret_cast<const nine::D3DMATRIX *>(m)));
    }
    static_assert(sizeof(D3DVIEWPORT7)==sizeof(nine::D3DVIEWPORT9));
    HRESULT WINAPI SetViewport(D3DVIEWPORT7 *v) override { Hold turn;
        if (!v) return DDERR_INVALIDPARAMS;
        if (!v->dwWidth || !v->dwHeight) return DDERR_INVALIDPARAMS;
        // The window of a fullscreen program covers the desktop here, whatever mode it chose. Some take their size from
        // it, where Windows would give that of the mode. From the first such view on they count in pixels of the window.
        const uint64_t right=uint64_t(v->dwX)+v->dwWidth, bottom=uint64_t(v->dwY)+v->dwHeight;
        if (right>uint64_t(room.x) || bottom>uint64_t(room.y)) {
            RECT client;
            if (!parent->draw->mode.width || !GetClientRect(parent->draw->hwnd,&client) || right>uint64_t(client.right) || bottom>uint64_t(client.bottom)) {
                std::fprintf(stderr,"LegacyMetal refused a view of %lux%lu at %lu,%lu on %lux%lu\n",v->dwWidth,v->dwHeight,v->dwX,v->dwY,target->desc.dwWidth,target->desc.dwHeight);
                return DDERR_INVALIDPARAMS;
            }
            room={client.right,client.bottom};
            parent->draw->windowShaped=true;
        }
        take();
        nine::D3DVIEWPORT9 next;
        memcpy(&next,v,sizeof next);
        if (recording) return said(real->SetViewport(&next));
        view=next;
        return D3D_OK;
    }
    HRESULT WINAPI GetViewport(D3DVIEWPORT7 *v) override { Hold turn;
        if (!v) return DDERR_INVALIDPARAMS;
        memcpy(v,&view,sizeof *v);
        return D3D_OK;
    }
    static_assert(sizeof(D3DMATERIAL7)==sizeof(nine::D3DMATERIAL9) && sizeof(D3DLIGHT7)==sizeof(nine::D3DLIGHT9));
    HRESULT WINAPI SetMaterial(D3DMATERIAL7 *m) override { Hold turn;
        if (!m) return DDERR_INVALIDPARAMS;
        take();
        return said(real->SetMaterial(reinterpret_cast<const nine::D3DMATERIAL9 *>(m)));
    }
    HRESULT WINAPI GetMaterial(D3DMATERIAL7 *m) override { Hold turn;
        if (!m) return DDERR_INVALIDPARAMS;
        take();
        return said(real->GetMaterial(reinterpret_cast<nine::D3DMATERIAL9 *>(m)));
    }
    HRESULT WINAPI SetLight(DWORD n,D3DLIGHT7 *l) override { Hold turn;
        if (!l) return DDERR_INVALIDPARAMS;
        take();
        return said(real->SetLight(n,reinterpret_cast<const nine::D3DLIGHT9 *>(l)));
    }
    HRESULT WINAPI GetLight(DWORD n,D3DLIGHT7 *l) override { Hold turn;
        if (!l) return DDERR_INVALIDPARAMS;
        take();
        return said(real->GetLight(n,reinterpret_cast<nine::D3DLIGHT9 *>(l)));
    }
    HRESULT WINAPI LightEnable(DWORD n,WINBOOL on) override { Hold turn; take(); return said(real->LightEnable(n,on)); }
    HRESULT WINAPI GetLightEnable(DWORD n,WINBOOL *on) override { Hold turn;
        if (!on) return DDERR_INVALIDPARAMS;
        take();
        const HRESULT hr=real->GetLightEnable(n,on);
        if (SUCCEEDED(hr)) *on=*on!=FALSE;
        return said(hr);
    }
    HRESULT WINAPI SetClipPlane(DWORD n,D3DVALUE *p) override { Hold turn; if (!p || n>5) return DDERR_INVALIDPARAMS; take(); return said(real->SetClipPlane(n,p)); }
    HRESULT WINAPI GetClipPlane(DWORD n,D3DVALUE *p) override { Hold turn; if (!p || n>5) return DDERR_INVALIDPARAMS; take(); return said(real->GetClipPlane(n,p)); }
    HRESULT WINAPI SetClipStatus(D3DCLIPSTATUS *s) override { Hold turn; if (!s) return DDERR_INVALIDPARAMS; clipped=*s; return D3D_OK; }
    HRESULT WINAPI GetClipStatus(D3DCLIPSTATUS *s) override { Hold turn; if (!s) return DDERR_INVALIDPARAMS; *s=clipped; return D3D_OK; }

    // States. Most numbers and values are the same as in Direct3D 9. The core keeps the others under their old numbers.
    HRESULT WINAPI SetRenderState(D3DRENDERSTATETYPE n,DWORD value) override { Hold turn;
        const DWORD s=n;
        if (!s || s>D3DRENDERSTATE_CLIPPLANEENABLE) return DDERR_INVALIDPARAMS;
        take();
        switch (s) {
            case D3DRENDERSTATE_ZBIAS: {
                // The same step as in Direct3D 8
                const float bias=float(value)*(-1.f/(1<<16));
                DWORD bits;
                memcpy(&bits,&bias,4);
                state(nine::D3DRS_DEPTHBIAS,bits);
                break;
            }
        }
        state(s,value);
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderState(D3DRENDERSTATETYPE n,DWORD *out) override { Hold turn;
        if (!out || !DWORD(n) || DWORD(n)>D3DRENDERSTATE_CLIPPLANEENABLE) return DDERR_INVALIDPARAMS;
        take();
        return said(real->GetRenderState(nine::D3DRENDERSTATETYPE(DWORD(n)),out));
    }
    // Settings of a stage that became settings of a sampler, or zero
    static int sampler(DWORD s) {
        switch (s) {
            case D3DTSS_ADDRESSU: return nine::D3DSAMP_ADDRESSU;
            case D3DTSS_ADDRESSV: return nine::D3DSAMP_ADDRESSV;
            case D3DTSS_BORDERCOLOR: return nine::D3DSAMP_BORDERCOLOR;
            case D3DTSS_MAGFILTER: return nine::D3DSAMP_MAGFILTER;
            case D3DTSS_MINFILTER: return nine::D3DSAMP_MINFILTER;
            case D3DTSS_MIPFILTER: return nine::D3DSAMP_MIPFILTER;
            case D3DTSS_MIPMAPLODBIAS: return nine::D3DSAMP_MIPMAPLODBIAS;
            case D3DTSS_MAXMIPLEVEL: return nine::D3DSAMP_MAXMIPLEVEL;
            case D3DTSS_MAXANISOTROPY: return nine::D3DSAMP_MAXANISOTROPY;
            default: return 0;
        }
    }
    void stage(DWORD i,DWORD s,DWORD value) {
        const int as=sampler(s);
        if (!as) { real->SetTextureStageState(i,nine::D3DTEXTURESTAGESTATETYPE(s),value); return; }
        if (s==D3DTSS_MAGFILTER) value=value==D3DTFG_POINT ? nine::D3DTEXF_POINT : value==D3DTFG_ANISOTROPIC ? nine::D3DTEXF_ANISOTROPIC : nine::D3DTEXF_LINEAR;
        if (s==D3DTSS_MIPFILTER) value=value ? value-1 : 0; // It began with none at one
        real->SetSamplerState(i,nine::D3DSAMPLERSTATETYPE(as),value);
    }
    HRESULT WINAPI SetTextureStageState(DWORD i,D3DTEXTURESTAGESTATETYPE n,DWORD value) override { Hold turn;
        const DWORD s=n;
        if (i>7 || !s || s>D3DTSS_TEXTURETRANSFORMFLAGS) return DDERR_INVALIDPARAMS;
        take();
        if (s==D3DTSS_ADDRESS) {
            stage(i,D3DTSS_ADDRESSU,value);
            stage(i,D3DTSS_ADDRESSV,value);
        } else stage(i,s,value);
        return D3D_OK;
    }
    HRESULT WINAPI GetTextureStageState(DWORD i,D3DTEXTURESTAGESTATETYPE n,DWORD *out) override { Hold turn;
        const DWORD s=n;
        if (!out || i>7 || !s || s>D3DTSS_TEXTURETRANSFORMFLAGS) return DDERR_INVALIDPARAMS;
        take();
        if (s==D3DTSS_ADDRESS) {
            DWORD v=0;
            real->GetSamplerState(i,nine::D3DSAMP_ADDRESSU,out);
            real->GetSamplerState(i,nine::D3DSAMP_ADDRESSV,&v);
            if (v!=*out) *out=0;
            return D3D_OK;
        }
        const int as=sampler(s);
        if (!as) return said(real->GetTextureStageState(i,nine::D3DTEXTURESTAGESTATETYPE(s),out));
        const HRESULT hr=real->GetSamplerState(i,nine::D3DSAMPLERSTATETYPE(as),out);
        if (s==D3DTSS_MAGFILTER && *out==nine::D3DTEXF_ANISOTROPIC) *out=D3DTFG_ANISOTROPIC;
        if (s==D3DTSS_MIPFILTER) ++*out;
        return said(hr);
    }
    HRESULT WINAPI ValidateDevice(DWORD *passes) override { Hold turn;
        if (!passes) return DDERR_INVALIDPARAMS;
        *passes=1;
        return D3D_OK;
    }
    HRESULT WINAPI SetTexture(DWORD i,IDirectDrawSurface7 *surface) override { Hold turn;
        if (i>7) return DDERR_INVALIDPARAMS;
        take();
        Surface *s=nullptr;
        if (surface) {
            s=parent->draw->find(surface);
            if (!s || !(s->desc.ddsCaps.dwCaps & DDSCAPS_TEXTURE) || (s->root && s->root!=s)) return DDERR_INVALIDPARAMS;
            if (!parent->fit(s)) return DDERR_GENERIC;
        }
        const HRESULT hr=real->SetTexture(i,s ? s->texture : nullptr);
        if (!recording && SUCCEEDED(hr)) hold(i,s);
        return said(hr);
    }
    void hold(DWORD i,Surface *s) {
        if (s) s->AddRef();
        if (bound[i]) bound[i]->Release();
        bound[i]=s;
    }
    HRESULT WINAPI GetTexture(DWORD i,IDirectDrawSurface7 **out) override { Hold turn;
        if (i>7 || !out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (bound[i]) { bound[i]->AddRef(); bound[i]->view(out); }
        return D3D_OK;
    }
    HRESULT WINAPI PreLoad(IDirectDrawSurface7 *surface) override { Hold turn;
        Surface *s=parent->draw->find(surface);
        if (!s || !(s->desc.ddsCaps.dwCaps & DDSCAPS_TEXTURE)) return DDERR_INVALIDPARAMS;
        take();
        if (!parent->fit(s)) return DDERR_GENERIC;
        s->eachLevel([&](Surface *l) { if (!l->busy()) parent->refresh(l); });
        return D3D_OK;
    }
    HRESULT WINAPI Load(IDirectDrawSurface7 *to,POINT *at,IDirectDrawSurface7 *from,RECT *rect,DWORD flags) override { Hold turn;
        Surface *d=parent->draw->find(to), *s=parent->draw->find(from);
        if (!d || !s || !(d->desc.ddsCaps.dwCaps & DDSCAPS_TEXTURE) || !(s->desc.ddsCaps.dwCaps & DDSCAPS_TEXTURE)) return DDERR_INVALIDPARAMS;
        const bool cube=d->more.dwCaps2 & DDSCAPS2_CUBEMAP;
        if (cube!=bool(s->more.dwCaps2 & DDSCAPS2_CUBEMAP) || (flags & ~DWORD(DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES)) || (!cube && flags)) return DDERR_INVALIDPARAMS;
        if (!cube) return loadLevels(d,at,s,rect);
        if (!(flags & DDSCAPS2_CUBEMAP_ALLFACES)) flags=DDSCAPS2_CUBEMAP_ALLFACES;
        for (auto a=d->top();a;a=a->side) for (auto b=s->top();b;b=b->side) {
            if (a->sideNumber()!=b->sideNumber() || !(a->more.dwCaps2 & flags & DDSCAPS2_CUBEMAP_ALLFACES)) continue;
            const HRESULT hr=loadLevels(a,at,b,rect);
            if (FAILED(hr)) return hr;
        }
        return D3D_OK;
    }
    HRESULT loadLevels(Surface *d,const POINT *at,Surface *s,const RECT *rect) {
        RECT r=rect ? *rect : s->bounds();
        POINT p=at ? *at : POINT{};
        // The larger levels of the source are skipped until both match.
        while (s && s->desc.dwWidth>d->desc.dwWidth && s->smaller) { s=s->smaller; r={r.left/2,r.top/2,(r.right+1)/2,(r.bottom+1)/2}; p={p.x/2,p.y/2}; }
        for (;d && s;d=d->smaller,s=s->smaller) {
            RECT t={p.x,p.y,p.x+r.right-r.left,p.y+r.bottom-r.top};
            const HRESULT hr=d->Blt(&t,s,&r,DDBLT_WAIT,nullptr);
            if (FAILED(hr)) return hr;
            p={p.x/2,p.y/2};
            r={r.left/2,r.top/2,std::max((r.right+1)/2,r.left/2+1),std::max((r.bottom+1)/2,r.top/2+1)};
        }
        return D3D_OK;
    }

    // Blocks of states
    HRESULT WINAPI BeginStateBlock() override { Hold turn;
        take();
        if (recording) return D3DERR_INBEGINSTATEBLOCK;
        const HRESULT hr=real->BeginStateBlock();
        recording=SUCCEEDED(hr);
        return said(hr);
    }
    HRESULT WINAPI EndStateBlock(DWORD *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        if (!recording) return D3DERR_NOTINBEGINSTATEBLOCK;
        recording=false;
        nine::IDirect3DStateBlock9 *b=nullptr;
        const HRESULT hr=real->EndStateBlock(&b);
        if (SUCCEEDED(hr)) blocks[*out=nextBlock++]=b;
        return said(hr);
    }
    HRESULT WINAPI CreateStateBlock(D3DSTATEBLOCKTYPE type,DWORD *out) override { Hold turn;
        if (!out || DWORD(type)<1 || DWORD(type)>3) return DDERR_INVALIDPARAMS;
        if (recording) return D3DERR_INBEGINSTATEBLOCK;
        take();
        real->SetViewport(&view);
        nine::IDirect3DStateBlock9 *b=nullptr;
        const HRESULT hr=real->CreateStateBlock(nine::D3DSTATEBLOCKTYPE(DWORD(type)),&b);
        if (SUCCEEDED(hr)) blocks[*out=nextBlock++]=b;
        return said(hr);
    }
    HRESULT WINAPI ApplyStateBlock(DWORD n) override { Hold turn;
        if (recording) return D3DERR_INBEGINSTATEBLOCK;
        auto b=blocks.find(n);
        if (b==blocks.end()) return D3DERR_INVALIDSTATEBLOCK;
        take();
        real->SetViewport(&view);
        const HRESULT hr=b->second->Apply();
        real->GetViewport(&view);
        for (DWORD i=0;i<8;i++) {
            nine::IDirect3DBaseTexture9 *t=nullptr;
            real->GetTexture(i,&t);
            auto owner=t ? parent->owners.find(t) : parent->owners.end();
            Surface *s=owner==parent->owners.end() ? nullptr : owner->second;
            if (t) t->Release();
            if (s!=bound[i]) hold(i,s);
        }
        return said(hr);
    }
    HRESULT WINAPI CaptureStateBlock(DWORD n) override { Hold turn;
        if (recording) return D3DERR_INBEGINSTATEBLOCK;
        auto b=blocks.find(n);
        if (b==blocks.end()) return D3DERR_INVALIDSTATEBLOCK;
        take();
        real->SetViewport(&view);
        return said(b->second->Capture());
    }
    HRESULT WINAPI DeleteStateBlock(DWORD n) override { Hold turn;
        if (recording) return D3DERR_INBEGINSTATEBLOCK;
        auto b=blocks.find(n);
        if (b==blocks.end()) return D3DERR_INVALIDSTATEBLOCK;
        b->second->Release();
        blocks.erase(b);
        return D3D_OK;
    }

    // Draws
    HRESULT begin(D3DPRIMITIVETYPE type,DWORD fvf,DWORD corners,DWORD &parts) {
        if (DWORD(type)<D3DPT_POINTLIST || DWORD(type)>D3DPT_TRIANGLEFAN || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
        parts=partsOf(type,corners);
        if (!parts) return D3D_OK;
        const HRESULT hr=ready(true);
        if (FAILED(hr)) return hr;
        auto l=parent->layout(fvf);
        return l ? said(real->SetVertexDeclaration(l)) : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI DrawPrimitive(D3DPRIMITIVETYPE type,DWORD fvf,void *vertices,DWORD count,DWORD) override { Hold turn;
        DWORD parts;
        const HRESULT hr=vertices ? begin(type,fvf,count,parts) : DDERR_INVALIDPARAMS;
        return FAILED(hr) || !parts ? hr : done(real->DrawPrimitiveUP(nine::D3DPRIMITIVETYPE(type),parts,vertices,strideOf(fvf)));
    }
    HRESULT WINAPI DrawIndexedPrimitive(D3DPRIMITIVETYPE type,DWORD fvf,void *vertices,DWORD count,WORD *list,DWORD n,DWORD) override { Hold turn;
        DWORD parts;
        const HRESULT hr=vertices && list ? begin(type,fvf,n,parts) : DDERR_INVALIDPARAMS;
        return FAILED(hr) || !parts ? hr : done(real->DrawIndexedPrimitiveUP(nine::D3DPRIMITIVETYPE(type),0,count,parts,list,nine::D3DFMT_INDEX16,vertices,strideOf(fvf)));
    }
    // Vertices whose values lie in different places are put together first.
    static std::vector<BYTE> gather(DWORD fvf,const D3DDRAWPRIMITIVESTRIDEDDATA &d,DWORD count) {
        const UINT stride=strideOf(fvf);
        std::vector<BYTE> out(size_t(stride)*count);
        UINT at=0;
        auto part=[&](const D3DDP_PTRSTRIDE &from,UINT size) {
            for (DWORD i=0;from.lpvData && i<count;i++) memcpy(&out[size_t(i)*stride+at],static_cast<const BYTE *>(from.lpvData)+size_t(i)*from.dwStride,size);
            at+=size;
        };
        part(d.position,strideOf(fvf & D3DFVF_POSITION_MASK));
        if (fvf & D3DFVF_NORMAL) part(d.normal,12);
        if (fvf & D3DFVF_RESERVED1) at+=4;
        if (fvf & D3DFVF_DIFFUSE) part(d.diffuse,4);
        if (fvf & D3DFVF_SPECULAR) part(d.specular,4);
        static constexpr BYTE floats[]={2,3,4,1};
        for (DWORD i=0;i<(fvf & D3DFVF_TEXCOUNT_MASK)>>D3DFVF_TEXCOUNT_SHIFT;i++) part(d.textureCoords[i],floats[fvf>>(16+i*2)&3]*4);
        return out;
    }
    HRESULT WINAPI DrawPrimitiveStrided(D3DPRIMITIVETYPE type,DWORD fvf,D3DDRAWPRIMITIVESTRIDEDDATA *d,DWORD count,DWORD flags) override { Hold turn;
        if (!d || !validLayout(fvf) || !count) return DDERR_INVALIDPARAMS;
        auto all=gather(fvf,*d,count);
        return DrawPrimitive(type,fvf,all.data(),count,flags);
    }
    HRESULT WINAPI DrawIndexedPrimitiveStrided(D3DPRIMITIVETYPE type,DWORD fvf,D3DDRAWPRIMITIVESTRIDEDDATA *d,DWORD count,WORD *list,DWORD n,DWORD flags) override { Hold turn;
        if (!d || !validLayout(fvf) || !count) return DDERR_INVALIDPARAMS;
        auto all=gather(fvf,*d,count);
        return DrawIndexedPrimitive(type,fvf,all.data(),count,list,n,flags);
    }
    VertexBuffer7 *own(IDirect3DVertexBuffer7 *b) const {
        auto v=static_cast<VertexBuffer7 *>(b);
        return v && v->parent==parent ? v : nullptr;
    }
    HRESULT WINAPI DrawPrimitiveVB(D3DPRIMITIVETYPE type,IDirect3DVertexBuffer7 *buffer,DWORD first,DWORD count,DWORD) override { Hold turn;
        auto b=own(buffer);
        if (!b || uint64_t(first)+count>b->desc.dwNumVertices) return DDERR_INVALIDPARAMS;
        if (b->locks) return D3DERR_VERTEXBUFFERLOCKED;
        DWORD parts;
        const HRESULT hr=begin(type,b->desc.dwFVF,count,parts);
        if (FAILED(hr) || !parts) return hr;
        real->SetStreamSource(0,b->real,0,b->stride);
        return done(real->DrawPrimitive(nine::D3DPRIMITIVETYPE(type),first,parts));
    }
    HRESULT WINAPI DrawIndexedPrimitiveVB(D3DPRIMITIVETYPE type,IDirect3DVertexBuffer7 *buffer,DWORD first,DWORD count,WORD *list,DWORD n,DWORD) override { Hold turn;
        auto b=own(buffer);
        if (!b || !list || first>=b->desc.dwNumVertices || n*2>Direct3D::INDEX_ROOM) return DDERR_INVALIDPARAMS;
        if (b->locks) return D3DERR_VERTEXBUFFERLOCKED;
        DWORD parts;
        HRESULT hr=begin(type,b->desc.dwFVF,n,parts);
        if (FAILED(hr) || !parts) return hr;
        auto &at=parent->indexAt;
        const bool again=at+n*2>Direct3D::INDEX_ROOM;
        if (again) at=0;
        void *to;
        hr=parent->indices->Lock(at,n*2,&to,again || !at ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE);
        if (FAILED(hr)) return said(hr);
        memcpy(to,list,n*2);
        parent->indices->Unlock();
        real->SetStreamSource(0,b->real,0,b->stride);
        real->SetIndices(parent->indices);
        hr=real->DrawIndexedPrimitive(nine::D3DPRIMITIVETYPE(type),INT(first),0,count,at/2,parts);
        at+=(n*2+3)&~3u;
        return done(hr);
    }
    // Where spheres lie, seen in the space of the model. A side that the sphere passes gives the first kind of flag, and
    // one that it lies beyond gives both. Wine answers the same way.
    HRESULT WINAPI ComputeSphereVisibility(D3DVECTOR *centers,D3DVALUE *radii,DWORD count,DWORD,DWORD *out) override { Hold turn;
        if (!centers || !radii || !count || !out) return DDERR_INVALIDPARAMS;
        take();
        nine::D3DMATRIX w, v, p;
        real->GetTransform(nine::D3DTRANSFORMSTATETYPE(256),&w);
        real->GetTransform(nine::D3DTS_VIEW,&v);
        real->GetTransform(nine::D3DTS_PROJECTION,&p);
        auto times=[](const nine::D3DMATRIX &a,const nine::D3DMATRIX &b) {
            nine::D3DMATRIX r;
            for (int i=0;i<4;i++) for (int j=0;j<4;j++) r.m[i][j]=a.m[i][0]*b.m[0][j]+a.m[i][1]*b.m[1][j]+a.m[i][2]*b.m[2][j]+a.m[i][3]*b.m[3][j];
            return r;
        };
        const nine::D3DMATRIX all=times(times(w,v),p);
        float sides[6][4]; // Left, right, top, bottom, near, far
        for (int i=0;i<4;i++) {
            const float *m=all.m[i];
            const float now[]={m[3]+m[0],m[3]-m[0],m[3]-m[1],m[3]+m[1],m[2],m[3]-m[2]};
            for (int s=0;s<6;s++) sides[s][i]=now[s];
        }
        for (auto &s : sides) {
            const float n=sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]);
            if (n>0) for (float &f : s) f/=n;
        }
        for (DWORD i=0;i<count;i++) {
            DWORD bits=0;
            for (int s=0;s<6;s++) {
                const float away=sides[s][0]*centers[i].x+sides[s][1]*centers[i].y+sides[s][2]*centers[i].z+sides[s][3];
                if (away<radii[i]) bits|=D3DSTATUS_CLIPUNIONLEFT<<s;
                if (away<-radii[i]) bits|=D3DSTATUS_CLIPINTERSECTIONLEFT<<s;
            }
            out[i]=bits;
        }
        return D3D_OK;
    }
    HRESULT WINAPI GetInfo(DWORD,void *,DWORD) override { return S_FALSE; }
};
HRESULT Direct3D::make(REFGUID id,Surface *target,Device7 **out) {
    const HRESULT hr=Device7::usable(target);
    if (FAILED(hr)) return hr;
    if (!start()) return DDERR_GENERIC;
    *out=new Device7(this,id,target);
    (*out)->take();
    return D3D_OK;
}
HRESULT WINAPI Direct3D::CreateDevice(REFCLSID id,IDirectDrawSurface7 *surface,IDirect3DDevice7 **out) { Hold turn;
    if (!out) return DDERR_INVALIDPARAMS;
    *out=nullptr;
    if (id!=IID_IDirect3DTnLHalDevice && id!=IID_IDirect3DHALDevice && id!=IID_IDirect3DRGBDevice) return DDERR_INVALIDPARAMS;
    Surface *target=draw->find(surface);
    if (!target) return DDERR_INVALIDPARAMS;
    Device7 *made=nullptr;
    const HRESULT hr=make(id,target,&made);
    *out=made;
    return hr;
}
HRESULT VertexBuffer7::process(DWORD op,DWORD at,DWORD count,nine::IDirect3DVertexBuffer9 *from,UINT size,DWORD fvf,DWORD first,Device7 *device) {
    if (!(op & D3DVOP_TRANSFORM) || uint64_t(at)+count>desc.dwNumVertices || (desc.dwFVF & D3DFVF_POSITION_MASK)!=D3DFVF_XYZRHW) return DDERR_INVALIDPARAMS;
    device->take();
    auto real=device->real;
    real->SetViewport(&device->view);
    real->SetVertexDeclaration(parent->layout(fvf));
    real->SetStreamSource(0,from,0,size);
    DWORD lit;
    real->GetRenderState(nine::D3DRS_LIGHTING,&lit);
    device->state(nine::D3DRS_LIGHTING,(op & D3DVOP_LIGHT)!=0);
    const HRESULT hr=real->ProcessVertices(first,at,count,this->real,parent->layout(desc.dwFVF),0);
    device->state(nine::D3DRS_LIGHTING,lit);
    return said(hr);
}
HRESULT WINAPI VertexBuffer7::ProcessVertices(DWORD op,DWORD at,DWORD count,IDirect3DVertexBuffer7 *from,DWORD first,IDirect3DDevice7 *device,DWORD) { Hold turn;
    auto s=static_cast<VertexBuffer7 *>(from);
    if (!s || !device || uint64_t(first)+count>s->desc.dwNumVertices) return DDERR_INVALIDPARAMS;
    return process(op,at,count,s->real,s->stride,s->desc.dwFVF,first,static_cast<Device7 *>(device));
}
HRESULT WINAPI VertexBuffer7::ProcessVerticesStrided(DWORD op,DWORD at,DWORD count,D3DDRAWPRIMITIVESTRIDEDDATA *d,DWORD fvf,IDirect3DDevice7 *device,DWORD) { Hold turn;
    if (!d || !device || !count || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
    const auto all=Device7::gather(fvf,*d,count);
    nine::IDirect3DVertexBuffer9 *made=nullptr;
    HRESULT hr=parent->real->CreateVertexBuffer(UINT(all.size()),D3DUSAGE_DYNAMIC,0,nine::D3DPOOL_DEFAULT,&made,nullptr);
    if (FAILED(hr)) return said(hr);
    void *to;
    if (SUCCEEDED(made->Lock(0,0,&to,0))) { memcpy(to,all.data(),all.size()); made->Unlock(); }
    hr=process(op,at,count,made,strideOf(fvf),fvf,0,static_cast<Device7 *>(device));
    parent->real->SetStreamSource(0,nullptr,0,0);
    made->Release();
    return hr;
}
void Surface::leaveDirect3D() {
    if (handle) draw->early->forget(handle);
    if (!texture) return;
    draw->early->owners.erase(texture);
    texture->Release();
}

// Opens blocks of four by four pixels into a picture with alpha.
HRESULT Surface::unpacked(Surface **out) {
    DDSURFACEDESC d{};
    d.dwSize=sizeof d;
    d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT;
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    d.dwWidth=desc.dwWidth;
    d.dwHeight=desc.dwHeight;
    d.ddpfPixelFormat=colorFormat(32,0xff000000,0xff0000,0xff00,0xff);
    IDirectDrawSurface *made=nullptr;
    const HRESULT hr=draw->CreateSurface(&d,&made,nullptr);
    if (FAILED(hr)) return hr;
    *out=static_cast<Surface *>(made);
    const bool first=pixels->block==8, steps=pixels->special==MAKEFOURCC('D','X','T','4') || pixels->special==MAKEFOURCC('D','X','T','5');
    for (DWORD y=0;y<desc.dwHeight;y+=4) for (DWORD x=0;x<desc.dwWidth;x+=4) {
        const BYTE *in=pixel<BYTE>(x/4*pixels->block,y/4), *colors=in+pixels->block-8;
        const DWORD a=colors[0]|colors[1]<<8, b=colors[2]|colors[3]<<8;
        DWORD c[4]={unpack<true>(a),unpack<true>(b),0,0}, alpha[8]={in[0],in[1]};
        const bool four=!first || a>b;
        for (int shift=0;shift<24;shift+=8) {
            const DWORD p=c[0]>>shift&255, q=c[1]>>shift&255;
            c[2]|=(four ? (2*p+q)/3 : (p+q)/2)<<shift;
            if (four) c[3]|=(p+2*q)/3<<shift;
        }
        for (int i=0;i<4;i++) if (four || i<3) c[i]|=0xff000000;
        const DWORD more=alpha[0]>alpha[1] ? 7 : 5;
        for (DWORD i=1;i<more;i++) alpha[i+1]=((more-i)*alpha[0]+i*alpha[1])/more;
        if (more==5) { alpha[6]=0; alpha[7]=255; }
        uint64_t list=0;
        memcpy(&list,in,8);
        for (DWORD n=0;n<16;n++) {
            if (x+n%4>=desc.dwWidth || y+n/4>=desc.dwHeight) continue;
            DWORD to=c[colors[4+n/4]>>n%4*2&3];
            if (!first) to=(to & 0xffffff)|DWORD(steps ? alpha[list>>(16+n*3)&7] : (list>>n*4&15)*17)<<24;
            *(*out)->pixel<DWORD>(x+n%4,y+n/4)=to;
        }
    }
    (*out)->dirtyAll();
    return DD_OK;
}

// Surfaces with a part in Direct3D. Below they are plain ones.
HRESULT WINAPI Draw::CreateSurface(DDSURFACEDESC *d,IDirectDrawSurface **out,IUnknown *outer) { Hold turn;
    const DDSCAPS2 more=further;
    further={};
    constexpr DWORD ours=DDSCAPS_3DDEVICE|DDSCAPS_TEXTURE|DDSCAPS_MIPMAP|DDSCAPS_ZBUFFER|DDSCAPS_ALLOCONLOAD;
    if (!out || !d || d->dwSize!=sizeof *d || !(d->dwFlags & DDSD_CAPS) || !(d->ddsCaps.dwCaps & ours)) {
        const HRESULT hr=createPlain(d,out,outer);
        if (SUCCEEDED(hr)) static_cast<Surface *>(*out)->more=more;
        return hr;
    }
    *out=nullptr;
    const DWORD caps=d->ddsCaps.dwCaps;
    const bool texture=caps & DDSCAPS_TEXTURE, depth=caps & DDSCAPS_ZBUFFER, managed=more.dwCaps2 & (DDSCAPS2_TEXTUREMANAGE|DDSCAPS2_D3DTEXTUREMANAGE);
    if ((texture || depth) && (caps & (DDSCAPS_PRIMARYSURFACE|DDSCAPS_FLIP))) return DDERR_INVALIDCAPS;
    if (texture && depth) return DDERR_INVALIDCAPS;
    if ((caps & DDSCAPS_MIPMAP) && !texture) return DDERR_INVALIDCAPS;
    if (managed && (!texture || (caps & (DDSCAPS_VIDEOMEMORY|DDSCAPS_SYSTEMMEMORY)))) return DDERR_INVALIDCAPS;
    const bool cube=more.dwCaps2 & DDSCAPS2_CUBEMAP;
    if (cube && (!texture || !(caps & DDSCAPS_COMPLEX) || !(more.dwCaps2 & DDSCAPS2_CUBEMAP_ALLFACES))) return DDERR_INVALIDCAPS;
    if (cube && d->dwWidth!=d->dwHeight) return DDERR_INVALIDPARAMS;
    DDSURFACEDESC plain=*d;
    plain.ddsCaps.dwCaps&=~ours;
    DWORD levels=1;
    if (texture) {
        plain.ddsCaps.dwCaps&=~DDSCAPS_COMPLEX;
        plain.dwFlags&=~DDSD_MIPMAPCOUNT;
        DWORD most=1;
        for (DWORD size=std::max(d->dwWidth,d->dwHeight);size>1;size>>=1) most++;
        if (caps & DDSCAPS_MIPMAP) levels=d->dwFlags & DDSD_MIPMAPCOUNT ? d->dwMipMapCount : caps & DDSCAPS_COMPLEX ? most : 1;
        if (!levels || levels>most) return DDERR_INVALIDPARAMS;
    }
    DDPIXELFORMAT format{};
    if (depth) {
        if (d->dwFlags & DDSD_PIXELFORMAT) format=d->ddpfPixelFormat;
        else if (d->dwFlags & DDSD_ZBUFFERBITDEPTH) format=depthFormat(d->dwZBufferBitDepth,0);
        const DWORD bits=format.dwZBufferBitDepth;
        if (!(format.dwFlags & DDPF_ZBUFFER) || (bits!=16 && bits!=24 && bits!=32)) return DDERR_INVALIDPIXELFORMAT;
        plain.dwFlags=(plain.dwFlags & ~DDSD_ZBUFFERBITDEPTH)|DDSD_PIXELFORMAT;
        plain.ddpfPixelFormat=pixelFormat(bits==16 ? LM_RGB565 : LM_XRGB32);
    }
    // On a card, what Direct3D draws with lies in video memory unless the program says otherwise.
    if (!managed && !(caps & (DDSCAPS_SYSTEMMEMORY|DDSCAPS_VIDEOMEMORY|DDSCAPS_PRIMARYSURFACE)) && !(d->dwFlags & DDSD_LPSURFACE)) plain.ddsCaps.dwCaps|=DDSCAPS_VIDEOMEMORY;
    Surface *first=nullptr, *last=nullptr, *lastSide=nullptr;
    for (DWORD bit=DDSCAPS2_CUBEMAP_POSITIVEX,n=0;n<(cube ? 6 : 1);n++,bit<<=1) {
        if (cube && !(more.dwCaps2 & bit)) continue;
        plain.dwWidth=d->dwWidth;
        plain.dwHeight=d->dwHeight;
        for (DWORD i=0;i<levels;i++) {
            IDirectDrawSurface *made=nullptr;
            const HRESULT hr=createPlain(&plain,&made,outer);
            if (FAILED(hr)) {
                if (first) first->Release();
                return hr;
            }
            auto s=static_cast<Surface *>(made);
            s->more=more;
            if (cube) s->more.dwCaps2=(more.dwCaps2 & ~DWORD(DDSCAPS2_CUBEMAP_ALLFACES))|bit;
            for (auto member=s;member;member=member->next==s ? nullptr : member->next) {
                member->desc.ddsCaps.dwCaps|=caps & ours;
                if (texture || depth) member->desc.ddsCaps.dwCaps&=~DDSCAPS_OFFSCREENPLAIN;
            }
            if (depth) s->desc.ddpfPixelFormat=format;
            if (texture && (caps & DDSCAPS_MIPMAP)) {
                s->desc.dwFlags|=DDSD_MIPMAPCOUNT;
                s->desc.dwMipMapCount=levels-i;
            }
            if (texture && ((caps & DDSCAPS_MIPMAP) || cube)) s->desc.ddsCaps.dwCaps|=caps & DDSCAPS_COMPLEX;
            if (!first) first=s;
            if (levels>1 || cube) {
                s->root=first;
                s->next=first;
                if (last) {
                    s->refs=0;
                    last->next=s;
                }
                if (i) {
                    s->more.dwCaps2|=DDSCAPS2_MIPMAPSUBLEVEL;
                    last->smaller=s;
                } else {
                    if (lastSide) lastSide->side=s;
                    lastSide=s;
                }
            }
            last=s;
            plain.dwWidth=std::max(plain.dwWidth/2,1ul);
            plain.dwHeight=std::max(plain.dwHeight/2,1ul);
        }
    }
    *out=first;
    return DD_OK;
}
