#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL virtual %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL virtual %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

int test_fullscreen7(IDirectDraw *one);

static int same_rect(const RECT *a,const RECT *b) {
    if (EqualRect(a,b)) return 1;
    printf("window %ld,%ld-%ld,%ld became %ld,%ld-%ld,%ld\n",a->left,a->top,a->right,a->bottom,b->left,b->top,b->right,b->bottom);
    return 0;
}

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
    // Tell a lost focus or an outside restore apart from a runtime failure.
    printf("window state wanted minimized=%d iconic=%d active=%d foreground=%d\n",minimized,
           !!IsIconic(win),GetActiveWindow()==win,GetForegroundWindow()==win);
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

// The startup and palette fade sequence of a typical 640x480 256-color game.
static int startup(HWND win,IDirectDraw *dd) {
    CHECK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL|DDSCL_SETFOCUSWINDOW)==DDERR_UNSUPPORTED);
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE|DDSCL_ALLOWREBOOT|DDSCL_ALLOWMODEX));
    OK(IDirectDraw_SetDisplayMode(dd,640,480,8));
    if (IsWindowVisible(win)) CHECK(covers_monitor(win));
    IDirectDrawSurface *front=NULL,*back=NULL,*art=NULL,*gdi=NULL;
    CHECK(IDirectDraw_GetGDISurface(dd,&gdi)==DDERR_NOTFOUND && !gdi);
    CHECK(IDirectDraw_FlipToGDISurface(dd)==DDERR_NOTFOUND);
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_COMPLEX|DDSCAPS_FLIP|DDSCAPS_VIDEOMEMORY;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    DDSCAPS caps={DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface_GetAttachedSurface(front,&caps,&back));
    d=(DDSURFACEDESC){.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=640,.dwHeight=480};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    OK(IDirectDraw_CreateSurface(dd,&d,&art,NULL));
    IDirectDrawSurface_Release(art);
    d=(DDSURFACEDESC){.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=640,.dwHeight=480};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    OK(IDirectDraw_CreateSurface(dd,&d,&art,NULL));
    OK(IDirectDrawSurface_Lock(art,NULL,&d,DDLOCK_WAIT|DDLOCK_NOSYSLOCK,NULL));
    for (int y=0;y<480;y++) for (int x=0;x<640;x++) ((BYTE *)d.lpSurface)[y*d.lPitch+x]=(BYTE)(x/4+y/4+1);
    OK(IDirectDrawSurface_Unlock(art,NULL));
    PALETTEENTRY table[256]={{0}};
    IDirectDrawPalette *palette=NULL;
    OK(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256,table,&palette,NULL));
    OK(IDirectDrawSurface_SetPalette(front,palette));
    OK(IDirectDrawSurface_BltFast(back,0,0,art,NULL,DDBLTFAST_WAIT));
    // The game sizes its window to the mode. The next picture must cover the monitor again.
    if (IsWindowVisible(win)) CHECK(SetWindowPos(win,HWND_TOP,0,0,640,480,SWP_SHOWWINDOW));
    OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));
    if (IsWindowVisible(win)) CHECK(covers_monitor(win));
    // The original front storage now sits behind the visible one.
    OK(IDirectDraw_GetGDISurface(dd,&gdi));
    CHECK(gdi==back);
    IDirectDrawSurface_Release(gdi);
    for (int step=1;step<=4;step++) {
        for (int i=0;i<256;i++) table[i]=(PALETTEENTRY){(BYTE)(step*40+1),(BYTE)(i*step/4),(BYTE)(255-i),0};
        OK(IDirectDraw_WaitForVerticalBlank(dd,DDWAITVB_BLOCKBEGIN,NULL));
        OK(IDirectDrawPalette_SetEntries(palette,0,0,256,table));
    }
    RECT clip;
    CHECK(GetClipCursor(&clip));
    if (IsWindowVisible(win)) {
        // Pointer positions must stay inside the 640x480 mode on a larger desktop.
        POINT origin={0},before,at;
        CHECK(GetForegroundWindow()==win && ClientToScreen(win,&origin) && GetCursorPos(&before));
        RECT mode={origin.x,origin.y,origin.x+640,origin.y+480};
        CHECK(EqualRect(&clip,&mode));
        SetCursorPos(origin.x+900,origin.y+700);
        CHECK(GetCursorPos(&at) && at.x==origin.x+639 && at.y==origin.y+479);
        // A smaller region set by the game survives the next frame.
        RECT small={origin.x+10,origin.y+20,origin.x+110,origin.y+90};
        CHECK(ClipCursor(&small));
        OK(IDirectDrawPalette_SetEntries(palette,0,0,256,table));
        CHECK(GetClipCursor(&clip) && EqualRect(&clip,&small));
        CHECK(ClipCursor(NULL));
        SetCursorPos(before.x,before.y);
        puts("PASS pointer confined to the logical mode");
    } else {
        OK(IDirectDrawPalette_SetEntries(palette,0,0,256,table));
        CHECK(clip.right-clip.left==GetSystemMetrics(SM_CXVIRTUALSCREEN));
    }
    // Move one sprite on the visible surface.
    RECT box={100,60,132,92},sprite={0,0,32,32};
    OK(IDirectDrawSurface_Blt(front,&box,art,&sprite,DDBLT_ASYNC,NULL));
    OK(IDirectDrawSurface_Lock(front,&box,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    CHECK(((BYTE *)d.lpSurface)[5*d.lPitch+9]==9/4+5/4+1);
    OK(IDirectDrawSurface_Unlock(front,NULL));
    OK(IDirectDraw_FlipToGDISurface(dd));
    OK(IDirectDraw_GetGDISurface(dd,&gdi));
    CHECK(gdi==front);
    IDirectDrawSurface_Release(gdi);
    OK(IDirectDrawSurface_Lock(back,&box,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    CHECK(*(BYTE *)d.lpSurface==1);
    OK(IDirectDrawSurface_Unlock(back,NULL));

    DWORD hz=0,line=0,blanks=0,lines=0;
    BOOL blank;
    LARGE_INTEGER frequency,start,end;
    IDirectDraw2 *two=NULL;
    OK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two));
    OK(IDirectDraw2_GetMonitorFrequency(two,&hz));
    IDirectDraw2_Release(two);
    OK(IDirectDraw_WaitForVerticalBlank(dd,DDWAITVB_BLOCKBEGIN,NULL));
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    for (int i=0;i<20;i++) OK(IDirectDraw_WaitForVerticalBlank(dd,i%2?DDWAITVB_BLOCKBEGIN:DDWAITVB_BLOCKEND,NULL));
    QueryPerformanceCounter(&end);
    double periods=(end.QuadPart-start.QuadPart)*(double)hz/frequency.QuadPart;
    printf("vertical blank pairs=10 periods=%.2f hz=%lu\n",periods,hz);
    CHECK(periods>9.5 && periods<20);
    OK(IDirectDraw_WaitForVerticalBlank(dd,DDWAITVB_BLOCKEND,NULL));
    for (int i=0;i<60;i++) {
        OK(IDirectDraw_GetVerticalBlankStatus(dd,&blank));
        blanks+=!!blank;
        HRESULT hr=IDirectDraw_GetScanLine(dd,&line);
        CHECK(hr==DD_OK ? line<480 : hr==DDERR_VERTICALBLANKINPROGRESS && line>=480 && line<530);
        lines+=hr==DD_OK;
        Sleep(1);
    }
    printf("scan samples visible=%lu blank=%lu\n",lines,blanks);
    CHECK(lines>30 && blanks<30);
    CHECK(IDirectDraw_WaitForVerticalBlank(dd,DDWAITVB_BLOCKBEGINEVENT,NULL)==DDERR_UNSUPPORTED);
    CHECK(IDirectDraw_WaitForVerticalBlank(dd,0,NULL)==DDERR_INVALIDPARAMS);
    IDirectDrawSurface_Release(art);
    IDirectDrawSurface_Release(back);
    IDirectDrawSurface_Release(front);
    CHECK(IDirectDrawPalette_Release(palette)==0);
    puts("PASS game startup, palette fade, vertical blank and GDI surface");
    return 1;
}

// A game that switches resolution while it still holds its primary, such as between a
// menu and play. The old primary is lost, keeps its size and only returns in its own mode.
static int mode_change(HWND win,IDirectDraw *dd) {
    OK(IDirectDraw_SetDisplayMode(dd,400,300,16));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_COMPLEX|DDSCAPS_FLIP;
    IDirectDrawSurface *front=NULL,*back=NULL,*other=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    DDSCAPS caps={DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface_GetAttachedSurface(front,&caps,&back));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0xf81f};
    OK(IDirectDrawSurface_Blt(back,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT));

    // A locked buffer blocks the change. Asking for the current mode loses nothing.
    DDSURFACEDESC l={.dwSize=sizeof l},now={.dwSize=sizeof now};
    OK(IDirectDrawSurface_Lock(back,NULL,&l,DDLOCK_WAIT,NULL));
    CHECK(IDirectDraw_SetDisplayMode(dd,512,384,32)==DDERR_SURFACEBUSY);
    CHECK(IDirectDraw_RestoreDisplayMode(dd)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface_Unlock(back,NULL));
    OK(IDirectDraw_SetDisplayMode(dd,400,300,16));
    OK(IDirectDrawSurface_IsLost(front));

    OK(IDirectDraw_SetDisplayMode(dd,512,384,32));
    OK(IDirectDraw_GetDisplayMode(dd,&now));
    CHECK(now.dwWidth==512 && now.dwHeight==384 && now.ddpfPixelFormat.dwRGBBitCount==32);
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_IsLost(back)==DDERR_SURFACELOST);
    OK(IDirectDrawSurface_GetSurfaceDesc(front,&now));
    CHECK(now.dwWidth==400 && now.dwHeight==300);
    CHECK(IDirectDrawSurface_Flip(front,NULL,DDFLIP_WAIT)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Lock(front,NULL,&l,DDLOCK_WAIT,NULL)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Blt(back,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(back)==DDERR_IMPLICITLYCREATED);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_WRONGMODE);
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);

    // Returning to the original mode makes the same surfaces usable again.
    OK(IDirectDraw_SetDisplayMode(dd,400,300,16));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    OK(IDirectDrawSurface_Restore(front));
    OK(IDirectDrawSurface_IsLost(back));

    // The usual path: change the mode, release the old primary and create a new one.
    OK(IDirectDraw_SetDisplayMode(dd,512,384,32));
    IDirectDrawSurface_Release(back);
    IDirectDrawSurface_Release(front);
    d=(DDSURFACEDESC){.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    CHECK(IDirectDraw_CreateSurface(dd,&d,&other,NULL)==DDERR_PRIMARYSURFACEALREADYEXISTS && !other);
    fx.dwFillColor=0x345678;
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    if (IsWindowVisible(win)) {
        CHECK(covers_monitor(win));
        // The pointer limit must grow with the mode.
        POINT origin={0};
        RECT clip;
        CHECK(GetForegroundWindow()==win && ClientToScreen(win,&origin) && GetClipCursor(&clip));
        CHECK(clip.right-clip.left==512 && clip.bottom-clip.top==384 && clip.left==origin.x && clip.top==origin.y);
    }
    OK(IDirectDraw_RestoreDisplayMode(dd));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_WRONGMODE);
    CHECK(IDirectDrawSurface_Release(front)==0);

    // Some programs create a desktop primary before they choose a mode.
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    OK(IDirectDraw_SetDisplayMode(dd,400,300,16));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_WRONGMODE);
    OK(IDirectDraw_RestoreDisplayMode(dd));
    OK(IDirectDrawSurface_Restore(front));
    OK(IDirectDrawSurface_IsLost(front));
    CHECK(IDirectDrawSurface_Release(front)==0);
    puts("PASS mode changes with an existing primary");
    return 1;
}

