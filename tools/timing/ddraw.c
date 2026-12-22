// Times a game's DirectDraw calls over any implementation. Build as a game-local
// ddraw.dll and name the real DLL in LM_TIMED_DLL. Each call is logged at exit to
// LM_TIMED_LOG as "name start_us duration_us result". For tests only.
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

enum { LOCK, UNLOCK, BLT, BLTFAST, FLIP, ENTRIES, VBLANK, KINDS, LIMIT=1<<20 };
static const char *const names[KINDS]={"Lock","Unlock","Blt","BltFast","Flip","SetEntries","WaitForVerticalBlank"};
static struct { LONGLONG start, end; HRESULT hr; int kind; } *events;
static LONG count;
static LARGE_INTEGER hz;

static LONGLONG now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
#define TIMED(type, call) do { \
    LONGLONG start=now(); HRESULT hr=(call); LONGLONG end=now(); LONG i=InterlockedIncrement(&count)-1; \
    if (i<LIMIT) { events[i].start=start; events[i].end=end; events[i].hr=hr; events[i].kind=type; } \
    return hr; } while (0)

static IDirectDrawSurfaceVtbl surface;
static IDirectDrawPaletteVtbl palette;
static IDirectDrawVtbl device;

static HRESULT WINAPI lock(IDirectDrawSurface *s,RECT *r,DDSURFACEDESC *d,DWORD f,HANDLE e) { TIMED(LOCK,surface.Lock(s,r,d,f,e)); }
static HRESULT WINAPI unlock(IDirectDrawSurface *s,void *p) { TIMED(UNLOCK,surface.Unlock(s,p)); }
static HRESULT WINAPI blt(IDirectDrawSurface *s,RECT *a,IDirectDrawSurface *o,RECT *b,DWORD f,DDBLTFX *x) { TIMED(BLT,surface.Blt(s,a,o,b,f,x)); }
static HRESULT WINAPI bltfast(IDirectDrawSurface *s,DWORD x,DWORD y,IDirectDrawSurface *o,RECT *r,DWORD f) { TIMED(BLTFAST,surface.BltFast(s,x,y,o,r,f)); }
static HRESULT WINAPI flip(IDirectDrawSurface *s,IDirectDrawSurface *o,DWORD f) { TIMED(FLIP,surface.Flip(s,o,f)); }
static HRESULT WINAPI entries(IDirectDrawPalette *p,DWORD f,DWORD a,DWORD n,PALETTEENTRY *e) { TIMED(ENTRIES,palette.SetEntries(p,f,a,n,e)); }
static HRESULT WINAPI vblank(IDirectDraw *d,DWORD f,HANDLE h) { TIMED(VBLANK,device.WaitForVerticalBlank(d,f,h)); }

// Vtables are shared by every object of a class, so each needs one edit.
#define HOOK(table, method, replacement) do { DWORD old; \
    if (VirtualProtect(&(table)->method,sizeof(void *),PAGE_READWRITE,&old)) { \
        (table)->method=replacement; VirtualProtect(&(table)->method,sizeof(void *),old,&old); } } while (0)

static HRESULT WINAPI create_surface(IDirectDraw *d,DDSURFACEDESC *desc,IDirectDrawSurface **out,IUnknown *u) {
    HRESULT hr=device.CreateSurface(d,desc,out,u);
    if (SUCCEEDED(hr) && !surface.Lock) {
        IDirectDrawSurfaceVtbl *t=(*out)->lpVtbl;
        surface=*t;
        HOOK(t,Lock,lock); HOOK(t,Unlock,unlock); HOOK(t,Blt,blt); HOOK(t,BltFast,bltfast); HOOK(t,Flip,flip);
    }
    return hr;
}
static HRESULT WINAPI create_palette(IDirectDraw *d,DWORD f,PALETTEENTRY *e,IDirectDrawPalette **out,IUnknown *u) {
    HRESULT hr=device.CreatePalette(d,f,e,out,u);
    if (SUCCEEDED(hr) && !palette.SetEntries) {
        palette=*(*out)->lpVtbl;
        HOOK((*out)->lpVtbl,SetEntries,entries);
    }
    return hr;
}

__declspec(dllexport) HRESULT WINAPI DirectDrawCreate(GUID *guid,IDirectDraw **out,IUnknown *outer) {
    char path[MAX_PATH]="", loaded[MAX_PATH]="";
    GetEnvironmentVariableA("LM_TIMED_DLL",path,sizeof path);
    HMODULE real=LoadLibraryA(path);
    HRESULT (WINAPI *create)(GUID *,IDirectDraw **,IUnknown *)=real ? (void *)GetProcAddress(real,"DirectDrawCreate") : NULL;
    if (real) GetModuleFileNameA(real,loaded,sizeof loaded);
    fprintf(stderr,"timing layer over %s (%s)\n",loaded,create ? "ready" : "missing");
    if (!create) return DDERR_GENERIC;
    if (!events) events=VirtualAlloc(NULL,LIMIT*sizeof *events,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if (!events) return DDERR_OUTOFMEMORY;
    QueryPerformanceFrequency(&hz);
    HRESULT hr=create(guid,out,outer);
    if (SUCCEEDED(hr) && !device.CreateSurface) {
        device=*(*out)->lpVtbl;
        HOOK((*out)->lpVtbl,CreateSurface,create_surface);
        HOOK((*out)->lpVtbl,CreatePalette,create_palette);
        HOOK((*out)->lpVtbl,WaitForVerticalBlank,vblank);
    }
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,void *reserved) {
    (void)self; (void)reserved;
    char path[MAX_PATH];
    if (reason==DLL_PROCESS_DETACH && events && GetEnvironmentVariableA("LM_TIMED_LOG",path,sizeof path)) {
        FILE *f=fopen(path,"w");
        if (f) {
            for (LONG i=0;i<count && i<LIMIT;i++)
                fprintf(f,"%s %.0f %.1f %08lx\n",names[events[i].kind],events[i].start*1e6/hz.QuadPart,
                        (events[i].end-events[i].start)*1e6/hz.QuadPart,(unsigned long)events[i].hr);
            fclose(f);
        }
    }
    return TRUE;
}
