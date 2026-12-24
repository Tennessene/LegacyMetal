#include <windows.h>
#include <ddraw.h>
#define DIRECT3D_VERSION 0x0700
#include <d3d.h>
#include <cmath>
#include <map>
#include <new>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstdio>
#include <cstddef>
#include <iterator>
#include <type_traits>
#include "../../bridge/frame.h"
#include "../../bridge/unix.h"
#include "../classic.h"
#include "fullscreen.h"
#include "blocks.h"
#undef __CRT_UUID_DECL
#define __CRT_UUID_DECL(...)
#undef D3D_SDK_VERSION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpragmas"
namespace nine {
#include <d3d9.h>
}
#pragma GCC diagnostic pop
// Early Direct3D stands on the core of Direct3D 9. These reach its surfaces without a copy in between.
extern bool linePatterns;
bool corePut(void *surface,const void *bits,LONG pitch);
bool coreGet(void *surface,void *bits,LONG pitch);
void coreStretch(void *device,float x,float y);
DWORD coreShown(void *surface);
void coreOld(void *device,DWORD keys,bool lights,const DWORD *stipple,bool stippledAlpha);
bool coreFillDepth(void *surface,const RECT &area,float depth,DWORD stencil,DWORD flags);

// As a Wine builtin this DLL reaches Metal through its own Unix library. As a native
// game-local DLL it needs the separate builtin legacymetal.dll.
extern "C" IMAGE_DOS_HEADER __ImageBase;
// The core has classes of the same names. These here stay in this file.
namespace {
#include "modes.h"
UnixLibrary ownLibrary;
static LONG WINAPI ownCall(Frame *f) { return (*ownLibrary.dispatch)(ownLibrary.handle,0,f); }

// Each class has one COM identity. No extra virtual methods in SDK vtables.
// One lock for every call that reads or changes something shared. Only programs that say so call from several
// threads, and those of Direct3D 1 to 3, which had no way to say it. Others never take it. Calls that wait for
// the display or change it stay outside, because another thread may have to answer them.
struct Hold {
    static inline volatile LONG needed=0;
    static CRITICAL_SECTION &section() {
        static struct Made { CRITICAL_SECTION value; Made() { InitializeCriticalSection(&value); } } made;
        return made.value;
    }
    const bool held=needed;
    Hold() { if (held) EnterCriticalSection(&section()); }
    ~Hold() { if (held) LeaveCriticalSection(&section()); }
    Hold(const Hold &)=delete;
};
template<class Derived, class Interface, const IID *iid>
struct Object : Interface {
    LONG refs = 1;
    HRESULT WINAPI QueryInterface(REFIID id, void **out) override { Hold turn;
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != *iid) return E_NOINTERFACE;
        *out = static_cast<Interface *>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override { Hold turn;
        ULONG count = InterlockedDecrement(&refs);
        if (!count) delete static_cast<Derived *>(this);
        return count;
    }
};

static void unknownInterface(const char *object,REFIID id) {
    static LONG seen;
    if (InterlockedIncrement(&seen)<=8)
        std::fprintf(stderr,"LegacyMetal unsupported %s interface %08lx\n",object,(unsigned long)id.Data1);
}

#define STUB(method, ...) HRESULT WINAPI method(__VA_ARGS__) override { Hold turn; \
    static LONG seen; \
    if (!InterlockedExchange(&seen,1)) std::fprintf(stderr,"LegacyMetal unsupported %s\n",#method); \
    return DDERR_UNSUPPORTED; }

// Name the first rejected use at each call site. Later repeats stay quiet.
#define REJECT(what, value) do { \
    static LONG seen; \
    if (!InterlockedExchange(&seen,1)) \
        std::fprintf(stderr,"LegacyMetal unsupported %s %08lx\n",what,(unsigned long)(value)); \
    return DDERR_UNSUPPORTED; } while (0)

#include "versions.h"

struct Clipper final : Object<Clipper,IDirectDrawClipper,&IID_IDirectDrawClipper> {
    HWND hwnd = nullptr;
    bool changed = false;
    HRGN previous = nullptr;
    ~Clipper() { if (previous) DeleteObject(previous); }

    HRESULT WINAPI SetHWnd(DWORD flags, HWND window) override { Hold turn;
        if (flags || (window && !IsWindow(window))) return DDERR_INVALIDPARAMS;
        if (hwnd != window) {
            changed = true;
            if (previous) DeleteObject(previous);
            previous = nullptr;
        }
        hwnd = window;
        return DD_OK;
    }
    HRESULT WINAPI GetHWnd(HWND *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out = hwnd;
        return DD_OK;
    }
    // Explicit RGNDATA contains horizontal bands of sorted, disjoint rectangles.
    std::unique_ptr<RECT[]> regions;
    DWORD count = 0;
    bool hasList = false;

    HRESULT WINAPI SetClipList(RGNDATA *data, DWORD flags) override { Hold turn;
        if (hwnd) return DDERR_CLIPPERISUSINGHWND;
        if (flags) return DDERR_INVALIDPARAMS;
        if (!data) {
            changed |= hasList;
            regions.reset();
            count = 0;
            hasList = false;
            return DD_OK;
        }
        const auto &h = data->rdh;
        if (h.dwSize != sizeof h || h.iType != RDH_RECTANGLES ||
            h.nCount > (MAXDWORD-sizeof h)/sizeof(RECT) ||
            h.nRgnSize < h.nCount*sizeof(RECT)) return DDERR_INVALIDPARAMS;
        auto copy = std::unique_ptr<RECT[]>(new(std::nothrow) RECT[h.nCount]);
        if (!copy) return DDERR_OUTOFMEMORY;
        memcpy(copy.get(),data->Buffer,h.nCount*sizeof(RECT));
        for (DWORD i=0;i<h.nCount;i++) {
            const RECT &r = copy[i];
            if (IsRectEmpty(&r)) return DDERR_INVALIDPARAMS;
            if (!i) continue;
            const RECT &prev = copy[i-1];
            if (r.top < prev.bottom &&
                (r.top!=prev.top || r.bottom!=prev.bottom || r.left<prev.right))
                return DDERR_INVALIDPARAMS;
        }
        changed |= !hasList || count != h.nCount ||
                   (count && memcmp(regions.get(),copy.get(),count*sizeof(RECT)) != 0);
        regions = std::move(copy);
        count = h.nCount;
        hasList = true;
        return DD_OK;
    }
    HRESULT captureWindow(HRGN &region) {
        if (!IsWindow(hwnd)) return DDERR_INVALIDPARAMS;
        HDC dc=GetDCEx(hwnd,nullptr,DCX_CACHE|DCX_CLIPSIBLINGS|DCX_CLIPCHILDREN);
        if (!dc) return DDERR_GENERIC;
        region=CreateRectRgn(0,0,0,0);
        bool ok=region && GetRandomRgn(dc,region,SYSRGN)==1;
        ReleaseDC(hwnd,dc);
        if (!region) return DDERR_OUTOFMEMORY;
        if (!ok) {
            DeleteObject(region);
            return DDERR_GENERIC;
        }
        return DD_OK;
    }
    HRESULT windowList(RECT *filter,RGNDATA *out,DWORD *bytes) {
        HRGN region;
        HRESULT result=captureWindow(region);
        if (FAILED(result)) return result;
        bool ok=true;
        if (filter) {
            HRGN limit=IsRectEmpty(filter) ? CreateRectRgn(0,0,0,0) : CreateRectRgnIndirect(filter);
            ok=limit && CombineRgn(region,region,limit,RGN_AND)!=ERROR;
            if (limit) DeleteObject(limit);
        }
        DWORD size=ok ? GetRegionData(region,0,nullptr) : 0;
        HRESULT hr=DD_OK;
        if (!size) hr=DDERR_GENERIC;
        else {
            DWORD capacity=out ? *bytes : 0;
            *bytes=size;
            if (out && capacity<size) hr=DDERR_REGIONTOOSMALL;
            else if (out && GetRegionData(region,size,out)!=size) hr=DDERR_GENERIC;
        }
        DeleteObject(region);
        return hr;
    }
    HRESULT WINAPI GetClipList(RECT *filter, RGNDATA *out, DWORD *bytes) override { Hold turn;
        if (!bytes) return DDERR_INVALIDPARAMS;
        if (hwnd) return windowList(filter,out,bytes);
        if (!hasList) return DDERR_NOCLIPLIST;
        RGNDATAHEADER header{};
        header.dwSize = sizeof header;
        header.iType = RDH_RECTANGLES;
        for (DWORD i=0;i<count;i++) {
            RECT r = regions[i];
            if (filter && !IntersectRect(&r,&regions[i],filter)) continue;
            UnionRect(&header.rcBound,&header.rcBound,&r);
            ++header.nCount;
        }
        header.nRgnSize = header.nCount*sizeof(RECT);
        const DWORD capacity = out ? *bytes : 0;
        *bytes = sizeof header + header.nRgnSize;
        if (!out) return DD_OK;
        if (capacity < *bytes) return DDERR_REGIONTOOSMALL;
        out->rdh = header;
        char *write = out->Buffer;
        for (DWORD i=0;i<count;i++) {
            RECT r = regions[i];
            if (filter && !IntersectRect(&r,&regions[i],filter)) continue;
            memcpy(write,&r,sizeof r);
            write += sizeof r;
        }
        return DD_OK;
    }
    bool ready = true; // COM hands out objects that still need Initialize
    HRESULT WINAPI Initialize(IDirectDraw *,DWORD flags) override {
        if (ready) return DDERR_ALREADYINITIALIZED;
        if (flags) return DDERR_INVALIDPARAMS;
        ready = true;
        return DD_OK;
    }
    HRESULT WINAPI IsClipListChanged(BOOL *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        if (hwnd) {
            HRGN current;
            HRESULT result=captureWindow(current);
            if (FAILED(result)) return result;
            changed |= !previous || !EqualRgn(previous,current);
            if (previous) DeleteObject(previous);
            previous=current;
        }
        *out=changed ? TRUE : FALSE;
        changed=false;
        return DD_OK;
    }
};

}
extern "C" HRESULT WINAPI DirectDrawCreateClipper(DWORD flags, IDirectDrawClipper **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (flags) return DDERR_INVALIDPARAMS;
    *out = new(std::nothrow) Clipper;
    return *out ? DD_OK : DDERR_OUTOFMEMORY;
}

namespace {
struct Draw;
struct Surface;

struct Palette final : Object<Palette,IDirectDrawPalette,&IID_IDirectDrawPalette> {
    DWORD flags;
    PALETTEENTRY colors[256]{};
    DWORD version=0; // Changes with the colors, and differs between palettes

    Draw *parent;
    Palette(Draw *draw,DWORD caps);
    ~Palette();
    HRESULT changed();
    HRESULT WINAPI GetCaps(DWORD *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out = flags;
        return DD_OK;
    }
    HRESULT WINAPI GetEntries(DWORD options,DWORD first,DWORD count,PALETTEENTRY *out) override { Hold turn;
        if (options || !out || first>=256 || count>256-first) return DDERR_INVALIDPARAMS;
        memcpy(out,colors+first,count*sizeof(*out));
        return DD_OK;
    }
    HRESULT WINAPI SetEntries(DWORD options,DWORD first,DWORD count,PALETTEENTRY *entries) override { Hold turn;
        if (options || !entries || first>=256 || count>256-first) return DDERR_INVALIDPARAMS;
        memcpy(colors+first,entries,count*sizeof(*entries));
        static LONG serial=0;
        version=InterlockedIncrement(&serial);
        if (!(flags & DDPCAPS_ALLOW256)) {
            colors[0]={0,0,0,0};
            colors[255]={255,255,255,0};
        }
        return count ? changed() : DD_OK;
    }
    HRESULT WINAPI Initialize(IDirectDraw *,DWORD,PALETTEENTRY *) override {
        return DDERR_ALREADYINITIALIZED;
    }
};
static_assert(sizeof(PALETTEENTRY)*256==LM_PALETTE_BYTES);

struct Draw final : Object<Draw,IDirectDraw,&IID_IDirectDraw>, IDirectDraw2 {
    // Both SDK vtables share the original device's IUnknown and lifetime.
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        if (id==IID_IDirectDraw2) *out=static_cast<IDirectDraw2 *>(this);
        else if (id==IID_IDirectDraw4) *out=static_cast<IDirectDraw4 *>(&version4);
        else if (id==IID_IDirectDraw7) *out=static_cast<IDirectDraw7 *>(&version7);
        else if (id==IID_IDirect3D7) *out=direct3D();
        else if (id==IID_IDirect3D || id==IID_IDirect3D2 || id==IID_IDirect3D3) *out=oldDirect3D(id);
        else {
            HRESULT hr=Object::QueryInterface(id,out);
            if (FAILED(hr)) unknownInterface("DirectDraw",id);
            return hr;
        }
        AddRef();
        return S_OK;
    }
    DrawView4<Draw> version4{this};
    DrawView7<Draw> version7{this};
    // Direct3D is another view of this object. What it needs from the core is made with the first device.
    IDirect3D7 *direct3D();
    void *oldDirect3D(REFIID);
    void dropDirect3D();
    struct Direct3D *early=nullptr;
    DDSCAPS2 further{}; // The further words of the surface that is being created
    template<class I> static I *view(IDirectDrawSurface *surface);
    template<class I> Surface *find(I *surface) const;
    Surface *anyVersion(void *surface) const; // Early programs mix the versions of surfaces.
    Surface *surfaceFromDC(HDC dc) const;
    HRESULT restoreAll();
    HRESULT testLevel();
    bool primaryBusy() const;
    void losePrimary();
    ULONG WINAPI AddRef() override { return Object::AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return Object::Release(); }

    HWND hwnd = nullptr;
    Surface *primary = nullptr;
    Surface *surfaces = nullptr;
    Mode mode{};
    bool windowShaped=false; // The program took its size from the window, see Device7::SetViewport
    FullscreenWindow fullscreen;
    bool exclusive = false, leveled = false;
    inline static void *exclusiveOwner = nullptr;
    HMODULE module = nullptr;
    LONG (WINAPI *call)(Frame *) = nullptr;
    bool verify = false, configured = false;

