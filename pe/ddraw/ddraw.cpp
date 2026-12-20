#include <windows.h>
#include <ddraw.h>
#include <new>
#include <algorithm>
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
    void *locked = nullptr;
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
        if (!frame || event || (flags & ~(DDLOCK_WAIT|DDLOCK_READONLY|DDLOCK_WRITEONLY)))
            return DDERR_UNSUPPORTED;
        if (locked) return DDERR_SURFACEBUSY;
        HRESULT hr = GetSurfaceDesc(out);
        if (FAILED(hr)) return hr;
        if (rect && !contains(*rect)) return DDERR_INVALIDRECT;
        locked = rect ? pixel(rect->left,rect->top) : pixel(0,0);
        out->lpSurface = locked;
        out->dwFlags |= DDSD_LPSURFACE;
        return DD_OK;
    }
    HRESULT WINAPI Unlock(void *ptr) override {
        if (!locked) return DDERR_NOTLOCKED;
        if (ptr && ptr != locked) return DDERR_INVALIDPARAMS;
        locked = nullptr;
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
    RECT bounds() const {
        return {0,0,(LONG)desc.dwWidth,(LONG)desc.dwHeight};
    }
    bool contains(const RECT &r) const {
        return r.left >= 0 && r.top >= 0 && r.left < r.right && r.top < r.bottom &&
               r.right <= (LONG)desc.dwWidth && r.bottom <= (LONG)desc.dwHeight;
    }
    DWORD *pixel(LONG x, LONG y) const {
        return reinterpret_cast<DWORD *>(frame+1) + y*desc.dwWidth + x;
    }
    HRESULT WINAPI SetColorKey(DWORD flags, DDCOLORKEY *key) override {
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
    HRESULT WINAPI GetColorKey(DWORD flags, DDCOLORKEY *out) override {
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
    template<bool useSrc, bool useDest>
    static void keyedRow(DWORD *out, const DWORD *in, LONG width, bool backwards,
                         const DDCOLORKEY *src, const DDCOLORKEY *dst) {
        for (LONG i=0; i<width; ++i) {
            const LONG x = backwards ? width-1-i : i;
            const DWORD color = in[x];
            if constexpr (useSrc) if (match(color,*src)) continue;
            if constexpr (useDest) if (!match(out[x],*dst)) continue;
            out[x] = color;
        }
    }
    HRESULT copy(RECT dst, Surface *src, RECT from, DWORD flags, const DDBLTFX *fx) {
        const DDCOLORKEY *srcKey = nullptr, *dstKey = nullptr;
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
        if (!contains(dst) || !src->contains(from)) return DDERR_INVALIDRECT;
        const LONG width = dst.right-dst.left, height = dst.bottom-dst.top;
        if (width != from.right-from.left || height != from.bottom-from.top)
            return DDERR_UNSUPPORTED;
        // For a downward self-copy preserve unread rows. memmove covers shared rows.
        const bool reverse = src==this && dst.top>from.top && dst.top<from.bottom;
        const bool backwards = src==this && dst.top==from.top && dst.left>from.left;
        for (LONG i=0;i<height;++i) {
            LONG y = reverse ? height-1-i : i;
            DWORD *out = pixel(dst.left,dst.top+y);
            const DWORD *in = src->pixel(from.left,from.top+y);
            if (!srcKey && !dstKey) memmove(out,in,width*sizeof(DWORD));
            else if (!dstKey) keyedRow<true,false>(out,in,width,backwards,srcKey,nullptr);
            else if (!srcKey) keyedRow<false,true>(out,in,width,backwards,nullptr,dstKey);
            else keyedRow<true,true>(out,in,width,backwards,srcKey,dstKey);
        }
        return DD_OK;
    }
    HRESULT validateSource(IDirectDrawSurface *src, Surface **out) {
        if (!src) return DDERR_INVALIDPARAMS;
        // Reject foreign COM implementations before accessing private fields.
        if (memcmp(static_cast<IDirectDrawSurface *>(this),src,sizeof(void *)) != 0)
            return DDERR_INVALIDOBJECT;
        auto source = static_cast<Surface *>(src);
        if (source->draw != draw || !source->frame) return DDERR_INVALIDPARAMS;
        if (locked || source->locked) return DDERR_SURFACEBUSY;
        *out = source;
        return DD_OK;
    }
    HRESULT WINAPI BltFast(DWORD x,DWORD y,IDirectDrawSurface *src,RECT *rect,DWORD flags) override {
        if (!frame || flags & ~(DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY|DDBLTFAST_DESTCOLORKEY)) return DDERR_UNSUPPORTED;
        if (clipper) return DDERR_BLTFASTCANTCLIP;
        Surface *source;
        HRESULT hr = validateSource(src,&source);
        if (FAILED(hr)) return hr;
        RECT from = rect ? *rect : source->bounds();
        if (!source->contains(from) || x>=desc.dwWidth || y>=desc.dwHeight) return DDERR_INVALIDRECT;
        DWORD keys = 0;
        if (flags & DDBLTFAST_SRCCOLORKEY) keys |= DDBLT_KEYSRC;
        if (flags & DDBLTFAST_DESTCOLORKEY) keys |= DDBLT_KEYDEST;
        return copy({(LONG)x,(LONG)y,(LONG)x+from.right-from.left,(LONG)y+from.bottom-from.top},
                    source,from,keys,nullptr);
    }
    HRESULT WINAPI Blt(RECT *dst, IDirectDrawSurface *src, RECT *rect, DWORD flags, DDBLTFX *fx) override {
        constexpr DWORD keys = DDBLT_KEYSRC|DDBLT_KEYDEST|DDBLT_KEYSRCOVERRIDE|DDBLT_KEYDESTOVERRIDE;
        if (flags & ~(DDBLT_WAIT|DDBLT_COLORFILL|keys)) return DDERR_UNSUPPORTED;
        if ((flags & keys) && (!frame || (flags & DDBLT_COLORFILL))) return DDERR_UNSUPPORTED;
        if (frame && clipper) return DDERR_UNSUPPORTED;
        if (flags & DDBLT_COLORFILL) {
            if (!frame) return DDERR_UNSUPPORTED;
            if (src || rect || !fx || fx->dwSize!=sizeof *fx) return DDERR_INVALIDPARAMS;
            if (locked) return DDERR_SURFACEBUSY;
            RECT area = dst ? *dst : bounds();
            if (!contains(area)) return DDERR_INVALIDRECT;
            for (LONG y=area.top;y<area.bottom;++y)
                std::fill_n(pixel(area.left,y),area.right-area.left,fx->dwFillColor);
            return DD_OK;
        }
        Surface *source;
        HRESULT hr = validateSource(src,&source);
        if (FAILED(hr)) return hr;
        if (frame) return copy(dst ? *dst : bounds(),source,rect ? *rect : source->bounds(),flags,fx);
        if (!dst || rect) return DDERR_UNSUPPORTED;
        HWND window = nullptr;
        if (!clipper || FAILED(clipper->GetHWnd(&window)) || window != draw->hwnd)
            return DDERR_NOCLIPPERATTACHED;
        RECT client;
        POINT origin{};
        if (!GetClientRect(window,&client) || !ClientToScreen(window,&origin)) return DDERR_INVALIDPARAMS;
        OffsetRect(&client,origin.x,origin.y);
        if (!EqualRect(dst,&client)) return DDERR_UNSUPPORTED;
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
    STUB(DeleteAttachedSurface,DWORD,IDirectDrawSurface *)
    STUB(EnumAttachedSurfaces,void *,LPDDENUMSURFACESCALLBACK)
    STUB(EnumOverlayZOrders,DWORD,void *,LPDDENUMSURFACESCALLBACK)
    STUB(Flip,IDirectDrawSurface *,DWORD)
    STUB(GetAttachedSurface,DDSCAPS *,IDirectDrawSurface **)
    STUB(GetBltStatus,DWORD)
    STUB(GetDC,HDC *)
    STUB(GetFlipStatus,DWORD)
    STUB(GetOverlayPosition,LONG *,LONG *)
    STUB(GetPalette,IDirectDrawPalette **)
    STUB(Initialize,IDirectDraw *,DDSURFACEDESC *)
    STUB(ReleaseDC,HDC)
    STUB(Restore)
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
