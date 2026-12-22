#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <new>
#include <vector>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#include "host.h"
#include "../ddraw/fullscreen.h"
#include "../classic.h"

// Name each unsupported call once.
static void missing(const char *name) {
    static std::vector<const char *> seen;
    if (std::find(seen.begin(),seen.end(),name)!=seen.end()) return;
    seen.push_back(name);
    std::fprintf(stderr,"LegacyMetal unsupported %s\n",name);
}
#include "stubs.h"
#include "formats.h"
#include "states.h"

struct Device;

// Objects that belong to a device. Programs count their references, and the device keeps
// what it uses with separate ones. A program's first reference also holds the device.
template<class Derived,class Base>
struct Child : Base {
    Device *const device;
    LONG refs=0, uses=0;
    explicit Child(Device *owner) : device(owner) {}
    ULONG WINAPI AddRef() override;
    ULONG WINAPI Release() override;
    void use() { ++uses; }
    void unuse() { if (!--uses && !refs) delete static_cast<Derived *>(this); }
    HRESULT WINAPI GetDevice(IDirect3DDevice9 **out) override;
};

struct SwapChain;
struct Surface final : Child<Surface,Direct3DSurface9Stubs> {
    const Format *const format;
    const D3DSURFACE_DESC desc;
    uint32_t id=0; // Zero for surfaces in system memory
    SwapChain *container=nullptr; // Set for back buffers while their chain exists
    std::vector<BYTE> memory; // System memory pixels, or the copy that a lock hands out
    LONG pitch;
    RECT held{};
    bool locked=false, lockable, write=false;

    Surface(Device *,const Format *,const D3DSURFACE_DESC &,bool lockable);
    ~Surface();
    bool blocksReset() const { return id; }
    RECT bounds() const { return {0,0,LONG(desc.Width),LONG(desc.Height)}; }
    bool contains(const RECT &r) const {
        return r.left>=0 && r.top>=0 && r.left<r.right && r.top<r.bottom && r.right<=LONG(desc.Width) && r.bottom<=LONG(desc.Height);
    }
    BYTE *at(LONG x,LONG y) { return memory.data()+y*pitch+x*gpu_pixel_bytes(format->gpu); }

    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DResource9 && wanted!=IID_IDirect3DSurface9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DSurface9 *>(this);
        AddRef();
        return S_OK;
    }
    D3DRESOURCETYPE WINAPI GetType() override { return D3DRTYPE_SURFACE; }
    DWORD WINAPI SetPriority(DWORD) override { return 0; } // Only managed resources have one
    DWORD WINAPI GetPriority() override { return 0; }
    void WINAPI PreLoad() override {}
    HRESULT WINAPI GetDesc(D3DSURFACE_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=desc;
        return D3D_OK;
    }
    HRESULT WINAPI GetContainer(REFIID wanted,void **out) override;
    HRESULT WINAPI LockRect(D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override;
    HRESULT WINAPI UnlockRect() override;
};
static Box boxOf(const RECT &r) { return {DWORD(r.left),DWORD(r.top),DWORD(r.right-r.left),DWORD(r.bottom-r.top)}; }

struct SwapChain final : Child<SwapChain,Direct3DSwapChain9Stubs> {
    D3DPRESENT_PARAMETERS params;
    std::vector<Surface *> buffers;
    SwapChain(Device *owner,const D3DPRESENT_PARAMETERS &p) : Child(owner), params(p) {}
    bool blocksReset() const { return true; }
    ~SwapChain() {
        for (auto b : buffers) {
            b->container=nullptr;
            b->unuse();
        }
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DSwapChain9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DSwapChain9 *>(this);
        AddRef();
        return S_OK;
    }
    HRESULT WINAPI Present(const RECT *,const RECT *,HWND,const RGNDATA *,DWORD) override;
    HRESULT WINAPI GetBackBuffer(UINT index,D3DBACKBUFFER_TYPE type,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (type!=D3DBACKBUFFER_TYPE_MONO || index>=buffers.size()) return D3DERR_INVALIDCALL;
        buffers[index]->AddRef();
        *out=buffers[index];
        return D3D_OK;
    }
    HRESULT WINAPI GetDisplayMode(D3DDISPLAYMODE *out) override;
    HRESULT WINAPI GetPresentParameters(D3DPRESENT_PARAMETERS *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=params;
        return D3D_OK;
    }
};

