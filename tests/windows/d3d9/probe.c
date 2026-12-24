#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <d3dcommon.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Usage: probe.exe --offscreen | --visible | --pace. Adding --control runs the checks that
// any Direct3D 9 should pass, for a comparison with Wine's own.
static int project=1, hidden, presents;
static HMODULE dll;
static IDirect3D9 *(WINAPI *create9)(UINT);

#define CHECK(e) do { if (!(e)) { printf("FAIL line %d %s\n",__LINE__,#e); return 0; } } while (0)
#define HR(e) do { HRESULT hr_=(e); if (FAILED(hr_)) { printf("FAIL line %d %s = %08lx\n",__LINE__,#e,(DWORD)hr_); return 0; } } while (0)
#define AREA(l,t,r,b) ((RECT){l,t,r,b})
// Wine accepts some calls that the documentation forbids. The comparison only notes them.
#define REFUSED(e) do { if ((e)!=D3DERR_INVALIDCALL) { printf("%s line %d accepted %s\n",project ? "FAIL" : "differs",__LINE__,#e); \
                                                      if (project) return 0; } } while (0)

static void pump(DWORD ms) {
    DWORD start=GetTickCount();
    MSG msg;
    do {
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (ms) Sleep(5);
    } while (GetTickCount()-start<ms);
}
static HWND window(const char *title,int x,int width,int height) {
    RECT r={0,0,width,height};
    AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
    HWND w=CreateWindowA("LegacyMetal9",title,WS_OVERLAPPEDWINDOW,x,80,r.right-r.left,r.bottom-r.top,NULL,NULL,NULL,NULL);
    if (w && !hidden) {
        ShowWindow(w,SW_SHOW);
        SetWindowPos(w,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE); // Hidden pictures get no timestamp
        SetForegroundWindow(w);
        pump(200);
    }
    return w;
}
static ULONG refs(void *object) {
    IUnknown_AddRef((IUnknown *)object);
    return IUnknown_Release((IUnknown *)object);
}
static D3DPRESENT_PARAMETERS windowed(UINT width,UINT height) {
    D3DPRESENT_PARAMETERS p={0};
    p.BackBufferWidth=width;
    p.BackBufferHeight=height;
    p.BackBufferFormat=D3DFMT_X8R8G8B8;
    p.SwapEffect=D3DSWAPEFFECT_DISCARD;
    p.Windowed=TRUE;
    p.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
    return p;
}

// The picture that a surface should have, kept in step by the tests.
enum { MOST=640*480 };
typedef struct { int width, height; DWORD pixels[MOST]; } Picture;
static Picture want;
static void paint(Picture *p,RECT r,DWORD color) {
    RECT all={0,0,p->width,p->height};
    if (!IntersectRect(&r,&r,&all)) return;
    for (LONG y=r.top;y<r.bottom;y++) for (LONG x=r.left;x<r.right;x++) p->pixels[y*p->width+x]=color;
}
static void blank(Picture *p,int width,int height,DWORD color) {
    RECT all={0,0,width,height};
    p->width=width;
    p->height=height;
    paint(p,all,color);
}
static DWORD spread(DWORD value,DWORD max) { return (value*255+max/2)/max; }
static DWORD unpack(const BYTE *row,int x,D3DFORMAT format) {
    DWORD c=format==D3DFMT_R5G6B5 || format==D3DFMT_X1R5G5B5 || format==D3DFMT_A1R5G5B5 ? ((const WORD *)row)[x] : ((const DWORD *)row)[x];
    switch (format) {
        case D3DFMT_X8R8G8B8: return c|0xff000000;
        case D3DFMT_R5G6B5: return 0xff000000|spread(c>>11,31)<<16|spread(c>>5&63,63)<<8|spread(c&31,31);
        case D3DFMT_X1R5G5B5: c|=0x8000; // Falls through
        case D3DFMT_A1R5G5B5: return (c>>15)*0xff000000|spread(c>>10&31,31)<<16|spread(c>>5&31,31)<<8|spread(c&31,31);
        default: return c;
    }
}
// Largest difference that storing eight bits in a smaller channel can cause.
static int close_to(DWORD a,DWORD b,D3DFORMAT format) {
    const int exact=format==D3DFMT_X8R8G8B8 || format==D3DFMT_A8R8G8B8;
    if (exact && project) return a==b;
    if (exact) { // Wine converts some textures itself, with other rounding
        for (int i=0;i<32;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>2) return 0;
        return 1;
    }
    for (int i=0;i<24;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>(project ? 5 : 9)) return 0;
    return a>>24==b>>24;
}
// Read a surface back and compare every pixel with the wanted picture.
static int matches(IDirect3DDevice9 *device,IDirect3DSurface9 *surface,int line) {
    D3DSURFACE_DESC d;
    IDirect3DSurface9 *copy=surface;
    D3DLOCKED_RECT l;
    HR(IDirect3DSurface9_GetDesc(surface,&d));
    if (d.Usage & D3DUSAGE_RENDERTARGET) {
        HR(IDirect3DDevice9_CreateOffscreenPlainSurface(device,d.Width,d.Height,d.Format,D3DPOOL_SYSTEMMEM,&copy,NULL));
        HR(IDirect3DDevice9_GetRenderTargetData(device,surface,copy));
    }
    CHECK((int)d.Width==want.width && (int)d.Height==want.height);
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    int bad=0;
    for (int y=0;y<want.height;y++) for (int x=0;x<want.width;x++) {
        DWORD got=unpack((const BYTE *)l.pBits+y*l.Pitch,x,d.Format), expected=want.pixels[y*want.width+x];
        if (d.Format==D3DFMT_X8R8G8B8 || d.Format==D3DFMT_R5G6B5 || d.Format==D3DFMT_X1R5G5B5) expected|=0xff000000;
        if (d.Format==D3DFMT_A1R5G5B5) expected=(expected&0xffffff)|(expected>>24>=128 ? 0xff000000 : 0);
        if (!close_to(got,expected,d.Format) && !bad++) printf("FAIL line %d pixel %d,%d is %08lx not %08lx\n",line,x,y,got,expected);
    }
    HR(IDirect3DSurface9_UnlockRect(copy));
    if (copy!=surface) CHECK(IDirect3DSurface9_Release(copy)==0);
    if (bad) printf("%d of %d pixels differ\n",bad,want.width*want.height);
    return !bad;
}
#define MATCH(d,s) do { if (!matches(d,s,__LINE__)) return 0; } while (0)