// Writes through several locks on the visible surface reach the display once, together.
static int locked_parts(IDirectDraw *dd) {
    OK(IDirectDraw_SetDisplayMode(dd,384,288,32));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS},a={.dwSize=sizeof a},b=a,c=a;
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    IDirectDrawSurface *front=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x315273};
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    RECT one={0,0,8,8},two={100,50,108,58},read={200,0,208,8};
    OK(IDirectDrawSurface_Lock(front,&one,&a,DDLOCK_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(front,&two,&b,DDLOCK_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(front,&read,&c,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
        ((DWORD *)((BYTE *)a.lpSurface+y*a.lPitch))[x]=0x7391b5;
        ((DWORD *)((BYTE *)b.lpSurface+y*b.lPitch))[x]=0xb59173;
    }
    OK(IDirectDrawSurface_Unlock(front,a.lpSurface));
    OK(IDirectDrawSurface_Unlock(front,b.lpSurface));
    CHECK(*(DWORD *)c.lpSurface==0x315273);
    CHECK(IDirectDraw_SetDisplayMode(dd,400,300,16)==DDERR_SURFACEBUSY);
    puts("last lock released");
    OK(IDirectDrawSurface_Unlock(front,c.lpSurface));
    CHECK(IDirectDrawSurface_Release(front)==0);
    puts("PASS several primary locks shown together");
    return 1;
}

// Leave and enter exclusive mode while a primary exists, as programs with a window toggle do.
static int cooperation_change(HWND win,IDirectDraw *dd) {
    RECT start,now;
    OK(IDirectDraw_RestoreDisplayMode(dd));
    CHECK(GetWindowRect(win,&start));
    OK(IDirectDraw_SetDisplayMode(dd,448,336,16));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS},l={.dwSize=sizeof l};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    IDirectDrawSurface *front=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0xffe0};
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Lock(front,NULL,&l,DDLOCK_READONLY,NULL));
    CHECK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface_Unlock(front,NULL));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(GetWindowRect(win,&now) && same_rect(&start,&now));
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_WRONGMODE);
    CHECK(IDirectDrawSurface_Release(front)==0);
    // A desktop primary stays usable, because the desktop did not change.
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE));
    OK(IDirectDrawSurface_IsLost(front));
    CHECK(IDirectDrawSurface_Release(front)==0);
    puts("PASS cooperation changes with an existing primary");
    return 1;
}

