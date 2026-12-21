#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL packed %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL packed %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

enum { W=17,H=5 };

static WORD sample(int i,int six) {
    return ((i&31)<<(10+six)) | ((i&(six?63:31))<<5) | (31-(i&31));
}

static DWORD expanded(int x,int y,int bits) {
    if (bits==24) return ((200-x-y)<<16)|((32+y)<<8)|(x+1);
    int i=y*W+x;
    unsigned r=i&31,maxGreen=bits==16?63:31,g=i&maxGreen,b=31-r;
    return (((r*255+15)/31)<<16) | (((g*255+maxGreen/2)/maxGreen)<<8) | ((b*255+15)/31);
}

static int packed_dc(IDirectDraw *dd,IDirectDrawSurface *surface,int bits,int project) {
    IDirectDrawSurface *writer=surface;
    if (project) OK(IDirectDraw_DuplicateSurface(dd,surface,&writer));
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=bits==24 ? 0xff0000 : bits==16 ? 0xf800 : 0x7c00;
    OK(IDirectDrawSurface_Blt(surface,NULL,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    HDC dc;
    OK(IDirectDrawSurface_GetDC(writer,&dc));
    CHECK(GetPixel(dc,0,0)==RGB(255,0,0) && GetPixel(dc,W-1,H-1)==RGB(255,0,0));
    CHECK(SetPixelV(dc,W-1,H-1,RGB(0,255,0)));
    OK(IDirectDrawSurface_ReleaseDC(writer,dc));
    if (project) CHECK(IDirectDrawSurface_Release(writer)==0);
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        BYTE *row=(BYTE *)l.lpSurface+y*l.lPitch;
        DWORD color=bits==24 ? (DWORD)(row[x*3]|(row[x*3+1]<<8)|(row[x*3+2]<<16)) : ((WORD *)row)[x];
        DWORD green=bits==24 ? 0x00ff00 : bits==16 ? 0x07e0 : 0x03e0;
        CHECK(color==(x==W-1 && y==H-1 ? green : fx.dwFillColor));
    }
    OK(IDirectDrawSurface_Unlock(surface,NULL));
    printf("PASS %d-bit DC colors and last padded pixel\n",bits);
    return 1;
}

static int mixed(IDirectDraw *dd,IDirectDrawSurface *src,int bits,int project) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *dst=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&dst,NULL));
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Blt(dst,NULL,src,NULL,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(dst,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        DWORD actual=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
        CHECK(actual==expanded(x,y,bits));
    }
    OK(IDirectDrawSurface_Unlock(dst,NULL));
    RECT from={1,1,5,3},to={3,1,11,5};
    DDBLTFX fx={.dwSize=sizeof fx};
    DWORD key=bits==24?expanded(2,1,bits):sample(W+2,bits==16);
    fx.ddckSrcColorkey=(DDCOLORKEY){key,key};
    OK(IDirectDrawSurface_Blt(dst,&to,src,&from,DDBLT_WAIT|DDBLT_KEYSRCOVERRIDE,&fx));
    OK(IDirectDrawSurface_Lock(dst,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    int mismatches=0;
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        DWORD actual=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
        DWORD expected=expanded(x,y,bits);
        if (x>=3 && x<11 && y>=1) {
            int u=1+(x-3)/2,v=1+(y-1)/2;
            if (u!=2 || v!=1) expected=expanded(u,v,bits);
        }
        if (actual!=expected) {
            CHECK(!project && bits!=24 && x>=5 && x<=6 && y>=1 && y<=2 &&
                  actual==expanded(2,1,bits));
            mismatches++;
        }
    }
    OK(IDirectDrawSurface_Unlock(dst,NULL));
    if (mismatches) {
        CHECK(mismatches==4);
        printf("DIVERGENCE builtin %d-bit key copied all four transparent samples\n",bits);
    } else printf("PASS %d-bit source key before conversion\n",bits);
    printf("PASS %d-bit to XRGB32 conversion 85 pixels\n",bits);
    IDirectDrawSurface_Release(dst);
    return 1;
}

static int test_format(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project,int six) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,
                     .dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    DDPIXELFORMAT *p=&d.ddpfPixelFormat;
    p->dwSize=sizeof *p;
    p->dwFlags=DDPF_RGB;
    p->dwRGBBitCount=16;
    p->dwRBitMask=six?0xf800:0x7c00;
    p->dwGBitMask=six?0x07e0:0x03e0;
    p->dwBBitMask=31;
    IDirectDrawSurface *a=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WRITEONLY|DDLOCK_WAIT,NULL));
    DDPIXELFORMAT fmt=l.ddpfPixelFormat;
    printf("RGB%d pitch=%ld bits=%lu masks=%04lx/%04lx/%04lx\n",six?565:555,l.lPitch,
           fmt.dwRGBBitCount,fmt.dwRBitMask,fmt.dwGBitMask,fmt.dwBBitMask);
    CHECK(l.lPitch==40 && fmt.dwFlags==DDPF_RGB && fmt.dwRGBBitCount==16);
    CHECK(fmt.dwRBitMask==p->dwRBitMask && fmt.dwGBitMask==p->dwGBitMask && fmt.dwBBitMask==31);
    for (int y=0;y<H;y++) for (int x=0;x<W;x++)
        ((WORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]=sample(y*W+x,six);
    OK(IDirectDrawSurface_Unlock(a,l.lpSurface));
    RECT part={3,2,10,4};
    OK(IDirectDrawSurface_Lock(a,&part,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    CHECK(l.lPitch==40 && *(WORD *)l.lpSurface==sample(2*W+3,six));
    OK(IDirectDrawSurface_Unlock(a,l.lpSurface));
    POINT origin={0};
    CHECK(ClientToScreen(win,&origin));
    RECT dst={0,0,W,H};
    OffsetRect(&dst,origin.x,origin.y);
    OK(IDirectDrawSurface_Blt(primary,&dst,a,NULL,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(primary,&dst,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    int errors=0;
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        DWORD expected=expanded(x,y,six?16:15);
        DWORD actual=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
        if (actual!=expected && errors++<3) printf("pixel %d %06lx expected %06lx\n",y*W+x,actual,expected);
    }
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    printf("RGB%d mismatches=%d\n",six?565:555,errors);
    CHECK(!errors);
    CHECK(mixed(dd,a,six?16:15,project));
    IDirectDrawSurface *b=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    DDBLTFX fill={.dwSize=sizeof fill};
    fill.dwFillColor=0x1234;
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fill));
    DDCOLORKEY key={sample(1,six),sample(1,six)};
    OK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_BltFast(b,0,0,a,NULL,DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY));
    RECT source={3,1,6,3},target={2,2,8,4};
    OK(IDirectDrawSurface_Blt(b,&target,a,&source,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        WORD expected=sample(y*W+x,six);
        if (expected==key.dwColorSpaceLowValue) expected=0x1234;
        if (x>=2 && x<8 && y>=2 && y<4) expected=sample((y-1)*W+3+(x-2)/2,six);
        CHECK(((WORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]==expected);
    }
    OK(IDirectDrawSurface_Unlock(b,l.lpSurface));
    printf("PASS RGB%d fill, key and stretch\n",six?565:555);
    if (project) {
        IDirectDrawSurface *other=NULL;
        p->dwGBitMask=0x07c0;
        CHECK(IDirectDraw_CreateSurface(dd,&d,&other,NULL)==DDERR_INVALIDPIXELFORMAT && !other);
        p->dwRBitMask=six?0x7c00:0xf800;
        p->dwGBitMask=six?0x03e0:0x07e0;
        OK(IDirectDraw_CreateSurface(dd,&d,&other,NULL));
        CHECK(IDirectDrawSurface_Blt(other,NULL,a,NULL,DDBLT_WAIT,NULL)==DDERR_UNSUPPORTED);
        IDirectDrawSurface_Release(other);
    }
    CHECK(packed_dc(dd,b,six?16:15,project));
    IDirectDrawSurface_Release(b);
    IDirectDrawSurface_Release(a);
    return 1;
}

static int test_bgr(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,
                     .dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    DDPIXELFORMAT *p=&d.ddpfPixelFormat;
    p->dwSize=sizeof *p;
    p->dwFlags=DDPF_RGB;
    p->dwRGBBitCount=24;
    p->dwRBitMask=0xff0000;
    p->dwGBitMask=0xff00;
    p->dwBBitMask=0xff;
    IDirectDrawSurface *a=NULL,*b=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(a,NULL,&l,DDLOCK_WRITEONLY|DDLOCK_WAIT,NULL));
    printf("BGR24 pitch=%ld bits=%lu\n",l.lPitch,l.ddpfPixelFormat.dwRGBBitCount);
    CHECK(l.lPitch==56 && l.ddpfPixelFormat.dwRGBBitCount==24);
    CHECK(l.ddpfPixelFormat.dwRBitMask==0xff0000 && l.ddpfPixelFormat.dwGBitMask==0xff00 &&
          l.ddpfPixelFormat.dwBBitMask==0xff);
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        BYTE *v=(BYTE *)l.lpSurface+y*l.lPitch+x*3;
        v[0]=x+1; v[1]=y+32; v[2]=200-x-y;
    }
    OK(IDirectDrawSurface_Unlock(a,l.lpSurface));
    CHECK(mixed(dd,a,24,project));
    RECT part={1,1,W,H};
    OK(IDirectDrawSurface_Lock(a,&part,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    BYTE *v=l.lpSurface;
    CHECK(v[0]==2 && v[1]==33 && v[2]==198);
    OK(IDirectDrawSurface_Unlock(a,l.lpSurface));
    DDBLTFX fill={.dwSize=sizeof fill};
    fill.dwFillColor=0x123456;
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fill));
    DDCOLORKEY key={0xc62102,0xc62102};
    OK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_BltFast(b,1,1,a,&part,DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY));
    POINT origin={0};
    CHECK(ClientToScreen(win,&origin));
    RECT dst={0,0,W,H};
    OffsetRect(&dst,origin.x,origin.y);
    OK(IDirectDrawSurface_Blt(primary,&dst,b,NULL,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(primary,&dst,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        DWORD color=((200-x-y)<<16)|((32+y)<<8)|(x+1);
        if (!x || !y || (x==1 && y==1)) color=0x123456;
        DWORD actual=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
        if (actual!=color) printf("BGR24 %d,%d %06lx expected %06lx\n",x,y,actual,color);
        CHECK(actual==color);
    }
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    RECT from={2,1,6,3},to={3,1,11,5};
    OK(IDirectDrawSurface_Blt(b,&to,a,&from,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Blt(a,&to,a,&from,DDBLT_WAIT,NULL));
    for (int self=0;self<2;self++) {
        IDirectDrawSurface *surface=self?a:b;
        OK(IDirectDrawSurface_Lock(surface,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
        for (int y=1;y<5;y++) for (int x=3;x<11;x++) {
            int sx=2+(x-3)/2, sy=1+(y-1)/2;
            BYTE *c=(BYTE *)l.lpSurface+y*l.lPitch+x*3;
            CHECK(c[0]==sx+1 && c[1]==sy+32 && c[2]==200-sx-sy);
        }
        OK(IDirectDrawSurface_Unlock(surface,l.lpSurface));
    }
    puts("PASS BGR24 padded stretch and self-overlap");
    CHECK(packed_dc(dd,b,24,project));
    IDirectDrawSurface_Release(b);
    IDirectDrawSurface_Release(a);
    puts("PASS BGR24 fill, keyed crop and 85 primary pixels");
    return 1;
}

int test_packed(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project) {
    return test_format(win,dd,primary,project,0) && test_format(win,dd,primary,project,1)
        && test_bgr(win,dd,primary,project);
}
