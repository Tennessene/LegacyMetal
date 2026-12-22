#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL loose %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL loose %d %s %08lx\n",__LINE__,#e,(unsigned long)hr); return 0; } } while (0)

static DWORD *row(const DDSURFACEDESC *l,int y) { return (DWORD *)((BYTE *)l->lpSurface+y*l->lPitch); }

// Separate rectangles of one surface can be locked together and released in any order.
static int several_locks(IDirectDraw *dd) {
    enum { W=16, H=12 };
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *s=NULL,*twin=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&s,NULL));
    OK(IDirectDraw_DuplicateSurface(dd,s,&twin));
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x99};
    OK(IDirectDrawSurface_Blt(s,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    // Neighbors may touch. The third sits apart from both.
    RECT r[3]={{1,1,5,4},{5,1,9,4},{2,6,12,11}},over={4,3,6,7},outside={10,1,W+1,3};
    DDSURFACEDESC l[3],x={.dwSize=sizeof x};
    for (int i=0;i<3;i++) {
        l[i]=(DDSURFACEDESC){.dwSize=sizeof x};
        OK(IDirectDrawSurface_Lock(s,&r[i],&l[i],DDLOCK_WAIT,NULL));
    }
    CHECK(l[1].lpSurface==(BYTE *)l[0].lpSurface+16);
    CHECK(IDirectDrawSurface_Lock(s,&over,&x,0,NULL)==DDERR_SURFACEBUSY);
    CHECK(IDirectDrawSurface_Lock(s,NULL,&x,0,NULL)==DDERR_SURFACEBUSY);
    CHECK(IDirectDrawSurface_Lock(s,&outside,&x,0,NULL)==DDERR_INVALIDRECT);
    RECT corner={14,0,16,1};
    CHECK(IDirectDrawSurface_Lock(twin,&corner,&x,0,NULL)==DDERR_SURFACEBUSY);
    HDC dc=NULL;
    CHECK(IDirectDrawSurface_GetDC(s,&dc)==DDERR_SURFACEBUSY && !dc);
    // Several locks need to be told apart.
    CHECK(IDirectDrawSurface_Unlock(s,NULL)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_Unlock(s,(BYTE *)l[0].lpSurface+4)==DDERR_INVALIDPARAMS);
    for (int i=0;i<3;i++)
        for (int v=0;v<r[i].bottom-r[i].top;v++) for (int u=0;u<r[i].right-r[i].left;u++) row(&l[i],v)[u]=(i+1)<<16|v<<8|u;
    OK(IDirectDrawSurface_Unlock(s,l[1].lpSurface));
    CHECK(IDirectDrawSurface_Unlock(s,l[1].lpSurface)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDrawSurface_Blt(s,NULL,NULL,NULL,DDBLT_COLORFILL,&fx)==DDERR_SURFACEBUSY);
    // A released rectangle is free again while the others stay held.
    OK(IDirectDrawSurface_Lock(s,&r[1],&x,DDLOCK_READONLY,NULL));
    CHECK(*row(&x,2)==(2<<16|2<<8));
    OK(IDirectDrawSurface_Unlock(s,x.lpSurface));
    OK(IDirectDrawSurface_Unlock(s,l[0].lpSurface));
    OK(IDirectDrawSurface_Unlock(s,NULL)); // Only one is left.
    CHECK(IDirectDrawSurface_Unlock(s,NULL)==DDERR_NOTLOCKED);
    OK(IDirectDrawSurface_Lock(twin,NULL,&x,DDLOCK_READONLY,NULL));
    for (int v=0;v<H;v++) for (int u=0;u<W;u++) {
        DWORD expected=0x99;
        for (int i=0;i<3;i++) if (PtInRect(&r[i],(POINT){u,v})) expected=(i+1)<<16|(v-r[i].top)<<8|(u-r[i].left);
        CHECK(row(&x,v)[u]==expected);
    }
    OK(IDirectDrawSurface_Unlock(twin,NULL));
    IDirectDrawSurface_Release(twin);
    CHECK(IDirectDrawSurface_Release(s)==0);
    puts("PASS several locks on one surface");
    return 1;
}

// Creation options and blit effects that many games use.
int test_effects(IDirectDraw *dd) {
    CHECK(several_locks(dd));
    enum { W=7, H=5 };
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_CKSRCBLT|DDSD_BACKBUFFERCOUNT,.dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_SYSTEMMEMORY; // No stated purpose
    d.ddckCKSrcBlt=(DDCOLORKEY){0x30002,0x30002};
    IDirectDrawSurface *a=NULL,*b=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    d.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT;
    d.dwWidth=2*W;
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    DDCOLORKEY key={0};
    OK(IDirectDrawSurface_GetColorKey(a,DDCKEY_SRCBLT,&key));
    CHECK(key.dwColorSpaceLowValue==0x30002);
    DDSCAPS caps={0};
    OK(IDirectDrawSurface_GetCaps(a,&caps));
    CHECK(caps.dwCaps==(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY));
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) row(&l,y)[x]=x<<16|y;
    OK(IDirectDrawSurface_Unlock(a,NULL));
    DDBLTFX fx={.dwSize=sizeof fx};
    RECT from={1,1,6,4},to={2,1,7,4};
    for (DWORD how=1;how<4;how++) for (int keyed=0;keyed<2;keyed++) {
        fx.dwROP=WHITENESS;
        OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_ROP|DDBLT_WAIT,&fx));
        fx.dwDDFX=(how&1 ? DDBLTFX_MIRRORLEFTRIGHT : 0)|(how&2 ? DDBLTFX_MIRRORUPDOWN : 0)|DDBLTFX_NOTEARING;
        fx.dwROP=SRCCOPY;
        OK(IDirectDrawSurface_Blt(b,&to,a,&from,DDBLT_WAIT|DDBLT_DDFX|DDBLT_ROP|(keyed ? DDBLT_KEYSRC : 0),&fx));
        OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
        for (int y=0;y<H;y++) for (int x=0;x<2*W;x++) {
            DWORD expected=0xffffff;
            if (x>=2 && x<7 && y>=1 && y<4) {
                int u=how&1 ? 5-(x-2) : x-1, v=how&2 ? 3-(y-1) : y;
                DWORD c=u<<16|v;
                if (!keyed || c!=0x30002) expected=c;
            }
            CHECK((row(&l,y)[x]&0xffffff)==expected);
        }
        OK(IDirectDrawSurface_Unlock(b,NULL));
    }
    // Mirroring a surface onto itself reads the original pixels.
    fx.dwDDFX=DDBLTFX_MIRRORLEFTRIGHT;
    OK(IDirectDrawSurface_Blt(a,NULL,a,NULL,DDBLT_DDFX,&fx));
    OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) CHECK(row(&l,y)[x]==(DWORD)((W-1-x)<<16|y));
    OK(IDirectDrawSurface_Unlock(a,NULL));
    fx.dwROP=BLACKNESS;
    OK(IDirectDrawSurface_Blt(a,NULL,NULL,NULL,DDBLT_ROP,&fx));
    OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_READONLY,NULL));
    CHECK(!row(&l,H-1)[W-1]);
    OK(IDirectDrawSurface_Unlock(a,NULL));
    fx.dwROP=PATINVERT;
    CHECK(IDirectDrawSurface_Blt(a,NULL,b,NULL,DDBLT_ROP,&fx)==DDERR_NORASTEROPHW);
    IDirectDrawSurface_Release(a);
    IDirectDrawSurface_Release(b);

    // An indexed sprite keeps its palette and index key while mirrored.
    PALETTEENTRY table[256]={{0}};
    for (int i=0;i<256;i++) table[i]=(PALETTEENTRY){(BYTE)i,(BYTE)(255-i),7,0};
    IDirectDrawPalette *palette=NULL;
    OK(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256|DDPCAPS_INITIALIZE|DDPCAPS_PRIMARYSURFACE|DDPCAPS_VSYNC,table,&palette,NULL));
    d.dwFlags|=DDSD_PIXELFORMAT;
    d.dwWidth=3;
    d.dwHeight=1;
    d.ddpfPixelFormat=(DDPIXELFORMAT){.dwSize=sizeof(DDPIXELFORMAT),.dwFlags=DDPF_RGB|DDPF_PALETTEINDEXED8,.dwRGBBitCount=8};
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    d.dwFlags&=~DDSD_PIXELFORMAT;
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    OK(IDirectDrawSurface_SetPalette(a,palette));
    OK(IDirectDrawSurface_Lock(a,NULL,&l,0,NULL));
    memcpy(l.lpSurface,"\x05\x09\x20",3);
    OK(IDirectDrawSurface_Unlock(a,NULL));
    key.dwColorSpaceLowValue=key.dwColorSpaceHighValue=9;
    OK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_Blt(b,NULL,a,NULL,DDBLT_DDFX|DDBLT_KEYSRC,&fx));
    OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
    CHECK(row(&l,0)[0]==0x20df07 && !row(&l,0)[1] && row(&l,0)[2]==0x05fa07);
    OK(IDirectDrawSurface_Unlock(b,NULL));
    IDirectDrawSurface_Release(a);
    IDirectDrawSurface_Release(b);
    CHECK(IDirectDrawPalette_Release(palette)==0);

    // Five back buffers rotate in order.
    d=(DDSURFACEDESC){.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_BACKBUFFERCOUNT,.dwWidth=2,.dwHeight=2,.dwBackBufferCount=5};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY|DDSCAPS_FLIP|DDSCAPS_COMPLEX;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    DDSCAPS back={DDSCAPS_BACKBUFFER};
    OK(IDirectDrawSurface_GetAttachedSurface(a,&back,&b));
    for (DWORD i=1;i<=12;i++) {
        fx.dwFillColor=i;
        OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
        OK(IDirectDrawSurface_Flip(a,NULL,DDFLIP_WAIT));
        OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_READONLY,NULL));
        CHECK(row(&l,1)[1]==i);
        OK(IDirectDrawSurface_Unlock(a,NULL));
        OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY,NULL));
        CHECK(row(&l,0)[0]==(i>5 ? i-5 : 0));
        OK(IDirectDrawSurface_Unlock(b,NULL));
    }
    IDirectDrawSurface_Release(b);
    IDirectDrawSurface_Release(a);
    puts("PASS mirrored blits, raster operations and creation options");
    return 1;
}