    HRESULT submit(Frame *f, const RECT &client) {
        if (!call && (ownLibrary.handle || findUnixLibrary(&__ImageBase,&ownLibrary))) call=ownCall;
        if (!call) {
            if (!module) module = LoadLibraryA("legacymetal.dll");
            if (!module) return DDERR_GENERIC;
            call = (decltype(call))(void *)GetProcAddress(module,"LegacyMetalCall");
            if (!call) return DDERR_GENERIC;
        }
        if (!configured) {
            char value[2];
            verify = GetEnvironmentVariableA("LEGACYMETAL_VERIFY",value,2)==1 && value[0]=='1';
            configured = true;
        }
        f->hwnd = (uint32_t)(uintptr_t)hwnd;
        f->width = client.right-client.left;
        f->height = client.bottom-client.top;
        f->verify = verify;
        sendCurve();
        if (!valid_frame(f) || call(f)) return DDERR_GENERIC;
        if (f->op!=LM_READ) showChildren(client.right-client.left,client.bottom-client.top);
        return DD_OK;
    }
    // Controls inside a clipped window stay visible above the picture. The host gets the
    // remaining shape when it changes. An exclusive picture covers everything.
    struct Shape { Frame header; Box boxes[LM_MAX_SHAPE]; };
    std::unique_ptr<Shape> shape;
    void showChildren(LONG width,LONG height) {
        HRGN region=nullptr;
        if (!mode.width && (GetWindowLongW(hwnd,GWL_STYLE) & WS_CLIPCHILDREN))
            for (HWND child=GetWindow(hwnd,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
                RECT r, client={0,0,width,height};
                if (!(GetWindowLongW(child,GWL_STYLE) & WS_VISIBLE) || !GetWindowRect(child,&r)) continue;
                MapWindowPoints(nullptr,hwnd,reinterpret_cast<POINT *>(&r),2);
                if (!IntersectRect(&r,&r,&client)) continue;
                if (!region) region=CreateRectRgnIndirect(&client);
                HRGN hole=CreateRectRgnIndirect(&r);
                if (region && hole) CombineRgn(region,region,hole,RGN_DIFF);
                if (hole) DeleteObject(hole);
            }
        if (!region && !shape) return;
        auto next=std::unique_ptr<Shape>(new(std::nothrow) Shape{});
        DWORD count=0;
        alignas(RGNDATA) BYTE data[sizeof(RGNDATAHEADER)+LM_MAX_SHAPE*sizeof(RECT)];
        if (next && region && GetRegionData(region,sizeof data,reinterpret_cast<RGNDATA *>(data))) {
            auto list=reinterpret_cast<RGNDATA *>(data);
            count=list->rdh.nCount;
            for (DWORD i=0;i<count;i++) {
                RECT r;
                memcpy(&r,list->Buffer+i*sizeof r,sizeof r);
                next->boxes[i]={DWORD(r.left),DWORD(r.top),DWORD(r.right-r.left),DWORD(r.bottom-r.top)};
            }
        }
        if (region) DeleteObject(region);
        if (!next) return;
        Frame &f=next->header;
        f.version=LM_FRAME_VERSION;
        f.size=sizeof(Frame)+count*sizeof(Box);
        f.op=LM_SHAPE;
        f.hwnd=(uint32_t)(uintptr_t)hwnd;
        f.width=width;
        f.height=height;
        f.src_width=count;
        if (shape && !memcmp(shape.get(),next.get(),f.size)) return;
        if (!shape && !count) return;
        call(&f);
        if (count) shape=std::move(next);
        else shape.reset();
    }
    // The brightness curve of the display, which only counts in fullscreen
    DDGAMMARAMP ramp=straight();
    static DDGAMMARAMP straight() {
        DDGAMMARAMP r;
        for (int i=0;i<256;i++) r.red[i]=r.green[i]=r.blue[i]=WORD(i*257);
        return r;
    }
    bool bent=false, curveSent=false, curveNew=false; // Not a straight line, known to the host, and changed since
    void setRamp(const DDGAMMARAMP &next) {
        ramp=next;
        bent=false;
        for (int i=0;i<256;i++) bent|=ramp.red[i]!=i*257 || ramp.green[i]!=i*257 || ramp.blue[i]!=i*257;
        curveNew=true;
    }
    void sendCurve() {
        const bool on=bent && exclusive && mode.width;
        if (on==curveSent && !(on && curveNew)) return;
        struct { Frame header; DDGAMMARAMP ramp; } f{};
        static_assert(sizeof f==sizeof(Frame)+LM_RAMP_BYTES);
        f.header.version=LM_FRAME_VERSION;
        f.header.size=sizeof f;
        f.header.op=LM_GAMMA;
        f.header.hwnd=uint32_t(uintptr_t(hwnd));
        f.header.src_width=on;
        f.ramp=ramp;
        if (call(&f.header)) return;
        curveSent=on;
        curveNew=false;
    }
    bool releaseFrame(DWORD op) {
        Frame f{};
        f.version = LM_FRAME_VERSION;
        f.size = sizeof f;
        f.op = op;
        f.hwnd = (uint32_t)(uintptr_t)hwnd;
        return !call || !call(&f);
    }
    void detach() {
        shape.reset();
        curveSent=false;
        if (!releaseFrame(LM_DETACH)) std::fprintf(stderr,"LegacyMetal detach failed\n");
        call=nullptr;
        if (module) FreeLibrary(module);
        module=nullptr;
    }
    void resetPrimary() {
        // A failed reset leaves host state unknown. Fall back to full teardown.
        if (!releaseFrame(LM_RESET_PRIMARY)) detach();
    }
    ~Draw() {
        dropDirect3D();
        detach();
        fullscreen.restore();
        if (exclusive) InterlockedCompareExchangePointer(&exclusiveOwner,nullptr,this);
    }
    HRESULT WINAPI SetCooperativeLevel(HWND window, DWORD flags) override {
        // Display modes are logical and rendering leaves the FPU alone, so these need no work.
        if (flags & DDSCL_MULTITHREADED) Hold::needed=1;
        if (!ready) return DDERR_NOTINITIALIZED;
        constexpr DWORD hints=DDSCL_ALLOWREBOOT|DDSCL_ALLOWMODEX|DDSCL_NOWINDOWCHANGES|
                              DDSCL_FPUSETUP|DDSCL_FPUPRESERVE|DDSCL_MULTITHREADED;
        const DWORD level=flags & ~hints;
        bool requested=(flags & (DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE))==(DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE);
        if (level!=(requested ? DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE : DDSCL_NORMAL))
            REJECT("SetCooperativeLevel flags",flags);
        // A normal program may leave the window out and name it later through a clipper.
        DWORD pid=0;
        if (window ? !GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId() : requested)
            return DDERR_INVALIDPARAMS;
        if (fullscreen.changing || ((window!=hwnd || requested!=exclusive) && primaryBusy())) return DDERR_SURFACEBUSY;
        if (exclusive && (!requested || window!=hwnd)) {
            if (!fullscreen.restore()) return DDERR_GENERIC;
            if (mode.width) losePrimary();
            mode={};
        }
        if (requested && !exclusive) {
            if (InterlockedCompareExchangePointer(&exclusiveOwner,this,nullptr)) return DDERR_EXCLUSIVEMODEALREADYSET;
        } else if (!requested && exclusive) {
            InterlockedCompareExchangePointer(&exclusiveOwner,nullptr,this);
        }
        if (window!=hwnd) detach();
        exclusive=requested;
        hwnd = window;
        leveled=true;
        return DD_OK;
    }
    HRESULT WINAPI CreateClipper(DWORD flags, IDirectDrawClipper **out, IUnknown *outer) override { Hold turn;
        return DirectDrawCreateClipper(flags,out,outer);
    }
    HRESULT WINAPI CreateSurface(DDSURFACEDESC *, IDirectDrawSurface **, IUnknown *) override;
    HRESULT createPlain(DDSURFACEDESC *, IDirectDrawSurface **, IUnknown *);
    HRESULT WINAPI Compact() override { return DD_OK; } // Video memory never fragments here.
    HRESULT WINAPI CreatePalette(DWORD flags,PALETTEENTRY *entries,IDirectDrawPalette **out,
                                 IUnknown *outer) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        if (!entries) return DDERR_INVALIDPARAMS;
        // The other accepted flags say how the palette will be used. Updates show at once.
        constexpr DWORD hints=DDPCAPS_ALLOW256|DDPCAPS_INITIALIZE|DDPCAPS_PRIMARYSURFACE|
                              DDPCAPS_PRIMARYSURFACELEFT|DDPCAPS_VSYNC;
        if ((flags & ~hints)!=DDPCAPS_8BIT) REJECT("palette flags",flags);
        auto palette=new(std::nothrow) Palette(this,flags);
        if (!palette) return DDERR_OUTOFMEMORY;
        palette->SetEntries(0,0,256,entries);
        *out=palette;
        return DD_OK;
    }
    HRESULT WINAPI DuplicateSurface(IDirectDrawSurface *,IDirectDrawSurface **) override;
    HRESULT WINAPI EnumDisplayModes(DWORD flags,DDSURFACEDESC *filter,void *ctx,
                                    LPDDENUMMODESCALLBACK cb) override {
        return enumerateModes(flags,filter,ctx,cb);
    }
    HRESULT WINAPI EnumSurfaces(DWORD,DDSURFACEDESC *,void *,LPDDENUMSURFACESCALLBACK) override;
    HRESULT WINAPI FlipToGDISurface() override;
    // Surfaces live in ordinary memory, but some programs refuse to start without video
    // memory. Report the amount of a good period card and count what surfaces ask for.
    static constexpr DWORD videoMemory=64u<<20;
    DWORD freeVideoMemory() const;
    HRESULT WINAPI GetCaps(DDCAPS *driver,DDCAPS *software) override { Hold turn;
        auto valid=[](const DDCAPS *out) {
            return !out || out->dwSize==sizeof(DDCAPS_DX3) || out->dwSize==sizeof(DDCAPS_DX5) ||
                   out->dwSize==sizeof(DDCAPS_DX6) || out->dwSize==sizeof(DDCAPS_DX7);
        };
        if ((!driver && !software) || !valid(driver) || !valid(software)) return DDERR_INVALIDPARAMS;
        // The legacy layouts are prefixes through the system-memory blit fields.
        DDCAPS_DX7 caps{};
        caps.dwCaps=DDCAPS_3D|DDCAPS_BLTDEPTHFILL|DDCAPS_BLT|DDCAPS_BLTCOLORFILL|DDCAPS_BLTSTRETCH|DDCAPS_COLORKEY|
                    DDCAPS_CANBLTSYSMEM|DDCAPS_PALETTE;
        caps.dwCaps2=DDCAPS2_CANRENDERWINDOWED|DDCAPS2_PRIMARYGAMMA;
        caps.dwCKeyCaps=DDCKEYCAPS_SRCBLT|DDCKEYCAPS_DESTBLT;
        caps.dwFXCaps=DDFXCAPS_BLTSHRINKX|DDFXCAPS_BLTSHRINKY|DDFXCAPS_BLTSTRETCHX|DDFXCAPS_BLTSTRETCHY;
        caps.dwPalCaps=DDPCAPS_8BIT|DDPCAPS_ALLOW256;
        caps.dwSSBCaps=caps.dwCaps & ~(DDCAPS_PALETTE|DDCAPS_3D|DDCAPS_BLTDEPTHFILL);
        caps.dwZBufferBitDepths=DDBD_16|DDBD_24|DDBD_32;
        caps.dwSSBCKeyCaps=caps.dwCKeyCaps;
        caps.dwSSBFXCaps=caps.dwFXCaps;
        // Every raster operation that ignores the pattern.
        for (DWORD i=0;i<16;i++) {
            const DWORD code=i*17;
            caps.dwRops[code/32] |= 1u<<code%32;
            caps.dwSSBRops[code/32] |= 1u<<code%32;
        }
        caps.dwNumFourCCCodes=5;
        caps.dwVidMemTotal=videoMemory;
        caps.dwVidMemFree=freeVideoMemory();
        caps.ddsOldCaps.dwCaps=caps.ddsCaps.dwCaps=DDSCAPS_VIDEOMEMORY|DDSCAPS_LOCALVIDMEM|DDSCAPS_PRIMARYSURFACE|DDSCAPS_SYSTEMMEMORY|
            DDSCAPS_OFFSCREENPLAIN|DDSCAPS_COMPLEX|DDSCAPS_FLIP|DDSCAPS_FRONTBUFFER|DDSCAPS_BACKBUFFER|
            DDSCAPS_3DDEVICE|DDSCAPS_TEXTURE|DDSCAPS_MIPMAP|DDSCAPS_ZBUFFER;
        for (auto out : {driver,software}) if (out) {
            caps.dwSize=out->dwSize;
            memcpy(out,&caps,caps.dwSize);
        }
        return DD_OK;
    }
    HRESULT WINAPI GetDisplayMode(DDSURFACEDESC *out) override {
        if (!out || out->dwSize!=sizeof *out) return DDERR_INVALIDPARAMS;
        if (mode.width) {
            *out=mode.describe();
            out->lPitch=row_pitch(mode.format,mode.width);
            return DD_OK;
        }
        Mode current{};
        if (!current.load(ENUM_CURRENT_SETTINGS,true) || current.format==LM_FORMAT_COUNT)
            return DDERR_UNSUPPORTEDMODE;
        *out=current.describe();
        return DD_OK;
    }
    HRESULT WINAPI GetFourCCCodes(DWORD *count,DWORD *codes) override { Hold turn;
        if (!count) return DDERR_INVALIDPARAMS;
        for (DWORD i=0;codes && i<std::min(*count,5ul);i++) codes[i]=MAKEFOURCC('D','X','T','1'+i);
        *count=5;
        return DD_OK;
    }
    HRESULT WINAPI GetGDISurface(IDirectDrawSurface **) override;
    HRESULT WINAPI GetMonitorFrequency(DWORD *out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        Mode current{};
        if (!current.load(ENUM_CURRENT_SETTINGS,true) || current.hz<2) return DDERR_UNSUPPORTED;
        *out=current.hz;
        return DD_OK;
    }
    // macOS exposes no scan position here. Derive a steady one from the clock and
    // refresh rate. It paces games correctly but has no fixed phase to the display.
    struct Beam {
        LONGLONG period, blank, at, frequency; // Performance counter ticks
        DWORD height;
        bool blanking() const { return at>=blank; }
    };
    Beam beam() {
        LARGE_INTEGER hz, now;
        QueryPerformanceFrequency(&hz);
        QueryPerformanceCounter(&now);
        DWORD refresh=mode.hz;
        if (refresh<2 && FAILED(GetMonitorFrequency(&refresh))) refresh=60;
        Beam b{};
        b.frequency=hz.QuadPart;
        b.period=hz.QuadPart/refresh;
        b.blank=b.period*20/21; // Blanking adds about five percent to the visible lines.
        b.at=now.QuadPart%b.period;
        b.height=mode.height ? mode.height : GetSystemMetrics(SM_CYSCREEN);
        return b;
    }
    HRESULT WINAPI GetScanLine(DWORD *out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        Beam b=beam();
        *out=DWORD(b.at*b.height/b.blank);
        return b.blanking() ? DDERR_VERTICALBLANKINPROGRESS : DD_OK;
    }
    HRESULT WINAPI GetVerticalBlankStatus(BOOL *out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        *out=beam().blanking();
        return DD_OK;
    }
    bool ready = true; // COM hands out objects that still need Initialize
    // The two reserved values pick a hardware or emulated device. There is only one here.
    static bool knownDevice(GUID *guid) {
        auto choice=reinterpret_cast<ULONG_PTR>(guid);
        return !choice || choice==DDCREATE_HARDWAREONLY || choice==DDCREATE_EMULATIONONLY;
    }
    HRESULT WINAPI Initialize(GUID *guid) override {
        if (ready) return DDERR_ALREADYINITIALIZED;
        if (!knownDevice(guid)) return DDERR_INVALIDDIRECTDRAWGUID;
        ready=true;
        return DD_OK;
    }
    HRESULT WINAPI RestoreDisplayMode() override {
        if (fullscreen.changing || (mode.width && primaryBusy())) return DDERR_SURFACEBUSY;
        if (!fullscreen.restore()) return DDERR_GENERIC;
        if (mode.width) losePrimary();
        mode={};
        return DD_OK;
    }
    HRESULT WINAPI SetDisplayMode(DWORD width,DWORD height,DWORD bits) override {
        return SetDisplayMode(width,height,bits,0,0);
    }
    HRESULT WINAPI SetDisplayMode(DWORD width,DWORD height,DWORD bits,DWORD refresh,DWORD flags) override {
        if (flags & ~DDSDM_STANDARDVGAMODE) return DDERR_INVALIDPARAMS;
        // Standard VGA only named one of two 320x200 modes. They look the same here.
        if (!exclusive) return DDERR_NOEXCLUSIVEMODE;
        if (fullscreen.changing) return DDERR_SURFACEBUSY;
        if (!width || !height || width>LM_MAX_DIM || height>LM_MAX_DIM) return DDERR_INVALIDMODE;
        DWORD format;
        switch (bits) {
            case 8: format=LM_INDEX8; break;
            case 16: format=LM_RGB565; break;
            case 24: format=LM_BGR24; break;
            case 32: format=LM_XRGB32; break;
            default: return DDERR_INVALIDMODE;
        }
        if (refresh) {
            DWORD current=0;
            if (FAILED(GetMonitorFrequency(&current)) || refresh!=current) return DDERR_INVALIDMODE;
        }
        if (mode.width==width && mode.height==height && mode.format==format) return DD_OK;
        if (primaryBusy()) return DDERR_SURFACEBUSY;
        DWORD hz=refresh;
        if (!hz) GetMonitorFrequency(&hz);
        if (!fullscreen.enter(hwnd)) return DDERR_UNSUPPORTED;
        fullscreen.release(); // The next picture confines the pointer to the new size.
        losePrimary();
        mode={width,height,format,hz};
        windowShaped=false;
        return DD_OK;
    }
    HRESULT WINAPI WaitForVerticalBlank(DWORD flags,HANDLE) override {
        if (flags==DDWAITVB_BLOCKBEGINEVENT) REJECT("WaitForVerticalBlank flags",flags);
        if (flags!=DDWAITVB_BLOCKBEGIN && flags!=DDWAITVB_BLOCKEND) return DDERR_INVALIDPARAMS;
        Beam b=beam();
        LONGLONG wait=(flags==DDWAITVB_BLOCKEND ? b.period : b.blank)-b.at;
        if (wait<=0) wait+=b.period;
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        const LONGLONG end=now.QuadPart+wait;
        // Sleep through most of the interval, then yield for the last millisecond or two.
        while (QueryPerformanceCounter(&now) && now.QuadPart<end) {
            LONGLONG ms=(end-now.QuadPart)*1000/b.frequency;
            Sleep(ms>2 ? DWORD(ms-2) : 0);
        }
        return DD_OK;
    }
    HRESULT WINAPI GetAvailableVidMem(DDSCAPS *caps,DWORD *total,DWORD *available) override { Hold turn;
        if (!caps || (!total && !available)) return DDERR_INVALIDPARAMS;
        if (caps->dwCaps & DDSCAPS_SYSTEMMEMORY) return DDERR_UNSUPPORTED;
        if (total) *total=videoMemory;
        if (available) *available=freeVideoMemory();
        return DD_OK;
    }
};

Palette::Palette(Draw *draw,DWORD caps) : flags(caps), parent(draw) { parent->AddRef(); }
Palette::~Palette() { parent->Release(); }

struct BGR24 {
    BYTE b,g,r;
    operator DWORD() const { return b | (g<<8) | (r<<16); }
    BGR24 &operator=(DWORD c) {
        b=BYTE(c);
        g=BYTE(c>>8);
        r=BYTE(c>>16);
        return *this;
    }
};
static_assert(sizeof(BGR24)==3 && alignof(BGR24)==1);

