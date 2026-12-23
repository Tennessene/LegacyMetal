#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../../bridge/protocol.h"

typedef HRESULT (WINAPI *CreateDD)(GUID *, LPDIRECTDRAW *, IUnknown *);
typedef LONG (WINAPI *Call)(Request *);
static Request req;
static Call call;
static IDirectDraw *dd;
static IDirectDrawSurface *primary, *source;
static IDirectDrawClipper *clipper;
static int closing, project, stress;
enum { SAMPLES=120 };
static double times[SAMPLES];
static int compare_ms(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x>y)-(x<y);
}

static LRESULT CALLBACK proc(HWND win, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE) { closing = 1; return 0; }
    return DefWindowProcA(win,msg,wp,lp);
}

static HMODULE load(const char *name) {
    HMODULE m = LoadLibraryA(name);
    char path[MAX_PATH] = {0};
    if (!m) printf("LoadLibrary %s error=%lu\n", name, GetLastError());
    else if (GetModuleFileNameA(m,path,MAX_PATH)) printf("loaded %s\n",path);
    return m;
}

#define HR(expr) do { HRESULT hr = (expr); printf("%s = %08lx\n", #expr, (unsigned long)hr); \
                      if (FAILED(hr)) return 0; } while (0)

#define CHECK(expr) do { if (!(expr)) { printf("FAIL %s\n", #expr); return 0; } } while (0)

static int identity(IUnknown *obj, REFIID own) {
    IUnknown *self = NULL, *base = NULL;
    void *other = obj;
    CHECK(IUnknown_QueryInterface(obj,own,(void **)&self)==S_OK && self==obj);
    CHECK(IUnknown_QueryInterface(self,&IID_IUnknown,(void **)&base)==S_OK && base==obj);
    CHECK(IUnknown_QueryInterface(base,&IID_IClassFactory,&other)==E_NOINTERFACE && !other);
    CHECK(IUnknown_Release(base)==2);
    CHECK(IUnknown_Release(self)==1);
    CHECK(IUnknown_AddRef(obj)==2 && IUnknown_Release(obj)==1);
    puts("PASS COM identity and references");
    return 1;
}

static int local_dll(HMODULE dll) {
    char path[MAX_PATH], exe[MAX_PATH];
    DWORD a = GetModuleFileNameA(dll,path,MAX_PATH), b = GetModuleFileNameA(NULL,exe,MAX_PATH);
    CHECK(a && b && a<MAX_PATH && b<MAX_PATH);
    if (GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0)) {
        // Wine reports a builtin at its place in the system folder.
        DWORD n = GetSystemDirectoryA(exe,MAX_PATH);
        CHECK(n && n+sizeof("\\ddraw.dll")<=MAX_PATH);
        strcat(exe,"\\ddraw.dll");
        CHECK(!_stricmp(exe,path));
        puts("PASS builtin export");
        return 1;
    }
    char *file = strrchr(exe,'\\');
    CHECK(file && (file-exe)+sizeof("\\ddraw.dll")<=MAX_PATH);
    strcpy(file,"\\ddraw.dll");
    CHECK(!_stricmp(exe,path));
    CHECK(GetProcAddress(dll,"DirectDrawCreate")==GetProcAddress(dll,MAKEINTRESOURCEA(6)));
    puts("PASS game-local export by name and ordinal");
    return 1;
}

// Seven pixels exercise both range endpoints and the unused XRGB byte.
static int sprite_row(IDirectDrawSurface *surface, const DWORD *values, int write) {
    RECT line={0,0,7,1};
    DDSURFACEDESC l={.dwSize=sizeof l};
    DWORD mode=write ? DDLOCK_WRITEONLY : DDLOCK_READONLY;
    HR(IDirectDrawSurface_Lock(surface,&line,&l,DDLOCK_WAIT|mode,NULL));
    DWORD *pixels=l.lpSurface;
    if (write) memcpy(pixels,values,7*sizeof(DWORD));
    int match=!memcmp(pixels,values,7*sizeof(DWORD));
    if (!write) {
        printf("sprite");
        for (int i=0;i<7;i++) printf(" %08lx",pixels[i]);
        puts("");
    }
    HR(IDirectDrawSurface_Unlock(surface,l.lpSurface));
    return match;
}