// Two parts of the client and one reaching outside it, all locked together.
static int desktop_locks(IDirectDrawSurface *primary,DWORD *expected,int W,int H,int X,int Y) {
    RECT r[3]={{X+30,Y+20,X+38,Y+26},{X+38,Y+20,X+44,Y+26},{X-3,Y+40,X+5,Y+44}},over={X+36,Y+22,X+40,Y+24};
    DDSURFACEDESC l[3],x={.dwSize=sizeof x};
    for (int i=0;i<3;i++) {
        l[i]=(DDSURFACEDESC){.dwSize=sizeof x};
        OK(IDirectDrawSurface_Lock(primary,&r[i],&l[i],DDLOCK_WAIT,NULL));
    }
    CHECK(IDirectDrawSurface_Lock(primary,&over,&x,0,NULL)==DDERR_SURFACEBUSY);
    CHECK(IDirectDrawSurface_Unlock(primary,NULL)==DDERR_INVALIDPARAMS);
    for (int i=0;i<3;i++) for (int y=0;y<r[i].bottom-r[i].top;y++) for (int c=0;c<r[i].right-r[i].left;c++) {
        int px=r[i].left-X+c,py=r[i].top-Y+y;
        if (px>=0) {
            CHECK((row(&l[i],y)[c]&0xffffff)==expected[py*W+px]);
            if ((c+y)%2) expected[py*W+px]=0x101010*(i+1)+c;
        }
        if ((c+y)%2) row(&l[i],y)[c]=0x101010*(i+1)+c;
    }
    OK(IDirectDrawSurface_Unlock(primary,l[1].lpSurface));
    OK(IDirectDrawSurface_Unlock(primary,l[0].lpSurface));
    OK(IDirectDrawSurface_Unlock(primary,NULL));
    CHECK(IDirectDrawSurface_Unlock(primary,NULL)==DDERR_NOTLOCKED);
    RECT all={X,Y,X+W,Y+H};
    OK(IDirectDrawSurface_Lock(primary,&all,&x,DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int c=0;c<W;c++) CHECK((row(&x,y)[c]&0xffffff)==expected[y*W+c]);
    OK(IDirectDrawSurface_Unlock(primary,NULL));
    puts("PASS several desktop locks");
    return 1;
}

// Controls inside a clipped client stay visible. The host logs the shape it shows.
static int child_windows(HWND win,IDirectDrawSurface *primary) {
    LONG style=GetWindowLongW(win,GWL_STYLE);
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x335577};
    HWND button=CreateWindowA("BUTTON","child",WS_CHILD|WS_VISIBLE,40,30,90,20,win,NULL,NULL,NULL);
    CHECK(button);
    puts("child without clipping");
    OK(IDirectDrawSurface_Blt(primary,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    SetWindowLongW(win,GWL_STYLE,style|WS_CLIPCHILDREN);
    puts("child clipped");
    for (int i=0;i<2;i++) OK(IDirectDrawSurface_Blt(primary,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    SetWindowPos(button,NULL,0,0,90,20,SWP_NOZORDER|SWP_NOACTIVATE);
    puts("child moved");
    OK(IDirectDrawSurface_Blt(primary,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    DestroyWindow(button);
    puts("child gone");
    for (int i=0;i<2;i++) OK(IDirectDrawSurface_Blt(primary,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    SetWindowLongW(win,GWL_STYLE,style);
    puts("PASS child windows");
    return 1;
}

// Draw at desktop positions without a clipper, as many windowed programs do.
int test_unclipped(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,IDirectDrawClipper *clipper) {
    RECT client;
    POINT origin={0};
    CHECK(GetClientRect(win,&client) && ClientToScreen(win,&origin));
    const int W=client.right,H=client.bottom,X=origin.x,Y=origin.y;
    DWORD *expected=calloc(W*H,sizeof *expected);
    CHECK(expected);
    OK(IDirectDrawSurface_SetClipper(primary,NULL));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=6,.dwHeight=4},l={.dwSize=sizeof l};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *s=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&s,NULL));
    OK(IDirectDrawSurface_Lock(s,NULL,&l,0,NULL));
    for (int y=0;y<4;y++) for (int x=0;x<6;x++) row(&l,y)[x]=0x400000+0x100*x+y;
    OK(IDirectDrawSurface_Unlock(s,NULL));
    // A fill of the whole desktop reaches the whole client.
    DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x2b3c4d};
    OK(IDirectDrawSurface_Blt(primary,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    for (int i=0;i<W*H;i++) expected[i]=0x2b3c4d;
    OK(IDirectDrawSurface_BltFast(primary,X+9,Y+5,s,NULL,DDBLTFAST_WAIT));
    for (int y=0;y<4;y++) for (int x=0;x<6;x++) expected[(y+5)*W+x+9]=0x400000+0x100*x+y;
    // Partly outside the client, on the left.
    // Naming the plain copy operation must not change anything.
    RECT left={X-2,Y+12,X+4,Y+16};
    fx.dwROP=SRCCOPY;
    OK(IDirectDrawSurface_Blt(primary,&left,s,NULL,DDBLT_WAIT|DDBLT_ROP,&fx));
    for (int y=0;y<4;y++) for (int x=2;x<6;x++) expected[(y+12)*W+x-2]=0x400000+0x100*x+y;
    CHECK(IDirectDrawSurface_BltFast(primary,GetSystemMetrics(SM_CXSCREEN)-3,Y,s,NULL,0)==DDERR_INVALIDRECT);

    // Raster operations read the desktop. Inverting twice restores it.
    RECT spot={X+20,Y+5,X+26,Y+9};
    fx.dwROP=SRCINVERT;
    OK(IDirectDrawSurface_Blt(primary,&spot,s,NULL,DDBLT_WAIT|DDBLT_ROP,&fx));
    for (int y=0;y<4;y++) for (int x=0;x<6;x++) expected[(y+5)*W+x+20]^=0x400000+0x100*x+y;

    // Lock the whole desktop, read what was drawn and change two pixels.
    OK(IDirectDrawSurface_Lock(primary,NULL,&l,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL));
    CHECK(l.lPitch==GetSystemMetrics(SM_CXSCREEN)*4 && l.dwHeight==(DWORD)GetSystemMetrics(SM_CYSCREEN));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) CHECK((row(&l,Y+y)[X+x]&0xffffff)==expected[y*W+x]);
    row(&l,Y+3)[X+4]=expected[3*W+4]=0xfedcba;
    row(&l,Y+H-1)[X+W-1]=expected[H*W-1]=0x0a0b0c;
    CHECK(IDirectDrawSurface_BltFast(primary,X,Y,s,NULL,0)==DDERR_SURFACEBUSY);
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    CHECK(IDirectDrawSurface_Unlock(primary,NULL)==DDERR_NOTLOCKED);
    // A rectangle entirely outside the window has nothing to show.
    RECT away={0,0,X>8 ? 8 : 1,8};
    if (away.right<=X) {
        OK(IDirectDrawSurface_Lock(primary,&away,&l,0,NULL));
        row(&l,0)[0]=0xffffff;
        OK(IDirectDrawSurface_Unlock(primary,NULL));
    }
    RECT all={X,Y,X+W,Y+H};
    OK(IDirectDrawSurface_Lock(primary,&all,&l,DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) CHECK((row(&l,y)[x]&0xffffff)==expected[y*W+x]);
    OK(IDirectDrawSurface_Unlock(primary,NULL));
    CHECK(desktop_locks(primary,expected,W,H,X,Y));
    IDirectDrawSurface_Release(s);
    free(expected);
    CHECK(child_windows(win,primary));
    OK(IDirectDrawSurface_SetClipper(primary,clipper));
    puts("PASS desktop drawing and locks without a clipper");
    return 1;
}
