// Direct3D 8 on the project's own Direct3D core, which is linked into this DLL. No other d3d DLL is loaded.
// An object here stands for one of the core as long as the program holds it. The core keeps all real state.
#include <windows.h>
#include <d3d8.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <new>
#include <vector>
#undef __CRT_UUID_DECL
#define __CRT_UUID_DECL(...)
#undef D3D_SDK_VERSION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
namespace nine {
#include <d3d9.h>
}
#pragma GCC diagnostic pop
extern bool linePatterns; // Of the core
// The core has classes of the same names. These here stay in this file.
namespace {
enum { NEVER_READ=D3DUSAGE_RENDERTARGET|D3DUSAGE_DEPTHSTENCIL };

static void missing(const char *name) {
    static std::vector<const char *> seen;
    if (std::find(seen.begin(),seen.end(),name)!=seen.end()) return;
    seen.push_back(name);
    std::fprintf(stderr,"LegacyMetal unsupported %s\n",name);
}
struct Gate { CRITICAL_SECTION section; Gate() { InitializeCriticalSection(&section); } };
static Gate gate;
struct Hold {
    Hold() { EnterCriticalSection(&gate.section); }
    ~Hold() { LeaveCriticalSection(&gate.section); }
    Hold(const Hold &)=delete;
};

struct Device;
static std::map<void *,void *> standing; // Objects of the core and what stands for them here
static void leave(Device *);
static void enter(Device *);

// What all objects of a device share. References are counted by the core, and here only to know when nobody is left.
template<class Derived,class Base,class Real> struct Stand : Base {
    Device *const device;
    Real *const real;
    LONG mine=0;
    Stand(Device *d,Real *r) : device(d), real(r) {}
    virtual ~Stand() {}
    ULONG WINAPI AddRef() override { Hold hold; mine++; return real->AddRef(); }
    ULONG WINAPI Release() override {
        Hold hold;
        Device *d=device;
        const bool last=!--mine;
        if (last) standing.erase(real);
        enter(d);
        const ULONG left=real->Release();
        if (last) delete static_cast<Derived *>(this);
        leave(d);
        return left;
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && !Derived::is(wanted)) return E_NOINTERFACE;
        AddRef();
        *out=static_cast<Base *>(this);
        return S_OK;
    }
    HRESULT WINAPI GetDevice(IDirect3DDevice8 **out) override;
    HRESULT WINAPI SetPrivateData(REFGUID id,const void *data,DWORD size,DWORD flags) override { return real->SetPrivateData(id,data,size,flags); }
    HRESULT WINAPI GetPrivateData(REFGUID id,void *data,DWORD *size) override { return real->GetPrivateData(id,data,size); }
    HRESULT WINAPI FreePrivateData(REFGUID id) override { return real->FreePrivateData(id); }
};
// Takes over the reference that came with the object of the core.
template<class Kind,class Real> static Kind *stand(Device *device,Real *real) {
    if (!real) return nullptr;
    Hold hold;
    void *&slot=standing[real];
    if (!slot) slot=new Kind(device,real);
    auto made=static_cast<Kind *>(slot);
    made->mine++;
    return made;
}
template<class Kind,class Real,class Out> static HRESULT give(Device *device,HRESULT hr,Real *real,Out **out) {
    *out=SUCCEEDED(hr) ? stand<Kind>(device,real) : nullptr;
    return hr;
}

static UINT bytesOf(D3DFORMAT format,UINT w,UINT h) {
    const DWORD f=format;
    if (f==D3DFMT_DXT1) return std::max(1u,(w+3)/4)*std::max(1u,(h+3)/4)*8;
    if (f==D3DFMT_DXT2 || f==D3DFMT_DXT3 || f==D3DFMT_DXT4 || f==D3DFMT_DXT5) return std::max(1u,(w+3)/4)*std::max(1u,(h+3)/4)*16;
    UINT size=4;
    switch (f) {
        case D3DFMT_R8G8B8: size=3; break;
        case D3DFMT_R5G6B5: case D3DFMT_X1R5G5B5: case D3DFMT_A1R5G5B5: case D3DFMT_A4R4G4B4: case D3DFMT_X4R4G4B4: case D3DFMT_A8R3G3B2:
        case D3DFMT_A8P8: case D3DFMT_A8L8: case D3DFMT_V8U8: case D3DFMT_L6V5U5: case D3DFMT_D16: case D3DFMT_D16_LOCKABLE: case D3DFMT_D15S1:
        case D3DFMT_UYVY: case D3DFMT_YUY2: size=2; break;
        case D3DFMT_R3G3B2: case D3DFMT_A8: case D3DFMT_P8: case D3DFMT_L8: case D3DFMT_A4L4: size=1; break;
    }
    return ((w*size+3)&~3u)*h;
}
static bool blocks(D3DFORMAT f) { return f==D3DFMT_DXT1 || f==D3DFMT_DXT2 || f==D3DFMT_DXT3 || f==D3DFMT_DXT4 || f==D3DFMT_DXT5; }
static void describe(const nine::D3DSURFACE_DESC &d,D3DSURFACE_DESC *out) {
    out->Format=D3DFORMAT(d.Format); out->Type=D3DRESOURCETYPE(d.Type); out->Usage=d.Usage; out->Pool=D3DPOOL(d.Pool);
    out->MultiSampleType=D3DMULTISAMPLE_TYPE(d.MultiSampleType); out->Width=d.Width; out->Height=d.Height;
    out->Size=bytesOf(out->Format,d.Width,d.Height);
}
static void describe(const nine::D3DVOLUME_DESC &d,D3DVOLUME_DESC *out) {
    out->Format=D3DFORMAT(d.Format); out->Type=D3DRESOURCETYPE(d.Type); out->Usage=d.Usage; out->Pool=D3DPOOL(d.Pool);
    out->Width=d.Width; out->Height=d.Height; out->Depth=d.Depth;
    out->Size=bytesOf(out->Format,d.Width,d.Height)*d.Depth;
}
// Fills a description of this version from one of the core.
template<class Theirs,class Real,class Ours> static HRESULT described(HRESULT hr,const Real &d,Ours *out) {
    if (SUCCEEDED(hr)) describe(static_cast<const Theirs &>(d),out);
    return hr;
}
static nine::D3DLOCKED_RECT *lock(D3DLOCKED_RECT *l) { return reinterpret_cast<nine::D3DLOCKED_RECT *>(l); }
static nine::D3DLOCKED_BOX *lock(D3DLOCKED_BOX *l) { return reinterpret_cast<nine::D3DLOCKED_BOX *>(l); }
static const nine::D3DBOX *box(const D3DBOX *b) { return reinterpret_cast<const nine::D3DBOX *>(b); }