// Bytes of a block of four by four compressed pixels, or zero
static DWORD blockBytes(DWORD special) {
    if ((special & 0xffffff)!=(MAKEFOURCC('D','X','T',0))) return 0;
    return special==MAKEFOURCC('D','X','T','1') ? 8 : 16;
}
// Aliases share the upload stamp and GDI mapping even when GetDC relocates the frame.
struct SurfacePixels {
    LONG refs=1;
    Frame *frame=nullptr;
    Surface *owner=nullptr; // Active lock or DC
    HBITMAP bitmap=nullptr;
    BYTE *dibRows=nullptr;
    HANDLE mapping=nullptr;
    // The program's own pixels. The frame is then a copy, refreshed around each use.
    BYTE *client=nullptr;
    LONG clientPitch=0;
    DWORD version=nextVersion(); // Changes with the content
    // The same pixels on the graphics card, from the first use by Direct3D on. Only one side is newer at a time.
    nine::IDirect3DSurface9 *twin=nullptr;
    DWORD sent=0; // The version that the twin holds
    bool ahead=false; // Drawn there and not fetched yet
    bool alpha=false; // The unused bits of the format are alpha
    // What Direct3D draws on a surface with a palette becomes numbers of the colors that counted then.
    std::unique_ptr<PALETTEENTRY[]> shown;
    DWORD shownVersion=0;
    bool converted() const { return !special && frame && (frame->format==LM_INDEX8 || frame->format==LM_BGR24); }
    void fold(const DWORD *);
    bool keyed=false; // The twin has alpha in place of a color key
    // Textures that hold more than plain colors keep the number of their Direct3D format here. The frame stores
    // their bytes as pixels of the same size. With blocks, four by four pixels share so many bytes, and a row of
    // the frame is a row of blocks.
    DWORD special=0, block=0;
    void part() { // The twin goes, what was drawn on it stays
        arrive();
        if (twin) twin->Release();
        twin=nullptr;
        sent=0;
    }
    void arrive() {
        if (!ahead) return;
        ahead=false;
        std::vector<DWORD> wide(converted() ? size_t(frame->src_width)*frame->src_height : 0);
        if (!(wide.empty() ? coreGet(twin,frame+1,frame->pitch) : coreGet(twin,wide.data(),LONG(frame->src_width*4)))) std::fprintf(stderr,"LegacyMetal could not fetch a picture\n");
        else if (!wide.empty()) fold(wide.data());
        syncClient<true>();
    }
    void drawnOn() {
        sent=version=nextVersion();
        ahead=true;
        touch_all(frame);
    }
    static DWORD nextVersion() {
        static LONG serial=0;
        DWORD value=InterlockedIncrement(&serial);
        return value ? value : InterlockedIncrement(&serial);
    }
    static SurfacePixels *create(DWORD format,DWORD width,DWORD height) {
        const DWORD pitch=row_pitch(format,width);
        const DWORD bytes=sizeof(Frame)+pitch*height+(format==LM_INDEX8 ? LM_PALETTE_BYTES : 0);
        auto storage=(Frame *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,bytes);
        if (!storage) return nullptr;
        *storage={LM_FRAME_VERSION,bytes,LM_BLIT,0,0,0,width,height,sizeof(Frame),pitch,0,
                  format,{},{},{},0,0,0,0,{},0};
        auto made=new(std::nothrow) SurfacePixels;
        if (!made) HeapFree(GetProcessHeap(),0,storage);
        else made->frame=storage;
        return made;
    }
    static SurfacePixels *createSpecial(DWORD special,DWORD width,DWORD height) {
        const DWORD block=blockBytes(special);
        const bool narrow=special==nine::D3DFMT_L8 || special==nine::D3DFMT_A8;
        auto made=block ? create(LM_XRGB32,(width+3)/4*(block/4),(height+3)/4) :
                          create(narrow ? LM_INDEX8 : special==nine::D3DFMT_X8L8V8U8 ? LM_XRGB32 : LM_RGB565,width,height);
        if (made) { made->special=special; made->block=block; }
        return made;
    }
    bool adopt(void *bits,LONG pitch) {
        if (!bits || pitch<LONG(frame->src_width*pixel_bytes(frame->format))) return false;
        client=static_cast<BYTE *>(bits);
        clientPitch=pitch;
        return true;
    }
    template<bool toClient> void syncClient() {
        if (!client) return;
        const DWORD bytes=frame->src_width*pixel_bytes(frame->format);
        for (DWORD y=0;y<frame->src_height;y++) {
            BYTE *theirs=client+y*clientPitch, *ours=reinterpret_cast<BYTE *>(frame+1)+y*frame->pitch;
            if (toClient) memcpy(theirs,ours,bytes);
            else memcpy(ours,theirs,bytes);
        }
        if (!toClient) touch_all(frame);
    }
    void pull() { arrive(); syncClient<false>(); }
    void push() { syncClient<true>(); }
    ~SurfacePixels() {
        if (twin) twin->Release();
        if (bitmap) DeleteObject(bitmap);
        if (mapping) {
            UnmapViewOfFile(frame);
            CloseHandle(mapping);
        } else if (frame) HeapFree(GetProcessHeap(),0,frame);
    }
};

// Formats that only Direct3D uses. They are never handed to the display.
enum { LM_ARGB4444=16 };
// Gray, alpha, bump and compressed textures, by the number of the format in Direct3D
static DWORD specialFormat(const DDPIXELFORMAT &p) {
    const auto is=[&](DWORD flags,DWORD bits,DWORD a,DWORD b,DWORD c,DWORD alpha) {
        return p.dwFlags==flags && p.dwRGBBitCount==bits && p.dwRBitMask==a && p.dwGBitMask==b && p.dwBBitMask==c && p.dwRGBAlphaBitMask==alpha;
    };
    if (p.dwFlags & DDPF_FOURCC) {
        for (char c='1';c<='5';c++) if (p.dwFourCC==MAKEFOURCC('D','X','T',c)) return p.dwFourCC;
        return 0;
    }
    if (is(DDPF_LUMINANCE,8,0xff,0,0,0)) return nine::D3DFMT_L8;
    if (is(DDPF_LUMINANCE|DDPF_ALPHAPIXELS,16,0xff,0,0,0xff00)) return nine::D3DFMT_A8L8;
    if (p.dwFlags==DDPF_ALPHA && p.dwAlphaBitDepth==8) return nine::D3DFMT_A8;
    if (is(DDPF_BUMPDUDV,16,0xff,0xff00,0,0)) return nine::D3DFMT_V8U8;
    if (is(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,16,0x1f,0x3e0,0xfc00,0)) return nine::D3DFMT_L6V5U5;
    if (is(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,32,0xff,0xff00,0xff0000,0)) return nine::D3DFMT_X8L8V8U8;
    return 0;
}
static HRESULT readFormat(const DDPIXELFORMAT &p,DWORD &format) {
    if (p.dwSize!=sizeof p) return DDERR_INVALIDPARAMS;
    if (p.dwRGBBitCount==8 && (p.dwFlags & ~DDPF_RGB)==DDPF_PALETTEINDEXED8) format=LM_INDEX8;
    else if (p.dwFlags==(DDPF_RGB|DDPF_ALPHAPIXELS) && p.dwRGBBitCount==32 && p.dwRGBAlphaBitMask==0xff000000 &&
             p.dwRBitMask==0xff0000 && p.dwGBitMask==0xff00 && p.dwBBitMask==0xff)
        format=LM_XRGB32; // The top byte travels with the pixel and is never shown.
    else if (p.dwFlags==(DDPF_RGB|DDPF_ALPHAPIXELS) && p.dwRGBBitCount==16 && p.dwRGBAlphaBitMask==0x8000 &&
             p.dwRBitMask==0x7c00 && p.dwGBitMask==0x3e0 && p.dwBBitMask==31)
        format=LM_RGB555;
    else if (p.dwFlags==(DDPF_RGB|DDPF_ALPHAPIXELS) && p.dwRGBBitCount==16 && p.dwRGBAlphaBitMask==0xf000 &&
             p.dwRBitMask==0xf00 && p.dwGBitMask==0xf0 && p.dwBBitMask==15)
        format=LM_ARGB4444;
    else if (p.dwFlags==DDPF_RGB && (p.dwRGBBitCount==24 || p.dwRGBBitCount==32) &&
             p.dwRBitMask==0xff0000 && p.dwGBitMask==0xff00 && p.dwBBitMask==0xff)
        format=p.dwRGBBitCount==24 ? LM_BGR24 : LM_XRGB32;
    else if (p.dwFlags==DDPF_RGB && p.dwRGBBitCount==16 && p.dwBBitMask==31) {
        if (p.dwRBitMask==0x7c00 && p.dwGBitMask==0x03e0) format=LM_RGB555;
        else if (p.dwRBitMask==0xf800 && p.dwGBitMask==0x07e0) format=LM_RGB565;
        else return DDERR_INVALIDPIXELFORMAT;
    } else return DDERR_INVALIDPIXELFORMAT;
    return DD_OK;
}

