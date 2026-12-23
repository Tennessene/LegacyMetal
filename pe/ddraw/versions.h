#pragma once
// Newer COM versions of the version 1 surface and device. Each view is part of its object,
// shares the object's reference count and forwards to the version 1 methods after
// converting descriptors. Core is a template parameter so that views can be members of a
// class that is still incomplete here.

// The version 2 descriptor extends version 1 after ddsCaps.dwCaps.
static_assert(offsetof(DDSURFACEDESC2,ddsCaps)==offsetof(DDSURFACEDESC,ddsCaps) && sizeof(DDSURFACEDESC)<sizeof(DDSURFACEDESC2));

template<class Desc>
static HRESULT exportDesc(const DDSURFACEDESC &from,Desc *to) {
    if (!to || to->dwSize!=sizeof *to) return DDERR_INVALIDPARAMS;
    memset(static_cast<void *>(to),0,sizeof *to);
    memcpy(static_cast<void *>(to),&from,sizeof from);
    to->dwSize=sizeof *to;
    return DD_OK;
}
template<class Desc>
static bool importDesc(const Desc *from,DDSURFACEDESC *to) {
    if (!from || from->dwSize!=sizeof *from) return false;
    memcpy(static_cast<void *>(to),from,sizeof *to);
    to->dwSize=sizeof *to;
    return true;
}

template<class Core,class I,class Desc,class Caps,class Callback,class UnlockArg>
struct SurfaceView : I {
    Core *const core;
    explicit SurfaceView(Core *object) : core(object) {}

