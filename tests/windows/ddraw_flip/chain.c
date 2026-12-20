#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL chain %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL chain %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

static int sample(IDirectDrawSurface *s,RECT *rect,DWORD color) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(s,rect,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) for (int x=0;x<5;x++) {
        DWORD actual=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
        if (actual!=color) printf("chain got %06lx expected %06lx\n",actual,color);
        CHECK(actual==color);
    }
    OK(IDirectDrawSurface_Unlock(s,l.lpSurface));
    return 1;
}

struct attachment { IDirectDrawSurface *expected; int calls,matched; };

static HRESULT WINAPI attached(IDirectDrawSurface *s,DDSURFACEDESC *desc,void *context) {
    struct attachment *a=context;
    a->calls++;
    a->matched=s==a->expected && desc->dwWidth==5 && desc->dwHeight==3 &&
        (desc->ddsCaps.dwCaps & DDSCAPS_FLIP);
    IDirectDrawSurface_Release(s);
    return DDENUMRET_CANCEL;
}

static int chain(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int count,int project) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_BACKBUFFERCOUNT,
                     .dwWidth=5,.dwHeight=3,.dwBackBufferCount=count-1};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY|DDSCAPS_FLIP|DDSCAPS_COMPLEX;
    IDirectDrawSurface *s[3]={NULL},*again=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&s[0],NULL));
    DDSCAPS caps={DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface_GetAttachedSurface(s[0],&caps,&s[1]));
    caps.dwCaps=DDSCAPS_FLIP;
    if (count==3) OK(IDirectDrawSurface_GetAttachedSurface(s[1],&caps,&s[2]));
    caps.dwCaps=DDSCAPS_FRONTBUFFER;
    OK(IDirectDrawSurface_GetAttachedSurface(s[count-1],&caps,&again));
    CHECK(again==s[0]);
    IDirectDrawSurface_Release(again);
    DWORD colors[]={0x123abc,0xd47023,0x41925a};
    for (int i=0;i<count;i++) {
        DDSURFACEDESC desc={.dwSize=sizeof desc};
        OK(IDirectDrawSurface_GetSurfaceDesc(s[i],&desc));
        struct attachment state={s[(i+1)%count],0,0};
        OK(IDirectDrawSurface_EnumAttachedSurfaces(s[i],&state,attached));
        CHECK(state.calls==1 && state.matched);
        DWORD role=i==0?DDSCAPS_FRONTBUFFER:i==1?DDSCAPS_BACKBUFFER:0;
        CHECK(desc.ddsCaps.dwCaps==(d.ddsCaps.dwCaps|role));
        CHECK(desc.dwBackBufferCount==(DWORD)(i?0:count-1));
        DDBLTFX fx={.dwSize=sizeof fx};
        fx.dwFillColor=colors[i];
        OK(IDirectDrawSurface_Blt(s[i],NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    }
    CHECK(IDirectDrawSurface_Flip(s[1],NULL,DDFLIP_WAIT)==DDERR_NOTFLIPPABLE);
    if (project) {
        DDSURFACEDESC l={.dwSize=sizeof l};
        OK(IDirectDrawSurface_Lock(s[1],NULL,&l,DDLOCK_WAIT,NULL));
        CHECK(IDirectDrawSurface_Flip(s[0],NULL,0)==DDERR_SURFACEBUSY);
        OK(IDirectDrawSurface_Unlock(s[1],NULL));
        CHECK(IDirectDrawSurface_Flip(s[0],primary,0)==DDERR_INVALIDPARAMS);
    }
    POINT origin={0};
    CHECK(ClientToScreen(win,&origin));
    RECT dst={8,9,13,12};
    OffsetRect(&dst,origin.x,origin.y);
    for (int step=1;step<=count;step++) {
        OK(IDirectDrawSurface_GetFlipStatus(s[0],DDGFS_CANFLIP));
        OK(IDirectDrawSurface_Flip(s[0],NULL,DDFLIP_WAIT));
        OK(IDirectDrawSurface_GetFlipStatus(s[0],DDGFS_ISFLIPDONE));
        for (int i=0;i<count;i++) CHECK(sample(s[i],NULL,colors[(step+i)%count]));
        OK(IDirectDrawSurface_Blt(primary,&dst,s[0],NULL,DDBLT_WAIT,NULL));
        CHECK(sample(primary,&dst,colors[step%count]));
    }
    OK(IDirectDrawSurface_Flip(s[0],s[count-1],0));
    CHECK(sample(s[0],NULL,colors[count-1]));
    for (int i=1;i<count;i++) CHECK(sample(s[i],NULL,colors[i==count-1?0:i]));
    if (project) {
        HDC dc=NULL;
        OK(IDirectDrawSurface_GetDC(s[0],&dc));
        CHECK(IDirectDrawSurface_Flip(s[0],NULL,0)==DDERR_SURFACEBUSY);
        OK(IDirectDrawSurface_ReleaseDC(s[0],dc));
        OK(IDirectDrawSurface_Flip(s[0],NULL,0));
        OK(IDirectDrawSurface_GetDC(s[count-1],&dc));
        CHECK(GetPixel(dc,0,0)==(count==2?RGB(212,112,35):RGB(65,146,90)));
        OK(IDirectDrawSurface_ReleaseDC(s[count-1],dc));
        IDirectDrawSurface_Release(s[0]);
        OK(IDirectDrawSurface_GetAttachedSurface(s[count-1],&caps,&again));
        CHECK(again==s[0]);
        IDirectDrawSurface_Release(again);
    } else IDirectDrawSurface_Release(s[0]);
    for (int i=count-1;i>0;i--) IDirectDrawSurface_Release(s[i]);
    printf("PASS chain %d buffers, rotation, target and window pixels\n",count);
    return 1;
}
int test_chains(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project) {
    if (project) {
        DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
        d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_FLIP|DDSCAPS_COMPLEX;
        IDirectDrawSurface *front=NULL;
        CHECK(IDirectDraw_CreateSurface(dd,&d,&front,NULL)==DDERR_NOEXCLUSIVEMODE && !front);
    }
    return chain(win,dd,primary,2,project) && chain(win,dd,primary,3,project);
}
