#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL modes %d %s\n",__LINE__,#e); return 0; } } while (0)
struct results {
    DWORD width,height,bits,rate;
    unsigned count,matched;
    int cancel,invalid;
};

static HRESULT WINAPI collect(DDSURFACEDESC *d,void *context) {
    struct results *r=context;
    DWORD required=DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT|DDSD_PITCH|DDSD_REFRESHRATE;
    DDPIXELFORMAT p=d->ddpfPixelFormat;
    if ((d->dwFlags&required)!=required || d->dwSize!=sizeof *d || !d->dwWidth || !d->dwHeight ||
        p.dwSize!=sizeof p || !p.dwRGBBitCount || d->lPitch<(LONG)(d->dwWidth*(p.dwRGBBitCount/8)) ||
        (!r->rate && d->dwRefreshRate)) r->invalid=1;
    if (p.dwRGBBitCount==8 && !(p.dwFlags&DDPF_PALETTEINDEXED8)) r->invalid=1;
    if (p.dwRGBBitCount==16 && (p.dwRBitMask!=0xf800 || p.dwGBitMask!=0x07e0 || p.dwBBitMask!=31))
        r->invalid=1;
    if (p.dwRGBBitCount==32 && (p.dwRBitMask!=0xff0000 || p.dwGBitMask!=0xff00 || p.dwBBitMask!=0xff))
        r->invalid=1;
    if (d->dwWidth==r->width && d->dwHeight==r->height && p.dwRGBBitCount==r->bits &&
        d->dwRefreshRate==r->rate) r->matched++;
    r->count++;
    return r->cancel ? DDENUMRET_CANCEL : DDENUMRET_OK;
}

int test_modes(IDirectDraw *dd,int project) {
    DDSURFACEDESC current={.dwSize=sizeof current};
    CHECK(IDirectDraw_GetDisplayMode(dd,&current)==DD_OK);
    DWORD hz=0;
    CHECK(IDirectDraw_GetMonitorFrequency(dd,&hz)==DD_OK);
    CHECK(current.dwWidth==(DWORD)GetSystemMetrics(SM_CXSCREEN));
    CHECK(current.dwHeight==(DWORD)GetSystemMetrics(SM_CYSCREEN));
    CHECK(hz && hz==current.dwRefreshRate && current.ddpfPixelFormat.dwRGBBitCount==32);
    struct results r={.width=current.dwWidth,.height=current.dwHeight,.bits=32};
    CHECK(IDirectDraw_EnumDisplayModes(dd,0,NULL,&r,collect)==DD_OK);
    printf("modes %lux%lu %luHz count=%u matches=%u invalid=%d\n",r.width,r.height,hz,r.count,r.matched,r.invalid);
    CHECK(r.count && r.matched==1 && !r.invalid);
    r.count=r.matched=0;
    r.rate=hz;
    DDSURFACEDESC filter=current;
    filter.dwFlags=DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT|DDSD_REFRESHRATE;
    CHECK(IDirectDraw_EnumDisplayModes(dd,DDEDM_REFRESHRATES,&filter,&r,collect)==DD_OK);
    CHECK(!r.invalid && r.count==1 && r.matched==1);
    r.count=0;
    filter.dwWidth=0x7fffffff;
    CHECK(IDirectDraw_EnumDisplayModes(dd,DDEDM_REFRESHRATES,&filter,&r,collect)==DD_OK);
    CHECK(!r.count);
    r.cancel=1;
    CHECK(IDirectDraw_EnumDisplayModes(dd,DDEDM_REFRESHRATES,NULL,&r,collect)==DD_OK && r.count==1);
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,
                     .dwWidth=13,.dwHeight=4,.ddpfPixelFormat=current.ddpfPixelFormat};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *surface=NULL;
    CHECK(IDirectDraw_CreateSurface(dd,&d,&surface,NULL)==DD_OK);
    DDPIXELFORMAT actual={.dwSize=sizeof actual};
    CHECK(IDirectDrawSurface_GetPixelFormat(surface,&actual)==DD_OK);
    CHECK(actual.dwRGBBitCount==32 && actual.dwRBitMask==0xff0000 && actual.dwGBitMask==0xff00 &&
          actual.dwBBitMask==0xff);
    IDirectDrawSurface_Release(surface);
    puts("PASS explicit current XRGB32 offscreen format");
    if (project) {
        CHECK(IDirectDraw_EnumDisplayModes(dd,0,NULL,&r,NULL)==DDERR_INVALIDPARAMS);
        CHECK(IDirectDraw_GetMonitorFrequency(dd,NULL)==DDERR_INVALIDPARAMS);
        current.dwSize--;
        CHECK(IDirectDraw_GetDisplayMode(dd,&current)==DDERR_INVALIDPARAMS);
    }
    puts("PASS current mode, frequency, filters and callback cancellation");
    return 1;
}
