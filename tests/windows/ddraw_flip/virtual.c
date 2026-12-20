#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL virtual %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL virtual %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

static int indexed(IDirectDraw *dd) {
    OK(IDirectDraw_SetDisplayMode(dd,320,200,8));
    DDSURFACEDESC mode={.dwSize=sizeof mode};
    OK(IDirectDraw_GetDisplayMode(dd,&mode));
    CHECK(mode.dwWidth==320 && mode.dwHeight==200 && mode.lPitch==320);
    CHECK(mode.ddpfPixelFormat.dwFlags&DDPF_PALETTEINDEXED8);
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_COMPLEX|DDSCAPS_FLIP;
    IDirectDrawSurface *front=NULL,*back=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    DDSCAPS caps={DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface_GetAttachedSurface(front,&caps,&back));
    CHECK(IDirectDraw_SetDisplayMode(dd,640,480,16)==DDERR_SURFACEBUSY);
    CHECK(IDirectDraw_RestoreDisplayMode(dd)==DDERR_SURFACEBUSY);
    PALETTEENTRY table[256]={{8,17,26,0}};
    table[7]=(PALETTEENTRY){21,61,120,0};
    table[2]=(PALETTEENTRY){53,44,35,0};
    IDirectDrawPalette *palette=NULL;
    OK(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256,table,&palette,NULL));
    OK(IDirectDrawSurface_SetPalette(front,palette));
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=7;
    OK(IDirectDrawSurface_Blt(back,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));
    PALETTEENTRY next={151,77,28,0};
    OK(IDirectDrawPalette_SetEntries(palette,0,7,1,&next));
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(front,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    CHECK(l.ddpfPixelFormat.dwRGBBitCount==8 && l.lPitch==320 && (l.ddsCaps.dwCaps&DDSCAPS_PRIMARYSURFACE));
    next=(PALETTEENTRY){201,65,132,0};
    OK(IDirectDrawPalette_SetEntries(palette,0,7,1,&next));
    for (int i=0;i<320*200;i++) CHECK(((BYTE *)l.lpSurface)[i]==7);
    OK(IDirectDrawSurface_Unlock(front,NULL));
    fx.dwFillColor=2;
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Flip(front,back,DDFLIP_WAIT));
    OK(IDirectDrawSurface_Lock(back,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    CHECK(*(BYTE *)l.lpSurface==2);
    OK(IDirectDrawSurface_Unlock(back,NULL));
    IDirectDrawSurface_Release(back);
    IDirectDrawSurface_Release(front);
    OK(IDirectDrawPalette_SetEntries(palette,0,7,1,&next));
    CHECK(IDirectDrawPalette_Release(palette)==0);
    puts("PASS virtual indexed primary, palette-only redraw and flip");
    return 1;
}

int test_virtual(HWND win,IDirectDraw *dd) {
    DDSURFACEDESC desktop={.dwSize=sizeof desktop};
    OK(IDirectDraw_GetDisplayMode(dd,&desktop));
    CHECK(IDirectDraw_SetDisplayMode(dd,320,200,8)==DDERR_NOEXCLUSIVEMODE);
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE));
    CHECK(IDirectDraw_SetDisplayMode(dd,0,480,16)==DDERR_INVALIDMODE);
    CHECK(IDirectDraw_SetDisplayMode(dd,640,480,12)==DDERR_INVALIDMODE);
    CHECK(indexed(dd));
    for (int bits=16;bits<=32;bits+=8) {
        OK(IDirectDraw_SetDisplayMode(dd,640,480,bits));
        DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
        d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
        IDirectDrawSurface *front=NULL;
        OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
        OK(IDirectDrawSurface_Lock(front,NULL,&d,DDLOCK_WRITEONLY|DDLOCK_WAIT,NULL));
        CHECK(d.dwWidth==640 && d.dwHeight==480 && d.ddpfPixelFormat.dwRGBBitCount==(DWORD)bits);
        memset(d.lpSurface,0,480*d.lPitch);
        if (bits==16) *(WORD *)d.lpSurface=0x07e0;
        else {
            BYTE *pixel=d.lpSurface;
            pixel[0]=0x12;
            pixel[1]=0x34;
            pixel[2]=0x56;
        }
        OK(IDirectDrawSurface_Unlock(front,NULL));
        IDirectDrawSurface_Release(front);
    }
    OK(IDirectDraw_RestoreDisplayMode(dd));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    DDSURFACEDESC restored={.dwSize=sizeof restored};
    OK(IDirectDraw_GetDisplayMode(dd,&restored));
    CHECK(restored.dwWidth==desktop.dwWidth && restored.dwHeight==desktop.dwHeight &&
          restored.ddpfPixelFormat.dwRGBBitCount==desktop.ddpfPixelFormat.dwRGBBitCount);
    puts("PASS virtual RGB modes and desktop query restoration");
    return 1;
}
