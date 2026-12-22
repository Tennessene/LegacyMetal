#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>

// Each group reports on its own so one run shows every gap.
#define CHECK(e) do { if (!(e)) { printf("FAIL memory %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL memory %d %s %08lx\n",__LINE__,#e,(unsigned long)hr); return 0; } } while (0)
#define BOX(...) (&(RECT){__VA_ARGS__})

static DDSURFACEDESC2 plain(DWORD w,DWORD h) {
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,.dwWidth=w,.dwHeight=h};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    d.ddpfPixelFormat=(DDPIXELFORMAT){.dwSize=sizeof(DDPIXELFORMAT),.dwFlags=DDPF_RGB,.dwRGBBitCount=32,
                                     .dwRBitMask=0xff0000,.dwGBitMask=0xff00,.dwBBitMask=0xff};
    return d;
}
static DWORD *row(const DDSURFACEDESC2 *l,int y) { return (DWORD *)((BYTE *)l->lpSurface+y*l->lPitch); }

// The program owns the pixels, with its own row spacing, and may change them at any time.
static int owned(IDirectDraw7 *dd) {
    enum { W=5, H=4, STEP=9 };
    static DWORD pixels[H*STEP],second[3*8];
    for (int i=0;i<H*STEP;i++) pixels[i]=0x1000+i;
    DDSURFACEDESC2 d=plain(W,H),l={.dwSize=sizeof l},bad;
    d.dwFlags|=DDSD_PITCH|DDSD_LPSURFACE;
    d.lPitch=STEP*4;
    d.lpSurface=pixels;
    IDirectDrawSurface7 *a=NULL,*b=NULL;
    bad=d; bad.lpSurface=NULL;
    CHECK(IDirectDraw7_CreateSurface(dd,&bad,&a,NULL)==DDERR_INVALIDPARAMS && !a);
    bad=d; bad.lPitch=W*4-4;
    CHECK(IDirectDraw7_CreateSurface(dd,&bad,&a,NULL)==DDERR_INVALIDPARAMS && !a);
    bad=d; bad.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_VIDEOMEMORY;
    CHECK(IDirectDraw7_CreateSurface(dd,&bad,&a,NULL)==DDERR_INVALIDCAPS && !a);
    OK(IDirectDraw7_CreateSurface(dd,&d,&a,NULL));
    d=plain(W,H);
    OK(IDirectDraw7_CreateSurface(dd,&d,&b,NULL));
    OK(IDirectDrawSurface7_Lock(a,BOX(2,1,4,3),&l,DDLOCK_WAIT,NULL));
    CHECK(l.lpSurface==pixels+STEP+2 && l.lPitch==STEP*4);
    OK(IDirectDrawSurface7_Unlock(a,BOX(2,1,4,3)));
    for (int pass=0;pass<2;pass++) {
        pixels[2*STEP+3]=0x777+pass; // No lock tells the runtime about this write.
        OK(IDirectDrawSurface7_Blt(b,NULL,a,NULL,DDBLT_WAIT,NULL));
        OK(IDirectDrawSurface7_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) CHECK(row(&l,y)[x]==pixels[y*STEP+x]);
        CHECK(row(&l,2)[3]==(DWORD)(0x777+pass));
        OK(IDirectDrawSurface7_Unlock(b,NULL));
    }
    // Drawing lands in the program's memory at once and leaves its row padding alone.
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0xabcdef};
    OK(IDirectDrawSurface7_Blt(a,BOX(1,1,3,3),NULL,NULL,DDBLT_COLORFILL,&fx));
    pixels[0]=0x55;
    // A refused copy must not write old pixels back.
    CHECK(IDirectDrawSurface7_Blt(a,NULL,b,NULL,DDBLT_KEYSRC,NULL)==DDERR_INVALIDPARAMS);
    CHECK(pixels[0]==0x55);
    HDC dc=NULL;
    OK(IDirectDrawSurface7_GetDC(a,&dc));
    CHECK(GetPixel(dc,0,0)==RGB(0,0,0x55));
    SetPixelV(dc,4,3,RGB(1,2,3));
    OK(IDirectDrawSurface7_ReleaseDC(a,dc));
    OK(IDirectDrawSurface7_BltFast(a,4,0,b,BOX(3,2,4,3),DDBLTFAST_WAIT));
    for (int y=0;y<H;y++) for (int x=0;x<STEP;x++) {
        DWORD expected=0x1000+y*STEP+x, got=pixels[y*STEP+x];
        if (x>=1 && x<3 && y>=1 && y<3) expected=0xabcdef;
        if (!x && !y) expected=0x55;
        if (x==3 && y==2) expected=0x778;
        if (x==4 && !y) expected=0x778;
        if (x==4 && y==3) { expected=0x10203; got&=0xffffff; }
        CHECK(got==expected);
    }
    // Point the surface at other memory with another size.
    DDSURFACEDESC2 s={.dwSize=sizeof s,.dwFlags=DDSD_LPSURFACE|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PITCH,.dwWidth=7,.dwHeight=3,.lPitch=32};
    for (int i=0;i<24;i++) second[i]=0x2000+i;
    s.lpSurface=second;
    CHECK(IDirectDrawSurface7_SetSurfaceDesc(a,&s,1)==DDERR_INVALIDPARAMS);
    bad=s; bad.dwFlags&=~DDSD_LPSURFACE;
    CHECK(IDirectDrawSurface7_SetSurfaceDesc(a,&bad,0)==DDERR_INVALIDPARAMS);
    bad=s; bad.dwFlags|=DDSD_CAPS;
    CHECK(IDirectDrawSurface7_SetSurfaceDesc(a,&bad,0)==DDERR_INVALIDCAPS);
    OK(IDirectDrawSurface7_Lock(a,NULL,&l,0,NULL));
    CHECK(IDirectDrawSurface7_SetSurfaceDesc(a,&s,0)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface7_Unlock(a,NULL));
    OK(IDirectDrawSurface7_SetSurfaceDesc(a,&s,0));
    OK(IDirectDrawSurface7_GetSurfaceDesc(a,&l));
    CHECK(l.dwWidth==7 && l.dwHeight==3 && l.lPitch==32);
    OK(IDirectDrawSurface7_BltFast(b,0,0,a,BOX(2,0,7,3),DDBLTFAST_WAIT));
    OK(IDirectDrawSurface7_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
    for (int y=0;y<3;y++) for (int x=0;x<5;x++) CHECK(row(&l,y)[x]==(DWORD)(0x2000+y*8+x+2));
    OK(IDirectDrawSurface7_Unlock(b,NULL));
    // The third version of the interface can do this too, on an ordinary surface.
    IDirectDrawSurface3 *three=NULL;
    OK(IDirectDrawSurface7_QueryInterface(b,&IID_IDirectDrawSurface3,(void **)&three));
    static WORD words[4]={0xf800,0x07e0,0x001f,0xffff};
    DDSURFACEDESC o={.dwSize=sizeof o,.dwFlags=DDSD_LPSURFACE|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PITCH|DDSD_PIXELFORMAT,.dwWidth=2,.dwHeight=2,.lPitch=4};
    o.lpSurface=words;
    o.ddpfPixelFormat=(DDPIXELFORMAT){.dwSize=sizeof(DDPIXELFORMAT),.dwFlags=DDPF_RGB,.dwRGBBitCount=16,.dwRBitMask=0xf800,.dwGBitMask=0x7e0,.dwBBitMask=0x1f};
    OK(IDirectDrawSurface3_SetSurfaceDesc(three,&o,0));
    IDirectDrawSurface3_Release(three);
    OK(IDirectDrawSurface7_Blt(a,BOX(0,0,2,2),b,NULL,DDBLT_WAIT,NULL));
    CHECK(second[0]==0xff0000 && second[1]==0xff00 && second[8]==0xff && second[9]==0xffffff && second[2]==0x2002);
    CHECK(IDirectDrawSurface7_Release(a)==0 && IDirectDrawSurface7_Release(b)==0);
    puts("PASS surfaces over program memory");
    return 1;
}