struct Surface final : Object<Surface,IDirectDrawSurface,&IID_IDirectDrawSurface> {
    Draw *draw;
    DDSURFACEDESC desc{};
    IDirectDrawClipper *clipper = nullptr;
    IDirectDrawPalette *palette = nullptr;
    Surface *following=nullptr, **link=nullptr;
    SurfacePixels *pixels;
    bool busy() const { return pixels->owner!=nullptr; }
    // Rectangles held by the program. They never overlap, so each has its own pointer.
    // The desktop has no storage, so each of its locks brings its own.
    struct DesktopLock {
        std::unique_ptr<BYTE[]> staging; // A frame with the client part, kept for reuse
        DWORD capacity=0;
        std::unique_ptr<BYTE[]> wide; // Set when the lock reaches outside the client
        RECT area{}, client{};
    };
    struct Held { void *bits=nullptr; RECT area{}; bool writable=false; DesktopLock desktop; };
    Held held[16];
    DWORD locks = 0;
    Surface *clientBitmap = nullptr;
    HDC dc = nullptr;
    // The ring owns its members collectively. Attachment links never AddRef each other.
    Surface *root = nullptr, *next = nullptr;
    LONG chainRefs = 1;
    // For Direct3D. The levels of a texture live and die together, like the members of a flip chain.
    Surface *smaller=nullptr, *depth=nullptr; // The next level, and an attached depth buffer with a reference
    Surface *side=nullptr; // The next side of a cube, also of the first level only
    int sideNumber() const { int n=0; while (n<5 && !(more.dwCaps2 & DWORD(DDSCAPS2_CUBEMAP_POSITIVEX)<<n)) n++; return n; }
    // The first level of a texture, on the first side of a cube
    Surface *top() { return root && !flips() ? root : this; }
    template<class F> void eachLevel(F use) { for (auto s=this;s;s=s->side) for (auto l=s;l;l=l->smaller) use(l); }
    DDSCAPS2 more{}; // The further capability words
    nine::IDirect3DBaseTexture9 *texture=nullptr; // Of the first level
    DWORD paletteSent=0, keySent=0, depthFill=~0u, handle=0; // The handle names a texture in Direct3D 1 to 3
    TextureView<Surface,IDirect3DTexture,IDirect3DDevice> texture1{this};
    TextureView<Surface,IDirect3DTexture2,IDirect3DDevice2> texture2{this};
    HRESULT nameTexture(DWORD *);
    HRESULT loadTexture(Surface *);
    HRESULT oldInterface(REFIID,void **);
    bool keyWanted=false;
    Palette *targetColors() const;
    bool hasKey() const { return desc.dwFlags & DDSD_CKSRCBLT; }
    bool flips() const { return desc.ddsCaps.dwCaps & DDSCAPS_FLIP; }
    bool isDepth() const { return desc.ddsCaps.dwCaps & DDSCAPS_ZBUFFER; }
    void leaveDirect3D();
    HRESULT fillDepth(const RECT &,DWORD value);
    SurfaceView2<Surface> version2{this};
    SurfaceView3<Surface> version3{this};
    SurfaceView4<Surface> version4{this};
    SurfaceView7<Surface> version7{this};
    struct GammaView final : IDirectDrawGammaControl {
        Surface *const core;
        explicit GammaView(Surface *s) : core(s) {}
        HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return core->QueryInterface(id,out); }
        ULONG WINAPI AddRef() override { return core->AddRef(); }
        ULONG WINAPI Release() override { Hold turn; return core->Release(); }
        HRESULT WINAPI GetGammaRamp(DWORD,DDGAMMARAMP *out) override { Hold turn;
            if (!out) return DDERR_INVALIDPARAMS;
            *out=core->draw->ramp;
            return DD_OK;
        }
        // There is no calibration, so the flag for it changes nothing.
        HRESULT WINAPI SetGammaRamp(DWORD,DDGAMMARAMP *next) override { Hold turn;
            if (!next) return DDERR_INVALIDPARAMS;
            auto draw=core->draw;
            draw->setRamp(*next);
            // It counts for the picture that is on the display already.
            if (draw->primary && draw->primary->published) draw->primary->publish();
            return DD_OK;
        }
    } gamma{this};
    void view(IDirectDrawSurface2 **out) { *out=&version2; }
    void view(IDirectDrawSurface3 **out) { *out=&version3; }
    void view(IDirectDrawSurface4 **out) { *out=&version4; }
    void view(IDirectDrawSurface7 **out) { *out=&version7; }
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        if (id==IID_IDirectDrawSurface2) *out=static_cast<IDirectDrawSurface2 *>(&version2);
        else if (id==IID_IDirectDrawSurface3) *out=static_cast<IDirectDrawSurface3 *>(&version3);
        else if (id==IID_IDirectDrawSurface4) *out=static_cast<IDirectDrawSurface4 *>(&version4);
        else if (id==IID_IDirectDrawSurface7) *out=static_cast<IDirectDrawSurface7 *>(&version7);
        else if (id==IID_IDirectDrawGammaControl) *out=static_cast<IDirectDrawGammaControl *>(&gamma);
        else {
            HRESULT hr=Object::QueryInterface(id,out);
            if (FAILED(hr) && (hr=oldInterface(id,out))!=E_NOINTERFACE) return hr;
            if (FAILED(hr)) unknownInterface("surface",id);
            return hr;
        }
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override {
        if (root) InterlockedIncrement(&root->chainRefs);
        return InterlockedIncrement(&refs);
    }
    ULONG WINAPI Release() override { Hold turn;
        if (!root) return Object::Release();
        ULONG count=InterlockedDecrement(&refs);
        Surface *first=root;
        if (!InterlockedDecrement(&first->chainRefs)) {
            Surface *member=first->next;
            while (member!=first) {
                Surface *following=member->next;
                delete member;
                member=following;
            }
            delete first;
        }
        return count;
    }

    Surface(Draw *parent, DWORD caps, DWORD w, DWORD h, SurfacePixels *storage)
        : draw(parent), following(parent->surfaces), link(&parent->surfaces), pixels(storage) {
        if (following) following->link=&this->following;
        *link=this;
        draw->AddRef();
        desc.dwSize = sizeof desc;
        desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH;
        desc.ddsCaps.dwCaps = caps;
        desc.dwWidth = w;
        desc.dwHeight = h;
        desc.lPitch = pixels->client ? pixels->clientPitch : pixels->frame ? pixels->frame->pitch : w*4;
        desc.ddpfPixelFormat=pixelFormat(pixels->frame ? pixels->frame->format : DWORD(LM_XRGB32));
    }
    ~Surface() {
        *link=following;
        if (following) following->link=link;
        if (draw->primary==this) {
            draw->primary=nullptr;
            draw->resetPrimary();
        }
        leaveDirect3D();
        if (depth) depth->Release();
        if (palette) palette->Release();
        if (clipper) clipper->Release();
        while (notes) freeNote(&notes);
        if (clientBitmap) clientBitmap->Release();
        else if (dc) ReleaseDC(dc);
        if (pixels->owner==this) pixels->owner=nullptr;
        if (!InterlockedDecrement(&pixels->refs)) delete pixels;
        draw->Release();
    }
    HRESULT WINAPI GetSurfaceDesc(DDSURFACEDESC *out) override { Hold turn;
        if (!out || out->dwSize != sizeof desc) return DDERR_INVALIDPARAMS;
        *out = desc;
        return DD_OK;
    }
    HRESULT WINAPI GetPixelFormat(DDPIXELFORMAT *out) override { Hold turn;
        if (!out || out->dwSize != sizeof *out) return DDERR_INVALIDPARAMS;
        *out = desc.ddpfPixelFormat;
        return DD_OK;
    }
    HRESULT WINAPI GetCaps(DDSCAPS *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out = desc.ddsCaps;
        return DD_OK;
    }
    // Writes through any duplicate land here because the region lives in shared storage.
    void dirtyAll() {
        pixels->version=SurfacePixels::nextVersion();
        touch_all(pixels->frame);
    }
    void dirty(const RECT &r) {
        RECT all=bounds(), area;
        pixels->version=SurfacePixels::nextVersion();
        if (pixels->block) touch_all(pixels->frame);
        else if (IntersectRect(&area,&all,&r)) touch_box(pixels->frame,localBox(area,all));
    }
    static void stamp(Frame *f) {
        if (f->stampLo || f->stampHi) return;
        // Allocate a unique version only when changed storage is actually presented.
        alignas(8) static LONG64 serial=0;
        uint64_t value=InterlockedIncrement64(&serial);
        f->stampLo=uint32_t(value);
        f->stampHi=uint32_t(value>>32);
    }
    HRESULT WINAPI Lock(RECT *rect, DDSURFACEDESC *out, DWORD flags, HANDLE event) override { Hold turn;
        if (surfaceLost()) return DDERR_SURFACELOST;
        // There is no system lock to skip.
        if (event || (flags & ~(DDLOCK_WAIT|DDLOCK_READONLY|DDLOCK_WRITEONLY|DDLOCK_NOSYSLOCK)))
            REJECT("Lock flags",flags);
        // More locks can join this surface's own ones.
        if (busy() && (pixels->owner!=this || !locks)) return DDERR_SURFACEBUSY;
        HRESULT hr = GetSurfaceDesc(out);
        if (FAILED(hr)) return hr;
        const RECT area=rect ? *rect : bounds();
        if (pixels->frame && (!contains(area) || !wholeBlocks(area))) return DDERR_INVALIDRECT;
        RECT overlap;
        for (DWORD i=0;i<locks;i++)
            if (IntersectRect(&overlap,&held[i].area,&area)) return DDERR_SURFACEBUSY;
        if (locks==std::size(held)) {
            static LONG seen;
            if (!InterlockedExchange(&seen,1)) std::fprintf(stderr,"LegacyMetal too many locks on one surface\n");
            return DDERR_SURFACEBUSY;
        }
        Held &next=held[locks];
        next.area=area;
        next.writable=!(flags&DDLOCK_READONLY) || (flags&DDLOCK_WRITEONLY);
        if (!pixels->frame) {
            hr=lockPrimary(next.desktop,rect,out,flags);
            if (FAILED(hr)) return hr;
            next.bits=out->lpSurface;
        } else {
            pixels->arrive();
            // The caller may only write inside the rectangle it locked.
            if (next.writable) dirty(area);
            const LONG inset=pixels->block ? area.left/4*LONG(pixels->block) : area.left*pixel_bytes(pixels->frame->format);
            const LONG row=pixels->block ? area.top/4 : area.top;
            next.bits=pixels->client ? pixels->client+row*pixels->clientPitch+inset
                                     : pixel<BYTE>(inset,row);
            out->lpSurface=next.bits;
            out->dwFlags |= DDSD_LPSURFACE;
        }
        ++locks;
        pixels->owner=this;
        return DD_OK;
    }
    // Versions 1 to 3 name a lock by its pointer. A single lock needs no name.
    HRESULT WINAPI Unlock(void *ptr) override { Hold turn;
        if (!locks) return DDERR_NOTLOCKED;
        if (!ptr && locks==1) return unlock(0);
        for (DWORD i=0;i<locks;i++) if (held[i].bits==ptr) return unlock(i);
        return DDERR_INVALIDPARAMS;
    }
    // Versions 4 and 7 name it by its rectangle.
    HRESULT unlockArea(const RECT *area) {
        if (!locks) return DDERR_NOTLOCKED;
        if (locks==1) return unlock(0);
        for (DWORD i=0;area && i<locks;i++) if (EqualRect(&held[i].area,area)) return unlock(i);
        return DDERR_INVALIDRECT;
    }
    HRESULT unlock(DWORD index) {
        std::swap(held[index],held[--locks]);
        Held &done=held[locks];
        if (!locks) pixels->owner=nullptr;
        if (!pixels->frame) {
            DesktopLock &desktop=done.desktop;
            if (desktop.wide) {
                if (done.writable) copyDesktop(desktop,false);
                desktop.wide.reset();
                if (IsRectEmpty(&desktop.client)) return DD_OK;
            }
            return done.writable ? flushPrimary(reinterpret_cast<Frame *>(desktop.staging.get())) : DD_OK;
        }
        const bool writable=done.writable;
        return writable || pending ? publish() : DD_OK;
    }
    HRESULT WINAPI SetClipper(IDirectDrawClipper *value) override { Hold turn;
        if (value) value->AddRef();
        if (clipper) clipper->Release();
        clipper = value;
        return DD_OK;
    }
    HRESULT WINAPI GetClipper(IDirectDrawClipper **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out = clipper;
        if (!clipper) return DDERR_NOCLIPPERATTACHED;
        clipper->AddRef();
        return DD_OK;
    }
    RECT bounds() const {
        return {0,0,(LONG)desc.dwWidth,(LONG)desc.dwHeight};
    }
    bool contains(const RECT &r) const {
        return r.left >= 0 && r.top >= 0 && r.left < r.right && r.top < r.bottom &&
               r.right <= (LONG)desc.dwWidth && r.bottom <= (LONG)desc.dwHeight;
    }
    // Compressed pixels can only be reached in whole blocks. The last ones may be cut off.
    bool wholeBlocks(const RECT &r) const {
        return !pixels->block || (!(r.left&3) && !(r.top&3) && (!(r.right&3) || r.right==LONG(desc.dwWidth)) && (!(r.bottom&3) || r.bottom==LONG(desc.dwHeight)));
    }
    HRESULT unpacked(Surface **);
    void repack(Surface *open,const RECT &area);
    template<class Pixel>
    Pixel *pixel(LONG x, LONG y) const {
        return reinterpret_cast<Pixel *>(reinterpret_cast<BYTE *>(pixels->frame+1)+y*pixels->frame->pitch)+x;
    }
    HRESULT WINAPI SetColorKey(DWORD flags, DDCOLORKEY *key) override { Hold turn;
        const DWORD type = flags & ~DDCKEY_COLORSPACE;
        if (type == DDCKEY_SRCOVERLAY || type == DDCKEY_DESTOVERLAY) return DDERR_UNSUPPORTED;
        if (type != DDCKEY_SRCBLT && type != DDCKEY_DESTBLT) return DDERR_INVALIDPARAMS;
        const bool src = type == DDCKEY_SRCBLT;
        const DWORD bit = src ? DDSD_CKSRCBLT : DDSD_CKDESTBLT;
        auto &stored = src ? desc.ddckCKSrcBlt : desc.ddckCKDestBlt;
        if (!key) {
            desc.dwFlags &= ~bit;
            stored = {};
            return DD_OK;
        }
        // Stored keys are single colors. Blt overrides can specify inclusive ranges.
        if ((flags & DDCKEY_COLORSPACE) && key->dwColorSpaceLowValue != key->dwColorSpaceHighValue)
            return DDERR_NOCOLORKEYHW;
        stored = {key->dwColorSpaceLowValue,key->dwColorSpaceLowValue};
        desc.dwFlags |= bit;
        return DD_OK;
    }
    HRESULT WINAPI GetColorKey(DWORD flags, DDCOLORKEY *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        if (flags == DDCKEY_SRCOVERLAY || flags == DDCKEY_DESTOVERLAY) return DDERR_UNSUPPORTED;
        if (flags != DDCKEY_SRCBLT && flags != DDCKEY_DESTBLT) return DDERR_INVALIDPARAMS;
        const bool src = flags == DDCKEY_SRCBLT;
        if (!(desc.dwFlags & (src ? DDSD_CKSRCBLT : DDSD_CKDESTBLT))) return DDERR_NOCOLORKEY;
        *out = src ? desc.ddckCKSrcBlt : desc.ddckCKDestBlt;
        return DD_OK;
    }
    static bool match(DWORD pixel, const DDCOLORKEY &key) {
        const DWORD rgb = pixel & 0xffffffu;
        return rgb >= key.dwColorSpaceLowValue && rgb <= key.dwColorSpaceHighValue;
    }
    template<bool useSrc, bool useDest, class Pixel>
    static void keyedRow(Pixel *out, const Pixel *in, LONG width, bool backwards,
                         const DDCOLORKEY *src, const DDCOLORKEY *dst) {
        for (LONG i=0; i<width; ++i) {
            const LONG x = backwards ? width-1-i : i;
            const DWORD color = in[x];
            if constexpr (useSrc) if (match(color,*src)) continue;
            if constexpr (useDest) if (!match(out[x],*dst)) continue;
            out[x] = color;
        }
    }
    HRESULT resolveKeys(Surface *src, DWORD flags, const DDBLTFX *fx,
                        const DDCOLORKEY *&srcKey, const DDCOLORKEY *&dstKey) {
        if (flags & DDBLT_KEYSRC) {
            if (!(src->desc.dwFlags & DDSD_CKSRCBLT)) return DDERR_INVALIDPARAMS;
            srcKey = &src->desc.ddckCKSrcBlt;
        }
        if (flags & DDBLT_KEYDEST) {
            if (!(desc.dwFlags & DDSD_CKDESTBLT)) return DDERR_INVALIDPARAMS;
            dstKey = &desc.ddckCKDestBlt;
        }
        if (flags & (DDBLT_KEYSRCOVERRIDE|DDBLT_KEYDESTOVERRIDE)) {
            if (!fx || fx->dwSize != sizeof *fx) return DDERR_INVALIDPARAMS;
            if (flags & DDBLT_KEYSRCOVERRIDE) {
                if (srcKey) return DDERR_INVALIDPARAMS;
                srcKey = &fx->ddckSrcColorkey;
            }
            if (flags & DDBLT_KEYDESTOVERRIDE) {
                if (dstKey) return DDERR_INVALIDPARAMS;
                dstKey = &fx->ddckDestColorkey;
            }
        }
        if ((srcKey && srcKey->dwColorSpaceLowValue>srcKey->dwColorSpaceHighValue) ||
            (dstKey && dstKey->dwColorSpaceLowValue>dstKey->dwColorSpaceHighValue))
            return DDERR_INVALIDPARAMS;
        return DD_OK;
    }
    HRESULT copy(RECT dst, Surface *src, RECT from, DWORD flags, const DDBLTFX *fx) {
        const DDCOLORKEY *srcKey=nullptr, *dstKey=nullptr;
        HRESULT hr=resolveKeys(src,flags,fx,srcKey,dstKey);
        if (FAILED(hr)) return hr;
        if (!src->contains(from) || IsRectEmpty(&dst) || (!clipper && !contains(dst)))
            return DDERR_INVALIDRECT;
        if (pixels->block) {
            const LONG w=from.right-from.left, h=from.bottom-from.top;
            const bool plain=pixels->special==src->pixels->special && !srcKey && !dstKey && !clipper && dst.right-dst.left==w && dst.bottom-dst.top==h;
            // Whole blocks move as they are, below. Anything else is worked out on plain pixels and packed again.
            if (!plain || !wholeBlocks(dst) || !src->wholeBlocks(from)) {
                if (clipper) REJECT("clipped copy of compressed pixels",flags);
                if (src->pixels->special && !src->pixels->block) REJECT("copy between texture formats",src->pixels->special);
                pixels->pull();
                Surface *open=nullptr, *input=nullptr;
                hr=unpacked(&open);
                if (SUCCEEDED(hr) && src->pixels->block) hr=src->unpacked(&input);
                // Pixels without alpha count as solid here, which a plain copy would not see to.
                if (SUCCEEDED(hr)) hr=open->convertTo<DWORD>(dst,input ? input : src,from,srcKey,dstKey,[](DWORD c) { return c; });
                if (SUCCEEDED(hr)) {
                    dirty(dst);
                    repack(open,dst);
                }
                if (input) input->Release();
                if (open) open->Release();
                return hr;
            }
        }
        if (pixels->special!=src->pixels->special) {
            if (!src->pixels->block || pixels->special) REJECT("copy between texture formats",pixels->special);
            Surface *open=nullptr;
            hr=src->unpacked(&open);
            if (FAILED(hr)) return hr;
            if (srcKey && !(flags & DDBLT_KEYSRCOVERRIDE)) {
                open->desc.dwFlags|=DDSD_CKSRCBLT;
                open->desc.ddckCKSrcBlt=*srcKey;
            }
            hr=copy(dst,open,from,flags,fx);
            open->Release();
            return hr;
        }
        pixels->pull();
        dirty(dst);
        if (pixels->block) {
            const LONG w=from.right-from.left, h=from.bottom-from.top;
            for (LONG y=0;y<(h+3)/4;y++)
                memmove(pixel<BYTE>(dst.left/4*LONG(pixels->block),dst.top/4+y),src->pixel<BYTE>(from.left/4*LONG(pixels->block),from.top/4+y),(w+3)/4*pixels->block);
            return DD_OK;
        }
        if (pixels->frame->format!=src->pixels->frame->format) {
            switch (pixels->frame->format) {
                case LM_XRGB32: {
                    const DWORD kept=pixels->alpha ? ~0u : 0xffffff;
                    return convertTo<DWORD>(dst,src,from,srcKey,dstKey,[=](DWORD c){ return c & kept; });
                }
                case LM_BGR24: return convertTo<BGR24>(dst,src,from,srcKey,dstKey,[](DWORD c){ return c; });
                case LM_RGB555:
                    if (pixels->alpha) return convertTo<WORD>(dst,src,from,srcKey,dstKey,[](DWORD c){ return pack<false>(c)|(c>>16&0x8000); });
                    return convertTo<WORD>(dst,src,from,srcKey,dstKey,pack<false>);
                case LM_ARGB4444:
                    return convertTo<WORD>(dst,src,from,srcKey,dstKey,[](DWORD c){ return (c>>16&0xf000)|(c>>12&0xf00)|(c>>8&0xf0)|(c>>4&15); });
                case LM_RGB565: return convertTo<WORD>(dst,src,from,srcKey,dstKey,pack<true>);
                default: return DDERR_UNSUPPORTED; // Nothing defines how to match palette colors.
            }
        }
        if (pixels->frame->format==LM_BGR24) return copyPixels<BGR24>(dst,src,from,srcKey,dstKey);
        if (pixel_bytes(pixels->frame->format)==2) return copyPixels<WORD>(dst,src,from,srcKey,dstKey);
        return pixel_bytes(pixels->frame->format)==1 ? copyPixels<BYTE>(dst,src,from,srcKey,dstKey)
                         : copyPixels<DWORD>(dst,src,from,srcKey,dstKey);
    }
    template<class Pixel>
    HRESULT copyPixels(RECT dst, Surface *src, RECT from,
                       const DDCOLORKEY *srcKey, const DDCOLORKEY *dstKey) {
        const LONG sw = from.right-from.left, sh = from.bottom-from.top;
        if (!clipper && dst.right-dst.left==sw && dst.bottom-dst.top==sh) {
            copyRows<Pixel>(dst,src,from,srcKey,dstKey);
            return DD_OK;
        }
        const Pixel *input = src->pixel<Pixel>(from.left,from.top);
        DWORD stride = src->pixels->frame->pitch;
        std::unique_ptr<Pixel[]> snapshot;
        RECT overlap;
        if (pixels==src->pixels && IntersectRect(&overlap,&from,&dst)) {
            // One snapshot for the whole operation, including all clip rectangles.
            snapshot.reset(new(std::nothrow) Pixel[sw*sh]);
            if (!snapshot) return DDERR_OUTOFMEMORY;
            for (LONG y=0;y<sh;++y)
                memcpy(snapshot.get()+y*sw,reinterpret_cast<const BYTE *>(input)+y*stride,sw*sizeof(Pixel));
            input = snapshot.get();
            stride = sw*sizeof(Pixel);
        }
        return visiblePieces(dst,[&](RECT piece) {
            stretch(dst,piece,input,stride,sw,sh,srcKey,dstKey);
        });
    }

    // Keep the common unscaled operation allocation-free, including overlapping rows.
    template<class Pixel>
    void copyRows(RECT dst, Surface *src, RECT from, const DDCOLORKEY *srcKey,
                  const DDCOLORKEY *dstKey) {
        const LONG width = dst.right-dst.left, height = dst.bottom-dst.top;
        const bool reverse = pixels==src->pixels && dst.top>from.top && dst.top<from.bottom;
        const bool backwards = pixels==src->pixels && dst.top==from.top && dst.left>from.left;
        for (LONG i=0;i<height;++i) {
            LONG y = reverse ? height-1-i : i;
            Pixel *out = pixel<Pixel>(dst.left,dst.top+y);
            const Pixel *in = src->pixel<Pixel>(from.left,from.top+y);
            if (!srcKey && !dstKey) memmove(out,in,width*sizeof(Pixel));
            else if (!dstKey) keyedRow<true,false>(out,in,width,backwards,srcKey,nullptr);
            else if (!srcKey) keyedRow<false,true>(out,in,width,backwards,nullptr,dstKey);
            else keyedRow<true,true>(out,in,width,backwards,srcKey,dstKey);
        }
    }

    // Clip in destination coordinates. Round the corresponding source interval
    // outward before computing the truncated 16.16 step for each visible piece.
    struct Axis {
        uint32_t first, span, step;
        Axis(LONG start, LONG end, LONG lo, LONG hi, LONG sourceSize) {
            const uint64_t length = (int64_t)end-start;
            first = ((int64_t)lo-start)*sourceSize/length;
            const uint32_t last = (((int64_t)hi-start)*sourceSize+length-1)/length;
            span = last-first;
            step = (span<<16)/(hi-lo);
        }
        uint32_t at(LONG index) const { return first + ((index*step)>>16); }
    };

    // Only CPU-visible cross-format copies need expansion. Presentation stays packed.
    template<class Out,class Pixel,class Convert>
    HRESULT convertRows(RECT dst,Surface *src,RECT from,const DDCOLORKEY *srcKey,
                        const DDCOLORKEY *dstKey,Convert convert) {
        return visiblePieces(dst,[&](RECT visible) {
            Axis sx(dst.left,dst.right,visible.left,visible.right,from.right-from.left);
            Axis sy(dst.top,dst.bottom,visible.top,visible.bottom,from.bottom-from.top);
            LONG width=visible.right-visible.left;
            for (LONG y=visible.top;y<visible.bottom;y++) {
                auto in=src->pixel<Pixel>(from.left,from.top+sy.at(y-visible.top));
                auto out=pixel<Out>(visible.left,y);
                if (!srcKey && !dstKey && sx.step==65536) {
                    for (LONG x=0;x<width;x++) out[x]=convert(in[sx.first+x]);
                    continue;
                }
                for (LONG x=0;x<width;x++) {
                    DWORD raw=in[sx.at(x)];
                    if (srcKey && match(raw,*srcKey)) continue;
                    if (dstKey && !match(out[x],*dstKey)) continue;
                    out[x]=convert(raw);
                }
            }
        });
    }
    template<bool six>
    static DWORD unpack(DWORD c) {
        constexpr unsigned mask=six ? 63 : 31;
        DWORD r=(c>>(10+six))&31, g=(c>>5)&mask, b=c&31;
        return (((r*255+15)/31)<<16) | (((g*255+mask/2)/mask)<<8) | ((b*255+15)/31);
    }
    // Drops low bits, so a color that came from the same format returns unchanged.
    template<bool six>
    static DWORD pack(DWORD c) {
        return six ? (c>>8&0xf800)|(c>>5&0x7e0)|(c>>3&31) : (c>>9&0x7c00)|(c>>6&0x3e0)|(c>>3&31);
    }
    template<class Out,class Pack>
    HRESULT convertTo(RECT dst,Surface *src,RECT from,const DDCOLORKEY *sk,const DDCOLORKEY *dk,Pack pack) {
        // Colors without alpha count as solid.
        const DWORD solid=src->pixels->alpha ? 0 : 0xff000000;
        switch (src->pixels->frame->format) {
            case LM_RGB555: return convertRows<Out,WORD>(dst,src,from,sk,dk,[=](DWORD c){ return pack(unpack<false>(c)|solid|(c & 0x8000 ? 0xff000000 : 0)); });
            case LM_RGB565: return convertRows<Out,WORD>(dst,src,from,sk,dk,[=](DWORD c){ return pack(unpack<true>(c)|solid); });
            case LM_ARGB4444: return convertRows<Out,WORD>(dst,src,from,sk,dk,[=](DWORD c){
                return pack(((c&0xf000)<<12|(c&0xf00)<<8|(c&0xf0)<<4|(c&15))*17); });
            case LM_BGR24: return convertRows<Out,BGR24>(dst,src,from,sk,dk,[=](DWORD c){ return pack(c|solid); });
            case LM_XRGB32: return convertRows<Out,DWORD>(dst,src,from,sk,dk,[=](DWORD c){ return pack(c|solid); });
            case LM_INDEX8: {
                if (!src->palette) return DDERR_NOPALETTEATTACHED;
                PALETTEENTRY colors[256];
                HRESULT hr=src->palette->GetEntries(0,0,256,colors);
                if (FAILED(hr)) return hr;
                return convertRows<Out,BYTE>(dst,src,from,sk,dk,[&](DWORD i) {
                    const auto &c=colors[i];
                    return pack(DWORD(c.peRed<<16 | c.peGreen<<8 | c.peBlue)|solid);
                });
            }
            default: return DDERR_UNSUPPORTED;
        }
    }

    template<class Pixel>
    void stretch(RECT dst, RECT visible, const Pixel *src, DWORD stride, LONG sw, LONG sh,
                 const DDCOLORKEY *srcKey, const DDCOLORKEY *dstKey) {
        Axis sx(dst.left,dst.right,visible.left,visible.right,sw);
        Axis sy(dst.top,dst.bottom,visible.top,visible.bottom,sh);
        const LONG width = visible.right-visible.left;
        for (LONG y=visible.top; y<visible.bottom; ++y) {
            const BYTE *row = reinterpret_cast<const BYTE *>(src) + stride*sy.at(y-visible.top);
            const Pixel *in = reinterpret_cast<const Pixel *>(row);
            Pixel *out = pixel<Pixel>(visible.left,y);
            if (!srcKey && !dstKey) {
                if (sx.step==65536) memcpy(out,in+sx.first,width*sizeof(Pixel));
                else for (LONG i=0;i<width;i++) out[i] = in[sx.at(i)];
            } else {
                for (LONG i=0;i<width;i++) {
                    const DWORD color = in[sx.at(i)];
                    if (srcKey && match(color,*srcKey)) continue;
                    if (dstKey && !match(out[i],*dstKey)) continue;
                    out[i] = color;
                }
            }
        }
    }

    template<class Operation>
    HRESULT visiblePieces(RECT dst, Operation apply) {
        if (!clipper) {
            if (!contains(dst)) return DDERR_INVALIDRECT;
            apply(dst);
            return DD_OK;
        }
        if (IsRectEmpty(&dst)) return DDERR_INVALIDRECT;
        RECT screen = bounds(), visible;
        if (!IntersectRect(&visible,&screen,&dst)) return DD_OK;

        // Query through the public interface. Most regions fit in the inline buffer.
        DWORD size = 0;
        HRESULT hr = clipper->GetClipList(&visible,nullptr,&size);
        if (FAILED(hr)) return hr;
        if (size<sizeof(RGNDATAHEADER)) return DDERR_INVALIDPARAMS;
        alignas(RGNDATA) BYTE local[sizeof(RGNDATAHEADER)+8*sizeof(RECT)];
        std::unique_ptr<BYTE[]> heap;
        if (size>sizeof local) {
            heap.reset(new(std::nothrow) BYTE[size]);
            if (!heap) return DDERR_OUTOFMEMORY;
        }
        auto data = reinterpret_cast<RGNDATA *>(heap ? heap.get() : local);
        const DWORD capacity = size;
        hr = clipper->GetClipList(&visible,data,&size);
        if (FAILED(hr)) return hr;
        if (size>capacity || size<sizeof(RGNDATAHEADER) ||
            data->rdh.nCount>(size-sizeof(RGNDATAHEADER))/sizeof(RECT)) return DDERR_INVALIDPARAMS;
        for (DWORD i=0;i<data->rdh.nCount;i++) {
            RECT r, piece;
            memcpy(&r,data->Buffer+i*sizeof r,sizeof r);
            if (IntersectRect(&piece,&r,&visible)) apply(piece);
        }
        return DD_OK;
    }
    HRESULT validateSource(IDirectDrawSurface *src, Surface **out) {
        if (!src) return DDERR_INVALIDPARAMS;
        // Reject foreign COM implementations before accessing private fields.
        if (memcmp(static_cast<IDirectDrawSurface *>(this),src,sizeof(void *)) != 0)
            return DDERR_INVALIDOBJECT;
        auto source = static_cast<Surface *>(src);
        if (source->draw != draw || !source->pixels->frame) return DDERR_INVALIDPARAMS;
        if (source->surfaceLost()) return DDERR_SURFACELOST;
        if (busy() || source->busy()) return DDERR_SURFACEBUSY;
        if (pixels->frame || !source->pixels->ahead) source->pixels->pull(); // The display can take it from the graphics card.
        // Only copies between surfaces with storage know these formats.
        if (source->pixels->special && !pixels->frame) REJECT("texture format on the display",source->pixels->special);
        *out = source;
        return DD_OK;
    }
    HRESULT WINAPI BltFast(DWORD x,DWORD y,IDirectDrawSurface *src,RECT *rect,DWORD flags) override { Hold turn;
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (flags & ~(DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY|DDBLTFAST_DESTCOLORKEY)) REJECT("BltFast flags",flags);
        if (clipper) return DDERR_BLTFASTCANTCLIP;
        Surface *source;
        HRESULT hr = validateSource(src,&source);
        if (FAILED(hr)) return hr;
        RECT from = rect ? *rect : source->bounds();
        if (!source->contains(from) || x>=desc.dwWidth || y>=desc.dwHeight) return DDERR_INVALIDRECT;
        DWORD keys = 0;
        if (flags & DDBLTFAST_SRCCOLORKEY) keys |= DDBLT_KEYSRC;
        if (flags & DDBLTFAST_DESTCOLORKEY) keys |= DDBLT_KEYDEST;
        RECT to={(LONG)x,(LONG)y,(LONG)x+from.right-from.left,(LONG)y+from.bottom-from.top};
        if (pixels->frame) return drawn(copy(to,source,from,keys,nullptr));
        if (!contains(to)) return DDERR_INVALIDRECT;
        const DDCOLORKEY *key=nullptr, *destKey=nullptr;
        hr=resolveKeys(source,keys,nullptr,key,destKey);
        return FAILED(hr) ? hr : presentRect(&to,source,&from,0,key,destKey);
    }
    HRESULT WINAPI Blt(RECT *dst, IDirectDrawSurface *src, RECT *rect, DWORD flags, DDBLTFX *fx) override { Hold turn;
        if (surfaceLost()) return DDERR_SURFACELOST;
        constexpr DWORD keys = DDBLT_KEYSRC|DDBLT_KEYDEST|DDBLT_KEYSRCOVERRIDE|DDBLT_KEYDESTOVERRIDE;
        if (flags & DDBLT_DEPTHFILL) {
            if (!isDepth() || src || !fx || fx->dwSize!=sizeof *fx || (flags & ~(DDBLT_WAIT|DDBLT_ASYNC|DDBLT_DEPTHFILL))) return DDERR_INVALIDPARAMS;
            const RECT area=dst ? *dst : bounds();
            return contains(area) ? fillDepth(area,fx->dwFillDepth) : DDERR_INVALIDRECT;
        }
        if (flags & ~(DDBLT_WAIT|DDBLT_ASYNC|DDBLT_COLORFILL|DDBLT_ROP|DDBLT_DDFX|keys)) REJECT("Blt flags",flags);
        int raster=-1;
        if (flags & (DDBLT_ROP|DDBLT_DDFX)) {
            if (!fx || fx->dwSize!=sizeof *fx || (flags & DDBLT_COLORFILL)) return DDERR_INVALIDPARAMS;
            if (flags & DDBLT_ROP) {
                const DWORD code=fx->dwROP>>16&0xff;
                flags &= ~DDBLT_ROP;
                if (fx->dwROP==BLACKNESS || fx->dwROP==WHITENESS) {
                    DDBLTFX fill{};
                    fill.dwSize=sizeof fill;
                    fill.dwFillColor=fx->dwROP==WHITENESS ? ~0u : 0;
                    return Blt(dst,nullptr,nullptr,(flags & DDBLT_WAIT)|DDBLT_COLORFILL,&fill);
                }
                if (code%17) {
                    static LONG seen;
                    if (!InterlockedExchange(&seen,1)) std::fprintf(stderr,"LegacyMetal unsupported raster operation %08lx\n",(unsigned long)fx->dwROP);
                    return DDERR_NORASTEROPHW;
                }
                if (fx->dwROP!=SRCCOPY) {
                    if (flags & keys) REJECT("raster operation flags",flags);
                    raster=code&15;
                }
            }
            if (flags & DDBLT_DDFX) {
                flags &= ~DDBLT_DDFX;
                constexpr DWORD mirrors=DDBLTFX_MIRRORLEFTRIGHT|DDBLTFX_MIRRORUPDOWN;
                if (fx->dwDDFX & ~(mirrors|DDBLTFX_NOTEARING)) REJECT("Blt effects",fx->dwDDFX);
                if (fx->dwDDFX & mirrors) {
                    Surface *original;
                    HRESULT hr=validateSource(src,&original);
                    if (FAILED(hr)) return hr;
                    original->pixels->pull();
                    IDirectDrawSurface *flipped=nullptr;
                    hr=original->mirrored(rect ? *rect : original->bounds(),fx->dwDDFX,&flipped);
                    if (FAILED(hr)) return hr;
                    hr=Blt(dst,flipped,nullptr,flags|(raster<0 ? 0 : DDBLT_ROP),fx);
                    flipped->Release();
                    return hr;
                }
            }
        }
        if (raster>=0) return combine(dst ? *dst : bounds(),src,rect,raster);
        if ((flags & keys) && (flags & DDBLT_COLORFILL)) return DDERR_UNSUPPORTED;
        if (flags & DDBLT_COLORFILL) {
            if (src || rect || !fx || fx->dwSize!=sizeof *fx) return DDERR_INVALIDPARAMS;
            if (busy()) return DDERR_SURFACEBUSY;
            if (!pixels->frame) return presentRect(dst,nullptr,nullptr,fx->dwFillColor);
            if (pixels->block) REJECT("fill of compressed pixels",flags);
            pixels->pull();
            dirty(dst ? *dst : bounds());
            return drawn(visiblePieces(dst ? *dst : bounds(),[&](RECT area) {
                for (LONG y=area.top;y<area.bottom;++y) {
                    LONG width=area.right-area.left;
                    if (pixel_bytes(pixels->frame->format)==1) memset(pixel<BYTE>(area.left,y),fx->dwFillColor,width);
                    else if (pixels->frame->format==LM_BGR24)
                        std::fill_n(pixel<BGR24>(area.left,y),width,fx->dwFillColor);
                    else if (pixel_bytes(pixels->frame->format)==2)
                        std::fill_n(pixel<WORD>(area.left,y),width,(WORD)fx->dwFillColor);
                    else std::fill_n(pixel<DWORD>(area.left,y),width,fx->dwFillColor);
                }
            }));
        }
        Surface *source;
        HRESULT hr = validateSource(src,&source);
        if (FAILED(hr)) return hr;
        if (pixels->frame) return drawn(copy(dst ? *dst : bounds(),source,rect ? *rect : source->bounds(),flags,fx));
        const DDCOLORKEY *key=nullptr, *destKey=nullptr;
        hr=resolveKeys(source,flags,fx,key,destKey);
        if (FAILED(hr)) return hr;
        return presentRect(dst,source,rect,0,key,destKey);
    }
    // Pixels changed. Hand them to the program's memory or the display.
    HRESULT drawn(HRESULT hr) {
        if (SUCCEEDED(hr)) pixels->push(); // A refused draw never read the current pixels.
        return publish(hr);
    }
    // Bitwise raster operations. Bit source*2+destination of the code is the result, so
    // every pixel format can work on whole bytes.
    HRESULT combine(RECT dst,IDirectDrawSurface *src,RECT *rect,int code) {
        if (busy()) return DDERR_SURFACEBUSY;
        if (IsRectEmpty(&dst)) return DDERR_INVALIDRECT;
        if (pixels->block) REJECT("raster operation on compressed pixels",code);
        IDirectDrawSurface *made=nullptr;
        Surface *input=nullptr;
        if ((code>>2)!=(code&3)) {
            // Scale and convert first. The copy also protects overlapping rectangles.
            Surface *source;
            HRESULT hr=validateSource(src,&source);
            if (FAILED(hr)) return hr;
            source->pixels->pull();
            DDSURFACEDESC d{};
            d.dwSize=sizeof d;
            d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT;
            d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
            d.dwWidth=dst.right-dst.left;
            d.dwHeight=dst.bottom-dst.top;
            d.ddpfPixelFormat=desc.ddpfPixelFormat;
            hr=draw->CreateSurface(&d,&made,nullptr);
            if (FAILED(hr)) return hr;
            input=static_cast<Surface *>(made);
            hr=input->copy(input->bounds(),source,rect ? *rect : source->bounds(),0,nullptr);
            if (FAILED(hr)) {
                made->Release();
                return hr;
            }
        }
        const LONG size=pixels->frame ? pixel_bytes(pixels->frame->format) : 4;
        const BYTE both=code&8 ? 255 : 0, only=code&4 ? 255 : 0, under=code&2 ? 255 : 0, none=code&1 ? 255 : 0;
        auto apply=[&](BYTE *out,LONG left,LONG y,LONG width) {
            const BYTE *in=input ? input->pixel<BYTE>((left-dst.left)*size,y-dst.top) : nullptr;
            for (LONG x=0;x<width*size;x++) {
                const BYTE s=in ? in[x] : 0, d=out[x];
                out[x]=BYTE((s&d&both)|(s&~d&only)|(~s&d&under)|(~s&~d&none));
            }
        };
        HRESULT hr;
        if (pixels->frame) {
            pixels->pull();
            dirty(dst);
            hr=drawn(visiblePieces(dst,[&](RECT r) {
                for (LONG y=r.top;y<r.bottom;y++) apply(pixel<BYTE>(r.left*size,y),r.left,y,r.right-r.left);
            }));
        } else {
            // The desktop has no storage here. A lock reads it and shows the result.
            DDSURFACEDESC l{};
            l.dwSize=sizeof l;
            hr=Lock(&dst,&l,0,nullptr);
            if (SUCCEEDED(hr)) {
                for (LONG y=dst.top;y<dst.bottom;y++)
                    apply(static_cast<BYTE *>(l.lpSurface)+(y-dst.top)*l.lPitch,dst.left,y,dst.right-dst.left);
                hr=Unlock(l.lpSurface);
            }
        }
        if (made) made->Release();
        return hr;
    }
    // Data that programs attach to a surface.
    struct Note {
        GUID id;
        DWORD flags,size,version;
        BYTE *bytes;
        IUnknown *object;
        Note *next;
    };
    Note *notes=nullptr;
    Note **findNote(REFGUID id) {
        Note **at=&notes;
        while (*at && (*at)->id!=id) at=&(*at)->next;
        return at;
    }
    static void freeNote(Note **at) {
        Note *note=*at;
        *at=note->next;
        if (note->object) note->object->Release();
        delete[] note->bytes;
        delete note;
    }
    // Zero says that the content can change without DirectDraw noticing.
    static DWORD freshVersion() { return SurfacePixels::nextVersion(); }
    DWORD contentVersion() const { return !pixels->frame || pixels->client ? 0 : pixels->version; }
    HRESULT setNote(REFGUID id,void *data,DWORD size,DWORD flags) {
        const bool object=flags & DDSPD_IUNKNOWNPOINTER;
        if (!data || !size || (flags & ~(DDSPD_IUNKNOWNPOINTER|DDSPD_VOLATILE)) || (object && size!=sizeof(IUnknown *)))
            return DDERR_INVALIDPARAMS;
        auto note=new(std::nothrow) Note{id,flags,size,contentVersion(),nullptr,nullptr,nullptr};
        if (!note) return DDERR_OUTOFMEMORY;
        if (object) {
            note->object=static_cast<IUnknown *>(data);
            note->object->AddRef();
        } else {
            note->bytes=new(std::nothrow) BYTE[size];
            if (!note->bytes) {
                delete note;
                return DDERR_OUTOFMEMORY;
            }
            memcpy(note->bytes,data,size);
        }
        Note **at=findNote(id);
        if (*at) freeNote(at);
        note->next=notes;
        notes=note;
        return DD_OK;
    }
    HRESULT getNote(REFGUID id,void *out,DWORD *size) {
        if (!size) return DDERR_INVALIDPARAMS;
        Note *note=*findNote(id);
        if (!note) return DDERR_NOTFOUND;
        if ((note->flags & DDSPD_VOLATILE) && (!contentVersion() || note->version!=contentVersion())) return DDERR_EXPIRED;
        const DWORD room=*size;
        *size=note->size;
        if (room<note->size) return DDERR_MOREDATA;
        if (!out) return DDERR_INVALIDPARAMS;
        if (note->object) {
            note->object->AddRef();
            memcpy(out,&note->object,sizeof note->object);
        } else memcpy(out,note->bytes,note->size);
        return DD_OK;
    }
    HRESULT dropNote(REFGUID id) {
        Note **at=findNote(id);
        if (!*at) return DDERR_NOTFOUND;
        freeNote(at);
        return DD_OK;
    }
    // Replace the storage with memory that the program provides and frees.
    HRESULT redefine(const DDSURFACEDESC &d,DWORD flags) {
        constexpr DWORD allowed=DDSD_LPSURFACE|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PITCH|DDSD_PIXELFORMAT;
        if (flags) return DDERR_INVALIDPARAMS;
        if (d.dwFlags & DDSD_CAPS) return DDERR_INVALIDCAPS;
        if ((d.dwFlags & ~allowed) || !(d.dwFlags & DDSD_LPSURFACE) ||
            ((d.dwFlags & DDSD_WIDTH) && !(d.dwFlags & DDSD_PITCH))) return DDERR_INVALIDPARAMS;
        if (!pixels->frame || root || draw->primary==this || !(desc.ddsCaps.dwCaps & DDSCAPS_SYSTEMMEMORY))
            return DDERR_INVALIDSURFACETYPE;
        if (busy()) return DDERR_SURFACEBUSY;
        if (pixels->refs>1) REJECT("SetSurfaceDesc on a duplicated surface",d.dwFlags);
        if (pixels->special && !(d.dwFlags & DDSD_PIXELFORMAT)) REJECT("SetSurfaceDesc on a texture format",pixels->special);
        DWORD format=pixels->frame->format;
        if (d.dwFlags & DDSD_PIXELFORMAT) {
            HRESULT hr=readFormat(d.ddpfPixelFormat,format);
            if (FAILED(hr)) return hr;
        }
        const DWORD width=d.dwFlags & DDSD_WIDTH ? d.dwWidth : desc.dwWidth;
        const DWORD height=d.dwFlags & DDSD_HEIGHT ? d.dwHeight : desc.dwHeight;
        if (!width || !height || width>LM_MAX_DIM || height>LM_MAX_DIM) return DDERR_INVALIDPARAMS;
        auto next=SurfacePixels::create(format,width,height);
        if (!next) return DDERR_OUTOFMEMORY;
        if (!next->adopt(d.lpSurface,d.dwFlags & DDSD_PITCH ? d.lPitch : desc.lPitch)) {
            delete next;
            return DDERR_INVALIDPARAMS;
        }
        delete pixels;
        pixels=next;
        desc.dwWidth=width;
        desc.dwHeight=height;
        desc.lPitch=pixels->clientPitch;
        desc.ddpfPixelFormat=d.dwFlags & DDSD_PIXELFORMAT ? d.ddpfPixelFormat : pixelFormat(format);
        return DD_OK;
    }
    // A mirrored copy of one rectangle with the same keys and palette. Every other path,
    // including scaling, keys, conversion and presentation, can then treat it as a source.
    HRESULT mirrored(const RECT &from,DWORD effects,IDirectDrawSurface **out) {
        if (!contains(from)) return DDERR_INVALIDRECT;
        if (pixels->block) {
            Surface *open=nullptr;
            HRESULT hr=unpacked(&open);
            if (FAILED(hr)) return hr;
            if (desc.dwFlags & DDSD_CKSRCBLT) { open->desc.dwFlags|=DDSD_CKSRCBLT; open->desc.ddckCKSrcBlt=desc.ddckCKSrcBlt; }
            hr=open->mirrored(from,effects,out);
            open->Release();
            return hr;
        }
        DDSURFACEDESC d=desc;
        d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT|(desc.dwFlags & (DDSD_CKSRCBLT|DDSD_CKDESTBLT));
        d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
        d.dwWidth=from.right-from.left;
        d.dwHeight=from.bottom-from.top;
        HRESULT hr=draw->CreateSurface(&d,out,nullptr);
        if (FAILED(hr)) return hr;
        auto copy=static_cast<Surface *>(*out);
        const DWORD size=pixel_bytes(pixels->frame->format);
        for (DWORD y=0;y<d.dwHeight;y++) {
            const BYTE *in=pixel<BYTE>(0,effects & DDBLTFX_MIRRORUPDOWN ? from.bottom-1-y : from.top+y)+from.left*size;
            BYTE *row=copy->pixel<BYTE>(0,y);
            if (!(effects & DDBLTFX_MIRRORLEFTRIGHT)) memcpy(row,in,d.dwWidth*size);
            else for (DWORD x=0;x<d.dwWidth;x++) memcpy(row+x*size,in+(d.dwWidth-1-x)*size,size);
        }
        if (palette) copy->SetPalette(palette);
        return DD_OK;
    }
    HRESULT clientBounds(RECT &client) {
        // Without a clipper DirectDraw writes to the desktop at the given position. Only
        // the part inside the game's own window can be shown here.
        HWND window = draw->hwnd;
        if (clipper) {
            DWORD pid = 0;
            if (FAILED(clipper->GetHWnd(&window))) return DDERR_NOCLIPPERATTACHED;
            if (!draw->hwnd && window && GetWindowThreadProcessId(window,&pid) && pid==GetCurrentProcessId())
                draw->hwnd = window;
            if (window != draw->hwnd) return DDERR_NOCLIPPERATTACHED;
        }
        client = {};
        if (!window) return DD_OK; // No part of the desktop belongs to this program.
        POINT origin{};
        if (!GetClientRect(window,&client) || !ClientToScreen(window,&origin))
            return DDERR_INVALIDPARAMS;
        if (client.right>LM_MAX_DIM || client.bottom>LM_MAX_DIM) return DDERR_UNSUPPORTED;
        OffsetRect(&client,origin.x,origin.y);
        return DD_OK;
    }
    HRESULT submit(Frame *f, const RECT &client) {
        return draw->submit(f,client);
    }
    static Box localBox(const RECT &r, const RECT &client) {
        return {DWORD(r.left-client.left), DWORD(r.top-client.top),
                DWORD(r.right-r.left), DWORD(r.bottom-r.top)};
    }
    // A lock that reaches outside the window gets a separate buffer. Its pixels outside
    // the client start black and are discarded on Unlock.
    void copyDesktop(DesktopLock &lock,bool toDesktop) {
        if (IsRectEmpty(&lock.client)) return;
        auto f=reinterpret_cast<Frame *>(lock.staging.get());
        const LONG pitch=(lock.area.right-lock.area.left)*4;
        for (DWORD y=0;y<f->src_height;y++) {
            BYTE *wide=lock.wide.get()+(lock.client.top-lock.area.top+LONG(y))*pitch+(lock.client.left-lock.area.left)*4;
            BYTE *row=reinterpret_cast<BYTE *>(f+1)+y*f->pitch;
            if (toDesktop) memcpy(wide,row,f->pitch);
            else memcpy(row,wide,f->pitch);
        }
    }
    HRESULT lockDesktop(DesktopLock &lock,const RECT &area,const RECT &visible,DDSURFACEDESC *out,DWORD flags) {
        const DWORD width=area.right-area.left, height=area.bottom-area.top;
        lock.wide.reset(new(std::nothrow) BYTE[width*height*4]());
        if (!lock.wide) return DDERR_OUTOFMEMORY;
        lock.area=area;
        lock.client=visible;
        if (!IsRectEmpty(&visible)) {
            // The caller need not rewrite the whole client, so always read it first.
            RECT inside=visible;
            HRESULT hr=lockPrimary(lock,&inside,out,flags & ~DDLOCK_WRITEONLY);
            if (FAILED(hr)) {
                lock.wide.reset();
                return hr;
            }
            copyDesktop(lock,true);
        }
        out->lPitch=width*4;
        out->lpSurface=lock.wide.get();
        out->dwFlags |= DDSD_LPSURFACE;
        return DD_OK;
    }
    HRESULT lockPrimary(DesktopLock &lock,RECT *rect, DDSURFACEDESC *out, DWORD flags) {
        if ((flags&DDLOCK_READONLY) && (flags&DDLOCK_WRITEONLY)) return DDERR_INVALIDPARAMS;
        RECT client, visible, area=rect ? *rect : bounds();
        HRESULT hr = clientBounds(client);
        if (FAILED(hr)) return hr;
        IntersectRect(&visible,&client,&area);
        if (!rect || !EqualRect(rect,&visible)) {
            if (!contains(area)) return DDERR_INVALIDRECT;
            return lockDesktop(lock,area,visible,out,flags);
        }
        if (IsRectEmpty(&visible)) return DDERR_INVALIDRECT;
        Box box = localBox(visible,client);
        DWORD bytes = sizeof(Frame)+box.width*box.height*4;
        if (bytes>lock.capacity) {
            auto next = new(std::nothrow) BYTE[bytes];
            if (!next) return DDERR_OUTOFMEMORY;
            lock.staging.reset(next);
            lock.capacity = bytes;
        }
        auto f = new(lock.staging.get()) Frame{LM_FRAME_VERSION,bytes,LM_READ,0,0,0,box.width,box.height,
                                          sizeof(Frame),box.width*4,0,0,{},box,{},0,0,0,0,{},0};
        if (!(flags&DDLOCK_WRITEONLY)) {
            hr = submit(f,client);
            if (FAILED(hr)) return hr;
        }
        out->lPitch = f->pitch;
        out->lpSurface = f+1;
        out->dwFlags |= DDSD_LPSURFACE;
        return DD_OK;
    }
    HRESULT flushPrimary(Frame *f) {
        RECT client;
        HRESULT hr = clientBounds(client);
        if (FAILED(hr)) return hr;
        // Preserve the client-relative origin if the window moved during Lock.
        DWORD width=client.right-client.left, height=client.bottom-client.top;
        auto &box = f->dest;
        if (box.x>=width || box.y>=height) return DD_OK;
        box.width = std::min<DWORD>(box.width,width-box.x);
        box.height = std::min<DWORD>(box.height,height-box.y);
        f->source = {0,0,box.width,box.height};
        f->op = box.width==width && box.height==height && width==f->src_width &&
                height==f->src_height ? LM_BLIT : LM_PATCH;
        return submit(f,client);
    }
    // A logical display owns native pixels. The application window remains the
    // presentation target and the host desktop mode is never changed.
    bool pending=false, published=false;
    HRESULT publish(HRESULT hr=DD_OK,bool flip=false) {
        if (FAILED(hr) || draw->primary!=this || !pixels->frame) return hr;
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (locks || dc) {
            pending=true; // The last Unlock or ReleaseDC shows it.
            return DD_OK;
        }
        if (indexed() && !palette) return DD_OK;
        // Some games show their window only after mode and primary creation.
        if (draw->fullscreen.changing) return DDERR_SURFACEBUSY;
        if (!draw->fullscreen.window && !draw->fullscreen.enter(draw->hwnd)) return DDERR_UNSUPPORTED;
        if (!draw->fullscreen.cover()) return DDERR_GENERIC;
        RECT client;
        if (!GetClientRect(draw->hwnd,&client)) return DDERR_INVALIDPARAMS;
        if (IsRectEmpty(&client)) return DD_OK;
        if (indexed()) {
            hr=snapshotPalette();
            if (FAILED(hr)) return hr;
        }
        pending=false;
        pixels->frame->keys={};
        pixels->frame->op=LM_BLIT;
        pixels->frame->paced=flip;
        // A picture made for the shape of the window fills it.
        pixels->frame->dest=draw->windowShaped ? Box{0,0,DWORD(client.right),DWORD(client.bottom)} :
            picture_box(draw->mode.width,draw->mode.height,client.right,client.bottom);
        if (!showDrawn(client)) {
            pixels->arrive();
            stamp(pixels->frame);
            hr=submit(pixels->frame,client);
        }
        if (SUCCEEDED(hr)) {
            published=true;
            draw->fullscreen.confine(draw->mode.width,draw->mode.height);
        }
        return hr;
    }
    // A picture that Direct3D drew goes to the display without a detour through memory. The frame says where to.
    bool showDrawn(const RECT &client) {
        auto &p=*pixels;
        if (!p.ahead || (indexed() && (!palette || p.shownVersion!=static_cast<Palette *>(palette)->version))) return false;
        Frame f=*p.frame;
        f.offset=coreShown(p.twin);
        if (!f.offset) return false;
        f.op=LM_PICTURE;
        f.size=sizeof f;
        if (p.converted()) f.format=LM_XRGB32;
        f.stampLo=f.stampHi=f.baseLo=f.baseHi=0;
        return SUCCEEDED(submit(&f,client));
    }
    HRESULT snapshotPalette() {
        if (!palette) return DDERR_NOPALETTEATTACHED;
        auto entries=reinterpret_cast<PALETTEENTRY *>(
            reinterpret_cast<BYTE *>(pixels->frame)+pixels->frame->size-LM_PALETTE_BYTES);
        return palette->GetEntries(0,0,256,entries);
    }
    HRESULT presentRect(RECT *dst, Surface *src, RECT *crop, DWORD fillColor,
                        const DDCOLORKEY *key=nullptr, const DDCOLORKEY *destKey=nullptr) {
        RECT whole=bounds();
        if (!dst) dst=&whole;
        if (IsRectEmpty(dst) || (crop && !src->contains(*crop))) return DDERR_INVALIDRECT;
        // Many programs name the whole picture as a part.
        const RECT all=src ? src->bounds() : RECT{};
        if (crop && EqualRect(crop,&all)) crop=nullptr;
        RECT client, visible;
        HRESULT hr = clientBounds(client);
        if (FAILED(hr)) return hr;
        if (!IntersectRect(&visible,&client,dst)) return DD_OK;

        // A solid fill has a single source texel, independent of its output size.
        struct { Frame header; DWORD color; } fill = {
            {LM_FRAME_VERSION,sizeof(fill),LM_BLIT,0,0,0,1,1,sizeof(Frame),4,0,0,{},{},{},0,0,0,0,{},0},fillColor
        };
        Frame *f = src ? src->pixels->frame : &fill.header;
        if (src && src->indexed()) {
            hr=src->snapshotPalette();
            if (FAILED(hr)) return hr;
        }
        f->keys={};
        f->paced=0;
        if (!key && !destKey && !crop && EqualRect(dst,&client)) {
            f->op = LM_BLIT;
            f->dest = {}; // An earlier partial draw may have left a box here.
            if (src && src->showDrawn(client)) return DD_OK;
            if (src) { src->pixels->arrive(); stamp(f); }
            return submit(f,client);
        }
        if (src) src->pixels->arrive();
        RECT from = crop ? *crop : (src ? src->bounds() : RECT{0,0,1,1});
        Axis x(dst->left,dst->right,visible.left,visible.right,from.right-from.left);
        Axis y(dst->top,dst->bottom,visible.top,visible.bottom,from.bottom-from.top);
        f->op = LM_PATCH;
        if (key) {
            f->keys.flags |= LM_SOURCE_KEY;
            f->keys.low=key->dwColorSpaceLowValue;
            f->keys.high=key->dwColorSpaceHighValue;
        }
        if (destKey) {
            f->keys.flags |= LM_DEST_KEY;
            f->keys.destLow=destKey->dwColorSpaceLowValue;
            f->keys.destHigh=destKey->dwColorSpaceHighValue;
        }
        f->source = {DWORD(from.left)+x.first,DWORD(from.top)+y.first,x.span,y.span};
        f->dest = localBox(visible,client);
        return submit(f,client);
    }
    // Only the logical primary and its implicit buffers follow activation.
    // Sample the owning thread. A loading thread can have no active window.
    SurfacePixels *gdi=nullptr; // Storage that began as the front of a logical primary
    bool lost=false, observedActive=false, suspended=false;
    Mode made=draw->mode; // A lost primary only returns in the mode it was created for
    DWORD windowThread=0;
    bool inactive() {
        // A minimized HWND can remain active on its own input queue.
        if (IsIconic(draw->hwnd)) {
            if (!suspended && !draw->releaseFrame(LM_SUSPEND_VIEW)) draw->detach();
            suspended=true;
            return true;
        }
        if (GetCurrentThreadId()!=windowThread) {
            GUITHREADINFO state{};
            state.cbSize=sizeof state;
            if (!GetGUIThreadInfo(windowThread,&state)) return true;
            if (state.hwndActive==draw->hwnd) observedActive=true;
            return observedActive && state.hwndActive!=draw->hwnd;
        }
        bool active=GetActiveWindow()==draw->hwnd;
        observedActive |= active;
        return observedActive && !active;
    }
    bool surfaceLost() {
        Surface *front=root ? root : this;
        if (!front->windowThread) return front->lost;
        if (!front->suspended && front->inactive()) front->lost=true;
        return front->lost;
    }
    HRESULT WINAPI IsLost() override { return surfaceLost() ? DDERR_SURFACELOST : DD_OK; }
    // Only depth buffers can be attached.
    HRESULT WINAPI AddAttachedSurface(IDirectDrawSurface *other) override { Hold turn;
        if (!other) return DDERR_INVALIDPARAMS;
        Surface *s=draw->surfaces;
        while (s && s!=other) s=s->following;
        if (!s || !s->isDepth() || isDepth()) return DDERR_CANNOTATTACHSURFACE;
        if (depth) return DDERR_SURFACEALREADYATTACHED;
        s->AddRef();
        depth=s;
        return DD_OK;
    }
    STUB(AddOverlayDirtyRect,RECT *)
    STUB(BltBatch,DDBLTBATCH *,DWORD,DWORD)
    // Members of a flip chain and levels of a texture were attached by DirectDraw itself and stay together.
    HRESULT WINAPI DeleteAttachedSurface(DWORD flags,IDirectDrawSurface *other) override { Hold turn;
        if (flags) return DDERR_INVALIDPARAMS;
        if (depth && (!other || other==depth)) {
            depth->Release();
            depth=nullptr;
            return DD_OK;
        }
        for (auto member=next;member && member!=this;member=member->next)
            if (!other || member==other) return DDERR_CANNOTDETACHSURFACE;
        return DDERR_SURFACENOTATTACHED;
    }
    // Everything that hangs directly on this surface
    template<class F> void eachAttached(F use) {
        if (flips() && next && !use(next)) return;
        if (smaller && !use(smaller)) return;
        if (root==this) for (auto s=side;s;s=s->side) if (!use(s)) return;
        if (depth) use(depth);
    }
    HRESULT WINAPI EnumAttachedSurfaces(void *ctx,LPDDENUMSURFACESCALLBACK callback) override { Hold turn;
        if (!callback) return DDERR_INVALIDPARAMS;
        eachAttached([&](Surface *s) {
            DDSURFACEDESC attached=s->desc;
            s->AddRef(); // The callback owns the returned reference.
            return callback(s,&attached,ctx)!=DDENUMRET_CANCEL;
        });
        return DD_OK;
    }
    STUB(EnumOverlayZOrders,DWORD,void *,LPDDENUMSURFACESCALLBACK)
    void swapStorage(Surface *other) {
        std::swap(pixels,other->pixels);
    }
    bool chainBusy() const {
        auto member=this;
        do {
            if (member->locks || member->dc) return true;
            member=member->next;
        } while (member && member!=this);
        return false;
    }
    HRESULT WINAPI Flip(IDirectDrawSurface *target,DWORD flags) override { Hold turn; return flip(target,flags); }
    HRESULT flip(IDirectDrawSurface *target,DWORD flags) {
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (root!=this || !flips()) return DDERR_NOTFLIPPABLE;
        const DWORD interval=flags>>24;
        if ((flags & 0xffffff & ~(DDFLIP_WAIT|DDFLIP_DONOTWAIT|DDFLIP_NOVSYNC)) || interval>4) REJECT("Flip flags",flags);
        const bool paced=!(flags & DDFLIP_NOVSYNC);
        if (chainBusy()) return DDERR_SURFACEBUSY;
        // The flip itself takes one refresh. Longer intervals wait for the others first.
        if (paced && draw->primary==this)
            for (DWORD i=1;i<interval;i++) draw->WaitForVerticalBlank(DDWAITVB_BLOCKBEGIN,nullptr);
        if (target) {
            for (auto member=next;member!=this;member=member->next) {
                if (member==target) {
                    swapStorage(member);
                    return publish(DD_OK,paced);
                }
            }
            return DDERR_INVALIDPARAMS;
        }
        for (auto member=this;member->next!=this;member=member->next)
            member->swapStorage(member->next);
        return publish(DD_OK,paced);
    }
    HRESULT WINAPI GetAttachedSurface(DDSCAPS *caps,IDirectDrawSurface **out) override { Hold turn; return attached(caps,0,out); }
    HRESULT attached(DDSCAPS *caps,DWORD further,IDirectDrawSurface **out) {
        if (!caps || !out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        eachAttached([&](Surface *s) {
            if ((s->desc.ddsCaps.dwCaps & caps->dwCaps)!=caps->dwCaps || (s->more.dwCaps2 & further)!=further) return true;
            *out=s;
            return false;
        });
        if (!*out) return DDERR_NOTFOUND;
        (*out)->AddRef();
        return DD_OK;
    }
    HRESULT WINAPI GetBltStatus(DWORD flags) override {
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (flags!=DDGBS_CANBLT && flags!=DDGBS_ISBLTDONE) return DDERR_INVALIDPARAMS;
        // System-memory copies finish before Blt returns. Primary submissions are asynchronous.
        return DD_OK;
    }
    DWORD dibPitch() const {
        return (desc.dwWidth*pixel_bytes(pixels->frame->format)+3u)&~3u;
    }
    // Most surfaces can use the section directly. Some narrow packed formats have
    // more row padding than a DIB permits. Only those need copies at DC boundaries.
    void syncBitmap(bool toBitmap) {
        if (!pixels->dibRows) return;
        DWORD pitch=dibPitch();
        DWORD bytes=desc.dwWidth*pixel_bytes(pixels->frame->format);
        for (DWORD y=0;y<desc.dwHeight;y++) {
            BYTE *dib=pixels->dibRows+y*pitch;
            BYTE *row=pixel<BYTE>(0,y);
            if (toBitmap) memcpy(dib,row,bytes);
            else memcpy(row,dib,bytes);
        }
    }
    HRESULT mapBitmap() {
        struct { BITMAPINFOHEADER header; DWORD table[256]; } info{};
        auto &h=info.header;
        h.biSize=sizeof h;
        h.biWidth=desc.dwWidth;
        h.biHeight=-LONG(desc.dwHeight);
        h.biPlanes=1;
        h.biBitCount=WORD(desc.ddpfPixelFormat.dwRGBBitCount);
        if (h.biBitCount==16) {
            h.biCompression=BI_BITFIELDS;
            info.table[0]=desc.ddpfPixelFormat.dwRBitMask;
            info.table[1]=desc.ddpfPixelFormat.dwGBitMask;
            info.table[2]=desc.ddpfPixelFormat.dwBBitMask;
        }
        auto bmi=reinterpret_cast<BITMAPINFO *>(&info);
        void *bits=nullptr;
        if (pixels->frame->pitch!=dibPitch()) {
            pixels->bitmap=CreateDIBSection(nullptr,bmi,DIB_RGB_COLORS,&bits,nullptr,0);
            if (!pixels->bitmap) return DDERR_CANTCREATEDC;
            pixels->dibRows=static_cast<BYTE *>(bits);
            return DD_OK;
        }
        HANDLE section=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,pixels->frame->size,nullptr);
        if (!section) return DDERR_OUTOFMEMORY;
        auto view=static_cast<Frame *>(MapViewOfFile(section,FILE_MAP_WRITE,0,0,pixels->frame->size));
        if (!view) {
            CloseHandle(section);
            return DDERR_OUTOFMEMORY;
        }
        pixels->bitmap=CreateDIBSection(nullptr,bmi,DIB_RGB_COLORS,&bits,section,sizeof(Frame));
        if (!pixels->bitmap) {
            UnmapViewOfFile(view);
            CloseHandle(section);
            return DDERR_CANTCREATEDC;
        }
        memcpy(view,pixels->frame,pixels->frame->size);
        HeapFree(GetProcessHeap(),0,pixels->frame);
        pixels->frame=view;
        pixels->mapping=section;
        return DD_OK;
    }
    HRESULT loadPalette(HDC target) {
        PALETTEENTRY entries[256];
        HRESULT hr=palette->GetEntries(0,0,256,entries);
        if (FAILED(hr)) return hr;
        RGBQUAD table[256];
        for (unsigned i=0;i<256;i++) {
            const auto &c=entries[i];
            table[i]={c.peBlue,c.peGreen,c.peRed,0};
        }
        return SetDIBColorTable(target,0,256,table)==256 ? DD_OK : DDERR_CANTCREATEDC;
    }
    HRESULT primaryDC(HDC *out) {
        RECT client;
        HRESULT hr=clientBounds(client);
        if (FAILED(hr)) return hr;
        if (IsRectEmpty(&client)) return DDERR_INVALIDRECT;
        Box box=localBox(client,client);
        if (!clientBitmap || clientBitmap->desc.dwWidth!=box.width || clientBitmap->desc.dwHeight!=box.height) {
            DDSURFACEDESC d{};
            d.dwSize=sizeof d;
            d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
            d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
            d.dwWidth=box.width;
            d.dwHeight=box.height;
            IDirectDrawSurface *value=nullptr;
            hr=draw->CreateSurface(&d,&value,nullptr);
            if (FAILED(hr)) return hr;
            if (clientBitmap) clientBitmap->Release();
            clientBitmap=static_cast<Surface *>(value);
        }
        HDC handle=nullptr;
        hr=clientBitmap->GetDC(&handle);
        if (FAILED(hr)) return hr;
        // The DIB is client-sized, but primary GDI calls use screen coordinates.
        Frame *f=clientBitmap->pixels->frame;
        f->op=LM_READ;
        f->dest=box;
        hr=submit(f,client);
        if (FAILED(hr) || !SetWindowOrgEx(handle,client.left,client.top,nullptr)) {
            clientBitmap->ReleaseDC(handle);
            return FAILED(hr) ? hr : DDERR_CANTCREATEDC;
        }
        pixels->owner=this;
        *out=dc=handle;
        return DD_OK;
    }
    HRESULT WINAPI GetDC(HDC *out) override { Hold turn;
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (!out) return DDERR_INVALIDPARAMS;
        if (dc) return DDERR_DCALREADYCREATED;
        if (busy()) return DDERR_SURFACEBUSY;
        if (!pixels->frame) return primaryDC(out);
        if (pixels->special) return DDERR_CANTCREATEDC;
        if (indexed() && !palette) return DDERR_NOPALETTEATTACHED;
        if (!pixels->bitmap) {
            HRESULT hr=mapBitmap();
            if (FAILED(hr)) return hr;
        }
        auto next=CreateCompatibleDC(nullptr);
        if (!next) return DDERR_CANTCREATEDC;
        if (!SelectObject(next,pixels->bitmap)) {
            DeleteDC(next);
            return DDERR_CANTCREATEDC;
        }
        if (indexed()) {
            HRESULT hr=loadPalette(next);
            if (FAILED(hr)) {
                DeleteDC(next);
                return hr;
            }
        }
        pixels->pull();
        syncBitmap(true);
        pixels->owner=this;
        *out=dc=next;
        return DD_OK;
    }
    HRESULT WINAPI ReleaseDC(HDC value) override { Hold turn;
        if (!dc) return DDERR_NODC;
        if (dc!=value) return DDERR_INVALIDPARAMS;
        if (!pixels->frame) {
            HRESULT hr=clientBitmap->ReleaseDC(value);
            if (FAILED(hr)) return hr;
            pixels->owner=nullptr;
            dc=nullptr;
            return flushPrimary(clientBitmap->pixels->frame);
        }
        GdiFlush();
        syncBitmap(false);
        pixels->push();
        dirtyAll(); // GDI does not report which pixels it changed.
        DeleteDC(dc);
        pixels->owner=nullptr;
        dc=nullptr;
        return publish();
    }
    HRESULT WINAPI GetFlipStatus(DWORD flags) override {
        if (surfaceLost()) return DDERR_SURFACELOST;
        if (root!=this || !flips()) return DDERR_NOTFLIPPABLE;
        if (flags==DDGFS_ISFLIPDONE) return DD_OK;
        if (flags!=DDGFS_CANFLIP) return DDERR_INVALIDPARAMS;
        return chainBusy() ? DDERR_WASSTILLDRAWING : DD_OK;
    }
    STUB(GetOverlayPosition,LONG *,LONG *)
    bool indexed() const { return pixels->frame && pixels->frame->format==LM_INDEX8 && !pixels->special; }
    HRESULT WINAPI GetPalette(IDirectDrawPalette **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=palette;
        if (!palette) return DDERR_NOPALETTEATTACHED;
        palette->AddRef();
        return DD_OK;
    }
    HRESULT WINAPI SetPalette(IDirectDrawPalette *value) override { Hold turn;
        if (!indexed()) return DDERR_INVALIDPIXELFORMAT;
        if (value) {
            DWORD caps=0;
            if (FAILED(value->GetCaps(&caps)) || !(caps & DDPCAPS_8BIT)) return DDERR_INVALIDPARAMS;
            value->AddRef();
        }
        if (palette) palette->Release();
        palette=value;
        return publish();
    }
    HRESULT WINAPI Initialize(IDirectDraw *,DDSURFACEDESC *) override {
        return DDERR_ALREADYINITIALIZED;
    }
    HRESULT WINAPI Restore() override {
        if (!surfaceLost()) return DD_OK;
        if (root && root!=this) return DDERR_IMPLICITLYCREATED;
        if (windowThread && inactive()) return DDERR_NOEXCLUSIVEMODE;
        const Mode &now=draw->mode;
        if (made.width!=now.width || made.height!=now.height || made.format!=now.format) return DDERR_WRONGMODE;
        if (!pixels->frame) {
            // A desktop primary has no storage of its own to bring back.
            lost=false;
            return DD_OK;
        }
        if (chainBusy()) return DDERR_SURFACEBUSY;
        // A primary created while minimized has no previous image to show.
        // Restore its placement and storage, then let the first draw present.
        if (!published && !draw->fullscreen.enter(draw->hwnd)) return DDERR_UNSUPPORTED;
        lost=false;
        suspended=false;
        if (!published) return DD_OK;
        HRESULT hr=publish();
        if (FAILED(hr)) lost=true;
        return hr;
    }
    STUB(SetOverlayPosition,LONG,LONG)
    STUB(UpdateOverlay,RECT *,IDirectDrawSurface *,RECT *,DWORD,DDOVERLAYFX *)
    STUB(UpdateOverlayDisplay,DWORD)
    STUB(UpdateOverlayZOrder,DWORD,IDirectDrawSurface *)
};

