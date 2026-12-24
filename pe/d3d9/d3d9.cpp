#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <utility>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <vector>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#include "host.h"
#include "../ddraw/fullscreen.h"
#include "pointer.h"
#include "../classic.h"

// Name each unsupported call once.
static void missing(const char *name) {
    static std::vector<const char *> seen;
    if (std::find(seen.begin(),seen.end(),name)!=seen.end()) return;
    seen.push_back(name);
    std::fprintf(stderr,"LegacyMetal unsupported %s\n",name);
}
// Name a refused format once for each use of it.
static void missingFormat(const char *use,D3DFORMAT format) {
    static std::vector<std::pair<const char *,DWORD>> seen;
    const std::pair<const char *,DWORD> key(use,format);
    if (std::find(seen.begin(),seen.end(),key)!=seen.end()) return;
    seen.push_back(key);
    const DWORD f=format;
    if (f>0xffffff) std::fprintf(stderr,"LegacyMetal unsupported %s format %.4s\n",use,reinterpret_cast<const char *>(&f));
    else std::fprintf(stderr,"LegacyMetal unsupported %s format %lu\n",use,f);
}
// One lock for everything, held by the guarded versions of all objects. Only devices that were made for
// several threads have those.
struct Gate {
    CRITICAL_SECTION section;
    Gate() { InitializeCriticalSection(&section); }
};
static Gate gate;
struct Hold {
    Hold() { EnterCriticalSection(&gate.section); }
    ~Hold() { LeaveCriticalSection(&gate.section); }
    Hold(const Hold &)=delete;
};
#include "stubs.h"
#define BORN(owner,Kind,...) ((owner)->guarded ? static_cast<Kind *>(new(std::nothrow) typename Kind::template Guard<Kind>(__VA_ARGS__)) : new(std::nothrow) Kind(__VA_ARGS__))
#include "../../shaders/dxso.h"
#include "formats.h"
#include "states.h"

// Data that a program attaches to an object under a name of its own.
struct Notes {
    struct Note { GUID name; std::vector<BYTE> bytes; IUnknown *object; };
    std::vector<Note> list;
    ~Notes() { for (auto &n : list) if (n.object) n.object->Release(); }
    HRESULT drop(REFGUID name) {
        for (size_t i=0;i<list.size();i++) if (list[i].name==name) {
            if (list[i].object) list[i].object->Release();
            list.erase(list.begin()+i);
            return D3D_OK;
        }
        return D3DERR_NOTFOUND;
    }
    HRESULT set(REFGUID name,const void *data,DWORD size,DWORD flags) {
        if (!data || (flags & ~D3DSPD_IUNKNOWN) || (flags && size!=sizeof(IUnknown *))) return D3DERR_INVALIDCALL;
        auto from=static_cast<const BYTE *>(data);
        IUnknown *object=flags ? static_cast<IUnknown *>(const_cast<void *>(data)) : nullptr;
        if (object) object->AddRef();
        drop(name);
        list.push_back({name,object ? std::vector<BYTE>(sizeof object) : std::vector<BYTE>(from,from+size),object});
        if (object) memcpy(list.back().bytes.data(),&object,sizeof object);
        return D3D_OK;
    }
    HRESULT get(REFGUID name,void *out,DWORD *size) {
        if (!size) return D3DERR_INVALIDCALL;
        for (auto &n : list) if (n.name==name) {
            const DWORD room=*size;
            *size=n.bytes.size();
            if (!out) return D3D_OK;
            if (room<n.bytes.size()) return D3DERR_MOREDATA;
            memcpy(out,n.bytes.data(),n.bytes.size());
            if (n.object) n.object->AddRef();
            return D3D_OK;
        }
        return D3DERR_NOTFOUND;
    }
};
#define KEEPS_NOTES Notes notes; \
    HRESULT WINAPI SetPrivateData(REFGUID name,const void *data,DWORD size,DWORD flags) override { return notes.set(name,data,size,flags); } \
    HRESULT WINAPI GetPrivateData(REFGUID name,void *out,DWORD *size) override { return notes.get(name,out,size); } \
    HRESULT WINAPI FreePrivateData(REFGUID name) override { return notes.drop(name); }

struct Device;
typedef struct { USHORT X, Y, Width, Height; } D3DCOMPOSERECTDESC; // Not in every header
typedef struct { USHORT SrcRectIndex, Reserved, X, Y; } D3DCOMPOSERECTDESTINATION;
enum : DWORD { PRESENT_DONOTFLIP=4, PRESENT_FORCEIMMEDIATE=0x100 }; // Not in every header

// Objects that belong to a device. Programs count their references, and the device keeps
// what it uses with separate ones. A program's first reference also holds the device.
template<class Derived,class Base>
struct Child : Base {
    Device *const device;
    LONG refs=0, uses=0;
    explicit Child(Device *owner) : device(owner) {}
    virtual ~Child() {}
    ULONG WINAPI AddRef() override;
    ULONG WINAPI Release() override;
    void use() { ++uses; }
    void unuse() { if (!--uses && !refs) delete static_cast<Derived *>(this); }
    HRESULT WINAPI GetDevice(IDirect3DDevice9 **out) override;
};

// Where a resource comes from: new, one that another device made, or memory of the program.
struct Origin {
    uint32_t id=0;
    void *memory=nullptr;
    std::shared_ptr<std::vector<BYTE>> bytes;
};
struct SwapChain;
struct Sampled;
static LONG tightRow(const Format *f,UINT width) { return f->stored==GPU_A1 ? LONG(width+7)/8 : LONG((gpu_blocks(f->gpu) ? (width+3)/4 : width)*gpu_pixel_bytes(f->memory())); }
struct Surface : Child<Surface,Direct3DSurface9Stubs> {
    const Format *const format;
    const D3DSURFACE_DESC desc;
    uint32_t id=0; // Zero for surfaces in system memory
    Sampled *const texture=nullptr; // Set for a level of a texture
    const uint32_t level=0; // With the cube face above its low byte
    SwapChain *container=nullptr; // Set for back buffers while their chain exists
    std::vector<BYTE> memory; // System memory pixels, or the copy that a lock hands out
    const bool kept; // The memory always holds the current pixels, as nothing can draw there
    LONG pitch;
    BYTE *const given=nullptr; // Memory of the program in place of our own
    BYTE *base() { return given ? given : memory.data(); }
    RECT held{};
    bool locked=false, lockable, write=false, silent=false;
    RECT dirty{}; // What the program wrote since the last UpdateTexture from here
    void send(const RECT &); // From the memory here to the texture
    bool fetch(const RECT &);
    void dye(const PALETTEENTRY *);
    void take(Surface *from,const RECT &); // Pixels of one like this
    void copyRows(Surface *from,const RECT &r,const RECT &t) { // Between the memory of both, which have the same format
        const LONG n=gpu_blocks(format->gpu) ? 4 : 1, size=tightRow(format,r.right-r.left);
        for (LONG y=0;y<r.bottom-r.top;y+=n) memcpy(at(t.left,t.top+y),from->at(r.left,r.top+y),size);
    }
    // The part of this level that belongs to a part of the first one, in whole blocks
    RECT part(const RECT &top,UINT below) const {
        const LONG n=gpu_blocks(format->gpu) ? 4 : format->stored==GPU_A1 ? 8 : 1, w=desc.Width, h=desc.Height, up=(1<<below)-1;
        if (IsRectEmpty(&top)) return {};
        RECT r={(top.left>>below)/n*n,(top.top>>below)/n*n,((top.right+up)>>below)+n-1,((top.bottom+up)>>below)+n-1};
        r.right=std::min(r.right/n*n,w);
        r.bottom=std::min(r.bottom/n*n,h);
        // The smallest levels are never less than one pixel.
        r.left=std::min(r.left,(w-1)/n*n);
        r.top=std::min(r.top,(h-1)/n*n);
        return r;
    }

    Surface(Device *,const Format *,const D3DSURFACE_DESC &,bool lockable,const Origin &from={});
    Surface(Device *,Sampled *,const Format *,const D3DSURFACE_DESC &,uint32_t id,uint32_t level,void *memory);
    ~Surface();
    ULONG WINAPI AddRef() override;
    ULONG WINAPI Release() override;
    void use();
    void unuse();
    bool blocksReset() const { return id; }
    RECT bounds() const { return {0,0,LONG(desc.Width),LONG(desc.Height)}; }
    bool contains(const RECT &r) const {
        return r.left>=0 && r.top>=0 && r.left<r.right && r.top<r.bottom && r.right<=LONG(desc.Width) && r.bottom<=LONG(desc.Height);
    }
    // Compressed formats are stored in blocks of four by four pixels.
    BYTE *at(LONG x,LONG y) {
        const LONG n=gpu_blocks(format->gpu) ? 4 : 1;
        return base()+y/n*pitch+(format->stored==GPU_A1 ? x/8 : x/n*LONG(gpu_pixel_bytes(format->memory())));
    }
    bool aligned(const RECT &r) const {
        if (format->stored==GPU_A1) return !(r.left%8) && (!(r.right%8) || r.right==LONG(desc.Width));
        return !gpu_blocks(format->gpu) || (!(r.left%4) && !(r.top%4) && (!(r.right%4) || r.right==LONG(desc.Width)) &&
                                            (!(r.bottom%4) || r.bottom==LONG(desc.Height)));
    }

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
    KEEPS_NOTES
    HRESULT WINAPI GetDesc(D3DSURFACE_DESC *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=desc;
        return D3D_OK;
    }
    HRESULT WINAPI GetContainer(REFIID wanted,void **out) override;
    HRESULT WINAPI LockRect(D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) override;
    HRESULT WINAPI UnlockRect() override;
    HRESULT WINAPI GetDC(HDC *) override;
    HRESULT WINAPI ReleaseDC(HDC) override;
    HDC paper=nullptr; // Lent out by GetDC, with its bitmap
    HBITMAP bitmap=nullptr;
    HGDIOBJ blank=nullptr;
};
static Box boxOf(const RECT &r) { return {DWORD(r.left),DWORD(r.top),DWORD(r.right-r.left),DWORD(r.bottom-r.top)}; }

// The size of a row without padding, as in memory that the program hands over

struct SwapChain : Child<SwapChain,Direct3DSwapChain9ExStubs> {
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
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DSwapChain9 && !(extended() && wanted==IID_IDirect3DSwapChain9Ex)) return E_NOINTERFACE;
        *out=static_cast<IDirect3DSwapChain9Ex *>(this);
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
    bool extended() const;
    UINT shown=0; // Pictures so far
    HRESULT WINAPI GetLastPresentCount(UINT *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=this->shown;
        return D3D_OK;
    }
    HRESULT WINAPI GetPresentStats(D3DPRESENTSTATS *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out={};
        out->PresentCount=this->shown;
        return D3D_OK;
    }
    HRESULT WINAPI GetDisplayModeEx(D3DDISPLAYMODEEX *out,D3DDISPLAYROTATION *turned) override;
    HRESULT WINAPI GetRasterStatus(D3DRASTER_STATUS *) override;
    HRESULT WINAPI GetFrontBufferData(IDirect3DSurface9 *) override;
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

// The number that Metal takes, or zero. Every Mac has two and four. The kind without a mask leaves the choice open.
static UINT samplesOf(D3DMULTISAMPLE_TYPE t) { return t<=1 ? t ? 4 : 1 : t==D3DMULTISAMPLE_2_SAMPLES || t==D3DMULTISAMPLE_4_SAMPLES ? UINT(t) : 0; }

