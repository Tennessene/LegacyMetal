// Direct3D 7 of the project's ddraw.dll. With --control the runner's own one, whose differences are only listed.
#define COBJMACROS
#define DIRECT3D_VERSION 0x0700
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <math.h>
#include <stdio.h>
static int project=1, hidden;
static HWND win;
enum { W=64, H=48 };
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d %s\n",__LINE__,#x); return 0; } } while (0)
#define HR(x) do { HRESULT h_=(x); if (FAILED(h_)) { printf("FAIL line %d %s %08lx\n",__LINE__,#x,h_); return 0; } } while (0)
// What another implementation may answer differently
#define EXPECT(x) do { if (!(x)) { printf("%s line %d %s\n",project ? "FAIL" : "differs",__LINE__,#x); if (project) return 0; } } while (0)
typedef IDirectDrawSurface7 Surf;
static IDirectDraw7 *dd;
static IDirect3D7 *d3d;
static IDirect3DDevice7 *dev;
static Surf *target, *zbuffer;
static ULONG refs(void *o) { IUnknown_AddRef((IUnknown *)o); return IUnknown_Release((IUnknown *)o); }

static DDPIXELFORMAT color(DWORD bits,DWORD a,DWORD r,DWORD g,DWORD b) {
    DDPIXELFORMAT p={.dwSize=sizeof p,.dwFlags=DDPF_RGB|(a ? DDPF_ALPHAPIXELS : 0)};
    p.dwRGBBitCount=bits; p.dwRBitMask=r; p.dwGBitMask=g; p.dwBBitMask=b; p.dwRGBAlphaBitMask=a;
    return p;
}
static Surf *surface(DWORD caps,DWORD caps2,DWORD w,DWORD h,const DDPIXELFORMAT *f,DWORD levels) {
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|(f ? DDSD_PIXELFORMAT : 0)|(levels ? DDSD_MIPMAPCOUNT : 0),.dwWidth=w,.dwHeight=h};
    d.ddsCaps.dwCaps=caps;
    d.ddsCaps.dwCaps2=caps2;
    d.dwMipMapCount=levels;
    if (f) d.ddpfPixelFormat=*f;
    Surf *s=NULL;
    HRESULT hr=IDirectDraw7_CreateSurface(dd,&d,&s,NULL);
    if (FAILED(hr)) printf("surface %lx %lx %lux%lu gives %08lx\n",caps,caps2,w,h,hr);
    return s;
}
static DWORD read_at(Surf *s,int x,int y) {
    DDSURFACEDESC2 d={.dwSize=sizeof d};
    DWORD out=0xdeadbeef;
    if (FAILED(IDirectDrawSurface7_Lock(s,NULL,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL))) return out;
    const BYTE *row=(BYTE *)d.lpSurface+y*d.lPitch;
    if (d.ddpfPixelFormat.dwRGBBitCount==32) out=((DWORD *)row)[x]&0xffffff;
    else out=((WORD *)row)[x];
    IDirectDrawSurface7_Unlock(s,NULL);
    return out;
}
static int same(DWORD a,DWORD b,int limit) {
    for (int i=0;i<24;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>limit) return 0;
    return 1;
}
static int shows(int line,const char *what,int x,int y,DWORD wanted,int limit) {
    const DWORD got=read_at(target,x,y);
    if (same(got,wanted,limit)) return 1;
    printf("%s line %d %s at %d,%d is %06lx not %06lx\n",project ? "FAIL" : "differs",line,what,x,y,got,wanted);
    return !project;
}
#define SHOWS(what,x,y,c) CHECK(shows(__LINE__,what,x,y,c,1))
#define CLOSE(what,x,y,c,l) CHECK(shows(__LINE__,what,x,y,c,l))
#define STATE(s,v) HR(IDirect3DDevice7_SetRenderState(dev,s,v))
#define STAGE(n,s,v) HR(IDirect3DDevice7_SetTextureStageState(dev,n,s,v))
#define WIPE(c) HR(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,c,1,0))

typedef struct { float x, y, z, w; DWORD color, specular; float u, v; } Vertex;
#define FLAT (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_SPECULAR|D3DFVF_TEX1)
static void quad(Vertex *v,float l,float t,float r,float b,float z,DWORD c) {
    for (int i=0;i<4;i++) v[i]=(Vertex){i&1 ? r : l,i&2 ? b : t,z,1,c,0,i&1,i>>1};
}
static int square(float l,float t,float r,float b,float z,DWORD c) {
    Vertex v[4];
    quad(v,l,t,r,b,z,c);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,FLAT,v,4,0));
    return 1;
}
static int fill(Surf *s,DWORD a,DWORD b) { // Two colors, one for each half
    DDSURFACEDESC2 d={.dwSize=sizeof d};
    HR(IDirectDrawSurface7_Lock(s,NULL,&d,DDLOCK_WAIT,NULL));
    for (DWORD y=0;y<d.dwHeight;y++) for (DWORD x=0;x<d.dwWidth;x++) {
        BYTE *row=(BYTE *)d.lpSurface+y*d.lPitch;
        const DWORD c=x*2<d.dwWidth ? a : b;
        if (d.ddpfPixelFormat.dwRGBBitCount==32) ((DWORD *)row)[x]=c;
        else if (d.ddpfPixelFormat.dwRGBBitCount==16) ((WORD *)row)[x]=(WORD)c;
        else row[x]=(BYTE)c;
    }
    HR(IDirectDrawSurface7_Unlock(s,NULL));
    return 1;
}

