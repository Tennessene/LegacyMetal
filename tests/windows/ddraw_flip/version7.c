#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL version7 %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL version7 %d %s %08lx\n",__LINE__,#e,(unsigned long)hr); return 0; } } while (0)
typedef HRESULT (WINAPI *CreateEx)(GUID *,void **,REFIID,IUnknown *);

static DDSURFACEDESC2 plain(DWORD w,DWORD h) {
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=w,.dwHeight=h};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    return d;
}

struct found { IDirectDrawSurface7 *wanted; int calls,matches; };
static HRESULT WINAPI surfaces(IDirectDrawSurface7 *s,DDSURFACEDESC2 *d,void *context) {
    struct found *f=context;
    f->calls++;
    if (s==f->wanted && d->dwSize==sizeof *d) f->matches++;
    IDirectDrawSurface7_Release(s);
    return DDENUMRET_OK;
}
static HRESULT WINAPI modes(DDSURFACEDESC2 *d,void *context) {
    if (d->dwSize==sizeof *d && d->dwWidth && d->ddpfPixelFormat.dwRGBBitCount) ++*(int *)context;
    return DDENUMRET_OK;
}

static int identities(IDirectDrawSurface7 *s) {
    static const IID *const ids[]={&IID_IDirectDrawSurface,&IID_IDirectDrawSurface2,&IID_IDirectDrawSurface3,
                                   &IID_IDirectDrawSurface4,&IID_IDirectDrawSurface7};
    IUnknown *base=NULL;
    OK(IDirectDrawSurface7_QueryInterface(s,&IID_IUnknown,(void **)&base));
    for (int i=0;i<5;i++) {
        IUnknown *other=NULL,*root=NULL;
        IDirectDrawSurface7 *back=NULL;
        OK(IDirectDrawSurface7_QueryInterface(s,ids[i],(void **)&other));
        OK(IUnknown_QueryInterface(other,&IID_IUnknown,(void **)&root));
        OK(IUnknown_QueryInterface(other,&IID_IDirectDrawSurface7,(void **)&back));
        CHECK(root==base && back==s);
        IUnknown_Release(root);
        IDirectDrawSurface7_Release(back);
        IUnknown_Release(other);
    }
    IUnknown_Release(base);
    CHECK(IDirectDrawSurface7_AddRef(s)==2 && IDirectDrawSurface7_Release(s)==1);
    return 1;
}

