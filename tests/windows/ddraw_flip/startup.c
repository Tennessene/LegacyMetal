#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

// What programs ask before they draw. Each group reports on its own.
#define CHECK(e) do { if (!(e)) { printf("FAIL startup %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL startup %d %s %08lx\n",__LINE__,#e,(unsigned long)hr); return 0; } } while (0)

struct search { DWORD width,height,bits,rate; int found,total,repeats; DDSURFACEDESC last; };
static HRESULT WINAPI look(DDSURFACEDESC *d,void *context) {
    struct search *s=context;
    s->total++;
    if (!memcmp(&s->last,d,sizeof *d)) s->repeats++;
    s->last=*d;
    if (d->dwWidth==s->width && d->dwHeight==s->height && d->ddpfPixelFormat.dwRGBBitCount==s->bits && d->dwRefreshRate==s->rate) s->found++;
    return DDENUMRET_OK;
}
// Modern displays no longer list these, yet they are what old programs look for.
static int classic_modes(IDirectDraw *dd) {
    static const WORD sizes[][2]={{320,200},{320,240},{400,300},{512,384},{640,400},{640,480},{800,600},{1024,768},{1152,864},{1280,960},{1280,1024}};
    DWORD hz=0;
    OK(IDirectDraw_GetMonitorFrequency(dd,&hz));
    for (unsigned i=0;i<sizeof sizes/sizeof *sizes;i++) for (DWORD bits=8;bits<=32;bits*=2) for (int rated=0;rated<2;rated++) {
        struct search s={.width=sizes[i][0],.height=sizes[i][1],.bits=bits,.rate=rated ? hz : 0};
        OK(IDirectDraw_EnumDisplayModes(dd,rated ? DDEDM_REFRESHRATES : 0,NULL,&s,look));
        if (s.found!=1) printf("mode %lux%lux%lu found %d times\n",s.width,s.height,bits,s.found);
        CHECK(s.found==1 && !s.repeats && s.total<120);
    }
    DDSURFACEDESC want={.dwSize=sizeof want,.dwFlags=DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=640,.dwHeight=480};
    struct search s={.width=640,.height=480,.bits=16};
    OK(IDirectDraw_EnumDisplayModes(dd,DDEDM_STANDARDVGAMODES,&want,&s,look));
    CHECK(s.found==1 && s.total==3);
    puts("PASS classic display modes are listed");
    return 1;
}

typedef HRESULT (WINAPI *GetClass)(REFCLSID,REFIID,void **);
static int com(HMODULE dll) {
    GetClass get=(GetClass)(void *)GetProcAddress(dll,"DllGetClassObject");
    CHECK(get && GetProcAddress(dll,"DllCanUnloadNow"));
    IClassFactory *factory=NULL;
    CHECK(get(&IID_IUnknown,&IID_IClassFactory,(void **)&factory)==CLASS_E_CLASSNOTAVAILABLE && !factory);
    static const CLSID *const devices[]={&CLSID_DirectDraw,&CLSID_DirectDraw7};
    static const IID *const versions[]={&IID_IDirectDraw2,&IID_IDirectDraw7};
    for (int i=0;i<2;i++) {
        IDirectDraw2 *made=NULL;
        OK(get(devices[i],&IID_IClassFactory,(void **)&factory));
        CHECK(IClassFactory_CreateInstance(factory,(IUnknown *)factory,versions[i],(void **)&made)==CLASS_E_NOAGGREGATION && !made);
        OK(IClassFactory_CreateInstance(factory,NULL,versions[i],(void **)&made));
        CHECK(IDirectDraw2_SetCooperativeLevel(made,NULL,DDSCL_NORMAL)==DDERR_NOTINITIALIZED);
        OK(IDirectDraw2_Initialize(made,NULL));
        CHECK(IDirectDraw2_Initialize(made,NULL)==DDERR_ALREADYINITIALIZED);
        OK(IDirectDraw2_SetCooperativeLevel(made,NULL,DDSCL_NORMAL));
        CHECK(IDirectDraw2_Release(made)==0);
        CHECK(IClassFactory_Release(factory)==0);
    }
    IDirectDrawClipper *clipper=NULL;
    OK(get(&CLSID_DirectDrawClipper,&IID_IClassFactory,(void **)&factory));
    OK(IClassFactory_CreateInstance(factory,NULL,&IID_IDirectDrawClipper,(void **)&clipper));
    IClassFactory_Release(factory);
    OK(IDirectDrawClipper_Initialize(clipper,NULL,0));
    CHECK(IDirectDrawClipper_Initialize(clipper,NULL,0)==DDERR_ALREADYINITIALIZED);
    OK(IDirectDrawClipper_SetClipList(clipper,NULL,0));
    CHECK(IDirectDrawClipper_Release(clipper)==0);
    puts("PASS creation through COM");
    return 1;
}

