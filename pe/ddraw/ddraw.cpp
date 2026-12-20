#include <windows.h>
#include <ddraw.h>
#include <new>
#include <cstdio>
#include "../../bridge/frame.h"

// Each class has one COM identity. No extra virtual methods in SDK vtables.
template<class Derived, class Interface, const IID *iid>
struct Object : Interface {
    LONG refs = 1;
    HRESULT WINAPI QueryInterface(REFIID id, void **out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != *iid) return E_NOINTERFACE;
        *out = static_cast<Interface *>(this);
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return InterlockedIncrement(&refs); }
    ULONG WINAPI Release() override {
        ULONG count = InterlockedDecrement(&refs);
        if (!count) delete static_cast<Derived *>(this);
        return count;
    }
};

#define STUB(method, ...) HRESULT WINAPI method(__VA_ARGS__) override { \
    static LONG seen; \
    if (!InterlockedExchange(&seen,1)) std::fprintf(stderr,"LegacyMetal unsupported %s\n",#method); \
    return DDERR_UNSUPPORTED; }

struct Clipper final : Object<Clipper,IDirectDrawClipper,&IID_IDirectDrawClipper> {
    HWND hwnd = nullptr;
    HRESULT WINAPI SetHWnd(DWORD flags, HWND window) override {
        if (flags || (window && !IsWindow(window))) return DDERR_INVALIDPARAMS;
        hwnd = window;
        return DD_OK;
    }
    HRESULT WINAPI GetHWnd(HWND *out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = hwnd;
        return DD_OK;
    }
    STUB(GetClipList,RECT *,RGNDATA *,DWORD *)
    STUB(Initialize,IDirectDraw *,DWORD)
    STUB(IsClipListChanged,BOOL *)
    STUB(SetClipList,RGNDATA *,DWORD)
};

struct Draw final : Object<Draw,IDirectDraw,&IID_IDirectDraw> {
    HWND hwnd = nullptr;
    bool primary = false;
    HRESULT WINAPI SetCooperativeLevel(HWND window, DWORD flags) override {
        if (flags != DDSCL_NORMAL) return DDERR_UNSUPPORTED;
        if (!IsWindow(window)) return DDERR_INVALIDPARAMS;
        if (primary && window != hwnd) return DDERR_SURFACEBUSY;
        hwnd = window;
        return DD_OK;
    }
    HRESULT WINAPI CreateClipper(DWORD flags, IDirectDrawClipper **out, IUnknown *outer) override {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        if (flags) return DDERR_INVALIDPARAMS;
        *out = new(std::nothrow) Clipper;
        return *out ? DD_OK : DDERR_OUTOFMEMORY;
    }
    HRESULT WINAPI CreateSurface(DDSURFACEDESC *, IDirectDrawSurface **, IUnknown *) override;
    STUB(Compact)
    STUB(CreatePalette,DWORD,PALETTEENTRY *,IDirectDrawPalette **,IUnknown *)
    STUB(DuplicateSurface,IDirectDrawSurface *,IDirectDrawSurface **)
    STUB(EnumDisplayModes,DWORD,DDSURFACEDESC *,void *,LPDDENUMMODESCALLBACK)
    STUB(EnumSurfaces,DWORD,DDSURFACEDESC *,void *,LPDDENUMSURFACESCALLBACK)
    STUB(FlipToGDISurface)
    STUB(GetCaps,DDCAPS *,DDCAPS *)
    STUB(GetDisplayMode,DDSURFACEDESC *)
    STUB(GetFourCCCodes,DWORD *,DWORD *)
    STUB(GetGDISurface,IDirectDrawSurface **)
    STUB(GetMonitorFrequency,DWORD *)
    STUB(GetScanLine,DWORD *)
    STUB(GetVerticalBlankStatus,BOOL *)
    STUB(Initialize,GUID *)
    STUB(RestoreDisplayMode)
    STUB(SetDisplayMode,DWORD,DWORD,DWORD)
    STUB(WaitForVerticalBlank,DWORD,HANDLE)
};

struct Surface final : Object<Surface,IDirectDrawSurface,&IID_IDirectDrawSurface> {
    Draw *draw;
    DDSURFACEDESC desc{};
    IDirectDrawClipper *clipper = nullptr;
    Frame *frame = nullptr; // Null only on the primary.
    bool locked = false;
    HMODULE module = nullptr;
    LONG (WINAPI *call)(Frame *) = nullptr;
    bool verify = false;

