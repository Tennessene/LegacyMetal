#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
// The brightness curve of the display. Where another DirectDraw answers differently is only listed.
static int project;
#define CHECK(e) do { if (!(e)) { printf("%s gamma %d %s\n",project ? "FAIL" : "differs",__LINE__,#e); if (project) return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL gamma %d %s %08lx\n",__LINE__,#e,(unsigned long)hr); return 0; } } while (0)

static int fill(IDirectDrawSurface *s,DWORD color) {
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=color};
    OK(IDirectDrawSurface_Blt(s,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    return 1;
}
int test_gamma(HWND win,IDirectDraw *dd,int own) {
    project=own;
    DDCAPS caps={.dwSize=sizeof caps};
    OK(IDirectDraw_GetCaps(dd,&caps,NULL));
    CHECK(caps.dwCaps2&DDCAPS2_PRIMARYGAMMA);
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_EXCLUSIVE|DDSCL_FULLSCREEN));
    static const DWORD masks[2][3]={{0xff0000,0xff00,0xff},{0xf800,0x7e0,0x1f}};
    for (int deep=0;deep<2;deep++) {
        HRESULT mode=IDirectDraw_SetDisplayMode(dd,640,own ? 400 : 480,deep ? 16 : 32);
        if (!own && FAILED(mode)) { // Some runners cannot change the mode on every Mac.
            printf("references: no mode for the brightness curve %08lx\n",(unsigned long)mode);
            IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL);
            return 1;
        }
        OK(mode);
        DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
        d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_FLIP|DDSCAPS_COMPLEX;
        IDirectDrawSurface *front, *back;
        OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
        DDSCAPS c={DDSCAPS_BACKBUFFER};
        OK(IDirectDrawSurface_GetAttachedSurface(front,&c,&back));
        const DWORD color=deep ? 0x2|0x8<<5|0x4<<11 : 0x204060;
        CHECK(fill(back,color));
        OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));
        IDirectDrawGammaControl *g=NULL;
        OK(IDirectDrawSurface_QueryInterface(front,&IID_IDirectDrawGammaControl,(void **)&g));
        IUnknown *a, *b;
        OK(IDirectDrawGammaControl_QueryInterface(g,&IID_IUnknown,(void **)&a));
        OK(IDirectDrawSurface_QueryInterface(front,&IID_IUnknown,(void **)&b));
        CHECK(a==b);
        IUnknown_Release(a);
        IUnknown_Release(b);
        static DDGAMMARAMP plain, bent, got;
        CHECK(IDirectDrawGammaControl_GetGammaRamp(g,0,NULL)==DDERR_INVALIDPARAMS);
        CHECK(IDirectDrawGammaControl_SetGammaRamp(g,0,NULL)==DDERR_INVALIDPARAMS);
        OK(IDirectDrawGammaControl_GetGammaRamp(g,0,&plain));
        for (int i=0;i<256;i++) CHECK(plain.red[i]==i*257 && plain.green[i]==i*257 && plain.blue[i]==i*257);
        // Red upside down, green twice as bright, blue as it is
        for (int i=0;i<256;i++) {
            bent.red[i]=(WORD)((255-i)*257);
            bent.green[i]=(WORD)(i<128 ? i*514 : 65535);
            bent.blue[i]=(WORD)(i*257);
        }
        OK(IDirectDrawGammaControl_SetGammaRamp(g,0,&bent)); // Shows on the standing picture
        OK(IDirectDrawGammaControl_GetGammaRamp(g,0,&got));
        CHECK(!memcmp(&got,&bent,sizeof bent));
        CHECK(fill(back,color));
        OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));
        // The program still reads what it drew.
        DDSURFACEDESC l={.dwSize=sizeof l};
        OK(IDirectDrawSurface_Lock(front,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
        const DWORD read=deep ? *(WORD *)l.lpSurface : *(DWORD *)l.lpSurface&0xffffff;
        OK(IDirectDrawSurface_Unlock(front,NULL));
        CHECK(read==color && l.ddpfPixelFormat.dwRBitMask==masks[deep][0]);
        OK(IDirectDrawGammaControl_SetGammaRamp(g,0,&plain));
        CHECK(fill(back,color));
        OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));
        IDirectDrawGammaControl_Release(g);
        IDirectDrawSurface_Release(back);
        IDirectDrawSurface_Release(front);
    }
    OK(IDirectDraw_RestoreDisplayMode(dd));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    // macOS moves the window for a while. The next test goes to fullscreen again at once.
    for (DWORD start=GetTickCount();IsWindowVisible(win) && GetTickCount()-start<750;Sleep(5)) {
        MSG m;
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    }
    puts("PASS brightness curve in 32 and 16 bits");
    return 1;
}