static DWORD desktopRate() {
    DEVMODEW dm{};
    dm.dmSize=sizeof dm;
    return EnumDisplaySettingsW(nullptr,ENUM_CURRENT_SETTINGS,&dm) ? dm.dmDisplayFrequency : 60;
}

struct Direct3D final : Direct3D9Stubs {
    LONG refs=1;
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3D9) return E_NOINTERFACE;
        *out=static_cast<IDirect3D9 *>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override {
        ULONG left=InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }
    HRESULT WINAPI RegisterSoftwareDevice(void *) override { return D3D_OK; }
    UINT WINAPI GetAdapterCount() override { return 1; }
    HRESULT WINAPI GetAdapterIdentifier(UINT adapter,DWORD,D3DADAPTER_IDENTIFIER9 *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        *out={};
        lstrcpynA(out->Driver,"d3d9.dll",sizeof out->Driver);
        lstrcpynA(out->Description,"LegacyMetal",sizeof out->Description);
        lstrcpynA(out->DeviceName,"\\\\.\\DISPLAY1",sizeof out->DeviceName);
        out->DriverVersion.QuadPart=1;
        out->VendorId=0x106b;
        out->DeviceIdentifier={0x4c4d4554,0x414c,0x4439,{0x44,0x33,0x44,0x39,0x00,0x00,0x00,0x01}};
        return D3D_OK;
    }
    // Each size once, ordered as displays list them. Modes are logical, so old sizes work.
    static std::vector<D3DDISPLAYMODE> modes(D3DFORMAT format) {
        std::vector<D3DDISPLAYMODE> list;
        auto f=findFormat(format);
        if (!f || !f->display) return list;
        const DWORD rate=desktopRate();
        for (auto &size : classicSizes) list.push_back({size[0],size[1],rate,format});
        DEVMODEW dm{};
        dm.dmSize=sizeof dm;
        for (DWORD i=0;EnumDisplaySettingsW(nullptr,i,&dm);i++) list.push_back({dm.dmPelsWidth,dm.dmPelsHeight,rate,format});
        auto key=[](const D3DDISPLAYMODE &m) { return uint64_t(m.Width)<<32|m.Height; };
        std::sort(list.begin(),list.end(),[&](auto &a,auto &b) { return key(a)<key(b); });
        list.erase(std::unique(list.begin(),list.end(),[&](auto &a,auto &b) { return key(a)==key(b); }),list.end());
        return list;
    }
    UINT WINAPI GetAdapterModeCount(UINT adapter,D3DFORMAT format) override { return adapter ? 0 : modes(format).size(); }
    HRESULT WINAPI EnumAdapterModes(UINT adapter,D3DFORMAT format,UINT index,D3DDISPLAYMODE *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        auto list=modes(format);
        if (index>=list.size()) return D3DERR_INVALIDCALL;
        *out=list[index];
        return D3D_OK;
    }
    HRESULT WINAPI GetAdapterDisplayMode(UINT adapter,D3DDISPLAYMODE *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        *out={UINT(GetSystemMetrics(SM_CXSCREEN)),UINT(GetSystemMetrics(SM_CYSCREEN)),desktopRate(),D3DFMT_X8R8G8B8};
        return D3D_OK;
    }
    HRESULT WINAPI CheckDeviceType(UINT adapter,D3DDEVTYPE type,D3DFORMAT display,D3DFORMAT back,BOOL windowed) override {
        if (adapter || (type!=D3DDEVTYPE_HAL && type!=D3DDEVTYPE_REF && type!=D3DDEVTYPE_SW)) return D3DERR_INVALIDCALL;
        if (type!=D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
        auto d=findFormat(display);
        if (windowed && back==D3DFMT_UNKNOWN) back=display;
        // A window converts to the desktop's format while it is shown.
        return d && d->display && findFormat(back) && (windowed || fitsDisplay(display,back)) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDeviceFormat(UINT adapter,D3DDEVTYPE type,D3DFORMAT display,DWORD usage,D3DRESOURCETYPE kind,D3DFORMAT format) override {
        if (adapter || !findFormat(display)) return D3DERR_INVALIDCALL;
        // Textures and depth buffers come with later steps.
        const bool surface=kind==D3DRTYPE_SURFACE && !(usage & ~D3DUSAGE_RENDERTARGET);
        return type==D3DDEVTYPE_HAL && surface && findFormat(format) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDeviceMultiSampleType(UINT adapter,D3DDEVTYPE,D3DFORMAT format,BOOL,D3DMULTISAMPLE_TYPE samples,DWORD *levels) override {
        if (adapter) return D3DERR_INVALIDCALL;
        if (levels) *levels=samples==D3DMULTISAMPLE_NONE ? 1 : 0;
        return findFormat(format) && samples==D3DMULTISAMPLE_NONE ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDepthStencilMatch(UINT adapter,D3DDEVTYPE,D3DFORMAT,D3DFORMAT,D3DFORMAT) override {
        return adapter ? D3DERR_INVALIDCALL : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDeviceFormatConversion(UINT adapter,D3DDEVTYPE,D3DFORMAT from,D3DFORMAT to) override {
        if (adapter) return D3DERR_INVALIDCALL;
        return findFormat(from) && findFormat(to) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HMONITOR WINAPI GetAdapterMonitor(UINT adapter) override {
        return adapter ? nullptr : MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
    }
    // Reports only what works. Shaders, textures and lights are added with their steps.
    static void capabilities(D3DCAPS9 *out) {
        *out={};
        out->DeviceType=D3DDEVTYPE_HAL;
        out->Caps2=D3DCAPS2_DYNAMICTEXTURES;
        out->PresentationIntervals=D3DPRESENT_INTERVAL_IMMEDIATE|D3DPRESENT_INTERVAL_ONE|D3DPRESENT_INTERVAL_TWO|
                                   D3DPRESENT_INTERVAL_THREE|D3DPRESENT_INTERVAL_FOUR;
        out->DevCaps=D3DDEVCAPS_HWRASTERIZATION|D3DDEVCAPS_DRAWPRIMTLVERTEX;
        out->RasterCaps=D3DPRASTERCAPS_SCISSORTEST;
        out->StretchRectFilterCaps=D3DPTFILTERCAPS_MINFPOINT|D3DPTFILTERCAPS_MAGFPOINT|D3DPTFILTERCAPS_MINFLINEAR|D3DPTFILTERCAPS_MAGFLINEAR;
        out->NumSimultaneousRTs=1;
        out->NumberOfAdaptersInGroup=1;
        out->VertexShaderVersion=D3DVS_VERSION(0,0);
        out->PixelShaderVersion=D3DPS_VERSION(0,0);
    }
    HRESULT WINAPI GetDeviceCaps(UINT adapter,D3DDEVTYPE type,D3DCAPS9 *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        if (type!=D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
        capabilities(out);
        return D3D_OK;
    }
    HRESULT WINAPI CreateDevice(UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS *,IDirect3DDevice9 **) override;
};

struct Device final : Direct3DDevice9Stubs {
    LONG refs=1;
    Direct3D *const parent;
    const D3DDEVICE_CREATION_PARAMETERS creation;
    Host host;
    FullscreenWindow fullscreen;
    SwapChain *chain=nullptr;
    Surface *target=nullptr;
    D3DVIEWPORT9 viewport{};
    RECT scissor{};
    DWORD states[256];
    LONG borrowed=0; // Objects the program holds that a Reset would invalidate
    bool scene=false, lost=false, seen=false;

    Device(Direct3D *owner,const D3DDEVICE_CREATION_PARAMETERS &p) : parent(owner), creation(p) {
        parent->AddRef();
        resetStates(states,false);
    }
    ~Device() {
        dropChain();
        fullscreen.restore();
        host.close();
        parent->Release();
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DDevice9) return E_NOINTERFACE;
        *out=static_cast<IDirect3DDevice9 *>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override {
        ULONG left=InterlockedDecrement(&refs);
        if (!left) delete this;
        return left;
    }

    // Presentation parameters, windows and Reset
    void dropChain() {
        if (target) target->unuse();
        target=nullptr;
        if (chain) chain->unuse();
        chain=nullptr;
    }
    HRESULT start(D3DPRESENT_PARAMETERS *given) {
        if (!given) return D3DERR_INVALIDCALL;
        D3DPRESENT_PARAMETERS p=*given;
        HWND window=p.hDeviceWindow ? p.hDeviceWindow : creation.hFocusWindow;
        DWORD pid=0;
        if (!window || !GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId()) return D3DERR_INVALIDCALL;
        if (p.BackBufferCount>3 || p.SwapEffect<D3DSWAPEFFECT_DISCARD || p.SwapEffect>D3DSWAPEFFECT_COPY ||
            (p.SwapEffect==D3DSWAPEFFECT_COPY && p.BackBufferCount>1)) return D3DERR_INVALIDCALL;
        if (!p.BackBufferCount) p.BackBufferCount=1;
        if (p.MultiSampleType || p.EnableAutoDepthStencil) {
            missing(p.MultiSampleType ? "multisampled back buffer" : "automatic depth buffer");
            return D3DERR_NOTAVAILABLE;
        }
        // Leave fullscreen first, because a size of zero means the window's own.
        if (fullscreen.window && (p.Windowed || fullscreen.window!=window) && !fullscreen.restore()) return D3DERR_INVALIDCALL;
        if (p.Windowed) {
            RECT client;
            if (!GetClientRect(window,&client)) return D3DERR_INVALIDCALL;
            if (!p.BackBufferWidth) p.BackBufferWidth=std::max(client.right,1L);
            if (!p.BackBufferHeight) p.BackBufferHeight=std::max(client.bottom,1L);
            if (p.BackBufferFormat==D3DFMT_UNKNOWN) p.BackBufferFormat=D3DFMT_X8R8G8B8;
        }
        auto format=findFormat(p.BackBufferFormat);
        if (!format || !p.BackBufferWidth || !p.BackBufferHeight || p.BackBufferWidth>LM_MAX_DIM || p.BackBufferHeight>LM_MAX_DIM)
            return D3DERR_INVALIDCALL;
        // Return the values that were filled in, also when a later step fails.
        *given=p;
        p.hDeviceWindow=window;
        dropChain();
        if (!p.Windowed && !fullscreen.enter(window)) return D3DERR_INVALIDCALL;
        host.window=window;
        chain=new(std::nothrow) SwapChain(this,p);
        if (!chain) return E_OUTOFMEMORY;
        chain->use();
        D3DSURFACE_DESC desc{p.BackBufferFormat,D3DRTYPE_SURFACE,D3DUSAGE_RENDERTARGET,D3DPOOL_DEFAULT,D3DMULTISAMPLE_NONE,0,
                             p.BackBufferWidth,p.BackBufferHeight};
        for (UINT i=0;i<p.BackBufferCount;i++) {
            auto made=new(std::nothrow) Surface(this,format,desc,p.Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER);
            if (!made) return E_OUTOFMEMORY;
            made->use();
            made->container=chain;
            chain->buffers.push_back(made);
        }
        setTarget(chain->buffers[0]);
        return host.flush() ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    void setTarget(Surface *next) {
        next->use();
        if (target) target->unuse();
        target=next;
        viewport={0,0,next->desc.Width,next->desc.Height,0,1};
        scissor=next->bounds();
    }
    // Only an exclusive device can be lost, when another program takes the foreground or
    // the window is minimized.
    bool away() {
        if (!chain || chain->params.Windowed) return false;
        HWND window=chain->params.hDeviceWindow;
        if (IsIconic(window)) return true;
        DWORD pid=0;
        HWND front=GetForegroundWindow();
        const bool ours=front && GetWindowThreadProcessId(front,&pid) && pid==GetCurrentProcessId();
        seen |= ours;
        return seen && !ours;
    }
    HRESULT WINAPI TestCooperativeLevel() override {
        lost |= away();
        return !lost ? D3D_OK : away() ? D3DERR_DEVICELOST : D3DERR_DEVICENOTRESET;
    }
    HRESULT WINAPI Reset(D3DPRESENT_PARAMETERS *p) override {
        if (!p) return D3DERR_INVALIDCALL;
        if (away()) return D3DERR_DEVICELOST;
        if (borrowed) {
            lost=true;
            return D3DERR_INVALIDCALL;
        }
        HRESULT hr=start(p);
        lost=FAILED(hr);
        if (!lost) resetStates(states,false);
        scene=false;
        return hr;
    }

    HRESULT WINAPI GetDirect3D(IDirect3D9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        parent->AddRef();
        *out=parent;
        return D3D_OK;
    }
    HRESULT WINAPI GetDeviceCaps(D3DCAPS9 *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        Direct3D::capabilities(out);
        return D3D_OK;
    }
    HRESULT WINAPI GetDisplayMode(UINT index,D3DDISPLAYMODE *out) override {
        return index || !chain ? D3DERR_INVALIDCALL : chain->GetDisplayMode(out);
    }
    HRESULT WINAPI GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=creation;
        return D3D_OK;
    }
    UINT WINAPI GetAvailableTextureMem() override { return 512u<<20; }
    HRESULT WINAPI EvictManagedResources() override { return D3D_OK; }
    HRESULT WINAPI SetDialogBoxMode(BOOL) override { return D3D_OK; } // Dialogs are windows of their own
    void WINAPI SetCursorPosition(int x,int y,DWORD) override { SetCursorPos(x,y); }

    HRESULT WINAPI GetSwapChain(UINT index,IDirect3DSwapChain9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (index || !chain) return D3DERR_INVALIDCALL;
        chain->AddRef();
        *out=chain;
        return D3D_OK;
    }
    UINT WINAPI GetNumberOfSwapChains() override { return 1; }
    HRESULT WINAPI GetBackBuffer(UINT index,UINT buffer,D3DBACKBUFFER_TYPE type,IDirect3DSurface9 **out) override {
        if (!index && chain) return chain->GetBackBuffer(buffer,type,out);
        if (out) *out=nullptr;
        return D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI Present(const RECT *from,const RECT *to,HWND window,const RGNDATA *dirty) override {
        return chain ? chain->Present(from,to,window,dirty,0) : D3DERR_INVALIDCALL;
    }

    // Surfaces
    HRESULT make(D3DSURFACE_DESC desc,bool lockable,IDirect3DSurface9 **out,HANDLE *shared) {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        auto format=findFormat(desc.Format);
        if (shared || !format || !desc.Width || !desc.Height || desc.Width>LM_MAX_DIM || desc.Height>LM_MAX_DIM) return D3DERR_INVALIDCALL;
        auto made=new(std::nothrow) Surface(this,format,desc,lockable);
        if (!made) return E_OUTOFMEMORY;
        made->AddRef();
        *out=made;
        return D3D_OK;
    }
    HRESULT WINAPI CreateRenderTarget(UINT w,UINT h,D3DFORMAT format,D3DMULTISAMPLE_TYPE samples,DWORD,BOOL lockable,
                                      IDirect3DSurface9 **out,HANDLE *shared) override {
        if (samples) {
            if (out) *out=nullptr;
            return D3DERR_NOTAVAILABLE;
        }
        return make({format,D3DRTYPE_SURFACE,D3DUSAGE_RENDERTARGET,D3DPOOL_DEFAULT,D3DMULTISAMPLE_NONE,0,w,h},lockable,out,shared);
    }
    HRESULT WINAPI CreateOffscreenPlainSurface(UINT w,UINT h,D3DFORMAT format,D3DPOOL pool,IDirect3DSurface9 **out,HANDLE *shared) override {
        if (pool==D3DPOOL_MANAGED) {
            if (out) *out=nullptr;
            return D3DERR_INVALIDCALL;
        }
        return make({format,D3DRTYPE_SURFACE,0,pool,D3DMULTISAMPLE_NONE,0,w,h},true,out,shared);
    }
    HRESULT WINAPI GetRenderTargetData(IDirect3DSurface9 *from,IDirect3DSurface9 *to) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        if (!a || !b || !a->id || b->desc.Pool!=D3DPOOL_SYSTEMMEM || b->locked || a->format!=b->format ||
            a->desc.Width!=b->desc.Width || a->desc.Height!=b->desc.Height) return D3DERR_INVALIDCALL;
        if (lost) return D3DERR_DEVICELOST;
        return host.read(a->id,a->format->gpu,boxOf(a->bounds()),b->at(0,0),b->pitch) ? D3D_OK : D3DERR_DRIVERINTERNALERROR;
    }
    HRESULT WINAPI UpdateSurface(IDirect3DSurface9 *from,const RECT *rect,IDirect3DSurface9 *to,const POINT *point) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        if (!a || !b || a->desc.Pool!=D3DPOOL_SYSTEMMEM || !b->id || a->format!=b->format || a->locked || b->locked) return D3DERR_INVALIDCALL;
        const RECT r=rect ? *rect : a->bounds();
        RECT t={0,0,r.right-r.left,r.bottom-r.top};
        if (point) OffsetRect(&t,point->x,point->y);
        if (!a->contains(r) || !b->contains(t)) return D3DERR_INVALIDCALL;
        host.upload(b->id,b->format->gpu,boxOf(t),a->at(r.left,r.top),a->pitch);
        return D3D_OK;
    }
    HRESULT WINAPI StretchRect(IDirect3DSurface9 *from,const RECT *fromRect,IDirect3DSurface9 *to,const RECT *toRect,
                               D3DTEXTUREFILTERTYPE filter) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        if (!a || !b || a==b || !a->id || !b->id || filter>D3DTEXF_LINEAR || a->locked || b->locked) return D3DERR_INVALIDCALL;
        const RECT r=fromRect ? *fromRect : a->bounds(), t=toRect ? *toRect : b->bounds();
        if (!a->contains(r) || !b->contains(t)) return D3DERR_INVALIDCALL;
        const Box x=boxOf(r), y=boxOf(t);
        // A plain surface only takes an unscaled copy from another plain surface.
        if (!(b->desc.Usage & D3DUSAGE_RENDERTARGET) &&
            ((a->desc.Usage & D3DUSAGE_RENDERTARGET) || x.width!=y.width || x.height!=y.height)) return D3DERR_INVALIDCALL;
        auto c=host.add<GpuCopy>(GPU_COPY);
        c->source=a->id;
        c->target=b->id;
        c->flags=(filter==D3DTEXF_LINEAR ? GPU_LINEAR : 0)|(a->format->opaque ? GPU_OPAQUE : 0);
        c->from=x;
        c->to=y;
        return D3D_OK;
    }
    void clear(Surface *s,const RECT &r,D3DCOLOR color) {
        auto c=host.add<GpuClear>(GPU_CLEAR);
        c->id=s->id;
        c->box=boxOf(r);
        for (int i=0;i<4;i++) c->color[i]=float(color>>(i==3 ? 24 : 16-8*i)&255)/255;
    }
    HRESULT WINAPI ColorFill(IDirect3DSurface9 *surface,const RECT *rect,D3DCOLOR color) override {
        auto s=static_cast<Surface *>(surface);
        if (!s || !s->id || s->locked || (rect && !s->contains(*rect))) return D3DERR_INVALIDCALL;
        clear(s,rect ? *rect : s->bounds(),color);
        return D3D_OK;
    }
    HRESULT WINAPI SetRenderTarget(DWORD index,IDirect3DSurface9 *surface) override {
        auto s=static_cast<Surface *>(surface);
        if (index>=1) return index<4 && !s ? D3D_OK : D3DERR_INVALIDCALL;
        if (!s || !(s->desc.Usage & D3DUSAGE_RENDERTARGET) || s->device!=this) return D3DERR_INVALIDCALL;
        setTarget(s);
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderTarget(DWORD index,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (index) return index<4 ? D3DERR_NOTFOUND : D3DERR_INVALIDCALL;
        target->AddRef();
        *out=target;
        return D3D_OK;
    }
    HRESULT WINAPI SetDepthStencilSurface(IDirect3DSurface9 *surface) override { return surface ? D3DERR_INVALIDCALL : D3D_OK; }
    HRESULT WINAPI GetDepthStencilSurface(IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        return D3DERR_NOTFOUND;
    }

    HRESULT WINAPI BeginScene() override {
        if (scene) return D3DERR_INVALIDCALL;
        scene=true;
        return D3D_OK;
    }
    HRESULT WINAPI EndScene() override {
        if (!scene) return D3DERR_INVALIDCALL;
        scene=false;
        return D3D_OK;
    }
    HRESULT WINAPI Clear(DWORD count,const D3DRECT *rects,DWORD flags,D3DCOLOR color,float,DWORD) override {
        // Depth and stencil need a depth buffer, which does not exist yet.
        if (!flags || (flags & ~D3DCLEAR_TARGET)) return D3DERR_INVALIDCALL;
        RECT area={LONG(viewport.X),LONG(viewport.Y),LONG(viewport.X+viewport.Width),LONG(viewport.Y+viewport.Height)}, all=target->bounds();
        if (!IntersectRect(&area,&area,&all)) return D3D_OK;
        if (states[D3DRS_SCISSORTESTENABLE] && !IntersectRect(&area,&area,&scissor)) return D3D_OK;
        if (!rects) clear(target,area,color);
        else for (DWORD i=0;i<count;i++) {
            RECT r={rects[i].x1,rects[i].y1,rects[i].x2,rects[i].y2};
            if (IntersectRect(&r,&r,&area)) clear(target,r,color);
        }
        return D3D_OK;
    }
    HRESULT WINAPI SetViewport(const D3DVIEWPORT9 *v) override {
        if (!v) return D3DERR_INVALIDCALL;
        viewport=*v;
        return D3D_OK;
    }
    HRESULT WINAPI GetViewport(D3DVIEWPORT9 *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=viewport;
        return D3D_OK;
    }
    HRESULT WINAPI SetScissorRect(const RECT *r) override {
        if (!r) return D3DERR_INVALIDCALL;
        scissor=*r;
        return D3D_OK;
    }
    HRESULT WINAPI GetScissorRect(RECT *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=scissor;
        return D3D_OK;
    }
    HRESULT WINAPI SetRenderState(D3DRENDERSTATETYPE state,DWORD value) override {
        if (DWORD(state)<std::size(states)) states[state]=value;
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderState(D3DRENDERSTATETYPE state,DWORD *out) override {
        if (!out || DWORD(state)>=std::size(states)) return D3DERR_INVALIDCALL;
        *out=states[state];
        return D3D_OK;
    }
};

template<class Derived,class Base> ULONG WINAPI Child<Derived,Base>::AddRef() {
    ULONG count=InterlockedIncrement(&refs);
    if (count==1) {
        device->AddRef();
        if (static_cast<Derived *>(this)->blocksReset()) InterlockedIncrement(&device->borrowed);
    }
    return count;
}
template<class Derived,class Base> ULONG WINAPI Child<Derived,Base>::Release() {
    if (!refs) return 0; // Some programs release a back buffer once too often
    ULONG count=InterlockedDecrement(&refs);
    if (!count) {
        auto owner=device;
        if (static_cast<Derived *>(this)->blocksReset()) InterlockedDecrement(&owner->borrowed);
        if (!uses) delete static_cast<Derived *>(this);
        owner->Release();
    }
    return count;
}
template<class Derived,class Base> HRESULT WINAPI Child<Derived,Base>::GetDevice(IDirect3DDevice9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    device->AddRef();
    *out=device;
    return D3D_OK;
}

Surface::Surface(Device *owner,const Format *f,const D3DSURFACE_DESC &d,bool canLock)
    : Child(owner), format(f), desc(d), pitch(Host::rowBytes(f->gpu,d.Width)), lockable(canLock) {
    if (desc.Pool==D3DPOOL_DEFAULT) {
        id=Host::newId();
        device->host.create(id,format->gpu,desc.Width,desc.Height);
        // The program sees new surfaces as black. Metal leaves them undefined.
        device->clear(this,bounds(),0);
    } else memory.resize(pitch*desc.Height);
}
Surface::~Surface() {
    if (id) device->host.destroy(id);
}
HRESULT WINAPI Surface::GetContainer(REFIID wanted,void **out) {
    if (!out) return D3DERR_INVALIDCALL;
    return container ? container->QueryInterface(wanted,out) : device->QueryInterface(wanted,out);
}
HRESULT WINAPI Surface::LockRect(D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) {
    if (!out) return D3DERR_INVALIDCALL;
    *out={};
    const RECT r=rect ? *rect : bounds();
    if (locked || !lockable || !contains(r)) return D3DERR_INVALIDCALL;
    if (id) {
        memory.resize(pitch*desc.Height);
        if (!device->host.read(id,format->gpu,boxOf(r),at(r.left,r.top),pitch)) return D3DERR_DRIVERINTERNALERROR;
    }
    held=r;
    write=!(flags & D3DLOCK_READONLY);
    locked=true;
    *out={INT(pitch),at(r.left,r.top)};
    return D3D_OK;
}
HRESULT WINAPI Surface::UnlockRect() {
    if (!locked) return D3DERR_INVALIDCALL;
    locked=false;
    if (id) {
        if (write) device->host.upload(id,format->gpu,boxOf(held),at(held.left,held.top),pitch);
        std::vector<BYTE>().swap(memory);
    }
    return D3D_OK;
}

HRESULT WINAPI SwapChain::GetDisplayMode(D3DDISPLAYMODE *out) {
    HRESULT hr=device->parent->GetAdapterDisplayMode(0,out);
    if (SUCCEEDED(hr) && !params.Windowed) {
        out->Width=params.BackBufferWidth;
        out->Height=params.BackBufferHeight;
        out->Format=params.BackBufferFormat==D3DFMT_A8R8G8B8 ? D3DFMT_X8R8G8B8 :
                    params.BackBufferFormat==D3DFMT_A1R5G5B5 ? D3DFMT_X1R5G5B5 : params.BackBufferFormat;
    }
    return hr;
}
HRESULT WINAPI SwapChain::Present(const RECT *from,const RECT *to,HWND window,const RGNDATA *,DWORD flags) {
    if (device->scene || (flags & ~D3DPRESENT_LINEAR_CONTENT)) return D3DERR_INVALIDCALL;
    if (device->lost |= device->away()) return device->away() ? D3DERR_DEVICELOST : D3DERR_DEVICENOTRESET;
    if (!window) window=params.hDeviceWindow;
    Surface *shown=buffers[0];
    if (shown->locked) return D3DERR_INVALIDCALL;
    auto &full=device->fullscreen;
    if (!params.Windowed) {
        // Some programs show their window only after creating the device.
        if (!full.window && !full.enter(window)) return D3DERR_INVALIDCALL;
        full.cover();
    }
    RECT client, r=from ? *from : shown->bounds();
    if (!GetClientRect(window,&client) || !shown->contains(r)) return D3DERR_INVALIDCALL;
    client.right=std::min<LONG>(client.right,LM_MAX_DIM);
    client.bottom=std::min<LONG>(client.bottom,LM_MAX_DIM);
    if (IsRectEmpty(&client) || IsIconic(window)) return device->host.flush() ? D3D_OK : D3DERR_DRIVERINTERNALERROR;
    RECT t=client;
    if (to && !IntersectRect(&t,to,&client)) return D3D_OK;
    auto p=device->host.add<GpuPresent>(GPU_PRESENT);
    p->id=shown->id;
    p->width=client.right;
    p->height=client.bottom;
    p->from=boxOf(r);
    p->to=params.Windowed ? boxOf(t) : picture_box(params.BackBufferWidth,params.BackBufferHeight,client.right,client.bottom);
    const UINT interval=params.PresentationInterval;
    p->interval=interval==D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : interval==D3DPRESENT_INTERVAL_TWO ? 2 :
                interval==D3DPRESENT_INTERVAL_THREE ? 3 : interval==D3DPRESENT_INTERVAL_FOUR ? 4 : 1;
    device->host.window=window;
    const bool ok=device->host.flush();
    if (ok && !params.Windowed) full.confine(params.BackBufferWidth,params.BackBufferHeight);
    return ok ? D3D_OK : D3DERR_DRIVERINTERNALERROR;
}

HRESULT WINAPI Direct3D::CreateDevice(UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS *p,IDirect3DDevice9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    const DWORD processing=flags & (D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MIXED_VERTEXPROCESSING);
    if (adapter || !p || !processing || (processing & (processing-1))) return D3DERR_INVALIDCALL;
    if (type!=D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
    if (!focus && (!p->Windowed || !p->hDeviceWindow)) return D3DERR_INVALIDCALL;
    auto made=new(std::nothrow) Device(this,{adapter,type,focus,flags});
    if (!made) return E_OUTOFMEMORY;
    HRESULT hr=made->host.open() ? made->start(p) : D3DERR_NOTAVAILABLE;
    if (FAILED(hr)) made->Release();
    else *out=made;
    return hr;
}

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT version) {
    // The debug runtime sets the top bit.
    return (version & 0x7fffffff)>D3D_SDK_VERSION ? nullptr : new(std::nothrow) Direct3D;
}
// The answer of a system without the newer driver model. Programs continue with version 9.
extern "C" HRESULT WINAPI Direct3DCreate9Ex(UINT,IDirect3D9Ex **out) {
    if (out) *out=nullptr;
    return D3DERR_NOTAVAILABLE;
}
extern "C" int WINAPI D3DPERF_BeginEvent(D3DCOLOR,LPCWSTR) { return -1; }
extern "C" int WINAPI D3DPERF_EndEvent() { return -1; }
extern "C" DWORD WINAPI D3DPERF_GetStatus() { return 0; }
extern "C" BOOL WINAPI D3DPERF_QueryRepeatFrame() { return FALSE; }
extern "C" void WINAPI D3DPERF_SetMarker(D3DCOLOR,LPCWSTR) {}
extern "C" void WINAPI D3DPERF_SetOptions(DWORD) {}
extern "C" void WINAPI D3DPERF_SetRegion(D3DCOLOR,LPCWSTR) {}