struct Surface : Stand<Surface,IDirect3DSurface8,nine::IDirect3DSurface9> {
    using Stand::Stand;
    static bool is(REFIID i) { return i==IID_IDirect3DSurface8; }
    HRESULT WINAPI GetContainer(REFIID wanted,void **out) override;
    HRESULT WINAPI GetDesc(D3DSURFACE_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::D3DSURFACE_DESC d;
        return described<nine::D3DSURFACE_DESC>(real->GetDesc(&d),d,out);
    }
    HRESULT WINAPI LockRect(D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override { return real->LockRect(lock(out),rect,flags); }
    HRESULT WINAPI UnlockRect() override { return real->UnlockRect(); }
};
struct Volume : Stand<Volume,IDirect3DVolume8,nine::IDirect3DVolume9> {
    using Stand::Stand;
    static bool is(REFIID i) { return i==IID_IDirect3DVolume8; }
    HRESULT WINAPI GetContainer(REFIID wanted,void **out) override;
    HRESULT WINAPI GetDesc(D3DVOLUME_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::D3DVOLUME_DESC d;
        return described<nine::D3DVOLUME_DESC>(real->GetDesc(&d),d,out);
    }
    HRESULT WINAPI LockBox(D3DLOCKED_BOX *out,const D3DBOX *b,DWORD flags) override { return real->LockBox(lock(out),box(b),flags); }
    HRESULT WINAPI UnlockBox() override { return real->UnlockBox(); }
};
template<class Derived,class Base,class Real,D3DRESOURCETYPE type> struct Resource : Stand<Derived,Base,Real> {
    using Stand<Derived,Base,Real>::Stand;
    DWORD WINAPI SetPriority(DWORD p) override { return this->real->SetPriority(p); }
    DWORD WINAPI GetPriority() override { return this->real->GetPriority(); }
    void WINAPI PreLoad() override { this->real->PreLoad(); }
    D3DRESOURCETYPE WINAPI GetType() override { return type; }
};
template<class Derived,class Base,class Real,D3DRESOURCETYPE type> struct Sampled : Resource<Derived,Base,Real,type> {
    using Resource<Derived,Base,Real,type>::Resource;
    DWORD WINAPI SetLOD(DWORD l) override { return this->real->SetLOD(l); }
    DWORD WINAPI GetLOD() override { return this->real->GetLOD(); }
    DWORD WINAPI GetLevelCount() override { return this->real->GetLevelCount(); }
};
struct Texture : Sampled<Texture,IDirect3DTexture8,nine::IDirect3DTexture9,D3DRTYPE_TEXTURE> {
    using Sampled::Sampled;
    static bool is(REFIID i) { return i==IID_IDirect3DTexture8 || i==IID_IDirect3DBaseTexture8 || i==IID_IDirect3DResource8; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DSURFACE_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::D3DSURFACE_DESC d;
        return described<nine::D3DSURFACE_DESC>(real->GetLevelDesc(level,&d),d,out);
    }
    HRESULT WINAPI GetSurfaceLevel(UINT level,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetSurfaceLevel(level,&s);
        return give<Surface>(device,hr,s,out);
    }
    HRESULT WINAPI LockRect(UINT level,D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override { return real->LockRect(level,lock(out),rect,flags); }
    HRESULT WINAPI UnlockRect(UINT level) override { return real->UnlockRect(level); }
    HRESULT WINAPI AddDirtyRect(const RECT *rect) override { return real->AddDirtyRect(rect); }
};
struct CubeTexture : Sampled<CubeTexture,IDirect3DCubeTexture8,nine::IDirect3DCubeTexture9,D3DRTYPE_CUBETEXTURE> {
    using Sampled::Sampled;
    static bool is(REFIID i) { return i==IID_IDirect3DCubeTexture8 || i==IID_IDirect3DBaseTexture8 || i==IID_IDirect3DResource8; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DSURFACE_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::D3DSURFACE_DESC d;
        return described<nine::D3DSURFACE_DESC>(real->GetLevelDesc(level,&d),d,out);
    }
    HRESULT WINAPI GetCubeMapSurface(D3DCUBEMAP_FACES face,UINT level,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetCubeMapSurface(nine::D3DCUBEMAP_FACES(face),level,&s);
        return give<Surface>(device,hr,s,out);
    }
    HRESULT WINAPI LockRect(D3DCUBEMAP_FACES face,UINT level,D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override {
        return real->LockRect(nine::D3DCUBEMAP_FACES(face),level,lock(out),rect,flags);
    }
    HRESULT WINAPI UnlockRect(D3DCUBEMAP_FACES face,UINT level) override { return real->UnlockRect(nine::D3DCUBEMAP_FACES(face),level); }
    HRESULT WINAPI AddDirtyRect(D3DCUBEMAP_FACES face,const RECT *rect) override { return real->AddDirtyRect(nine::D3DCUBEMAP_FACES(face),rect); }
};
struct VolumeTexture : Sampled<VolumeTexture,IDirect3DVolumeTexture8,nine::IDirect3DVolumeTexture9,D3DRTYPE_VOLUMETEXTURE> {
    using Sampled::Sampled;
    static bool is(REFIID i) { return i==IID_IDirect3DVolumeTexture8 || i==IID_IDirect3DBaseTexture8 || i==IID_IDirect3DResource8; }
    HRESULT WINAPI GetLevelDesc(UINT level,D3DVOLUME_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::D3DVOLUME_DESC d;
        return described<nine::D3DVOLUME_DESC>(real->GetLevelDesc(level,&d),d,out);
    }
    HRESULT WINAPI GetVolumeLevel(UINT level,IDirect3DVolume8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DVolume9 *v=nullptr;
        const HRESULT hr=real->GetVolumeLevel(level,&v);
        return give<Volume>(device,hr,v,out);
    }
    HRESULT WINAPI LockBox(UINT level,D3DLOCKED_BOX *out,const D3DBOX *b,DWORD flags) override { return real->LockBox(level,lock(out),box(b),flags); }
    HRESULT WINAPI UnlockBox(UINT level) override { return real->UnlockBox(level); }
    HRESULT WINAPI AddDirtyBox(const D3DBOX *b) override { return real->AddDirtyBox(box(b)); }
};
struct VertexBuffer : Resource<VertexBuffer,IDirect3DVertexBuffer8,nine::IDirect3DVertexBuffer9,D3DRTYPE_VERTEXBUFFER> {
    using Resource::Resource;
    static bool is(REFIID i) { return i==IID_IDirect3DVertexBuffer8 || i==IID_IDirect3DResource8; }
    HRESULT WINAPI Lock(UINT from,UINT size,BYTE **out,DWORD flags) override { return real->Lock(from,size,reinterpret_cast<void **>(out),flags); }
    HRESULT WINAPI Unlock() override { return real->Unlock(); }
    HRESULT WINAPI GetDesc(D3DVERTEXBUFFER_DESC *out) override { return real->GetDesc(reinterpret_cast<nine::D3DVERTEXBUFFER_DESC *>(out)); }
};
struct IndexBuffer : Resource<IndexBuffer,IDirect3DIndexBuffer8,nine::IDirect3DIndexBuffer9,D3DRTYPE_INDEXBUFFER> {
    using Resource::Resource;
    static bool is(REFIID i) { return i==IID_IDirect3DIndexBuffer8 || i==IID_IDirect3DResource8; }
    HRESULT WINAPI Lock(UINT from,UINT size,BYTE **out,DWORD flags) override { return real->Lock(from,size,reinterpret_cast<void **>(out),flags); }
    HRESULT WINAPI Unlock() override { return real->Unlock(); }
    HRESULT WINAPI GetDesc(D3DINDEXBUFFER_DESC *out) override { return real->GetDesc(reinterpret_cast<nine::D3DINDEXBUFFER_DESC *>(out)); }
};
static nine::IDirect3DSurface9 *core(IDirect3DSurface8 *s) { return s ? static_cast<Surface *>(s)->real : nullptr; }
static nine::IDirect3DVertexBuffer9 *core(IDirect3DVertexBuffer8 *b) { return b ? static_cast<VertexBuffer *>(b)->real : nullptr; }
static nine::IDirect3DIndexBuffer9 *core(IDirect3DIndexBuffer8 *b) { return b ? static_cast<IndexBuffer *>(b)->real : nullptr; }
static nine::IDirect3DBaseTexture9 *core(IDirect3DBaseTexture8 *t) {
    if (!t) return nullptr;
    switch (t->GetType()) {
        case D3DRTYPE_TEXTURE: return static_cast<Texture *>(static_cast<IDirect3DTexture8 *>(t))->real;
        case D3DRTYPE_CUBETEXTURE: return static_cast<CubeTexture *>(static_cast<IDirect3DCubeTexture8 *>(t))->real;
        default: return static_cast<VolumeTexture *>(static_cast<IDirect3DVolumeTexture8 *>(t))->real;
    }
}
static IDirect3DBaseTexture8 *standTexture(Device *device,nine::IDirect3DBaseTexture9 *t) {
    if (!t) return nullptr;
    switch (t->GetType()) {
        case nine::D3DRTYPE_TEXTURE: return stand<Texture>(device,static_cast<nine::IDirect3DTexture9 *>(t));
        case nine::D3DRTYPE_CUBETEXTURE: return stand<CubeTexture>(device,static_cast<nine::IDirect3DCubeTexture9 *>(t));
        default: return stand<VolumeTexture>(device,static_cast<nine::IDirect3DVolumeTexture9 *>(t));
    }
}

// The capabilities of a card of that time. The first part of both structures is the same.
static void capabilities(const nine::D3DCAPS9 &c,D3DCAPS8 *out) {
    static_assert(offsetof(nine::D3DCAPS9,DevCaps2)==sizeof(D3DCAPS8));
    memcpy(out,&c,sizeof *out);
    out->Caps2=(out->Caps2&~0x40000000u)|D3DCAPS2_CANRENDERWINDOWED; // Without automatic mip levels
    out->CursorCaps|=D3DCURSORCAPS_LOWRES;
    out->Caps3&=0x20;
    out->PrimitiveMiscCaps=(out->PrimitiveMiscCaps&0xfff)|D3DPMISCCAPS_LINEPATTERNREP;
    out->RasterCaps=(out->RasterCaps&0x00ffffff)|D3DPRASTERCAPS_ZBIAS|D3DPRASTERCAPS_PAT;
    out->SrcBlendCaps&=0x1fff;
    out->DestBlendCaps&=0x1fff;
    out->StencilCaps&=0xff;
    out->LineCaps&=0x1f;
    out->VertexProcessingCaps&=0xff;
    out->VertexShaderVersion=D3DVS_VERSION(1,1);
    out->PixelShaderVersion=D3DPS_VERSION(1,4);
}

struct Direct3D : IDirect3D8 {
    nine::IDirect3D9 *const real;
    LONG refs=1;
    explicit Direct3D(nine::IDirect3D9 *r) : real(r) {}
    virtual ~Direct3D() { real->Release(); }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3D8) return E_NOINTERFACE;
        AddRef();
        *out=this;
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override { const ULONG n=InterlockedDecrement(&refs); if (!n) delete this; return n; }
    HRESULT WINAPI RegisterSoftwareDevice(void *) override { missing("RegisterSoftwareDevice"); return D3DERR_INVALIDCALL; }
    UINT WINAPI GetAdapterCount() override { return real->GetAdapterCount(); }
    HRESULT WINAPI GetAdapterIdentifier(UINT adapter,DWORD,D3DADAPTER_IDENTIFIER8 *out) override {
        nine::D3DADAPTER_IDENTIFIER9 id;
        if (!out) return D3DERR_INVALIDCALL;
        const HRESULT hr=real->GetAdapterIdentifier(adapter,0,&id);
        if (FAILED(hr)) return hr;
        *out={};
        memcpy(out->Driver,id.Driver,sizeof out->Driver);
        memcpy(out->Description,id.Description,sizeof out->Description);
        memcpy(&out->DriverVersion,&id.DriverVersion,sizeof out->DriverVersion);
        out->VendorId=id.VendorId; out->DeviceId=id.DeviceId; out->SubSysId=id.SubSysId; out->Revision=id.Revision;
        out->DeviceIdentifier=id.DeviceIdentifier;
        out->DeviceIdentifier.Data4[1]=0x38;
        out->WHQLLevel=id.WHQLLevel;
        return D3D_OK;
    }
    // This version lists the modes of all display formats together.
    static constexpr nine::D3DFORMAT shown[]={nine::D3DFMT_X8R8G8B8,nine::D3DFMT_R5G6B5};
    UINT WINAPI GetAdapterModeCount(UINT adapter) override {
        UINT n=0;
        for (auto f : shown) n+=real->GetAdapterModeCount(adapter,f);
        return n;
    }
    HRESULT WINAPI EnumAdapterModes(UINT adapter,UINT mode,D3DDISPLAYMODE *out) override {
        for (auto f : shown) {
            const UINT n=real->GetAdapterModeCount(adapter,f);
            if (mode<n) return real->EnumAdapterModes(adapter,f,mode,reinterpret_cast<nine::D3DDISPLAYMODE *>(out));
            mode-=n;
        }
        return D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI GetAdapterDisplayMode(UINT adapter,D3DDISPLAYMODE *out) override { return real->GetAdapterDisplayMode(adapter,reinterpret_cast<nine::D3DDISPLAYMODE *>(out)); }
    HRESULT WINAPI CheckDeviceType(UINT a,D3DDEVTYPE t,D3DFORMAT d,D3DFORMAT b,BOOL windowed) override {
        return real->CheckDeviceType(a,nine::D3DDEVTYPE(t),nine::D3DFORMAT(d),nine::D3DFORMAT(b),windowed);
    }
    HRESULT WINAPI CheckDeviceFormat(UINT a,D3DDEVTYPE t,D3DFORMAT d,DWORD usage,D3DRESOURCETYPE kind,D3DFORMAT f) override {
        // Pictures in memory can have more formats than those of the card.
        if (kind==D3DRTYPE_SURFACE && !usage && (f==D3DFMT_R8G8B8 || f==D3DFMT_R3G3B2 || f==D3DFMT_A4L4 || f==D3DFMT_UYVY || f==D3DFMT_YUY2))
            f=D3DFMT_X8R8G8B8;
        return real->CheckDeviceFormat(a,nine::D3DDEVTYPE(t),nine::D3DFORMAT(d),usage&(D3DUSAGE_DYNAMIC|NEVER_READ),nine::D3DRESOURCETYPE(kind),nine::D3DFORMAT(f));
    }
    HRESULT WINAPI CheckDeviceMultiSampleType(UINT a,D3DDEVTYPE t,D3DFORMAT f,BOOL windowed,D3DMULTISAMPLE_TYPE samples) override {
        return real->CheckDeviceMultiSampleType(a,nine::D3DDEVTYPE(t),nine::D3DFORMAT(f),windowed,nine::D3DMULTISAMPLE_TYPE(samples),nullptr);
    }
    HRESULT WINAPI CheckDepthStencilMatch(UINT a,D3DDEVTYPE t,D3DFORMAT d,D3DFORMAT target,D3DFORMAT depth) override {
        return real->CheckDepthStencilMatch(a,nine::D3DDEVTYPE(t),nine::D3DFORMAT(d),nine::D3DFORMAT(target),nine::D3DFORMAT(depth));
    }
    HRESULT WINAPI GetDeviceCaps(UINT a,D3DDEVTYPE t,D3DCAPS8 *out) override {
        nine::D3DCAPS9 c;
        if (!out) return D3DERR_INVALIDCALL;
        const HRESULT hr=real->GetDeviceCaps(a,nine::D3DDEVTYPE(t),&c);
        if (SUCCEEDED(hr)) capabilities(c,out);
        return hr;
    }
    HMONITOR WINAPI GetAdapterMonitor(UINT adapter) override { return real->GetAdapterMonitor(adapter); }
    HRESULT WINAPI CreateDevice(UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS *,IDirect3DDevice8 **) override;
};

static nine::D3DPRESENT_PARAMETERS convert(const D3DPRESENT_PARAMETERS &p) {
    nine::D3DPRESENT_PARAMETERS n{};
    n.BackBufferWidth=p.BackBufferWidth; n.BackBufferHeight=p.BackBufferHeight; n.BackBufferFormat=nine::D3DFORMAT(p.BackBufferFormat);
    n.BackBufferCount=p.BackBufferCount; n.MultiSampleType=nine::D3DMULTISAMPLE_TYPE(p.MultiSampleType);
    n.SwapEffect=p.SwapEffect==D3DSWAPEFFECT_COPY_VSYNC ? nine::D3DSWAPEFFECT_COPY : nine::D3DSWAPEFFECT(p.SwapEffect);
    n.hDeviceWindow=p.hDeviceWindow; n.Windowed=p.Windowed; n.EnableAutoDepthStencil=p.EnableAutoDepthStencil;
    n.AutoDepthStencilFormat=nine::D3DFORMAT(p.AutoDepthStencilFormat); n.Flags=p.Flags&1; n.FullScreen_RefreshRateInHz=p.FullScreen_RefreshRateInHz;
    // In a window only one way of presenting waits for the display.
    n.PresentationInterval=p.Windowed ? (p.SwapEffect==D3DSWAPEFFECT_COPY_VSYNC ? 1 : 0x80000000) : p.FullScreen_PresentationInterval;
    return n;
}
static void settle(const nine::D3DPRESENT_PARAMETERS &n,D3DPRESENT_PARAMETERS *p) {
    p->BackBufferWidth=n.BackBufferWidth; p->BackBufferHeight=n.BackBufferHeight; p->BackBufferCount=n.BackBufferCount;
    p->BackBufferFormat=D3DFORMAT(n.BackBufferFormat);
}
static bool usable(const D3DPRESENT_PARAMETERS *p) {
    // The interval belongs to full screens, and locks of the back buffer forbid several samples.
    return p && p->SwapEffect>=D3DSWAPEFFECT_DISCARD && p->SwapEffect<=D3DSWAPEFFECT_COPY_VSYNC && !(p->Windowed && p->FullScreen_PresentationInterval) &&
           p->BackBufferFormat!=D3DFMT_UNKNOWN;
}

struct SwapChain : IDirect3DSwapChain8 {
    Device *const device;
    nine::IDirect3DSwapChain9 *const real;
    LONG mine=0;
    SwapChain(Device *d,nine::IDirect3DSwapChain9 *r) : device(d), real(r) {}
    virtual ~SwapChain() {}
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DSwapChain8) return E_NOINTERFACE;
        AddRef();
        *out=this;
        return S_OK;
    }
    ULONG WINAPI AddRef() override { Hold hold; mine++; return real->AddRef(); }
    ULONG WINAPI Release() override {
        Hold hold;
        Device *d=device;
        const bool last=!--mine;
        if (last) standing.erase(real);
        enter(d);
        const ULONG left=real->Release();
        if (last) delete this;
        leave(d);
        return left;
    }
    HRESULT WINAPI Present(const RECT *from,const RECT *to,HWND window,const RGNDATA *dirty) override { return real->Present(from,to,window,dirty,0); }
    HRESULT WINAPI GetBackBuffer(UINT n,D3DBACKBUFFER_TYPE,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetBackBuffer(n,nine::D3DBACKBUFFER_TYPE_MONO,&s);
        return give<Surface>(device,hr,s,out);
    }
};

// A layout of vertices, with a shader or for the fixed pipeline, and what it was made from.
struct VertexProgram {
    std::vector<DWORD> layout, code;
    std::vector<std::pair<DWORD,std::vector<float>>> constants; // Set whenever the shader is chosen
    nine::IDirect3DVertexDeclaration9 *declaration=nullptr;
    nine::IDirect3DVertexShader9 *shader=nullptr;
};
struct PixelProgram { std::vector<DWORD> code; nine::IDirect3DPixelShader9 *shader=nullptr; };
struct Meaning { BYTE usage, index; };
// Registers have fixed meanings for the fixed pipeline. Shaders get the same ones, which is enough to tell them apart.
static constexpr Meaning meanings[]={{0,0},{1,0},{2,0},{3,0},{4,0},{10,0},{10,1},{5,0},{5,1},{5,2},{5,3},{5,4},{5,5},{5,6},{5,7},{0,1},{3,1}};

// The length of a shader in words with its end, or zero.
static size_t lengthOf(const DWORD *code) {
    for (size_t at=1;at<1<<16;at++) {
        const DWORD t=code[at];
        if (t==0xffff) return at+1;
        if ((t&0xffff)==0xfffe) at+=t>>16&0x7fff;
        else if (!(t>>31) && (t&0xffff)==0x51) at+=5; // The four numbers of a constant may look like instructions
    }
    return 0;
}
static bool readLayout(const DWORD *tokens,VertexProgram &p,std::vector<nine::D3DVERTEXELEMENT9> &elements,DWORD &registers) {
    static const BYTE sizes[]={4,8,12,16,4,4,4,8};
    struct { WORD stream, offset; } places[std::size(meanings)]={};
    std::vector<DWORD> made; // What a curved surface makes itself
    WORD stream=0, offset=0;
    registers=0;
    for (size_t at=0;at<4096;at++) {
        const DWORD t=tokens[at];
        p.layout.push_back(t);
        if (t==0xffffffff) {
            for (DWORD m : made) {
                const DWORD in=m>>20&15, reg=m&31;
                if (reg>=std::size(meanings)) return false;
                if (m&1u<<28) elements.push_back({0,0,nine::D3DDECLTYPE_FLOAT2,nine::D3DDECLMETHOD_UV,meanings[reg].usage,meanings[reg].index});
                else elements.push_back({places[in].stream,places[in].offset,nine::D3DDECLTYPE_FLOAT3,nine::D3DDECLMETHOD_CROSSUV,meanings[reg].usage,meanings[reg].index});
                registers|=1u<<reg;
            }
            elements.push_back({0xff,0,17,0,0,0});
            return true;
        }
        switch (t>>29) {
            case D3DVSD_TOKEN_NOP: break;
            case D3DVSD_TOKEN_STREAM:
                if (t&1u<<28) break; // What follows is made
                stream=t&15;
                offset=0;
                break;
            case D3DVSD_TOKEN_STREAMDATA: {
                if (t&1u<<28) { offset+=(t>>16&15)*4; break; }
                const DWORD type=t>>16&15, reg=t&31;
                if (type>=std::size(sizes) || reg>=std::size(meanings)) return false;
                places[reg]={stream,offset};
                elements.push_back({stream,offset,BYTE(type),0,meanings[reg].usage,meanings[reg].index});
                offset+=sizes[type];
                registers|=1u<<reg;
                break;
            }
            case D3DVSD_TOKEN_TESSELLATOR: made.push_back(t); break;
            case D3DVSD_TOKEN_CONSTMEM: {
                const DWORD count=t>>25&15, first=t&127;
                std::vector<float> values(count*4);
                memcpy(values.data(),tokens+at+1,count*16);
                p.constants.push_back({first,std::move(values)});
                p.layout.insert(p.layout.end(),tokens+at+1,tokens+at+1+count*4);
                at+=count*4;
                break;
            }
            case D3DVSD_TOKEN_EXT: {
                const DWORD count=t>>24&31;
                p.layout.insert(p.layout.end(),tokens+at+1,tokens+at+1+count);
                at+=count;
                break;
            }
            default: return false;
        }
    }
    return false;
}
static HRESULT handOut(const std::vector<DWORD> &from,void *out,DWORD *size) {
    if (!size) return D3DERR_INVALIDCALL;
    const DWORD needed=DWORD(from.size()*4);
    if (!out) { *size=needed; return D3D_OK; }
    if (*size<needed) { *size=needed; return D3DERR_MOREDATA; }
    memcpy(out,from.data(),needed);
    return D3D_OK;
}

// Copies parts between two surfaces that can be locked.
static HRESULT copyMemory(nine::IDirect3DSurface9 *from,const RECT *rects,UINT count,nine::IDirect3DSurface9 *to,const POINT *points,D3DFORMAT f) {
    nine::D3DLOCKED_RECT a, b;
    HRESULT hr=from->LockRect(&a,nullptr,D3DLOCK_READONLY);
    if (FAILED(hr)) return hr;
    hr=to->LockRect(&b,nullptr,0);
    if (SUCCEEDED(hr)) {
        const LONG n=blocks(f) ? 4 : 1, size=blocks(f) ? LONG(bytesOf(f,4,4)) : LONG(bytesOf(f,4,1)/4);
        for (UINT i=0;i<count;i++) {
            const RECT &r=rects[i];
            const LONG x=points ? points[i].x : r.left, y=points ? points[i].y : r.top;
            for (LONG row=0;row<(r.bottom-r.top+n-1)/n;row++)
                memcpy(static_cast<BYTE *>(b.pBits)+(y/n+row)*b.Pitch+x/n*size,static_cast<const BYTE *>(a.pBits)+(r.top/n+row)*a.Pitch+r.left/n*size,(r.right-r.left+n-1)/n*size);
        }
        to->UnlockRect();
    }
    from->UnlockRect();
    return hr;
}

struct Device : IDirect3DDevice8 {
    Direct3D *const parent;
    nine::IDirect3DDevice9 *const real;
    std::map<DWORD,VertexProgram> vertexPrograms;
    std::map<DWORD,PixelProgram> pixelPrograms;
    DWORD nextHandle=1; // Shaders have odd numbers, vertex formats even ones
    std::map<DWORD,std::pair<nine::IDirect3DStateBlock9 *,INT>> blocks8; // With the base of indices, or -1
    DWORD nextBlock=1;
    bool recording=false, recordedBase=false;
    UINT base=0, recorded=0;
    const bool mixed; // Only such a device can choose who works on vertices
    Device(Direct3D *p,nine::IDirect3DDevice9 *r,bool m) : parent(p), real(r), mixed(m) { parent->AddRef(); defaults(); }
    virtual ~Device() { parent->Release(); }
    void defaults() {
        base=0;
        keepState(D3DRS_PATCHSEGMENTS,0x3f800000);
        keepState(D3DRS_DEBUGMONITORTOKEN,0xbaadcafe);
        callStates();
        real->SetRenderState(nine::D3DRS_POINTSIZE_MIN,0); // One in the next version
    }
    // States that the core does not know. It keeps them under their numbers, also in state blocks, and gives them back.
    HRESULT keepState(DWORD state,DWORD value) { return real->SetRenderState(nine::D3DRENDERSTATETYPE(state),value); }
    // Two of them are calls in the next version.
    void callStates() {
        DWORD value;
        float n;
        real->GetRenderState(nine::D3DRENDERSTATETYPE(D3DRS_SOFTWAREVERTEXPROCESSING),&value);
        if (mixed) real->SetSoftwareVertexProcessing(value!=0);
        real->GetRenderState(nine::D3DRENDERSTATETYPE(D3DRS_PATCHSEGMENTS),&value);
        memcpy(&n,&value,4);
        real->SetNPatchMode(n>1 ? n : 0);
    }
    // The core's objects of shaders and blocks count as references of the program, but the device has to go before them.
    void drop() {
        for (auto &p : vertexPrograms) { if (p.second.declaration) p.second.declaration->Release(); if (p.second.shader) p.second.shader->Release(); }
        for (auto &p : pixelPrograms) p.second.shader->Release();
        for (auto &b : blocks8) b.second.first->Release();
        vertexPrograms.clear(); pixelPrograms.clear(); blocks8.clear();
    }
    ULONG inside() const { // References that this file holds
        ULONG n=0;
        for (auto &p : vertexPrograms) n+=!!p.second.declaration+!!p.second.shader;
        return n+ULONG(pixelPrograms.size()+blocks8.size());
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DDevice8) return E_NOINTERFACE;
        AddRef();
        *out=this;
        return S_OK;
    }
    ULONG WINAPI AddRef() override { Hold hold; return real->AddRef()-inside(); }
    ULONG WINAPI Release() override {
        Hold hold;
        enter(this);
        ULONG left=real->Release();
        const ULONG shown=left-1-inside();
        if (!shown) drop();
        leave(this);
        return shown;
    }
    HRESULT WINAPI TestCooperativeLevel() override { return real->TestCooperativeLevel(); }
    UINT WINAPI GetAvailableTextureMem() override { return real->GetAvailableTextureMem(); }
    HRESULT WINAPI ResourceManagerDiscardBytes(DWORD) override { return real->EvictManagedResources(); }
    HRESULT WINAPI GetDirect3D(IDirect3D8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        parent->AddRef();
        *out=parent;
        return D3D_OK;
    }
    HRESULT WINAPI GetDeviceCaps(D3DCAPS8 *out) override {
        nine::D3DCAPS9 c;
        if (!out) return D3DERR_INVALIDCALL;
        const HRESULT hr=real->GetDeviceCaps(&c);
        if (SUCCEEDED(hr)) capabilities(c,out);
        return hr;
    }
    HRESULT WINAPI GetDisplayMode(D3DDISPLAYMODE *out) override { return real->GetDisplayMode(0,reinterpret_cast<nine::D3DDISPLAYMODE *>(out)); }
    HRESULT WINAPI GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *out) override {
        return real->GetCreationParameters(reinterpret_cast<nine::D3DDEVICE_CREATION_PARAMETERS *>(out));
    }
    HRESULT WINAPI SetCursorProperties(UINT x,UINT y,IDirect3DSurface8 *s) override { return real->SetCursorProperties(x,y,core(s)); }
    void WINAPI SetCursorPosition(UINT x,UINT y,DWORD flags) override { real->SetCursorPosition(x,y,flags); }
    BOOL WINAPI ShowCursor(BOOL show) override { return real->ShowCursor(show); }
    HRESULT WINAPI CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *p,IDirect3DSwapChain8 **out) override {
        if (!out || !usable(p)) return D3DERR_INVALIDCALL;
        auto n=convert(*p);
        nine::IDirect3DSwapChain9 *c=nullptr;
        const HRESULT hr=real->CreateAdditionalSwapChain(&n,&c);
        if (SUCCEEDED(hr)) settle(n,p);
        return give<SwapChain>(this,hr,c,out);
    }
    HRESULT WINAPI Reset(D3DPRESENT_PARAMETERS *p) override {
        if (!usable(p)) return D3DERR_INVALIDCALL;
        auto n=convert(*p);
        const HRESULT hr=real->Reset(&n);
        if (SUCCEEDED(hr)) { settle(n,p); defaults(); }
        return hr;
    }
    HRESULT WINAPI Present(const RECT *from,const RECT *to,HWND window,const RGNDATA *dirty) override { return real->Present(from,to,window,dirty); }
    HRESULT WINAPI GetBackBuffer(UINT n,D3DBACKBUFFER_TYPE,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetBackBuffer(0,n,nine::D3DBACKBUFFER_TYPE_MONO,&s);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT WINAPI GetRasterStatus(D3DRASTER_STATUS *out) override { return real->GetRasterStatus(0,reinterpret_cast<nine::D3DRASTER_STATUS *>(out)); }
    void WINAPI SetGammaRamp(DWORD flags,const D3DGAMMARAMP *r) override { real->SetGammaRamp(0,flags,reinterpret_cast<const nine::D3DGAMMARAMP *>(r)); }
    void WINAPI GetGammaRamp(D3DGAMMARAMP *r) override { real->GetGammaRamp(0,reinterpret_cast<nine::D3DGAMMARAMP *>(r)); }

    HRESULT WINAPI CreateTexture(UINT w,UINT h,UINT levels,DWORD usage,D3DFORMAT f,D3DPOOL pool,IDirect3DTexture8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DTexture9 *t=nullptr;
        const HRESULT hr=real->CreateTexture(w,h,levels,usage,nine::D3DFORMAT(f),nine::D3DPOOL(pool),&t,nullptr);
        return give<Texture>(this,hr,t,out);
    }
    HRESULT WINAPI CreateVolumeTexture(UINT w,UINT h,UINT d,UINT levels,DWORD usage,D3DFORMAT f,D3DPOOL pool,IDirect3DVolumeTexture8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DVolumeTexture9 *t=nullptr;
        const HRESULT hr=real->CreateVolumeTexture(w,h,d,levels,usage,nine::D3DFORMAT(f),nine::D3DPOOL(pool),&t,nullptr);
        return give<VolumeTexture>(this,hr,t,out);
    }
    HRESULT WINAPI CreateCubeTexture(UINT size,UINT levels,DWORD usage,D3DFORMAT f,D3DPOOL pool,IDirect3DCubeTexture8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DCubeTexture9 *t=nullptr;
        const HRESULT hr=real->CreateCubeTexture(size,levels,usage,nine::D3DFORMAT(f),nine::D3DPOOL(pool),&t,nullptr);
        return give<CubeTexture>(this,hr,t,out);
    }
    HRESULT WINAPI CreateVertexBuffer(UINT size,DWORD usage,DWORD fvf,D3DPOOL pool,IDirect3DVertexBuffer8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DVertexBuffer9 *b=nullptr;
        const HRESULT hr=real->CreateVertexBuffer(size,usage,fvf,nine::D3DPOOL(pool),&b,nullptr);
        return give<VertexBuffer>(this,hr,b,out);
    }
    HRESULT WINAPI CreateIndexBuffer(UINT size,DWORD usage,D3DFORMAT f,D3DPOOL pool,IDirect3DIndexBuffer8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DIndexBuffer9 *b=nullptr;
        const HRESULT hr=real->CreateIndexBuffer(size,usage,nine::D3DFORMAT(f),nine::D3DPOOL(pool),&b,nullptr);
        return give<IndexBuffer>(this,hr,b,out);
    }
    HRESULT WINAPI CreateRenderTarget(UINT w,UINT h,D3DFORMAT f,D3DMULTISAMPLE_TYPE samples,BOOL lockable,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->CreateRenderTarget(w,h,nine::D3DFORMAT(f),nine::D3DMULTISAMPLE_TYPE(samples),0,lockable,&s,nullptr);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT WINAPI CreateDepthStencilSurface(UINT w,UINT h,D3DFORMAT f,D3DMULTISAMPLE_TYPE samples,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->CreateDepthStencilSurface(w,h,nine::D3DFORMAT(f),nine::D3DMULTISAMPLE_TYPE(samples),0,FALSE,&s,nullptr);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT WINAPI CreateImageSurface(UINT w,UINT h,D3DFORMAT f,IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=memorySurface(w,h,nine::D3DFORMAT(f),&s);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT memorySurface(UINT w,UINT h,nine::D3DFORMAT f,nine::IDirect3DSurface9 **out) {
        return real->CreateOffscreenPlainSurface(w,h,f,nine::D3DPOOL_SYSTEMMEM,out,nullptr);
    }
    HRESULT WINAPI CopyRects(IDirect3DSurface8 *from,const RECT *rects,UINT count,IDirect3DSurface8 *to,const POINT *points) override;
    HRESULT WINAPI UpdateTexture(IDirect3DBaseTexture8 *from,IDirect3DBaseTexture8 *to) override { return real->UpdateTexture(core(from),core(to)); }
    HRESULT WINAPI GetFrontBuffer(IDirect3DSurface8 *to) override { return to ? real->GetFrontBufferData(0,core(to)) : D3DERR_INVALIDCALL; }
    // Both at once. No target keeps the present one, no depth means none.
    HRESULT WINAPI SetRenderTarget(IDirect3DSurface8 *target,IDirect3DSurface8 *depth) override {
        if (depth) {
            nine::D3DSURFACE_DESC t=size(target), d;
            core(depth)->GetDesc(&d);
            if (!(d.Usage&D3DUSAGE_DEPTHSTENCIL) || d.Width<t.Width || d.Height<t.Height) return D3DERR_INVALIDCALL;
        }
        if (target) {
            const HRESULT hr=real->SetRenderTarget(0,core(target));
            if (FAILED(hr)) return hr;
        }
        return real->SetDepthStencilSurface(core(depth));
    }
    nine::D3DSURFACE_DESC size(IDirect3DSurface8 *target) { // Of the present target without one
        nine::D3DSURFACE_DESC d{};
        nine::IDirect3DSurface9 *now=nullptr;
        if (target) core(target)->GetDesc(&d);
        else if (SUCCEEDED(real->GetRenderTarget(0,&now)) && now) { now->GetDesc(&d); now->Release(); }
        return d;
    }
    HRESULT WINAPI GetRenderTarget(IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetRenderTarget(0,&s);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT WINAPI GetDepthStencilSurface(IDirect3DSurface8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DSurface9 *s=nullptr;
        const HRESULT hr=real->GetDepthStencilSurface(&s);
        return give<Surface>(this,hr,s,out);
    }
    HRESULT WINAPI BeginScene() override { return real->BeginScene(); }
    HRESULT WINAPI EndScene() override { return real->EndScene(); }
    HRESULT WINAPI Clear(DWORD count,const D3DRECT *rects,DWORD flags,D3DCOLOR color,float z,DWORD stencil) override {
        return real->Clear(count,reinterpret_cast<const nine::D3DRECT *>(rects),flags,color,z,stencil);
    }
    HRESULT WINAPI SetTransform(D3DTRANSFORMSTATETYPE s,const D3DMATRIX *m) override { return real->SetTransform(nine::D3DTRANSFORMSTATETYPE(s),reinterpret_cast<const nine::D3DMATRIX *>(m)); }
    HRESULT WINAPI GetTransform(D3DTRANSFORMSTATETYPE s,D3DMATRIX *m) override { return real->GetTransform(nine::D3DTRANSFORMSTATETYPE(s),reinterpret_cast<nine::D3DMATRIX *>(m)); }
    HRESULT WINAPI MultiplyTransform(D3DTRANSFORMSTATETYPE s,const D3DMATRIX *m) override { return real->MultiplyTransform(nine::D3DTRANSFORMSTATETYPE(s),reinterpret_cast<const nine::D3DMATRIX *>(m)); }
    HRESULT WINAPI SetViewport(const D3DVIEWPORT8 *v) override {
        if (!v) return D3DERR_INVALIDCALL;
        const auto d=size(nullptr);
        if (v->X>d.Width || v->Y>d.Height || v->Width>d.Width-v->X || v->Height>d.Height-v->Y) return D3DERR_INVALIDCALL;
        return real->SetViewport(reinterpret_cast<const nine::D3DVIEWPORT9 *>(v));
    }
    HRESULT WINAPI GetViewport(D3DVIEWPORT8 *v) override { return real->GetViewport(reinterpret_cast<nine::D3DVIEWPORT9 *>(v)); }
    HRESULT WINAPI SetMaterial(const D3DMATERIAL8 *m) override { return real->SetMaterial(reinterpret_cast<const nine::D3DMATERIAL9 *>(m)); }
    HRESULT WINAPI GetMaterial(D3DMATERIAL8 *m) override { return real->GetMaterial(reinterpret_cast<nine::D3DMATERIAL9 *>(m)); }
    HRESULT WINAPI SetLight(DWORD i,const D3DLIGHT8 *l) override { return real->SetLight(i,reinterpret_cast<const nine::D3DLIGHT9 *>(l)); }
    HRESULT WINAPI GetLight(DWORD i,D3DLIGHT8 *l) override { return real->GetLight(i,reinterpret_cast<nine::D3DLIGHT9 *>(l)); }
    HRESULT WINAPI LightEnable(DWORD i,BOOL on) override { return real->LightEnable(i,on); }
    HRESULT WINAPI GetLightEnable(DWORD i,BOOL *on) override { return real->GetLightEnable(i,on); }
    HRESULT WINAPI SetClipPlane(DWORD i,const float *p) override { return real->SetClipPlane(i,p); }
    HRESULT WINAPI GetClipPlane(DWORD i,float *p) override { return real->GetClipPlane(i,p); }

    // One step of the old depth bias is one of a buffer with 16 bits. Wine takes one of 24 bits, which hardly separates anything.
    static constexpr float biasStep=-1.f/(1<<16);
    HRESULT WINAPI SetRenderState(D3DRENDERSTATETYPE state,DWORD value) override {
        switch (DWORD(state)) {
            case D3DRS_ZBIAS: {
                const float bias=float(value)*biasStep;
                DWORD bits;
                memcpy(&bits,&bias,4);
                keepState(state,value);
                return real->SetRenderState(nine::D3DRS_DEPTHBIAS,bits);
            }
            case D3DRS_SOFTWAREVERTEXPROCESSING: case D3DRS_PATCHSEGMENTS:
                keepState(state,value);
                if (!recording) callStates();
                return D3D_OK;
        }
        // Later states have no meaning in this version.
        return DWORD(state)>D3DRS_NORMALORDER ? D3D_OK : keepState(state,value);
    }
    HRESULT WINAPI GetRenderState(D3DRENDERSTATETYPE state,DWORD *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        return real->GetRenderState(nine::D3DRENDERSTATETYPE(state),out);
    }
    HRESULT WINAPI BeginStateBlock() override {
        const HRESULT hr=real->BeginStateBlock();
        if (SUCCEEDED(hr)) { recording=true; recordedBase=false; }
        return hr;
    }
    DWORD keep(nine::IDirect3DStateBlock9 *b,INT with) { Hold hold; const DWORD n=nextBlock++; blocks8[n]={b,with}; return n; }
    HRESULT WINAPI EndStateBlock(DWORD *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DStateBlock9 *b=nullptr;
        const HRESULT hr=real->EndStateBlock(&b);
        if (FAILED(hr)) return hr;
        recording=false;
        *out=keep(b,recordedBase ? INT(recorded) : -1);
        return hr;
    }
    HRESULT WINAPI ApplyStateBlock(DWORD token) override {
        Hold hold;
        auto b=blocks8.find(token);
        if (b==blocks8.end() || recording) return D3DERR_INVALIDCALL;
        if (b->second.second>=0) base=UINT(b->second.second);
        const HRESULT hr=b->second.first->Apply();
        callStates();
        return hr;
    }
    HRESULT WINAPI CaptureStateBlock(DWORD token) override {
        Hold hold;
        auto b=blocks8.find(token);
        if (b==blocks8.end() || recording) return D3DERR_INVALIDCALL;
        if (b->second.second>=0) b->second.second=INT(base);
        return b->second.first->Capture();
    }
    HRESULT WINAPI DeleteStateBlock(DWORD token) override {
        Hold hold;
        auto b=blocks8.find(token);
        if (b==blocks8.end()) return D3DERR_INVALIDCALL;
        b->second.first->Release();
        blocks8.erase(b);
        return D3D_OK;
    }
    HRESULT WINAPI CreateStateBlock(D3DSTATEBLOCKTYPE type,DWORD *out) override {
        if (!out || type<D3DSBT_ALL || type>D3DSBT_VERTEXSTATE) return D3DERR_INVALIDCALL;
        nine::IDirect3DStateBlock9 *b=nullptr;
        const HRESULT hr=real->CreateStateBlock(nine::D3DSTATEBLOCKTYPE(type),&b);
        if (SUCCEEDED(hr)) *out=keep(b,type==D3DSBT_ALL ? INT(base) : -1);
        return hr;
    }
    HRESULT WINAPI SetClipStatus(const D3DCLIPSTATUS8 *s) override { return real->SetClipStatus(reinterpret_cast<const nine::D3DCLIPSTATUS9 *>(s)); }
    HRESULT WINAPI GetClipStatus(D3DCLIPSTATUS8 *s) override { return real->GetClipStatus(reinterpret_cast<nine::D3DCLIPSTATUS9 *>(s)); }
    HRESULT WINAPI GetTexture(DWORD stage,IDirect3DBaseTexture8 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        nine::IDirect3DBaseTexture9 *t=nullptr;
        const HRESULT hr=real->GetTexture(stage,&t);
        *out=SUCCEEDED(hr) ? standTexture(this,t) : nullptr;
        return hr;
    }
    HRESULT WINAPI SetTexture(DWORD stage,IDirect3DBaseTexture8 *t) override { return real->SetTexture(stage,core(t)); }
    // Settings of a stage that became settings of a sampler, or zero.
    static int samplerState(DWORD type) {
        switch (type) {
            case D3DTSS_ADDRESSU: return nine::D3DSAMP_ADDRESSU;
            case D3DTSS_ADDRESSV: return nine::D3DSAMP_ADDRESSV;
            case D3DTSS_ADDRESSW: return nine::D3DSAMP_ADDRESSW;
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
    HRESULT WINAPI GetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD *out) override {
        if (stage>=8 || !out) return D3DERR_INVALIDCALL;
        const int s=samplerState(type);
        return s ? real->GetSamplerState(stage,nine::D3DSAMPLERSTATETYPE(s),out) : real->GetTextureStageState(stage,nine::D3DTEXTURESTAGESTATETYPE(type),out);
    }
    HRESULT WINAPI SetTextureStageState(DWORD stage,D3DTEXTURESTAGESTATETYPE type,DWORD value) override {
        if (stage>=8) return D3DERR_INVALIDCALL;
        const int s=samplerState(type);
        return s ? real->SetSamplerState(stage,nine::D3DSAMPLERSTATETYPE(s),value) : real->SetTextureStageState(stage,nine::D3DTEXTURESTAGESTATETYPE(type),value);
    }
    HRESULT WINAPI ValidateDevice(DWORD *passes) override { return real->ValidateDevice(passes); }
    HRESULT WINAPI GetInfo(DWORD,void *,DWORD) override { return S_FALSE; } // Only drivers for developers had something to tell
    HRESULT WINAPI SetPaletteEntries(UINT n,const PALETTEENTRY *e) override { return real->SetPaletteEntries(n,e); }
    HRESULT WINAPI GetPaletteEntries(UINT n,PALETTEENTRY *e) override { return real->GetPaletteEntries(n,e); }
    HRESULT WINAPI SetCurrentTexturePalette(UINT n) override { return real->SetCurrentTexturePalette(n); }
    HRESULT WINAPI GetCurrentTexturePalette(UINT *n) override { return real->GetCurrentTexturePalette(n); }

    HRESULT WINAPI DrawPrimitive(D3DPRIMITIVETYPE type,UINT first,UINT count) override { return real->DrawPrimitive(nine::D3DPRIMITIVETYPE(type),first,count); }
    HRESULT WINAPI DrawIndexedPrimitive(D3DPRIMITIVETYPE type,UINT least,UINT vertices,UINT first,UINT count) override {
        return real->DrawIndexedPrimitive(nine::D3DPRIMITIVETYPE(type),INT(base),least,vertices,first,count);
    }
    HRESULT WINAPI DrawPrimitiveUP(D3DPRIMITIVETYPE type,UINT count,const void *data,UINT stride) override {
        return real->DrawPrimitiveUP(nine::D3DPRIMITIVETYPE(type),count,data,stride);
    }
    HRESULT WINAPI DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type,UINT least,UINT vertices,UINT count,const void *indices,D3DFORMAT f,const void *data,UINT stride) override {
        return real->DrawIndexedPrimitiveUP(nine::D3DPRIMITIVETYPE(type),least,vertices,count,indices,nine::D3DFORMAT(f),data,stride);
    }
    HRESULT WINAPI ProcessVertices(UINT from,UINT to,UINT count,IDirect3DVertexBuffer8 *out,DWORD flags) override {
        return out ? real->ProcessVertices(from,to,count,core(out),nullptr,flags) : D3DERR_INVALIDCALL;
    }

    HRESULT WINAPI CreateVertexShader(const DWORD *layout,const DWORD *code,DWORD *out,DWORD) override {
        if (!layout || !out) return D3DERR_INVALIDCALL;
        VertexProgram p;
        std::vector<nine::D3DVERTEXELEMENT9> elements;
        DWORD registers;
        if (!readLayout(layout,p,elements,registers)) return D3DERR_INVALIDCALL;
        if (code) {
            const size_t size=lengthOf(code);
            if (!size || (code[0]!=0xfffe0101 && code[0]!=0xfffe0100)) return D3DERR_INVALIDCALL;
            p.code.assign(code,code+size);
            // The next version says inside the shader what its registers mean.
            std::vector<DWORD> whole{0xfffe0101};
            for (DWORD r=0;r<std::size(meanings);r++) if (registers>>r&1) {
                whole.push_back(0x1f);
                whole.push_back(0x80000000u|meanings[r].usage|DWORD(meanings[r].index)<<16);
                whole.push_back(0x900f0000u|r);
            }
            whole.insert(whole.end(),code+1,code+size);
            const HRESULT hr=real->CreateVertexShader(whole.data(),&p.shader);
            if (FAILED(hr)) return hr;
        }
        const HRESULT hr=real->CreateVertexDeclaration(elements.data(),&p.declaration);
        if (FAILED(hr)) { if (p.shader) p.shader->Release(); return hr; }
        Hold hold;
        *out=nextHandle=nextHandle+2;
        vertexPrograms.emplace(*out,std::move(p));
        return D3D_OK;
    }
    HRESULT WINAPI SetVertexShader(DWORD handle) override {
        Hold hold;
        if (!(handle&1)) {
            const HRESULT hr=real->SetVertexShader(nullptr);
            return FAILED(hr) ? hr : real->SetFVF(handle);
        }
        auto p=vertexPrograms.find(handle);
        if (p==vertexPrograms.end()) return D3DERR_INVALIDCALL;
        real->SetVertexDeclaration(p->second.declaration);
        const HRESULT hr=real->SetVertexShader(p->second.shader);
        for (auto &c : p->second.constants) real->SetVertexShaderConstantF(c.first,c.second.data(),UINT(c.second.size()/4));
        return hr;
    }
    HRESULT WINAPI GetVertexShader(DWORD *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        Hold hold;
        nine::IDirect3DVertexDeclaration9 *d=nullptr;
        nine::IDirect3DVertexShader9 *s=nullptr;
        real->GetVertexDeclaration(&d);
        real->GetVertexShader(&s);
        DWORD found=0;
        for (auto &p : vertexPrograms) if (d && p.second.declaration==d && p.second.shader==s) found=p.first;
        if (!found) real->GetFVF(&found);
        if (d) d->Release();
        if (s) s->Release();
        *out=found;
        return D3D_OK;
    }
    HRESULT WINAPI DeleteVertexShader(DWORD handle) override {
        Hold hold;
        auto p=vertexPrograms.find(handle);
        if (p==vertexPrograms.end()) return D3DERR_INVALIDCALL;
        p->second.declaration->Release();
        if (p->second.shader) p->second.shader->Release();
        vertexPrograms.erase(p);
        return D3D_OK;
    }
    HRESULT WINAPI SetVertexShaderConstant(DWORD first,const void *data,DWORD count) override {
        return real->SetVertexShaderConstantF(first,static_cast<const float *>(data),count);
    }
    HRESULT WINAPI GetVertexShaderConstant(DWORD first,void *data,DWORD count) override {
        return real->GetVertexShaderConstantF(first,static_cast<float *>(data),count);
    }
    HRESULT WINAPI GetVertexShaderDeclaration(DWORD handle,void *out,DWORD *size) override {
        auto p=vertexPrograms.find(handle);
        return p==vertexPrograms.end() ? D3DERR_INVALIDCALL : handOut(p->second.layout,out,size);
    }
    HRESULT WINAPI GetVertexShaderFunction(DWORD handle,void *out,DWORD *size) override {
        auto p=vertexPrograms.find(handle);
        return p==vertexPrograms.end() ? D3DERR_INVALIDCALL : handOut(p->second.code,out,size);
    }
    HRESULT WINAPI SetStreamSource(UINT n,IDirect3DVertexBuffer8 *b,UINT stride) override { return real->SetStreamSource(n,core(b),0,stride); }
    HRESULT WINAPI GetStreamSource(UINT n,IDirect3DVertexBuffer8 **out,UINT *stride) override {
        if (!out || !stride) return D3DERR_INVALIDCALL;
        nine::IDirect3DVertexBuffer9 *b=nullptr;
        UINT offset;
        const HRESULT hr=real->GetStreamSource(n,&b,&offset,stride);
        return give<VertexBuffer>(this,hr,b,out);
    }
    HRESULT WINAPI SetIndices(IDirect3DIndexBuffer8 *b,UINT first) override {
        if (recording) { recordedBase=true; recorded=first; }
        else base=first;
        return real->SetIndices(core(b));
    }
    HRESULT WINAPI GetIndices(IDirect3DIndexBuffer8 **out,UINT *first) override {
        if (!out || !first) return D3DERR_INVALIDCALL;
        nine::IDirect3DIndexBuffer9 *b=nullptr;
        const HRESULT hr=real->GetIndices(&b);
        *first=base;
        return give<IndexBuffer>(this,hr,b,out);
    }
    HRESULT WINAPI CreatePixelShader(const DWORD *code,DWORD *out) override {
        if (!code || !out) return D3DERR_INVALIDCALL;
        const size_t size=lengthOf(code);
        if (!size || code[0]>>16!=0xffff || (code[0]&0xffff)>0x0104) return D3DERR_INVALIDCALL;
        PixelProgram p;
        p.code.assign(code,code+size);
        const HRESULT hr=real->CreatePixelShader(code,&p.shader);
        if (FAILED(hr)) return hr;
        Hold hold;
        *out=nextHandle=nextHandle+2;
        pixelPrograms.emplace(*out,std::move(p));
        return D3D_OK;
    }
    HRESULT WINAPI SetPixelShader(DWORD handle) override {
        Hold hold;
        if (!handle) return real->SetPixelShader(nullptr);
        auto p=pixelPrograms.find(handle);
        return p==pixelPrograms.end() ? D3DERR_INVALIDCALL : real->SetPixelShader(p->second.shader);
    }
    HRESULT WINAPI GetPixelShader(DWORD *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        Hold hold;
        nine::IDirect3DPixelShader9 *s=nullptr;
        real->GetPixelShader(&s);
        *out=0;
        for (auto &p : pixelPrograms) if (s && p.second.shader==s) *out=p.first;
        if (s) s->Release();
        return D3D_OK;
    }
    HRESULT WINAPI DeletePixelShader(DWORD handle) override {
        Hold hold;
        auto p=pixelPrograms.find(handle);
        if (p==pixelPrograms.end()) return D3DERR_INVALIDCALL;
        p->second.shader->Release();
        pixelPrograms.erase(p);
        return D3D_OK;
    }
    HRESULT WINAPI SetPixelShaderConstant(DWORD first,const void *data,DWORD count) override {
        return first>8 || count>8-first ? D3DERR_INVALIDCALL : real->SetPixelShaderConstantF(first,static_cast<const float *>(data),count);
    }
    HRESULT WINAPI GetPixelShaderConstant(DWORD first,void *data,DWORD count) override {
        return first>8 || count>8-first ? D3DERR_INVALIDCALL : real->GetPixelShaderConstantF(first,static_cast<float *>(data),count);
    }
    HRESULT WINAPI GetPixelShaderFunction(DWORD handle,void *out,DWORD *size) override {
        auto p=pixelPrograms.find(handle);
        return p==pixelPrograms.end() ? D3DERR_INVALIDCALL : handOut(p->second.code,out,size);
    }
    HRESULT WINAPI DrawRectPatch(UINT handle,const float *segments,const D3DRECTPATCH_INFO *info) override {
        return real->DrawRectPatch(handle,segments,reinterpret_cast<const nine::D3DRECTPATCH_INFO *>(info));
    }
    HRESULT WINAPI DrawTriPatch(UINT handle,const float *segments,const D3DTRIPATCH_INFO *info) override {
        return real->DrawTriPatch(handle,segments,reinterpret_cast<const nine::D3DTRIPATCH_INFO *>(info));
    }
    HRESULT WINAPI DeletePatch(UINT handle) override { return real->DeletePatch(handle); }
};
// The device here lives exactly as long as the one of the core. It is held while something of it goes away.
static void enter(Device *d) { d->real->AddRef(); }
static void leave(Device *d) { if (!d->real->Release()) delete d; }

template<class Derived,class Base,class Real> HRESULT WINAPI Stand<Derived,Base,Real>::GetDevice(IDirect3DDevice8 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    device->AddRef();
    *out=device;
    return D3D_OK;
}
HRESULT WINAPI Surface::GetContainer(REFIID wanted,void **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    nine::IDirect3DBaseTexture9 *t=nullptr;
    if (SUCCEEDED(real->GetContainer(nine::IID_IDirect3DBaseTexture9,reinterpret_cast<void **>(&t)))) {
        auto whole=standTexture(device,t);
        const HRESULT hr=whole->QueryInterface(wanted,out);
        whole->Release();
        return hr;
    }
    return device->QueryInterface(wanted,out);
}
HRESULT WINAPI Volume::GetContainer(REFIID wanted,void **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    nine::IDirect3DBaseTexture9 *t=nullptr;
    const HRESULT got=real->GetContainer(nine::IID_IDirect3DVolumeTexture9,reinterpret_cast<void **>(&t));
    if (FAILED(got)) return got;
    auto whole=standTexture(device,t);
    const HRESULT hr=whole->QueryInterface(wanted,out);
    whole->Release();
    return hr;
}

// Copies parts between any two surfaces of one format, without scaling. The core only knows some of these pairs.
HRESULT WINAPI Device::CopyRects(IDirect3DSurface8 *from8,const RECT *rects,UINT count,IDirect3DSurface8 *to8,const POINT *points) {
    auto from=core(from8), to=core(to8);
    if (!from || !to || from==to) return D3DERR_INVALIDCALL;
    nine::D3DSURFACE_DESC a, b;
    from->GetDesc(&a);
    to->GetDesc(&b);
    if (a.Format!=b.Format || (a.Usage|b.Usage)&D3DUSAGE_DEPTHSTENCIL) return D3DERR_INVALIDCALL;
    const RECT all={0,0,LONG(a.Width),LONG(a.Height)};
    if (!rects) { rects=&all; count=1; }
    for (UINT i=0;i<count;i++) {
        const RECT &r=rects[i];
        const LONG x=points ? points[i].x : r.left, y=points ? points[i].y : r.top;
        if (r.left<0 || r.top<0 || r.left>=r.right || r.top>=r.bottom || r.right>LONG(a.Width) || r.bottom>LONG(a.Height) || x<0 || y<0 ||
            x+r.right-r.left>LONG(b.Width) || y+r.bottom-r.top>LONG(b.Height)) return D3DERR_INVALIDCALL;
    }
    const auto place=[&](UINT i) { return points ? points[i] : POINT{rects[i].left,rects[i].top}; };
    const bool drawnFrom=a.Usage&D3DUSAGE_RENDERTARGET;
    if (b.Usage&D3DUSAGE_RENDERTARGET && a.Pool==nine::D3DPOOL_DEFAULT) {
        for (UINT i=0;i<count;i++) {
            const POINT p=place(i);
            const RECT t={p.x,p.y,p.x+rects[i].right-rects[i].left,p.y+rects[i].bottom-rects[i].top};
            const HRESULT hr=real->StretchRect(from,&rects[i],to,&t,nine::D3DTEXF_NONE);
            if (FAILED(hr)) return hr;
        }
        return D3D_OK;
    }
    // Everything else goes through the memory of the program.
    nine::IDirect3DSurface9 *memory=nullptr, *drawn=nullptr;
    HRESULT hr=D3D_OK;
    if (a.Pool!=nine::D3DPOOL_SYSTEMMEM) {
        hr=memorySurface(a.Width,a.Height,a.Format,&memory);
        if (SUCCEEDED(hr) && a.Pool==nine::D3DPOOL_DEFAULT) {
            auto source=from;
            if (!drawnFrom || a.MultiSampleType) {
                hr=real->CreateRenderTarget(a.Width,a.Height,a.Format,nine::D3DMULTISAMPLE_NONE,0,FALSE,&drawn,nullptr);
                if (SUCCEEDED(hr)) hr=real->StretchRect(from,nullptr,drawn,nullptr,nine::D3DTEXF_NONE);
                source=drawn;
            }
            if (SUCCEEDED(hr)) hr=real->GetRenderTargetData(source,memory);
        } else if (SUCCEEDED(hr)) hr=copyMemory(from,&all,1,memory,nullptr,D3DFORMAT(a.Format));
    } else (memory=from)->AddRef();
    if (SUCCEEDED(hr)) {
        if (b.Pool==nine::D3DPOOL_DEFAULT) for (UINT i=0;i<count && SUCCEEDED(hr);i++) {
            const POINT p=place(i);
            hr=real->UpdateSurface(memory,&rects[i],to,&p);
        } else hr=copyMemory(memory,rects,count,to,points,D3DFORMAT(b.Format));
    }
    if (drawn) drawn->Release();
    if (memory) memory->Release();
    return hr;
}

HRESULT WINAPI Direct3D::CreateDevice(UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS *p,IDirect3DDevice8 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (!usable(p)) return D3DERR_INVALIDCALL;
    auto n=convert(*p);
    nine::IDirect3DDevice9 *made=nullptr;
    const HRESULT hr=real->CreateDevice(adapter,nine::D3DDEVTYPE(type),focus,flags,&n,&made);
    if (FAILED(hr)) return hr;
    settle(n,p);
    *out=new Device(this,made,flags&D3DCREATE_MIXED_VERTEXPROCESSING);
    return D3D_OK;
}

}
extern "C" IDirect3D8 *WINAPI Direct3DCreate8(UINT) {
    linePatterns=true;
    auto real=nine::Direct3DCreate9(32);
    return real ? new Direct3D(real) : nullptr;
}
static HRESULT validated(const DWORD *code,DWORD kind,char **errors) {
    if (errors) *errors=nullptr;
    return code && code[0]>>16==kind && lengthOf(code) ? S_OK : E_FAIL;
}
extern "C" HRESULT WINAPI ValidateVertexShader(const DWORD *code,const DWORD *,const D3DCAPS8 *,BOOL,char **errors) { return validated(code,0xfffe,errors); }
extern "C" HRESULT WINAPI ValidatePixelShader(const DWORD *code,const D3DCAPS8 *,BOOL,char **errors) { return validated(code,0xffff,errors); }
extern "C" void WINAPI DebugSetMute() {}