static int offscreen7(IDirectDraw7 *dd) {
    IDirectDrawSurface7 *a=NULL,*b=NULL,*copy=NULL,*got=NULL;
    DDSURFACEDESC2 d=plain(16,9),l={.dwSize=sizeof l};
    OK(IDirectDraw7_CreateSurface(dd,&d,&a,NULL));
    OK(IDirectDraw7_CreateSurface(dd,&d,&b,NULL));
    CHECK(identities(a));
    DDSURFACEDESC2 old=d;
    old.dwSize=sizeof(DDSURFACEDESC);
    CHECK(IDirectDraw7_CreateSurface(dd,&old,&got,NULL)==DDERR_INVALIDPARAMS && !got);
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    // Video memory requests succeed and report what was asked for.
    OK(IDirectDraw7_CreateSurface(dd,&d,&got,NULL));
    DDSCAPS2 placed={0};
    OK(IDirectDrawSurface7_GetCaps(got,&placed));
    CHECK(placed.dwCaps==(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY|DDSCAPS_LOCALVIDMEM));
    IDirectDrawSurface7_Release(got);
    got=NULL;
    d.ddsCaps.dwCaps|=DDSCAPS_SYSTEMMEMORY;
    CHECK(IDirectDraw7_CreateSurface(dd,&d,&got,NULL)==DDERR_INVALIDCAPS && !got);

    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x204060};
    OK(IDirectDrawSurface7_Blt(a,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    RECT box={3,2,7,6};
    OK(IDirectDrawSurface7_Lock(a,&box,&l,DDLOCK_WAIT|DDLOCK_NOSYSLOCK|DDLOCK_DISCARDCONTENTS,NULL));
    CHECK(l.dwSize==sizeof l && l.dwWidth==16 && l.dwHeight==9 && l.lPitch==64);
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]=x==y ? 0xff00ff : 0x10*y+x;
    OK(IDirectDrawSurface7_Unlock(a,&box));
    DDCOLORKEY key={0xff00ff,0xff00ff};
    OK(IDirectDrawSurface7_SetColorKey(a,DDCKEY_SRCBLT,&key));
    fx.dwFillColor=0x7f7f7f;
    OK(IDirectDrawSurface7_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_DONOTWAIT,&fx));
    OK(IDirectDrawSurface7_BltFast(b,1,1,a,&box,DDBLTFAST_SRCCOLORKEY|DDBLTFAST_DONOTWAIT));
    OK(IDirectDrawSurface7_Lock(b,NULL,&l,DDLOCK_READONLY|DDLOCK_DONOTWAIT,NULL));
    for (int y=0;y<9;y++) for (int x=0;x<16;x++) {
        int inside=x>=1 && x<5 && y>=1 && y<5 && x!=y;
        CHECK(((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]==(DWORD)(inside ? 0x10*(y-1)+x-1 : 0x7f7f7f));
    }
    OK(IDirectDrawSurface7_Unlock(b,NULL));

    // Version 4 and 7 name each lock by its rectangle.
    RECT left={0,0,4,4},right={8,0,12,4},same=left,wrong={0,0,4,5};
    DDSURFACEDESC2 m={.dwSize=sizeof m};
    OK(IDirectDrawSurface7_Lock(a,&left,&l,DDLOCK_READONLY,NULL));
    OK(IDirectDrawSurface7_Lock(a,&right,&m,DDLOCK_READONLY,NULL));
    CHECK((BYTE *)m.lpSurface==(BYTE *)l.lpSurface+32);
    CHECK(IDirectDrawSurface7_Unlock(a,NULL)==DDERR_INVALIDRECT);
    CHECK(IDirectDrawSurface7_Unlock(a,&wrong)==DDERR_INVALIDRECT);
    OK(IDirectDrawSurface7_Unlock(a,&same));
    CHECK(IDirectDrawSurface7_Lock(a,&right,&m,DDLOCK_READONLY,NULL)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface7_Unlock(a,&right));
    CHECK(IDirectDrawSurface7_Unlock(a,&right)==DDERR_NOTLOCKED);

    // Older interfaces of the same surface see the same pixels.
    IDirectDrawSurface *one=NULL;
    OK(IDirectDrawSurface7_QueryInterface(b,&IID_IDirectDrawSurface,(void **)&one));
    DDSURFACEDESC v1={.dwSize=sizeof v1};
    OK(IDirectDrawSurface_Lock(one,NULL,&v1,DDLOCK_READONLY,NULL));
    CHECK(((DWORD *)v1.lpSurface)[0]==0x7f7f7f);
    CHECK(IDirectDrawSurface7_Lock(b,NULL,&l,0,NULL)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface_Unlock(one,NULL));
    // A different version of the interface is not a valid source here.
    CHECK(IDirectDrawSurface7_Blt(a,NULL,(IDirectDrawSurface7 *)one,NULL,0,NULL)==DDERR_INVALIDOBJECT);
    IDirectDrawSurface_Release(one);

    HDC dc=NULL;
    OK(IDirectDrawSurface7_GetDC(a,&dc));
    OK(IDirectDraw7_GetSurfaceFromDC(dd,dc,&got));
    CHECK(got==a);
    IDirectDrawSurface7_Release(got);
    OK(IDirectDrawSurface7_ReleaseDC(a,dc));
    CHECK(IDirectDraw7_GetSurfaceFromDC(dd,dc,&got)==DDERR_NOTFOUND && !got);

    OK(IDirectDraw7_DuplicateSurface(dd,a,&copy));
    CHECK(IDirectDraw7_DuplicateSurface(dd,(IDirectDrawSurface7 *)dd,&got)==DDERR_INVALIDOBJECT && !got);
    struct found f={copy,0,0};
    OK(IDirectDraw7_EnumSurfaces(dd,DDENUMSURFACES_DOESEXIST|DDENUMSURFACES_ALL,NULL,&f,surfaces));
    CHECK(f.calls>=3 && f.matches==1);
    void *parent=NULL;
    OK(IDirectDrawSurface7_GetDDInterface(a,&parent));
    CHECK(parent==dd);
    IDirectDraw7_Release(dd);
    DDSCAPS2 caps={.dwCaps2=~0u};
    OK(IDirectDrawSurface7_GetCaps(a,&caps));
    CHECK(caps.dwCaps==(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY) && !caps.dwCaps2);
    OK(IDirectDrawSurface7_PageLock(a,0));
    OK(IDirectDrawSurface7_PageUnlock(a,0));
    CHECK(IDirectDrawSurface7_Release(copy)==0 && IDirectDrawSurface7_Release(b)==0 && IDirectDrawSurface7_Release(a)==0);
    return 1;
}

static int offscreen4(IDirectDraw7 *seven) {
    IDirectDraw4 *dd=NULL;
    OK(IDirectDraw7_QueryInterface(seven,&IID_IDirectDraw4,(void **)&dd));
    DDSURFACEDESC2 d=plain(5,3);
    d.dwFlags|=DDSD_BACKBUFFERCOUNT;
    d.dwBackBufferCount=1;
    d.ddsCaps.dwCaps|=DDSCAPS_FLIP|DDSCAPS_COMPLEX;
    IDirectDrawSurface4 *front=NULL,*back=NULL;
    OK(IDirectDraw4_CreateSurface(dd,&d,&front,NULL));
    DDSCAPS2 caps={.dwCaps=DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface4_GetAttachedSurface(front,&caps,&back));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x123456};
    OK(IDirectDrawSurface4_Blt(back,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface4_Flip(front,back,DDFLIP_WAIT));
    DDSURFACEDESC2 l={.dwSize=sizeof l};
    OK(IDirectDrawSurface4_Lock(front,NULL,&l,DDLOCK_READONLY,NULL));
    CHECK(*(DWORD *)l.lpSurface==0x123456);
    OK(IDirectDrawSurface4_Unlock(front,NULL));
    IDirectDrawSurface4_Release(back);
    IDirectDrawSurface4_Release(front);
    DDDEVICEIDENTIFIER id;
    OK(IDirectDraw4_GetDeviceIdentifier(dd,&id,0));
    CHECK(id.szDescription[0]);
    IDirectDraw4_Release(dd);
    return 1;
}