    // Accept only surfaces made by this DLL. They share this class's vtable.
    bool peer(I *other,IDirectDrawSurface **out) const {
        *out=nullptr;
        if (!other) return true;
        if (memcmp(static_cast<const I *>(this),other,sizeof(void *))) return false;
        *out=static_cast<SurfaceView *>(other)->core;
        return true;
    }
    static I *view(IDirectDrawSurface *surface) {
        I *out=nullptr;
        if (surface) static_cast<Core *>(surface)->view(&out);
        return out;
    }

    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return core->QueryInterface(id,out); }
    ULONG WINAPI AddRef() override { return core->AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return core->Release(); }

    HRESULT WINAPI AddAttachedSurface(I *other) override { Hold turn;
        IDirectDrawSurface *surface;
        return peer(other,&surface) ? core->AddAttachedSurface(surface) : DDERR_INVALIDOBJECT;
    }
    HRESULT WINAPI AddOverlayDirtyRect(RECT *r) override { Hold turn; return core->AddOverlayDirtyRect(r); }
    HRESULT WINAPI Blt(RECT *dst,I *src,RECT *from,DWORD flags,DDBLTFX *fx) override { Hold turn;
        IDirectDrawSurface *source;
        if (!peer(src,&source)) return DDERR_INVALIDOBJECT;
        // Copies finish before returning, so there is nothing to wait for.
        return core->Blt(dst,source,from,flags & ~DDBLT_DONOTWAIT,fx);
    }
    HRESULT WINAPI BltBatch(DDBLTBATCH *b,DWORD n,DWORD f) override { Hold turn; return core->BltBatch(b,n,f); }
    HRESULT WINAPI BltFast(DWORD x,DWORD y,I *src,RECT *from,DWORD flags) override { Hold turn;
        IDirectDrawSurface *source;
        if (!peer(src,&source)) return DDERR_INVALIDOBJECT;
        return core->BltFast(x,y,source,from,flags & ~DDBLTFAST_DONOTWAIT);
    }
    HRESULT WINAPI DeleteAttachedSurface(DWORD flags,I *other) override { Hold turn;
        IDirectDrawSurface *surface;
        return peer(other,&surface) ? core->DeleteAttachedSurface(flags,surface) : DDERR_INVALIDOBJECT;
    }
    HRESULT WINAPI EnumAttachedSurfaces(void *ctx,Callback callback) override { Hold turn;
        if (!callback) return DDERR_INVALIDPARAMS;
        struct Call { Callback callback; void *ctx; } call={callback,ctx};
        return core->EnumAttachedSurfaces(&call,[](IDirectDrawSurface *s,DDSURFACEDESC *d,void *p) CALLBACK -> HRESULT {
            auto call=static_cast<Call *>(p);
            Desc desc;
            desc.dwSize=sizeof desc;
            exportDesc(*d,&desc);
            // Versions 2 and 3 still enumerate version 1 surfaces.
            if constexpr (std::is_same_v<Callback,LPDDENUMSURFACESCALLBACK>) return call->callback(s,&desc,call->ctx);
            else return call->callback(view(s),&desc,call->ctx);
        });
    }
    STUB(EnumOverlayZOrders,DWORD,void *,Callback)
    HRESULT WINAPI Flip(I *target,DWORD flags) override { Hold turn;
        IDirectDrawSurface *to;
        if (!peer(target,&to)) return DDERR_INVALIDOBJECT;
        return core->flip(to,flags);
    }
    HRESULT WINAPI GetAttachedSurface(Caps *caps,I **out) override { Hold turn;
        if (!caps || !out) return DDERR_INVALIDPARAMS;
        DDSCAPS wanted={caps->dwCaps};
        IDirectDrawSurface *found=nullptr;
        DWORD further=0;
        // The sides of a cube differ only in the second word.
        if constexpr (std::is_same_v<Caps,DDSCAPS2>) further=caps->dwCaps2 & (DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES|DDSCAPS2_MIPMAPSUBLEVEL);
        HRESULT hr=core->attached(&wanted,further,&found);
        *out=view(found);
        return hr;
    }
    HRESULT WINAPI GetBltStatus(DWORD f) override { return core->GetBltStatus(f); }
    HRESULT WINAPI GetCaps(Caps *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out={};
        if constexpr (std::is_same_v<Caps,DDSCAPS2>) *out=core->more;
        out->dwCaps=core->desc.ddsCaps.dwCaps;
        return DD_OK;
    }
    HRESULT WINAPI GetClipper(IDirectDrawClipper **out) override { Hold turn; return core->GetClipper(out); }
    HRESULT WINAPI GetColorKey(DWORD f,DDCOLORKEY *k) override { Hold turn; return core->GetColorKey(f,k); }
    HRESULT WINAPI GetDC(HDC *out) override { Hold turn; return core->GetDC(out); }
    HRESULT WINAPI GetFlipStatus(DWORD f) override { return core->GetFlipStatus(f & ~DDFLIP_DONOTWAIT); }
    HRESULT WINAPI GetOverlayPosition(LONG *x,LONG *y) override { Hold turn; return core->GetOverlayPosition(x,y); }
    HRESULT WINAPI GetPalette(IDirectDrawPalette **out) override { Hold turn; return core->GetPalette(out); }
    HRESULT WINAPI GetPixelFormat(DDPIXELFORMAT *out) override { Hold turn; return core->GetPixelFormat(out); }
    HRESULT WINAPI GetSurfaceDesc(Desc *out) override { Hold turn;
        HRESULT hr=exportDesc(core->desc,out);
        if constexpr (std::is_same_v<Desc,DDSURFACEDESC2>) if (SUCCEEDED(hr)) {
            out->ddsCaps=core->more;
            out->ddsCaps.dwCaps=core->desc.ddsCaps.dwCaps;
        }
        return hr;
    }
    HRESULT WINAPI Initialize(IDirectDraw *,Desc *) override { return DDERR_ALREADYINITIALIZED; }
    HRESULT WINAPI IsLost() override { return core->IsLost(); }
    HRESULT WINAPI Lock(RECT *r,Desc *out,DWORD flags,HANDLE event) override { Hold turn;
        if (!out || out->dwSize!=sizeof *out) return DDERR_INVALIDPARAMS;
        DDSURFACEDESC desc{};
        desc.dwSize=sizeof desc;
        // The remaining flags describe intent. Pixels are always coherent here.
        constexpr DWORD hints=DDLOCK_DONOTWAIT|DDLOCK_NOOVERWRITE|DDLOCK_DISCARDCONTENTS;
        HRESULT hr=core->Lock(r,&desc,flags & ~hints,event);
        if (SUCCEEDED(hr)) exportDesc(desc,out);
        return hr;
    }
    HRESULT WINAPI ReleaseDC(HDC dc) override { Hold turn; return core->ReleaseDC(dc); }
    HRESULT WINAPI Restore() override { return core->Restore(); }
    HRESULT WINAPI SetClipper(IDirectDrawClipper *c) override { Hold turn; return core->SetClipper(c); }
    HRESULT WINAPI SetColorKey(DWORD f,DDCOLORKEY *k) override { Hold turn; return core->SetColorKey(f,k); }
    HRESULT WINAPI SetOverlayPosition(LONG x,LONG y) override { Hold turn; return core->SetOverlayPosition(x,y); }
    HRESULT WINAPI SetPalette(IDirectDrawPalette *p) override { Hold turn; return core->SetPalette(p); }
    HRESULT WINAPI Unlock(UnlockArg arg) override { Hold turn;
        // Versions 1 to 3 pass the locked pointer. Later ones pass the locked rectangle.
        if constexpr (std::is_same_v<UnlockArg,void *>) return core->Unlock(arg);
        else return core->unlockArea(arg);
    }
    STUB(UpdateOverlay,RECT *,I *,RECT *,DWORD,DDOVERLAYFX *)
    HRESULT WINAPI UpdateOverlayDisplay(DWORD f) override { Hold turn; return core->UpdateOverlayDisplay(f); }
    STUB(UpdateOverlayZOrder,DWORD,I *)
    HRESULT WINAPI GetDDInterface(void **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        const IID &id=std::is_same_v<I,IDirectDrawSurface7> ? IID_IDirectDraw7 :
                      std::is_same_v<I,IDirectDrawSurface4> ? IID_IDirectDraw4 : IID_IDirectDraw;
        return core->draw->QueryInterface(id,out);
    }
    // Surfaces already live in ordinary memory.
    HRESULT WINAPI PageLock(DWORD flags) override { return flags ? DDERR_INVALIDPARAMS : DD_OK; }
    HRESULT WINAPI PageUnlock(DWORD flags) override { return flags ? DDERR_INVALIDPARAMS : DD_OK; }
};