static int video_memory(IDirectDraw *dd) {
    IDirectDraw7 *seven=NULL;
    OK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw7,(void **)&seven));
    DDCAPS caps={.dwSize=sizeof caps};
    DDSCAPS2 kind={.dwCaps=DDSCAPS_VIDEOMEMORY|DDSCAPS_LOCALVIDMEM};
    DWORD total=0,before=0,during=0,after=0;
    OK(IDirectDraw7_GetCaps(seven,&caps,NULL));
    OK(IDirectDraw7_GetAvailableVidMem(seven,&kind,&total,&before));
    // Enough for any period game, and small enough for signed arithmetic.
    CHECK(total>=16<<20 && total<=512<<20 && before<=total);
    CHECK(caps.dwVidMemTotal==total && caps.dwVidMemFree==before && (caps.ddsCaps.dwCaps&DDSCAPS_VIDEOMEMORY));
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=256,.dwHeight=128};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    IDirectDrawSurface7 *s=NULL,*twin=NULL;
    OK(IDirectDraw7_CreateSurface(seven,&d,&s,NULL));
    OK(IDirectDraw7_DuplicateSurface(seven,s,&twin));
    OK(IDirectDraw7_GetAvailableVidMem(seven,&kind,&total,&during));
    CHECK(before-during==256*128*4); // A duplicate takes no memory.
    IDirectDrawSurface7_Release(twin);
    IDirectDrawSurface7_Release(s);
    OK(IDirectDraw7_GetAvailableVidMem(seven,&kind,NULL,&after));
    CHECK(after==before);
    IDirectDraw7_Release(seven);
    puts("PASS video memory reports");
    return 1;
}

static HRESULT WINAPI possible(IDirectDrawSurface *s,DDSURFACEDESC *d,void *context) {
    DDSURFACEDESC *out=context;
    if (!s) *out=*d;
    return DDENUMRET_OK;
}
static int formats(IDirectDraw *dd) {
    // Surfaces with alpha hold it unchanged through locks, copies and mirrors.
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,.dwWidth=2,.dwHeight=1},l={.dwSize=sizeof l};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    d.ddpfPixelFormat=(DDPIXELFORMAT){.dwSize=sizeof(DDPIXELFORMAT),.dwFlags=DDPF_RGB|DDPF_ALPHAPIXELS,.dwRGBBitCount=32,
        .dwRBitMask=0xff0000,.dwGBitMask=0xff00,.dwBBitMask=0xff,.dwRGBAlphaBitMask=0xff000000};
    IDirectDrawSurface *a=NULL,*b=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    OK(IDirectDrawSurface_Lock(a,NULL,&l,0,NULL));
    CHECK((l.ddpfPixelFormat.dwFlags&DDPF_ALPHAPIXELS) && l.ddpfPixelFormat.dwRGBAlphaBitMask==0xff000000);
    ((DWORD *)l.lpSurface)[0]=0x80112233;
    ((DWORD *)l.lpSurface)[1]=0x01445566;
    OK(IDirectDrawSurface_Unlock(a,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwDDFX=DDBLTFX_MIRRORLEFTRIGHT};
    OK(IDirectDrawSurface_Blt(b,NULL,a,NULL,DDBLT_DDFX,&fx));
    OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
    CHECK(((DWORD *)l.lpSurface)[0]==0x01445566 && ((DWORD *)l.lpSurface)[1]==0x80112233);
    OK(IDirectDrawSurface_Unlock(b,NULL));
    IDirectDrawSurface_Release(a);
    IDirectDrawSurface_Release(b);
    // Ask what could be created without creating it.
    DDSURFACEDESC found={0};
    OK(IDirectDraw_EnumSurfaces(dd,DDENUMSURFACES_CANBECREATED|DDENUMSURFACES_MATCH,&d,&found,possible));
    CHECK(found.dwWidth==2 && found.dwHeight==1 && found.ddpfPixelFormat.dwRGBAlphaBitMask==0xff000000);
    found.dwSize=0;
    d.ddpfPixelFormat.dwRBitMask=0xff;
    d.ddpfPixelFormat.dwBBitMask=0xff0000;
    OK(IDirectDraw_EnumSurfaces(dd,DDENUMSURFACES_CANBECREATED|DDENUMSURFACES_MATCH,&d,&found,possible));
    CHECK(!found.dwSize);
    CHECK(IDirectDraw_EnumSurfaces(dd,DDENUMSURFACES_CANBECREATED|DDENUMSURFACES_ALL,NULL,&found,possible)==DDERR_INVALIDPARAMS);
    puts("PASS alpha surfaces and possible surfaces");
    return 1;
}

int test_startup(HMODULE dll,IDirectDraw *dd) {
    return classic_modes(dd)&com(dll)&video_memory(dd)&formats(dd);
}