HRESULT Palette::changed() {
    auto front=parent->primary;
    return front && front->palette==this ? front->publish() : DD_OK;
}

static bool matchesSurface(const DDSURFACEDESC &d,const DDSURFACEDESC &filter) {
    const DWORD fields=filter.dwFlags;
    if (fields & ~d.dwFlags) return false;
    if ((fields & DDSD_WIDTH) && filter.dwWidth!=d.dwWidth) return false;
    if ((fields & DDSD_HEIGHT) && filter.dwHeight!=d.dwHeight) return false;
    if ((fields & DDSD_PITCH) && filter.lPitch!=d.lPitch) return false;
    if ((fields & DDSD_BACKBUFFERCOUNT) && filter.dwBackBufferCount!=d.dwBackBufferCount) return false;
    if ((fields & DDSD_CAPS) && (filter.ddsCaps.dwCaps & ~d.ddsCaps.dwCaps)) return false;
    if ((fields & DDSD_PIXELFORMAT) &&
        memcmp(&d.ddpfPixelFormat,&filter.ddpfPixelFormat,sizeof(DDPIXELFORMAT))) return false;
    if ((fields & DDSD_CKSRCBLT) &&
        memcmp(&d.ddckCKSrcBlt,&filter.ddckCKSrcBlt,sizeof(DDCOLORKEY))) return false;
    if ((fields & DDSD_CKDESTBLT) &&
        memcmp(&d.ddckCKDestBlt,&filter.ddckCKDestBlt,sizeof(DDCOLORKEY))) return false;
    return true;
}