static int notes(IDirectDraw7 *dd) {
    static const GUID one={1,2,3,{4}},two={5,6,7,{8}};
    DDSURFACEDESC2 d=plain(3,3);
    IDirectDrawSurface7 *s=NULL;
    IDirectDrawClipper *clip=NULL,*got=NULL;
    OK(IDirectDraw7_CreateSurface(dd,&d,&s,NULL));
    OK(IDirectDraw7_CreateClipper(dd,0,&clip,NULL));
    char text[8]="old",out[8]="";
    DWORD size=sizeof out,before=0,after=0;
    CHECK(IDirectDrawSurface7_GetPrivateData(s,&one,out,&size)==DDERR_NOTFOUND);
    OK(IDirectDrawSurface7_SetPrivateData(s,&one,text,4,0));
    memcpy(text,"new",4);
    OK(IDirectDrawSurface7_GetPrivateData(s,&one,out,&size));
    CHECK(size==4 && !strcmp(out,"old"));
    size=3;
    CHECK(IDirectDrawSurface7_GetPrivateData(s,&one,out,&size)==DDERR_MOREDATA && size==4);
    OK(IDirectDrawSurface7_SetPrivateData(s,&one,text,4,DDSPD_VOLATILE));
    OK(IDirectDrawSurface7_GetPrivateData(s,&one,out,&size));
    CHECK(!strcmp(out,"new"));
    CHECK(IDirectDrawSurface7_SetPrivateData(s,&two,clip,1,DDSPD_IUNKNOWNPOINTER)==DDERR_INVALIDPARAMS);
    OK(IDirectDrawSurface7_SetPrivateData(s,&two,clip,sizeof clip,DDSPD_IUNKNOWNPOINTER));
    size=sizeof got;
    OK(IDirectDrawSurface7_GetPrivateData(s,&two,&got,&size));
    CHECK(got==clip && IDirectDrawClipper_Release(got)==2);
    OK(IDirectDrawSurface7_GetUniquenessValue(s,&before));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=9};
    OK(IDirectDrawSurface7_Blt(s,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
    OK(IDirectDrawSurface7_GetUniquenessValue(s,&after));
    CHECK(before && after && before!=after);
    size=sizeof out;
    CHECK(IDirectDrawSurface7_GetPrivateData(s,&one,out,&size)==DDERR_EXPIRED);
    OK(IDirectDrawSurface7_ChangeUniquenessValue(s));
    OK(IDirectDrawSurface7_GetUniquenessValue(s,&before));
    CHECK(before!=after);
    OK(IDirectDrawSurface7_FreePrivateData(s,&one));
    CHECK(IDirectDrawSurface7_FreePrivateData(s,&one)==DDERR_NOTFOUND);
    CHECK(IDirectDrawSurface7_Release(s)==0);
    CHECK(IDirectDrawClipper_Release(clip)==0); // The surface let go of its reference.
    puts("PASS private data and uniqueness values");
    return 1;
}

static int operations(IDirectDraw7 *dd) {
    // Every operation that ignores the pattern. Bit n of a code answers source*2+destination.
    static const DWORD codes[]={0x110000,0x220000,0x330000,0x440000,0x550000,0x660000,0x770000,
                                0x880000,0x990000,0xaa0000,0xbb0000,0xcc0000,0xdd0000,0xee0000};
    DDSURFACEDESC2 d=plain(6,2),l={.dwSize=sizeof l};
    IDirectDrawSurface7 *a=NULL,*b=NULL;
    OK(IDirectDraw7_CreateSurface(dd,&d,&a,NULL));
    d.dwWidth=3;
    OK(IDirectDraw7_CreateSurface(dd,&d,&b,NULL));
    OK(IDirectDrawSurface7_Lock(b,NULL,&l,0,NULL));
    for (int y=0;y<2;y++) for (int x=0;x<3;x++) row(&l,y)[x]=0x0f33c5*(x+1)+y;
    OK(IDirectDrawSurface7_Unlock(b,NULL));
    DDBLTFX fx={.dwSize=sizeof fx};
    for (unsigned i=0;i<sizeof codes/sizeof *codes;i++) {
        const DWORD k=codes[i]>>16&15,D=0x5a3c96;
        const int alone=(k>>2)==(k&3);
        fx.dwFillColor=D;
        OK(IDirectDrawSurface7_Blt(a,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
        fx.dwROP=codes[i];
        // Stretched from two columns to four, leaving the outer ones alone.
        OK(IDirectDrawSurface7_Blt(a,BOX(1,0,5,2),alone ? NULL : b,alone ? NULL : BOX(1,0,3,2),DDBLT_ROP|DDBLT_WAIT,&fx));
        OK(IDirectDrawSurface7_Lock(a,NULL,&l,DDLOCK_READONLY,NULL));
        for (int y=0;y<2;y++) for (int x=0;x<6;x++) {
            DWORD s=0x0f33c5*(1+(x-1)/2+1)+y,expected=D;
            if (x>=1 && x<5) expected=(k&1 ? ~s&~D : 0)|(k&2 ? ~s&D : 0)|(k&4 ? s&~D : 0)|(k&8 ? s&D : 0);
            CHECK(((row(&l,y)[x]^expected)&0xffffff)==0);
        }
        OK(IDirectDrawSurface7_Unlock(a,NULL));
    }
    fx.dwROP=PATCOPY;
    CHECK(IDirectDrawSurface7_Blt(a,NULL,NULL,NULL,DDBLT_ROP,&fx)==DDERR_NORASTEROPHW);
    CHECK(IDirectDrawSurface7_Release(a)==0 && IDirectDrawSurface7_Release(b)==0);
    puts("PASS raster operations without a pattern");
    return 1;
}

static const struct { DWORD bits,r,g,b; } layouts[]={
    {16,0x7c00,0x3e0,31},{16,0xf800,0x7e0,31},{24,0xff0000,0xff00,0xff},{32,0xff0000,0xff00,0xff}};
static DWORD raw(const DDSURFACEDESC2 *l,int x,DWORD bits) {
    DWORD v=0;
    memcpy(&v,(BYTE *)l->lpSurface+x*bits/8,bits/8);
    return v;
}
// Widen one channel as the display does, or drop its low bits.
static DWORD channel(DWORD value,DWORD from,DWORD to) {
    DWORD low=from&-from,max=from/low,wide=((value&from)/low*255+max/2)/max;
    return wide*(to/(to&-to)+1)/256*(to&-to);
}
// Copies between every pair of RGB formats, plain, keyed and scaled.
static int conversions(IDirectDraw7 *dd) {
    enum { W=64 };
    DDSURFACEDESC2 l={.dwSize=sizeof l},m={.dwSize=sizeof m};
    for (int i=0;i<4;i++) for (int o=0;o<4;o++) if (i!=o) {
        IDirectDrawSurface7 *s[2]={NULL,NULL};
        for (int n=0;n<2;n++) {
            DDSURFACEDESC2 d=plain(n ? 2*W : W,1);
            int k=n ? o : i;
            d.ddpfPixelFormat.dwRGBBitCount=layouts[k].bits;
            d.ddpfPixelFormat.dwRBitMask=layouts[k].r;
            d.ddpfPixelFormat.dwGBitMask=layouts[k].g;
            d.ddpfPixelFormat.dwBBitMask=layouts[k].b;
            OK(IDirectDraw7_CreateSurface(dd,&d,&s[n],NULL));
        }
        const DWORD all=layouts[i].r|layouts[i].g|layouts[i].b,skip=(9*0x29d7u*37)&all;
        OK(IDirectDrawSurface7_Lock(s[0],NULL,&l,0,NULL));
        for (DWORD x=0;x<W;x++) {
            DWORD v=(x*0x29d7u*37)&all;
            memcpy((BYTE *)l.lpSurface+x*layouts[i].bits/8,&v,layouts[i].bits/8);
        }
        OK(IDirectDrawSurface7_Unlock(s[0],NULL));
        DDCOLORKEY key={skip,skip};
        OK(IDirectDrawSurface7_SetColorKey(s[0],DDCKEY_SRCBLT,&key));
        for (int step=1;step<=2;step++) for (int keyed=0;keyed<2;keyed++) {
            DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=layouts[o].g};
            OK(IDirectDrawSurface7_Blt(s[1],NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
            OK(IDirectDrawSurface7_Blt(s[1],BOX(0,0,W*step,1),s[0],NULL,keyed ? DDBLT_KEYSRC : 0,NULL));
            OK(IDirectDrawSurface7_Lock(s[1],NULL,&m,DDLOCK_READONLY,NULL));
            for (int x=0;x<2*W;x++) {
                DWORD expected=layouts[o].g,v=((DWORD)(x/step)*0x29d7u*37)&all;
                if (x<W*step && !(keyed && v==skip))
                    expected=channel(v,layouts[i].r,layouts[o].r)|channel(v,layouts[i].g,layouts[o].g)|channel(v,layouts[i].b,layouts[o].b);
                DWORD got=raw(&m,x,layouts[o].bits)&(layouts[o].r|layouts[o].g|layouts[o].b);
                if (got!=expected) printf("format %d to %d pixel %d from %lx got %lx expected %lx\n",i,o,x,v,got,expected);
                CHECK(got==expected);
            }
            OK(IDirectDrawSurface7_Unlock(s[1],NULL));
        }
        CHECK(IDirectDrawSurface7_Release(s[0])==0 && IDirectDrawSurface7_Release(s[1])==0);
    }
    puts("PASS copies between twelve pairs of RGB formats");
    return 1;
}

typedef HRESULT (WINAPI *Create)(GUID *,IDirectDraw **,IUnknown *);
// Tools and loaders often use DirectDraw without naming a window.
static int windowless(HMODULE dll) {
    Create create=(Create)(void *)GetProcAddress(dll,"DirectDrawCreate");
    IDirectDraw *dd=NULL;
    CHECK(create);
    OK(create(NULL,&dd,NULL));
    CHECK(IDirectDraw_SetCooperativeLevel(dd,NULL,DDSCL_FULLSCREEN|DDSCL_EXCLUSIVE)==DDERR_INVALIDPARAMS);
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    IDirectDrawSurface *front=NULL;
    CHECK(IDirectDraw_CreateSurface(dd,&d,&front,NULL)==DDERR_NOCOOPERATIVELEVELSET && !front);
    OK(IDirectDraw_SetCooperativeLevel(dd,NULL,DDSCL_NORMAL));
    OK(IDirectDraw_CreateSurface(dd,&d,&front,NULL));
    OK(IDirectDrawSurface_GetSurfaceDesc(front,&d));
    CHECK(d.dwWidth==(DWORD)GetSystemMetrics(SM_CXSCREEN) && d.ddpfPixelFormat.dwRGBBitCount==32);
    OK(IDirectDrawSurface_GetBltStatus(front,DDGBS_ISBLTDONE));
    // Nothing of the desktop belongs to this program, so there is nothing to show.
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0xff};
    OK(IDirectDrawSurface_Blt(front,BOX(5,5,9,9),NULL,NULL,DDBLT_COLORFILL,&fx));
    CHECK(IDirectDrawSurface_Release(front)==0);
    OK(IDirectDraw_Compact(dd));
    CHECK(IDirectDraw_Release(dd)==0);
    puts("PASS cooperation without a window");
    return 1;
}

int test_memory(HMODULE dll,IDirectDraw *one) {
    IDirectDraw7 *dd=NULL;
    OK(IDirectDraw_QueryInterface(one,&IID_IDirectDraw7,(void **)&dd));
    int ok=owned(dd)&notes(dd)&operations(dd)&conversions(dd)&windowless(dll);
    IDirectDraw7_Release(dd);
    return ok;
}