    Surface(Draw *parent, DWORD caps, DWORD w, DWORD h, Frame *storage)
        : draw(parent), frame(storage) {
        draw->AddRef();
        desc.dwSize = sizeof desc;
        desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH;
        desc.ddsCaps.dwCaps = caps;
        desc.dwWidth = w;
        desc.dwHeight = h;
        desc.lPitch = w*4;
        auto &p = desc.ddpfPixelFormat;
        p.dwSize = sizeof p;
        p.dwFlags = DDPF_RGB;
        p.dwRGBBitCount = 32;
        p.dwRBitMask = 0xff0000;
        p.dwGBitMask = 0xff00;
        p.dwBBitMask = 0xff;
    }
    ~Surface() {
        if (call) {
            Frame close{};
            close.version = LM_FRAME_VERSION;
            close.size = sizeof close;
            close.op = LM_DETACH;
            close.hwnd = (uint32_t)(uintptr_t)draw->hwnd;
            if (call(&close)) std::fprintf(stderr,"LegacyMetal detach failed\n");
        }
        if (module) FreeLibrary(module);
        if (clipper) clipper->Release();
        if (frame) HeapFree(GetProcessHeap(),0,frame);
        else draw->primary = false;
        draw->Release();
    }
    HRESULT WINAPI GetSurfaceDesc(DDSURFACEDESC *out) override {
        if (!out || out->dwSize != sizeof desc) return DDERR_INVALIDPARAMS;
        *out = desc;
        return DD_OK;
    }
    HRESULT WINAPI GetPixelFormat(DDPIXELFORMAT *out) override {
        if (!out || out->dwSize != sizeof *out) return DDERR_INVALIDPARAMS;
        *out = desc.ddpfPixelFormat;
        return DD_OK;
    }
    HRESULT WINAPI GetCaps(DDSCAPS *out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = desc.ddsCaps;
        return DD_OK;
    }
    HRESULT WINAPI Lock(RECT *rect, DDSURFACEDESC *out, DWORD flags, HANDLE event) override {
        if (!frame || rect || event || (flags & ~(DDLOCK_WAIT|DDLOCK_READONLY|DDLOCK_WRITEONLY)))
            return DDERR_UNSUPPORTED;
        if (locked) return DDERR_SURFACEBUSY;
        HRESULT hr = GetSurfaceDesc(out);
        if (FAILED(hr)) return hr;
        locked = true;
        out->lpSurface = frame+1;
        out->dwFlags |= DDSD_LPSURFACE;
        return DD_OK;
    }
    HRESULT WINAPI Unlock(void *ptr) override {
        if (!locked) return DDERR_NOTLOCKED;
        if (ptr && ptr != frame+1) return DDERR_INVALIDPARAMS;
        locked = false;
        return DD_OK;
    }
    HRESULT WINAPI SetClipper(IDirectDrawClipper *value) override {
        if (value) value->AddRef();
        if (clipper) clipper->Release();
        clipper = value;
        return DD_OK;
    }
    HRESULT WINAPI GetClipper(IDirectDrawClipper **out) override {
        if (!out) return DDERR_INVALIDPARAMS;
        *out = clipper;
        if (!clipper) return DDERR_NOCLIPPERATTACHED;
        clipper->AddRef();
        return DD_OK;
    }
    HRESULT WINAPI Blt(RECT *dst, IDirectDrawSurface *src, RECT *rect, DWORD flags, DDBLTFX *) override {
        if (!src || !dst) return DDERR_INVALIDPARAMS;
        if (frame || rect || (flags & ~DDBLT_WAIT)) return DDERR_UNSUPPORTED;
        HWND window = nullptr;
        if (!clipper || FAILED(clipper->GetHWnd(&window)) || window != draw->hwnd)
            return DDERR_NOCLIPPERATTACHED;
        RECT client;
        POINT origin{};
        if (!GetClientRect(window,&client) || !ClientToScreen(window,&origin)) return DDERR_INVALIDPARAMS;
        OffsetRect(&client,origin.x,origin.y);
        if (!EqualRect(dst,&client)) return DDERR_UNSUPPORTED;
        // Reject foreign COM implementations before accessing private fields.
        if (memcmp(static_cast<IDirectDrawSurface *>(this),src,sizeof(void *)) != 0)
            return DDERR_INVALIDOBJECT;
        auto source = static_cast<Surface *>(src);
        if (source->draw != draw || !source->frame) return DDERR_INVALIDPARAMS;
        if (source->locked) return DDERR_SURFACEBUSY;
        if (!call) {
            if (!module) module = LoadLibraryA("legacymetal.dll");
            if (!module) return DDERR_GENERIC;
            call = (decltype(call))(void *)GetProcAddress(module,"LegacyMetalCall");
            if (!call) return DDERR_GENERIC;
            char value[2];
            verify = GetEnvironmentVariableA("LEGACYMETAL_VERIFY",value,2)==1 && value[0]=='1';
        }
        Frame *f = source->frame;
        f->hwnd = (uint32_t)(uintptr_t)window;
        f->width = client.right - client.left;
        f->height = client.bottom - client.top;
        f->verify = verify;
        return valid_frame(f) && !call(f) ? DD_OK : DDERR_GENERIC;
    }
    HRESULT WINAPI IsLost() override { return DD_OK; }
    STUB(AddAttachedSurface,IDirectDrawSurface *)
    STUB(AddOverlayDirtyRect,RECT *)
    STUB(BltBatch,DDBLTBATCH *,DWORD,DWORD)
    STUB(BltFast,DWORD,DWORD,IDirectDrawSurface *,RECT *,DWORD)
    STUB(DeleteAttachedSurface,DWORD,IDirectDrawSurface *)
    STUB(EnumAttachedSurfaces,void *,LPDDENUMSURFACESCALLBACK)
    STUB(EnumOverlayZOrders,DWORD,void *,LPDDENUMSURFACESCALLBACK)
    STUB(Flip,IDirectDrawSurface *,DWORD)
    STUB(GetAttachedSurface,DDSCAPS *,IDirectDrawSurface **)
    STUB(GetBltStatus,DWORD)
    STUB(GetColorKey,DWORD,DDCOLORKEY *)
    STUB(GetDC,HDC *)
    STUB(GetFlipStatus,DWORD)
    STUB(GetOverlayPosition,LONG *,LONG *)
    STUB(GetPalette,IDirectDrawPalette **)
    STUB(Initialize,IDirectDraw *,DDSURFACEDESC *)
    STUB(ReleaseDC,HDC)
    STUB(Restore)
    STUB(SetColorKey,DWORD,DDCOLORKEY *)
    STUB(SetOverlayPosition,LONG,LONG)
    STUB(SetPalette,IDirectDrawPalette *)
    STUB(UpdateOverlay,RECT *,IDirectDrawSurface *,RECT *,DWORD,DDOVERLAYFX *)
    STUB(UpdateOverlayDisplay,DWORD)
    STUB(UpdateOverlayZOrder,DWORD,IDirectDrawSurface *)
};

