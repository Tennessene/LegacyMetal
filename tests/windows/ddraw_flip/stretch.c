#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL stretch line %d %s\n",__LINE__,#expr); return 0; } } while (0)
#define OK(expr) do { HRESULT hr = (expr); if (hr!=DD_OK) { printf("FAIL %s %08lx\n",#expr,(unsigned long)hr); return 0; } } while (0)

enum { W=9, H=7 };
typedef struct { RGNDATAHEADER header; RECT rects[2]; } Region;

static int seed(IDirectDrawSurface *surface) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_WAIT,NULL));
    CHECK(l.ddpfPixelFormat.dwRGBBitCount==32);
    for (int y=0;y<H;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<W;x++) row[x]=1+x+y*10;
    }
    OK(IDirectDrawSurface_Unlock(surface,l.lpSurface));
    return 1;
}

// Axis strings are hand-recorded sample indices from the builtin x86 control.
// A dot leaves the destination unchanged. Compare the entire border too.
static int expect(IDirectDrawSurface *surface, const char *name, const char *xs, const char *ys,
                  DWORD key, int self) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) {
        DWORD *row=(DWORD *)((char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<W;x++) {
            DWORD old=self ? 1+x+y*10 : 0;
            DWORD sample=xs[x]=='.' || ys[y]=='.' ? old : 1u+(xs[x]-'0')+10*(ys[y]-'0');
            if (sample==key) sample=old;
            if (row[x]!=sample) {
                printf("FAIL %s (%d,%d) expected %lu got %lu\n",name,x,y,sample,row[x]);
                IDirectDrawSurface_Unlock(surface,l.lpSurface);
                return 0;
            }
        }
    }
    OK(IDirectDrawSurface_Unlock(surface,l.lpSurface));
    printf("PASS %s 63 pixels\n",name);
    return 1;
}

