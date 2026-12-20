#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include "../../../bridge/protocol.h"

typedef HRESULT (WINAPI *CreateDD)(GUID *, LPDIRECTDRAW *, IUnknown *);
typedef LONG (WINAPI *Call)(Request *);
static Request req;
static Call call;
static IDirectDraw *dd;
static IDirectDrawSurface *primary, *source;
static IDirectDrawClipper *clipper;
static int closing;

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

static int control(HWND win) {
    HMODULE dll = load("ddraw.dll");
    CreateDD create = dll ? (CreateDD)(void *)GetProcAddress(dll,"DirectDrawCreate") : NULL;
    if (!create) return 0;
    HR(create(NULL, &dd, NULL));
    HR(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    DDSURFACEDESC desc = {.dwSize=sizeof desc, .dwFlags=DDSD_CAPS};
    desc.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    HR(IDirectDraw_CreateSurface(dd,&desc,&primary,NULL));
    HR(IDirectDraw_CreateClipper(dd,0,&clipper,NULL));
    HR(IDirectDrawClipper_SetHWnd(clipper,0,win));
    HR(IDirectDrawSurface_SetClipper(primary,clipper));
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_SYSTEMMEMORY;
    desc.dwWidth = WIDTH;
    desc.dwHeight = HEIGHT;
    HR(IDirectDraw_CreateSurface(dd,&desc,&source,NULL));
    DDSURFACEDESC lock = {.dwSize=sizeof lock};
    HR(IDirectDrawSurface_Lock(source,NULL,&lock,DDLOCK_WAIT,NULL));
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
    printf("client %ux%u at %ld,%ld\n",req.width,req.height,origin.x,origin.y);
    if (call) return send_request(LM_PRESENT);
    HR(IDirectDrawSurface_Blt(primary,&rect,source,NULL,DDBLT_WAIT,NULL));
    return 1;
}

int main(int argc, char **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    BOOL wow = FALSE;
    IsWow64Process(GetCurrentProcess(), &wow);
    printf("PE=%u wow64=%d\n",(unsigned)(8*sizeof(void *)),wow);
    int metal = argc==2 && !strcmp(argv[1],"--metal");
    if (argc!=1 && !metal) return 2;
    WNDCLASSA wc = {.lpfnWndProc=proc,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetal"};
    if (!RegisterClassA(&wc)) return 1;
    HWND win = CreateWindowA(wc.lpszClassName,metal?"LegacyMetal - Metal":"LegacyMetal - Wine control",
                             WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,120,500,390,NULL,NULL,wc.hInstance,NULL);
    if (!win) return 1;
    UpdateWindow(win);
    init_request(&req);
    req.hwnd = (uint32_t)(uintptr_t)win;
    int ok;
    if (metal) {
        HMODULE m = load("legacymetal.dll");
        call = m ? (Call)(void *)GetProcAddress(m,"LegacyMetalCall") : NULL;
        ok = call && send_request(LM_CHECK);
    } else ok = control(win);
    for (int frame=0; ok && frame<30 && !closing; frame++) {
        if (frame == 10) ok = MoveWindow(win,230,180,660,510,TRUE);
        MSG msg;
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!ok || closing || IsIconic(win)) { ok = 0; break; }
        ok = show(win);
        Sleep(100);
    }
    if (call && !send_request(LM_CLOSE)) ok = 0;
    if (source) IDirectDrawSurface_Release(source);
    if (primary) IDirectDrawSurface_Release(primary);
    if (clipper) IDirectDrawClipper_Release(clipper);
    if (dd) IDirectDraw_Release(dd);
    if (!DestroyWindow(win)) ok = 0;
    puts(ok ? "PASS probe" : "FAIL probe");
    return ok ? 0 : 1;
}