static int exports(void) {
    static const char *const names[]={"Direct3DCreate9","Direct3DCreate9Ex","D3DPERF_BeginEvent","D3DPERF_EndEvent","D3DPERF_GetStatus",
        "D3DPERF_QueryRepeatFrame","D3DPERF_SetMarker","D3DPERF_SetOptions","D3DPERF_SetRegion"};
    char path[MAX_PATH], exe[MAX_PATH];
    dll=LoadLibraryA("d3d9.dll");
    CHECK(dll);
    for (int i=0;i<9;i++) CHECK(GetProcAddress(dll,names[i]));
    create9=(void *)GetProcAddress(dll,"Direct3DCreate9");
    CHECK(GetModuleFileNameA(dll,path,MAX_PATH) && GetModuleFileNameA(NULL,exe,MAX_PATH));
    printf("loaded %s\n",path);
    if (!project) return 1;
    // Wine reports a builtin at its place in the system folder.
    const int builtin=GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0)!=0;
    if (builtin) CHECK(GetSystemDirectoryA(exe,MAX_PATH-10) && strcat(exe,"\\"));
    strcpy(strrchr(exe,'\\'),"\\d3d9.dll");
    CHECK(!_stricmp(exe,path));
    printf("PASS %s d3d9.dll and nine exports\n",builtin ? "builtin" : "game-local");
    return 1;
}

static int adapters(void) {
    IDirect3D9 *d3d=create9(D3D_SDK_VERSION), *same=NULL;
    D3DADAPTER_IDENTIFIER9 id;
    D3DDISPLAYMODE mode, desktop;
    D3DCAPS9 caps;
    CHECK(d3d && refs(d3d)==1);
    HR(IDirect3D9_QueryInterface(d3d,&IID_IDirect3D9,(void **)&same));
    CHECK(same==d3d && IDirect3D9_Release(same)==1);
    CHECK(IDirect3D9_QueryInterface(d3d,&IID_IDirect3DDevice9,(void **)&same)==E_NOINTERFACE && !same);
    CHECK(IDirect3D9_GetAdapterCount(d3d)>=1);
    memset(&id,0xcc,sizeof id);
    HR(IDirect3D9_GetAdapterIdentifier(d3d,0,0,&id));
    printf("adapter \"%s\" driver %s device %s vendor %04lx\n",id.Description,id.Driver,id.DeviceName,id.VendorId);
    CHECK(id.Description[0] && id.Driver[0] && memchr(id.Description,0,sizeof id.Description));
    // A builtin of Wine's has the same path, so the name decides which one this is.
    CHECK((id.DeviceIdentifier.Data1==0x4c4d4554)==!!project); // Tells whose DLL answers
    // A card that games know. TrackMania looks it up in a list and leaves out clouds for others.
    CHECK((id.VendorId==0x10de || id.VendorId==0x1002 || id.VendorId==0x8086) && id.DeviceId && *id.Description);
    REFUSED(IDirect3D9_GetAdapterIdentifier(d3d,99,0,&id));
    HR(IDirect3D9_GetAdapterDisplayMode(d3d,0,&desktop));
    CHECK((int)desktop.Width==GetSystemMetrics(SM_CXSCREEN) && (int)desktop.Height==GetSystemMetrics(SM_CYSCREEN));
    CHECK(desktop.Format==D3DFMT_X8R8G8B8);
    UINT count=IDirect3D9_GetAdapterModeCount(d3d,0,D3DFMT_X8R8G8B8), small=0, native=0;
    for (UINT i=0;i<count;i++) {
        HR(IDirect3D9_EnumAdapterModes(d3d,0,D3DFMT_X8R8G8B8,i,&mode));
        CHECK(mode.Format==D3DFMT_X8R8G8B8 && mode.Width && mode.Height);
        small+=mode.Width==640 && mode.Height==480;
        native+=mode.Width==desktop.Width && mode.Height==desktop.Height;
    }
    printf("modes %u, desktop %ux%u at %u\n",count,desktop.Width,desktop.Height,desktop.RefreshRate);
    CHECK((small || !project) && native);
    REFUSED(IDirect3D9_EnumAdapterModes(d3d,0,D3DFMT_X8R8G8B8,count,&mode));
    CHECK(IDirect3D9_GetAdapterModeCount(d3d,0,D3DFMT_A8R8G8B8)==0 && IDirect3D9_GetAdapterModeCount(d3d,0,D3DFMT_R5G6B5)>0);
    HR(IDirect3D9_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_X8R8G8B8,TRUE));
    HR(IDirect3D9_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_A8R8G8B8,FALSE));
    HR(IDirect3D9_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_R5G6B5,D3DFMT_R5G6B5,FALSE));
    CHECK(FAILED(IDirect3D9_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_R5G6B5,D3DFMT_X8R8G8B8,FALSE)));
    CHECK(FAILED(IDirect3D9_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_A8R8G8B8,D3DFMT_A8R8G8B8,FALSE)));
    HR(IDirect3D9_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_RENDERTARGET,D3DRTYPE_SURFACE,D3DFMT_A8R8G8B8));
    // Blending after a shader works with textures that are only read, but they are no targets.
    static const D3DFORMAT readOnly[]={D3DFMT_DXT1,D3DFMT_DXT5,D3DFMT_A4R4G4B4,D3DFMT_L8};
    for (int i=0;i<4;i++) {
        if (i<3) HR(IDirect3D9_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING,D3DRTYPE_TEXTURE,readOnly[i]));
        if (project) CHECK(FAILED(IDirect3D9_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_RENDERTARGET,D3DRTYPE_TEXTURE,readOnly[i])));
    }
    CHECK(FAILED(IDirect3D9_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING,D3DRTYPE_TEXTURE,D3DFMT_V8U8)));
    HR(IDirect3D9_GetDeviceCaps(d3d,0,D3DDEVTYPE_HAL,&caps));
    CHECK(caps.DeviceType==D3DDEVTYPE_HAL && (caps.PresentationIntervals & D3DPRESENT_INTERVAL_ONE) && caps.NumSimultaneousRTs);
    printf("caps vs %08lx ps %08lx textures %lu\n",caps.VertexShaderVersion,caps.PixelShaderVersion,caps.MaxTextureWidth);
    // Programs leave out whole effects when one of these is missing. TrackMania blurs behind its panels only with the first.
    CHECK(caps.DevCaps2 & D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES);
    CHECK((caps.DevCaps & D3DDEVCAPS_PUREDEVICE) && (caps.ShadeCaps & D3DPSHADECAPS_FOGGOURAUD));
    if (project) CHECK((caps.Caps2 & D3DCAPS2_CANAUTOGENMIPMAP) && (caps.Caps3 & D3DCAPS3_COPY_TO_SYSTEMMEM));
    CHECK(IDirect3D9_GetAdapterMonitor(d3d,0)!=NULL);
    CHECK(IDirect3D9_Release(d3d)==0);
    if (project) CHECK(!create9(D3D_SDK_VERSION+1));
    puts("PASS adapter, modes, formats and capabilities");
    return 1;
}

