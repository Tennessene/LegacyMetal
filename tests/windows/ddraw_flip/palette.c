#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL palette %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL palette %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

enum { W=13, H=5 };
static BYTE index_at(int x,int y) {
    const BYTE indices[]={0,1,2,3,4,255};
    return indices[(x+y)%6];
}

static int indices(IDirectDrawSurface *surface,int initialize) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    DWORD mode=initialize ? DDLOCK_WRITEONLY : DDLOCK_READONLY;
    OK(IDirectDrawSurface_Lock(surface,NULL,&l,mode|DDLOCK_WAIT,NULL));
    CHECK(l.lPitch==16 && l.ddpfPixelFormat.dwRGBBitCount==8);
    CHECK(l.ddpfPixelFormat.dwFlags==(DDPF_PALETTEINDEXED8|DDPF_RGB));
    for (int y=0;y<H;y++) {
        BYTE *row=(BYTE *)l.lpSurface+y*l.lPitch;
        for (int x=0;x<W;x++) {
            if (initialize) row[x]=index_at(x,y);
            else CHECK(row[x]==index_at(x,y));
        }
    }
    OK(IDirectDrawSurface_Unlock(surface,l.lpSurface));
    printf("PASS palette %s pitch=%ld\n",initialize?"initial indices":"unchanged indices",l.lPitch);
    return 1;
}

static DWORD rgb(PALETTEENTRY entry) {
    return ((DWORD)entry.peRed<<16)|((DWORD)entry.peGreen<<8)|entry.peBlue;
}

