// Direct3D 1 to 3 on the device of Direct3D 7. Included by ddraw.cpp after direct3d.h.
// One class serves all versions of an interface. Viewports, materials and lights are objects of their own here, and
// what they say is handed to the device before each draw. Direct3D 1 draws with lists of instructions, see Execute.

struct OldDevice;
struct Viewport;
D3DMATRIX product(const D3DMATRIX &a,const D3DMATRIX &b) {
    D3DMATRIX r;
    const float *x=&a._11, *y=&b._11;
    float *to=&r._11;
    for (int i=0;i<4;i++) for (int j=0;j<4;j++) to[i*4+j]=x[i*4]*y[j]+x[i*4+1]*y[4+j]+x[i*4+2]*y[8+j]+x[i*4+3]*y[12+j];
    return r;
}
D3DMATRIX unit() {
    D3DMATRIX m{};
    m._11=m._22=m._33=m._44=1;
    return m;
}
// Structures grew with the versions. A program gets as much as it knows.
template<class T> bool give(const T &from,T *to,DWORD smallest) {
    if (!to || to->dwSize<smallest || to->dwSize>sizeof(T)) return false;
    const DWORD size=to->dwSize;
    memcpy(static_cast<void *>(to),&from,size);
    to->dwSize=size;
    return true;
}
void describeOld(REFGUID id,D3DDEVICEDESC *card,D3DDEVICEDESC *memory) {
    D3DDEVICEDESC7 d;
    describe(id,&d);
    D3DDEVICEDESC o{};
    o.dwSize=sizeof o;
    o.dwFlags=D3DDD_COLORMODEL|D3DDD_DEVCAPS|D3DDD_TRANSFORMCAPS|D3DDD_LIGHTINGCAPS|D3DDD_BCLIPPING|D3DDD_LINECAPS|D3DDD_TRICAPS|
        D3DDD_DEVICERENDERBITDEPTH|D3DDD_DEVICEZBUFFERBITDEPTH|D3DDD_MAXBUFFERSIZE|D3DDD_MAXVERTEXCOUNT;
    o.dcmColorModel=D3DCOLOR_RGB;
    o.dwDevCaps=d.dwDevCaps & ~D3DDEVCAPS_HWTRANSFORMANDLIGHT;
    o.dtcTransformCaps={sizeof(D3DTRANSFORMCAPS),D3DTRANSFORMCAPS_CLIP};
    o.bClipping=TRUE;
    o.dlcLightingCaps={sizeof(D3DLIGHTINGCAPS),D3DLIGHTCAPS_POINT|D3DLIGHTCAPS_SPOT|D3DLIGHTCAPS_DIRECTIONAL|D3DLIGHTCAPS_PARALLELPOINT,D3DLIGHTINGMODEL_RGB,8};
    o.dpcLineCaps=d.dpcLineCaps;
    o.dpcTriCaps=d.dpcTriCaps;
    for (auto p : {&o.dpcLineCaps,&o.dpcTriCaps}) p->dwTextureCaps|=D3DPTEXTURECAPS_TRANSPARENCY;
    o.dpcTriCaps.dwRasterCaps|=D3DPRASTERCAPS_STIPPLE;
    o.dpcTriCaps.dwShadeCaps|=D3DPSHADECAPS_ALPHAFLATSTIPPLED|D3DPSHADECAPS_ALPHAGOURAUDSTIPPLED;
    o.dwDeviceRenderBitDepth=d.dwDeviceRenderBitDepth;
    o.dwDeviceZBufferBitDepth=d.dwDeviceZBufferBitDepth;
    o.dwMaxVertexCount=65536;
    o.dwMinTextureWidth=o.dwMinTextureHeight=1;
    o.dwMaxTextureWidth=o.dwMaxTextureHeight=d.dwMaxTextureWidth;
    o.dwMinStippleWidth=o.dwMinStippleHeight=1;
    o.dwMaxStippleWidth=o.dwMaxStippleHeight=32;
    o.dwMaxTextureRepeat=d.dwMaxTextureRepeat;
    o.dwMaxTextureAspectRatio=d.dwMaxTextureAspectRatio;
    o.dwMaxAnisotropy=d.dwMaxAnisotropy;
    o.dvGuardBandLeft=d.dvGuardBandLeft; o.dvGuardBandTop=d.dvGuardBandTop;
    o.dvGuardBandRight=d.dvGuardBandRight; o.dvGuardBandBottom=d.dvGuardBandBottom;
    o.dwStencilCaps=d.dwStencilCaps;
    o.dwFVFCaps=d.dwFVFCaps;
    o.dwTextureOpCaps=d.dwTextureOpCaps;
    o.wMaxTextureBlendStages=o.wMaxSimultaneousTextures=8;
    // Programs tell a card by the color model in the first one, and the other device by the second.
    D3DDEVICEDESC none{};
    none.dwSize=sizeof none;
    const bool hardware=id==IID_IDirect3DHALDevice;
    *card=hardware ? o : none;
    *memory=hardware ? none : o;
}