static int color_keys(IDirectDrawSurface *a,IDirectDrawSurface *b) {
    const DWORD input[]={1,2,3,4,5,0xff000002,6};
    const DWORD background[]={2,9,8,7,1,2,4};
    const DWORD keyed[]={1,9,3,4,5,2,6};
    const DWORD ranged[]={1,9,8,7,5,2,6};
    const DWORD dest[]={1,9,8,7,1,0xff000002,4};
    const DWORD both[]={1,9,8,7,1,2,4};
    const DWORD override[]={1,9,8,7,1,0xff000002,6};
    DDCOLORKEY key={2,4}, result={0};
    RECT line={0,0,7,1};
    CHECK(sprite_row(a,input,1));
    CHECK(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&result)==DDERR_NOCOLORKEY);
    CHECK(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRC,NULL)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_SetColorKey(a,0,&key)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT|DDCKEY_DESTBLT,&key)==DDERR_INVALIDPARAMS);
    HR(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    CHECK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT|DDCKEY_COLORSPACE,&key)==DDERR_NOCOLORKEYHW);
    HR(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&result));
    CHECK(result.dwColorSpaceLowValue==2 && result.dwColorSpaceHighValue==2);
    DDSURFACEDESC d={.dwSize=sizeof d};
    HR(IDirectDrawSurface_GetSurfaceDesc(a,&d));
    CHECK((d.dwFlags&DDSD_CKSRCBLT) && d.ddckCKSrcBlt.dwColorSpaceHighValue==2);
    HR(IDirectDrawSurface_SetColorKey(b,DDCKEY_DESTBLT,&key));
    HR(IDirectDrawSurface_GetColorKey(b,DDCKEY_DESTBLT,&result));
    CHECK(result.dwColorSpaceLowValue==2 && result.dwColorSpaceHighValue==2);
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.ddckSrcColorkey=fx.ddckDestColorkey=key;
    CHECK(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRCOVERRIDE,NULL)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRCOVERRIDE|DDBLT_KEYSRC,&fx)==DDERR_INVALIDPARAMS);
    for (int fast=0;fast<2;fast++) {
        CHECK(sprite_row(b,background,1));
        if (fast) HR(IDirectDrawSurface_BltFast(b,0,0,a,&line,DDBLTFAST_SRCCOLORKEY|DDBLTFAST_WAIT));
        else HR(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRC|DDBLT_WAIT,NULL));
        CHECK(sprite_row(b,keyed,0));

        CHECK(sprite_row(b,background,1));
        if (fast) HR(IDirectDrawSurface_BltFast(b,0,0,a,&line,DDBLTFAST_DESTCOLORKEY|DDBLTFAST_WAIT));
        else HR(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYDEST|DDBLT_WAIT,NULL));
        if (!sprite_row(b,dest,0)) {
            CHECK(!project && sprite_row(b,background,0));
            puts("DIVERGENCE builtin skipped stored destination key");
        }
        // Exercise both keys with identical destination metadata on both surfaces.
        HR(IDirectDrawSurface_SetColorKey(a,DDCKEY_DESTBLT,&key));
        CHECK(sprite_row(b,background,1));
        if (fast) HR(IDirectDrawSurface_BltFast(b,0,0,a,&line,DDBLTFAST_SRCCOLORKEY|DDBLTFAST_DESTCOLORKEY));
        else HR(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRC|DDBLT_KEYDEST,NULL));
        CHECK(sprite_row(b,both,0));
        HR(IDirectDrawSurface_SetColorKey(a,DDCKEY_DESTBLT,NULL));
    }
    CHECK(sprite_row(b,background,1));
    HR(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYSRCOVERRIDE,&fx));
    CHECK(sprite_row(b,ranged,0));
    CHECK(sprite_row(b,background,1));
    HR(IDirectDrawSurface_Blt(b,&line,a,&line,DDBLT_KEYDESTOVERRIDE,&fx));
    CHECK(sprite_row(b,override,0));
    HR(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&result));
    CHECK(result.dwColorSpaceHighValue==2);
    if (project) {
        RECT from={0,0,6,1},to={1,0,7,1};
        const DWORD shifted[]={1,1,3,3,4,5,6};
        HR(IDirectDrawSurface_Blt(a,&to,a,&from,DDBLT_KEYSRC,NULL));
        CHECK(sprite_row(a,shifted,0));
    }
    HR(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,NULL));
    HR(IDirectDrawSurface_SetColorKey(b,DDCKEY_DESTBLT,NULL));
    CHECK(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&result)==DDERR_NOCOLORKEY);
    CHECK(IDirectDrawSurface_GetColorKey(b,DDCKEY_DESTBLT,&result)==DDERR_NOCOLORKEY);
    puts("PASS sprite keys, overrides and removal");
    return 1;
}