HRESULT WINAPI Draw::CreateSurface(DDSURFACEDESC *d, IDirectDrawSurface **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (!hwnd) return DDERR_NOCOOPERATIVELEVELSET;
    if (!d || d->dwSize!=sizeof *d || !(d->dwFlags & DDSD_CAPS)) return DDERR_INVALIDPARAMS;
    DWORD caps = d->ddsCaps.dwCaps;
    bool front = caps == DDSCAPS_PRIMARYSURFACE;
    Frame *storage = nullptr;
    DWORD w,h;
    if (front) {
        if (primary) return DDERR_PRIMARYSURFACEALREADYEXISTS;
        if (d->dwFlags != DDSD_CAPS) return DDERR_UNSUPPORTED;
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
    } else {
        if ((caps & ~DDSCAPS_SYSTEMMEMORY) != DDSCAPS_OFFSCREENPLAIN ||
            d->dwFlags != (DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT)) return DDERR_UNSUPPORTED;
        w = d->dwWidth;
        h = d->dwHeight;
        if (!w || !h || w>LM_MAX_DIM || h>LM_MAX_DIM) return DDERR_INVALIDPARAMS;
        DWORD bytes = sizeof(Frame)+w*h*4;
        storage = (Frame *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,bytes);
        if (!storage) return DDERR_OUTOFMEMORY;
        *storage = {LM_FRAME_VERSION,bytes,LM_BLIT,0,0,0,w,h,sizeof(Frame),w*4,0,0};
        caps |= DDSCAPS_SYSTEMMEMORY;
    }
    *out = new(std::nothrow) Surface(this,caps,w,h,storage);
    if (!*out) {
        if (storage) HeapFree(GetProcessHeap(),0,storage);
        return DDERR_OUTOFMEMORY;
    }
    if (front) primary = true;
    return DD_OK;
}

extern "C" HRESULT WINAPI DirectDrawCreate(GUID *guid, IDirectDraw **out, IUnknown *outer) {
    if (!out) return DDERR_INVALIDPARAMS;
    *out = nullptr;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (guid) return DDERR_INVALIDDIRECTDRAWGUID;
    *out = new(std::nothrow) Draw;
    return *out ? DD_OK : DDERR_OUTOFMEMORY;
}