static int references(HWND win) {
    IDirect3D9 *d3d=create9(D3D_SDK_VERSION), *parent;
    IDirect3DDevice9 *dev=NULL, *owner;
    IDirect3DSwapChain9 *chain, *holder;
    IDirect3DSurface9 *a, *b, *target;
    D3DDEVICE_CREATION_PARAMETERS made;
    D3DPRESENT_PARAMETERS p=windowed(0,0), got;
    RECT client;
    p.BackBufferFormat=D3DFMT_UNKNOWN;
    // Refused requests leave no device behind.
    if (project) REFUSED(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,NULL,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&dev));
    p=windowed(0,0);
    p.BackBufferFormat=D3DFMT_UNKNOWN;
    REFUSED(IDirect3D9_CreateDevice(d3d,99,D3DDEVTYPE_HAL,win,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&dev));
    CHECK(refs(d3d)==1);
    HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&dev));
    GetClientRect(win,&client);
    CHECK((LONG)p.BackBufferWidth==client.right && (LONG)p.BackBufferHeight==client.bottom && p.BackBufferCount==1);
    CHECK(p.BackBufferFormat==D3DFMT_X8R8G8B8);
    CHECK(refs(dev)==1 && refs(d3d)==2);
    HR(IDirect3DDevice9_GetDirect3D(dev,&parent));
    CHECK(parent==d3d && IDirect3D9_Release(parent)==2);
    HR(IDirect3DDevice9_GetCreationParameters(dev,&made));
    CHECK(made.hFocusWindow==win && made.BehaviorFlags==D3DCREATE_SOFTWARE_VERTEXPROCESSING);
    HR(IDirect3DDevice9_TestCooperativeLevel(dev));

    // One device reference per object that the program holds, whatever its own count.
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&a));
    CHECK(refs(dev)==2 && refs(a)==1);
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&b));
    CHECK(a==b && refs(dev)==2 && refs(a)==2);
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&target));
    CHECK(target==a && IDirect3DSurface9_Release(target)==2 && IDirect3DSurface9_Release(b)==1);
    HR(IDirect3DSurface9_GetDevice(a,&owner));
    CHECK(owner==dev && IDirect3DDevice9_Release(owner)==2);
    HR(IDirect3DDevice9_GetSwapChain(dev,0,&chain));
    HR(IDirect3DSurface9_GetContainer(a,&IID_IDirect3DSwapChain9,(void **)&holder));
    CHECK(holder==chain && IDirect3DSwapChain9_Release(holder)==1);
    HR(IDirect3DSwapChain9_GetPresentParameters(chain,&got));
    CHECK(got.BackBufferWidth==p.BackBufferWidth && got.Windowed);
    CHECK(refs(dev)==3 && IDirect3DSwapChain9_Release(chain)==0 && refs(dev)==2);
    REFUSED(IDirect3DDevice9_GetBackBuffer(dev,0,1,D3DBACKBUFFER_TYPE_MONO,&b));
    CHECK(!b);
    CHECK(IDirect3DSurface9_Release(a)==0 && refs(dev)==1);
    // The device keeps its back buffer after the program lets go of it.
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff102030,1,0));

    // A surface held by the program keeps the device, and that keeps Direct3D.
    HR(IDirect3DDevice9_CreateRenderTarget(dev,16,16,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&a,NULL));
    CHECK(IDirect3DDevice9_Release(dev)==1 && IDirect3D9_Release(d3d)==1);
    HR(IDirect3DSurface9_GetDevice(a,&owner));
    HR(IDirect3DDevice9_ColorFill(owner,a,NULL,0x80112233));
    blank(&want,16,16,0x80112233);
    MATCH(owner,a);
    CHECK(IDirect3DDevice9_Release(owner)==1 && IDirect3DSurface9_Release(a)==0);
    puts("PASS device, back buffer and surface references");
    return 1;
}