// A texture of Direct3D 1 to 3 is another view of its surface. The two versions differ only in the device they name.
template<class Core,class I,class DeviceI>
struct TextureView : I {
    Core *const core;
    explicit TextureView(Core *object) : core(object) {}
    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return core->QueryInterface(id,out); }
    ULONG WINAPI AddRef() override { return core->AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return core->Release(); }
    HRESULT WINAPI Initialize(IDirect3DDevice *,IDirectDrawSurface *) { return DDERR_ALREADYINITIALIZED; } // The first version only
    HRESULT WINAPI Unload() { return D3D_OK; }
    HRESULT WINAPI GetHandle(DeviceI *device,D3DTEXTUREHANDLE *out) override { Hold turn; return device ? core->nameTexture(out) : DDERR_INVALIDPARAMS; }
    HRESULT WINAPI PaletteChanged(DWORD,DWORD) override { return D3D_OK; } // Noticed anyway
    HRESULT WINAPI Load(I *from) override { Hold turn;
        if (!from || memcmp(static_cast<const I *>(this),from,sizeof(void *))) return DDERR_INVALIDPARAMS;
        return core->loadTexture(static_cast<TextureView *>(from)->core);
    }
};
template<class Core>
struct SurfaceView2 final : SurfaceView<Core,IDirectDrawSurface2,DDSURFACEDESC,DDSCAPS,LPDDENUMSURFACESCALLBACK,void *> {
    using SurfaceView2::SurfaceView::SurfaceView;
};
template<class Core>
struct SurfaceView3 final : SurfaceView<Core,IDirectDrawSurface3,DDSURFACEDESC,DDSCAPS,LPDDENUMSURFACESCALLBACK,void *> {
    using SurfaceView3::SurfaceView::SurfaceView;
    HRESULT WINAPI SetSurfaceDesc(DDSURFACEDESC *d,DWORD flags) override { Hold turn;
        return d && d->dwSize==sizeof *d ? this->core->redefine(*d,flags) : DDERR_INVALIDPARAMS;
    }
};
template<class Core,class I,class Callback>
struct ModernSurfaceView : SurfaceView<Core,I,DDSURFACEDESC2,DDSCAPS2,Callback,RECT *> {
    using ModernSurfaceView::SurfaceView::SurfaceView;
    HRESULT WINAPI SetSurfaceDesc(DDSURFACEDESC2 *d,DWORD flags) override { Hold turn;
        DDSURFACEDESC desc;
        return importDesc(d,&desc) ? this->core->redefine(desc,flags) : DDERR_INVALIDPARAMS;
    }
    HRESULT WINAPI SetPrivateData(REFGUID id,void *data,DWORD size,DWORD flags) override { Hold turn;
        return this->core->setNote(id,data,size,flags);
    }
    HRESULT WINAPI GetPrivateData(REFGUID id,void *out,DWORD *size) override { Hold turn; return this->core->getNote(id,out,size); }
    HRESULT WINAPI FreePrivateData(REFGUID id) override { Hold turn; return this->core->dropNote(id); }
    HRESULT WINAPI GetUniquenessValue(DWORD *out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=this->core->contentVersion();
        return DD_OK;
    }
    HRESULT WINAPI ChangeUniquenessValue() override { Hold turn;
        this->core->pixels->version=Core::freshVersion();
        return DD_OK;
    }
};
template<class Core>
struct SurfaceView4 final : ModernSurfaceView<Core,IDirectDrawSurface4,LPDDENUMSURFACESCALLBACK2> {
    using SurfaceView4::ModernSurfaceView::ModernSurfaceView;
};
template<class Core>
struct SurfaceView7 final : ModernSurfaceView<Core,IDirectDrawSurface7,LPDDENUMSURFACESCALLBACK7> {
    using SurfaceView7::ModernSurfaceView::ModernSurfaceView;
    // These belong to managed textures, which early Direct3D will add.
    HRESULT WINAPI SetPriority(DWORD) override { return DDERR_INVALIDOBJECT; }
    HRESULT WINAPI GetPriority(DWORD *) override { return DDERR_INVALIDOBJECT; }
    HRESULT WINAPI SetLOD(DWORD) override { return DDERR_INVALIDOBJECT; }
    HRESULT WINAPI GetLOD(DWORD *) override { return DDERR_INVALIDOBJECT; }
};