static int stretch_cases(IDirectDrawSurface *a, IDirectDrawSurface *b, IDirectDrawClipper *clip,
                         int project) {
    RECT from={0,0,3,2}, to={1,1,8,6}, triple={0,0,9,6}, small={0,0,3,2}, large={0,0,7,5};
    RECT outside={-1,-1,6,4};
    DDBLTFX fill={.dwSize=sizeof fill};
    DDCOLORKEY key={2,2};
    CHECK(seed(a));
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_Blt(b,&to,a,&from,DDBLT_WAIT,NULL));
    CHECK(expect(b,"uneven stretch",".0001122.",".00011.",0,0));
    RECT sub={2,3,5,5};
    OK(IDirectDrawSurface_Blt(b,&to,a,&sub,DDBLT_WAIT,NULL));
    CHECK(expect(b,"offset stretch",".2223344.",".33344.",0,0));
    OK(IDirectDrawSurface_Blt(b,&triple,a,&from,DDBLT_WAIT,NULL));
    CHECK(expect(b,"triple stretch","000011122","000011.",0,0));
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_Blt(b,&small,a,&large,0,NULL));
    CHECK(expect(b,"shrink","024......","02.....",0,0));
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_Blt(b,&to,a,&from,DDBLT_KEYSRC,NULL));
    CHECK(expect(b,"keyed stretch",".0001122.",".00011.",2,0));
    CHECK(IDirectDrawSurface_Blt(b,&outside,a,&from,0,NULL)==DDERR_INVALIDRECT);

    Region list={{sizeof(RGNDATAHEADER),RDH_RECTANGLES,2,2*sizeof(RECT),{2,1,8,6}},
                 {{2,1,4,6},{5,1,8,6}}};
    DWORD bytes=0;
    CHECK(IDirectDrawClipper_GetClipList(clip,NULL,NULL,&bytes)==DDERR_NOCLIPLIST);
    OK(IDirectDrawClipper_SetClipList(clip,(RGNDATA *)&list,0));
    list.rects[0].left=0; // The clipper must own its copy.
    OK(IDirectDrawClipper_GetClipList(clip,NULL,NULL,&bytes));
    CHECK(bytes==sizeof(Region));
    Region out={0};
    RECT query={3,0,8,3},left={3,1,4,3},right={5,1,8,3};
    OK(IDirectDrawClipper_GetClipList(clip,&query,(RGNDATA *)&out,&bytes));
    CHECK(out.header.nCount==2 && EqualRect(&out.rects[0],&left) && EqualRect(&out.rects[1],&right));
    if (project) {
        DWORD short_size=sizeof(RGNDATAHEADER);
        CHECK(IDirectDrawClipper_GetClipList(clip,NULL,(RGNDATA *)&out,&short_size)==DDERR_REGIONTOOSMALL);
        CHECK(short_size==sizeof(Region));
        Region invalid=list;
        invalid.header.nRgnSize=1;
        CHECK(IDirectDrawClipper_SetClipList(clip,(RGNDATA *)&invalid,0)==DDERR_INVALIDPARAMS);
    }
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_SetClipper(b,clip));
    CHECK(IDirectDrawSurface_BltFast(b,0,0,a,NULL,0)==DDERR_BLTFASTCANTCLIP);
    fill.dwFillColor=1;
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    CHECK(expect(b,"clipped fill","..00.000.",".00000.",0,0));
    fill.dwFillColor=0;
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_Blt(b,&to,a,&from,0,NULL));
    CHECK(expect(b,"split clip","..01.112.",".00011.",0,0));
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
    OK(IDirectDrawSurface_Blt(b,&outside,a,&from,0,NULL));
    CHECK(expect(b,"negative origin","..12.2...",".001...",0,0));
    OK(IDirectDrawSurface_Blt(b,NULL,a,NULL,0,NULL));
    CHECK(expect(b,"clipped copy","..23.567.",".12345.",0,0));
    if (project) {
        // The first strip overwrites x=3, a source pixel for the second strip.
        CHECK(seed(b));
        RECT offset={3,0,9,7},orig={0,0,6,7};
        OK(IDirectDrawSurface_Blt(b,&offset,b,&orig,0,NULL));
        CHECK(expect(b,"clipped self-copy","...0.234.",".12345.",0,1));

        struct { RGNDATAHEADER header; RECT r[9]; } grid={
            .header={sizeof(RGNDATAHEADER),RDH_RECTANGLES,9,9*sizeof(RECT),{0,0,9,7}}
        };
        for (int y=0;y<3;y++) for (int x=0;x<3;x++)
            grid.r[3*y+x]=(RECT){x*4,y*3,x*4+1,y*3+1};
        OK(IDirectDrawClipper_SetClipList(clip,(RGNDATA *)&grid,0));
        CHECK(seed(b));
        fill.dwFillColor=1;
        OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fill));
        CHECK(expect(b,"nine clip rectangles","0...0...0","0..0..0",0,1));
    }
    OK(IDirectDrawClipper_SetClipList(clip,NULL,0));
    CHECK(IDirectDrawSurface_Blt(b,NULL,a,NULL,0,NULL)==DDERR_NOCLIPLIST);
    OK(IDirectDrawSurface_SetClipper(b,NULL));
    OK(IDirectDrawSurface_Blt(a,&to,a,&from,DDBLT_WAIT,NULL));
    CHECK(expect(a,"overlapping self-stretch",".0001122.",".00011.",0,1));
    return 1;
}

int test_stretch(IDirectDraw *dd,int project) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
                     .dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *a=NULL,*b=NULL;
    IDirectDrawClipper *clip=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    OK(IDirectDraw_CreateClipper(dd,0,&clip,NULL));
    int passed=stretch_cases(a,b,clip,project);
    IDirectDrawSurface_Release(a);
    IDirectDrawSurface_Release(b);
    IDirectDrawClipper_Release(clip);
    return passed;
}