static int clears(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back;
    D3DSURFACE_DESC d;
    D3DVIEWPORT9 all, v={20,10,100,50,0,1}, edge={300,200,20,40,0,1};
    RECT scissor={60,0,90,40}, area={20,10,120,60}, cut={60,10,90,40}, full={0,0,320,240};
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    HR(IDirect3DSurface9_GetDesc(back,&d));
    CHECK(d.Width==320 && d.Height==240 && d.Pool==D3DPOOL_DEFAULT && d.Usage==D3DUSAGE_RENDERTARGET && d.Type==D3DRTYPE_SURFACE);
    HR(IDirect3DDevice9_GetViewport(dev,&all));
    CHECK(!all.X && !all.Y && all.Width==320 && all.Height==240 && all.MinZ==0 && all.MaxZ==1);
    HR(IDirect3DDevice9_Clear(dev,1,NULL,D3DCLEAR_TARGET,0xff112233,1,0)); // The count means nothing without rectangles
    blank(&want,320,240,0xff112233);
    MATCH(dev,back);
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff336699,1,0));
    blank(&want,320,240,0xff336699);
    MATCH(dev,back);
    // Rectangles, one of them partly outside and one of them empty.
    D3DRECT parts[]={{5,6,25,16},{310,230,400,300},{50,50,50,60}};
    HR(IDirect3DDevice9_Clear(dev,3,parts,D3DCLEAR_TARGET,0xffff8001,1,0));
    paint(&want,AREA(5,6,25,16),0xffff8001);
    paint(&want,AREA(310,230,320,240),0xffff8001);
    MATCH(dev,back);
    HR(IDirect3DDevice9_Clear(dev,0,parts,D3DCLEAR_TARGET,0xffffffff,1,0)); // No rectangles, nothing cleared
    MATCH(dev,back);
    HR(IDirect3DDevice9_SetViewport(dev,&v));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff00ff7f,1,0));
    paint(&want,area,0xff00ff7f);
    MATCH(dev,back);
    HR(IDirect3DDevice9_SetScissorRect(dev,&scissor));
    HR(IDirect3DDevice9_SetRenderState(dev,D3DRS_SCISSORTESTENABLE,TRUE));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff7f00ff,1,0));
    paint(&want,cut,0xff7f00ff);
    HR(IDirect3DDevice9_SetViewport(dev,&edge)); // Does not meet the scissor rectangle
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff000000,1,0));
    MATCH(dev,back);
    HR(IDirect3DDevice9_SetRenderState(dev,D3DRS_SCISSORTESTENABLE,FALSE));
    REFUSED(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0)); // There is no depth buffer
    MATCH(dev,back);

    // Another target brings its own viewport and scissor rectangle.
    IDirect3DSurface9 *small;
    HR(IDirect3DDevice9_CreateRenderTarget(dev,64,48,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,TRUE,&small,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,small));
    HR(IDirect3DDevice9_GetViewport(dev,&v));
    HR(IDirect3DDevice9_GetScissorRect(dev,&cut));
    CHECK(!v.X && v.Width==64 && v.Height==48 && cut.right==64 && cut.bottom==48);
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0x40204060,1,0));
    Picture *kept=malloc(sizeof *kept);
    CHECK(kept);
    *kept=want;
    blank(&want,64,48,0x40204060);
    MATCH(dev,small);
    REFUSED(IDirect3DDevice9_SetRenderTarget(dev,0,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(IDirect3DSurface9_Release(small)==0);
    HR(IDirect3DDevice9_GetViewport(dev,&v));
    CHECK(v.Width==320 && v.Height==240);
    want=*kept;
    free(kept);
    MATCH(dev,back);
    paint(&want,full,0);
    HR(IDirect3DDevice9_BeginScene(dev));
    REFUSED(IDirect3DDevice9_BeginScene(dev));
    HR(IDirect3DDevice9_EndScene(dev));
    REFUSED(IDirect3DDevice9_EndScene(dev));
    CHECK(IDirect3DSurface9_Release(back)==0);
    puts("PASS clears with rectangles, viewport, scissor and targets");
    return 1;
}

// A pattern without repeating pixels, so any wrong offset or pitch shows.
static DWORD mark(int x,int y) { return 0xff000000|(x*3+1)<<16|(y*5+2)<<8|(((x*7)^(y*11))&255); }

static int copies(IDirect3DDevice9 *dev) {
    enum { W=33, H=21 };
    IDirect3DSurface9 *memory, *plain, *target, *big;
    D3DLOCKED_RECT l, again;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,W,H,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,W,H,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&plain,NULL));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,W,H,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,TRUE,&target,NULL));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,W*3,H*2,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&big,NULL));
    REFUSED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,W,H,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&(IDirect3DSurface9 *){NULL},NULL));

    HR(IDirect3DSurface9_LockRect(memory,&l,NULL,0));
    REFUSED(IDirect3DSurface9_LockRect(memory,&again,NULL,0));
    CHECK(l.Pitch>=W*4 && l.Pitch%4==0);
    blank(&want,W,H,0);
    for (int y=0;y<H;y++) for (int x=0;x<W;x++)
        want.pixels[y*W+x]=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=mark(x,y);
    HR(IDirect3DSurface9_UnlockRect(memory));
    REFUSED(IDirect3DSurface9_UnlockRect(memory));
    MATCH(dev,memory);
    HR(IDirect3DDevice9_UpdateSurface(dev,memory,NULL,plain,NULL));
    MATCH(dev,plain);
    HR(IDirect3DDevice9_StretchRect(dev,plain,NULL,target,NULL,D3DTEXF_NONE));
    MATCH(dev,target);

    // Part of the surface to another place, then a lock that covers a part only.
    RECT from={3,4,10,9}, held={20,2,24,6};
    POINT to={25,15}, aside={1,0};
    HR(IDirect3DDevice9_UpdateSurface(dev,memory,&from,plain,&to));
    for (int y=0;y<5;y++) for (int x=0;x<7;x++) want.pixels[(15+y)*W+25+x]=mark(3+x,4+y);
    HR(IDirect3DSurface9_LockRect(plain,&l,&held,0));
    CHECK(*(DWORD *)l.pBits==mark(20,2));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=0xc0ffee00+y*4+x;
    HR(IDirect3DSurface9_UnlockRect(plain));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) want.pixels[(2+y)*W+20+x]=0xc0ffee00+y*4+x;
    MATCH(dev,plain);
    HR(IDirect3DDevice9_ColorFill(dev,plain,&AREA(1,1,5,3),0x7f0a0b0c));
    paint(&want,AREA(1,1,5,3),0x7f0a0b0c);
    MATCH(dev,plain);
    HR(IDirect3DSurface9_LockRect(target,&l,NULL,D3DLOCK_READONLY));
    CHECK(*(DWORD *)l.pBits==mark(0,0));
    HR(IDirect3DSurface9_UnlockRect(target));

    // Whole multiples have one right answer without filtering.
    HR(IDirect3DDevice9_StretchRect(dev,plain,NULL,big,NULL,D3DTEXF_POINT));
    Picture *small=malloc(sizeof *small);
    CHECK(small);
    *small=want;
    want.width=W*3;
    want.height=H*2;
    for (int y=0;y<H*2;y++) for (int x=0;x<W*3;x++) want.pixels[y*W*3+x]=small->pixels[y/2*W+x/3];
    MATCH(dev,big);
    // A crop into a rectangle, with the rest untouched.
    HR(IDirect3DDevice9_StretchRect(dev,plain,&AREA(2,3,6,5),big,&AREA(10,20,18,24),D3DTEXF_POINT));
    for (int y=0;y<4;y++) for (int x=0;x<8;x++) want.pixels[(20+y)*W*3+10+x]=small->pixels[(3+y/2)*W+2+x/2];
    MATCH(dev,big);
    free(small);
    // A single color stays the same with filtering.
    HR(IDirect3DDevice9_ColorFill(dev,plain,NULL,0xff28507a));
    HR(IDirect3DDevice9_StretchRect(dev,plain,NULL,big,NULL,D3DTEXF_LINEAR));
    blank(&want,W*3,H*2,0xff28507a);
    MATCH(dev,big);

    REFUSED(IDirect3DDevice9_StretchRect(dev,memory,NULL,target,NULL,D3DTEXF_NONE));
    REFUSED(IDirect3DDevice9_StretchRect(dev,target,NULL,plain,NULL,D3DTEXF_NONE));
    REFUSED(IDirect3DDevice9_UpdateSurface(dev,plain,NULL,memory,NULL));
    REFUSED(IDirect3DDevice9_UpdateSurface(dev,memory,NULL,plain,&aside));
    REFUSED(IDirect3DDevice9_GetRenderTargetData(dev,big,memory));
    REFUSED(IDirect3DDevice9_ColorFill(dev,memory,NULL,0));
    CHECK(!IDirect3DSurface9_Release(memory) && !IDirect3DSurface9_Release(plain));
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(big));
    puts("PASS locks, uploads, fills and scaled copies");
    return 1;
}

// Copies out of textures, from the picture through smaller and smaller ones, as a blur does
static int fromTextures(IDirect3DDevice9 *dev) {
    IDirect3DTexture9 *drawn, *loaded, *memory;
    IDirect3DSurface9 *half, *whole, *target;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateTexture(dev,32,16,2,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&drawn,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,32,16,2,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&loaded,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,32,16,2,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,16,8,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,TRUE,&target,NULL));
    HR(IDirect3DTexture9_GetSurfaceLevel(drawn,0,&whole));
    HR(IDirect3DTexture9_GetSurfaceLevel(drawn,1,&half));
    // Columns of black and white halve to one gray.
    HR(IDirect3DDevice9_ColorFill(dev,whole,NULL,0xff000000));
    for (int x=0;x<32;x+=2) HR(IDirect3DDevice9_ColorFill(dev,whole,&AREA(x,0,x+1,16),0xffffffff));
    HR(IDirect3DDevice9_StretchRect(dev,whole,NULL,target,NULL,D3DTEXF_LINEAR));
    HR(IDirect3DSurface9_LockRect(target,&l,NULL,D3DLOCK_READONLY));
    for (int y=0;y<8;y++) for (int x=0;x<16;x++) { int v=((BYTE *)l.pBits)[y*l.Pitch+x*4]; CHECK(v>=126 && v<=129); }
    HR(IDirect3DSurface9_UnlockRect(target));
    // The second size of the same texture is a place of its own.
    HR(IDirect3DDevice9_ColorFill(dev,half,NULL,0xff3264c8));
    HR(IDirect3DDevice9_StretchRect(dev,half,NULL,target,NULL,D3DTEXF_NONE));
    blank(&want,16,8,0xff3264c8);
    MATCH(dev,target);
    IDirect3DSurface9_Release(half);
    // A texture that is not drawn into can be copied from as well.
    HR(IDirect3DTexture9_LockRect(memory,1,&l,NULL,0));
    for (int y=0;y<8;y++) for (int x=0;x<16;x++) want.pixels[y*16+x]=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=mark(x,y);
    HR(IDirect3DTexture9_UnlockRect(memory,1));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)loaded));
    HR(IDirect3DTexture9_GetSurfaceLevel(loaded,1,&half));
    HR(IDirect3DDevice9_StretchRect(dev,half,NULL,target,NULL,D3DTEXF_NONE));
    MATCH(dev,target);
    IDirect3DSurface9_Release(half); IDirect3DSurface9_Release(whole); IDirect3DSurface9_Release(target);
    CHECK(!IDirect3DTexture9_Release(drawn) && !IDirect3DTexture9_Release(loaded) && !IDirect3DTexture9_Release(memory));
    puts("PASS copies out of textures");
    return 1;
}

