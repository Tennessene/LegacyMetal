#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL GDI %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL GDI %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

int test_gdi(HWND win,IDirectDrawSurface *primary,IDirectDrawSurface *surface,int project) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    HDC dc=NULL,other=NULL;
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_WAIT,NULL));
    *(DWORD *)l.lpSurface=0x1f7249;
    if (project) CHECK(IDirectDrawSurface_GetDC(surface,&other)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface_Unlock(surface,NULL));
    OK(IDirectDrawSurface_GetDC(surface,&dc));
    CHECK(dc && GetPixel(dc,0,0)==RGB(31,114,73));
    CHECK(IDirectDrawSurface_GetDC(surface,&other)==DDERR_DCALREADYCREATED);
    CHECK(IDirectDrawSurface_Lock(surface,NULL,&l,0,NULL)==DDERR_SURFACEBUSY);
    if (project) {
        CHECK(IDirectDrawSurface_ReleaseDC(surface,NULL)==DDERR_INVALIDPARAMS);
        DDBLTFX busy={.dwSize=sizeof busy};
        CHECK(IDirectDrawSurface_Blt(surface,NULL,NULL,NULL,DDBLT_COLORFILL,&busy)==DDERR_SURFACEBUSY);
    }
    RECT box={1,1,7,4};
    HBRUSH brush=CreateSolidBrush(RGB(17,93,205));
    CHECK(brush && FillRect(dc,&box,brush) && DeleteObject(brush));
    CHECK(SetPixelV(dc,6,3,RGB(67,123,9)));
    OK(IDirectDrawSurface_ReleaseDC(surface,dc));
    CHECK(IDirectDrawSurface_ReleaseDC(surface,dc)==DDERR_NODC);
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    CHECK((((DWORD *)((BYTE *)l.lpSurface+l.lPitch))[1]&0xffffff)==0x115dcd);
    CHECK((((DWORD *)((BYTE *)l.lpSurface+3*l.lPitch))[6]&0xffffff)==0x437b09);
    OK(IDirectDrawSurface_Unlock(surface,NULL));
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=0xef3091;
    RECT one={3,2,4,3};
    OK(IDirectDrawSurface_Blt(surface,&one,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_GetDC(surface,&dc));
    CHECK(GetPixel(dc,3,2)==RGB(239,48,145));
    OK(IDirectDrawSurface_ReleaseDC(surface,dc));
    POINT origin={0};
    CHECK(ClientToScreen(win,&origin));
    RECT dst={0,0,6,3};
    OffsetRect(&dst,origin.x,origin.y);
    OK(IDirectDrawSurface_Blt(primary,&dst,surface,&box,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(primary,&dst,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) for (int x=0;x<6;x++) {
        DWORD expected=(x==5 && y==2)?0x437b09:(x==2 && y==1)?0xef3091:0x115dcd;
        CHECK(((((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x])&0xffffff)==expected);
    }
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    puts("PASS GDI offscreen DC, lock, fill and 18 primary pixels");
    for (int pass=0;pass<2;pass++) {
        OK(IDirectDrawSurface_GetDC(primary,&dc));
        CHECK(GetPixel(dc,origin.x+2,origin.y+1)==(pass?RGB(22,155,114):RGB(239,48,145)));
        CHECK(IDirectDrawSurface_Lock(primary,&dst,&l,DDLOCK_READONLY,NULL)==DDERR_SURFACEBUSY);
        if (!pass) {
            RECT area={origin.x+1,origin.y+1,origin.x+5,origin.y+3};
            brush=CreateSolidBrush(RGB(22,155,114));
            CHECK(brush && FillRect(dc,&area,brush) && DeleteObject(brush));
        } else CHECK(SetPixelV(dc,origin.x+5,origin.y+2,RGB(200,12,11)));
        OK(IDirectDrawSurface_ReleaseDC(primary,dc));
    }
    OK(IDirectDrawSurface_Lock(primary,&dst,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) for (int x=0;x<6;x++) {
        DWORD expected=(x==5 && y==2)?0xc80c0b:(x>=1 && x<5 && y>=1)?0x169b72:0x115dcd;
        CHECK((((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff)==expected);
    }
    OK(IDirectDrawSurface_Unlock(primary,NULL));
    puts("PASS primary DC screen coordinates, reacquisition and untouched pixels");
    return 1;
}