int test_version7(HMODULE dll,HWND win,IDirectDraw *dd) {
    CreateEx create=(CreateEx)(void *)GetProcAddress(dll,"DirectDrawCreateEx");
    CHECK(create);
    void *bad=(void *)dd;
    CHECK(create(NULL,&bad,&IID_IDirectDraw4,NULL)==DDERR_INVALIDPARAMS && !bad);
    IDirectDraw7 *seven=NULL;
    OK(create(NULL,(void **)&seven,&IID_IDirectDraw7,NULL));
    CHECK(IDirectDraw7_TestCooperativeLevel(seven)==DDERR_NOCOOPERATIVELEVELSET);
    OK(IDirectDraw7_SetCooperativeLevel(seven,win,DDSCL_NORMAL|DDSCL_MULTITHREADED));
    OK(IDirectDraw7_TestCooperativeLevel(seven));
    OK(IDirectDraw7_RestoreAllSurfaces(seven));
    DDSURFACEDESC2 mode={.dwSize=sizeof mode};
    OK(IDirectDraw7_GetDisplayMode(seven,&mode));
    CHECK(mode.dwSize==sizeof mode && mode.dwWidth==(DWORD)GetSystemMetrics(SM_CXSCREEN));
    int count=0;
    OK(IDirectDraw7_EnumDisplayModes(seven,0,NULL,&count,modes));
    CHECK(count>0);
    CHECK(offscreen7(seven) && offscreen4(seven));
    CHECK(IDirectDraw7_Release(seven)==0);
    puts("PASS DirectDraw 4 and 7 devices and surface versions 1, 2, 3, 4 and 7");
    return 1;
}

// A 16-bit double-buffered game through version 7, sharing the version 1 device.
int test_fullscreen7(IDirectDraw *one) {
    IDirectDraw7 *dd=NULL;
    OK(IDirectDraw_QueryInterface(one,&IID_IDirectDraw7,(void **)&dd));
    OK(IDirectDraw7_SetDisplayMode(dd,320,240,16,0,0));
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_COMPLEX|DDSCAPS_FLIP;
    IDirectDrawSurface7 *front=NULL,*back=NULL;
    OK(IDirectDraw7_CreateSurface(dd,&d,&front,NULL));
    DDSCAPS2 caps={.dwCaps=DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface7_GetAttachedSurface(front,&caps,&back));
    OK(IDirectDrawSurface7_GetSurfaceDesc(back,&(DDSURFACEDESC2){.dwSize=sizeof(DDSURFACEDESC2)}));
    static const WORD colors[]={0xffe0,0x07e0,0x001f};
    static const DWORD flags[]={DDFLIP_WAIT,DDFLIP_NOVSYNC,DDFLIP_DONOTWAIT};
    for (int i=0;i<3;i++) {
        DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=colors[i]};
        OK(IDirectDrawSurface7_Blt(back,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
        OK(IDirectDrawSurface7_Flip(front,NULL,flags[i]));
    }
    OK(IDirectDraw7_TestCooperativeLevel(dd));
    // Three refreshes between pictures.
    DWORD hz=0;
    LARGE_INTEGER f,start,end;
    OK(IDirectDraw7_GetMonitorFrequency(dd,&hz));
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&start);
    for (int i=0;i<4;i++) OK(IDirectDrawSurface7_Flip(front,NULL,DDFLIP_WAIT|DDFLIP_INTERVAL3));
    QueryPerformanceCounter(&end);
    printf("flip interval 3 refreshes=%.2f\n",(end.QuadPart-start.QuadPart)*(double)hz/f.QuadPart);
    CHECK((end.QuadPart-start.QuadPart)*(double)hz/f.QuadPart>6.9);
    CHECK(IDirectDrawSurface7_Flip(front,NULL,DDFLIP_INTERVAL4+DDFLIP_INTERVAL2)==DDERR_UNSUPPORTED);
    CHECK(IDirectDrawSurface7_DeleteAttachedSurface(front,0,back)==DDERR_CANNOTDETACHSURFACE);
    CHECK(IDirectDrawSurface7_DeleteAttachedSurface(front,0,front)==DDERR_SURFACENOTATTACHED);
    CHECK(IDirectDrawSurface7_AddAttachedSurface(front,back)==DDERR_CANNOTATTACHSURFACE);
    CHECK(IDirectDrawSurface7_SetPriority(front,1)==DDERR_INVALIDOBJECT);
    IDirectDrawSurface7_Release(back);
    IDirectDrawSurface7_Release(front);
    OK(IDirectDraw7_RestoreDisplayMode(dd));
    IDirectDraw7_Release(dd);
    puts("PASS DirectDraw 7 fullscreen flips");
    return 1;
}