static D3DDISPLAYMODEEX longer(const D3DDISPLAYMODE &m) {
    return {sizeof(D3DDISPLAYMODEEX),m.Width,m.Height,m.RefreshRate,m.Format,D3DSCANLINEORDERING_PROGRESSIVE};
}
struct Direct3D : Direct3D9ExStubs {
    LONG refs=1;
    const bool extended;
    explicit Direct3D(bool ex) : extended(ex) {}
    virtual ~Direct3D() {}
    UINT WINAPI GetAdapterModeCountEx(UINT adapter,const D3DDISPLAYMODEFILTER *f) override {
        return !f || f->ScanLineOrdering==D3DSCANLINEORDERING_INTERLACED ? 0 : GetAdapterModeCount(adapter,f->Format);
    }
    HRESULT WINAPI EnumAdapterModesEx(UINT adapter,const D3DDISPLAYMODEFILTER *f,UINT index,D3DDISPLAYMODEEX *out) override {
        D3DDISPLAYMODE m;
        if (!f || !out || f->ScanLineOrdering==D3DSCANLINEORDERING_INTERLACED) return D3DERR_INVALIDCALL;
        HRESULT hr=EnumAdapterModes(adapter,f->Format,index,&m);
        if (SUCCEEDED(hr)) *out=longer(m);
        return hr;
    }
    HRESULT WINAPI GetAdapterDisplayModeEx(UINT adapter,D3DDISPLAYMODEEX *out,D3DDISPLAYROTATION *turned) override {
        D3DDISPLAYMODE m;
        if (!out && !turned) return D3DERR_INVALIDCALL;
        HRESULT hr=GetAdapterDisplayMode(adapter,&m);
        if (FAILED(hr)) return hr;
        if (out) *out=longer(m);
        if (turned) *turned=D3DDISPLAYROTATION_IDENTITY;
        return D3D_OK;
    }
    HRESULT WINAPI GetAdapterLUID(UINT adapter,LUID *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        *out={0x4c4d,0};
        return D3D_OK;
    }
    HRESULT WINAPI CreateDeviceEx(UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS *,D3DDISPLAYMODEEX *,IDirect3DDevice9Ex **) override;
    // A fullscreen picture comes with its mode. A window needs none, and one that is given does no harm.
    static bool agrees(const D3DPRESENT_PARAMETERS *p,const D3DDISPLAYMODEEX *m) {
        if (!p || (!p->Windowed && !m)) return false;
        return p->Windowed || (m->Size==sizeof *m && m->Width==p->BackBufferWidth && m->Height==p->BackBufferHeight);
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3D9 && !(extended && wanted==IID_IDirect3D9Ex)) return E_NOINTERFACE;
        *out=static_cast<IDirect3D9Ex *>(this);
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
        // Games look the card up in lists of their time and leave effects out for one they do not know, so this names a
        // known one with the same abilities. It is the card that Wine names as well.
        lstrcpynA(out->Driver,"nvd3dum.dll",sizeof out->Driver);
        lstrcpynA(out->Description,"NVIDIA GeForce 8800 GTX",sizeof out->Description);
        lstrcpynA(out->DeviceName,"\\\\.\\DISPLAY1",sizeof out->DeviceName);
        out->DriverVersion.HighPart=9<<16|18;
        out->DriverVersion.LowPart=13<<16|4052;
        out->VendorId=0x10de;
        out->DeviceId=0x0191;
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
        auto b=findFormat(back);
        return d && d->display && backFormat(b) && (windowed || fitsDisplay(display,back)) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDeviceFormat(UINT adapter,D3DDEVTYPE type,D3DFORMAT display,DWORD usage,D3DRESOURCETYPE kind,D3DFORMAT format) override {
        if (adapter || !findFormat(display)) return D3DERR_INVALIDCALL;
        auto f=findFormat(format);
        const bool wide=f && (f->gpu==GPU_R32F || f->gpu==GPU_RG32F || f->gpu==GPU_RGBA32F);
        if (wide && (usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING)) return D3DERR_NOTAVAILABLE;
        if (f && f->stored==GPU_A1) usage&=~DWORD(D3DUSAGE_TEXTAPI);
        if ((usage & (D3DUSAGE_QUERY_SRGBREAD|D3DUSAGE_QUERY_SRGBWRITE)) && f && f->gpu>GPU_BGRX8 && f->gpu!=GPU_RGBA8 && f->gpu!=GPU_RGBX8 &&
            f->gpu<GPU_BC1) return D3DERR_NOTAVAILABLE;
        usage&=~(D3DUSAGE_QUERY_SRGBREAD|D3DUSAGE_QUERY_SRGBWRITE|D3DUSAGE_QUERY_WRAPANDMIP|D3DUSAGE_QUERY_LEGACYBUMPMAP);
        if (kind!=D3DRTYPE_SURFACE) usage&=~D3DUSAGE_QUERY_VERTEXTEXTURE; // A vertex shader reads all of them
        const DWORD target=D3DUSAGE_RENDERTARGET|D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING;
        const bool possible=kind==D3DRTYPE_SURFACE ? !(usage & ~target) :
            kind==D3DRTYPE_VOLUMETEXTURE ? !(usage & ~(D3DUSAGE_DYNAMIC|D3DUSAGE_QUERY_FILTER|D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING)) :
            (kind==D3DRTYPE_TEXTURE || kind==D3DRTYPE_CUBETEXTURE) && !(usage & ~(target|D3DUSAGE_DYNAMIC|D3DUSAGE_AUTOGENMIPMAP|D3DUSAGE_QUERY_FILTER));
        if (f && f->palette() && kind==D3DRTYPE_SURFACE) return D3DERR_NOTAVAILABLE;
        if (f && f->depth) // Neither cubes nor volumes hold depth
            return (kind==D3DRTYPE_SURFACE || kind==D3DRTYPE_TEXTURE) && type==D3DDEVTYPE_HAL && !(usage & ~DWORD(D3DUSAGE_DEPTHSTENCIL|D3DUSAGE_QUERY_FILTER|D3DUSAGE_QUERY_VERTEXTEXTURE)) &&
                   (usage & D3DUSAGE_DEPTHSTENCIL) ? D3D_OK : D3DERR_NOTAVAILABLE;
        // A format that is only read does not stand in the way of blending. TrackMania asks and paints its metal by it.
        // Wine says no for these four. With a yes the game picks a higher level, which looks the same on both. What Windows says is not known.
        if ((usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING) &&
            (format==D3DFMT_A8 || format==D3DFMT_A8L8 || format==D3DFMT_V8U8 || format==D3DFMT_Q8W8V8U8)) return D3DERR_NOTAVAILABLE;
        if (type!=D3DDEVTYPE_HAL || !possible || !f || (!f->target && (usage & D3DUSAGE_RENDERTARGET))) return D3DERR_NOTAVAILABLE;
        return (usage & D3DUSAGE_AUTOGENMIPMAP) && !f->target ? D3DOK_NOAUTOGEN : D3D_OK;
    }
    HRESULT WINAPI CheckDeviceMultiSampleType(UINT adapter,D3DDEVTYPE,D3DFORMAT format,BOOL,D3DMULTISAMPLE_TYPE samples,DWORD *levels) override {
        if (adapter) return D3DERR_INVALIDCALL;
        auto f=findFormat(format);
        if (levels) *levels=1;
        if (!f || DWORD(samples)>D3DMULTISAMPLE_16_SAMPLES) return D3DERR_INVALIDCALL;
        if (samples==D3DMULTISAMPLE_NONE) return D3D_OK;
        const bool wide=f->gpu>=GPU_R32F && f->gpu<=GPU_RGBA32F;
        return (f->target || f->depth) && !wide && samplesOf(samples) ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDepthStencilMatch(UINT adapter,D3DDEVTYPE,D3DFORMAT,D3DFORMAT color,D3DFORMAT depth) override {
        if (adapter) return D3DERR_INVALIDCALL;
        auto c=findFormat(color), d=findFormat(depth);
        return c && c->target && d && d->depth ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HRESULT WINAPI CheckDeviceFormatConversion(UINT adapter,D3DDEVTYPE,D3DFORMAT from,D3DFORMAT to) override {
        if (adapter) return D3DERR_INVALIDCALL;
        auto a=findFormat(from), b=findFormat(to);
        return a && b && !a->depth && !a->palette() && !gpu_blocks(a->gpu) && b->target ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    HMONITOR WINAPI GetAdapterMonitor(UINT adapter) override {
        return adapter ? nullptr : MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
    }
    // Reports only what works. Shaders, textures and lights are added with their steps.
    static void capabilities(D3DCAPS9 *out) {
        *out={};
        out->DeviceType=D3DDEVTYPE_HAL;
        out->Caps=D3DCAPS_READ_SCANLINE;
        out->Caps2=D3DCAPS2_DYNAMICTEXTURES|D3DCAPS2_FULLSCREENGAMMA|D3DCAPS2_CANAUTOGENMIPMAP;
        out->PresentationIntervals=D3DPRESENT_INTERVAL_IMMEDIATE|D3DPRESENT_INTERVAL_ONE|D3DPRESENT_INTERVAL_TWO|
                                   D3DPRESENT_INTERVAL_THREE|D3DPRESENT_INTERVAL_FOUR;
        out->DevCaps=D3DDEVCAPS_HWRASTERIZATION|D3DDEVCAPS_DRAWPRIMTLVERTEX|D3DDEVCAPS_DRAWPRIMITIVES2|D3DDEVCAPS_DRAWPRIMITIVES2EX|
                     D3DDEVCAPS_EXECUTESYSTEMMEMORY|D3DDEVCAPS_EXECUTEVIDEOMEMORY|D3DDEVCAPS_TLVERTEXSYSTEMMEMORY|
                     D3DDEVCAPS_TLVERTEXVIDEOMEMORY|D3DDEVCAPS_TEXTUREVIDEOMEMORY|D3DDEVCAPS_HWTRANSFORMANDLIGHT|D3DDEVCAPS_RTPATCHES|D3DDEVCAPS_QUINTICRTPATCHES|D3DDEVCAPS_RTPATCHHANDLEZERO|
                     D3DDEVCAPS_PUREDEVICE|D3DDEVCAPS_CANRENDERAFTERFLIP;
        out->DevCaps2=D3DDEVCAPS2_STREAMOFFSET|D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES|D3DDEVCAPS2_VERTEXELEMENTSCANSHARESTREAMOFFSET;
        out->PrimitiveMiscCaps=D3DPMISCCAPS_CULLNONE|D3DPMISCCAPS_CULLCW|D3DPMISCCAPS_CULLCCW|D3DPMISCCAPS_COLORWRITEENABLE|
            D3DPMISCCAPS_TSSARGTEMP|D3DPMISCCAPS_BLENDOP|D3DPMISCCAPS_SEPARATEALPHABLEND|D3DPMISCCAPS_PERSTAGECONSTANT|D3DPMISCCAPS_MASKZ|
            D3DPMISCCAPS_INDEPENDENTWRITEMASKS|D3DPMISCCAPS_MRTPOSTPIXELSHADERBLENDING|D3DPMISCCAPS_MRTINDEPENDENTBITDEPTHS;
        out->ZCmpCaps=255;
        out->StencilCaps=511; // Every operation, and both sides apart
        out->Caps3=D3DCAPS3_ALPHA_FULLSCREEN_FLIP_OR_DISCARD|D3DCAPS3_LINEAR_TO_SRGB_PRESENTATION|
                   D3DCAPS3_COPY_TO_VIDMEM|D3DCAPS3_COPY_TO_SYSTEMMEM;
        out->CursorCaps=D3DCURSORCAPS_COLOR;
        out->RasterCaps=D3DPRASTERCAPS_SCISSORTEST|D3DPRASTERCAPS_MIPMAPLODBIAS|D3DPRASTERCAPS_ANISOTROPY|D3DPRASTERCAPS_ZTEST|
                        D3DPRASTERCAPS_DEPTHBIAS|D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS|D3DPRASTERCAPS_FOGVERTEX|D3DPRASTERCAPS_FOGTABLE|
                        D3DPRASTERCAPS_ZFOG|D3DPRASTERCAPS_WFOG|D3DPRASTERCAPS_FOGRANGE;
        out->AlphaCmpCaps=255; // All eight comparisons
        out->SrcBlendCaps=out->DestBlendCaps=0x3fff; // Every classic factor and the blend factor color
        out->ShadeCaps=D3DPSHADECAPS_COLORGOURAUDRGB|D3DPSHADECAPS_SPECULARGOURAUDRGB|D3DPSHADECAPS_ALPHAGOURAUDBLEND|D3DPSHADECAPS_FOGGOURAUD;
        out->TextureCaps=D3DPTEXTURECAPS_ALPHAPALETTE|D3DPTEXTURECAPS_PERSPECTIVE|D3DPTEXTURECAPS_ALPHA|D3DPTEXTURECAPS_PROJECTED|D3DPTEXTURECAPS_MIPMAP|D3DPTEXTURECAPS_CUBEMAP|
                         D3DPTEXTURECAPS_VOLUMEMAP|D3DPTEXTURECAPS_MIPCUBEMAP|D3DPTEXTURECAPS_MIPVOLUMEMAP;
        out->TextureFilterCaps=D3DPTFILTERCAPS_MINFPOINT|D3DPTFILTERCAPS_MINFLINEAR|D3DPTFILTERCAPS_MINFANISOTROPIC|D3DPTFILTERCAPS_MIPFPOINT|
                               D3DPTFILTERCAPS_MIPFLINEAR|D3DPTFILTERCAPS_MAGFPOINT|D3DPTFILTERCAPS_MAGFLINEAR;
        out->CubeTextureFilterCaps=out->VolumeTextureFilterCaps=out->TextureFilterCaps;
        out->VertexTextureFilterCaps=D3DPTFILTERCAPS_MINFPOINT|D3DPTFILTERCAPS_MAGFPOINT|D3DPTFILTERCAPS_MINFLINEAR|D3DPTFILTERCAPS_MAGFLINEAR;
        out->MaxVolumeExtent=2048;
        out->VolumeTextureAddressCaps=D3DPTADDRESSCAPS_WRAP|D3DPTADDRESSCAPS_MIRROR|D3DPTADDRESSCAPS_CLAMP|D3DPTADDRESSCAPS_INDEPENDENTUV|
                                      D3DPTADDRESSCAPS_MIRRORONCE|D3DPTADDRESSCAPS_BORDER;
        out->TextureAddressCaps=D3DPTADDRESSCAPS_WRAP|D3DPTADDRESSCAPS_MIRROR|D3DPTADDRESSCAPS_CLAMP|D3DPTADDRESSCAPS_INDEPENDENTUV|
                                D3DPTADDRESSCAPS_MIRRORONCE|D3DPTADDRESSCAPS_BORDER;
        out->LineCaps=D3DLINECAPS_TEXTURE|D3DLINECAPS_BLEND|D3DLINECAPS_ALPHACMP;
        out->MaxTextureWidth=out->MaxTextureHeight=LM_MAX_DIM;
        out->MaxTextureRepeat=8192;
        out->MaxTextureAspectRatio=LM_MAX_DIM;
        out->MaxAnisotropy=16;
        out->MaxVertexW=1e10f;
        out->GuardBandLeft=out->GuardBandTop=-32768;
        out->GuardBandRight=out->GuardBandBottom=32768;
        out->FVFCaps=8|D3DFVFCAPS_PSIZE;
        out->TextureOpCaps=0x03ffffff & ~(D3DTEXOPCAPS_PREMODULATE);
        out->MaxTextureBlendStages=out->MaxSimultaneousTextures=GPU_STAGES;
        out->VertexProcessingCaps=D3DVTXPCAPS_TEXGEN|D3DVTXPCAPS_MATERIALSOURCE7|D3DVTXPCAPS_DIRECTIONALLIGHTS|D3DVTXPCAPS_POSITIONALLIGHTS|
                                   D3DVTXPCAPS_LOCALVIEWER|D3DVTXPCAPS_TWEENING|D3DVTXPCAPS_TEXGEN_SPHEREMAP;
        out->MaxVertexBlendMatrices=4;
        out->MaxVertexBlendMatrixIndex=GPU_WORLD_COUNT-1;
        out->MaxActiveLights=8;
        out->MaxUserClipPlanes=6;
        out->MaxPointSize=64;
        out->MaxPrimitiveCount=0xfffff;
        out->MaxVertexIndex=0xffffff;
        out->MaxStreams=GPU_STREAMS;
        out->MaxStreamStride=508;
        out->DeclTypes=D3DDTCAPS_UBYTE4|D3DDTCAPS_UBYTE4N|D3DDTCAPS_SHORT2N|D3DDTCAPS_SHORT4N|D3DDTCAPS_USHORT2N|D3DDTCAPS_USHORT4N|
                       D3DDTCAPS_UDEC3|D3DDTCAPS_DEC3N|D3DDTCAPS_FLOAT16_2|D3DDTCAPS_FLOAT16_4;
        out->StretchRectFilterCaps=D3DPTFILTERCAPS_MINFPOINT|D3DPTFILTERCAPS_MAGFPOINT|D3DPTFILTERCAPS_MINFLINEAR|D3DPTFILTERCAPS_MAGFLINEAR;
        out->NumSimultaneousRTs=4;
        out->NumberOfAdaptersInGroup=1;
        out->VertexShaderVersion=D3DVS_VERSION(3,0);
        out->PixelShaderVersion=D3DPS_VERSION(3,0);
        out->MaxVertexShaderConst=256;
        out->PixelShader1xMaxValue=65504;
        out->VS20Caps={D3DVS20CAPS_PREDICATION,D3DVS20_MAX_DYNAMICFLOWCONTROLDEPTH,D3DVS20_MAX_NUMTEMPS,D3DVS20_MAX_STATICFLOWCONTROLDEPTH};
        out->PS20Caps={D3DPS20CAPS_ARBITRARYSWIZZLE|D3DPS20CAPS_GRADIENTINSTRUCTIONS|D3DPS20CAPS_PREDICATION|D3DPS20CAPS_NODEPENDENTREADLIMIT|
                       D3DPS20CAPS_NOTEXINSTRUCTIONLIMIT,D3DPS20_MAX_DYNAMICFLOWCONTROLDEPTH,D3DPS20_MAX_NUMTEMPS,
                       D3DPS20_MAX_STATICFLOWCONTROLDEPTH,D3DPS20_MAX_NUMINSTRUCTIONSLOTS};
        out->MaxVShaderInstructionsExecuted=out->MaxPShaderInstructionsExecuted=65535;
        out->MaxVertexShader30InstructionSlots=out->MaxPixelShader30InstructionSlots=32768;
    }
    HRESULT WINAPI GetDeviceCaps(UINT adapter,D3DDEVTYPE type,D3DCAPS9 *out) override {
        if (adapter || !out) return D3DERR_INVALIDCALL;
        if (type!=D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
        capabilities(out);
        return D3D_OK;
    }
    HRESULT WINAPI CreateDevice(UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS *,IDirect3DDevice9 **) override;
};

#include "resources.h"
#include "draw.h"
#include "blocks.h"

static UINT elementSize(BYTE type);
static UINT storeElement(BYTE type,const float *v,BYTE *to);
#include "mesh.h"
struct Device : Direct3DDevice9ExStubs {
    LONG refs=1;
    const bool guarded; // Several threads may call
    const bool extended; // Made by Direct3DCreate9Ex. It is never lost and has no managed pool.
    Direct3D *const parent;
    const D3DDEVICE_CREATION_PARAMETERS creation;
    Host host;
    FullscreenWindow fullscreen;
    SwapChain *chain=nullptr;
    Surface *target=nullptr, *others[3]={}, *depth=nullptr; // The first color target, the rest, and depth
    StateBlock *recording=nullptr;
    HCURSOR cursor=nullptr;
    POINT spot{};
    BOOL cursorShown=FALSE;
    void bind(Surface *&slot,Surface *next) {
        if (next) next->use();
        if (slot) slot->unuse();
        slot=next;
    }
    Drawing drawing;
    D3DVIEWPORT9 viewport{};
    RECT scissor{};
    DWORD states[256];
    LONG borrowed=0; // Objects the program holds that a Reset would invalidate
    bool scene=false, lost=false, seen=false, lightingSent=false;

    Device(Direct3D *owner,const D3DDEVICE_CREATION_PARAMETERS &p)
        : guarded(p.BehaviorFlags & D3DCREATE_MULTITHREADED), extended(owner->extended), parent(owner), creation(p) {
        parent->AddRef();
        resetStates(states,false);
        if (creation.BehaviorFlags & (D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_MIXED_VERTEXPROCESSING)) {
            drawing.constants[0].rows=GPU_FLOAT_ROWS;
            drawing.constants[0].integerRows=GPU_INTEGER_ROWS;
        }
        drawing.defaults();
        for (int i=0;i<256;i++) gamma.red[i]=gamma.green[i]=gamma.blue[i]=i*257;
    }
    virtual ~Device() {
        if (recording) recording->unuse();
        if (cursor) DestroyCursor(cursor);
        drawing.release();
        if (chain && !chain->params.Windowed) pointer::leave(chain->params.hDeviceWindow);
        dropChain();
        fullscreen.restore();
        host.close();
        parent->Release();
    }
    HRESULT WINAPI QueryInterface(REFIID wanted,void **out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (wanted!=IID_IUnknown && wanted!=IID_IDirect3DDevice9 && !(extended && wanted==IID_IDirect3DDevice9Ex)) return E_NOINTERFACE;
        *out=static_cast<IDirect3DDevice9Ex *>(this);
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
        for (auto &o : others) bind(o,nullptr);
        bind(depth,nullptr);
        bind(target,nullptr);
        if (chain) chain->unuse();
        chain=nullptr;
    }
    SwapChain *chainOf(const D3DPRESENT_PARAMETERS &p,const Format *format) {
        auto made=BORN(this,SwapChain,this,p);
        if (!made) return nullptr;
        const D3DSURFACE_DESC desc{p.BackBufferFormat,D3DRTYPE_SURFACE,D3DUSAGE_RENDERTARGET,D3DPOOL_DEFAULT,p.MultiSampleType,p.MultiSampleQuality,
                                   p.BackBufferWidth,p.BackBufferHeight};
        for (UINT i=0;i<p.BackBufferCount;i++) {
            auto s=BORN(this,Surface,this,format,desc,p.Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER);
            if (!s) { delete made; return nullptr; }
            s->use();
            s->container=made;
            made->buffers.push_back(s);
        }
        return made;
    }
    // Another window of the same device. It is never fullscreen.
    HRESULT WINAPI CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *given,IDirect3DSwapChain9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (!given || !given->Windowed || !chain || !chain->params.Windowed) return D3DERR_INVALIDCALL;
        D3DPRESENT_PARAMETERS p=*given;
        if (!p.hDeviceWindow) p.hDeviceWindow=creation.hFocusWindow;
        RECT client;
        if (!GetClientRect(p.hDeviceWindow,&client) || p.BackBufferCount>3 || p.SwapEffect<D3DSWAPEFFECT_DISCARD || p.SwapEffect>D3DSWAPEFFECT_COPY ||
            (p.MultiSampleType && (p.SwapEffect!=D3DSWAPEFFECT_DISCARD || !samplesOf(p.MultiSampleType)))) return D3DERR_INVALIDCALL;
        if (!p.BackBufferCount) p.BackBufferCount=1;
        if (!p.BackBufferWidth) p.BackBufferWidth=std::max(client.right,1L);
        if (!p.BackBufferHeight) p.BackBufferHeight=std::max(client.bottom,1L);
        if (p.BackBufferFormat==D3DFMT_UNKNOWN) p.BackBufferFormat=chain->params.BackBufferFormat;
        auto format=findFormat(p.BackBufferFormat);
        if (!backFormat(format) || p.BackBufferWidth>LM_MAX_DIM || p.BackBufferHeight>LM_MAX_DIM) return D3DERR_INVALIDCALL;
        auto made=chainOf(p,format);
        if (!made) return E_OUTOFMEMORY;
        *given=p;
        made->AddRef();
        *out=made;
        return D3D_OK;
    }
    HRESULT start(D3DPRESENT_PARAMETERS *given,bool keep=false) {
        if (!given) return D3DERR_INVALIDCALL;
        D3DPRESENT_PARAMETERS p=*given;
        HWND window=p.hDeviceWindow ? p.hDeviceWindow : creation.hFocusWindow;
        DWORD pid=0;
        if (!window || !GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId()) return D3DERR_INVALIDCALL;
        if (p.BackBufferCount>3 || p.SwapEffect<D3DSWAPEFFECT_DISCARD || (p.SwapEffect>D3DSWAPEFFECT_COPY && !(extended && p.SwapEffect==D3DSWAPEFFECT_FLIPEX)) ||
            (p.SwapEffect==D3DSWAPEFFECT_COPY && p.BackBufferCount>1)) return D3DERR_INVALIDCALL;
        if (!p.BackBufferCount) p.BackBufferCount=1;
        if (p.MultiSampleType && (p.SwapEffect!=D3DSWAPEFFECT_DISCARD || !samplesOf(p.MultiSampleType) || p.MultiSampleQuality ||
                                  (p.Flags & D3DPRESENTFLAG_LOCKABLE_BACKBUFFER))) return D3DERR_INVALIDCALL;
        auto depthFormat=p.EnableAutoDepthStencil ? findFormat(p.AutoDepthStencilFormat) : nullptr;
        if (p.EnableAutoDepthStencil && (!depthFormat || !depthFormat->depth)) return D3DERR_INVALIDCALL;
        // Leave fullscreen first, because a size of zero means the window's own.
        if (chain && !chain->params.Windowed && (p.Windowed || chain->params.hDeviceWindow!=window)) pointer::leave(chain->params.hDeviceWindow);
        if (fullscreen.window && (p.Windowed || fullscreen.window!=window) && !fullscreen.restore()) return D3DERR_INVALIDCALL;
        if (p.Windowed) {
            RECT client;
            if (!GetClientRect(window,&client)) return D3DERR_INVALIDCALL;
            if (!p.BackBufferWidth) p.BackBufferWidth=std::max(client.right,1L);
            if (!p.BackBufferHeight) p.BackBufferHeight=std::max(client.bottom,1L);
            if (p.BackBufferFormat==D3DFMT_UNKNOWN) p.BackBufferFormat=D3DFMT_X8R8G8B8;
        }
        auto format=findFormat(p.BackBufferFormat);
        if (!backFormat(format) || !p.BackBufferWidth || !p.BackBufferHeight || p.BackBufferWidth>LM_MAX_DIM || p.BackBufferHeight>LM_MAX_DIM)
            return D3DERR_INVALIDCALL;
        // Return the values that were filled in, also when a later step fails.
        *given=p;
        p.hDeviceWindow=window;
        if (!keep) {
            drawing.release();
            drawing.defaults();
        }
        dropChain();
        if (!p.Windowed && !fullscreen.enter(window)) return D3DERR_INVALIDCALL;
        if (!p.Windowed) pointer::enter(window,p.BackBufferWidth,p.BackBufferHeight);
        host.window=window;
        chain=chainOf(p,format);
        if (!chain) return E_OUTOFMEMORY;
        chain->use();
        D3DSURFACE_DESC desc=chain->buffers[0]->desc;
        setTarget(chain->buffers[0]);
        if (depthFormat) {
            desc.Format=p.AutoDepthStencilFormat;
            desc.Usage=D3DUSAGE_DEPTHSTENCIL;
            auto made=BORN(this,Surface,this,depthFormat,desc,false);
            if (!made) return E_OUTOFMEMORY;
            bind(depth,made);
        }
        sendGamma();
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
        if (extended) return D3D_OK;
        lost |= away();
        return !lost ? D3D_OK : away() ? D3DERR_DEVICELOST : D3DERR_DEVICENOTRESET;
    }
    HRESULT WINAPI Reset(D3DPRESENT_PARAMETERS *p) override {
        if (!p) return D3DERR_INVALIDCALL;
        if (!extended && away()) return D3DERR_DEVICELOST;
        // The newer kind keeps all objects and states.
        if (borrowed && !extended) {
            lost=true;
            return D3DERR_INVALIDCALL;
        }
        HRESULT hr=start(p,extended);
        lost=FAILED(hr);
        if (!lost && !extended) resetStates(states,depth);
        scene=false;
        return hr;
    }

    // What Direct3D 9Ex adds
    HRESULT WINAPI ResetEx(D3DPRESENT_PARAMETERS *p,D3DDISPLAYMODEEX *mode) override {
        return Direct3D::agrees(p,mode) ? Reset(p) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI PresentEx(const RECT *from,const RECT *to,HWND window,const RGNDATA *dirty,DWORD flags) override {
        return chain ? chain->Present(from,to,window,dirty,flags) : D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI CheckDeviceState(HWND window) override {
        if (!window && chain) window=chain->params.hDeviceWindow;
        return away() || IsIconic(window) ? S_PRESENT_OCCLUDED : S_OK;
    }
    HRESULT WINAPI GetDisplayModeEx(UINT index,D3DDISPLAYMODEEX *out,D3DDISPLAYROTATION *turned) override {
        return index || !chain ? D3DERR_INVALIDCALL : chain->GetDisplayModeEx(out,turned);
    }
    UINT latency=3;
    INT priority=0;
    HRESULT WINAPI SetMaximumFrameLatency(UINT n) override { if (n>20) return D3DERR_INVALIDCALL; latency=n ? n : 3; return D3D_OK; }
    HRESULT WINAPI GetMaximumFrameLatency(UINT *out) override { if (!out) return D3DERR_INVALIDCALL; *out=latency; return D3D_OK; }
    HRESULT WINAPI SetGPUThreadPriority(INT n) override { if (n<-7 || n>7) return D3DERR_INVALIDCALL; priority=n; return D3D_OK; }
    HRESULT WINAPI GetGPUThreadPriority(INT *out) override { if (!out) return D3DERR_INVALIDCALL; *out=priority; return D3D_OK; }
    HRESULT WINAPI CheckResourceResidency(IDirect3DResource9 **,UINT32) override { return S_OK; } // All of them are in memory
    HRESULT WINAPI WaitForVBlank(UINT index) override {
        if (index) return D3DERR_INVALIDCALL;
        // To the next multiple of the refresh time. The real start of a refresh is not known here.
        LARGE_INTEGER rate, now;
        QueryPerformanceFrequency(&rate);
        QueryPerformanceCounter(&now);
        const LONGLONG step=rate.QuadPart/std::max<DWORD>(desktopRate(),1), left=step-now.QuadPart%step;
        Sleep(DWORD(left*1000/rate.QuadPart)+1);
        return D3D_OK;
    }
    HRESULT WINAPI CreateRenderTargetEx(UINT w,UINT h,D3DFORMAT format,D3DMULTISAMPLE_TYPE samples,DWORD quality,BOOL lockable,
                                        IDirect3DSurface9 **out,HANDLE *shared,DWORD usage) override {
        return usage ? D3DERR_INVALIDCALL : CreateRenderTarget(w,h,format,samples,quality,lockable,out,shared);
    }
    HRESULT WINAPI CreateOffscreenPlainSurfaceEx(UINT w,UINT h,D3DFORMAT format,D3DPOOL pool,IDirect3DSurface9 **out,HANDLE *shared,DWORD usage) override {
        return usage ? D3DERR_INVALIDCALL : CreateOffscreenPlainSurface(w,h,format,pool,out,shared);
    }
    HRESULT WINAPI CreateDepthStencilSurfaceEx(UINT w,UINT h,D3DFORMAT format,D3DMULTISAMPLE_TYPE samples,DWORD quality,BOOL discard,
                                               IDirect3DSurface9 **out,HANDLE *shared,DWORD usage) override {
        return usage ? D3DERR_INVALIDCALL : CreateDepthStencilSurface(w,h,format,samples,quality,discard,out,shared);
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
    UINT WINAPI GetAvailableTextureMem() override { return Host::left(); }
    HRESULT WINAPI EvictManagedResources() override { return D3D_OK; }
    // Vertices are always processed by the graphics card. The setting is only kept.
    BOOL software=FALSE;
    HRESULT WINAPI SetSoftwareVertexProcessing(BOOL on) override { software=on!=0; return D3D_OK; }
    BOOL WINAPI GetSoftwareVertexProcessing() override { return software; }
    HRESULT WINAPI SetDialogBoxMode(BOOL) override { return D3D_OK; } // Dialogs are windows of their own
    void WINAPI SetCursorPosition(int x,int y,DWORD) override { pointer::setCursorPos(x,y); }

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
    // Settles where a resource comes from. New ones that are shared are noted by share() afterwards.
    HRESULT origin(HANDLE *shared,D3DPOOL pool,bool single,const Shared &like,Origin &out) {
        if (!shared) return D3D_OK;
        if (!extended) return D3DERR_INVALIDCALL;
        if (pool==D3DPOOL_SYSTEMMEM) {
            if (!*shared || !single) return D3DERR_INVALIDCALL;
            out.memory=*shared;
            return D3D_OK;
        }
        if (pool!=D3DPOOL_DEFAULT || (like.usage & D3DUSAGE_DYNAMIC)) return D3DERR_INVALIDCALL;
        if (!*shared) return D3D_OK;
        for (auto &s : Shared::all) if (s.handle()==*shared) {
            if (!s.like(like)) return D3DERR_INVALIDCALL;
            s.uses++;
            out.id=s.id;
            out.bytes=s.bytes;
            return D3D_OK;
        }
        missing("a shared handle of another program");
        return D3DERR_INVALIDCALL;
    }
    void share(HANDLE *shared,D3DPOOL pool,Shared made,uint32_t id,std::shared_ptr<std::vector<BYTE>> bytes=nullptr) {
        if (!shared || *shared || pool!=D3DPOOL_DEFAULT) return;
        made.id=id;
        made.uses=1;
        made.bytes=std::move(bytes);
        Shared::all.push_back(made);
        *shared=made.handle();
        host.flush(); // Another device may use it at once
    }
    HRESULT make(D3DSURFACE_DESC desc,bool lockable,IDirect3DSurface9 **out,HANDLE *shared) {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        auto format=desc.Usage || desc.Pool==D3DPOOL_DEFAULT ? findFormat(desc.Format) : memoryFormat(desc.Format);
        if (!format) missingFormat("surface",desc.Format);
        if (!format || (format->palette() && desc.Pool==D3DPOOL_DEFAULT) || ((desc.Usage & D3DUSAGE_RENDERTARGET) && !format->target) || !desc.Width || !desc.Height || desc.Width>LM_MAX_DIM || desc.Height>LM_MAX_DIM) return D3DERR_INVALIDCALL;
        const Shared like{0,uint32_t(desc.Format),desc.Usage,desc.Width,desc.Height,1,1,uint32_t(desc.Type)|uint32_t(desc.MultiSampleType)<<8,0,nullptr};
        Origin from;
        const HRESULT hr=origin(shared,desc.Pool,true,like,from);
        if (FAILED(hr)) return hr;
        auto made=BORN(this,Surface,this,format,desc,lockable,from);
        if (!made) return E_OUTOFMEMORY;
        share(shared,desc.Pool,like,made->id);
        made->AddRef();
        *out=made;
        return D3D_OK;
    }
    HRESULT WINAPI CreateRenderTarget(UINT w,UINT h,D3DFORMAT format,D3DMULTISAMPLE_TYPE samples,DWORD quality,BOOL lockable,
                                      IDirect3DSurface9 **out,HANDLE *shared) override {
        auto f=findFormat(format);
        if (samples && (!samplesOf(samples) || quality || lockable || !f || (f->gpu>=GPU_R32F && f->gpu<=GPU_RGBA32F))) {
            if (out) *out=nullptr;
            return lockable || quality ? D3DERR_INVALIDCALL : D3DERR_NOTAVAILABLE;
        }
        return make({format,D3DRTYPE_SURFACE,D3DUSAGE_RENDERTARGET,D3DPOOL_DEFAULT,samples,0,w,h},lockable,out,shared);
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
        if (!a || !b || !a->id || a->desc.MultiSampleType || !(a->desc.Usage & D3DUSAGE_RENDERTARGET) || b->desc.Pool!=D3DPOOL_SYSTEMMEM || b->locked || a->format!=b->format ||
            a->desc.Width!=b->desc.Width || a->desc.Height!=b->desc.Height) return D3DERR_INVALIDCALL;
        if (lost) return D3DERR_DEVICELOST;
        b->dirty=b->bounds();
        return host.read(a->id,a->level,a->format->gpu,boxOf(a->bounds()),b->at(0,0),b->pitch) ? D3D_OK : D3DERR_DRIVERINTERNALERROR;
    }
    HRESULT WINAPI UpdateSurface(IDirect3DSurface9 *from,const RECT *rect,IDirect3DSurface9 *to,const POINT *point) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        if (!a || !b || a->desc.Pool!=D3DPOOL_SYSTEMMEM || !b->id || b->desc.MultiSampleType || b->format->depth || a->format!=b->format || a->locked || b->locked) return D3DERR_INVALIDCALL;
        const RECT r=rect ? *rect : a->bounds();
        RECT t={0,0,r.right-r.left,r.bottom-r.top};
        if (point) OffsetRect(&t,point->x,point->y);
        if (!a->contains(r) || !b->contains(t) || !a->aligned(r) || !b->aligned(t)) return D3DERR_INVALIDCALL;
        if (b->kept) {
            b->copyRows(a,r,t);
            b->send(t);
        } else uploadPixels(host,b->id,b->level,b->format,boxOf(t),a->at(r.left,r.top),a->pitch);
        return D3D_OK;
    }
    HRESULT WINAPI StretchRect(IDirect3DSurface9 *from,const RECT *fromRect,IDirect3DSurface9 *to,const RECT *toRect,
                               D3DTEXTUREFILTERTYPE filter) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        if (!a || !b || a==b || !a->id || !b->id || filter>D3DTEXF_LINEAR || a->locked || b->locked) return D3DERR_INVALIDCALL;
        const RECT r=fromRect ? *fromRect : a->bounds(), t=toRect ? *toRect : b->bounds();
        if (!a->contains(r) || !b->contains(t)) return D3DERR_INVALIDCALL;
        const Box x=boxOf(r), y=boxOf(t);
        if (a->format->depth || b->format->depth) {
            // Depth only goes over as a whole, between draws, and as it is.
            const auto whole=[](const Box &part,Surface *s) { return !part.x && !part.y && part.width==s->desc.Width && part.height==s->desc.Height; };
            if (scene || a->format!=b->format || !whole(x,a) || !whole(y,b) || x.width!=y.width || x.height!=y.height ||
                samplesOf(a->desc.MultiSampleType)!=samplesOf(b->desc.MultiSampleType)) return D3DERR_INVALIDCALL;
            auto c=host.add<GpuCopy>(GPU_COPY);
            c->source=a->id; c->sourceLevel=0;
            c->target=b->id; c->targetLevel=0;
            c->flags=0;
            c->from=c->to=x;
            return D3D_OK;
        }
        if (a->format==b->format && !b->format->target && !a->texture && !b->texture && a->aligned(r) && b->aligned(t) && x.width==y.width && x.height==y.height) {
            // Nothing draws into these, so the memory of both holds their pixels.
            b->copyRows(a,r,t);
            b->send(t);
            return D3D_OK;
        }
        if (!b->format->target || gpu_blocks(a->format->gpu)) return D3DERR_INVALIDCALL;
        // A plain surface only takes an unscaled copy from another plain surface.
        if (!(b->desc.Usage & D3DUSAGE_RENDERTARGET) &&
            ((a->desc.Usage & D3DUSAGE_RENDERTARGET) || x.width!=y.width || x.height!=y.height)) return D3DERR_INVALIDCALL;
        auto c=host.add<GpuCopy>(GPU_COPY);
        c->source=a->id;
        drawnInto(b);
        c->sourceLevel=a->level;
        c->target=b->id;
        c->targetLevel=b->level;
        c->flags=(filter==D3DTEXF_LINEAR ? GPU_LINEAR : 0)|(a->format->opaque ? GPU_OPAQUE : 0);
        c->from=x;
        c->to=y;
        return D3D_OK;
    }
    // Puts small pictures of one bit for each pixel together, as text is made of letters.
    HRESULT WINAPI ComposeRects(IDirect3DSurface9 *from,IDirect3DSurface9 *to,IDirect3DVertexBuffer9 *parts,UINT count,IDirect3DVertexBuffer9 *places,
                                D3DCOMPOSERECTSOP how,INT right,INT down) override {
        auto a=static_cast<Surface *>(from), b=static_cast<Surface *>(to);
        auto p=static_cast<VertexBuffer *>(parts), q=static_cast<VertexBuffer *>(places);
        if (!extended || !a || !b || a==b || !p || !q || a->locked || b->locked || p->locks || q->locks || how<D3DCOMPOSERECTS_COPY || how>D3DCOMPOSERECTS_NEG ||
            a->format->stored!=GPU_A1 || b->format->stored!=GPU_A1 || !a->texture || !b->texture || !(a->desc.Usage & D3DUSAGE_TEXTAPI) || count>0xffff ||
            count*sizeof(D3DCOMPOSERECTDESTINATION)>q->bytes.size()) return D3DERR_INVALIDCALL;
        p->current();
        q->current();
        auto pieces=reinterpret_cast<const D3DCOMPOSERECTDESC *>(p->bytes.data());
        auto spots=reinterpret_cast<const D3DCOMPOSERECTDESTINATION *>(q->bytes.data());
        for (UINT i=0;i<count;i++) {
            const auto &spot=spots[i];
            if ((spot.SrcRectIndex+1u)*sizeof *pieces>p->bytes.size()) return D3DERR_INVALIDCALL;
            const auto &piece=pieces[spot.SrcRectIndex];
            if (piece.X+piece.Width>int(a->desc.Width) || piece.Y+piece.Height>int(a->desc.Height)) return D3DERR_INVALIDCALL;
            for (int y=0;y<piece.Height;y++) for (int x=0;x<piece.Width;x++) {
                const INT u=spot.X+right+x, v=spot.Y+down+y;
                if (u<0 || v<0 || u>=INT(b->desc.Width) || v>=INT(b->desc.Height)) continue;
                const bool s=*a->at(piece.X+x,piece.Y+y)>>(7-(piece.X+x)%8)&1;
                BYTE &t=*b->at(u,v);
                const BYTE bit=128>>u%8;
                const bool d=t & bit, out=how==D3DCOMPOSERECTS_COPY ? s : how==D3DCOMPOSERECTS_OR ? s || d : how==D3DCOMPOSERECTS_AND ? s && d : d && !s;
                t=out ? t|bit : t & ~bit;
            }
        }
        if (b->id) b->send(b->bounds());
        return D3D_OK;
    }
    // Automatic levels follow the first one.
    static void drawnInto(Surface *s) { if (s && s->texture) s->texture->stale=s->texture->automatic(); }
    void clear(Surface *s,const RECT &r,D3DCOLOR color) {
        drawnInto(s);
        auto c=host.add<GpuClear>(GPU_CLEAR);
        c->id=s->id;
        c->level=s->level;
        c->box=boxOf(r);
        colorOf(color,c->color);
    }
    // Flags are 1 for depth and 2 for stencil.
    void clearDepth(Surface *s,const RECT &r,DWORD flags,float z,DWORD stencil) {
        auto c=host.add<GpuClearDepth>(GPU_CLEAR_DEPTH);
        c->id=s->id;
        c->flags=flags;
        c->box=boxOf(r);
        c->depth=std::min(std::max(z,0.f),1.f);
        c->stencil=stencil;
    }
    HRESULT WINAPI ColorFill(IDirect3DSurface9 *surface,const RECT *rect,D3DCOLOR color) override {
        auto s=static_cast<Surface *>(surface);
        if (!s || !s->id || !s->format->target || s->locked || (rect && !s->contains(*rect))) return D3DERR_INVALIDCALL;
        clear(s,rect ? *rect : s->bounds(),color);
        return D3D_OK;
    }
    HRESULT WINAPI SetRenderTarget(DWORD index,IDirect3DSurface9 *surface) override {
        auto s=static_cast<Surface *>(surface);
        if (index>=4) return D3DERR_INVALIDCALL;
        if (index) {
            if (s && (!(s->desc.Usage & D3DUSAGE_RENDERTARGET) || s->device!=this)) return D3DERR_INVALIDCALL;
            bind(others[index-1],s);
            return D3D_OK;
        }
        if (!s || !(s->desc.Usage & D3DUSAGE_RENDERTARGET) || s->device!=this) return D3DERR_INVALIDCALL;
        setTarget(s);
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderTarget(DWORD index,IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (index>=4) return D3DERR_INVALIDCALL;
        auto held=index ? others[index-1] : target;
        if (!held) return D3DERR_NOTFOUND;
        held->AddRef();
        *out=held;
        return D3D_OK;
    }
    HRESULT WINAPI SetDepthStencilSurface(IDirect3DSurface9 *surface) override {
        auto s=static_cast<Surface *>(surface);
        if (s && !(s->desc.Usage & D3DUSAGE_DEPTHSTENCIL)) return D3DERR_INVALIDCALL;
        bind(depth,s);
        return D3D_OK;
    }
    HRESULT WINAPI CreateDepthStencilSurface(UINT w,UINT h,D3DFORMAT format,D3DMULTISAMPLE_TYPE samples,DWORD quality,BOOL,
                                             IDirect3DSurface9 **out,HANDLE *shared) override {
        if (out) *out=nullptr;
        if (!samplesOf(samples)) return D3DERR_NOTAVAILABLE;
        if (samples && quality) return D3DERR_INVALIDCALL;
        auto f=findFormat(format);
        if (!f || !f->depth) return D3DERR_INVALIDCALL;
        return make({format,D3DRTYPE_SURFACE,D3DUSAGE_DEPTHSTENCIL,D3DPOOL_DEFAULT,samples,0,w,h},f->locks && !samples,out,shared);
    }
    HRESULT WINAPI GetDepthStencilSurface(IDirect3DSurface9 **out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=nullptr;
        if (!depth) return D3DERR_NOTFOUND;
        depth->AddRef();
        *out=depth;
        return D3D_OK;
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
    HRESULT WINAPI Clear(DWORD count,const D3DRECT *rects,DWORD flags,D3DCOLOR color,float z,DWORD stencil) override {
        const DWORD deep=flags & (D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL);
        if (!flags || (flags & ~(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL)) || (deep && !depth) ||
            ((flags & D3DCLEAR_STENCIL) && depth->format->gpu!=GPU_DEPTH_STENCIL)) return D3DERR_INVALIDCALL;
        RECT area={LONG(viewport.X),LONG(viewport.Y),LONG(viewport.X+viewport.Width),LONG(viewport.Y+viewport.Height)}, all=target->bounds();
        if (!IntersectRect(&area,&area,&all)) return D3D_OK;
        if (states[D3DRS_SCISSORTESTENABLE] && !IntersectRect(&area,&area,&scissor)) return D3D_OK;
        auto part=[&](const RECT &r) {
            if (flags & D3DCLEAR_TARGET) {
                clear(target,r,color);
                for (auto o : others) {
                    RECT all, cut;
                    if (o && IntersectRect(&cut,&r,&(all=o->bounds()))) clear(o,cut,color);
                }
            }
            RECT all, cut;
            if (deep && IntersectRect(&cut,&r,&(all=depth->bounds()))) clearDepth(depth,cut,deep>>1,z,stencil);
        };
        if (!rects) part(area);
        else for (DWORD i=0;i<count;i++) {
            RECT r={rects[i].x1,rects[i].y1,rects[i].x2,rects[i].y2};
            if (IntersectRect(&r,&r,&area)) part(r);
        }
        return D3D_OK;
    }
    HRESULT WINAPI SetViewport(const D3DVIEWPORT9 *v) override {
        if (!v) return D3DERR_INVALIDCALL;
        if (record(Kept::Viewport,0,0,v,sizeof *v)) return D3D_OK;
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
        if (record(Kept::Scissor,0,0,r,sizeof *r)) return D3D_OK;
        scissor=*r;
        return D3D_OK;
    }
    HRESULT WINAPI GetScissorRect(RECT *out) override {
        if (!out) return D3DERR_INVALIDCALL;
        *out=scissor;
        return D3D_OK;
    }
    HRESULT WINAPI SetRenderState(D3DRENDERSTATETYPE state,DWORD value) override {
        if (DWORD(state)<std::size(states) && !record(Kept::Render,state,0,&value,4)) states[state]=value;
        return D3D_OK;
    }
    HRESULT WINAPI GetRenderState(D3DRENDERSTATETYPE state,DWORD *out) override {
        if (!out || DWORD(state)>=std::size(states)) return D3DERR_INVALIDCALL;
        *out=states[state];
        return D3D_OK;
    }

    // Keeps a state for the block that is being recorded. False when none is.
    bool record(Kept kind,WORD a,WORD b,const void *data,size_t size,void *object=nullptr) {
        if (!recording) return false;
        auto &i=recording->at(kind,a,b);
        if (size) memcpy(i.words,data,size);
        StateBlock::hold(i,object);
        return true;
    }
    HRESULT WINAPI CreateStateBlock(D3DSTATEBLOCKTYPE,IDirect3DStateBlock9 **) override;
    HRESULT WINAPI BeginStateBlock() override;
    HRESULT WINAPI EndStateBlock(IDirect3DStateBlock9 **) override;
    HRESULT WINAPI CreateQuery(D3DQUERYTYPE,IDirect3DQuery9 **) override;
    HRESULT WINAPI SetCursorProperties(UINT,UINT,IDirect3DSurface9 *) override;
    BOOL WINAPI ShowCursor(BOOL) override;
    HRESULT WINAPI SetLight(DWORD,const D3DLIGHT9 *) override;
    HRESULT WINAPI GetLight(DWORD,D3DLIGHT9 *) override;
    HRESULT WINAPI LightEnable(DWORD,WINBOOL) override;
    HRESULT WINAPI GetLightEnable(DWORD,WINBOOL *) override;
    HRESULT WINAPI SetClipPlane(DWORD,const float *) override;
    HRESULT WINAPI GetClipPlane(DWORD,float *) override;

    // Resources and drawing, at the end of this file
    HRESULT WINAPI CreateTexture(UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DTexture9 **,HANDLE *) override;
    HRESULT WINAPI CreateCubeTexture(UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DCubeTexture9 **,HANDLE *) override;
    HRESULT WINAPI CreateVolumeTexture(UINT,UINT,UINT,UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DVolumeTexture9 **,HANDLE *) override;
    D3DGAMMARAMP gamma;
    void WINAPI SetGammaRamp(UINT chain,DWORD,const D3DGAMMARAMP *ramp) override {
        if (chain || !ramp) return;
        gamma=*ramp;
        sendGamma();
    }
    // A curve only counts in fullscreen, as on Windows.
    bool bent=false;
    void sendGamma() {
        bool plain=true;
        for (int i=0;i<256;i++) plain&=gamma.red[i]==i*257 && gamma.green[i]==i*257 && gamma.blue[i]==i*257;
        const bool on=!plain && chain && !chain->params.Windowed;
        if (!on && !bent) return;
        bent=on;
        auto g=host.add<GpuGamma>(GPU_GAMMA);
        g->on=on;
        static_assert(sizeof g->ramp==sizeof gamma);
        memcpy(g->ramp,&gamma,sizeof gamma);
    }
    HRESULT WINAPI SetStreamSourceFreq(UINT,UINT) override;
    HRESULT WINAPI GetStreamSourceFreq(UINT,UINT *) override;
    D3DCLIPSTATUS9 clipped{0,0xffffffff};
    HRESULT WINAPI SetClipStatus(const D3DCLIPSTATUS9 *s) override { if (!s) return D3DERR_INVALIDCALL; clipped=*s; return D3D_OK; }
    HRESULT WINAPI GetClipStatus(D3DCLIPSTATUS9 *out) override { if (!out) return D3DERR_INVALIDCALL; *out=clipped; return D3D_OK; }
    struct Palette { std::vector<PALETTEENTRY> second; uint32_t version; };
    std::map<UINT,Palette> palettes;
    UINT palette=0;
    uint32_t paletteVersions=0;
    void dye(Sampled *t) {
        static const std::vector<PALETTEENTRY> white(256,PALETTEENTRY{255,255,255,255});
        auto found=palettes.find(palette);
        const uint32_t version=found==palettes.end() ? 0 : found->second.version;
        if (t->dyed==version) return;
        t->dye(found==palettes.end() ? white.data() : found->second.second.data());
        t->dyed=version;
    }
    HRESULT WINAPI SetPaletteEntries(UINT number,const PALETTEENTRY *from) override {
        if (!from || number>65535) return D3DERR_INVALIDCALL;
        palettes[number]={std::vector<PALETTEENTRY>(from,from+256),++paletteVersions};
        return D3D_OK;
    }
    HRESULT WINAPI GetPaletteEntries(UINT number,PALETTEENTRY *out) override {
        if (out) for (auto &p : palettes) if (p.first==number) { std::copy(p.second.second.begin(),p.second.second.end(),out); return D3D_OK; }
        return D3DERR_INVALIDCALL;
    }
    HRESULT WINAPI SetCurrentTexturePalette(UINT number) override { if (number>65535) return D3DERR_INVALIDCALL; palette=number; return D3D_OK; }
    HRESULT WINAPI GetCurrentTexturePalette(UINT *out) override { if (!out) return D3DERR_INVALIDCALL; *out=palette; return D3D_OK; }
    // Rounded triangles work, but they are slow and no later card had them. They are not reported, so that programs
    // only use them when they do not ask.
    float patches=0;
    struct Patch {
        bool triangle=false;
        D3DRECTPATCH_INFO rect{};
        D3DTRIPATCH_INFO tri{};
        float segments[4]={};
        std::vector<BYTE> methods;
        Mesh points, mesh; // What the program gave, and what is drawn
    };
    std::map<UINT,Patch> patchCache;
    HRESULT drawMesh(const Mesh &);
    HRESULT drawPatch(UINT,const float *,const D3DRECTPATCH_INFO *,const D3DTRIPATCH_INFO *,bool triangle);
    HRESULT WINAPI DrawRectPatch(UINT,const float *,const D3DRECTPATCH_INFO *) override;
    HRESULT WINAPI DrawTriPatch(UINT,const float *,const D3DTRIPATCH_INFO *) override;
    HRESULT WINAPI DeletePatch(UINT) override;
    bool unwrapped=false; // The draw has gone through wrappedDraw
    DWORD keyedStages=0; // Textures with a color key, and whether lights fade as before Direct3D 7, see coreOld
    bool oldLights=false;
    const DWORD *stipple=nullptr; // A pattern of 32 rows, or none
    bool stippledAlpha=false;
    float stretch[2]={1,1}; // From the pixels that the program counts in to those of the target, see coreStretch
    HRESULT WINAPI SetNPatchMode(float n) override { patches=n; return D3D_OK; }
    float WINAPI GetNPatchMode() override { return patches; }
    HRESULT WINAPI GetRasterStatus(UINT index,D3DRASTER_STATUS *out) override { return index || !chain ? D3DERR_INVALIDCALL : chain->GetRasterStatus(out); }
    HRESULT WINAPI GetFrontBufferData(UINT index,IDirect3DSurface9 *to) override { return index || !chain ? D3DERR_INVALIDCALL : chain->GetFrontBufferData(to); }
    void WINAPI GetGammaRamp(UINT chain,D3DGAMMARAMP *out) override { if (!chain && out) *out=gamma; }
    HRESULT WINAPI CreateVertexBuffer(UINT,DWORD,DWORD,D3DPOOL,IDirect3DVertexBuffer9 **,HANDLE *) override;
    HRESULT WINAPI CreateIndexBuffer(UINT,DWORD,D3DFORMAT,D3DPOOL,IDirect3DIndexBuffer9 **,HANDLE *) override;
    HRESULT WINAPI UpdateTexture(IDirect3DBaseTexture9 *,IDirect3DBaseTexture9 *) override;
    HRESULT WINAPI CreateVertexDeclaration(const D3DVERTEXELEMENT9 *,IDirect3DVertexDeclaration9 **) override;
    HRESULT WINAPI SetVertexDeclaration(IDirect3DVertexDeclaration9 *) override;
    HRESULT WINAPI GetVertexDeclaration(IDirect3DVertexDeclaration9 **) override;
    HRESULT WINAPI SetFVF(DWORD) override;
    HRESULT WINAPI GetFVF(DWORD *) override;
    HRESULT WINAPI SetStreamSource(UINT,IDirect3DVertexBuffer9 *,UINT,UINT) override;
    HRESULT WINAPI GetStreamSource(UINT,IDirect3DVertexBuffer9 **,UINT *,UINT *) override;
    HRESULT WINAPI SetIndices(IDirect3DIndexBuffer9 *) override;
    HRESULT WINAPI GetIndices(IDirect3DIndexBuffer9 **) override;
    HRESULT WINAPI SetTexture(DWORD,IDirect3DBaseTexture9 *) override;
    HRESULT WINAPI GetTexture(DWORD,IDirect3DBaseTexture9 **) override;
    HRESULT WINAPI SetTextureStageState(DWORD,D3DTEXTURESTAGESTATETYPE,DWORD) override;
    HRESULT WINAPI GetTextureStageState(DWORD,D3DTEXTURESTAGESTATETYPE,DWORD *) override;
    HRESULT WINAPI SetSamplerState(DWORD,D3DSAMPLERSTATETYPE,DWORD) override;
    HRESULT WINAPI GetSamplerState(DWORD,D3DSAMPLERSTATETYPE,DWORD *) override;
    HRESULT WINAPI SetTransform(D3DTRANSFORMSTATETYPE,const D3DMATRIX *) override;
    HRESULT WINAPI GetTransform(D3DTRANSFORMSTATETYPE,D3DMATRIX *) override;
    HRESULT WINAPI MultiplyTransform(D3DTRANSFORMSTATETYPE,const D3DMATRIX *) override;
    HRESULT WINAPI SetMaterial(const D3DMATERIAL9 *) override;
    HRESULT WINAPI GetMaterial(D3DMATERIAL9 *) override;
    HRESULT WINAPI ValidateDevice(DWORD *) override;
    HRESULT WINAPI DrawPrimitive(D3DPRIMITIVETYPE,UINT,UINT) override;
    HRESULT WINAPI DrawIndexedPrimitive(D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT) override;
    HRESULT WINAPI DrawPrimitiveUP(D3DPRIMITIVETYPE,UINT,const void *,UINT) override;
    HRESULT WINAPI DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE,UINT,UINT,UINT,const void *,D3DFORMAT,const void *,UINT) override;
    HRESULT WINAPI CreateVertexShader(const DWORD *,IDirect3DVertexShader9 **) override;
    HRESULT WINAPI SetVertexShader(IDirect3DVertexShader9 *) override;
    HRESULT WINAPI GetVertexShader(IDirect3DVertexShader9 **) override;
    HRESULT WINAPI SetVertexShaderConstantF(UINT first,const float *data,UINT count) override { return setFloats(0,first,data,count); }
    HRESULT WINAPI GetVertexShaderConstantF(UINT first,float *out,UINT count) override { return getFloats(0,first,out,count); }
    HRESULT WINAPI SetVertexShaderConstantI(UINT first,const int *data,UINT count) override { return setIntegers(0,first,data,count); }
    HRESULT WINAPI GetVertexShaderConstantI(UINT first,int *out,UINT count) override { return getIntegers(0,first,out,count); }
    HRESULT WINAPI SetVertexShaderConstantB(UINT first,const WINBOOL *data,UINT count) override { return setFlags(0,first,data,count); }
    HRESULT WINAPI GetVertexShaderConstantB(UINT first,WINBOOL *out,UINT count) override { return getFlags(0,first,out,count); }
    HRESULT WINAPI CreatePixelShader(const DWORD *,IDirect3DPixelShader9 **) override;
    HRESULT WINAPI SetPixelShader(IDirect3DPixelShader9 *) override;
    HRESULT WINAPI GetPixelShader(IDirect3DPixelShader9 **) override;
    HRESULT WINAPI SetPixelShaderConstantF(UINT first,const float *data,UINT count) override { return setFloats(1,first,data,count); }
    HRESULT WINAPI GetPixelShaderConstantF(UINT first,float *out,UINT count) override { return getFloats(1,first,out,count); }
    HRESULT WINAPI SetPixelShaderConstantI(UINT first,const int *data,UINT count) override { return setIntegers(1,first,data,count); }
    HRESULT WINAPI GetPixelShaderConstantI(UINT first,int *out,UINT count) override { return getIntegers(1,first,out,count); }
    HRESULT WINAPI SetPixelShaderConstantB(UINT first,const WINBOOL *data,UINT count) override { return setFlags(1,first,data,count); }
    HRESULT WINAPI GetPixelShaderConstantB(UINT first,WINBOOL *out,UINT count) override { return getFlags(1,first,out,count); }
    HRESULT setFloats(int stage,UINT first,const float *data,UINT count);
    HRESULT getFloats(int stage,UINT first,float *out,UINT count);
    HRESULT setIntegers(int stage,UINT first,const int *data,UINT count);
    HRESULT getIntegers(int stage,UINT first,int *out,UINT count);
    HRESULT setFlags(int stage,UINT first,const WINBOOL *data,UINT count);
    HRESULT getFlags(int stage,UINT first,WINBOOL *out,UINT count);
    void sendConstants(int stage,uint32_t rows);
    // Vertices or indices that come with the call. Empty ones are taken from the buffers.
    struct Inline { const void *vertices; UINT vertexBytes, stride; const void *indices; UINT indexBytes; };
    HRESULT draw(D3DPRIMITIVETYPE,UINT first,UINT count,INT base,UINT indexSize,const Inline &);
    bool fill(GpuDraw &,const Inline &,bool shown=true);
    bool roundedDraw(D3DPRIMITIVETYPE,UINT first,UINT count,INT base,UINT indexSize,const Inline &,HRESULT &);
    bool dashed(D3DPRIMITIVETYPE) const;
    bool wrappedDraw(D3DPRIMITIVETYPE,UINT first,UINT count,INT base,UINT indexSize,const Inline &,HRESULT &);
    void traceDraw(const GpuDraw &,bool visible);
    void sendLighting(const GpuDraw &);
    void sendState(const GpuDraw &);
    D3DMATRIX world(const GpuDraw &) const;
    HRESULT WINAPI ProcessVertices(UINT,UINT,UINT,IDirect3DVertexBuffer9 *,IDirect3DVertexDeclaration9 *,DWORD) override;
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

Surface::Surface(Device *owner,const Format *f,const D3DSURFACE_DESC &d,bool canLock,const Origin &from)
    : Child(owner), format(f), desc(d), kept(d.Pool!=D3DPOOL_DEFAULT || !(f->target || f->depth)), pitch(from.memory ? tightRow(f,d.Width) : gpu_row(f->memory(),d.Width)),
      given(static_cast<BYTE *>(from.memory)), lockable(canLock) {
    if (given) return;
    if (kept) memory.resize(pitch*gpu_rows(f->gpu,desc.Height));
    if ((id=from.id)) return;
    if (d.Pool==D3DPOOL_DEFAULT) {
        id=Host::newId();
        device->host.create(id,format->gpu,desc.Width,desc.Height,1,std::max(samplesOf(desc.MultiSampleType),1u));
        // The program sees new surfaces as black. Metal leaves them undefined.
        if (f->target) device->clear(this,bounds(),0);
        if (f->depth) device->clearDepth(this,bounds(),f->gpu==GPU_DEPTH_STENCIL ? 3 : 1,1,0);
        if (kept) send(bounds());
    }
}
Surface::Surface(Device *owner,Sampled *whole,const Format *f,const D3DSURFACE_DESC &d,uint32_t number,uint32_t which,void *memoryOfProgram)
    : Child(owner), format(f), desc(d), id(number), texture(whole), level(which),
      kept(d.Pool!=D3DPOOL_DEFAULT || (d.Usage & D3DUSAGE_DYNAMIC) || f->palette()), pitch(memoryOfProgram ? tightRow(f,d.Width) : gpu_row(f->memory(),d.Width)),
      given(static_cast<BYTE *>(memoryOfProgram)), lockable(d.Pool!=D3DPOOL_DEFAULT || (d.Usage & D3DUSAGE_DYNAMIC)) {
    if (kept && !given) memory.resize(pitch*gpu_rows(f->gpu,desc.Height));
}
Surface::~Surface() {
    if (id && !texture && Shared::drop(id)) device->host.destroy(id);
}
ULONG WINAPI Surface::AddRef() { return texture ? texture->com()->AddRef() : Child::AddRef(); }
ULONG WINAPI Surface::Release() { return texture ? texture->com()->Release() : Child::Release(); }
void Surface::use() { texture ? texture->use() : Child::use(); }
void Surface::unuse() { texture ? texture->unuse() : Child::unuse(); }
HRESULT WINAPI Surface::GetContainer(REFIID wanted,void **out) {
    if (!out) return D3DERR_INVALIDCALL;
    return texture ? texture->com()->QueryInterface(wanted,out) : container ? container->QueryInterface(wanted,out) : device->QueryInterface(wanted,out);
}
// Depth is a float on the Metal side. Programs see the numbers of their format.
void Surface::send(const RECT &r) {
    if (format->palette()) { texture->dyed=~0u; return; } // The next draw converts it
    if (!format->depth || !format->stored) return uploadPixels(device->host,id,level,format,boxOf(r),at(r.left,r.top),pitch);
    const LONG w=r.right-r.left, h=r.bottom-r.top;
    std::vector<float> rows(size_t(w)*h);
    for (LONG y=0;y<h;y++) for (LONG x=0;x<w;x++) {
        const BYTE *p=at(r.left+x,r.top+y);
        rows[y*w+x]=format->stored==GPU_D16 ? float(*reinterpret_cast<const WORD *>(p))/65535 : float(*reinterpret_cast<const DWORD *>(p)/4294967295.0);
    }
    device->host.upload(id,level,GPU_DEPTH,boxOf(r),reinterpret_cast<BYTE *>(rows.data()),w*4);
}
bool Surface::fetch(const RECT &r) {
    if (!format->depth || !format->stored) return device->host.read(id,level,format->gpu,boxOf(r),at(r.left,r.top),pitch);
    const LONG w=r.right-r.left, h=r.bottom-r.top;
    std::vector<float> rows(size_t(w)*h);
    if (!device->host.read(id,level,GPU_DEPTH,boxOf(r),reinterpret_cast<BYTE *>(rows.data()),w*4)) return false;
    for (LONG y=0;y<h;y++) for (LONG x=0;x<w;x++) {
        BYTE *p=at(r.left+x,r.top+y);
        const double z=std::min(std::max(rows[y*w+x],0.f),1.f);
        if (format->stored==GPU_D16) *reinterpret_cast<WORD *>(p)=WORD(z*65535+0.5);
        else *reinterpret_cast<DWORD *>(p)=DWORD(z*4294967295.0+0.5);
    }
    return true;
}
static void dyeRows(const Format *format,const PALETTEENTRY *colors,const BYTE *from,LONG pitch,UINT w,UINT h,std::vector<DWORD> &out) {
    out.resize(size_t(w)*h);
    const bool alpha=format->stored==GPU_A8P8;
    for (UINT y=0;y<h;y++) for (UINT x=0;x<w;x++) {
        const BYTE *p=from+LONG(y)*pitch+x*(alpha ? 2 : 1);
        if (format->stored==GPU_A1) {
            out[size_t(y)*w+x]=from[LONG(y)*pitch+x/8]>>(7-x%8)&1 ? 0xff000000 : 0;
            continue;
        }
        const PALETTEENTRY &c=colors[p[0]];
        out[size_t(y)*w+x]=DWORD(alpha ? p[1] : c.peFlags)<<24|DWORD(c.peRed)<<16|DWORD(c.peGreen)<<8|c.peBlue;
    }
}
void Surface::dye(const PALETTEENTRY *colors) {
    std::vector<DWORD> out;
    dyeRows(format,colors,base(),pitch,desc.Width,desc.Height,out);
    device->host.upload(id,level,GPU_BGRA8,boxOf(bounds()),reinterpret_cast<BYTE *>(out.data()),desc.Width*4);
}
void Surface::take(Surface *s,const RECT &r) {
    if (IsRectEmpty(&r)) return;
    if (kept) copyRows(s,r,r);
    if (format->palette()) send(r);
    else uploadPixels(device->host,id,level,format,boxOf(r),s->at(r.left,r.top),s->pitch);
}
HRESULT WINAPI Surface::LockRect(D3DLOCKED_RECT *out,const RECT *rect,DWORD flags) {
    if (!out) return D3DERR_INVALIDCALL;
    *out={};
    const RECT r=rect ? *rect : bounds();
    if (locked || !lockable || !contains(r) || !aligned(r)) return D3DERR_INVALIDCALL;
    if (!kept) {
        memory.resize(pitch*gpu_rows(format->gpu,desc.Height));
        if (!fetch(r)) return D3DERR_DRIVERINTERNALERROR;
    }
    held=r;
    write=!(flags & D3DLOCK_READONLY);
    silent=texture && (flags & D3DLOCK_NO_DIRTY_UPDATE);
    locked=true;
    *out={INT(pitch),at(r.left,r.top)};
    return D3D_OK;
}
HRESULT WINAPI Surface::UnlockRect() {
    if (!locked) return D3DERR_INVALIDCALL;
    locked=false;
    if (texture && write) texture->stale=texture->automatic();
    if (id && write && !(silent && texture->waits())) send(held);
    if (write && !silent && desc.Pool==D3DPOOL_SYSTEMMEM) UnionRect(&dirty,&dirty,&held);
    if (!kept) std::vector<BYTE>().swap(memory);
    return D3D_OK;
}

// GDI draws into a bitmap of its own. The pixels travel through a lock on both ways.
HRESULT WINAPI Surface::GetDC(HDC *out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    const auto f=desc.Format;
    if (paper || (f!=D3DFMT_X8R8G8B8 && f!=D3DFMT_A8R8G8B8 && f!=D3DFMT_R5G6B5 && f!=D3DFMT_X1R5G5B5)) return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT l;
    HRESULT hr=LockRect(&l,nullptr,0);
    if (FAILED(hr)) return hr;
    struct { BITMAPINFOHEADER head; DWORD masks[3]; } info{};
    const bool deep=gpu_pixel_bytes(format->gpu)==4;
    info.head={sizeof info.head,LONG(desc.Width),-LONG(desc.Height),1,WORD(deep ? 32 : 16),BI_BITFIELDS,0,0,0,0,0};
    const DWORD masks[3][3]={{0xff0000,0xff00,0xff},{0xf800,0x7e0,0x1f},{0x7c00,0x3e0,0x1f}};
    memcpy(info.masks,masks[deep ? 0 : f==D3DFMT_R5G6B5 ? 1 : 2],12);
    void *bits=nullptr;
    paper=CreateCompatibleDC(nullptr);
    bitmap=paper ? CreateDIBSection(paper,reinterpret_cast<BITMAPINFO *>(&info),DIB_RGB_COLORS,&bits,nullptr,0) : nullptr;
    if (!bitmap) {
        if (paper) DeleteDC(paper);
        paper=nullptr;
        write=false;
        UnlockRect();
        return E_OUTOFMEMORY;
    }
    // Rows of both are padded to four bytes.
    memcpy(bits,l.pBits,size_t(l.Pitch)*desc.Height);
    blank=SelectObject(paper,bitmap);
    *out=paper;
    return D3D_OK;
}
HRESULT WINAPI Surface::ReleaseDC(HDC dc) {
    if (!paper || dc!=paper) return D3DERR_INVALIDCALL;
    GdiFlush();
    DIBSECTION d;
    GetObjectA(bitmap,sizeof d,&d);
    memcpy(at(0,0),d.dsBm.bmBits,size_t(pitch)*desc.Height);
    SelectObject(paper,blank);
    DeleteObject(bitmap);
    DeleteDC(paper);
    paper=nullptr;
    return UnlockRect();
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
bool SwapChain::extended() const { return device->extended; }
HRESULT WINAPI SwapChain::GetDisplayModeEx(D3DDISPLAYMODEEX *out,D3DDISPLAYROTATION *turned) {
    D3DDISPLAYMODE m;
    if (!out && !turned) return D3DERR_INVALIDCALL;
    HRESULT hr=GetDisplayMode(&m);
    if (FAILED(hr)) return hr;
    if (out) *out=longer(m);
    if (turned) *turned=D3DDISPLAYROTATION_IDENTITY;
    return D3D_OK;
}
// The line that the display draws now, worked out from the time. Programs only use it to wait.
HRESULT WINAPI SwapChain::GetRasterStatus(D3DRASTER_STATUS *out) {
    if (!out) return D3DERR_INVALIDCALL;
    LARGE_INTEGER rate, now;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&now);
    const LONGLONG step=rate.QuadPart/std::max<DWORD>(desktopRate(),1), lines=params.Windowed ? GetSystemMetrics(SM_CYSCREEN) : params.BackBufferHeight;
    const LONGLONG line=now.QuadPart%step*(lines+lines/20)/step;
    out->InVBlank=line>=lines;
    out->ScanLine=out->InVBlank ? 0 : UINT(line);
    return D3D_OK;
}
// The picture that was shown last, at the place of the window. The rest of the desktop stays black.
HRESULT WINAPI SwapChain::GetFrontBufferData(IDirect3DSurface9 *to) {
    auto s=static_cast<Surface *>(to);
    if (!s || s->desc.Pool!=D3DPOOL_SYSTEMMEM || s->desc.Format!=D3DFMT_A8R8G8B8 || s->locked) return D3DERR_INVALIDCALL;
    Surface *last=buffers[params.SwapEffect==D3DSWAPEFFECT_COPY ? 0 : buffers.size()-1];
    IDirect3DSurface9 *plain, *copy;
    HRESULT hr=device->CreateRenderTarget(last->desc.Width,last->desc.Height,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&plain,nullptr);
    if (FAILED(hr)) return hr;
    hr=device->CreateOffscreenPlainSurface(last->desc.Width,last->desc.Height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,nullptr);
    if (SUCCEEDED(hr)) hr=device->StretchRect(last,nullptr,plain,nullptr,D3DTEXF_NONE);
    if (SUCCEEDED(hr)) hr=device->GetRenderTargetData(plain,copy);
    if (SUCCEEDED(hr)) {
        auto from=static_cast<Surface *>(copy);
        POINT corner={0,0};
        if (params.Windowed) ClientToScreen(params.hDeviceWindow,&corner);
        std::fill(s->memory.begin(),s->memory.end(),0);
        for (LONG y=0;y<LONG(from->desc.Height);y++) for (LONG x=0;x<LONG(from->desc.Width);x++) {
            const LONG u=x+corner.x, v=y+corner.y;
            if (u>=0 && v>=0 && u<LONG(s->desc.Width) && v<LONG(s->desc.Height)) memcpy(s->at(u,v),from->at(x,y),4);
        }
    }
    if (copy) copy->Release();
    plain->Release();
    return hr;
}
HRESULT WINAPI SwapChain::Present(const RECT *from,const RECT *to,HWND window,const RGNDATA *,DWORD flags) {
    if (device->scene || (flags & ~DWORD(D3DPRESENT_LINEAR_CONTENT|D3DPRESENT_DONOTWAIT|PRESENT_DONOTFLIP|PRESENT_FORCEIMMEDIATE))) return D3DERR_INVALIDCALL;
    if (device->extended && device->away()) return device->host.flush() ? S_PRESENT_OCCLUDED : D3DERR_DEVICEHUNG;
    if (device->lost |= !device->extended && device->away()) return device->away() ? D3DERR_DEVICELOST : D3DERR_DEVICENOTRESET;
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
    const Box place=p->to; // The flush below takes the message away
    const UINT interval=params.PresentationInterval;
    p->interval=interval==D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : interval==D3DPRESENT_INTERVAL_TWO ? 2 :
                interval==D3DPRESENT_INTERVAL_THREE ? 3 : interval==D3DPRESENT_INTERVAL_FOUR ? 4 : 1;
    if (flags & PRESENT_FORCEIMMEDIATE) p->interval=0;
    p->linear=!!(flags & D3DPRESENT_LINEAR_CONTENT);
    this->shown++;
    device->host.window=window;
    const bool ok=device->host.flush();
    // The back buffers move up. What was shown comes last.
    if (params.SwapEffect!=D3DSWAPEFFECT_COPY) for (size_t i=1;i<buffers.size();i++) std::swap(buffers[i-1]->id,buffers[i]->id);
    if (ok && !params.Windowed) {
        pointer::enter(window,params.BackBufferWidth,params.BackBufferHeight);
        // The pointer reaches the whole picture, but not the black bars beside it.
        full.confine(RECT{LONG(place.x),LONG(place.y),LONG(place.x+place.width),LONG(place.y+place.height)});
    }
    return ok ? D3D_OK : D3DERR_DRIVERINTERNALERROR;
}

HRESULT WINAPI Direct3D::CreateDevice(UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS *p,IDirect3DDevice9 **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    const DWORD processing=flags & (D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MIXED_VERTEXPROCESSING);
    if (adapter || !p || !processing || (processing & (processing-1))) return D3DERR_INVALIDCALL;
    if (type!=D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
    if (!focus && (!p->Windowed || !p->hDeviceWindow)) return D3DERR_INVALIDCALL;
    const D3DDEVICE_CREATION_PARAMETERS how{adapter,type,focus,flags};
    Device *made=flags & D3DCREATE_MULTITHREADED ? new(std::nothrow) Direct3DDevice9ExGuard<Device>(this,how) : new(std::nothrow) Device(this,how);
    if (!made) return E_OUTOFMEMORY;
    HRESULT hr=made->host.open() ? made->start(p) : D3DERR_NOTAVAILABLE;
    // A depth buffer that comes with the device is used from the start.
    if (SUCCEEDED(hr)) made->states[D3DRS_ZENABLE]=made->depth ? D3DZB_TRUE : D3DZB_FALSE;
    if (FAILED(hr)) made->Release();
    else *out=made;
    return hr;
}

HRESULT WINAPI Direct3D::CreateDeviceEx(UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS *p,D3DDISPLAYMODEEX *mode,
                                         IDirect3DDevice9Ex **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=nullptr;
    if (!agrees(p,mode)) return D3DERR_INVALIDCALL;
    IDirect3DDevice9 *made=nullptr;
    HRESULT hr=CreateDevice(adapter,type,focus,flags,p,&made);
    *out=static_cast<IDirect3DDevice9Ex *>(made);
    return hr;
}

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT version) {
    // The debug runtime sets the top bit.
    return (version & 0x7fffffff)>D3D_SDK_VERSION ? nullptr : new(std::nothrow) Direct3D(false);
}
extern "C" HRESULT WINAPI Direct3DCreate9Ex(UINT version,IDirect3D9Ex **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out=(version & 0x7fffffff)>D3D_SDK_VERSION ? nullptr : new(std::nothrow) Direct3D(true);
    return *out ? D3D_OK : D3DERR_NOTAVAILABLE;
}
extern "C" int WINAPI D3DPERF_BeginEvent(D3DCOLOR,LPCWSTR) { return -1; }
extern "C" int WINAPI D3DPERF_EndEvent() { return -1; }
extern "C" DWORD WINAPI D3DPERF_GetStatus() { return 0; }
extern "C" BOOL WINAPI D3DPERF_QueryRepeatFrame() { return FALSE; }
extern "C" void WINAPI D3DPERF_SetMarker(D3DCOLOR,LPCWSTR) {}
extern "C" void WINAPI D3DPERF_SetOptions(DWORD) {}
extern "C" void WINAPI D3DPERF_SetRegion(D3DCOLOR,LPCWSTR) {}
#include "drawing.inc"
#include "curves.inc"

// For DirectDraw, whose surfaces keep their pixels in its own memory
bool corePut(void *surface,const void *bits,LONG pitch) {
    auto s=static_cast<Surface *>(static_cast<IDirect3DSurface9 *>(surface));
    uploadPixels(s->device->host,s->id,s->level,s->format,boxOf(s->bounds()),static_cast<const BYTE *>(bits),pitch);
    return true;
}
// Sends everything drawn so far and names the texture that has it, or gives zero.
DWORD coreShown(void *surface) {
    auto s=static_cast<Surface *>(static_cast<IDirect3DSurface9 *>(surface));
    return !s->level && s->device->host.flush() ? s->id : 0;
}
bool coreGet(void *surface,void *bits,LONG pitch) {
    auto s=static_cast<Surface *>(static_cast<IDirect3DSurface9 *>(surface));
    return s->device->host.read(s->id,s->level,s->format->gpu,boxOf(s->bounds()),static_cast<BYTE *>(bits),pitch);
}
// Early programs can count in pixels of a window that is larger than their picture.
void coreStretch(void *device,float x,float y) {
    auto d=static_cast<Device *>(static_cast<IDirect3DDevice9 *>(device));
    d->stretch[0]=x;
    d->stretch[1]=y;
}
void coreOld(void *device,DWORD keys,bool lights,const DWORD *stipple,bool stippledAlpha) {
    auto d=static_cast<Device *>(static_cast<IDirect3DDevice9 *>(device));
    d->keyedStages=keys;
    d->oldLights=lights;
    d->stipple=stipple;
    d->stippledAlpha=stippledAlpha;
}
bool coreFillDepth(void *surface,const RECT &area,float depth,DWORD stencil,DWORD flags) {
    auto s=static_cast<Surface *>(static_cast<IDirect3DSurface9 *>(surface));
    auto c=s->device->host.add<GpuClearDepth>(GPU_CLEAR_DEPTH);
    c->id=s->id;
    c->flags=flags;
    c->box=boxOf(area);
    c->depth=depth;
    c->stencil=stencil;
    return true;
}