HRESULT WINAPI Draw::EnumSurfaces(DWORD flags,DDSURFACEDESC *filter,void *ctx,
                                  LPDDENUMSURFACESCALLBACK callback) { Hold turn;
    const DWORD kind=flags & (DDENUMSURFACES_DOESEXIST|DDENUMSURFACES_CANBECREATED);
    const DWORD match=flags & ~kind;
    if (!callback || (kind!=DDENUMSURFACES_DOESEXIST && kind!=DDENUMSURFACES_CANBECREATED) ||
        (match!=DDENUMSURFACES_ALL && match!=DDENUMSURFACES_MATCH && match!=DDENUMSURFACES_NOMATCH))
        return DDERR_INVALIDPARAMS;
    if (match!=DDENUMSURFACES_ALL && (!filter || filter->dwSize!=sizeof *filter))
        return DDERR_INVALIDPARAMS;
    if (kind==DDENUMSURFACES_CANBECREATED) {
        // Only a description can say what to try. The program gets no surface, just the result.
        if (match!=DDENUMSURFACES_MATCH) return DDERR_INVALIDPARAMS;
        IDirectDrawSurface *trial=nullptr;
        if (FAILED(CreateSurface(filter,&trial,nullptr))) return DD_OK;
        DDSURFACEDESC desc=static_cast<Surface *>(trial)->desc;
        trial->Release();
        callback(nullptr,&desc,ctx);
        return DD_OK;
    }

    // Callbacks may create or release surfaces. Hold the selected set before calling out.
    size_t count=0;
    for (auto s=surfaces;s;s=s->following) ++count;
    if (!count) return DD_OK;
    std::unique_ptr<Surface *[]> snapshot(new(std::nothrow) Surface *[count]);
    if (!snapshot) return DDERR_OUTOFMEMORY;
    size_t used=0;
    for (auto s=surfaces;s;s=s->following) {
        if (primary && s==primary->clientBitmap) continue;
        if (match!=DDENUMSURFACES_ALL && matchesSurface(s->desc,*filter)!=(match==DDENUMSURFACES_MATCH))
            continue;
        s->AddRef();
        snapshot[used++]=s;
    }
    for (size_t i=0;i<used;++i) {
        // Each delivered reference belongs to the callback, including on cancellation.
        auto desc=snapshot[i]->desc;
        if (callback(snapshot[i],&desc,ctx)==DDENUMRET_CANCEL) {
            while (++i<used) snapshot[i]->Release();
            break;
        }
    }
    return DD_OK;
}