// A program can start maximized. Its picture covers the monitor and the window comes
// back maximized, with the same place to return to.
static int maximized(HWND win,IDirectDraw *dd) {
    OK(IDirectDraw_RestoreDisplayMode(dd));
    WINDOWPLACEMENT before={.length=sizeof before},after=before;
    RECT large,now;
    ShowWindow(win,SW_MAXIMIZE);
    CHECK(wait_state(win,0) && IsZoomed(win));
    CHECK(GetWindowPlacement(win,&before) && GetWindowRect(win,&large));
    OK(IDirectDraw_SetDisplayMode(dd,448,336,32));
    CHECK(covers_monitor(win));
    OK(IDirectDraw_RestoreDisplayMode(dd));
    CHECK(IsZoomed(win) && GetWindowRect(win,&now) && same_rect(&large,&now));
    CHECK(GetWindowPlacement(win,&after) && same_rect(&before.rcNormalPosition,&after.rcNormalPosition));
    ShowWindow(win,SW_RESTORE);
    CHECK(wait_state(win,0) && !IsZoomed(win));
    puts("PASS maximized window");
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
    CHECK(test_fullscreen7(dd));
    CHECK(startup(win,dd));
    CHECK(mode_change(win,dd));
    CHECK(locked_parts(dd));
    CHECK(cooperation_change(win,dd));
    if (IsWindowVisible(win)) CHECK(maximized(win,dd));
    CHECK(indexed(win,dd));
    IDirectDraw2 *two=NULL;
    OK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two));
    DWORD hz=0;
    OK(IDirectDraw2_GetMonitorFrequency(two,&hz));
    OK(IDirectDraw2_SetDisplayMode(two,640,480,16,0,0));
    OK(IDirectDraw2_SetDisplayMode(two,640,480,16,hz,0));
    CHECK(IDirectDraw2_SetDisplayMode(two,640,480,16,hz+1,0)==DDERR_INVALIDMODE);
    CHECK(IDirectDraw2_SetDisplayMode(two,320,200,8,0,2)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDraw2_SetDisplayMode(two,320,200,8,0,DDSDM_STANDARDVGAMODE)==DD_OK);
    OK(IDirectDraw2_SetDisplayMode(two,640,480,16,hz,0));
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
    CHECK(GetWindowRect(win,&after) && same_rect(&before,&after));
    CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    if (style & WS_VISIBLE) {
        CHECK(minimized_start(win,dd));
        // In a high-resolution prefix Wine can reopen a minimized window one pixel away
        // before the runtime records its place. Everything else must match exactly.
        CHECK(GetWindowRect(win,&after));
        if (!same_rect(&before,&after)) {
            CHECK(GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0));
            CHECK(abs(after.left-before.left)<=1 && abs(after.top-before.top)<=1 &&
                  abs(after.right-before.right)<=1 && abs(after.bottom-before.bottom)<=1);
            puts("NOTE one pixel shift after minimizing");
            before=after;
        }
        CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    }
    OK(IDirectDraw_SetDisplayMode(dd,640,480,16));
    if (style & WS_VISIBLE) CHECK(covers_monitor(win));
    OK(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(GetWindowRect(win,&after) && same_rect(&before,&after));
    CHECK(GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex);
    RECT clip;
    CHECK(GetClipCursor(&clip) && clip.right-clip.left==GetSystemMetrics(SM_CXVIRTUALSCREEN));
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
    CHECK(!IsWindowVisible(win) && GetWindowRect(win,&after) && same_rect(&before,&after));
    ShowWindow(win,SW_SHOW);
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x215783};
    OK(IDirectDrawSurface_Blt(front,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    CHECK(covers_monitor(win));
    CHECK(IDirectDrawSurface_Release(front)==0);
    return 1;
}