static int devices, depths, colors_, alphas;
static HRESULT CALLBACK on_device(char *text,char *name,D3DDEVICEDESC7 *d,void *c) {
    (void)c;
    devices++;
    printf("device %s, %s, caps %08lx lights %lu stages %u\n",name,text,d->dwDevCaps,d->dwMaxActiveLights,d->wMaxTextureBlendStages);
    return D3DENUMRET_OK;
}
static HRESULT CALLBACK on_depth(DDPIXELFORMAT *f,void *c) { *(DDPIXELFORMAT *)c=*f; depths++; return f->dwZBufferBitDepth==16 ? D3DENUMRET_CANCEL : D3DENUMRET_OK; }
static HRESULT CALLBACK on_color(DDPIXELFORMAT *f,void *c) { (void)c; colors_++; alphas+=(f->dwFlags & DDPF_ALPHAPIXELS)!=0; return D3DENUMRET_OK; }
static HRESULT WINAPI on_attached(Surf *s,DDSURFACEDESC2 *d,void *c) { (void)d; ++*(int *)c; IDirectDrawSurface7_Release(s); return DDENUMRET_OK; }

static int start(void) {
    D3DDEVICEDESC7 desc;
    DDSCAPS2 want={DDSCAPS_ZBUFFER,0,0,{0}};
    DDPIXELFORMAT z={0};
    D3DVIEWPORT7 v;
    DWORD value;
    Surf *found;
    IDirect3D7 *again;
    HR(IDirectDraw7_QueryInterface(dd,&IID_IDirect3D7,(void **)&d3d));
    HR(IDirect3D7_EnumDevices(d3d,on_device,NULL));
    CHECK(devices>=2);
    HR(IDirect3D7_EnumZBufferFormats(d3d,&IID_IDirect3DHALDevice,on_depth,&z));
    CHECK(depths && z.dwZBufferBitDepth==16);
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    Surf *plain=surface(DDSCAPS_OFFSCREENPLAIN,0,W,H,&rgb,0);
    CHECK(plain && IDirect3D7_CreateDevice(d3d,&IID_IDirect3DHALDevice,plain,&dev)==DDERR_INVALIDCAPS);
    IDirectDrawSurface7_Release(plain);
    target=surface(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_3DDEVICE,0,W,H,&rgb,0);
    CHECK(target);
    zbuffer=surface(DDSCAPS_ZBUFFER,0,W,H,&z,0);
    CHECK(zbuffer);
    CHECK(IDirectDrawSurface7_GetAttachedSurface(target,&want,&found)==DDERR_NOTFOUND);
    HR(IDirectDrawSurface7_AddAttachedSurface(target,zbuffer));
    CHECK(refs(zbuffer)==2);
    HR(IDirectDrawSurface7_GetAttachedSurface(target,&want,&found));
    CHECK(found==zbuffer);
    IDirectDrawSurface7_Release(found);
    int attached=0;
    HR(IDirectDrawSurface7_EnumAttachedSurfaces(target,&attached,on_attached));
    CHECK(attached==1);
    HR(IDirect3D7_CreateDevice(d3d,&IID_IDirect3DTnLHalDevice,target,&dev));
    CHECK(refs(dev)==1);
    HR(IDirect3DDevice7_GetDirect3D(dev,&again));
    CHECK(again==d3d);
    IDirect3D7_Release(again);
    HR(IDirect3DDevice7_GetRenderTarget(dev,&found));
    CHECK(found==target);
    IDirectDrawSurface7_Release(found);
    HR(IDirect3DDevice7_GetCaps(dev,&desc));
    CHECK(IsEqualGUID(&desc.deviceGUID,&IID_IDirect3DTnLHalDevice) && (desc.dwDevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT));
    HR(IDirect3DDevice7_GetViewport(dev,&v));
    CHECK(v.dwWidth==W && v.dwHeight==H && v.dvMaxZ==1);
    HR(IDirect3DDevice7_EnumTextureFormats(dev,on_color,NULL));
    CHECK(colors_>4 && alphas>1);
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_ZENABLE,&value));
    CHECK(value);
    printf("references target %lu depth %lu\n",refs(target),refs(zbuffer));
    puts("PASS devices, formats, depth buffer and render target");
    return 1;
}
// Starting values, as far as both agree
static int states(void) {
    static const struct { DWORD state, value; } fresh[]={{4,1},{7,1},{8,3},{9,2},{14,1},{15,0},{19,2},{20,1},{22,3},{23,4},{25,8},{27,0},{28,0},{29,0},{36,0},{37,0x3f800000},
        {38,0x3f800000},{47,0},{52,0},{56,8},{58,~0u},{60,~0u},{136,1},{137,1},{139,0},{140,0},{141,1},{142,1},{143,0},{145,1},{146,2},{147,0},{148,0},{151,0},{152,0}};
    static const struct { DWORD stage, state, value; } stages[]={{0,1,4},{1,1,1},{0,2,2},{0,3,1},{0,4,2},{1,4,1},{0,5,2},{0,6,1},{0,11,0},{3,11,3},{0,12,1},{0,13,1},{0,16,1},{0,17,1},
        {0,18,1},{0,20,0},{0,21,1},{0,24,0}};
    DWORD value, block;
    for (size_t i=0;i<sizeof fresh/sizeof *fresh;i++) {
        HR(IDirect3DDevice7_GetRenderState(dev,fresh[i].state,&value));
        if (value!=fresh[i].value) { printf("%s state %lu starts as %08lx not %08lx\n",project ? "FAIL" : "differs",fresh[i].state,value,fresh[i].value); if (project) return 0; }
    }
    for (size_t i=0;i<sizeof stages/sizeof *stages;i++) {
        HR(IDirect3DDevice7_GetTextureStageState(dev,stages[i].stage,stages[i].state,&value));
        if (value!=stages[i].value) { printf("%s stage %lu state %lu starts as %08lx\n",project ? "FAIL" : "differs",stages[i].stage,stages[i].state,value); if (project) return 0; }
    }
    for (DWORD f=1;f<=3;f++) { STAGE(0,D3DTSS_MIPFILTER,f); HR(IDirect3DDevice7_GetTextureStageState(dev,0,D3DTSS_MIPFILTER,&value)); CHECK(value==f); }
    STAGE(0,D3DTSS_MIPFILTER,D3DTFP_NONE);
    STAGE(0,D3DTSS_ADDRESS,D3DTADDRESS_CLAMP);
    HR(IDirect3DDevice7_GetTextureStageState(dev,0,D3DTSS_ADDRESSV,&value));
    CHECK(value==D3DTADDRESS_CLAMP);
    STAGE(0,D3DTSS_ADDRESS,D3DTADDRESS_WRAP);
    STATE(D3DRENDERSTATE_ZBIAS,5);
    STATE(D3DRENDERSTATE_AMBIENT,0x102030);
    HR(IDirect3DDevice7_CreateStateBlock(dev,D3DSBT_ALL,&block));
    STATE(D3DRENDERSTATE_ZBIAS,0);
    STATE(D3DRENDERSTATE_AMBIENT,0);
    HR(IDirect3DDevice7_ApplyStateBlock(dev,block));
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_AMBIENT,&value));
    CHECK(value==0x102030);
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_ZBIAS,&value));
    CHECK(value==5);
    HR(IDirect3DDevice7_DeleteStateBlock(dev,block));
    HR(IDirect3DDevice7_BeginStateBlock(dev));
    STATE(D3DRENDERSTATE_AMBIENT,7);
    HR(IDirect3DDevice7_EndStateBlock(dev,&block));
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_AMBIENT,&value));
    CHECK(value==0x102030);
    HR(IDirect3DDevice7_ApplyStateBlock(dev,block));
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_AMBIENT,&value));
    CHECK(value==7);
    HR(IDirect3DDevice7_DeleteStateBlock(dev,block));
    STATE(D3DRENDERSTATE_AMBIENT,0);
    STATE(D3DRENDERSTATE_ZBIAS,0);
    CHECK(IDirect3DDevice7_EndScene(dev)==D3DERR_SCENE_NOT_IN_SCENE);
    puts("PASS states, stages and blocks");
    return 1;
}
static int draws(void) {
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0x204060);
    SHOWS("a clear",5,5,0x204060);
    D3DRECT part={{8},{8},{16},{16}};
    HR(IDirect3DDevice7_Clear(dev,1,&part,D3DCLEAR_TARGET,0xff0000,1,0));
    SHOWS("a clear of a part",8,8,0xff0000);
    SHOWS("beside it",16,8,0x204060);
    STATE(D3DRENDERSTATE_LIGHTING,FALSE);
    STATE(D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    CHECK(square(10,10,30,30,0.5f,0xff00ff00));
    SHOWS("a square",10,10,0x00ff00);
    SHOWS("its last pixel",29,29,0x00ff00);
    SHOWS("the pixel after it",30,30,0x204060);
    // Behind and before
    CHECK(square(20,20,40,40,0.7f,0xff0000ff));
    SHOWS("behind",25,25,0x00ff00);
    SHOWS("not covered",35,35,0x0000ff);
    CHECK(square(20,20,40,40,0.3f,0xffffff00));
    SHOWS("before",25,25,0xffff00);
    // Blending and alpha test
    STATE(D3DRENDERSTATE_ALPHABLENDENABLE,TRUE);
    STATE(D3DRENDERSTATE_SRCBLEND,D3DBLEND_SRCALPHA);
    STATE(D3DRENDERSTATE_DESTBLEND,D3DBLEND_INVSRCALPHA);
    CHECK(square(20,20,40,40,0.2f,0x800000ff));
    CLOSE("a blend",25,25,0x7f7f80,2);
    STATE(D3DRENDERSTATE_ALPHABLENDENABLE,FALSE);
    STATE(D3DRENDERSTATE_ALPHATESTENABLE,TRUE);
    STATE(D3DRENDERSTATE_ALPHAREF,0x90);
    STATE(D3DRENDERSTATE_ALPHAFUNC,D3DCMP_GREATEREQUAL);
    CHECK(square(20,20,40,40,0.1f,0x80ff00ff));
    CLOSE("an alpha that fails",25,25,0x7f7f80,2);
    STATE(D3DRENDERSTATE_ALPHATESTENABLE,FALSE);
    // Indices, also with vertices in a buffer and with gathered ones
    WIPE(0);
    Vertex v[6];
    quad(v,0,0,20,20,0.5f,0xffff8000);
    WORD list[]={0,1,2,2,1,3};
    HR(IDirect3DDevice7_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,FLAT,v,4,list,6,0));
    SHOWS("indices",15,15,0xff8000);
    D3DVERTEXBUFFERDESC d={sizeof d,0,FLAT,10};
    IDirect3DVertexBuffer7 *b;
    void *to;
    DWORD size=0;
    HR(IDirect3D7_CreateVertexBuffer(d3d,&d,&b,0));
    HR(IDirect3DVertexBuffer7_Lock(b,DDLOCK_WAIT|DDLOCK_WRITEONLY,&to,&size));
    EXPECT(size>=10*sizeof *v);
    quad((Vertex *)to,20,0,40,20,0.5f,0xff0080ff);
    quad((Vertex *)to+4,40,0,60,20,0.5f,0xff80ff00);
    HR(IDirect3DVertexBuffer7_Unlock(b));
    HR(IDirect3DDevice7_DrawPrimitiveVB(dev,D3DPT_TRIANGLESTRIP,b,0,4,0));
    SHOWS("a vertex buffer",25,15,0x0080ff);
    HR(IDirect3DDevice7_DrawIndexedPrimitiveVB(dev,D3DPT_TRIANGLELIST,b,4,4,list,6,0));
    SHOWS("a vertex buffer with indices",55,15,0x80ff00);
    CHECK(!IDirect3DVertexBuffer7_Release(b));
    quad(v,0,20,20,40,0.5f,0xff123456);
    D3DDRAWPRIMITIVESTRIDEDDATA parts={0};
    parts.position.lpvData=&v[0].x; parts.position.dwStride=sizeof *v;
    parts.diffuse.lpvData=&v[0].color; parts.diffuse.dwStride=sizeof *v;
    HR(IDirect3DDevice7_DrawPrimitiveStrided(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZRHW|D3DFVF_DIFFUSE,&parts,4,0));
    SHOWS("gathered vertices",10,30,0x123456);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS clears, squares, depth, blending, buffers and indices");
    return 1;
}
static int textures(void) {
    static const struct { DWORD bits, a, r, g, b, one, two; } kinds[]={{32,0,0xff0000,0xff00,0xff,0xff0000,0x00ff00},{32,0xff000000,0xff0000,0xff00,0xff,0xff0000ff,0xffffff00},
        {16,0,0xf800,0x7e0,31,0xf800,0x7e0},{16,0x8000,0x7c00,0x3e0,31,0xfc00,0x83e0},{16,0xf000,0xf00,0xf0,15,0xff00,0xf0f0}};
    static const DWORD shown[][2]={{0xff0000,0x00ff00},{0x0000ff,0xffff00},{0xff0000,0x00ff00},{0xff0000,0x00ff00},{0xff0000,0x00ff00}};
    DDSCAPS2 want={DDSCAPS_TEXTURE|DDSCAPS_MIPMAP,0,0,{0}};
    HR(IDirect3DDevice7_BeginScene(dev));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    for (int managed=0;managed<2;managed++) for (size_t i=0;i<sizeof kinds/sizeof *kinds;i++) {
        const DDPIXELFORMAT f=color(kinds[i].bits,kinds[i].a,kinds[i].r,kinds[i].g,kinds[i].b);
        Surf *t=surface(DDSCAPS_TEXTURE,managed ? DDSCAPS2_TEXTUREMANAGE : 0,16,16,&f,0);
        CHECK(t && fill(t,kinds[i].one,kinds[i].two));
        HR(IDirect3DDevice7_SetTexture(dev,0,t));
        WIPE(0);
        CHECK(square(0,0,32,32,0.5f,~0u));
        SHOWS("the left half of a texture",4,16,shown[i][0]);
        SHOWS("its right half",28,16,shown[i][1]);
        // Written again after a draw
        CHECK(fill(t,kinds[i].two,kinds[i].one));
        CHECK(square(0,0,32,32,0.4f,~0u));
        SHOWS("the new left half",4,16,shown[i][1]);
        if (!i && !managed) printf("references of a texture in use %lu\n",refs(t));
        HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
        CHECK(!IDirectDrawSurface7_Release(t));
    }
    // Levels
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    Surf *all=surface(DDSCAPS_TEXTURE|DDSCAPS_MIPMAP|DDSCAPS_COMPLEX,0,16,16,&rgb,0), *level=all, *next;
    static const DWORD tints[]={0xff0000,0x00ff00,0x0000ff,0xffff00,0xff00ff};
    CHECK(all);
    for (int i=0;i<5;i++) {
        DDSURFACEDESC2 d={.dwSize=sizeof d};
        HR(IDirectDrawSurface7_GetSurfaceDesc(level,&d));
        CHECK(d.dwWidth==(DWORD)16>>i && fill(level,tints[i],tints[i]));
        const HRESULT hr=IDirectDrawSurface7_GetAttachedSurface(level,&want,&next);
        CHECK(i<4 ? SUCCEEDED(hr) : hr==DDERR_NOTFOUND);
        if (i) IDirectDrawSurface7_Release(level);
        level=next;
    }
    HR(IDirect3DDevice7_SetTexture(dev,0,all));
    STAGE(0,D3DTSS_MIPFILTER,D3DTFP_POINT);
    for (int i=0;i<5;i++) {
        WIPE(0);
        CHECK(square(0,0,(float)(16>>i),(float)(16>>i),0.5f,~0u));
        SHOWS("a level",0,0,tints[i]);
    }
    STAGE(0,D3DTSS_MIPFILTER,D3DTFP_NONE);
    HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
    CHECK(!IDirectDrawSurface7_Release(all));
    // Numbers of colors
    PALETTEENTRY list[256]={{0}};
    list[7]=(PALETTEENTRY){200,100,50,0};
    list[9]=(PALETTEENTRY){10,20,30,0};
    IDirectDrawPalette *p;
    HR(IDirectDraw7_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256,list,&p,NULL));
    DDPIXELFORMAT indexed=color(8,0,0,0,0);
    indexed.dwFlags|=DDPF_PALETTEINDEXED8;
    Surf *t=surface(DDSCAPS_TEXTURE,0,16,16,&indexed,0);
    CHECK(t && fill(t,7,9));
    HR(IDirectDrawSurface7_SetPalette(t,p));
    HR(IDirect3DDevice7_SetTexture(dev,0,t));
    WIPE(0);
    CHECK(square(0,0,32,32,0.5f,~0u));
    SHOWS("a texture with a palette",4,16,0xc86432);
    list[7]=(PALETTEENTRY){1,2,3,0};
    HR(IDirectDrawPalette_SetEntries(p,0,7,1,list+7));
    CHECK(square(0,0,32,32,0.4f,~0u));
    SHOWS("after a change of the palette",4,16,0x010203);
    HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
    CHECK(!IDirectDrawSurface7_Release(t));
    IDirectDrawPalette_Release(p);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS textures, levels and palettes");
    return 1;
}
// Drawing in two and three dimensions on one surface, in turns
static int mixed(void) {
    HDC dc;
    DDBLTFX fx={.dwSize=sizeof fx};
    RECT r={4,4,12,12}, to={40,4,48,12};
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0x101010);
    CHECK(square(0,0,20,20,0.5f,0xff00ff00));
    fx.dwFillColor=0xff0000;
    HR(IDirectDrawSurface7_Blt(target,&r,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    SHOWS("a fill over 3D",6,6,0xff0000);
    SHOWS("3D around it",2,2,0x00ff00);
    CHECK(square(8,8,20,20,0.4f,0xff0000ff));
    SHOWS("3D over the fill",10,10,0x0000ff);
    SHOWS("the rest of the fill",5,5,0xff0000);
    HR(IDirectDrawSurface7_Blt(target,&to,target,&r,DDBLT_WAIT,NULL));
    SHOWS("a copy of both",41,5,0xff0000);
    SHOWS("a copy of 3D",46,10,0x0000ff);
    HR(IDirectDrawSurface7_GetDC(target,&dc));
    SetPixel(dc,30,30,RGB(1,2,3));
    CHECK(GetPixel(dc,15,15)==RGB(0,0,255));
    HR(IDirectDrawSurface7_ReleaseDC(target,dc));
    CHECK(square(31,31,34,34,0.4f,0xffffffff));
    SHOWS("GDI",30,30,0x010203);
    SHOWS("3D beside GDI",32,32,0xffffff);
    // Depth set by a blit
    memset(&fx,0,sizeof fx);
    fx.dwSize=sizeof fx;
    fx.dwFillDepth=0x4000;
    HR(IDirectDrawSurface7_Blt(zbuffer,NULL,NULL,NULL,DDBLT_DEPTHFILL|DDBLT_WAIT,&fx));
    CHECK(square(50,30,60,40,0.3f,0xffabcdef));
    SHOWS("behind the filled depth",55,35,0x101010);
    CHECK(square(50,30,60,40,0.2f,0xffabcdef));
    SHOWS("before the filled depth",55,35,0xabcdef);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS 2D and 3D on one surface");
    return 1;
}
static int space(void) {
    D3DMATRIX one={._11=1,._22=1,._33=1,._44=1}, back, move=one, eye={._11=1,._22=1,._33=1,._34=1,._43=-1};
    typedef struct { float x, y, z, nx, ny, nz; } Lit;
    const Lit v[]={{-1,1,2,0,0,-1},{1,1,2,0,0,-1},{-1,-1,2,0,0,-1},{1,-1,2,0,0,-1}};
    HR(IDirect3DDevice7_SetTransform(dev,D3DTRANSFORMSTATE_WORLD,&one));
    HR(IDirect3DDevice7_SetTransform(dev,D3DTRANSFORMSTATE_VIEW,&one));
    HR(IDirect3DDevice7_SetTransform(dev,D3DTRANSFORMSTATE_PROJECTION,&eye));
    move._41=0.5f;
    HR(IDirect3DDevice7_MultiplyTransform(dev,D3DTRANSFORMSTATE_WORLD,&move));
    HR(IDirect3DDevice7_GetTransform(dev,D3DTRANSFORMSTATE_WORLD,&back));
    CHECK(back._41==0.5f);
    HR(IDirect3DDevice7_SetTransform(dev,D3DTRANSFORMSTATE_WORLD,&one));
    D3DLIGHT7 l={.dltType=D3DLIGHT_DIRECTIONAL}, got;
    WINBOOL on;
    l.dcvDiffuse.r=1; l.dcvDiffuse.g=0.5f;
    l.dvDirection.z=1;
    D3DMATERIAL7 m={0};
    m.diffuse.r=m.diffuse.g=m.diffuse.b=1;
    m.ambient.r=m.ambient.g=m.ambient.b=1;
    HR(IDirect3DDevice7_SetLight(dev,0,&l));
    HR(IDirect3DDevice7_LightEnable(dev,0,TRUE));
    HR(IDirect3DDevice7_GetLightEnable(dev,0,&on));
    HR(IDirect3DDevice7_GetLight(dev,0,&got));
    CHECK(on && got.dcvDiffuse.g==0.5f);
    HR(IDirect3DDevice7_SetMaterial(dev,&m));
    STATE(D3DRENDERSTATE_LIGHTING,TRUE);
    STATE(D3DRENDERSTATE_AMBIENT,0x000040);
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZ|D3DFVF_NORMAL,(void *)v,4,0));
    CLOSE("a lit square",W/2,H/2,0xff8040,2);
    SHOWS("beside the lit square",4,4,0);
    // Fog by distance
    STATE(D3DRENDERSTATE_FOGENABLE,TRUE);
    STATE(D3DRENDERSTATE_FOGCOLOR,0x0000ff);
    STATE(D3DRENDERSTATE_FOGVERTEXMODE,D3DFOG_LINEAR);
    STATE(D3DRENDERSTATE_FOGSTART,0x3f800000);
    STATE(D3DRENDERSTATE_FOGEND,0x40400000);
    WIPE(0);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZ|D3DFVF_NORMAL,(void *)v,4,0));
    CLOSE("half in the fog",W/2,H/2,0x80409f,3);
    STATE(D3DRENDERSTATE_FOGENABLE,FALSE);
    STATE(D3DRENDERSTATE_LIGHTING,FALSE);
    HR(IDirect3DDevice7_EndScene(dev));
    // Spheres in, across and out of the view
    D3DVECTOR c[]={{{0},{0},{5}},{{5},{0},{5}},{{20},{0},{5}},{{0},{0},{0.5f}},{{0},{-20},{5}}};
    float radii[]={1,1,1,1,1};
    DWORD out[5];
    HR(IDirect3DDevice7_ComputeSphereVisibility(dev,c,radii,5,0,out));
    printf("spheres %lx %lx %lx %lx %lx\n",out[0],out[1],out[2],out[3],out[4]);
    CHECK(!out[0] && out[1]==2 && out[2]==0x2002 && out[3]==0x1f && out[4]==0x8008);
    // Vertices worked out in advance
    D3DVERTEXBUFFERDESC a={sizeof a,D3DVBCAPS_SYSTEMMEMORY,D3DFVF_XYZ|D3DFVF_NORMAL,4}, b={sizeof b,D3DVBCAPS_SYSTEMMEMORY,D3DFVF_XYZRHW,4};
    IDirect3DVertexBuffer7 *in, *made;
    void *p;
    HR(IDirect3D7_CreateVertexBuffer(d3d,&a,&in,0));
    HR(IDirect3D7_CreateVertexBuffer(d3d,&b,&made,0));
    HR(IDirect3DVertexBuffer7_Lock(in,DDLOCK_WAIT,&p,NULL));
    memcpy(p,v,sizeof v);
    HR(IDirect3DVertexBuffer7_Unlock(in));
    HR(IDirect3DVertexBuffer7_ProcessVertices(made,D3DVOP_TRANSFORM,0,4,in,0,dev,0));
    HR(IDirect3DVertexBuffer7_Lock(made,DDLOCK_WAIT|DDLOCK_READONLY,&p,NULL));
    const float *f=p;
    printf("vertex %g %g %g %g\n",f[0],f[1],f[2],f[3]);
    CHECK(fabsf(f[0]-W/4.f)<0.01f && fabsf(f[1]-H/4.f)<0.01f && fabsf(f[2]-0.5f)<0.001f && fabsf(f[3]-0.5f)<0.001f);
    HR(IDirect3DVertexBuffer7_Unlock(made));
    IDirect3DVertexBuffer7_Release(in);
    IDirect3DVertexBuffer7_Release(made);
    puts("PASS matrices, light, fog, spheres and vertices worked out in advance");
    return 1;
}
// Another target that is a texture as well, and a second device
static int targets(void) {
    const DDPIXELFORMAT f=color(16,0,0xf800,0x7e0,31);
    Surf *t=surface(DDSCAPS_TEXTURE|DDSCAPS_3DDEVICE,0,W,W,&f,0), *back=target;
    IDirect3DDevice7 *other;
    DWORD value;
    CHECK(t);
    HR(IDirect3DDevice7_SetRenderTarget(dev,t,0));
    HR(IDirect3DDevice7_BeginScene(dev));
    HR(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff0000,1,0));
    CHECK(square(0,0,32,W,0.5f,0xff00ff00));
    HR(IDirect3DDevice7_EndScene(dev));
    CHECK(read_at(t,10,10)==0x7e0 && read_at(t,40,10)==0xf800);
    HR(IDirect3DDevice7_SetRenderTarget(dev,back,0));
    HR(IDirect3DDevice7_SetTexture(dev,0,t));
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0);
    CHECK(square(0,0,40,40,0.5f,~0u));
    HR(IDirect3DDevice7_EndScene(dev));
    SHOWS("a drawn texture",5,5,0x00ff00);
    SHOWS("its other half",35,5,0xff0000);
    HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
    STATE(D3DRENDERSTATE_AMBIENT,0x55);
    if (SUCCEEDED(IDirect3D7_CreateDevice(d3d,&IID_IDirect3DHALDevice,t,&other))) {
        HR(IDirect3DDevice7_GetRenderState(other,D3DRENDERSTATE_AMBIENT,&value));
        CHECK(!value);
        HR(IDirect3DDevice7_SetRenderState(other,D3DRENDERSTATE_AMBIENT,0x66));
        HR(IDirect3DDevice7_Clear(other,0,NULL,D3DCLEAR_TARGET,0x0000ff,1,0));
        HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_AMBIENT,&value));
        CHECK(value==0x55);
        CHECK(read_at(t,3,3)==31);
        CHECK(!IDirect3DDevice7_Release(other));
    }
    HR(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_AMBIENT,&value));
    CHECK(value==0x55);
    CHECK(!IDirectDrawSurface7_Release(t));
    puts("PASS drawn textures and two devices");
    return 1;
}
// Fullscreen with a flip. The window covers the desktop, and a program may take its size from that.
static int fullscreen(void) {
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_BACKBUFFERCOUNT,.dwBackBufferCount=1};
    DDSCAPS2 want={DDSCAPS_BACKBUFFER,0,0,{0}};
    Surf *front, *back, *keep=target;
    IDirect3DDevice7 *saved=dev;
    RECT r;
    HR(IDirectDraw7_SetCooperativeLevel(dd,win,DDSCL_EXCLUSIVE|DDSCL_FULLSCREEN));
    HR(IDirectDraw7_SetDisplayMode(dd,320,240,32,0,0));
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_COMPLEX|DDSCAPS_FLIP|DDSCAPS_3DDEVICE;
    HR(IDirectDraw7_CreateSurface(dd,&d,&front,NULL));
    HR(IDirectDrawSurface7_GetAttachedSurface(front,&want,&back));
    HR(IDirect3D7_CreateDevice(d3d,&IID_IDirect3DHALDevice,back,&dev));
    target=back;
    if (hidden) SetWindowPos(win,NULL,0,0,700,500,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE); // Only a visible one was enlarged
    GetClientRect(win,&r);
    CHECK(r.right>320 && r.bottom>240);
    D3DVIEWPORT7 v={0,0,r.right,r.bottom,0,1}, beyond={0,0,r.right+1,r.bottom,0,1};
    STATE(D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    STATE(D3DRENDERSTATE_LIGHTING,FALSE);
    CHECK(IDirect3DDevice7_SetViewport(dev,&beyond)==DDERR_INVALIDPARAMS);
    HR(IDirect3DDevice7_SetViewport(dev,&v));
    for (int i=0;i<4;i++) {
        HR(IDirect3DDevice7_BeginScene(dev));
        HR(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_TARGET,0x102030,1,0));
        CHECK(square(r.right/2.f,r.bottom/2.f,(float)r.right,(float)r.bottom,0.5f,0xff00ff00));
        HR(IDirect3DDevice7_EndScene(dev));
        SHOWS("a square in pixels of the window",310,230,0x00ff00);
        SHOWS("its first corner",162,122,0x00ff00);
        SHOWS("before its first corner",157,117,0x102030);
        HRESULT hr=IDirectDrawSurface7_Flip(front,NULL,DDFLIP_WAIT);
        if (hr==DDERR_SURFACELOST) HR(IDirectDrawSurface7_Restore(front)); else HR(hr);
    }
    CHECK(!IDirect3DDevice7_Release(dev));
    IDirectDrawSurface7_Release(back);
    CHECK(!IDirectDrawSurface7_Release(front));
    HR(IDirectDraw7_RestoreDisplayMode(dd));
    HR(IDirectDraw7_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    dev=saved;
    target=keep;
    puts("PASS fullscreen, flips and a view as large as the window");
    return 1;
}
#include "more.h"
static int on_window(Surf *primary,int x,int y,DWORD wanted) {
    DDSURFACEDESC2 d={.dwSize=sizeof d};
    RECT r={x,y,x+1,y+1};
    HR(IDirectDrawSurface7_Lock(primary,&r,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    const DWORD got=*(DWORD *)d.lpSurface&0xffffff;
    HR(IDirectDrawSurface7_Unlock(primary,&r));
    if (got!=wanted) printf("the window shows %06lx at %d,%d not %06lx\n",got,x,y,wanted);
    return got==wanted;
}
static int run(void) {
    WNDCLASSA wc={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetal7"};
    char path[MAX_PATH], exe[MAX_PATH];
    HMODULE dll=LoadLibraryA("ddraw.dll");
    CHECK(dll && RegisterClassA(&wc));
    HRESULT (WINAPI *create)(GUID *,void **,REFIID,IUnknown *)=(void *)GetProcAddress(dll,"DirectDrawCreateEx");
    GetModuleFileNameA(dll,path,MAX_PATH);
    GetModuleFileNameA(NULL,exe,MAX_PATH);
    if (GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0)) CHECK(GetSystemDirectoryA(exe,MAX_PATH-10) && strcat(exe,"\\"));
    strcpy(strrchr(exe,'\\'),"\\ddraw.dll");
    CHECK(create && (!project || !_stricmp(exe,path)));
    win=CreateWindowA("LegacyMetal7","LegacyMetal Direct3D 7",WS_OVERLAPPEDWINDOW,140,80,W*4+40,H*4+60,NULL,NULL,NULL,NULL);
    CHECK(win);
    if (!hidden) { ShowWindow(win,SW_SHOW); SetWindowPos(win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE); SetForegroundWindow(win); Sleep(200); }
    HR(create(NULL,(void **)&dd,&IID_IDirectDraw7,NULL));
    HR(IDirectDraw7_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(start() && states() && draws() && textures() && mixed() && space() && tablefog() && planes() && stencils() && gray() && blocks() && bumps() && cubes() && targets() && threads());
    // Shown through DirectDraw
    DDSURFACEDESC2 d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE|DDSCAPS_3DDEVICE;
    Surf *primary;
    IDirectDrawClipper *clip;
    HR(IDirectDraw7_CreateSurface(dd,&d,&primary,NULL));
    HR(IDirectDraw7_CreateClipper(dd,0,&clip,NULL));
    HR(IDirectDrawClipper_SetHWnd(clip,0,win));
    HR(IDirectDrawSurface7_SetClipper(primary,clip));
    for (int i=0;i<30;i++) {
        RECT r;
        GetClientRect(win,&r);
        MapWindowPoints(win,NULL,(POINT *)&r,2);
        HR(IDirect3DDevice7_BeginScene(dev));
        WIPE(0x203040);
        CHECK(square((float)i,8,(float)i+16,40,0.5f,0xffffa000));
        HR(IDirect3DDevice7_EndScene(dev));
        HR(IDirectDrawSurface7_Blt(primary,&r,target,NULL,DDBLT_WAIT,NULL));
        // What the window shows, twice from the card and once after a change by the processor
        if (project && i%10<3) {
            if (i%10==2) {
                DDBLTFX fx={.dwSize=sizeof fx,.dwFillColor=0x0000ff};
                RECT corner={0,0,8,4};
                HR(IDirectDrawSurface7_Blt(target,&corner,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
                HR(IDirectDrawSurface7_Blt(primary,&r,target,NULL,DDBLT_WAIT,NULL));
            }
            const int w=r.right-r.left, h=r.bottom-r.top;
            CHECK(on_window(primary,r.left+(i+8)*w/W,r.top+20*h/H,0xffa000) && on_window(primary,r.left+60*w/W,r.top+44*h/H,0x203040));
            CHECK(on_window(primary,r.left+2*w/W,r.top+2*h/H,i%10==2 ? 0x0000ff : 0x203040));
            // A part and a mirrored picture on top
            RECT part={r.left+w/2,r.top,r.right,r.top+h/2}, from={0,0,W/2,H/2};
            HR(IDirectDrawSurface7_Blt(primary,&part,target,&from,DDBLT_WAIT,NULL));
            CHECK(on_window(primary,r.left+w/2+(i+4)*w/W,r.top+20*h/H,i+4<W/2 ? 0xffa000 : 0x203040));
            DDBLTFX fx={.dwSize=sizeof fx,.dwDDFX=DDBLTFX_MIRRORLEFTRIGHT};
            HR(IDirectDrawSurface7_Blt(primary,&r,target,NULL,DDBLT_DDFX|DDBLT_WAIT,&fx));
            CHECK(on_window(primary,r.left+(W-1-i-8)*w/W+1,r.top+20*h/H,0xffa000));
        }
        if (!hidden) Sleep(16);
        MSG m;
        while (PeekMessageA(&m,NULL,0,0,PM_REMOVE)) DispatchMessageA(&m);
    }
    puts("PASS thirty pictures in a window");
    IDirectDrawClipper_Release(clip);
    IDirectDrawSurface7_Release(primary);
    if (project) CHECK(fullscreen());
    CHECK(!IDirect3DDevice7_Release(dev));
    IDirectDrawSurface7_DeleteAttachedSurface(target,0,zbuffer);
    CHECK(!IDirectDrawSurface7_Release(zbuffer) && !IDirectDrawSurface7_Release(target));
    IDirect3D7_Release(d3d);
    CHECK(!IDirectDraw7_Release(dd));
    DestroyWindow(win);
    return 1;
}
static DWORD WINAPI limit(void *unused) { (void)unused; Sleep(60000); puts("FAIL probe took longer than 60 seconds"); ExitProcess(3); }
int main(int n,char **a) {
    for (int i=1;i<n;i++) { hidden|=!strcmp(a[i],"--offscreen"); if (!strcmp(a[i],"--control")) project=0; }
    setvbuf(stdout,NULL,_IONBF,0);
    CloseHandle(CreateThread(NULL,0,limit,NULL,0,NULL));
    SetEnvironmentVariableA("LEGACYMETAL_VERIFY","1");
    if (!run()) return 1;
    puts("PASS probe");
    return 0;
}
