#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#ifdef __i386__
#define CHECK(e) do { if (!(e)) { printf("FAIL stack %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) CHECK((e)==DD_OK)
static IDirectDraw *device;

// Conversion, stretching, fills and overlapping copies all pass through vectorized loops.
static int work(void) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,.dwWidth=37,.dwHeight=11};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    d.ddpfPixelFormat=(DDPIXELFORMAT){.dwSize=sizeof(DDPIXELFORMAT),.dwFlags=DDPF_RGB,.dwRGBBitCount=16,
                                      .dwRBitMask=0xf800,.dwGBitMask=0x07e0,.dwBBitMask=0x001f};
    IDirectDrawSurface *packed=NULL,*rgb=NULL;
    IDirectDrawClipper *clipper=NULL;
    OK(IDirectDraw_CreateSurface(device,&d,&packed,NULL));
    d.dwFlags&=~DDSD_PIXELFORMAT;
    OK(IDirectDraw_CreateSurface(device,&d,&rgb,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0xf81f};
    OK(IDirectDrawSurface_Blt(packed,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_BltFast(rgb,0,0,packed,NULL,0));
    fx.dwFillColor=0x123456;
    RECT left={0,0,9,11},wide={3,1,36,9},part={2,0,13,4};
    OK(IDirectDrawSurface_Blt(rgb,&left,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Blt(rgb,&wide,rgb,&part,0,NULL));
    OK(IDirectDraw_CreateClipper(device,0,&clipper,NULL));
    struct { RGNDATAHEADER h; RECT r[2]; } list={{sizeof(RGNDATAHEADER),RDH_RECTANGLES,2,2*sizeof(RECT),{0,0,37,11}},{{0,0,5,11},{20,0,37,11}}};
    OK(IDirectDrawClipper_SetClipList(clipper,(RGNDATA *)&list,0));
    OK(IDirectDrawSurface_SetClipper(rgb,clipper));
    fx.dwFillColor=0x00ff00;
    RECT corner={18,9,37,11};
    OK(IDirectDrawSurface_Blt(rgb,&corner,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface_Lock(rgb,NULL,&d,DDLOCK_READONLY,NULL));
    for (int y=0;y<11;y++) for (int x=0;x<37;x++) {
        // Source columns 2 to 8 were filled. The stretch truncates its step to 16.16 bits.
        DWORD expected=x<9 ? 0x123456 : 0xff00ff;
        if (x>=3 && x<36 && y>=1 && y<9) expected=2+(((x-3)*((11<<16)/33))>>16)<9 ? 0x123456 : 0xff00ff;
        if (y>=9 && x>=20) expected=0x00ff00;
        DWORD actual=((DWORD *)((BYTE *)d.lpSurface+y*d.lPitch))[x]&0xffffff;
        if (actual!=expected) printf("stack pixel %d,%d %06lx expected %06lx\n",x,y,actual,expected);
        CHECK(actual==expected);
    }
    OK(IDirectDrawSurface_Unlock(rgb,NULL));
    IDirectDrawSurface_Release(rgb);
    IDirectDrawSurface_Release(packed);
    CHECK(IDirectDrawClipper_Release(clipper)==0);
    return 1;
}

// Call with the stack a chosen distance below a 16-byte boundary. The compiler keeps
// that distance in nested calls, so the DLL sees it too.
static int shifted(int offset) {
    int result;
    __asm__ volatile("movl %%esp,%%ebx\n\tandl $-16,%%esp\n\tsubl %2,%%esp\n\tcall *%1\n\tmovl %%ebx,%%esp"
                     : "=a"(result) : "S"(work), "D"(offset) : "ebx","ecx","edx","memory","cc");
    return result;
}

int test_stack(IDirectDraw *dd) {
    device=dd;
    for (int offset=0;offset<16;offset+=4) CHECK(shifted(offset));
    puts("PASS calls with every four-byte stack alignment");
    return 1;
}
#else
int test_stack(IDirectDraw *dd) { (void)dd; return 1; }
#endif