static int read_colors(IDirectDrawSurface *primary, RECT r, DWORD *pixels) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(primary,&r,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++)
        pixels[y*W+x]=((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff;
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    return 1;
}

static int colors(IDirectDrawSurface *primary, RECT r, const PALETTEENTRY *table,
                  const DWORD *baseline,int project) {
    DWORD actual[W*H];
    CHECK(read_colors(primary,r,actual));
    if (!project && !memcmp(actual,baseline,sizeof actual)) {
        puts("DIVERGENCE builtin indexed blit left primary unchanged");
        return 1;
    }
    for (int y=0;y<H;y++) for (int x=0;x<W;x++)
        CHECK(actual[y*W+x]==rgb(table[index_at(x,y)]));
    printf("PASS palette RGB %d pixels entries=%06lx,%06lx\n",W*H,rgb(table[2]),rgb(table[3]));
    return 1;
}

static int indexed_duplicate(IDirectDraw *dd,IDirectDrawSurface *primary,RECT full,
                             IDirectDrawSurface *a,IDirectDrawSurface *converted,
                             IDirectDrawPalette *original,const PALETTEENTRY *table) {
    IDirectDrawSurface *alias=NULL;
    IDirectDrawPalette *other=NULL,*attached=NULL;
    PALETTEENTRY alt[256];
    for (int i=0;i<256;i++) alt[i]=(PALETTEENTRY){41,(BYTE)(19+i),70,0};
    OK(IDirectDraw_DuplicateSurface(dd,a,&alias));
    OK(IDirectDrawSurface_GetPalette(alias,&attached));
    CHECK(attached==original);
    IDirectDrawPalette_Release(attached);
    OK(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256,alt,&other,NULL));
    OK(IDirectDrawSurface_SetPalette(alias,other));
    OK(IDirectDrawSurface_GetPalette(a,&attached));
    CHECK(attached==original);
    IDirectDrawPalette_Release(attached);

    RECT area={0,0,W,H},one={0,0,1,1};
    DWORD actual[W*H];
    BYTE first=0;
    for (int pass=0;pass<3;pass++) {
        IDirectDrawSurface *src=pass==1 ? a : alias;
        const PALETTEENTRY *colors=pass==1 ? table : alt;
        OK(IDirectDrawSurface_Blt(converted,NULL,src,NULL,DDBLT_WAIT,NULL));
        CHECK(read_colors(converted,area,actual));
        for (int y=0;y<H;y++) for (int x=0;x<W;x++)
            CHECK(actual[y*W+x]==rgb(colors[x||y ? index_at(x,y) : first]));
        OK(IDirectDrawSurface_Blt(primary,&full,src,NULL,DDBLT_WAIT,NULL));
        HDC dc=NULL;
        OK(IDirectDrawSurface_GetDC(src,&dc));
        PALETTEENTRY c=colors[first];
        CHECK(GetPixel(dc,0,0)==RGB(c.peRed,c.peGreen,c.peBlue));
        first=pass==0 ? 2 : pass==1 ? 3 : 0;
        c=colors[first];
        CHECK(SetPixelV(dc,0,0,RGB(c.peRed,c.peGreen,c.peBlue)));
        OK(IDirectDrawSurface_ReleaseDC(src,dc));
        IDirectDrawSurface *peer=src==a ? alias : a;
        DDSURFACEDESC l={.dwSize=sizeof l};
        OK(IDirectDrawSurface_Lock(peer,&one,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
        CHECK(*(BYTE *)l.lpSurface==first);
        OK(IDirectDrawSurface_Unlock(peer,l.lpSurface));
    }
    OK(IDirectDrawSurface_SetPalette(alias,NULL));
    CHECK(IDirectDrawSurface_Blt(converted,NULL,alias,NULL,0,NULL)==DDERR_NOPALETTEATTACHED);
    OK(IDirectDrawSurface_Blt(converted,NULL,a,NULL,0,NULL));
    CHECK(IDirectDrawPalette_Release(other)==0);
    CHECK(IDirectDrawSurface_Release(alias)==0);
    puts("PASS indexed duplicate independent palettes, alternating DC writes and XRGB32 conversion");
    return 1;
}

static int exercise(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,IDirectDrawSurface *a,
                    IDirectDrawSurface *b,int project) {
    PALETTEENTRY table[256],read[256];
    for (int i=0;i<256;i++) table[i]=(PALETTEENTRY){(BYTE)i,29,30,0};
    IDirectDrawPalette *pal=NULL,*got=NULL;
    CHECK(IDirectDrawSurface_GetPalette(a,&got)==DDERR_NOPALETTEATTACHED);
    OK(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT,table,&pal,NULL));
    OK(IDirectDrawPalette_GetEntries(pal,0,0,256,read));
    CHECK(rgb(read[0])==0 && rgb(read[255])==0xffffff);
    CHECK(IDirectDrawPalette_Release(pal)==0);

    DWORD flags=DDPCAPS_8BIT|DDPCAPS_ALLOW256,caps=0;
    OK(IDirectDraw_CreatePalette(dd,flags,table,&pal,NULL));
    OK(IDirectDrawPalette_GetCaps(pal,&caps));
    CHECK(caps==flags);
    OK(IDirectDrawPalette_GetEntries(pal,0,0,256,read));
    CHECK(!memcmp(table,read,sizeof table));
    CHECK(IDirectDrawSurface_SetPalette(primary,pal)==DDERR_INVALIDPIXELFORMAT);
    OK(IDirectDrawSurface_SetPalette(a,pal));
    OK(IDirectDrawSurface_GetPalette(a,&got));
    CHECK(got==pal);
    CHECK(IDirectDrawPalette_Release(got)==2);
    if (project) {
        IUnknown *base=NULL;
        OK(IDirectDrawPalette_QueryInterface(pal,&IID_IUnknown,(void **)&base));
        CHECK(base==(IUnknown *)pal && IUnknown_Release(base)==2);
        CHECK(IDirectDrawPalette_SetEntries(pal,0,255,2,table)==DDERR_INVALIDPARAMS);
        CHECK(IDirectDrawPalette_GetEntries(pal,0,0xffffffff,1,read)==DDERR_INVALIDPARAMS);
    }
    CHECK(indices(a,1));
    RECT part={2,1,6,4};
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(a,&part,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    CHECK(*(BYTE *)l.lpSurface==index_at(2,1));
    OK(IDirectDrawSurface_Unlock(a,l.lpSurface));
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=77;
    OK(IDirectDrawSurface_Blt(b,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    DDCOLORKEY key={2,2};
    OK(IDirectDrawSurface_SetColorKey(a,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_BltFast(b,0,0,a,NULL,DDBLTFAST_WAIT|DDBLTFAST_SRCCOLORKEY));
    OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        BYTE index=index_at(x,y);
        CHECK(((BYTE *)l.lpSurface)[y*l.lPitch+x]==(index==2 ? 77 : index));
    }
    OK(IDirectDrawSurface_Unlock(b,l.lpSurface));
    puts("PASS palette index key and fill");

    RECT from={2,1,5,3},to={1,1,8,4};
    const int xs[]={2,2,2,3,3,4,4},ys[]={1,1,2};
    OK(IDirectDrawSurface_Blt(b,&to,a,&from,DDBLT_WAIT,NULL));
    OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
        BYTE i=index_at(x,y);
        BYTE expected=(i==2 ? 77 : i);
        if (x>=1 && x<8 && y>=1 && y<4) expected=index_at(xs[x-1],ys[y-1]);
        CHECK(((BYTE *)l.lpSurface)[y*l.lPitch+x]==expected);
    }
    OK(IDirectDrawSurface_Unlock(b,l.lpSurface));
    puts("PASS palette index stretch");

    POINT origin={0};
    CHECK(ClientToScreen(win,&origin));
    RECT dst={0,0,W,H};
    OffsetRect(&dst,origin.x,origin.y);
    DWORD baseline[W*H];
    CHECK(read_colors(primary,dst,baseline));
    OK(IDirectDrawSurface_Blt(primary,&dst,a,NULL,DDBLT_WAIT,NULL));
    CHECK(colors(primary,dst,table,baseline,project));
    PALETTEENTRY next[2]={{248,99,12,0},{16,154,232,0}};
    OK(IDirectDrawPalette_SetEntries(pal,0,2,2,next));
    memcpy(table+2,next,sizeof next);
    OK(IDirectDrawPalette_GetEntries(pal,0,0,256,read));
    CHECK(!memcmp(read,table,sizeof table));
    OK(IDirectDrawSurface_Blt(primary,&dst,a,NULL,DDBLT_WAIT,NULL));
    CHECK(colors(primary,dst,table,baseline,project));
    CHECK(indices(a,0));
    if (project) {
        DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
                         .dwWidth=W,.dwHeight=H};
        d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
        IDirectDrawSurface *rgbSurface=NULL;
        OK(IDirectDraw_CreateSurface(dd,&d,&rgbSurface,NULL));
        fx.dwFillColor=0x987654;
        OK(IDirectDrawSurface_Blt(rgbSurface,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
        OK(IDirectDrawSurface_BltFast(rgbSurface,0,0,a,NULL,DDBLTFAST_SRCCOLORKEY|DDBLTFAST_WAIT));
        DWORD result[W*H];
        RECT area={0,0,W,H};
        CHECK(read_colors(rgbSurface,area,result));
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
            BYTE index=index_at(x,y);
            CHECK(result[y*W+x]==(index==2 ? 0x987654 : rgb(table[index])));
        }
        puts("PASS indexed to XRGB32 keyed BltFast");
        RECT full;
        CHECK(GetClientRect(win,&full));
        OffsetRect(&full,origin.x,origin.y);
        OK(IDirectDrawSurface_Blt(primary,&full,a,NULL,DDBLT_WAIT,NULL));
        // A later palette edit cannot retroactively change a completed RGB blit.
        // Keep all four colors distinct so GDI maps each write to one index.
        PALETTEENTRY edit[2]={{119,18,204,0},{51,77,99,0}};
        OK(IDirectDrawPalette_SetEntries(pal,0,0,2,edit));
        RECT one={origin.x,origin.y,origin.x+1,origin.y+1};
        OK(IDirectDrawSurface_Lock(primary,&one,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
        CHECK((*(DWORD *)l.lpSurface&0xffffff)==rgb(table[0]));
        OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
        puts("PASS palette snapshot after full stretch");
        memcpy(table,edit,sizeof edit);
        CHECK(indexed_duplicate(dd,primary,full,a,rgbSurface,pal,table));
        IDirectDrawSurface_Release(rgbSurface);
    }
    OK(IDirectDrawSurface_SetPalette(b,pal));
    OK(IDirectDrawSurface_BltFast(b,0,0,a,NULL,DDBLTFAST_WAIT));
    HDC dc=NULL;
    for (int pass=0;pass<2;pass++) {
        PALETTEENTRY ink={(BYTE)(7+pass),119,212,0};
        OK(IDirectDrawPalette_SetEntries(pal,0,2,1,&ink));
        for (int i=0;i<2;i++) {
            IDirectDrawSurface *surface=i?b:a;
            OK(IDirectDrawSurface_GetDC(surface,&dc));
            RGBQUAD entry;
            CHECK(GetDIBColorTable(dc,2,1,&entry)==1);
            printf("indexed DC %d %d table=%u,%u,%u pixel=%06lx\n",pass,i,
                   entry.rgbRed,entry.rgbGreen,entry.rgbBlue,GetPixel(dc,2,0));
            CHECK(entry.rgbRed==ink.peRed && entry.rgbGreen==ink.peGreen && entry.rgbBlue==ink.peBlue);
            CHECK(GetPixel(dc,2,0)==RGB(ink.peRed,ink.peGreen,ink.peBlue));
            if (i) CHECK(SetPixelV(dc,W-1,H-1,RGB(ink.peRed,ink.peGreen,ink.peBlue)));
            OK(IDirectDrawSurface_ReleaseDC(surface,dc));
        }
        OK(IDirectDrawSurface_Lock(b,NULL,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
        CHECK(((BYTE *)l.lpSurface)[(H-1)*l.lPitch+W-1]==2);
        OK(IDirectDrawSurface_Unlock(b,NULL));
    }
    OK(IDirectDrawSurface_SetPalette(b,NULL));
    CHECK(indices(a,0));
    puts("PASS shared palette, indexed DC refresh and native index writes");
    OK(IDirectDrawSurface_SetPalette(a,NULL));
    CHECK(IDirectDrawSurface_GetPalette(a,&got)==DDERR_NOPALETTEATTACHED);
    CHECK(IDirectDrawPalette_Release(pal)==0);
    puts("PASS palette attachment and updates");
    return 1;
}

int test_palette(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,int project) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|DDSD_PIXELFORMAT,
                     .dwWidth=W,.dwHeight=H};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    d.ddpfPixelFormat.dwSize=sizeof(DDPIXELFORMAT);
    d.ddpfPixelFormat.dwFlags=DDPF_PALETTEINDEXED8|DDPF_RGB;
    d.ddpfPixelFormat.dwRGBBitCount=8;
    IDirectDrawSurface *a=NULL,*b=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&a,NULL));
    OK(IDirectDraw_CreateSurface(dd,&d,&b,NULL));
    int passed=exercise(win,dd,primary,a,b,project);
    IDirectDrawSurface_Release(a);
    IDirectDrawSurface_Release(b);
    return passed;
}