// The memory that is left goes down with every texture and comes back. TrackMania blurs its textures when it is too low.
static int memoryLeft(IDirect3DDevice9 *dev) {
    IDirect3DTexture9 *t[16];
    IDirect3DVertexBuffer9 *b;
    const UINT start=IDirect3DDevice9_GetAvailableTextureMem(dev);
    if (project) CHECK(start>3u<<30);
    for (int pool=0;pool<3;pool++) {
        for (int i=0;i<16;i++) HR(IDirect3DDevice9_CreateTexture(dev,1024,1024,1,0,D3DFMT_A8R8G8B8,pool,&t[i],NULL));
        const UINT used=start-IDirect3DDevice9_GetAvailableTextureMem(dev);
        printf("pool %d uses %u MB of %u\n",pool,used>>20,start>>20);
        CHECK(pool==D3DPOOL_SYSTEMMEM ? !used : used>=63u<<20 && used<=65u<<20);
        for (int i=0;i<16;i++) CHECK(!IDirect3DTexture9_Release(t[i]));
        CHECK(IDirect3DDevice9_GetAvailableTextureMem(dev)==start);
    }
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,8<<20,0,0,D3DPOOL_DEFAULT,&b,NULL));
    CHECK(start-IDirect3DDevice9_GetAvailableTextureMem(dev)>=7u<<20);
    CHECK(!IDirect3DVertexBuffer9_Release(b) && IDirect3DDevice9_GetAvailableTextureMem(dev)==start);
    puts("PASS memory that is left");
    return 1;
}

static int formats(IDirect3DDevice9 *dev) {
    static const D3DFORMAT list[]={D3DFMT_X8R8G8B8,D3DFMT_R5G6B5,D3DFMT_X1R5G5B5,D3DFMT_A1R5G5B5};
    IDirect3DSurface9 *source, *made;
    HR(IDirect3DDevice9_CreateRenderTarget(dev,31,17,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&source,NULL));
    HR(IDirect3DDevice9_ColorFill(dev,source,NULL,0xffc86432));
    HR(IDirect3DDevice9_ColorFill(dev,source,&AREA(4,5,20,9),0x0014a0f0));
    for (int i=0;i<4;i++) {
        if (!project && list[i]==D3DFMT_A1R5G5B5) continue; // Optional, and Wine's cards lack it
        // 31 pixels of two bytes end in padding.
        HR(IDirect3DDevice9_CreateRenderTarget(dev,31,17,list[i],D3DMULTISAMPLE_NONE,0,FALSE,&made,NULL));
        HR(IDirect3DDevice9_ColorFill(dev,made,NULL,0xff3264c8));
        blank(&want,31,17,0xff3264c8);
        MATCH(dev,made);
        HR(IDirect3DDevice9_StretchRect(dev,source,NULL,made,NULL,D3DTEXF_NONE));
        blank(&want,31,17,0xffc86432);
        paint(&want,AREA(4,5,20,9),0x0014a0f0);
        MATCH(dev,made);
        // An opaque source has alpha one, whatever its unused bits hold.
        IDirect3DSurface9 *alpha;
        HR(IDirect3DDevice9_CreateRenderTarget(dev,31,17,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,TRUE,&alpha,NULL));
        HR(IDirect3DDevice9_StretchRect(dev,made,NULL,alpha,NULL,D3DTEXF_NONE));
        D3DLOCKED_RECT l;
        HR(IDirect3DSurface9_LockRect(alpha,&l,&AREA(5,6,6,7),D3DLOCK_READONLY));
        DWORD got=*(DWORD *)l.pBits;
        HR(IDirect3DSurface9_UnlockRect(alpha));
        printf("format %d copied back as %08lx\n",list[i],got);
        if (project) CHECK(got>>24==(list[i]==D3DFMT_A1R5G5B5 ? 0u : 255u));
        CHECK(!IDirect3DSurface9_Release(alpha) && !IDirect3DSurface9_Release(made));
    }
    CHECK(!IDirect3DSurface9_Release(source));
    puts("PASS four formats and conversions");
    return 1;
}

static int shown(IDirect3DDevice9 *dev,DWORD color,int times) {
    for (int i=0;i<times;i++) {
        D3DRECT stripe={10+i%20*8,20,40+i%20*8,60};
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,color,1,0));
        HR(IDirect3DDevice9_Clear(dev,1,&stripe,D3DCLEAR_TARGET,0xffffffff,1,0));
        HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
        presents++;
        pump(0);
    }
    return 1;
}