HRESULT WINAPI Draw::DuplicateSurface(IDirectDrawSurface *src, IDirectDrawSurface **out) { Hold turn;
    if (!out) return DDERR_INVALIDPARAMS;
    *out=nullptr;
    if (!src) return DDERR_INVALIDPARAMS;
    // Check membership before reading private fields from a caller-supplied interface.
    Surface *original=surfaces;
    while (original && original!=src) original=original->following;
    if (!original) return DDERR_INVALIDOBJECT;
    if (original==primary || original->root) return DDERR_CANTDUPLICATE;
    const auto &d=original->desc;
    auto copy=new(std::nothrow) Surface(this,d.ddsCaps.dwCaps,d.dwWidth,d.dwHeight,original->pixels);
    if (!copy) return DDERR_OUTOFMEMORY;
    InterlockedIncrement(&copy->pixels->refs);
    copy->desc=d;
    copy->SetClipper(original->clipper);
    if (original->palette) {
        copy->palette=original->palette;
        copy->palette->AddRef();
    }
    *out=copy;
    return DD_OK;
}

template<class I> I *Draw::view(IDirectDrawSurface *surface) {
    I *out=nullptr;
    if (surface) static_cast<Surface *>(surface)->view(&out);
    return out;
}
// Check membership before reading a caller-supplied interface.
template<class I> Surface *Draw::find(I *surface) const {
    for (auto s=surfaces;s;s=s->following) if (view<I>(s)==surface) return s;
    return nullptr;
}
Surface *Draw::anyVersion(void *p) const {
    for (auto s=surfaces;p && s;s=s->following)
        if (p==static_cast<IDirectDrawSurface *>(s) || p==&s->version2 || p==&s->version3 || p==&s->version4 || p==&s->version7) return s;
    return nullptr;
}
Surface *Draw::surfaceFromDC(HDC dc) const {
    for (auto s=surfaces;dc && s;s=s->following)
        if (s->dc==dc && !(primary && s==primary->clientBitmap)) return s;
    return nullptr;
}
// Only a logical primary can be lost. Everything else lives in ordinary memory.
HRESULT Draw::restoreAll() { return primary && primary->surfaceLost() ? primary->Restore() : DD_OK; }
DWORD Draw::freeVideoMemory() const {
    DWORD used=0;
    for (auto s=surfaces;s;s=s->following) {
        if (!(s->desc.ddsCaps.dwCaps & DDSCAPS_VIDEOMEMORY) || !s->pixels->frame) continue;
        bool counted=false; // Duplicates share their storage.
        for (auto earlier=surfaces;earlier!=s;earlier=earlier->following) counted |= earlier->pixels==s->pixels;
        if (!counted) used+=s->pixels->frame->pitch*s->pixels->frame->src_height;
    }
    return used<videoMemory ? videoMemory-used : 0;
}
bool Draw::primaryBusy() const { return primary && primary->chainBusy(); }
// A mode change loses the primary. The program releases it and creates one for the new
// mode, or restores it after returning to the old one.
void Draw::losePrimary() { if (primary) primary->lost=true; }
HRESULT Draw::testLevel() {
    if (!leveled) return DDERR_NOCOOPERATIVELEVELSET;
    if (exclusive) return primary && primary->windowThread && primary->inactive() ? DDERR_NOEXCLUSIVEMODE : DD_OK;
    return exclusiveOwner && exclusiveOwner!=this ? DDERR_EXCLUSIVEMODEALREADYSET : DD_OK;
}