template<class Core,class I,class SurfaceI,class Callback,class Identifier>
struct DrawView : I {
    Core *const core;
    explicit DrawView(Core *object) : core(object) {}

    HRESULT WINAPI QueryInterface(REFIID id,void **out) override { Hold turn; return core->QueryInterface(id,out); }
    ULONG WINAPI AddRef() override { return core->AddRef(); }
    ULONG WINAPI Release() override { Hold turn; return core->Release(); }

    HRESULT WINAPI Compact() override { return core->Compact(); }
    HRESULT WINAPI CreateClipper(DWORD f,IDirectDrawClipper **out,IUnknown *u) override { Hold turn; return core->CreateClipper(f,out,u); }
    HRESULT WINAPI CreatePalette(DWORD f,PALETTEENTRY *e,IDirectDrawPalette **out,IUnknown *u) override { Hold turn;
        return core->CreatePalette(f,e,out,u);
    }
    HRESULT WINAPI CreateSurface(DDSURFACEDESC2 *d,SurfaceI **out,IUnknown *u) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        DDSURFACEDESC desc;
        if (!importDesc(d,&desc)) return DDERR_INVALIDPARAMS;
        core->further=d->ddsCaps;
        IDirectDrawSurface *made=nullptr;
        HRESULT hr=core->CreateSurface(&desc,&made,u);
        *out=core->template view<SurfaceI>(made);
        return hr;
    }
    HRESULT WINAPI DuplicateSurface(SurfaceI *src,SurfaceI **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        *out=nullptr;
        if (!src) return DDERR_INVALIDPARAMS;
        IDirectDrawSurface *original=core->template find<SurfaceI>(src), *copy=nullptr;
        if (!original) return DDERR_INVALIDOBJECT;
        HRESULT hr=core->DuplicateSurface(original,&copy);
        *out=core->template view<SurfaceI>(copy);
        return hr;
    }
    HRESULT WINAPI EnumDisplayModes(DWORD flags,DDSURFACEDESC2 *filter,void *ctx,LPDDENUMMODESCALLBACK2 callback) override {
        DDSURFACEDESC wanted;
        if (!callback || (filter && !importDesc(filter,&wanted))) return DDERR_INVALIDPARAMS;
        struct Call { LPDDENUMMODESCALLBACK2 callback; void *ctx; } call={callback,ctx};
        return core->EnumDisplayModes(flags,filter ? &wanted : nullptr,&call,[](DDSURFACEDESC *d,void *p) CALLBACK -> HRESULT {
            auto call=static_cast<Call *>(p);
            DDSURFACEDESC2 desc;
            desc.dwSize=sizeof desc;
            exportDesc(*d,&desc);
            return call->callback(&desc,call->ctx);
        });
    }
    HRESULT WINAPI EnumSurfaces(DWORD flags,DDSURFACEDESC2 *filter,void *ctx,Callback callback) override { Hold turn;
        DDSURFACEDESC wanted;
        if (!callback || (filter && !importDesc(filter,&wanted))) return DDERR_INVALIDPARAMS;
        struct Call { Core *core; Callback callback; void *ctx; } call={core,callback,ctx};
        return core->EnumSurfaces(flags,filter ? &wanted : nullptr,&call,[](IDirectDrawSurface *s,DDSURFACEDESC *d,void *p) CALLBACK -> HRESULT {
            auto call=static_cast<Call *>(p);
            DDSURFACEDESC2 desc;
            desc.dwSize=sizeof desc;
            exportDesc(*d,&desc);
            return call->callback(call->core->template view<SurfaceI>(s),&desc,call->ctx);
        });
    }
    HRESULT WINAPI FlipToGDISurface() override { Hold turn; return core->FlipToGDISurface(); }
    HRESULT WINAPI GetCaps(DDCAPS *a,DDCAPS *b) override { Hold turn; return core->GetCaps(a,b); }
    HRESULT WINAPI GetDisplayMode(DDSURFACEDESC2 *out) override {
        DDSURFACEDESC desc{};
        desc.dwSize=sizeof desc;
        if (!out || out->dwSize!=sizeof *out) return DDERR_INVALIDPARAMS;
        HRESULT hr=core->GetDisplayMode(&desc);
        return FAILED(hr) ? hr : exportDesc(desc,out);
    }
    HRESULT WINAPI GetFourCCCodes(DWORD *n,DWORD *codes) override { Hold turn; return core->GetFourCCCodes(n,codes); }
    HRESULT WINAPI GetGDISurface(SurfaceI **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        IDirectDrawSurface *found=nullptr;
        HRESULT hr=core->GetGDISurface(&found);
        *out=core->template view<SurfaceI>(found);
        return hr;
    }
    HRESULT WINAPI GetMonitorFrequency(DWORD *out) override { return core->GetMonitorFrequency(out); }
    HRESULT WINAPI GetScanLine(DWORD *out) override { return core->GetScanLine(out); }
    HRESULT WINAPI GetVerticalBlankStatus(BOOL *out) override { return core->GetVerticalBlankStatus(out); }
    HRESULT WINAPI Initialize(GUID *guid) override { return core->Initialize(guid); }
    HRESULT WINAPI RestoreDisplayMode() override { return core->RestoreDisplayMode(); }
    HRESULT WINAPI SetCooperativeLevel(HWND w,DWORD f) override { return core->SetCooperativeLevel(w,f); }
    HRESULT WINAPI SetDisplayMode(DWORD w,DWORD h,DWORD bits,DWORD hz,DWORD f) override {
        return core->SetDisplayMode(w,h,bits,hz,f);
    }
    HRESULT WINAPI WaitForVerticalBlank(DWORD f,HANDLE h) override { return core->WaitForVerticalBlank(f,h); }
    HRESULT WINAPI GetAvailableVidMem(DDSCAPS2 *caps,DWORD *total,DWORD *available) override { Hold turn;
        if (!caps) return DDERR_INVALIDPARAMS;
        DDSCAPS wanted={caps->dwCaps};
        return core->GetAvailableVidMem(&wanted,total,available);
    }
    HRESULT WINAPI GetSurfaceFromDC(HDC dc,SurfaceI **out) override { Hold turn;
        if (!out) return DDERR_INVALIDPARAMS;
        IDirectDrawSurface *found=core->surfaceFromDC(dc);
        if (found) found->AddRef();
        *out=core->template view<SurfaceI>(found);
        return found ? DD_OK : DDERR_NOTFOUND;
    }
    HRESULT WINAPI RestoreAllSurfaces() override { return core->restoreAll(); }
    HRESULT WINAPI TestCooperativeLevel() override { return core->testLevel(); }
    HRESULT WINAPI GetDeviceIdentifier(Identifier *out,DWORD flags) override { Hold turn;
        if (!out || (flags & ~DDGDI_GETHOSTIDENTIFIER)) return DDERR_INVALIDPARAMS;
        *out={};
        lstrcpynA(out->szDriver,"ddraw.dll",sizeof out->szDriver);
        lstrcpynA(out->szDescription,"LegacyMetal",sizeof out->szDescription);
        out->liDriverVersion.QuadPart=1;
        out->dwVendorId=0x106b;
        out->guidDeviceIdentifier={0x4c4d4554,0x414c,0x4444,{0x52,0x41,0x57,0x00,0x00,0x00,0x00,0x01}};
        return DD_OK;
    }
};
template<class Core>
struct DrawView4 final : DrawView<Core,IDirectDraw4,IDirectDrawSurface4,LPDDENUMSURFACESCALLBACK2,DDDEVICEIDENTIFIER> {
    using DrawView4::DrawView::DrawView;
};
template<class Core>
struct DrawView7 final : DrawView<Core,IDirectDraw7,IDirectDrawSurface7,LPDDENUMSURFACESCALLBACK7,DDDEVICEIDENTIFIER2> {
    using DrawView7::DrawView::DrawView;
    STUB(StartModeTest,SIZE *,DWORD,DWORD)
    STUB(EvaluateMode,DWORD,DWORD *)
};