static int resets(HWND win,IDirect3DDevice9 *dev) {
    D3DPRESENT_PARAMETERS p=windowed(200,150);
    IDirect3DSurface9 *back, *made, *memory;
    D3DVIEWPORT9 v={1,2,3,4,0,1};
    DWORD value;
    CHECK(shown(dev,0xff204080,3));
    // Anything from video memory that the program still holds blocks Reset.
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    REFUSED(IDirect3DDevice9_Reset(dev,&p));
    CHECK(IDirect3DDevice9_TestCooperativeLevel(dev)==D3DERR_DEVICENOTRESET);
    CHECK(!IDirect3DSurface9_Release(back));
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_TestCooperativeLevel(dev));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,8,8,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&made,NULL));
    REFUSED(IDirect3DDevice9_Reset(dev,&p));
    CHECK(!IDirect3DSurface9_Release(made));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,8,8,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_SetRenderState(dev,D3DRS_CULLMODE,D3DCULL_NONE));
    HR(IDirect3DDevice9_SetViewport(dev,&v));
    HR(IDirect3DDevice9_Reset(dev,&p));
    CHECK(!IDirect3DSurface9_Release(memory));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_CULLMODE,&value));
    HR(IDirect3DDevice9_GetViewport(dev,&v));
    CHECK(value==D3DCULL_CCW && !v.X && v.Width==200 && v.Height==150);
    CHECK(shown(dev,0xff408020,2)); // Smaller than the window, so it is scaled
    // A failed Reset loses the device until one succeeds.
    D3DPRESENT_PARAMETERS wrong=p;
    wrong.BackBufferFormat=D3DFMT_DXT1;
    CHECK(FAILED(IDirect3DDevice9_Reset(dev,&wrong)));
    CHECK(IDirect3DDevice9_TestCooperativeLevel(dev)==D3DERR_DEVICENOTRESET);
    for (int i=0;i<20;i++) {
        p=windowed(160+i*8,120+i*6);
        HR(IDirect3DDevice9_Reset(dev,&p));
    }
    p=windowed(0,0);
    p.PresentationInterval=D3DPRESENT_INTERVAL_ONE;
    p.BackBufferFormat=D3DFMT_R5G6B5;
    HR(IDirect3DDevice9_Reset(dev,&p));
    CHECK(shown(dev,0xff804020,2));
    // Longer waits between pictures
    for (int i=1;i<4;i++) {
        p=windowed(0,0);
        p.PresentationInterval=1u<<i;
        HR(IDirect3DDevice9_Reset(dev,&p));
        CHECK(shown(dev,0xff408020+i,2));
    }
    // A picture with linear colors, which the Metal side works out again as well
    IDirect3DSwapChain9 *chain;
    HR(IDirect3DDevice9_GetSwapChain(dev,0,&chain));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff014080,1,0));
    HR(IDirect3DSwapChain9_Present(chain,NULL,NULL,NULL,NULL,D3DPRESENT_LINEAR_CONTENT));
    presents++;
    CHECK(!IDirect3DSwapChain9_Release(chain));
    p=windowed(0,0);
    p.SwapEffect=D3DSWAPEFFECT_COPY;
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff654321,1,0));
    HR(IDirect3DDevice9_Present(dev,&AREA(0,0,100,80),&AREA(20,30,120,110),NULL,NULL));
    presents++;
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    RECT client;
    GetClientRect(win,&client);
    blank(&want,client.right,client.bottom,0xff654321); // This swap effect keeps the picture
    MATCH(dev,back);
    CHECK(!IDirect3DSurface9_Release(back));
    p=windowed(0,0);
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff214365,1,0));
    // Documented for the copy effect only, but others show parts as well.
    HR(IDirect3DDevice9_Present(dev,&AREA(0,0,100,80),NULL,NULL,NULL));
    presents++;
    HR(IDirect3DDevice9_BeginScene(dev));
    REFUSED(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
    HR(IDirect3DDevice9_EndScene(dev));
    puts("PASS presents, reset loops, refused resets and state defaults");
    return 1;
}

static int processor_shaders(IDirect3DDevice9 *dev,IDirect3DDevice9 *hardware);
// Programs often open a second device to look at capabilities while one is running.
static int two_devices(IDirect3D9 *d3d,IDirect3DDevice9 *dev) {
    HWND other=window("LegacyMetal second device",520,120,90);
    IDirect3DDevice9 *second;
    IDirect3DSurface9 *back;
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    DWORD tested;
    // The depth test is on from the start when the device brings a depth buffer, and off without one.
    for (int i=0;i<2;i++) {
        p.EnableAutoDepthStencil=i;
        p.AutoDepthStencilFormat=D3DFMT_D24S8;
        HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,other,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&second));
        HR(IDirect3DDevice9_GetRenderState(second,D3DRS_ZENABLE,&tested));
        CHECK(tested==(DWORD)i && IDirect3DDevice9_Release(second)==0);
    }
    p=windowed(0,0);
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff13579b,1,0));
    HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,other,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&second));
    CHECK(processor_shaders(second,dev) && shown(second,0xff900000,2));
    CHECK(IDirect3DDevice9_Release(second)==0);
    DestroyWindow(other);
    pump(hidden ? 0 : 200);
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    blank(&want,320,240,0xff13579b);
    MATCH(dev,back);
    CHECK(!IDirect3DSurface9_Release(back));
    CHECK(shown(dev,0xff009000,2));
    puts("PASS a second device leaves the first one intact");
    return 1;
}

