#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL device2 %d %s\n",__LINE__,#e); return 0; } } while (0)

int test_device2(IDirectDraw *dd,int project) {
    IDirectDraw2 *two=NULL;
    IDirectDraw *one=NULL;
    IUnknown *a=NULL,*b=NULL;
    CHECK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two)==S_OK);
    CHECK(IDirectDraw2_QueryInterface(two,&IID_IDirectDraw,(void **)&one)==S_OK && one==dd);
    CHECK(IDirectDraw_QueryInterface(dd,&IID_IUnknown,(void **)&a)==S_OK);
    CHECK(IDirectDraw2_QueryInterface(two,&IID_IUnknown,(void **)&b)==S_OK && a==b);
    IUnknown_Release(a);
    IUnknown_Release(b);
    IDirectDraw_Release(one);
    if (project) {
        void *other=two;
        CHECK(IDirectDraw2_QueryInterface(two,&IID_IDirectDrawPalette,&other)==E_NOINTERFACE && !other);
        CHECK(IDirectDraw2_AddRef(two)==3 && IDirectDraw2_Release(two)==2);
    }

    DDCAPS caps={.dwSize=sizeof caps};
    CHECK(IDirectDraw2_GetCaps(two,&caps,NULL)==DD_OK);
    DDSCAPS video={.dwCaps=DDSCAPS_VIDEOMEMORY};
    DWORD total=1,avail=2;
    CHECK(IDirectDraw2_GetAvailableVidMem(two,&video,&total,&avail)==DD_OK && avail<=total);
    if (project) {
        CHECK(total==caps.dwVidMemTotal && avail==caps.dwVidMemFree && total);
        CHECK(IDirectDraw2_GetAvailableVidMem(two,NULL,&total,NULL)==DDERR_INVALIDPARAMS);
        CHECK(IDirectDraw2_GetAvailableVidMem(two,&video,NULL,NULL)==DDERR_INVALIDPARAMS);
        avail=total=1;
        CHECK(IDirectDraw2_GetAvailableVidMem(two,&video,NULL,&avail)==DD_OK && avail==caps.dwVidMemFree);
        CHECK(IDirectDraw2_GetAvailableVidMem(two,&video,&total,NULL)==DD_OK && total==caps.dwVidMemTotal);
        video.dwCaps=DDSCAPS_SYSTEMMEMORY;
        CHECK(IDirectDraw2_GetAvailableVidMem(two,&video,&total,NULL)==DDERR_UNSUPPORTED);
    }

    IDirectDrawSurface *src=NULL,*dst=NULL;
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
        .dwWidth=8,.dwHeight=4,.ddsCaps={DDSCAPS_SYSTEMMEMORY|DDSCAPS_OFFSCREENPLAIN}};
    CHECK(IDirectDraw2_CreateSurface(two,&d,&src,NULL)==DD_OK);
    CHECK(IDirectDraw_CreateSurface(dd,&d,&dst,NULL)==DD_OK);
    IDirectDraw2_Release(two);
    CHECK(IDirectDrawSurface_Lock(src,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
    *(DWORD *)d.lpSurface=0x0055aa33;
    CHECK(IDirectDrawSurface_Unlock(src,NULL)==DD_OK);
    CHECK(IDirectDrawSurface_Blt(dst,NULL,src,NULL,DDBLT_WAIT,NULL)==DD_OK);
    CHECK(IDirectDrawSurface_Lock(dst,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
    CHECK(*(DWORD *)d.lpSurface==0x0055aa33);
    CHECK(IDirectDrawSurface_Unlock(dst,NULL)==DD_OK);
    IDirectDrawSurface_Release(src);
    IDirectDrawSurface_Release(dst);
    if (project) CHECK(IDirectDraw_AddRef(dd)==2 && IDirectDraw_Release(dd)==1);
    puts("PASS DirectDraw 2 identity, video memory query and cross-version blit");
    return 1;
}