struct Light final : Object<Light,IDirect3DLight,&IID_IDirect3DLight> {
    Direct3D *const parent;
    D3DLIGHT2 data{};
    Viewport *owner=nullptr;
    explicit Light(Direct3D *p) : parent(p) { data.dwSize=sizeof data; data.dltType=D3DLIGHT_POINT; parent->AddRef(); }
    ~Light() { parent->Release(); }
    HRESULT WINAPI Initialize(IDirect3D *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI SetLight(D3DLIGHT *d) override { Hold turn;
        if (!d || (d->dwSize!=sizeof(D3DLIGHT) && d->dwSize!=sizeof(D3DLIGHT2))) return DDERR_INVALIDPARAMS;
        memcpy(static_cast<void *>(&data),d,d->dwSize);
        if (d->dwSize==sizeof(D3DLIGHT)) data.dwFlags=D3DLIGHT_ACTIVE; // The first kind had no switch
        return D3D_OK;
    }
    HRESULT WINAPI GetLight(D3DLIGHT *d) override { Hold turn;
        return d && (d->dwSize==sizeof(D3DLIGHT) || d->dwSize==sizeof(D3DLIGHT2)) && give(data,reinterpret_cast<D3DLIGHT2 *>(d),sizeof(D3DLIGHT)) ? D3D_OK : DDERR_INVALIDPARAMS;
    }
    bool shines() const { return data.dwFlags & D3DLIGHT_ACTIVE; }
    D3DLIGHT7 modern() const {
        D3DLIGHT7 l{};
        l.dltType=data.dltType==D3DLIGHT_GLSPOT ? D3DLIGHT_SPOT : data.dltType==D3DLIGHT_PARALLELPOINT ? D3DLIGHT_DIRECTIONAL : data.dltType;
        l.dcvDiffuse=data.dcvColor;
        if (!(data.dwFlags & D3DLIGHT_NO_SPECULAR)) l.dcvSpecular=data.dcvColor;
        l.dvPosition=data.dvPosition;
        l.dvDirection=data.dvDirection;
        // Parallel rays from the place of the light through the middle of the world
        if (data.dltType==D3DLIGHT_PARALLELPOINT) { l.dvDirection.x=-data.dvPosition.x; l.dvDirection.y=-data.dvPosition.y; l.dvDirection.z=-data.dvPosition.z; }
        l.dvRange=data.dvRange;
        l.dvFalloff=data.dvFalloff;
        l.dvAttenuation0=data.dvAttenuation0; l.dvAttenuation1=data.dvAttenuation1; l.dvAttenuation2=data.dvAttenuation2;
        l.dvTheta=data.dvTheta; l.dvPhi=data.dvPhi;
        return l;
    }
};

struct Material final : IDirect3DMaterial, IDirect3DMaterial2, IDirect3DMaterial3 {
    Direct3D *const parent;
    LONG refs=1;
    DWORD handle=0;
    D3DMATERIAL data{};
    explicit Material(Direct3D *p) : parent(p) { data.dwSize=sizeof data; parent->AddRef(); }
    ~Material() { parent->forget(handle); parent->Release(); }
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        *out=id==IID_IDirect3DMaterial || id==IID_IUnknown ? static_cast<void *>(static_cast<IDirect3DMaterial *>(this)) :
            id==IID_IDirect3DMaterial2 ? static_cast<void *>(static_cast<IDirect3DMaterial2 *>(this)) :
            id==IID_IDirect3DMaterial3 ? static_cast<void *>(static_cast<IDirect3DMaterial3 *>(this)) : nullptr;
        if (!*out) return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override { Hold turn; const ULONG n=InterlockedDecrement(&refs); if (!n) delete this; return n; }
    HRESULT WINAPI Initialize(IDirect3D *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI SetMaterial(D3DMATERIAL *m) override { Hold turn;
        if (!m || m->dwSize!=sizeof *m) return DDERR_INVALIDPARAMS;
        data=*m;
        return D3D_OK;
    }
    HRESULT WINAPI GetMaterial(D3DMATERIAL *m) override { Hold turn;
        if (!m || m->dwSize!=sizeof *m) return DDERR_INVALIDPARAMS;
        *m=data;
        return D3D_OK;
    }
    HRESULT number(void *device,DWORD *out) {
        if (!device || !out) return DDERR_INVALIDPARAMS;
        if (!handle) handle=parent->name(Direct3D::MATERIAL,this);
        *out=handle;
        return D3D_OK;
    }
    HRESULT WINAPI GetHandle(IDirect3DDevice *d,D3DMATERIALHANDLE *out) override { Hold turn; return number(d,out); }
    HRESULT WINAPI GetHandle(IDirect3DDevice2 *d,D3DMATERIALHANDLE *out) override { Hold turn; return number(d,out); }
    HRESULT WINAPI GetHandle(IDirect3DDevice3 *d,D3DMATERIALHANDLE *out) override { Hold turn; return number(d,out); }
    HRESULT WINAPI Reserve() override { return DDERR_UNSUPPORTED; } // Never did anything
    HRESULT WINAPI Unreserve() override { return DDERR_UNSUPPORTED; }
};

struct Viewport final : IDirect3DViewport3 {
    Direct3D *const parent;
    LONG refs=1;
    OldDevice *device=nullptr;
    // Which part of space is seen. The first version scales, the later ones name a box.
    DWORD x=0, y=0, width=0, height=0;
    float scale[2]={}, clip[4]={-1,1,2,2}, depth[2]={0,1};
    bool set=false, boxed=false;
    std::vector<Light *> lights; // With a reference
    DWORD background=0;
    IDirectDrawSurface *behind=nullptr;
    explicit Viewport(Direct3D *p) : parent(p) { parent->AddRef(); }
    ~Viewport() {
        for (auto l : lights) { l->owner=nullptr; l->Release(); }
        if (behind) behind->Release();
        parent->Release();
    }
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id!=IID_IUnknown && id!=IID_IDirect3DViewport && id!=IID_IDirect3DViewport2 && id!=IID_IDirect3DViewport3) return E_NOINTERFACE;
        *out=static_cast<IDirect3DViewport3 *>(this); // Each version begins with the one before.
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override { Hold turn; const ULONG n=InterlockedDecrement(&refs); if (!n) delete this; return n; }
    HRESULT WINAPI Initialize(IDirect3D *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT place(DWORD l,DWORD t,DWORD w,DWORD h);
    HRESULT WINAPI SetViewport(D3DVIEWPORT *v) override { Hold turn;
        if (!v || v->dwSize!=sizeof *v) return DDERR_INVALIDPARAMS;
        const HRESULT hr=place(v->dwX,v->dwY,v->dwWidth,v->dwHeight);
        if (FAILED(hr)) return hr;
        boxed=false;
        scale[0]=v->dvScaleX; scale[1]=v->dvScaleY;
        // Many programs leave both depths at zero, which was never looked at.
        depth[0]=v->dvMinZ; depth[1]=v->dvMaxZ;
        return D3D_OK;
    }
    HRESULT WINAPI GetViewport(D3DVIEWPORT *v) override { Hold turn;
        if (!v || v->dwSize!=sizeof *v) return DDERR_INVALIDPARAMS;
        if (!set) return D3DERR_VIEWPORTDATANOTSET;
        const float sx=boxed ? width/clip[2] : scale[0], sy=boxed ? height/clip[3] : scale[1];
        *v={sizeof *v,x,y,width,height,sx,sy,sx ? width/(2*sx) : 0,sy ? height/(2*sy) : 0,depth[0],depth[1]};
        return D3D_OK;
    }
    HRESULT WINAPI SetViewport2(D3DVIEWPORT2 *v) override { Hold turn;
        if (!v || v->dwSize!=sizeof *v || !v->dvClipWidth || !v->dvClipHeight) return DDERR_INVALIDPARAMS;
        const HRESULT hr=place(v->dwX,v->dwY,v->dwWidth,v->dwHeight);
        if (FAILED(hr)) return hr;
        boxed=true;
        clip[0]=v->dvClipX; clip[1]=v->dvClipY; clip[2]=v->dvClipWidth; clip[3]=v->dvClipHeight;
        depth[0]=v->dvMinZ; depth[1]=v->dvMaxZ;
        return D3D_OK;
    }
    HRESULT WINAPI GetViewport2(D3DVIEWPORT2 *v) override { Hold turn;
        if (!v || v->dwSize!=sizeof *v) return DDERR_INVALIDPARAMS;
        if (!set) return D3DERR_VIEWPORTDATANOTSET;
        const float w=boxed ? clip[2] : scale[0] ? width/scale[0] : 0, h=boxed ? clip[3] : scale[1] ? height/scale[1] : 0;
        *v={sizeof *v,x,y,width,height,boxed ? clip[0] : -w/2,boxed ? clip[1] : h/2,w,h,depth[0],depth[1]};
        return D3D_OK;
    }
    // Brings what is seen to the box from -1 to 1. Applied after the projection.
    D3DMATRIX lens() const {
        D3DMATRIX m=unit();
        if (!set) return m;
        if (!boxed) {
            if (scale[0]) m._11=2*scale[0]/width;
            if (scale[1]) m._22=2*scale[1]/height;
            return m;
        }
        m._11=2/clip[2];
        m._22=2/clip[3];
        m._41=-1-2*clip[0]/clip[2];
        m._42=1-2*clip[1]/clip[3];
        if (depth[1]!=depth[0]) { m._33=1/(depth[1]-depth[0]); m._43=-depth[0]*m._33; }
        return m;
    }
    HRESULT WINAPI TransformVertices(DWORD count,D3DTRANSFORMDATA *d,DWORD flags,DWORD *offscreen) override;
    HRESULT WINAPI LightElements(DWORD,D3DLIGHTDATA *) override { return DDERR_UNSUPPORTED; } // The documentation says that it was never there
    HRESULT WINAPI SetBackground(D3DMATERIALHANDLE h) override { Hold turn;
        if (h && !parent->find(Direct3D::MATERIAL,h)) return DDERR_INVALIDPARAMS;
        background=h;
        return D3D_OK;
    }
    HRESULT WINAPI GetBackground(D3DMATERIALHANDLE *h,WINBOOL *valid) override { Hold turn;
        if (h) *h=background;
        if (valid) *valid=background!=0;
        return D3D_OK;
    }
    HRESULT WINAPI SetBackgroundDepth(IDirectDrawSurface *s) override { Hold turn;
        // A clear of the depth buffer copies it, see wipe. It has to have 16 bits.
        if (s) {
            const auto found=static_cast<Surface *>(parent->draw->anyVersion(s));
            if (!found || found->desc.ddpfPixelFormat.dwZBufferBitDepth!=16) return DDERR_INVALIDPARAMS;
            s->AddRef();
        }
        if (behind) behind->Release();
        behind=s;
        return D3D_OK;
    }
    HRESULT WINAPI GetBackgroundDepth(IDirectDrawSurface **s,WINBOOL *valid) override { Hold turn;
        if (s && (*s=behind)) behind->AddRef();
        if (valid) *valid=behind!=nullptr;
        return D3D_OK;
    }
    HRESULT WINAPI SetBackgroundDepth2(IDirectDrawSurface4 *s) override { Hold turn;
        Surface *found=s ? parent->draw->find(s) : nullptr;
        return s && !found ? DDERR_INVALIDPARAMS : SetBackgroundDepth(found);
    }
    HRESULT WINAPI GetBackgroundDepth2(IDirectDrawSurface4 **s,WINBOOL *valid) override { Hold turn;
        if (s) { *s=nullptr; if (behind) { behind->AddRef(); *s=parent->draw->view<IDirectDrawSurface4>(behind); } }
        if (valid) *valid=behind!=nullptr;
        return D3D_OK;
    }
    HRESULT WINAPI Clear(DWORD count,D3DRECT *rects,DWORD flags) override { Hold turn;
        auto m=static_cast<Material *>(parent->find(Direct3D::MATERIAL,background));
        DWORD color=0;
        if (m) for (float c : {m->data.diffuse.a,m->data.diffuse.r,m->data.diffuse.g,m->data.diffuse.b}) color=color<<8|DWORD(std::min(std::max(c,0.f),1.f)*255+0.5f);
        return wipe(count,rects,flags & (D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER),color,1,0,true);
    }
    HRESULT WINAPI Clear2(DWORD count,D3DRECT *rects,DWORD flags,DWORD color,D3DVALUE z,DWORD stencil) override { Hold turn; return wipe(count,rects,flags,color,z,stencil,false); }
    HRESULT wipe(DWORD count,D3DRECT *rects,DWORD flags,DWORD color,float z,DWORD stencil,bool kind);
    HRESULT WINAPI AddLight(IDirect3DLight *light) override { Hold turn;
        auto l=static_cast<Light *>(light);
        if (!l || l->owner) return DDERR_INVALIDPARAMS;
        l->AddRef();
        l->owner=this;
        lights.push_back(l);
        return D3D_OK;
    }
    HRESULT WINAPI DeleteLight(IDirect3DLight *light) override { Hold turn;
        auto at=std::find(lights.begin(),lights.end(),static_cast<Light *>(light));
        if (at==lights.end()) return DDERR_INVALIDPARAMS;
        lights.erase(at);
        static_cast<Light *>(light)->owner=nullptr;
        light->Release();
        return D3D_OK;
    }
    HRESULT WINAPI NextLight(IDirect3DLight *from,IDirect3DLight **out,DWORD flags) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nextOf(lights,static_cast<Light *>(from),flags);
        if (*out) (*out)->AddRef();
        return *out ? D3D_OK : DDERR_INVALIDPARAMS;
    }
    template<class T> static T *nextOf(const std::vector<T *> &list,T *from,DWORD flags) {
        if (list.empty()) return nullptr;
        if (flags==D3DNEXT_HEAD) return list.front();
        if (flags==D3DNEXT_TAIL) return list.back();
        auto at=std::find(list.begin(),list.end(),from);
        return flags==D3DNEXT_NEXT && at!=list.end() && at+1!=list.end() ? at[1] : nullptr;
    }
};

struct ExecuteBuffer final : Object<ExecuteBuffer,IDirect3DExecuteBuffer,&IID_IDirect3DExecuteBuffer> {
    std::vector<BYTE> own;
    BYTE *bytes;
    const DWORD size;
    D3DEXECUTEDATA data{};
    bool locked=false;
    ExecuteBuffer(DWORD n,void *given) : own(given ? 0 : n), bytes(given ? static_cast<BYTE *>(given) : own.data()), size(n) { data.dwSize=sizeof data; }
    HRESULT WINAPI Initialize(IDirect3DDevice *,D3DEXECUTEBUFFERDESC *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI Lock(D3DEXECUTEBUFFERDESC *d) override { Hold turn;
        if (!d || d->dwSize!=sizeof *d) return DDERR_INVALIDPARAMS;
        if (locked) return D3DERR_EXECUTE_LOCKED;
        locked=true;
        d->dwFlags=D3DDEB_BUFSIZE|D3DDEB_CAPS|D3DDEB_LPDATA;
        d->dwCaps=D3DDEBCAPS_SYSTEMMEMORY;
        d->dwBufferSize=size;
        d->lpData=bytes;
        return D3D_OK;
    }
    HRESULT WINAPI Unlock() override { Hold turn;
        if (!locked) return D3DERR_EXECUTE_NOT_LOCKED;
        locked=false;
        return D3D_OK;
    }
    HRESULT WINAPI SetExecuteData(D3DEXECUTEDATA *d) override { Hold turn;
        if (!d || d->dwSize!=sizeof *d) return DDERR_INVALIDPARAMS;
        if (d->dwVertexOffset>size || uint64_t(d->dwVertexCount)*32>size-d->dwVertexOffset || d->dwInstructionOffset>size ||
            d->dwInstructionLength>size-d->dwInstructionOffset) return DDERR_INVALIDPARAMS;
        data=*d;
        return D3D_OK;
    }
    HRESULT WINAPI GetExecuteData(D3DEXECUTEDATA *d) override { Hold turn;
        if (!d || d->dwSize!=sizeof *d) return DDERR_INVALIDPARAMS;
        *d=data;
        return D3D_OK;
    }
    HRESULT WINAPI Validate(DWORD *,LPD3DVALIDATECALLBACK,void *,DWORD) override { return DDERR_UNSUPPORTED; } // Neither was ever there
    HRESULT WINAPI Optimize(DWORD) override { return DDERR_UNSUPPORTED; }
};

struct VertexBuffer1 final : Object<VertexBuffer1,IDirect3DVertexBuffer,&IID_IDirect3DVertexBuffer> {
    VertexBuffer7 *const inner;
    explicit VertexBuffer1(VertexBuffer7 *b) : inner(b) {}
    ~VertexBuffer1() { inner->Release(); }
    HRESULT WINAPI Lock(DWORD flags,void **data,DWORD *size) override { Hold turn; return inner->Lock(flags,data,size); }
    HRESULT WINAPI Unlock() override { Hold turn; return inner->Unlock(); }
    HRESULT WINAPI GetVertexBufferDesc(D3DVERTEXBUFFERDESC *d) override { Hold turn; return inner->GetVertexBufferDesc(d); }
    HRESULT WINAPI Optimize(IDirect3DDevice3 *device,DWORD) override;
    HRESULT WINAPI ProcessVertices(DWORD op,DWORD at,DWORD count,IDirect3DVertexBuffer *from,DWORD first,IDirect3DDevice3 *device,DWORD flags) override;
};

// The layouts that had names before they were made of bits. All are 32 bytes long.
DWORD layoutOf(D3DVERTEXTYPE t) { return t==D3DVT_VERTEX ? D3DFVF_VERTEX : t==D3DVT_LVERTEX ? D3DFVF_LVERTEX : t==D3DVT_TLVERTEX ? D3DFVF_TLVERTEX : 0; }
static_assert(sizeof(D3DVERTEX)==32 && sizeof(D3DLVERTEX)==32 && sizeof(D3DTLVERTEX)==32);

struct OldDevice final : IDirect3DDevice, IDirect3DDevice2, IDirect3DDevice3 {
    Device7 *const inner;
    Direct3D *const parent;
    LONG refs=1;
    const GUID kind;
    std::vector<Viewport *> viewports; // With a reference
    Viewport *current=nullptr;
    D3DMATRIX own[3]={unit(),unit(),unit()}; // World, view and projection as the program gave them
    DWORD handles[3]={}; // Or by number, whose matrix can change at any time
    DWORD light[9]={}, material=0, shining=0;
    DWORD raw[96]={}; // Render states that became something else
    bool blends=true; // The texture is mixed in as TEXTUREMAPBLEND says, and not by stages
    D3DMATRIX product3=unit(); // All three and the viewport, from the last draw
    OldDevice(Device7 *d,REFGUID id,bool shines) : inner(d), parent(d->parent), kind(id) {
        Hold::needed=1;
        inner->old=true;
        inner->take();
        // On at first in Direct3D 1 and 2 only. Programs of the third can leave stray numbers in that color.
        inner->state(D3DRENDERSTATE_SPECULARENABLE,shines);
        raw[D3DRENDERSTATE_TEXTUREMAPBLEND]=D3DTBLEND_MODULATE;
        raw[D3DRENDERSTATE_TEXTUREMAG]=raw[D3DRENDERSTATE_TEXTUREMIN]=D3DFILTER_NEAREST;
        raw[D3DRENDERSTATE_TEXTUREADDRESS]=raw[D3DRENDERSTATE_TEXTUREADDRESSU]=raw[D3DRENDERSTATE_TEXTUREADDRESSV]=D3DTADDRESS_WRAP;
        raw[D3DRENDERSTATE_ROP2]=R2_COPYPEN;
        raw[D3DRENDERSTATE_PLANEMASK]=~0u;
        raw[D3DRENDERSTATE_ANISOTROPY]=1;
        light[D3DLIGHTSTATE_COLORMODEL]=D3DCOLOR_RGB;
        light[D3DLIGHTSTATE_COLORVERTEX]=TRUE;
    }
    ~OldDevice() {
        for (auto v : viewports) { v->device=nullptr; v->Release(); }
        inner->Release();
    }
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        *out=id==IID_IDirect3DDevice || id==IID_IUnknown ? static_cast<void *>(static_cast<IDirect3DDevice *>(this)) :
            id==IID_IDirect3DDevice2 ? static_cast<void *>(static_cast<IDirect3DDevice2 *>(this)) :
            id==IID_IDirect3DDevice3 ? static_cast<void *>(static_cast<IDirect3DDevice3 *>(this)) : nullptr;
        // The first version was a view of its surface.
        if (!*out) return inner->target->QueryInterface(id,out);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override { Hold turn; const ULONG n=InterlockedDecrement(&refs); if (!n) delete this; return n; }
    HRESULT WINAPI Initialize(IDirect3D *,GUID *,D3DDEVICEDESC *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI GetCaps(D3DDEVICEDESC *card,D3DDEVICEDESC *memory) override { Hold turn;
        D3DDEVICEDESC a, b;
        describeOld(kind,&a,&b);
        return give(a,card,172) && give(b,memory,172) ? D3D_OK : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI GetStats(D3DSTATS *s) override { Hold turn;
        if (!s || s->dwSize!=sizeof *s) return DDERR_INVALIDPARAMS;
        *s={};
        s->dwSize=sizeof *s;
        return D3D_OK;
    }
    HRESULT WINAPI BeginScene() override { Hold turn; return inner->BeginScene(); }
    HRESULT WINAPI EndScene() override { Hold turn; return inner->EndScene(); }
    template<class I> HRESULT parentAs(I **out);
    HRESULT WINAPI GetDirect3D(IDirect3D **out) override { Hold turn; return parentAs(out); }
    HRESULT WINAPI GetDirect3D(IDirect3D2 **out) override { Hold turn; return parentAs(out); }
    HRESULT WINAPI GetDirect3D(IDirect3D3 **out) override { Hold turn; return parentAs(out); }

    // Texture formats
    HRESULT WINAPI EnumTextureFormats(LPD3DENUMPIXELFORMATSCALLBACK callback,void *context) override { Hold turn; return inner->EnumTextureFormats(callback,context); }
    HRESULT WINAPI EnumTextureFormats(LPD3DENUMTEXTUREFORMATSCALLBACK callback,void *context) override { Hold turn;
        if (!callback) return DDERR_INVALIDPARAMS;
        struct Call { LPD3DENUMTEXTUREFORMATSCALLBACK callback; void *context; } call={callback,context};
        return inner->EnumTextureFormats([](DDPIXELFORMAT *f,void *p) CALLBACK -> HRESULT {
            // Gray, bump and compressed textures came with DirectX 6. Older programs do not expect them in the list.
            if (f->dwFlags & ~DWORD(DDPF_RGB|DDPF_ALPHAPIXELS|DDPF_PALETTEINDEXED8)) return D3DENUMRET_OK;
            DDSURFACEDESC d{};
            d.dwSize=sizeof d;
            d.dwFlags=DDSD_CAPS|DDSD_PIXELFORMAT;
            d.ddsCaps.dwCaps=DDSCAPS_TEXTURE;
            d.ddpfPixelFormat=*f;
            return static_cast<Call *>(p)->callback(&d,static_cast<Call *>(p)->context);
        },&call);
    }
    Surface *surfaceOf(IDirect3DTexture *t) const { for (auto s=parent->draw->surfaces;t && s;s=s->following) if (&s->texture1==t) return s; return nullptr; }
    Surface *surfaceOf(IDirect3DTexture2 *t) const { for (auto s=parent->draw->surfaces;t && s;s=s->following) if (&s->texture2==t) return s; return nullptr; }
    template<class T> HRESULT swapTextures(T *a,T *b) {
        Surface *x=surfaceOf(a), *y=surfaceOf(b);
        DWORD unused;
        if (!x || !y || FAILED(x->nameTexture(&unused)) || FAILED(y->nameTexture(&unused))) return DDERR_INVALIDPARAMS;
        std::swap(parent->named[x->handle-1],parent->named[y->handle-1]);
        std::swap(x->handle,y->handle);
        if (raw[1]==x->handle || raw[1]==y->handle) chooseTexture(raw[1]);
        return D3D_OK;
    }
    HRESULT WINAPI SwapTextureHandles(IDirect3DTexture *a,IDirect3DTexture *b) override { Hold turn; return swapTextures(a,b); }
    HRESULT WINAPI SwapTextureHandles(IDirect3DTexture2 *a,IDirect3DTexture2 *b) override { Hold turn; return swapTextures(a,b); }
    HRESULT chooseTexture(DWORD handle) {
        auto s=static_cast<Surface *>(parent->find(Direct3D::TEXTURE,handle));
        if (handle && !s) return DDERR_INVALIDPARAMS;
        raw[D3DRENDERSTATE_TEXTUREHANDLE]=handle;
        return inner->SetTexture(0,s ? &s->version7 : nullptr);
    }
    HRESULT WINAPI SetTexture(DWORD stage,IDirect3DTexture2 *t) override { Hold turn;
        Surface *s=surfaceOf(t);
        if (t && !s) return DDERR_INVALIDPARAMS;
        if (!stage) raw[D3DRENDERSTATE_TEXTUREHANDLE]=s ? s->handle : 0;
        return inner->SetTexture(stage,s ? &s->version7 : nullptr);
    }
    HRESULT WINAPI GetTexture(DWORD stage,IDirect3DTexture2 **out) override { Hold turn;
        if (stage>7 || !out) return DDERR_INVALIDPARAMS;
        Surface *s=inner->bound[stage];
        *out=s ? &s->texture2 : nullptr;
        if (s) s->AddRef();
        return D3D_OK;
    }

    // Viewports
    HRESULT add(IDirect3DViewport *viewport) {
        auto v=static_cast<Viewport *>(static_cast<IDirect3DViewport3 *>(viewport));
        if (!v || v->device) return DDERR_INVALIDPARAMS;
        v->AddRef();
        v->device=this;
        viewports.push_back(v);
        return D3D_OK;
    }
    HRESULT remove(IDirect3DViewport *viewport) {
        auto v=static_cast<Viewport *>(static_cast<IDirect3DViewport3 *>(viewport));
        auto at=std::find(viewports.begin(),viewports.end(),v);
        if (at==viewports.end()) return DDERR_INVALIDPARAMS;
        viewports.erase(at);
        if (current==v) current=nullptr;
        v->device=nullptr;
        v->Release();
        return D3D_OK;
    }
    template<class I> HRESULT next(IDirect3DViewport *from,I **out,DWORD flags) {
        if (!out) return DDERR_INVALIDPARAMS;
        *out=Viewport::nextOf(viewports,static_cast<Viewport *>(static_cast<IDirect3DViewport3 *>(from)),flags);
        if (*out) (*out)->AddRef();
        return *out ? D3D_OK : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI AddViewport(IDirect3DViewport *v) override { Hold turn; return add(v); }
    HRESULT WINAPI AddViewport(IDirect3DViewport2 *v) override { Hold turn; return add(v); }
    HRESULT WINAPI AddViewport(IDirect3DViewport3 *v) override { Hold turn; return add(v); }
    HRESULT WINAPI DeleteViewport(IDirect3DViewport *v) override { Hold turn; return remove(v); }
    HRESULT WINAPI DeleteViewport(IDirect3DViewport2 *v) override { Hold turn; return remove(v); }
    HRESULT WINAPI DeleteViewport(IDirect3DViewport3 *v) override { Hold turn; return remove(v); }
    HRESULT WINAPI NextViewport(IDirect3DViewport *v,IDirect3DViewport **out,DWORD f) override { Hold turn; return next(v,out,f); }
    HRESULT WINAPI NextViewport(IDirect3DViewport2 *v,IDirect3DViewport2 **out,DWORD f) override { Hold turn; return next(v,out,f); }
    HRESULT WINAPI NextViewport(IDirect3DViewport3 *v,IDirect3DViewport3 **out,DWORD f) override { Hold turn; return next(v,out,f); }
    HRESULT choose(IDirect3DViewport *viewport) {
        auto v=static_cast<Viewport *>(static_cast<IDirect3DViewport3 *>(viewport));
        if (!v || v->device!=this) return DDERR_INVALIDPARAMS;
        current=v;
        return D3D_OK;
    }
    template<class I> HRESULT chosen(I **out) {
        if (!out) return DDERR_INVALIDPARAMS;
        *out=current;
        if (!current) return D3DERR_NOCURRENTVIEWPORT;
        current->AddRef();
        return D3D_OK;
    }
    HRESULT WINAPI SetCurrentViewport(IDirect3DViewport2 *v) override { Hold turn; return choose(v); }
    HRESULT WINAPI SetCurrentViewport(IDirect3DViewport3 *v) override { Hold turn; return choose(v); }
    HRESULT WINAPI GetCurrentViewport(IDirect3DViewport2 **out) override { Hold turn; return chosen(out); }
    HRESULT WINAPI GetCurrentViewport(IDirect3DViewport3 **out) override { Hold turn; return chosen(out); }

    // Render target
    HRESULT WINAPI SetRenderTarget(IDirectDrawSurface *s,DWORD flags) override { Hold turn;
        Surface *found=parent->draw->anyVersion(s);
        return found ? inner->SetRenderTarget(&found->version7,flags) : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI SetRenderTarget(IDirectDrawSurface4 *s,DWORD flags) override { Hold turn;
        Surface *found=parent->draw->anyVersion(s);
        return found ? inner->SetRenderTarget(&found->version7,flags) : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI GetRenderTarget(IDirectDrawSurface **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        inner->target->AddRef();
        *out=inner->target;
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderTarget(IDirectDrawSurface4 **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        inner->target->AddRef();
        inner->target->view(out);
        return D3D_OK;
    }

    // States
    void stage(DWORD n,DWORD value) { inner->SetTextureStageState(0,D3DTEXTURESTAGESTATETYPE(n),value); }
    void mix(DWORD how) {
        const bool alpha=inner->bound[0] && inner->bound[0]->pixels->alpha;
        DWORD color=D3DTOP_MODULATE, second=alpha ? D3DTOP_SELECTARG1 : D3DTOP_SELECTARG2;
        switch (how) {
            case D3DTBLEND_DECAL: case D3DTBLEND_COPY: case D3DTBLEND_DECALMASK: color=second=D3DTOP_SELECTARG1; break;
            case D3DTBLEND_DECALALPHA: color=D3DTOP_BLENDTEXTUREALPHA; second=D3DTOP_SELECTARG2; break;
            case D3DTBLEND_MODULATEALPHA: second=D3DTOP_MODULATE; break;
            case D3DTBLEND_ADD: color=D3DTOP_ADD; second=D3DTOP_SELECTARG2; break;
        }
        // Without a texture there is nothing to mix.
        if (!inner->bound[0]) color=second=D3DTOP_SELECTARG2;
        const DWORD all[][2]={{D3DTSS_COLOROP,color},{D3DTSS_COLORARG1,D3DTA_TEXTURE},{D3DTSS_COLORARG2,D3DTA_CURRENT},
                              {D3DTSS_ALPHAOP,second},{D3DTSS_ALPHAARG1,D3DTA_TEXTURE},{D3DTSS_ALPHAARG2,D3DTA_CURRENT}};
        for (auto &s : all) stage(s[0],s[1]);
    }
    HRESULT WINAPI SetRenderState(D3DRENDERSTATETYPE n,DWORD v) override { Hold turn;
        const DWORD s=n;
        if (!s || s>D3DRENDERSTATE_CLIPPLANEENABLE) return DDERR_INVALIDPARAMS;
        if (s==D3DRENDERSTATE_TEXTUREHANDLE) return chooseTexture(v);
        inner->take();
        if (s<96) raw[s]=v;
        switch (s) {
            case D3DRENDERSTATE_TEXTUREMAPBLEND: blends=true; return D3D_OK;
            case D3DRENDERSTATE_TEXTUREADDRESS:
                raw[D3DRENDERSTATE_TEXTUREADDRESSU]=raw[D3DRENDERSTATE_TEXTUREADDRESSV]=v;
                stage(D3DTSS_ADDRESS,v);
                return D3D_OK;
            case D3DRENDERSTATE_TEXTUREADDRESSU: stage(D3DTSS_ADDRESSU,v); return D3D_OK;
            case D3DRENDERSTATE_TEXTUREADDRESSV: stage(D3DTSS_ADDRESSV,v); return D3D_OK;
            case D3DRENDERSTATE_BORDERCOLOR: stage(D3DTSS_BORDERCOLOR,v); return D3D_OK;
            case D3DRENDERSTATE_MIPMAPLODBIAS: stage(D3DTSS_MIPMAPLODBIAS,v); return D3D_OK;
            case D3DRENDERSTATE_ANISOTROPY: stage(D3DTSS_MAXANISOTROPY,v); return D3D_OK;
            case D3DRENDERSTATE_TEXTUREMAG: stage(D3DTSS_MAGFILTER,v==D3DFILTER_NEAREST ? D3DTFG_POINT : D3DTFG_LINEAR); return D3D_OK;
            case D3DRENDERSTATE_TEXTUREMIN: {
                const bool smooth=v==D3DFILTER_LINEAR || v==D3DFILTER_MIPLINEAR || v==D3DFILTER_LINEARMIPLINEAR;
                stage(D3DTSS_MINFILTER,smooth ? D3DTFN_LINEAR : D3DTFN_POINT);
                stage(D3DTSS_MIPFILTER,v==D3DFILTER_MIPNEAREST || v==D3DFILTER_MIPLINEAR ? D3DTFP_POINT : v>=D3DFILTER_LINEARMIPNEAREST ? D3DTFP_LINEAR : D3DTFP_NONE);
                return D3D_OK;
            }
            case D3DRENDERSTATE_WRAPU: case D3DRENDERSTATE_WRAPV:
                inner->state(D3DRENDERSTATE_WRAP0,(raw[D3DRENDERSTATE_WRAPU] ? D3DWRAP_U : 0)|(raw[D3DRENDERSTATE_WRAPV] ? D3DWRAP_V : 0));
                return D3D_OK;
            case D3DRENDERSTATE_STIPPLEENABLE: inner->stipple=v ? raw+D3DRENDERSTATE_STIPPLEPATTERN00 : nullptr; return D3D_OK;
            case D3DRENDERSTATE_ROP2: if (v!=R2_COPYPEN) missing("raster operations of early Direct3D"); return D3D_OK;
            case D3DRENDERSTATE_PLANEMASK: case D3DRENDERSTATE_MONOENABLE: case D3DRENDERSTATE_SUBPIXEL: case D3DRENDERSTATE_SUBPIXELX: return D3D_OK;
        }
        if (s>=D3DRENDERSTATE_STIPPLEPATTERN00 && s<96) return D3D_OK;
        return inner->SetRenderState(n,v);
    }
    HRESULT WINAPI GetRenderState(D3DRENDERSTATETYPE n,DWORD *out) override { Hold turn;
        const DWORD s=n;
        if (!out || !s || s>D3DRENDERSTATE_CLIPPLANEENABLE) return DDERR_INVALIDPARAMS;
        switch (s) {
            case D3DRENDERSTATE_TEXTUREHANDLE: case D3DRENDERSTATE_TEXTUREADDRESS: case D3DRENDERSTATE_WRAPU: case D3DRENDERSTATE_WRAPV:
            case D3DRENDERSTATE_MONOENABLE: case D3DRENDERSTATE_ROP2: case D3DRENDERSTATE_PLANEMASK: case D3DRENDERSTATE_TEXTUREMAG:
            case D3DRENDERSTATE_TEXTUREMIN: case D3DRENDERSTATE_TEXTUREMAPBLEND: case D3DRENDERSTATE_SUBPIXEL: case D3DRENDERSTATE_SUBPIXELX:
            case D3DRENDERSTATE_STIPPLEENABLE: case D3DRENDERSTATE_BORDERCOLOR: case D3DRENDERSTATE_TEXTUREADDRESSU: case D3DRENDERSTATE_TEXTUREADDRESSV:
            case D3DRENDERSTATE_MIPMAPLODBIAS: case D3DRENDERSTATE_ANISOTROPY: *out=raw[s]; return D3D_OK;
        }
        if (s>=D3DRENDERSTATE_STIPPLEPATTERN00 && s<96) { *out=raw[s]; return D3D_OK; }
        return inner->GetRenderState(n,out);
    }
    HRESULT WINAPI SetTextureStageState(DWORD i,D3DTEXTURESTAGESTATETYPE n,DWORD v) override { Hold turn;
        if (!i && blends && (n==D3DTSS_COLOROP || n==D3DTSS_ALPHAOP)) {
            mix(raw[D3DRENDERSTATE_TEXTUREMAPBLEND]);
            blends=false; // Stages have the say from here on
        }
        return inner->SetTextureStageState(i,n,v);
    }
    HRESULT WINAPI GetTextureStageState(DWORD i,D3DTEXTURESTAGESTATETYPE n,DWORD *out) override { Hold turn; return inner->GetTextureStageState(i,n,out); }
    HRESULT WINAPI ValidateDevice(DWORD *passes) override { Hold turn; return inner->ValidateDevice(passes); }
    HRESULT WINAPI SetLightState(D3DLIGHTSTATETYPE n,DWORD v) override { Hold turn;
        const DWORD s=n;
        if (!s || s>8) return DDERR_INVALIDPARAMS;
        if (s==D3DLIGHTSTATE_MATERIAL) {
            if (v && !parent->find(Direct3D::MATERIAL,v)) return DDERR_INVALIDPARAMS;
            material=v;
        }
        light[s]=v;
        inner->take();
        switch (s) {
            case D3DLIGHTSTATE_AMBIENT: inner->state(D3DRENDERSTATE_AMBIENT,v); break;
            case D3DLIGHTSTATE_FOGMODE: inner->state(D3DRENDERSTATE_FOGVERTEXMODE,v); break;
            case D3DLIGHTSTATE_FOGSTART: inner->state(D3DRENDERSTATE_FOGSTART,v); break;
            case D3DLIGHTSTATE_FOGEND: inner->state(D3DRENDERSTATE_FOGEND,v); break;
            case D3DLIGHTSTATE_FOGDENSITY: inner->state(D3DRENDERSTATE_FOGDENSITY,v); break;
            case D3DLIGHTSTATE_COLORVERTEX: inner->state(D3DRENDERSTATE_COLORVERTEX,v); break;
        }
        return D3D_OK;
    }
    HRESULT WINAPI GetLightState(D3DLIGHTSTATETYPE n,DWORD *out) override { Hold turn;
        const DWORD s=n;
        if (!out || !s || s>8) return DDERR_INVALIDPARAMS;
        *out=light[s];
        return D3D_OK;
    }
    static int which(D3DTRANSFORMSTATETYPE t) { return DWORD(t)>=1 && DWORD(t)<=3 ? int(t)-1 : -1; }
    HRESULT WINAPI SetTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        const int i=which(t);
        if (!m || i<0) return DDERR_INVALIDPARAMS;
        own[i]=*m;
        handles[i]=0;
        return D3D_OK;
    }
    HRESULT WINAPI GetTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        const int i=which(t);
        if (!m || i<0) return DDERR_INVALIDPARAMS;
        *m=matrix(i);
        return D3D_OK;
    }
    HRESULT WINAPI MultiplyTransform(D3DTRANSFORMSTATETYPE t,D3DMATRIX *m) override { Hold turn;
        const int i=which(t);
        if (!m || i<0) return DDERR_INVALIDPARAMS;
        own[i]=product(*m,matrix(i));
        handles[i]=0;
        return D3D_OK;
    }
    const D3DMATRIX &matrix(int i) const {
        auto m=static_cast<D3DMATRIX *>(parent->find(Direct3D::MATRIX,handles[i]));
        return m ? *m : own[i];
    }
    HRESULT WINAPI SetClipStatus(D3DCLIPSTATUS *s) override { Hold turn; return inner->SetClipStatus(s); }
    HRESULT WINAPI GetClipStatus(D3DCLIPSTATUS *s) override { Hold turn; return inner->GetClipStatus(s); }

    // Matrices by number
    HRESULT WINAPI CreateMatrix(D3DMATRIXHANDLE *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=parent->name(Direct3D::MATRIX,new D3DMATRIX(unit()));
        return D3D_OK;
    }
    D3DMATRIX *numbered(DWORD h) const { return static_cast<D3DMATRIX *>(parent->find(Direct3D::MATRIX,h)); }
    HRESULT WINAPI SetMatrix(D3DMATRIXHANDLE h,D3DMATRIX *m) override { Hold turn;
        auto to=numbered(h);
        if (!to || !m) return DDERR_INVALIDPARAMS;
        *to=*m;
        return D3D_OK;
    }
    HRESULT WINAPI GetMatrix(D3DMATRIXHANDLE h,D3DMATRIX *m) override { Hold turn;
        auto from=numbered(h);
        if (!from || !m) return DDERR_INVALIDPARAMS;
        *m=*from;
        return D3D_OK;
    }
    HRESULT WINAPI DeleteMatrix(D3DMATRIXHANDLE h) override { Hold turn;
        auto m=numbered(h);
        if (!m) return DDERR_INVALIDPARAMS;
        for (int i=0;i<3;i++) if (handles[i]==h) { own[i]=*m; handles[i]=0; }
        delete m;
        parent->forget(h);
        return D3D_OK;
    }

    // Hands everything to the device that a draw needs.
    HRESULT prepare(DWORD fvf,DWORD flags) {
        if (!current) return D3DERR_INVALIDCURRENTVIEWPORT;
        inner->take();
        auto &v=*current;
        if (v.set) {
            D3DVIEWPORT7 view={v.x,v.y,v.width,v.height,0,1};
            const HRESULT hr=inner->SetViewport(&view);
            if (FAILED(hr)) return hr;
        }
        D3DMATRIX world=matrix(0), look=matrix(1), seen=product(matrix(2),v.lens());
        inner->SetTransform(D3DTRANSFORMSTATE_WORLD,&world);
        inner->SetTransform(D3DTRANSFORMSTATE_VIEW,&look);
        inner->SetTransform(D3DTRANSFORMSTATE_PROJECTION,&seen);
        product3=product(product(world,look),seen);
        auto m=static_cast<Material *>(parent->find(Direct3D::MATERIAL,material));
        const bool lit=m && (fvf & D3DFVF_NORMAL) && !(flags & D3DDP_DONOTLIGHT) && (fvf & D3DFVF_POSITION_MASK)!=D3DFVF_XYZRHW;
        inner->state(D3DRENDERSTATE_LIGHTING,lit);
        if (lit) {
            D3DMATERIAL7 now;
            now.diffuse=m->data.diffuse; now.ambient=m->data.ambient; now.specular=m->data.specular; now.emissive=m->data.emissive; now.power=m->data.power;
            inner->SetMaterial(&now);
            DWORD n=0;
            for (auto l : v.lights) if (l->shines()) {
                D3DLIGHT7 one=l->modern();
                inner->SetLight(n,&one);
                inner->LightEnable(n++,TRUE);
            }
            for (DWORD i=n;i<shining;i++) inner->LightEnable(i,FALSE);
            shining=n;
        }
        if (blends) mix(raw[D3DRENDERSTATE_TEXTUREMAPBLEND]);
        return D3D_OK;
    }
    HRESULT draw(D3DPRIMITIVETYPE type,DWORD fvf,void *vertices,DWORD count,DWORD flags) {
        if (!vertices || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(fvf,flags);
        return FAILED(hr) ? hr : inner->DrawPrimitive(type,fvf,vertices,count,0);
    }
    HRESULT drawIndexed(D3DPRIMITIVETYPE type,DWORD fvf,void *vertices,DWORD count,WORD *list,DWORD n,DWORD flags) {
        if (!vertices || !list || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(fvf,flags);
        return FAILED(hr) ? hr : inner->DrawIndexedPrimitive(type,fvf,vertices,count,list,n,0);
    }
    HRESULT WINAPI DrawPrimitive(D3DPRIMITIVETYPE t,D3DVERTEXTYPE k,void *v,DWORD n,DWORD f) override { Hold turn; return draw(t,layoutOf(k),v,n,f); }
    HRESULT WINAPI DrawPrimitive(D3DPRIMITIVETYPE t,DWORD fvf,void *v,DWORD n,DWORD f) override { Hold turn; return draw(t,fvf,v,n,f); }
    HRESULT WINAPI DrawIndexedPrimitive(D3DPRIMITIVETYPE t,D3DVERTEXTYPE k,void *v,DWORD n,WORD *i,DWORD c,DWORD f) override { Hold turn; return drawIndexed(t,layoutOf(k),v,n,i,c,f); }
    HRESULT WINAPI DrawIndexedPrimitive(D3DPRIMITIVETYPE t,DWORD fvf,void *v,DWORD n,WORD *i,DWORD c,DWORD f) override { Hold turn; return drawIndexed(t,fvf,v,n,i,c,f); }
    HRESULT WINAPI DrawPrimitiveStrided(D3DPRIMITIVETYPE t,DWORD fvf,D3DDRAWPRIMITIVESTRIDEDDATA *d,DWORD n,DWORD f) override { Hold turn;
        if (!d || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(fvf,f);
        return FAILED(hr) ? hr : inner->DrawPrimitiveStrided(t,fvf,d,n,0);
    }
    HRESULT WINAPI DrawIndexedPrimitiveStrided(D3DPRIMITIVETYPE t,DWORD fvf,D3DDRAWPRIMITIVESTRIDEDDATA *d,DWORD n,WORD *i,DWORD c,DWORD f) override { Hold turn;
        if (!d || !validLayout(fvf)) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(fvf,f);
        return FAILED(hr) ? hr : inner->DrawIndexedPrimitiveStrided(t,fvf,d,n,i,c,0);
    }
    HRESULT WINAPI DrawPrimitiveVB(D3DPRIMITIVETYPE t,IDirect3DVertexBuffer *b,DWORD first,DWORD n,DWORD f) override { Hold turn;
        auto v=static_cast<VertexBuffer1 *>(b);
        if (!v) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(v->inner->desc.dwFVF,f);
        return FAILED(hr) ? hr : inner->DrawPrimitiveVB(t,v->inner,first,n,0);
    }
    HRESULT WINAPI DrawIndexedPrimitiveVB(D3DPRIMITIVETYPE t,IDirect3DVertexBuffer *b,WORD *i,DWORD c,DWORD f) override { Hold turn;
        auto v=static_cast<VertexBuffer1 *>(b);
        if (!v) return DDERR_INVALIDPARAMS;
        const HRESULT hr=prepare(v->inner->desc.dwFVF,f);
        return FAILED(hr) ? hr : inner->DrawIndexedPrimitiveVB(t,v->inner,0,v->inner->desc.dwNumVertices,i,c,0);
    }
    // The answers have other names here than in Direct3D 7.
    HRESULT WINAPI ComputeSphereVisibility(D3DVECTOR *centers,D3DVALUE *radii,DWORD count,DWORD flags,DWORD *out) override { Hold turn;
        if (!centers || !radii || !count || !out) return DDERR_INVALIDPARAMS;
        HRESULT hr=prepare(0,0);
        if (SUCCEEDED(hr)) hr=inner->ComputeSphereVisibility(centers,radii,count,flags,out);
        for (DWORD i=0;SUCCEEDED(hr) && i<count;i++) {
            DWORD bits=0;
            for (int s=0;s<6;s++) {
                if (out[i] & D3DSTATUS_CLIPINTERSECTIONLEFT<<s) bits|=D3DVIS_OUTSIDE_LEFT<<(s*2);
                else if (out[i] & D3DSTATUS_CLIPUNIONLEFT<<s) bits|=D3DVIS_INTERSECT_LEFT<<(s*2);
            }
            out[i]=bits|(bits & 0x2aa8 ? D3DVIS_OUTSIDE_FRUSTUM : bits ? D3DVIS_INTERSECT_FRUSTUM : D3DVIS_INSIDE_FRUSTUM);
        }
        return hr;
    }

    // Vertices one after another
    struct { bool open=false, indexed=false; D3DPRIMITIVETYPE type{}; DWORD fvf=0, flags=0; std::vector<BYTE> vertices; std::vector<WORD> list; DWORD count=0; } piece;
    HRESULT begin(D3DPRIMITIVETYPE type,DWORD fvf,DWORD flags,void *vertices,DWORD count,bool indexed) {
        if (piece.open) return D3DERR_INBEGIN;
        if (DWORD(type)<D3DPT_POINTLIST || DWORD(type)>D3DPT_TRIANGLEFAN || !validLayout(fvf) || (indexed && !vertices)) return DDERR_INVALIDPARAMS;
        piece.open=true;
        piece.indexed=indexed;
        piece.type=type;
        piece.fvf=fvf;
        piece.flags=flags;
        piece.count=count;
        piece.list.clear();
        piece.vertices.clear();
        if (indexed) piece.vertices.assign(static_cast<BYTE *>(vertices),static_cast<BYTE *>(vertices)+size_t(count)*strideOf(fvf));
        return D3D_OK;
    }
    HRESULT WINAPI Begin(D3DPRIMITIVETYPE t,D3DVERTEXTYPE k,DWORD f) override { Hold turn; return begin(t,layoutOf(k),f,nullptr,0,false); }
    HRESULT WINAPI Begin(D3DPRIMITIVETYPE t,DWORD fvf,DWORD f) override { Hold turn; return begin(t,fvf,f,nullptr,0,false); }
    HRESULT WINAPI BeginIndexed(D3DPRIMITIVETYPE t,D3DVERTEXTYPE k,void *v,DWORD n,DWORD f) override { Hold turn; return begin(t,layoutOf(k),f,v,n,true); }
    HRESULT WINAPI BeginIndexed(D3DPRIMITIVETYPE t,DWORD fvf,void *v,DWORD n,DWORD f) override { Hold turn; return begin(t,fvf,f,v,n,true); }
    HRESULT WINAPI Vertex(void *v) override { Hold turn;
        if (!v) return DDERR_INVALIDPARAMS;
        if (!piece.open || piece.indexed) return D3DERR_NOTINBEGIN;
        piece.vertices.insert(piece.vertices.end(),static_cast<BYTE *>(v),static_cast<BYTE *>(v)+strideOf(piece.fvf));
        piece.count++;
        return D3D_OK;
    }
    HRESULT WINAPI Index(WORD i) override { Hold turn;
        if (!piece.open || !piece.indexed) return D3DERR_NOTINBEGIN;
        piece.list.push_back(i);
        return D3D_OK;
    }
    HRESULT WINAPI End(DWORD) override { Hold turn;
        if (!piece.open) return D3DERR_NOTINBEGIN;
        piece.open=false;
        if (!piece.count || (piece.indexed && piece.list.empty())) return D3D_OK;
        return piece.indexed ? drawIndexed(piece.type,piece.fvf,piece.vertices.data(),piece.count,piece.list.data(),DWORD(piece.list.size()),piece.flags)
                             : draw(piece.type,piece.fvf,piece.vertices.data(),piece.count,piece.flags);
    }

    // Lists of instructions
    HRESULT WINAPI CreateExecuteBuffer(D3DEXECUTEBUFFERDESC *d,IDirect3DExecuteBuffer **out,IUnknown *outer) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        if (!d || d->dwSize!=sizeof *d || !(d->dwFlags & D3DDEB_BUFSIZE) || !d->dwBufferSize || d->dwBufferSize>64u<<20) return DDERR_INVALIDPARAMS;
        *out=new ExecuteBuffer(d->dwBufferSize,d->dwFlags & D3DDEB_LPDATA ? d->lpData : nullptr);
        return D3D_OK;
    }
    // Vertices that an instruction worked on, with what counted at that moment. The graphics card does the work when they are drawn.
    struct Part { DWORD first, count, fvf, material; bool lit; D3DMATRIX own[3]; };
    // On which sides a vertex lies outside, and where it is on the screen
    DWORD outside(const float *p,const D3DMATRIX &all,float (&at)[4]) const {
        const float *m=&all._11;
        for (int j=0;j<4;j++) at[j]=p[0]*m[j]+p[1]*m[4+j]+p[2]*m[8+j]+m[12+j];
        return (at[0]<-at[3] ? D3DCLIP_LEFT : 0)|(at[0]>at[3] ? D3DCLIP_RIGHT : 0)|(at[1]>at[3] ? D3DCLIP_TOP : 0)|(at[1]<-at[3] ? D3DCLIP_BOTTOM : 0)|
               (at[2]<0 ? D3DCLIP_FRONT : 0)|(at[2]>at[3] ? D3DCLIP_BACK : 0);
    }
    void onScreen(float (&at)[4]) const {
        const auto &v=*current;
        const float w=at[3] ? 1/at[3] : 1;
        at[0]=v.x+(at[0]*w+1)*v.width/2;
        at[1]=v.y+(1-at[1]*w)*v.height/2;
        at[2]*=w;
        at[3]=w;
    }
    // With LEGACYMETAL_TRACE=1 every kind of instruction is written to the log once.
    static void traceInstruction(const D3DINSTRUCTION &i,const BYTE *from) {
        static bool seen[256][3];
        // Vertices are processed in three ways: lit, only transformed, or copied.
        const DWORD way=i.bOpcode==D3DOP_PROCESSVERTICES && i.wCount ? *reinterpret_cast<const DWORD *>(from) & D3DPROCESSVERTICES_OPMASK : 0;
        if (way>2 || seen[i.bOpcode][way]) return;
        seen[i.bOpcode][way]=true;
        std::fprintf(stderr,"trace execute buffer instruction %u way %lu count=%u\n",i.bOpcode,way,i.wCount);
    }
    HRESULT WINAPI Execute(IDirect3DExecuteBuffer *buffer,IDirect3DViewport *viewport,DWORD how) override { Hold turn;
        auto b=static_cast<ExecuteBuffer *>(buffer);
        if (!b) return DDERR_INVALIDPARAMS;
        if (b->locked) return D3DERR_EXECUTE_LOCKED;
        HRESULT hr=choose(viewport);
        if (FAILED(hr)) return hr;
        auto &e=b->data;
        const BYTE *vertices=b->bytes+e.dwVertexOffset, *start=b->bytes+e.dwInstructionOffset, *end=start+e.dwInstructionLength, *at=start;
        std::vector<BYTE> work(size_t(e.dwVertexCount)*32);
        std::vector<Part> parts;
        std::vector<WORD> list;
        DWORD &status=e.dsStatus.dwStatus;
        auto partOf=[&](DWORD v) -> const Part * {
            for (size_t i=parts.size();i-->0;) if (v>=parts[i].first && v-parts[i].first<parts[i].count) return &parts[i];
            return nullptr;
        };
        auto flush=[&](const Part *p,D3DPRIMITIVETYPE type) {
            if (!list.empty() && p) {
                D3DMATRIX saved[3];
                DWORD numbers[3], with=material;
                for (int i=0;i<3;i++) { saved[i]=own[i]; numbers[i]=handles[i]; own[i]=p->own[i]; handles[i]=0; }
                material=p->material;
                const HRESULT made=drawIndexed(type,p->fvf,work.data(),e.dwVertexCount,list.data(),DWORD(list.size()),p->lit ? 0 : D3DDP_DONOTLIGHT);
                if (FAILED(made)) hr=made;
                for (int i=0;i<3;i++) { own[i]=saved[i]; handles[i]=numbers[i]; }
                material=with;
            }
            list.clear();
        };
        auto shape=[&](D3DPRIMITIVETYPE type,DWORD corners,const BYTE *from,DWORD size,DWORD count) {
            const Part *now=nullptr;
            for (DWORD i=0;i<count;i++) {
                WORD v[3];
                memcpy(v,from+size_t(i)*size,corners*2);
                const Part *p=v[0]<e.dwVertexCount ? partOf(v[0]) : nullptr;
                bool good=p;
                for (DWORD c=1;good && c<corners;c++) {
                    good=v[c]<e.dwVertexCount;
                    const Part *q=good ? partOf(v[c]) : nullptr;
                    if (q!=p && good && (!q || q->fvf!=p->fvf || memcmp(q->own,p->own,sizeof p->own))) missing("triangles of differently processed vertices");
                }
                if (!good) continue;
                if (picking.on) { pick(*p,work.data(),v,DWORD(from+size_t(i)*size-b->bytes)); continue; }
                if (p!=now) { flush(now,type); now=p; }
                list.insert(list.end(),v,v+corners);
            }
            flush(now,type);
        };
        static const bool trace=[] { char value[2]; return GetEnvironmentVariableA("LEGACYMETAL_TRACE",value,2)==1 && value[0]=='1'; }();
        for (DWORD steps=0;at+4<=end && steps<1u<<20;steps++) {
            const D3DINSTRUCTION &i=*reinterpret_cast<const D3DINSTRUCTION *>(at);
            const BYTE *from=at+4;
            const DWORD count=i.wCount, size=i.bSize;
            if (i.bOpcode==D3DOP_EXIT) break;
            if (uint64_t(size)*count>uint64_t(end-from)) { std::fprintf(stderr,"LegacyMetal found an instruction beyond the end of its list\n"); return D3DERR_EXECUTE_FAILED; }
            const BYTE *next=from+size_t(size)*count;
            static constexpr BYTE least[]={0,4,4,8,8,12,8,8,8,16,8,0,16,4,24};
            if (i.bOpcode<sizeof least && count && size<least[i.bOpcode]) return D3DERR_EXECUTE_FAILED;
            if (trace) traceInstruction(i,from);
            if (picking.on && (i.bOpcode==D3DOP_LINE || i.bOpcode==D3DOP_POINT || i.bOpcode==D3DOP_SPAN || i.bOpcode==D3DOP_STATELIGHT ||
                               i.bOpcode==D3DOP_STATERENDER || i.bOpcode==D3DOP_TEXTURELOAD)) { at=next; continue; }
            switch (i.bOpcode) {
                case D3DOP_TRIANGLE: shape(D3DPT_TRIANGLELIST,3,from,size,count); break;
                case D3DOP_LINE: shape(D3DPT_LINELIST,2,from,size,count); break;
                case D3DOP_POINT:
                    for (DWORD n=0;n<count;n++) {
                        const auto &p=*reinterpret_cast<const D3DPOINT *>(from+n*size);
                        std::vector<WORD> all;
                        for (DWORD k=0;k<p.wCount;k++) all.push_back(WORD(p.wFirst+k));
                        shape(D3DPT_POINTLIST,1,reinterpret_cast<const BYTE *>(all.data()),2,DWORD(all.size()));
                    }
                    break;
                case D3DOP_SPAN: // Points that share a row are joined.
                    for (DWORD n=0;n<count;n++) {
                        const auto &p=*reinterpret_cast<const D3DSPAN *>(from+n*size);
                        std::vector<WORD> all;
                        for (DWORD k=0;k+1<p.wCount && p.wFirst+k+1<e.dwVertexCount;k++) {
                            const auto height=[&](DWORD v) { return *reinterpret_cast<const float *>(work.data()+size_t(p.wFirst+v)*32+4); };
                            if (height(k)==height(k+1)) { all.push_back(WORD(p.wFirst+k)); all.push_back(WORD(p.wFirst+k+1)); }
                        }
                        shape(D3DPT_LINELIST,2,reinterpret_cast<const BYTE *>(all.data()),4,DWORD(all.size()/2));
                    }
                    break;
                case D3DOP_MATRIXLOAD:
                    for (DWORD n=0;n<count;n++) {
                        const auto &m=*reinterpret_cast<const D3DMATRIXLOAD *>(from+n*size);
                        auto to=numbered(m.hDestMatrix), a=numbered(m.hSrcMatrix);
                        if (to && a) *to=*a;
                    }
                    break;
                case D3DOP_MATRIXMULTIPLY:
                    for (DWORD n=0;n<count;n++) {
                        const auto &m=*reinterpret_cast<const D3DMATRIXMULTIPLY *>(from+n*size);
                        auto to=numbered(m.hDestMatrix), a=numbered(m.hSrcMatrix1), c=numbered(m.hSrcMatrix2);
                        if (to && a && c) *to=product(*a,*c);
                    }
                    break;
                case D3DOP_STATETRANSFORM: case D3DOP_STATELIGHT: case D3DOP_STATERENDER:
                    for (DWORD n=0;n<count;n++) {
                        DWORD s[2];
                        memcpy(s,from+n*size,8);
                        if (i.bOpcode==D3DOP_STATERENDER) SetRenderState(D3DRENDERSTATETYPE(s[0]),s[1]);
                        else if (i.bOpcode==D3DOP_STATELIGHT) SetLightState(D3DLIGHTSTATETYPE(s[0]),s[1]);
                        else if (s[0]>=1 && s[0]<=3 && numbered(s[1])) handles[s[0]-1]=s[1];
                    }
                    break;
                case D3DOP_PROCESSVERTICES:
                    for (DWORD n=0;n<count;n++) {
                        const auto &p=*reinterpret_cast<const D3DPROCESSVERTICES *>(from+n*size);
                        const DWORD op=p.dwFlags & D3DPROCESSVERTICES_OPMASK;
                        if (op>2 || p.wStart+uint64_t(p.dwCount)>e.dwVertexCount || p.wDest+uint64_t(p.dwCount)>e.dwVertexCount) return D3DERR_EXECUTE_FAILED;
                        memcpy(work.data()+size_t(p.wDest)*32,vertices+size_t(p.wStart)*32,size_t(p.dwCount)*32);
                        Part part{p.wDest,p.dwCount,DWORD(op==D3DPROCESSVERTICES_COPY ? D3DFVF_TLVERTEX : op==D3DPROCESSVERTICES_TRANSFORM ? D3DFVF_LVERTEX : D3DFVF_VERTEX),material,
                                  op==D3DPROCESSVERTICES_TRANSFORMLIGHT,{matrix(0),matrix(1),matrix(2)}};
                        parts.push_back(part);
                        // Programs skip what lies outside, with a branch that asks for these flags.
                        if (op==D3DPROCESSVERTICES_COPY || !p.dwCount || !(how & D3DEXECUTE_CLIPPED)) continue;
                        const D3DMATRIX all=product(product(product(part.own[0],part.own[1]),part.own[2]),current->lens());
                        DWORD any=0, each=D3DSTATUS_CLIPUNIONALL;
                        for (DWORD k=0;k<p.dwCount;k++) {
                            float place[4];
                            const DWORD bits=outside(reinterpret_cast<const float *>(vertices+size_t(p.wStart+k)*32),all,place);
                            any|=bits;
                            each&=bits;
                            if (!(p.dwFlags & D3DPROCESSVERTICES_UPDATEEXTENTS) || bits) continue;
                            onScreen(place);
                            auto &r=e.dsStatus.drExtent;
                            r.x1=std::min(r.x1,LONG(place[0])); r.y1=std::min(r.y1,LONG(place[1]));
                            r.x2=std::max(r.x2,LONG(place[0])); r.y2=std::max(r.y2,LONG(place[1]));
                        }
                        status=(status|any) & ~(D3DSTATUS_CLIPINTERSECTIONALL & ~(each<<12));
                    }
                    break;
                case D3DOP_TEXTURELOAD:
                    for (DWORD n=0;n<count;n++) {
                        const auto &t=*reinterpret_cast<const D3DTEXTURELOAD *>(from+n*size);
                        auto to=static_cast<Surface *>(parent->find(Direct3D::TEXTURE,t.hDestTexture)), a=static_cast<Surface *>(parent->find(Direct3D::TEXTURE,t.hSrcTexture));
                        if (to && a) to->loadTexture(a);
                    }
                    break;
                case D3DOP_BRANCHFORWARD:
                    for (DWORD n=0;n<count;n++) {
                        const auto &j=*reinterpret_cast<const D3DBRANCH *>(from+n*size);
                        if (((status & j.dwMask)==j.dwValue)==(j.bNegate!=0)) continue;
                        if (!j.dwOffset) return hr; // To the end
                        if (j.dwOffset<4 || j.dwOffset>DWORD(end-at)) return D3DERR_EXECUTE_FAILED;
                        next=at+j.dwOffset;
                        break;
                    }
                    break;
                case D3DOP_SETSTATUS:
                    for (DWORD n=0;n<count;n++) {
                        const auto &s=*reinterpret_cast<const D3DSTATUS *>(from+n*size);
                        if (s.dwFlags & D3DSETSTATUS_STATUS) status=s.dwStatus;
                        if (s.dwFlags & D3DSETSTATUS_EXTENTS) e.dsStatus.drExtent=s.drExtent;
                    }
                    break;
                default: std::fprintf(stderr,"LegacyMetal does not know instruction %u of early Direct3D\n",i.bOpcode); return D3DERR_EXECUTE_FAILED;
            }
            at=next;
        }
        return hr;
    }
    // Runs a list without drawing and notes the triangles that cover one place of the screen.
    struct { bool on=false; float x=0, y=0; std::vector<D3DPICKRECORD> found; } picking;
    HRESULT WINAPI Pick(IDirect3DExecuteBuffer *buffer,IDirect3DViewport *viewport,DWORD how,D3DRECT *place) override { Hold turn;
        auto b=static_cast<ExecuteBuffer *>(buffer);
        if (!b || !viewport || !place) return DDERR_INVALIDPARAMS;
        const auto kept=b->data;
        const DWORD before[]={handles[0],handles[1],handles[2]};
        picking.found.clear();
        picking.x=float(place->x1)+0.5f;
        picking.y=float(place->y1)+0.5f;
        picking.on=true;
        const HRESULT hr=Execute(buffer,viewport,how);
        picking.on=false;
        for (int i=0;i<3;i++) handles[i]=before[i];
        b->data=kept;
        return hr;
    }
    HRESULT WINAPI GetPickRecords(DWORD *count,D3DPICKRECORD *out) override { Hold turn;
        if (!count) return DDERR_INVALIDPARAMS;
        const DWORD room=*count, have=DWORD(picking.found.size());
        *count=have;
        if (out) std::copy_n(picking.found.begin(),std::min(room,have),out);
        return D3D_OK;
    }
    void pick(const Part &p,const BYTE *vertices,const WORD (&v)[3],DWORD offset) {
        float at[3][4];
        const D3DMATRIX all=product(product(product(p.own[0],p.own[1]),p.own[2]),current->lens());
        for (int i=0;i<3;i++) {
            auto from=reinterpret_cast<const float *>(vertices+size_t(v[i])*32);
            if (p.fvf==D3DFVF_TLVERTEX) { memcpy(at[i],from,16); continue; }
            if (outside(from,all,at[i]) & D3DCLIP_FRONT) return; // Behind the viewer it has no place.
            onScreen(at[i]);
        }
        const auto side=[&](int a,int b,float x,float y) { return (at[b][0]-at[a][0])*(y-at[a][1])-(at[b][1]-at[a][1])*(x-at[a][0]); };
        const float whole=side(0,1,at[2][0],at[2][1]);
        if (!whole) return;
        const float c=side(0,1,picking.x,picking.y)/whole, a=side(1,2,picking.x,picking.y)/whole, b=1-a-c;
        if (a<0 || b<0 || c<0) return;
        D3DPICKRECORD r{};
        r.bOpcode=D3DOP_TRIANGLE;
        r.dwOffset=offset;
        r.dvZ=a*at[0][2]+b*at[1][2]+c*at[2][2];
        picking.found.push_back(r);
    }
};

HRESULT Viewport::place(DWORD l,DWORD t,DWORD w,DWORD h) {
    if (!device) return D3DERR_VIEWPORTHASNODEVICE;
    const auto &d=device->inner->target->desc;
    if (!w || !h || uint64_t(l)+w>uint64_t(device->inner->room.x) || uint64_t(t)+h>uint64_t(device->inner->room.y)) {
        // The device decides about views in pixels of the window.
        D3DVIEWPORT7 v={l,t,w,h,0,1};
        const HRESULT hr=device->inner->SetViewport(&v);
        if (FAILED(hr)) { std::fprintf(stderr,"LegacyMetal refused a viewport on %lux%lu\n",d.dwWidth,d.dwHeight); return hr; }
    }
    x=l; y=t; width=w; height=h;
    set=true;
    return D3D_OK;
}
HRESULT Viewport::wipe(DWORD count,D3DRECT *rects,DWORD flags,DWORD color,float z,DWORD stencil,bool kind) {
    if (!device) return D3DERR_VIEWPORTHASNODEVICE;
    if (!count || !rects) return D3D_OK; // Without a rectangle nothing is cleared, unlike later.
    auto inner=device->inner;
    if (kind && !inner->target->depth) flags&=~D3DCLEAR_ZBUFFER;
    if (!flags) return D3D_OK;
    if (set) {
        D3DVIEWPORT7 v={x,y,width,height,0,1};
        inner->SetViewport(&v);
    }
    const HRESULT hr=inner->Clear(count,rects,flags,color,z,stencil);
    Surface *picture=kind && behind && (flags & D3DCLEAR_ZBUFFER) ? parent->draw->anyVersion(behind) : nullptr;
    return SUCCEEDED(hr) && picture ? inner->copyDepth(count,rects,picture) : hr;
}
HRESULT WINAPI Viewport::TransformVertices(DWORD count,D3DTRANSFORMDATA *d,DWORD flags,DWORD *offscreen) { Hold turn;
    if (!d || d->dwSize!=sizeof *d || (flags!=D3DTRANSFORM_CLIPPED && flags!=D3DTRANSFORM_UNCLIPPED)) return DDERR_INVALIDPARAMS;
    if (!device) return D3DERR_VIEWPORTHASNODEVICE;
    const bool clipped=flags==D3DTRANSFORM_CLIPPED;
    if (clipped && !d->lpHOut) return DDERR_INVALIDPARAMS;
    const D3DMATRIX all=product(product(product(device->matrix(0),device->matrix(1)),device->matrix(2)),lens());
    Viewport *before=device->current;
    device->current=this;
    DWORD any=0, each=~0u;
    float least[2]={1e9f,1e9f}, most[2]={-1e9f,-1e9f};
    for (DWORD i=0;i<count;i++) {
        float at[4];
        const DWORD bits=device->outside(reinterpret_cast<const float *>(static_cast<const BYTE *>(d->lpIn)+size_t(i)*d->dwInSize),all,at);
        if (clipped) {
            d->lpHOut[i].dwFlags=bits;
            d->lpHOut[i].hx=at[0]; d->lpHOut[i].hy=at[1]; d->lpHOut[i].hz=at[2];
            any|=bits;
            each&=bits;
            if (bits) continue; // Such a vertex has no place on the screen.
        }
        device->onScreen(at);
        memcpy(static_cast<BYTE *>(d->lpOut)+size_t(i)*d->dwOutSize,at,16);
        for (int j=0;j<2;j++) { least[j]=std::min(least[j],at[j]); most[j]=std::max(most[j],at[j]); }
    }
    device->current=before;
    if (!clipped) each=0;
    if (count) {
        d->dwClipUnion|=any;
        d->dwClipIntersection&=each;
        if (least[0]<=most[0]) d->drExtent={{LONG(least[0])},{LONG(least[1])},{LONG(most[0])},{LONG(most[1])}};
    }
    if (offscreen) *offscreen=count ? each : 0;
    return D3D_OK;
}
HRESULT WINAPI VertexBuffer1::Optimize(IDirect3DDevice3 *device,DWORD) { Hold turn;
    return device ? inner->Optimize(static_cast<OldDevice *>(device)->inner,0) : DDERR_INVALIDPARAMS;
}
HRESULT WINAPI VertexBuffer1::ProcessVertices(DWORD op,DWORD at,DWORD count,IDirect3DVertexBuffer *from,DWORD first,IDirect3DDevice3 *device,DWORD flags) { Hold turn;
    auto s=static_cast<VertexBuffer1 *>(from);
    auto d=static_cast<OldDevice *>(device);
    if (!s || !d) return DDERR_INVALIDPARAMS;
    const HRESULT hr=d->prepare(s->inner->desc.dwFVF,0);
    return FAILED(hr) ? hr : inner->ProcessVertices(op,at,count,s->inner,first,d->inner,flags);
}

struct OldDirect3D final : IDirect3D, IDirect3D2, IDirect3D3 {
    Direct3D *const parent;
    const DWORD described; // The size of a description in this version
    OldDirect3D(Direct3D *p,DWORD size) : parent(p), described(size) {}
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return parent->QueryInterface(id,out); }
    ULONG WINAPI AddRef() override { return parent->AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return parent->Release(); }
    HRESULT WINAPI Initialize(REFIID) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI EnumDevices(LPD3DENUMDEVICESCALLBACK callback,void *context) override { Hold turn;
        if (!callback) return DDERR_INVALIDPARAMS;
        static const struct { const GUID *id; const char *text, *name; } all[]={
            {&IID_IDirect3DRGBDevice,"LegacyMetal without hardware features","RGB Emulation"},
            {&IID_IDirect3DHALDevice,"LegacyMetal on the graphics card","Direct3D HAL"}};
        for (auto &d : all) {
            GUID id=*d.id;
            D3DDEVICEDESC card, memory;
            char text[60], name[40]; // Programs may write into them
            describeOld(id,&card,&memory);
            card.dwSize=memory.dwSize=described;
            lstrcpyA(text,d.text);
            lstrcpyA(name,d.name);
            if (callback(&id,text,name,&card,&memory,context)!=D3DENUMRET_OK) break;
        }
        return D3D_OK;
    }
    HRESULT WINAPI FindDevice(D3DFINDDEVICESEARCH *s,D3DFINDDEVICERESULT *r) override { Hold turn;
        if (!s || !r || s->dwSize!=sizeof *s) return DDERR_INVALIDPARAMS;
        if ((s->dwFlags & D3DFDS_COLORMODEL) && s->dcmColorModel!=D3DCOLOR_RGB) return DDERR_NOTFOUND;
        GUID id=(s->dwFlags & D3DFDS_HARDWARE) && !s->bHardware ? IID_IDirect3DRGBDevice : IID_IDirect3DHALDevice;
        if (s->dwFlags & D3DFDS_GUID) {
            if (s->guid!=IID_IDirect3DHALDevice && s->guid!=IID_IDirect3DRGBDevice) return DDERR_NOTFOUND;
            id=s->guid;
        }
        // The two descriptions in the result have the size of the version that asks.
        const DWORD each=(r->dwSize-4-sizeof(GUID))/2;
        if (r->dwSize>sizeof *r || (each!=172 && each!=204 && each!=sizeof(D3DDEVICEDESC))) return DDERR_INVALIDPARAMS;
        D3DDEVICEDESC card, memory;
        describeOld(id,&card,&memory);
        card.dwSize=memory.dwSize=each;
        r->guid=id;
        memcpy(static_cast<void *>(&r->ddHwDesc),&card,each);
        memcpy(reinterpret_cast<BYTE *>(&r->ddHwDesc)+each,&memory,each);
        return D3D_OK;
    }
    template<class T,class I> HRESULT create(I **out,IUnknown *outer) {
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        *out=new T(parent);
        return D3D_OK;
    }
    HRESULT WINAPI CreateLight(IDirect3DLight **out,IUnknown *u) override { Hold turn; return create<Light>(out,u); }
    HRESULT WINAPI CreateMaterial(IDirect3DMaterial **out,IUnknown *u) override { Hold turn; return create<Material>(out,u); }
    HRESULT WINAPI CreateMaterial(IDirect3DMaterial2 **out,IUnknown *u) override { Hold turn; return create<Material>(out,u); }
    HRESULT WINAPI CreateMaterial(IDirect3DMaterial3 **out,IUnknown *u) override { Hold turn; return create<Material>(out,u); }
    HRESULT WINAPI CreateViewport(IDirect3DViewport **out,IUnknown *u) override { Hold turn; return create<Viewport>(out,u); }
    HRESULT WINAPI CreateViewport(IDirect3DViewport2 **out,IUnknown *u) override { Hold turn; return create<Viewport>(out,u); }
    HRESULT WINAPI CreateViewport(IDirect3DViewport3 **out,IUnknown *u) override { Hold turn; return create<Viewport>(out,u); }
    static bool known(REFGUID id) {
        for (auto k : {&IID_IDirect3DHALDevice,&IID_IDirect3DRGBDevice,&IID_IDirect3DMMXDevice,&IID_IDirect3DRampDevice,&IID_IDirect3DRefDevice}) if (id==*k) return true;
        return false;
    }
    template<class I> HRESULT device(REFGUID id,Surface *target,I **out) {
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (!known(id)) return DDERR_INVALIDPARAMS;
        if (!target) return DDERR_INVALIDPARAMS;
        Device7 *inner=nullptr;
        const HRESULT hr=parent->make(id==IID_IDirect3DHALDevice ? IID_IDirect3DHALDevice : IID_IDirect3DRGBDevice,target,&inner);
        if (FAILED(hr)) return hr;
        *out=new OldDevice(inner,id==IID_IDirect3DHALDevice ? IID_IDirect3DHALDevice : IID_IDirect3DRGBDevice,!std::is_same_v<I,IDirect3DDevice3>);
        return D3D_OK;
    }
    HRESULT WINAPI CreateDevice(REFCLSID id,IDirectDrawSurface *s,IDirect3DDevice2 **out) override { Hold turn; return device(id,parent->draw->anyVersion(s),out); }
    HRESULT WINAPI CreateDevice(REFCLSID id,IDirectDrawSurface4 *s,IDirect3DDevice3 **out,IUnknown *u) override { Hold turn;
        return u ? CLASS_E_NOAGGREGATION : device(id,parent->draw->anyVersion(s),out);
    }
    HRESULT WINAPI CreateVertexBuffer(D3DVERTEXBUFFERDESC *d,IDirect3DVertexBuffer **out,DWORD flags,IUnknown *u) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (u) return CLASS_E_NOAGGREGATION;
        IDirect3DVertexBuffer7 *made=nullptr;
        const HRESULT hr=parent->CreateVertexBuffer(d,&made,flags & ~DWORD(D3DDP_DONOTCLIP));
        if (SUCCEEDED(hr)) *out=new VertexBuffer1(static_cast<VertexBuffer7 *>(made));
        return hr;
    }
    HRESULT WINAPI EnumZBufferFormats(REFCLSID id,LPD3DENUMPIXELFORMATSCALLBACK callback,void *context) override { Hold turn;
        return known(id) ? parent->EnumZBufferFormats(IID_IDirect3DHALDevice,callback,context) : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI EvictManagedTextures() override { return D3D_OK; }
};
void *Draw::oldDirect3D(REFIID id) {
    direct3D();
    const int version=id==IID_IDirect3D ? 0 : id==IID_IDirect3D2 ? 1 : 2;
    static constexpr DWORD sizes[]={172,204,sizeof(D3DDEVICEDESC)};
    auto &o=early->old[version];
    if (!o) o=new OldDirect3D(early,sizes[version]);
    return id==IID_IDirect3D ? static_cast<void *>(static_cast<IDirect3D *>(o)) : id==IID_IDirect3D2 ? static_cast<void *>(static_cast<IDirect3D2 *>(o)) :
        static_cast<void *>(static_cast<IDirect3D3 *>(o));
}
void Direct3D::dropOld() { for (auto o : old) delete o; }
template<class I> HRESULT OldDevice::parentAs(I **out) {
    if (!out) return DDERR_INVALIDPARAMS;
    const int version=std::is_same_v<I,IDirect3D> ? 0 : std::is_same_v<I,IDirect3D2> ? 1 : 2;
    const IID *ids[]={&IID_IDirect3D,&IID_IDirect3D2,&IID_IDirect3D3};
    *out=static_cast<I *>(parent->draw->oldDirect3D(*ids[version]));
    (*out)->AddRef();
    return D3D_OK;
}

// Surfaces as textures and as the first kind of device
HRESULT Surface::oldInterface(REFIID id,void **out) {
    const bool first=id==IID_IDirect3DTexture;
    if (first || id==IID_IDirect3DTexture2) {
        if (!(desc.ddsCaps.dwCaps & DDSCAPS_TEXTURE)) return E_NOINTERFACE;
        *out=first ? static_cast<void *>(&texture1) : static_cast<void *>(&texture2);
        AddRef();
        return S_OK;
    }
    if (!OldDirect3D::known(id)) return E_NOINTERFACE;
    draw->oldDirect3D(IID_IDirect3D);
    IDirect3DDevice *made=nullptr;
    const HRESULT hr=draw->early->old[0]->device(id,this,&made);
    *out=made;
    return hr;
}
HRESULT Surface::nameTexture(DWORD *out) {
    if (!out) return DDERR_INVALIDPARAMS;
    draw->direct3D();
    if (!handle) handle=draw->early->name(Direct3D::TEXTURE,this);
    *out=handle;
    return D3D_OK;
}
// Copies a texture with its levels, colors and key.
HRESULT Surface::loadTexture(Surface *from) {
    if (from==this) return D3D_OK;
    for (auto to=this;to && from;to=to->smaller,from=from->smaller) {
        if (to->desc.dwWidth!=from->desc.dwWidth || to->desc.dwHeight!=from->desc.dwHeight || to->pixels->frame->format!=from->pixels->frame->format || to->pixels->special!=from->pixels->special)
            return D3DERR_TEXTURE_LOAD_FAILED;
        if (to->indexed() && from->palette) {
            PALETTEENTRY colors[256];
            from->palette->GetEntries(0,0,256,colors);
            if (to->palette) { if (to->palette!=from->palette) to->palette->SetEntries(0,0,256,colors); }
            else to->SetPalette(from->palette);
        }
        if (from->hasKey()) to->SetColorKey(DDCKEY_SRCBLT,&from->desc.ddckCKSrcBlt);
        const HRESULT hr=to->Blt(nullptr,from,nullptr,DDBLT_WAIT,nullptr);
        if (FAILED(hr)) return hr;
        to->desc.ddsCaps.dwCaps&=~DDSCAPS_ALLOCONLOAD;
    }
    return D3D_OK;
}