// Where a mouse message for this place of the real window arrives in the program.
static POINT moved(HWND win,LONG x,LONG y) {
    MSG msg;
    while (PeekMessageA(&msg,win,WM_MOUSEMOVE,WM_MOUSEMOVE,PM_REMOVE)) {}
    PostMessageA(win,WM_MOUSEMOVE,0x1234,MAKELPARAM(x,y));
    // Looking at a message first must not change it twice. The real pointer may send some of its own.
    while (PeekMessageA(&msg,win,WM_MOUSEMOVE,WM_MOUSEMOVE,PM_NOREMOVE)) {
        PeekMessageA(&msg,win,WM_MOUSEMOVE,WM_MOUSEMOVE,PM_REMOVE);
        if (msg.wParam==0x1234) return (POINT){(short)LOWORD(msg.lParam),(short)HIWORD(msg.lParam)};
    }
    return (POINT){-1,-1};
}
// The desktop keeps its size, but a fullscreen program gets everything in the pixels of its own mode.
// The functions looked up by hand still tell about the desktop.
static int pointers(HWND win,int width,int height) {
    HMODULE user=GetModuleHandleA("user32.dll");
    BOOL (WINAPI *client)(HWND,RECT *)=(void *)GetProcAddress(user,"GetClientRect");
    BOOL (WINAPI *where)(POINT *)=(void *)GetProcAddress(user,"GetCursorPos");
    BOOL (WINAPI *put)(int,int)=(void *)GetProcAddress(user,"SetCursorPos");
    BOOL (WINAPI *limits)(RECT *)=(void *)GetProcAddress(user,"GetClipCursor");
    RECT real, r;
    client(win,&real);
    GetClientRect(win,&r);
    CHECK(r.left==0 && r.top==0 && r.right==width && r.bottom==height);
    GetWindowRect(win,&r);
    CHECK(r.right-r.left==width && r.bottom-r.top==height);
    CHECK(GetSystemMetrics(SM_CXSCREEN)==width && GetSystemMetrics(SM_CYSCREEN)==height);
    // The picture keeps its shape, so there can be bars beside or above it.
    LONG w=real.right, h=real.bottom;
    if (w*height>h*width) w=(h*width+height/2)/height; else h=(w*height+width/2)/width;
    const LONG x=(real.right-w)/2, y=(real.bottom-h)/2;
    POINT p=moved(win,x+w/2,y+h/2);
    CHECK(abs(p.x-width/2)<=1 && abs(p.y-height/2)<=1);
    p=moved(win,x,y);
    CHECK(p.x==0 && p.y==0);
    p=moved(win,x+w-1,y+h-1);
    CHECK(p.x>=width-1-width/w && p.x<width && p.y>=height-1-height/h && p.y<height);
    p=moved(win,-5,real.bottom+5);
    CHECK(p.x==0 && p.y>=height-1-height/h && p.y<height);
    if (!hidden) {
        POINT origin={0}, before, at;
        ClientToScreen(win,&origin);
        where(&before);
        // The pointer reaches the last pixel of the picture, not only an area as large as the mode.
        put(origin.x+x+w-1,origin.y+y+h-1);
        CHECK(where(&at) && at.x==origin.x+x+w-1 && at.y==origin.y+y+h-1);
        CHECK(GetCursorPos(&at) && at.x==origin.x+width-1 && at.y==origin.y+height-1);
        put(origin.x+real.right+50,origin.y+real.bottom+50);
        CHECK(where(&at) && at.x==origin.x+x+w-1 && at.y==origin.y+y+h-1);
        limits(&r);
        CHECK(r.left==origin.x+x && r.top==origin.y+y && r.right==origin.x+x+w && r.bottom==origin.y+y+h);
        CHECK(GetClipCursor(&r) && r.left==origin.x && r.top==origin.y && r.right==origin.x+width && r.bottom==origin.y+height);
        // Every place that a program sets is the one it reads back, if the mode is not larger than the desktop.
        if (w>=width && h>=height) for (int i=0;i<200;i++) {
            const int u=i*(width-1)/199, v=i*(height-1)/199;
            CHECK(SetCursorPos(origin.x+u,origin.y+v) && GetCursorPos(&at));
            if (at.x!=origin.x+u || at.y!=origin.y+v) printf("pointer set to %d,%d is at %ld,%ld\n",u,v,at.x,at.y);
            CHECK(at.x==origin.x+u && at.y==origin.y+v);
        }
        // Small movements add up, although the program puts the pointer back each time.
        LONG sum=0;
        for (int i=0;i<60;i++) {
            SetCursorPos(origin.x+width/2,origin.y+height/2);
            where(&at);
            put(at.x+1,at.y);
            GetCursorPos(&at);
            sum+=at.x-origin.x-width/2;
        }
        printf("pointer moved 60 real pixels, %ld in the picture\n",sum);
        CHECK(w<width || (sum>0 && sum>=30*width/w && sum<=60));
        // A program can limit the pointer itself, and the next picture leaves that alone.
        RECT small={origin.x+10,origin.y+20,origin.x+110,origin.y+90};
        CHECK(ClipCursor(&small) && GetClipCursor(&r) && EqualRect(&r,&small));
        ClipCursor(NULL);
        put(before.x,before.y);
    }
    return 1;
}
static int fullscreen(HWND win,IDirect3DDevice9 *dev) {
    D3DPRESENT_PARAMETERS p=windowed(640,480), back=windowed(0,0);
    RECT before, now, screen={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
    D3DDISPLAYMODE mode;
    LONG style=GetWindowLongA(win,GWL_STYLE);
    GetWindowRect(win,&before);
    p.Windowed=FALSE;
    p.PresentationInterval=D3DPRESENT_INTERVAL_ONE;
    p.BackBufferCount=2;
    HR(IDirect3DDevice9_Reset(dev,&p));
    pump(hidden ? 0 : 300);
    HR(IDirect3DDevice9_GetDisplayMode(dev,0,&mode));
    CHECK(mode.Width==640 && mode.Height==480);
    CHECK(shown(dev,0xff2060a0,5));
    if (project) CHECK(pointers(win,640,480));
    // A brightness curve counts in fullscreen. The Metal side works it out again for every picture.
    D3DGAMMARAMP plain, bent;
    IDirect3DDevice9_GetGammaRamp(dev,0,&plain);
    for (int i=0;i<256;i++) { bent.red[i]=(WORD)(i*128); bent.green[i]=(WORD)(65535-i*257); bent.blue[i]=(WORD)(i<128 ? 0 : 65535); }
    IDirect3DDevice9_SetGammaRamp(dev,0,0,&bent);
    CHECK(shown(dev,0xff2060a0,2));
    IDirect3DDevice9_SetGammaRamp(dev,0,0,&plain);
    CHECK(shown(dev,0xff2060a0,1));
    BOOL (WINAPI *place)(HWND,RECT *)=(void *)GetProcAddress(GetModuleHandleA("user32.dll"),"GetWindowRect");
    place(win,&now);
    if (project && !hidden) CHECK(EqualRect(&now,&screen));
    if (project) {
        // Other sizes and shapes, up to a mode that is as large as the desktop.
        const int sizes[][2]={{800,600},{1024,768},{1280,720},{screen.right,screen.bottom},{640,480}};
        for (int i=0;i<5;i++) {
            D3DPRESENT_PARAMETERS q=p;
            q.BackBufferWidth=sizes[i][0];
            q.BackBufferHeight=sizes[i][1];
            HR(IDirect3DDevice9_Reset(dev,&q));
            CHECK(shown(dev,0xff2060a0,2));
            CHECK(pointers(win,sizes[i][0],sizes[i][1]));
        }
        puts("PASS pointer and sizes in the pixels of the mode");
    }
    if (!hidden) {
        // Minimizing loses an exclusive device. It comes back only through Reset.
        ShowWindow(win,SW_MINIMIZE);
        pump(500);
        CHECK(IDirect3DDevice9_TestCooperativeLevel(dev)==D3DERR_DEVICELOST);
        CHECK(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL)==D3DERR_DEVICELOST);
        CHECK(IDirect3DDevice9_Reset(dev,&p)==D3DERR_DEVICELOST);
        ShowWindow(win,SW_RESTORE);
        SetForegroundWindow(win);
        // Getting the focus back takes as long as the system needs.
        for (int i=0;i<10 && (i<1 || GetForegroundWindow()!=win);i++) pump(500);
        HRESULT level=IDirect3DDevice9_TestCooperativeLevel(dev);
        if (level!=D3DERR_DEVICENOTRESET) {
            DWORD pid=0;
            GetWindowThreadProcessId(GetForegroundWindow(),&pid);
            printf("device state %08lx minimized=%d front window %p of process %lu, ours %p of %lu\n",(DWORD)level,IsIconic(win),
                   (void *)GetForegroundWindow(),pid,(void *)win,GetCurrentProcessId());
        }
        CHECK(level==D3DERR_DEVICENOTRESET);
        HR(IDirect3DDevice9_Reset(dev,&p));
        HR(IDirect3DDevice9_TestCooperativeLevel(dev));
        CHECK(shown(dev,0xffa06020,3));
        puts("PASS exclusive device lost and restored");
    }
    HR(IDirect3DDevice9_Reset(dev,&back));
    pump(hidden ? 0 : 300);
    GetWindowRect(win,&now);
    if (project) {
        printf("window %ld,%ld,%ld,%ld was %ld,%ld,%ld,%ld style %08lx was %08lx\n",now.left,now.top,now.right,now.bottom,
               before.left,before.top,before.right,before.bottom,GetWindowLongA(win,GWL_STYLE),style);
        CHECK(EqualRect(&now,&before) && GetWindowLongA(win,GWL_STYLE)==style);
        CHECK(back.BackBufferWidth==320 && back.BackBufferHeight==240);
        // In a window everything is as the desktop has it.
        POINT p=moved(win,123,77);
        CHECK(p.x==123 && p.y==77);
        CHECK(GetSystemMetrics(SM_CXSCREEN)==screen.right && GetClientRect(win,&now) && now.right==320 && now.bottom==240);
    }
    CHECK(shown(dev,0xff20a060,2));
    puts("PASS fullscreen 640x480 and window restoration");
    return 1;
}

