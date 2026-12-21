#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL virtual %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL virtual %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

int test_process_activation(HWND,IDirectDrawSurface *,IDirectDrawSurface *);

static int focus_cycle(HWND win,IDirectDrawSurface *front,IDirectDrawSurface *back) {
    HWND other=CreateWindowA("STATIC","",WS_POPUP,20,30,40,30,NULL,NULL,NULL,NULL);
    CHECK(other);
    SetActiveWindow(win);
    CHECK(GetActiveWindow()==win);
    OK(IDirectDrawSurface_IsLost(front));
    ShowWindow(other,SW_SHOWNOACTIVATE);
    SetActiveWindow(other);
    CHECK(GetActiveWindow()==other);
    CHECK(IDirectDrawSurface_IsLost(back)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_NOEXCLUSIVEMODE);
    DDSURFACEDESC lock={.dwSize=sizeof lock};
    CHECK(IDirectDrawSurface_Lock(back,NULL,&lock,DDLOCK_WAIT,NULL)==DDERR_SURFACELOST);
    DDBLTFX fill={.dwSize=sizeof fill,.dwFillColor=7};
    CHECK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_COLORFILL,&fill)==DDERR_SURFACELOST);
    HDC dc=NULL;
    CHECK(IDirectDrawSurface_GetDC(front,&dc)==DDERR_SURFACELOST && !dc);
    SetActiveWindow(win);
    CHECK(GetActiveWindow()==win && DestroyWindow(other));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(back)==DDERR_IMPLICITLYCREATED);
    OK(IDirectDrawSurface_Restore(front));
    OK(IDirectDrawSurface_IsLost(back));
    OK(IDirectDrawSurface_IsLost(front));
    OK(IDirectDrawSurface_Restore(front));
    puts("PASS focus loss, blocked writes and restored indexed chain");
    return 1;
}

static int covers_monitor(HWND win) {
    MONITORINFO info={.cbSize=sizeof info};
    CHECK(GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&info));
    RECT client;
    POINT origin={0};
    CHECK(GetClientRect(win,&client) && ClientToScreen(win,&origin));
    OffsetRect(&client,origin.x,origin.y);
    printf("fullscreen client %ldx%ld at %ld,%ld\n",client.right-client.left,
           client.bottom-client.top,client.left,client.top);
    CHECK(EqualRect(&client,&info.rcMonitor));
    CHECK(!(GetWindowLongW(win,GWL_STYLE)&WS_OVERLAPPEDWINDOW));
    return 1;
}

static int wait_state(HWND win,int minimized) {
    DWORD start=GetTickCount();
    do {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // Pump messages through both system animations before testing the
        // settled state. A Win32 style change can precede the macOS transition.
        if (GetTickCount()-start>=750 && !!IsIconic(win)==minimized &&
            (minimized || GetActiveWindow()==win)) return 1;
        Sleep(5);
    } while (GetTickCount()-start<5000);
    return 0;
}

static int minimize_chain(HWND win,IDirectDrawSurface *front,IDirectDrawSurface *back) {
    ShowWindow(win,SW_SHOWMINIMIZED);
    CHECK(IsIconic(win));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_IsLost(back)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_NOEXCLUSIVEMODE);
    CHECK(wait_state(win,1));
    ShowWindow(win,SW_RESTORE);
    CHECK(wait_state(win,0));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    OK(IDirectDrawSurface_Restore(front));
    OK(IDirectDrawSurface_IsLost(back));
    CHECK(covers_monitor(win));
    puts("PASS minimized indexed chain and retained front");
    return 1;
}

