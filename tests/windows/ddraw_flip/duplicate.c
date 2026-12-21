#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL duplicate %d %s\n",__LINE__,#e); return 0; } } while (0)

static int alias_operations(IDirectDrawSurface *a,IDirectDrawSurface *b) {
    DDSURFACEDESC d={.dwSize=sizeof d};
    HDC dc=NULL;
    CHECK(IDirectDrawSurface_GetDC(b,&dc)==DD_OK);
    CHECK(IDirectDrawSurface_Lock(a,NULL,&d,0,NULL)==DDERR_SURFACEBUSY);
    CHECK(SetPixel(dc,0,0,RGB(1,2,3))==RGB(1,2,3));
    CHECK(IDirectDrawSurface_ReleaseDC(b,dc)==DD_OK);
    CHECK(IDirectDrawSurface_Lock(a,NULL,&d,0,NULL)==DD_OK);
    CHECK(*(DWORD *)d.lpSurface==0x010203);
    CHECK(IDirectDrawSurface_GetDC(b,&dc)==DDERR_SURFACEBUSY);
    CHECK(IDirectDrawSurface_Unlock(b,NULL)==DDERR_NOTLOCKED);
    for (int y=0;y<4;y++) {
        DWORD *row=(DWORD *)((BYTE *)d.lpSurface+y*d.lPitch);
        for (int x=0;x<8;x++) row[x]=10*y+x;
    }
    CHECK(IDirectDrawSurface_Unlock(a,NULL)==DD_OK);
    RECT rows={0,0,8,3};
    CHECK(IDirectDrawSurface_BltFast(b,0,1,a,&rows,0)==DD_OK);
    RECT from={0,0,4,1},to={0,0,8,1};
    CHECK(IDirectDrawSurface_Blt(a,&to,b,&from,0,NULL)==DD_OK);
    CHECK(IDirectDrawSurface_Lock(b,NULL,&d,DDLOCK_READONLY,NULL)==DD_OK);
    for (DWORD y=0;y<4;y++) {
        DWORD *row=(DWORD *)((BYTE *)d.lpSurface+y*d.lPitch);
        for (DWORD x=0;x<8;x++) CHECK(row[x]==(y ? 10*(y-1)+x : x/2));
    }
    CHECK(IDirectDrawSurface_Unlock(b,NULL)==DD_OK);
    DDCOLORKEY key={7,7};
    CHECK(IDirectDrawSurface_SetColorKey(b,DDCKEY_SRCBLT,&key)==DD_OK);
    CHECK(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&key)==DDERR_NOCOLORKEY);
    return 1;
}

int test_duplicate(IDirectDraw *dd,int project) {
    for (int originalFirst=0;originalFirst<2;originalFirst++) {
        IDirectDrawSurface *a=NULL,*b=NULL;
        DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
            .dwWidth=8,.dwHeight=4,.ddsCaps={DDSCAPS_SYSTEMMEMORY|DDSCAPS_OFFSCREENPLAIN}};
        CHECK(IDirectDraw_CreateSurface(dd,&d,&a,NULL)==DD_OK);
        CHECK(IDirectDrawSurface_Lock(a,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
        *(DWORD *)d.lpSurface=0x00010203;
        CHECK(IDirectDrawSurface_Unlock(a,NULL)==DD_OK);
        HRESULT hr;
        if (originalFirst) {
            IDirectDraw2 *two=NULL;
            CHECK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two)==S_OK);
            hr=IDirectDraw2_DuplicateSurface(two,a,&b);
            IDirectDraw2_Release(two);
        } else hr=IDirectDraw_DuplicateSurface(dd,a,&b);
        CHECK(hr==DD_OK && b && b!=a);
        if (project) CHECK(alias_operations(a,b));
        CHECK(IDirectDrawSurface_Lock(a,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
        CHECK(d.ddpfPixelFormat.dwRGBBitCount==32);
        *(DWORD *)d.lpSurface=0x00112233;
        CHECK(IDirectDrawSurface_Unlock(a,NULL)==DD_OK);
        CHECK(IDirectDrawSurface_Lock(b,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
        printf("duplicate pixel %08lx\n",(unsigned long)*(DWORD *)d.lpSurface);
        if (project) CHECK(*(DWORD *)d.lpSurface==0x00112233);
        *(DWORD *)d.lpSurface=0x00556677;
        CHECK(IDirectDrawSurface_Unlock(b,NULL)==DD_OK);
        if (originalFirst) IDirectDrawSurface_Release(a);
        else IDirectDrawSurface_Release(b);
        IDirectDrawSurface *live=originalFirst ? b : a;
        CHECK(IDirectDrawSurface_Lock(live,NULL,&d,DDLOCK_WAIT,NULL)==DD_OK);
        if (project || originalFirst) CHECK(*(DWORD *)d.lpSurface==0x00556677);
        else printf("control original after duplicate write %08lx\n",(unsigned long)*(DWORD *)d.lpSurface);
        CHECK(IDirectDrawSurface_Unlock(live,NULL)==DD_OK);
        IDirectDrawSurface_Release(live);
    }
    if (project) {
        IDirectDrawSurface *out=(IDirectDrawSurface *)dd;
        CHECK(IDirectDraw_DuplicateSurface(dd,NULL,&out)==DDERR_INVALIDPARAMS && !out);
        CHECK(IDirectDraw_DuplicateSurface(dd,(IDirectDrawSurface *)dd,&out)==DDERR_INVALIDOBJECT && !out);
        puts("PASS duplicate shared pixels, GDI, overlap and both release orders");
    } else puts("PASS control duplicate creation and release orders");
    return 1;
}