// A program that starts fullscreen and quits without leaving it first.
static int starts_full(IDirect3D9 *d3d) {
    HWND win=window("LegacyMetal fullscreen start",140,320,240);
    IDirect3DDevice9 *dev;
    D3DPRESENT_PARAMETERS p=windowed(800,600);
    RECT before, now;
    GetWindowRect(win,&before);
    p.Windowed=FALSE;
    p.PresentationInterval=D3DPRESENT_INTERVAL_DEFAULT;
    HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&dev));
    pump(hidden ? 0 : 300);
    CHECK(shown(dev,0xff5030a0,3));
    CHECK(IDirect3DDevice9_Release(dev)==0);
    pump(hidden ? 0 : 300);
    GetWindowRect(win,&now);
    if (project) CHECK(EqualRect(&now,&before));
    DestroyWindow(win);
    puts("PASS fullscreen start and release");
    return 1;
}

#include "draw.h"
#include "shader.h"
#include "depth.h"
#include "solid.h"
#include "light.h"
#include "vertices.h"
static IDirect3D9 *device_parent;
#include "shadow.h"
#include "rest.h"
#include "rare.h"
#include "keep.h"
#include "more.h"
#include "ex.h"
#include "pools.h"
#include "promises.h"
#include "order.h"

// Without picture checks, so the times are those of a game.
static int pace(IDirect3DDevice9 *dev) {
    static const DWORD intervals[]={D3DPRESENT_INTERVAL_ONE,D3DPRESENT_INTERVAL_IMMEDIATE};
    LARGE_INTEGER start, end, rate;
    QueryPerformanceFrequency(&rate);
    for (int i=0;i<2;i++) {
        D3DPRESENT_PARAMETERS p=windowed(0,0);
        p.PresentationInterval=intervals[i];
        HR(IDirect3DDevice9_Reset(dev,&p));
        CHECK(shown(dev,0xff303030,5));
        QueryPerformanceCounter(&start);
        CHECK(shown(dev,0xff606060,240));
        QueryPerformanceCounter(&end);
        printf("interval %s 240 pictures in %.1f ms\n",i ? "immediate" : "one",(end.QuadPart-start.QuadPart)*1000./rate.QuadPart);
        pump(100); // The last picture must appear without another call
    }
    // Two to four refreshes for each picture. A display can be faster than it says, so half of that time is enough.
    D3DDISPLAYMODE now;
    HR(IDirect3DDevice9_GetDisplayMode(dev,0,&now));
    for (int n=2;n<5;n++) {
        D3DPRESENT_PARAMETERS p=windowed(0,0);
        p.PresentationInterval=1u<<(n-1);
        HR(IDirect3DDevice9_Reset(dev,&p));
        CHECK(shown(dev,0xff303030,5));
        QueryPerformanceCounter(&start);
        CHECK(shown(dev,0xff606060,30));
        QueryPerformanceCounter(&end);
        const double ms=(end.QuadPart-start.QuadPart)*1000./rate.QuadPart;
        printf("refreshes %d: 30 pictures in %.1f ms at %u Hz\n",n,ms,now.RefreshRate);
        CHECK(ms>30*n*500./(now.RefreshRate ? now.RefreshRate : 60));
    }
    D3DPRESENT_PARAMETERS quick=windowed(0,0);
    HR(IDirect3DDevice9_Reset(dev,&quick));
    // A busy frame of an older game has one to two thousand draws.
    IDirect3DVertexBuffer9 *buffer;
    Vertex *v;
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,64*4*sizeof *v,0,VERTEX,D3DPOOL_MANAGED,&buffer,NULL));
    HR(IDirect3DVertexBuffer9_Lock(buffer,0,0,(void **)&v,0));
    for (int i=0;i<64;i++) quad(v+i*4,AREA(i*4,i*3,i*4+20,i*3+20),0xff000000|i*0x030201,1,1);
    HR(IDirect3DVertexBuffer9_Unlock(buffer));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,buffer,0,sizeof *v));
    QueryPerformanceCounter(&start);
    for (int frame=0;frame<100;frame++) {
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff202020,1,0));
        for (int i=0;i<2000;i++) HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,i%64*4,2));
        HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
        presents++;
        pump(0);
    }
    QueryPerformanceCounter(&end);
    // Reading waits for all of it, and shows whether the draws arrived.
    IDirect3DSurface9 *back;
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    blank(&want,320,240,0xff202020);
    for (int i=0;i<2000;i++) paint(&want,AREA(i%64*4,i%64*3,i%64*4+20,i%64*3+20),0xff000000|i%64*0x030201);
    MATCH(dev,back);
    CHECK(!IDirect3DSurface9_Release(back));
    LARGE_INTEGER drawn;
    QueryPerformanceCounter(&drawn);
    printf("draws finished after %.0f ms\n",(drawn.QuadPart-start.QuadPart)*1e3/rate.QuadPart);
    printf("draws 200000 in 100 pictures, %.2f microseconds each\n",(end.QuadPart-start.QuadPart)*1e6/rate.QuadPart/200000);
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    CHECK(!IDirect3DVertexBuffer9_Release(buffer));
    pump(100);
    puts("PASS pace");
    return 1;
}

static int run(int pacing) {
    WNDCLASSA wc={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetal9"};
    CHECK(RegisterClassA(&wc) && exports());
    HWND win=window("LegacyMetal Direct3D 9",140,320,240);
    CHECK(win);
    if (!pacing) CHECK(adapters() && references(win));
    IDirect3D9 *d3d=create9(D3D_SDK_VERSION);
    IDirect3DDevice9 *dev;
    device_parent=d3d;
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&dev));
    if (pacing) CHECK(pace(dev));
    else {
        CHECK(clears(dev) && copies(dev) && fromTextures(dev) && memoryLeft(dev) && formats(dev) && draws(dev) && shader_checks(dev) && solid_checks(dev) && light_checks(dev) && depth_checks(win,dev) && more_checks(win,dev) && resets(win,dev) && pools(dev) && asking(dev) && promises(dev) && orders(dev));
        CHECK(two_devices(d3d,dev));
        // Wine needs a display that has these modes.
        if (project) CHECK(fullscreen(win,dev));
    }
    CHECK(IDirect3DDevice9_Release(dev)==0);
    if (!pacing) CHECK(threads(d3d,win) && newer(win));
    if (!pacing && project) CHECK(starts_full(d3d));
    CHECK(IDirect3D9_Release(d3d)==0);
    DestroyWindow(win);
    return 1;
}

// A test that hangs must end by itself, or it blocks the whole suite.
static DWORD WINAPI limit(void *unused) {
    (void)unused;
    Sleep(90000);
    puts("FAIL probe took longer than 90 seconds");
    ExitProcess(3);
}

int main(int argc,char **argv) {
    int pacing=0;
    for (int i=1;i<argc;i++) {
        hidden|=!strcmp(argv[i],"--offscreen");
        pacing|=!strcmp(argv[i],"--pace");
        if (!strcmp(argv[i],"--control")) project=0;
    }
    setvbuf(stdout,NULL,_IONBF,0);
    SetProcessDPIAware();
    CloseHandle(CreateThread(NULL,0,limit,NULL,0,NULL));
    SetEnvironmentVariableA("LEGACYMETAL_VERIFY",pacing ? "0" : "1");
    if (!run(pacing)) return 1;
    printf("PASS probe presents=%d\n",presents);
    return 0;
}