HRESULT WINAPI Draw::GetGDISurface(IDirectDrawSurface **out) { Hold turn;
    if (!out) return DDERR_INVALIDPARAMS;
    *out=nullptr;
    if (!primary) return DDERR_NOTFOUND;
    Surface *member=primary;
    // Flip rotates storage, so the surface showing GDI output can be any member.
    while (primary->gdi && member->pixels!=primary->gdi) member=member->next;
    member->AddRef();
    *out=member;
    return DD_OK;
}

HRESULT WINAPI Draw::FlipToGDISurface() { Hold turn;
    if (!primary) return DDERR_NOTFOUND;
    if (primary->surfaceLost()) return DDERR_SURFACELOST;
    if (!primary->next || primary->pixels==primary->gdi) return DD_OK;
    if (primary->chainBusy()) return DDERR_SURFACEBUSY;
    Surface *member=primary->next;
    while (member->pixels!=primary->gdi) member=member->next;
    primary->swapStorage(member);
    return primary->publish();
}

HRESULT Draw::createPlain(DDSURFACEDESC *d, IDirectDrawSurface **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (!leveled) return DDERR_NOCOOPERATIVELEVELSET;
    if (!d || d->dwSize!=sizeof *d || !(d->dwFlags & DDSD_CAPS)) return DDERR_INVALIDPARAMS;
    DWORD caps = d->ddsCaps.dwCaps;
    // Every surface lives in ordinary memory. Some programs insist on video memory and
    // stop without it, so accept the request and report the placement they asked for.
    constexpr DWORD video = DDSCAPS_VIDEOMEMORY|DDSCAPS_LOCALVIDMEM;
    const DWORD placement = caps & video ? DDSCAPS_VIDEOMEMORY|DDSCAPS_LOCALVIDMEM : DDSCAPS_SYSTEMMEMORY;
    if ((caps & video) && (caps & DDSCAPS_SYSTEMMEMORY)) return DDERR_INVALIDCAPS;
    caps &= ~video;
    if ((caps & DDSCAPS_PRIMARYSURFACE) && fullscreen.changing) return DDERR_SURFACEBUSY;
    if ((caps & DDSCAPS_PRIMARYSURFACE) && mode.width) {
        if (primary) return DDERR_PRIMARYSURFACEALREADYEXISTS;
        if (d->dwFlags & ~(DDSD_CAPS|DDSD_BACKBUFFERCOUNT)) REJECT("primary description",d->dwFlags);
        DDSURFACEDESC local=*d;
        local.dwFlags |= DDSD_WIDTH|DDSD_HEIGHT;
        local.dwWidth=mode.width;
        local.dwHeight=mode.height;
        local.ddsCaps.dwCaps=(caps & ~DDSCAPS_PRIMARYSURFACE)|DDSCAPS_OFFSCREENPLAIN;
        HRESULT hr=CreateSurface(&local,out,nullptr);
        if (FAILED(hr)) return hr;
        primary=static_cast<Surface *>(*out);
        auto member=primary;
        do {
            member->desc.ddsCaps.dwCaps &= ~DDSCAPS_OFFSCREENPLAIN;
            member=member->next;
        } while (member && member!=primary);
        primary->desc.ddsCaps.dwCaps |= DDSCAPS_PRIMARYSURFACE;
        primary->windowThread=GetWindowThreadProcessId(hwnd,nullptr);
        primary->lost=primary->inactive();
        primary->gdi=primary->pixels;
        return DD_OK;
    }
    if ((caps & DDSCAPS_PRIMARYSURFACE) && (caps & DDSCAPS_FLIP)) return DDERR_NOEXCLUSIVEMODE;
    if (caps & DDSCAPS_FLIP) {
        if (!(caps & DDSCAPS_COMPLEX) || !(caps & DDSCAPS_OFFSCREENPLAIN)) return DDERR_INVALIDCAPS;
        if (!(d->dwFlags & DDSD_BACKBUFFERCOUNT) || !d->dwBackBufferCount) return DDERR_INVALIDPARAMS;
        if (d->dwFlags & DDSD_LPSURFACE) return DDERR_INVALIDPARAMS;
        if (d->dwBackBufferCount>8) REJECT("back buffer count",d->dwBackBufferCount);
        DDSURFACEDESC plain=*d;
        plain.dwFlags &= ~DDSD_BACKBUFFERCOUNT;
        plain.ddsCaps.dwCaps &= ~(DDSCAPS_COMPLEX|DDSCAPS_FLIP);
        Surface *first=nullptr,*tail=nullptr;
        for (DWORD i=0;i<=d->dwBackBufferCount;++i) {
            IDirectDrawSurface *value=nullptr;
            HRESULT hr=CreateSurface(&plain,&value,nullptr);
            if (FAILED(hr)) {
                if (first) first->Release();
                return hr;
            }
            auto member=static_cast<Surface *>(value);
            if (!first) first=member;
            else {
                member->refs=0;
                tail->next=member;
            }
            member->root=first;
            member->next=first;
            tail=member;
            member->desc.dwFlags |= DDSD_BACKBUFFERCOUNT;
            member->desc.dwBackBufferCount=i ? 0 : d->dwBackBufferCount;
            member->desc.ddsCaps.dwCaps |= DDSCAPS_COMPLEX|DDSCAPS_FLIP|
                (i==0 ? DDSCAPS_FRONTBUFFER : i==1 ? DDSCAPS_BACKBUFFER : 0);
        }
        *out=first;
        return DD_OK;
    }
    bool front = caps == DDSCAPS_PRIMARYSURFACE;
    SurfacePixels *pixels = nullptr;
    DWORD w,h;
    if (front) {
        if (primary) return DDERR_PRIMARYSURFACEALREADYEXISTS;
        if (d->dwFlags != DDSD_CAPS) REJECT("windowed primary description",d->dwFlags);
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
    } else {
        // A surface with no stated purpose is a plain offscreen surface.
        if (!(caps & ~DDSCAPS_SYSTEMMEMORY)) caps |= DDSCAPS_OFFSCREENPLAIN;
        if ((caps & ~DDSCAPS_SYSTEMMEMORY) != DDSCAPS_OFFSCREENPLAIN) REJECT("surface caps",caps);
        // The runtime chooses the pitch, and no back buffers means the same as no count.
        DWORD optional = DDSD_PIXELFORMAT|DDSD_CKSRCBLT|DDSD_CKDESTBLT|DDSD_PITCH|DDSD_LPSURFACE|DDSD_LINEARSIZE;
        if (!d->dwBackBufferCount) optional |= DDSD_BACKBUFFERCOUNT;
        if ((d->dwFlags & ~optional) != (DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT))
            REJECT("surface description",d->dwFlags);
        DWORD format = mode.width ? mode.format : DWORD(LM_XRGB32);
        const DWORD special=d->dwFlags & DDSD_PIXELFORMAT ? specialFormat(d->ddpfPixelFormat) : 0;
        if ((d->dwFlags & DDSD_PIXELFORMAT) && !special) {
            HRESULT hr = readFormat(d->ddpfPixelFormat,format);
            if (FAILED(hr)) return hr;
        }
        w = d->dwWidth;
        h = d->dwHeight;
        if (!w || !h || w>LM_MAX_DIM || h>LM_MAX_DIM) return DDERR_INVALIDPARAMS;
        const bool owned = d->dwFlags & DDSD_LPSURFACE;
        if (owned && placement!=DDSCAPS_SYSTEMMEMORY) return DDERR_INVALIDCAPS;
        if (owned && !(d->dwFlags & DDSD_PITCH) && !blockBytes(special)) return DDERR_INVALIDPARAMS;
        pixels = special ? SurfacePixels::createSpecial(special,w,h) : SurfacePixels::create(format,w,h);
        if (!pixels) return DDERR_OUTOFMEMORY;
        // Rows of blocks follow each other without a gap.
        if (owned && !pixels->adopt(d->lpSurface,pixels->block ? LONG(pixels->frame->pitch) : d->lPitch)) {
            delete pixels;
            return DDERR_INVALIDPARAMS;
        }
        caps |= placement;
    }
    if (front && !(pixels = new(std::nothrow) SurfacePixels)) return DDERR_OUTOFMEMORY;
    *out = new(std::nothrow) Surface(this,caps,w,h,pixels);
    if (!*out) {
        delete pixels;
        return DDERR_OUTOFMEMORY;
    }
    if (front) primary = static_cast<Surface *>(*out);
    else {
        auto made = static_cast<Surface *>(*out);
        if ((d->dwFlags & DDSD_PIXELFORMAT) && (d->ddpfPixelFormat.dwFlags & DDPF_ALPHAPIXELS)) {
            made->desc.ddpfPixelFormat = d->ddpfPixelFormat;
            made->pixels->alpha = true;
        }
        if (made->pixels->special) made->desc.ddpfPixelFormat = d->ddpfPixelFormat;
        if (made->pixels->block) {
            made->desc.dwFlags = (made->desc.dwFlags & ~DDSD_PITCH)|DDSD_LINEARSIZE;
            made->desc.dwLinearSize = made->desc.lPitch*made->pixels->frame->src_height;
        }
        if (d->dwFlags & DDSD_CKSRCBLT) made->SetColorKey(DDCKEY_SRCBLT,&d->ddckCKSrcBlt);
        if (d->dwFlags & DDSD_CKDESTBLT) made->SetColorKey(DDCKEY_DESTBLT,&d->ddckCKDestBlt);
    }
    return DD_OK;
}

#include "direct3d.h"
#include "olddirect3d.h"
}
extern "C" HRESULT WINAPI DirectDrawCreate(GUID *guid, IDirectDraw **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (!Draw::knownDevice(guid)) return DDERR_INVALIDDIRECTDRAWGUID;
    *out = new(std::nothrow) Draw;
    return *out ? DD_OK : DDERR_OUTOFMEMORY;
}

extern "C" HRESULT WINAPI DirectDrawCreateEx(GUID *guid,void **out,REFIID id,IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out=nullptr;
    if (id!=IID_IDirectDraw7) return DDERR_INVALIDPARAMS;
    IDirectDraw *made=nullptr;
    HRESULT hr=DirectDrawCreate(guid,&made,outer);
    if (FAILED(hr)) return hr;
    hr=made->QueryInterface(id,out);
    made->Release();
    return hr;
}

namespace {
// Some programs create DirectDraw through COM instead of calling DirectDrawCreate.
struct Factory final : Object<Factory,IClassFactory,&IID_IClassFactory> {
    const bool clipper;
    explicit Factory(bool makesClipper) : clipper(makesClipper) {}
    template<class T> static HRESULT finish(T *made,REFIID id,void **out) {
        if (!made) return E_OUTOFMEMORY;
        made->ready=false;
        HRESULT hr=made->QueryInterface(id,out);
        made->Release();
        return hr;
    }
    HRESULT WINAPI CreateInstance(IUnknown *outer,REFIID id,void **out) override { Hold turn;
        if (!out) return E_POINTER;
        *out=nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        return clipper ? finish(new(std::nothrow) Clipper,id,out) : finish(new(std::nothrow) Draw,id,out);
    }
    HRESULT WINAPI LockServer(BOOL) override { return S_OK; }
};
}
extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID wanted,REFIID id,void **out) {
    if (!out) return E_POINTER;
    *out=nullptr;
    const bool clipper=wanted==CLSID_DirectDrawClipper;
    if (!clipper && wanted!=CLSID_DirectDraw && wanted!=CLSID_DirectDraw7) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory=new(std::nothrow) Factory(clipper);
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr=factory->QueryInterface(id,out);
    factory->Release();
    return hr;
}
extern "C" HRESULT WINAPI DllCanUnloadNow() { return S_FALSE; }

// The default device uses a null GUID and monitor. There are no secondary
// devices to visit after this callback, even when it requests continuation.
template<class Callback, class Char, class... Extra>
static HRESULT enumeratePrimary(Callback callback, void *context, DWORD flags,
                                Char *description, Char *name, Extra... extra) {
    constexpr DWORD supported = DDENUM_ATTACHEDSECONDARYDEVICES |
        DDENUM_DETACHEDSECONDARYDEVICES | DDENUM_NONDISPLAYDEVICES;
    if (!callback || (flags & ~supported)) return DDERR_INVALIDPARAMS;
    callback(nullptr,description,name,context,extra...);
    return DD_OK;
}

extern "C" HRESULT WINAPI DirectDrawEnumerateA(LPDDENUMCALLBACKA callback, void *context) {
    char description[]="Primary Display Driver", name[]="display";
    return enumeratePrimary(callback,context,0,description,name);
}
extern "C" HRESULT WINAPI DirectDrawEnumerateW(LPDDENUMCALLBACKW callback, void *context) {
    wchar_t description[]=L"Primary Display Driver", name[]=L"display";
    return enumeratePrimary(callback,context,0,description,name);
}
extern "C" HRESULT WINAPI DirectDrawEnumerateExA(LPDDENUMCALLBACKEXA callback, void *context, DWORD flags) {
    char description[]="Primary Display Driver", name[]="display";
    return enumeratePrimary(callback,context,flags,description,name,nullptr);
}
extern "C" HRESULT WINAPI DirectDrawEnumerateExW(LPDDENUMCALLBACKEXW callback, void *context, DWORD flags) {
    wchar_t description[]=L"Primary Display Driver", name[]=L"display";
    return enumeratePrimary(callback,context,flags,description,name,nullptr);
}