static int minimized_start(HWND win,IDirectDraw *dd) {
    CHECK(wait_state(win,0));
    ShowWindow(win,SW_SHOWMINIMIZED);
    CHECK(IsIconic(win));
    OK(IDirectDraw_SetDisplayMode(dd,320,200,32));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    IDirectDrawSurface *front=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    CHECK(IsIconic(win) && IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_NOEXCLUSIVEMODE);
    CHECK(wait_state(win,1));
    ShowWindow(win,SW_RESTORE);
    CHECK(wait_state(win,0));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    OK(IDirectDrawSurface_Restore(front));
    // Intentionally do not pump messages between Restore and the first Blt.
    CHECK(covers_monitor(win));
    OK(IDirectDrawSurface_Lock(front,NULL,&d,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    CHECK(d.dwWidth==320 && d.dwHeight==200 && d.lPitch==1280);
    for (int i=0;i<320*200;i++) CHECK(((DWORD *)d.lpSurface)[i]==0);
    OK(IDirectDrawSurface_Unlock(front,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x2478ac};
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    CHECK(IDirectDrawSurface_Release(front)==0);
    OK(IDirectDraw_RestoreDisplayMode(dd));
    puts("PASS minimized startup, deferred fullscreen and immediate RGB fill");
    return 1;
}

static int indexed(HWND win,IDirectDraw *dd) {
    OK(IDirectDraw_SetDisplayMode(dd,320,200,8));
    if (IsWindowVisible(win)) CHECK(covers_monitor(win));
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
    if (IsWindowVisible(win)) {
        CHECK(focus_cycle(win,front,back));
        CHECK(test_process_activation(win,front,back));
        CHECK(minimize_chain(win,front,back));
    }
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
    RECT before,after;
    CHECK(GetWindowRect(win,&before));
    LONG style=GetWindowLongW(win,GWL_STYLE),ex=GetWindowLongW(win,GWL_EXSTYLE);
    DDSURFACEDESC desktop={.dwSize=sizeof desktop};
    OK(IDirectDraw_GetDisplayMode(dd,&desktop));
    CHECK(IDirectDraw_SetDisplayMode(dd,320,200,8)==DDERR_NOEXCLUSIVEMODE);
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE));
    CHECK(IDirectDraw_SetDisplayMode(dd,0,480,16)==DDERR_INVALIDMODE);
    CHECK(IDirectDraw_SetDisplayMode(dd,640,480,12)==DDERR_INVALIDMODE);
    CHECK(indexed(win,dd));
    IDirectDraw2 *two=NULL;
    OK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two));
    DWORD hz=0;
    OK(IDirectDraw2_GetMonitorFrequency(two,&hz));
    OK(IDirectDraw2_SetDisplayMode(two,640,480,16,0,0));
    OK(IDirectDraw2_SetDisplayMode(two,640,480,16,hz,0));
    CHECK(IDirectDraw2_SetDisplayMode(two,640,480,16,hz+1,0)==DDERR_INVALIDMODE);
    CHECK(IDirectDraw2_SetDisplayMode(two,320,200,8,0,2)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDraw2_SetDisplayMode(two,320,200,8,0,DDSDM_STANDARDVGAMODE)==DDERR_UNSUPPORTED);
    DDSURFACEDESC shared={.dwSize=sizeof shared};
    OK(IDirectDraw_GetDisplayMode(dd,&shared));
    CHECK(shared.dwWidth==640 && shared.dwHeight==480 && shared.dwRefreshRate==hz &&
          shared.ddpfPixelFormat.dwRGBBitCount==16);
    IDirectDraw2_Release(two);
    puts("PASS DirectDraw 2 shared logical mode, refresh and flags");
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
    CHECK(GetWindowRect(win,&after) && EqualRect(&before,&after));
    CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    if (style & WS_VISIBLE) {
        CHECK(minimized_start(win,dd));
        CHECK(GetWindowRect(win,&after) && EqualRect(&before,&after));
        CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    }
    OK(IDirectDraw_SetDisplayMode(dd,640,480,16));
    if (style & WS_VISIBLE) CHECK(covers_monitor(win));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(GetWindowRect(win,&after) && EqualRect(&before,&after));
    CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    if (style & WS_VISIBLE) puts("PASS exclusive fullscreen flips and window restoration");
    else puts("PASS hidden mode leaves window unchanged");
    DDSURFACEDESC restored={.dwSize=sizeof restored};
    OK(IDirectDraw_GetDisplayMode(dd,&restored));
    CHECK(restored.dwWidth==desktop.dwWidth && restored.dwHeight==desktop.dwHeight &&
          restored.ddpfPixelFormat.dwRGBBitCount==desktop.ddpfPixelFormat.dwRGBBitCount);
    puts("PASS virtual RGB modes and desktop query restoration");
    return 1;
}

// Leave exclusive mode active so device release has to restore the window.
int test_delayed_show(HWND win,IDirectDraw *dd) {
    RECT before,after;
    CHECK(GetWindowRect(win,&before));
    ShowWindow(win,SW_HIDE);
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE));
    OK(IDirectDraw_SetDisplayMode(dd,320,200,32));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    IDirectDrawSurface *front=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    CHECK(!IsWindowVisible(win) && GetWindowRect(win,&after) && EqualRect(&before,&after));
    ShowWindow(win,SW_SHOW);
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x215783};
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    CHECK(covers_monitor(win));
    CHECK(IDirectDrawSurface_Release(front)==0);
    return 1;
}