static int offscreen(void) {
    DDSURFACEDESC d = {.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
                       .dwWidth=7,.dwHeight=3};
    d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *a = NULL, *b = NULL;
    HR(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    HR(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    DDSURFACEDESC l = {.dwSize=sizeof l};
    HR(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WAIT,NULL));
    CHECK(l.ddpfPixelFormat.dwRGBBitCount==32);
    for (int y=0;y<3;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<7;x++) row[x]=10*y+x+1;
    }
    HR(IDirectDrawSurface_Unlock(a,l.lpSurface));
    RECT src={0,0,6,3}, dst={1,0,7,3};
    HR(IDirectDrawSurface_Blt(a,&dst,a,&src,DDBLT_WAIT,NULL));
    HR(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<7;x++) CHECK(row[x]==(DWORD)(10*y+(x?x:1)));
    }
    HR(IDirectDrawSurface_Unlock(a,l.lpSurface));
    src=(RECT){0,0,7,2};
    dst=(RECT){0,1,7,3};
    HR(IDirectDrawSurface_Blt(a,&dst,a,&src,DDBLT_WAIT,NULL));
    HR(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<7;x++) CHECK(row[x]==(DWORD)((y==2?10:0)+(x?x:1)));
    }
    HR(IDirectDrawSurface_Unlock(a,l.lpSurface));
    puts("PASS horizontal and vertical overlap");
    RECT part={2,1,5,3};
    HR(IDirectDrawSurface_Lock(a,&part,&l,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL));
    *(DWORD *)l.lpSurface=0x123456;
    *(DWORD *)((char *)l.lpSurface+l.lPitch)=0x789abc;
    HR(IDirectDrawSurface_Unlock(a,l.lpSurface));
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=0x112233;
    HR(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    RECT fill={4,2,7,3};
    fx.dwFillColor=0x56789a;
    HR(IDirectDrawSurface_Blt(b,&fill,NULL,NULL,DDBLT_COLORFILL,&fx));
    HR(IDirectDrawSurface_BltFast(b,1,0,a,&part,DDBLTFAST_WAIT));
    HR(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    const DWORD expected[3][7]={
        {0x112233,0x123456,3,4,0x112233,0x112233,0x112233},
        {0x112233,0x789abc,13,14,0x112233,0x112233,0x112233},
        {0x112233,0x112233,0x112233,0x112233,0x56789a,0x56789a,0x56789a}
    };
    for (int y=0;y<3;y++)
        CHECK(!memcmp((char *)l.lpSurface+y*l.lPitch,expected[y],sizeof expected[y]));
    HR(IDirectDrawSurface_Unlock(b,l.lpSurface));
    if (project) {
        RECT outside={0,0,8,1};
        CHECK(IDirectDrawSurface_Lock(a,&outside,&l,0,NULL)==DDERR_INVALIDRECT);
        CHECK(IDirectDrawSurface_BltFast(b,0xffffffff,1,a,&part,0)==DDERR_INVALIDRECT);
        HR(IDirectDrawSurface_Lock(a,NULL,&l,0,NULL));
        CHECK(IDirectDrawSurface_Blt(b,NULL,a,NULL,0,NULL)==DDERR_SURFACEBUSY);
        HR(IDirectDrawSurface_Unlock(a,l.lpSurface));
    }
    CHECK(color_keys(a,b));
    CHECK(IDirectDrawSurface_Release(a)==0);
    CHECK(IDirectDrawSurface_Release(b)==0);
    puts("PASS rectangular lock, color fill and BltFast");
    return 1;
}

// Composite a two-color sprite across both seams of the existing four-color pattern.
static int composite_sprite(void) {
    enum { W=16,H=16,X=WIDTH/3-W/2,Y=HEIGHT*2/5-H/2 };
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
                     .dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *sprite=NULL;
    HR(IDirectDraw_CreateSurface(dd,&d,&sprite,NULL));
    DDSURFACEDESC l={.dwSize=sizeof l};
    HR(IDirectDrawSurface_Lock(sprite,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<W;x++) row[x]=(x==y || x+y==W-1) ? 0xffffff : 0xff00ff;
    }
    HR(IDirectDrawSurface_Unlock(sprite,l.lpSurface));
    DDCOLORKEY transparent={0xff00ff,0xff00ff};
    HR(IDirectDrawSurface_SetColorKey(sprite,DDCKEY_SRCBLT,&transparent));
    HR(IDirectDrawSurface_BltFast(source,X,Y,sprite,NULL,DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY));
    CHECK(IDirectDrawSurface_Release(sprite)==0);
    HR(IDirectDrawSurface_Lock(source,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<HEIGHT;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<WIDTH;x++) {
            int dx=x-X, dy=y-Y;
            int opaque=dx>=0 && dy>=0 && dx<W && dy<H && (dx==dy || dx+dy==W-1);
            DWORD expected=opaque ? 0xffffff : req.pixels[y][x]&0xffffff;
            CHECK((row[x]&0xffffff)==expected);
        }
    }
    HR(IDirectDrawSurface_Unlock(source,l.lpSurface));
    puts("PASS composited sprite 19200 pixels");
    return 1;
}

int test_palette(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project);
int test_adapters(HMODULE dll);
int test_clipper(HMODULE dll,HWND win,int project);
int test_enumeration(IDirectDraw *dd);
int test_duplicate(IDirectDraw *dd,int project);
int test_device2(IDirectDraw *dd,int project);
int test_caps(IDirectDraw *dd,int project);
int test_stack(IDirectDraw *dd);
int test_effects(IDirectDraw *dd);
int test_unclipped(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,IDirectDrawClipper *clipper);
int test_startup(HMODULE dll,IDirectDraw *dd);
int test_memory(HMODULE dll,IDirectDraw *dd);
int test_version7(HMODULE dll,HWND win,IDirectDraw *dd);
int test_gamma(HWND win,IDirectDraw *dd,int own);
int test_virtual(HWND win,IDirectDraw *dd);
int test_delayed_show(HWND win,IDirectDraw *dd);
int test_modes(IDirectDraw *dd,int project);
int test_chains(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project);
int test_gdi(HWND win,IDirectDrawSurface *primary,IDirectDrawSurface *surface,int project);
int test_packed(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project);
int test_reuse(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,IDirectDrawSurface *source);
int test_primary(HWND win,IDirectDrawSurface *primary,IDirectDrawSurface *src,int project);
int test_stretch(IDirectDraw *dd,int project);

static int control(HWND win) {
    HMODULE dll = load("ddraw.dll");
    CreateDD create = dll ? (CreateDD)(void *)GetProcAddress(dll,"DirectDrawCreate") : NULL;
    if (!create) return 0;
    if (project) CHECK(local_dll(dll) && test_adapters(dll));
    HR(create(NULL, &dd, NULL));
    if (project) CHECK(identity((IUnknown *)dd,&IID_IDirectDraw));
    HR(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(test_modes(dd,project));
    CHECK(test_caps(dd,project));
    CHECK(test_device2(dd,project));
    CHECK(test_duplicate(dd,project));
    if (project) CHECK(test_enumeration(dd) && test_stack(dd) && test_effects(dd) && test_startup(dll,dd) && test_memory(dll,dd) && test_version7(dll,win,dd));
    CHECK(test_clipper(dll,win,project));
    if (!stress) CHECK(offscreen() && test_stretch(dd,project));
    DDSURFACEDESC desc = {.dwSize=sizeof desc, .dwFlags=DDSD_CAPS};
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    HR(IDirectDraw_CreateSurface(dd,&desc,&primary,NULL));
    if (project) {
        CHECK(identity((IUnknown *)primary,&IID_IDirectDrawSurface));
        IDirectDrawSurface *duplicate = primary;
        CHECK(IDirectDraw_DuplicateSurface(dd,primary,&duplicate)==DDERR_CANTDUPLICATE && !duplicate);
        duplicate=primary;
        CHECK(IDirectDraw_CreateSurface(dd,&desc,&duplicate,NULL)==DDERR_PRIMARYSURFACEALREADYEXISTS && !duplicate);
    }
    HR(IDirectDraw_CreateClipper(dd,0,&clipper,NULL));
    if (project) CHECK(identity((IUnknown *)clipper,&IID_IDirectDrawClipper));
    HR(IDirectDrawClipper_SetHWnd(clipper,0,win));
    HR(IDirectDrawSurface_SetClipper(primary,clipper));
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
    desc.dwWidth = WIDTH;
    desc.dwHeight = HEIGHT;
    HR(IDirectDraw_CreateSurface(dd,&desc,&source,NULL));
    DDSURFACEDESC lock = {.dwSize=sizeof lock};
    HR(IDirectDrawSurface_Lock(source,NULL,&lock,DDLOCK_WAIT,NULL));
    if (project) {
        DDSURFACEDESC again = {.dwSize=sizeof again};
        CHECK(IDirectDrawSurface_Lock(source,NULL,&again,DDLOCK_WAIT,NULL)==DDERR_SURFACEBUSY);
    }
    DDPIXELFORMAT p = lock.ddpfPixelFormat;
    unsigned bytes = (p.dwRGBBitCount+7)/8;
    printf("pitch=%ld bits=%lu masks=%08lx/%08lx/%08lx\n",lock.lPitch,p.dwRGBBitCount,
           p.dwRBitMask,p.dwGBitMask,p.dwBBitMask);
    int ok = (p.dwFlags & DDPF_RGB) && paint(lock.lpSurface,lock.lPitch,bytes,
                                            p.dwRBitMask,p.dwGBitMask,p.dwBBitMask);
    if (ok) for (int i=0; i<4; i++) {
        uint32_t sample = 0;
        memcpy(&sample,(char *)lock.lpSurface + (i/2)*(HEIGHT-1)*(ptrdiff_t)lock.lPitch
               + (i%2)*(WIDTH-1)*bytes,bytes);
        printf("corner[%d]=%08x\n",i,sample);
    }
    HR(IDirectDrawSurface_Unlock(source,lock.lpSurface));
    if (project) CHECK(IDirectDrawSurface_Unlock(source,NULL)==DDERR_NOTLOCKED);
    if (ok && !stress) CHECK(composite_sprite());
    return ok;
}

static int send_request(unsigned op) {
    req.op = op;
    req.nonce++;
    req.reply = 0;
    LONG result = call(&req);
    printf("bridge op=%u status=%08lx reply=%08x\n",op,(unsigned long)result,req.reply);
    return result == 0 && req.reply == ~req.nonce;
}

static int show(HWND win) {
    RECT rect;
    if (!GetClientRect(win,&rect)) return 0;
    req.width = rect.right;
    req.height = rect.bottom;
    POINT origin = {0};
    if (!ClientToScreen(win,&origin)) return 0;
    OffsetRect(&rect,origin.x,origin.y);
    if (stress) return IDirectDrawSurface_Blt(primary,&rect,source,NULL,DDBLT_WAIT,NULL)==DD_OK;
    printf("client %ux%u at %ld,%ld\n",req.width,req.height,origin.x,origin.y);
    if (call) return send_request(LM_PRESENT);
    HR(IDirectDrawSurface_Blt(primary,&rect,source,NULL,DDBLT_WAIT,NULL));
    return 1;
}

int activation_helper(void);

int main(int argc, char **argv) {
    if (argc==2 && !strcmp(argv[1],"--activation-helper")) return activation_helper();
    setvbuf(stdout,NULL,_IONBF,0);
    // In a high-resolution prefix Wine scales window sizes for unaware programs but not
    // display modes. Test with real pixels so both agree.
    SetProcessDPIAware();
    BOOL wow = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow);
    printf("PE=%u wow64=%d\n",(unsigned)(8*sizeof(void *)),wow);
    int metal = argc==2 && !strcmp(argv[1],"--metal");
    int hiddenStress = argc==2 && !strcmp(argv[1],"--offscreen-async");
    stress = hiddenStress || (argc==2 && !strcmp(argv[1],"--async"));
    int hidden = hiddenStress || (argc==2 && !strcmp(argv[1],"--offscreen"));
    project = hidden || stress || (argc==2 && !strcmp(argv[1],"--ddraw"));
    if (argc!=1 && !metal && !project) return 2;
    if (project) SetEnvironmentVariableA("LEGACYMETAL_VERIFY",stress?"0":"1");
    WNDCLASSA wc = {.lpfnWndProc=proc,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetal"};
    if (!RegisterClassA(&wc)) return 1;
    HWND win = CreateWindowA(wc.lpszClassName,metal?"LegacyMetal - Metal":project?"LegacyMetal - DirectDraw":"LegacyMetal - Wine control",
                             WS_OVERLAPPEDWINDOW|(hidden ? 0 : WS_VISIBLE),100,120,500,390,NULL,NULL,wc.hInstance,NULL);
    if (!win) return 1;
    // The presentation tests require a visible client for Metal timestamps.
    if (!hidden) SetWindowPos(win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);
    UpdateWindow(win);
    for (int i=0; i<20; i++) {
        MSG init;
        while (PeekMessageA(&init,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&init);
            DispatchMessageA(&init);
        }
        Sleep(10);
    }
    init_request(&req);
    req.hwnd = (uint32_t)(uintptr_t)win;
    int ok;
    if (metal) {
        HMODULE m = load("legacymetal.dll");
        call = m ? (Call)(void *)GetProcAddress(m,"LegacyMetalCall") : NULL;
        ok = call && send_request(LM_CHECK);
    } else ok = control(win);
    LARGE_INTEGER hz, start, end;
    QueryPerformanceFrequency(&hz);
    int frames = stress ? SAMPLES+20 : 30;
    for (int frame=0; ok && frame<frames; frame++) {
        if (frame == 10) ok = MoveWindow(win,230,180,660,510,TRUE);
        MSG msg;
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!ok || closing || IsIconic(win)) { ok = 0; break; }
        if (project && (stress || frame==15)) {
            DDSURFACEDESC update = {.dwSize=sizeof update};
            if (FAILED(IDirectDrawSurface_Lock(source,NULL,&update,DDLOCK_WAIT,NULL))) { ok=0; break; }
            *(DWORD *)update.lpSurface = stress ? (DWORD)frame : 0x123456;
            if (FAILED(IDirectDrawSurface_Unlock(source,NULL))) { ok=0; break; }
        }
        QueryPerformanceCounter(&start);
        ok = show(win);
        QueryPerformanceCounter(&end);
        if (!stress && !hidden) Sleep(100);
        else if (stress && frame>=20) times[frame-20] = (end.QuadPart-start.QuadPart)*1000.0/hz.QuadPart;
    }
    if (stress && ok) {
        qsort(times,SAMPLES,sizeof(double),compare_ms);
        printf("Blt submissions=%d warmup=20 samples=%d median_ms=%.4f p99_ms=%.4f\n",
               frames,SAMPLES,(times[59]+times[60])/2,times[118]);
    }
    if (ok && !metal) ok=test_primary(win,primary,source,project);
    if (ok && !metal) ok=test_palette(win,dd,primary,project);
    if (ok && !metal) ok=test_packed(win,dd,primary,project);
    if (ok && !metal) ok=test_gdi(win,primary,source,project);
    if (ok && !metal) ok=test_chains(win,dd,primary,project);
    if (ok && project) ok=test_unclipped(win,dd,primary,clipper);
    if (ok && project) ok=test_reuse(win,dd,primary,source);
    if (call && !send_request(LM_CLOSE)) ok = 0;
    if (source) IDirectDrawSurface_Release(source);
    if (primary) IDirectDrawSurface_Release(primary);
    if (clipper) IDirectDrawClipper_Release(clipper);
    if (ok && !metal && !stress) ok=test_gamma(win,dd,project);
    if (ok && project && !stress) ok=test_virtual(win,dd);
    RECT before,after;
    LONG style=GetWindowLongW(win,GWL_STYLE),ex=GetWindowLongW(win,GWL_EXSTYLE);
    int delayed=ok && project && !stress && !hidden;
    if (delayed) ok=GetWindowRect(win,&before) && test_delayed_show(win,dd);
    if (dd && IDirectDraw_Release(dd) && project) ok = 0;
    if (ok && delayed) {
        ok=GetWindowRect(win,&after) && EqualRect(&before,&after) &&
           GetWindowLongW(win,GWL_STYLE)==style && GetWindowLongW(win,GWL_EXSTYLE)==ex;
        puts(ok ? "PASS delayed fullscreen and device release restoration" : "FAIL device release restoration");
    }
    if (!DestroyWindow(win)) ok = 0;
    puts(ok ? "PASS probe" : "FAIL probe");
    return ok ? 0 : 1;
}
