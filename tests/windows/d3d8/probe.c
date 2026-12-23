#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Usage: probe8.exe --offscreen | --visible. Adding --control runs the checks on Wine's own d3d8.dll.
static int project=1, hidden, presents;
static IDirect3D8 *(WINAPI *create8)(UINT);
#define CHECK(e) do { if (!(e)) { printf("FAIL line %d %s\n",__LINE__,#e); return 0; } } while (0)
#define HR(e) do { HRESULT hr_=(e); if (FAILED(hr_)) { printf("FAIL line %d %s = %08lx\n",__LINE__,#e,(DWORD)hr_); return 0; } } while (0)
#define REFUSED(e) do { if (SUCCEEDED(e)) { printf("%s line %d accepted %s\n",project ? "FAIL" : "differs",__LINE__,#e); if (project) return 0; } } while (0)
#define AREA(l,t,r,b) (&(RECT){l,t,r,b})
enum { W=64, H=48 };
static HWND win;

static D3DPRESENT_PARAMETERS windowed(void) {
    D3DPRESENT_PARAMETERS p={0};
    p.BackBufferWidth=W; p.BackBufferHeight=H; p.BackBufferFormat=D3DFMT_X8R8G8B8; p.SwapEffect=D3DSWAPEFFECT_DISCARD; p.Windowed=TRUE;
    p.EnableAutoDepthStencil=TRUE; p.AutoDepthStencilFormat=D3DFMT_D24S8;
    return p;
}
static ULONG refs(void *o) { IUnknown_AddRef((IUnknown *)o); return IUnknown_Release((IUnknown *)o); }

// The pixels of a surface, through a copy in memory
static int look(IDirect3DDevice8 *dev,IDirect3DSurface8 *s,int n,const POINT *at,DWORD *out) {
    D3DSURFACE_DESC d;
    D3DLOCKED_RECT l;
    IDirect3DSurface8 *copy;
    HR(IDirect3DSurface8_GetDesc(s,&d));
    HR(IDirect3DDevice8_CreateImageSurface(dev,d.Width,d.Height,d.Format,&copy));
    HR(IDirect3DDevice8_CopyRects(dev,s,NULL,0,copy,NULL));
    HR(IDirect3DSurface8_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    for (int i=0;i<n;i++) out[i]=((DWORD *)((BYTE *)l.pBits+at[i].y*l.Pitch))[at[i].x]&0xffffff;
    HR(IDirect3DSurface8_UnlockRect(copy));
    CHECK(!IDirect3DSurface8_Release(copy));
    return 1;
}
static int same(DWORD a,DWORD b,int limit) {
    for (int i=0;i<24;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>limit) return 0;
    return 1;
}
static int shows(IDirect3DDevice8 *dev,int line,const char *what,int x,int y,DWORD wanted) {
    IDirect3DSurface8 *target;
    DWORD got;
    HR(IDirect3DDevice8_GetRenderTarget(dev,&target));
    const POINT at={x,y};
    CHECK(look(dev,target,1,&at,&got));
    IDirect3DSurface8_Release(target);
    if (!same(got,wanted,1)) { printf("FAIL line %d %s at %d,%d is %06lx not %06lx\n",line,what,x,y,got,wanted); return 0; }
    return 1;
}
#define SHOWS(what,x,y,c) CHECK(shows(dev,__LINE__,what,x,y,c))

typedef struct { float x, y, z, w; DWORD color; float u, v; } Vertex;
#define FLAT (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1)
static void quad(Vertex *v,float l,float t,float r,float b,float z,DWORD color) {
    for (int i=0;i<4;i++) v[i]=(Vertex){i&1 ? r : l,i&2 ? b : t,z,1,color,i&1,i>>1};
}

static int adapters(IDirect3D8 *d3d) {
    D3DADAPTER_IDENTIFIER8 id;
    D3DCAPS8 caps;
    D3DDISPLAYMODE mode, now;
    int wide=0, small=0;
    CHECK(IDirect3D8_GetAdapterCount(d3d)>=1);
    HR(IDirect3D8_GetAdapterIdentifier(d3d,0,D3DENUM_NO_WHQL_LEVEL,&id));
    CHECK(id.VendorId && *id.Description);
    CHECK((id.DeviceIdentifier.Data1==0x4c4d4554)==!!project); // Tells whose DLL answers
    const UINT count=IDirect3D8_GetAdapterModeCount(d3d,0);
    for (UINT i=0;i<count;i++) {
        HR(IDirect3D8_EnumAdapterModes(d3d,0,i,&mode));
        if (mode.Format==D3DFMT_X8R8G8B8) wide++;
        if (mode.Format==D3DFMT_R5G6B5) small++;
    }
    CHECK(wide && small && wide+small==(int)count);
    REFUSED(IDirect3D8_EnumAdapterModes(d3d,0,count,&mode));
    HR(IDirect3D8_GetAdapterDisplayMode(d3d,0,&now));
    HR(IDirect3D8_GetDeviceCaps(d3d,0,D3DDEVTYPE_HAL,&caps));
    printf("caps vs %08lx ps %08lx constants %lu raster %08lx\n",caps.VertexShaderVersion,caps.PixelShaderVersion,caps.MaxVertexShaderConst,caps.RasterCaps);
    CHECK(caps.VertexShaderVersion==D3DVS_VERSION(1,1) && caps.PixelShaderVersion==D3DPS_VERSION(1,4));
    CHECK((caps.RasterCaps & D3DPRASTERCAPS_ZBIAS) && caps.MaxVertexShaderConst>=96 && caps.MaxStreams>=1);
    HR(IDirect3D8_CheckDeviceType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_X8R8G8B8,TRUE));
    HR(IDirect3D8_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,0,D3DRTYPE_TEXTURE,D3DFMT_DXT1));
    HR(IDirect3D8_CheckDepthStencilMatch(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_X8R8G8B8,D3DFMT_D24S8));
    puts("PASS adapter, modes and capabilities");
    return 1;
}
static int objects(IDirect3D8 *d3d,IDirect3DDevice8 *dev) {
    IDirect3D8 *parent;
    IDirect3DDevice8 *owner;
    IDirect3DTexture8 *t, *whole;
    IDirect3DBaseTexture8 *bound;
    IDirect3DSurface8 *a, *b;
    D3DSURFACE_DESC d;
    const ULONG before=refs(dev);
    HR(IDirect3DDevice8_GetDirect3D(dev,&parent));
    CHECK(parent==d3d);
    IDirect3D8_Release(parent);
    HR(IDirect3DDevice8_GetBackBuffer(dev,0,D3DBACKBUFFER_TYPE_MONO,&a));
    HR(IDirect3DDevice8_GetRenderTarget(dev,&b));
    CHECK(a==b);
    IDirect3DSurface8_Release(a);
    IDirect3DSurface8_Release(b);
    HR(IDirect3DDevice8_CreateTexture(dev,16,8,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t));
    CHECK(refs(dev)==before+1 && IDirect3DTexture8_GetLevelCount(t)==5 && IDirect3DTexture8_GetType(t)==D3DRTYPE_TEXTURE);
    HR(IDirect3DTexture8_GetLevelDesc(t,1,&d));
    CHECK(d.Width==8 && d.Height==4 && d.Size==8*4*4 && d.Pool==D3DPOOL_MANAGED && d.Format==D3DFMT_A8R8G8B8);
    HR(IDirect3DTexture8_GetSurfaceLevel(t,1,&a));
    HR(IDirect3DTexture8_GetSurfaceLevel(t,1,&b));
    CHECK(a==b && refs(t)==3);
    HR(IDirect3DSurface8_GetContainer(a,&IID_IDirect3DTexture8,(void **)&whole));
    CHECK(whole==t);
    IDirect3DTexture8_Release(whole);
    HR(IDirect3DSurface8_GetDevice(a,&owner));
    CHECK(owner==dev);
    IDirect3DDevice8_Release(owner);
    IDirect3DSurface8_Release(a);
    IDirect3DSurface8_Release(b);
    // A bound texture stays although the program let go of it.
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)t));
    CHECK(refs(t)==1 && !IDirect3DTexture8_Release(t));
    HR(IDirect3DDevice8_GetTexture(dev,0,&bound));
    CHECK(bound && IDirect3DBaseTexture8_GetLevelCount(bound)==5);
    IDirect3DBaseTexture8_Release(bound);
    HR(IDirect3DDevice8_SetTexture(dev,0,NULL));
    CHECK(refs(dev)==before);
    puts("PASS objects and references");
    return 1;
}
static int draws(IDirect3DDevice8 *dev) {
    Vertex v[12], *to;
    WORD indices[6]={0,1,2,2,1,3}, *order;
    IDirect3DVertexBuffer8 *vb, *vbGot;
    IDirect3DIndexBuffer8 *ib, *ibGot;
    IDirect3DTexture8 *t;
    D3DLOCKED_RECT l;
    UINT stride, base;
    DWORD value;
    HR(IDirect3DDevice8_BeginScene(dev));
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_LIGHTING,FALSE));
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_CULLMODE,D3DCULL_NONE));
    HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff102030,1,0));
    SHOWS("cleared",5,5,0x102030);
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    HR(IDirect3DDevice8_GetVertexShader(dev,&value));
    CHECK(value==FLAT);
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_COLOROP,D3DTOP_SELECTARG2));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_COLORARG2,D3DTA_DIFFUSE));
    quad(v,8,8,24,24,0.5f,0xffc04020);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    SHOWS("a square",16,16,0xc04020);
    SHOWS("beside it",28,16,0x102030);
    // The base of indices is set together with them.
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof v,D3DUSAGE_WRITEONLY,FLAT,D3DPOOL_MANAGED,&vb));
    HR(IDirect3DDevice8_CreateIndexBuffer(dev,sizeof indices,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_MANAGED,&ib));
    quad(v,0,0,1,1,0.5f,0); quad(v+4,0,0,1,1,0.5f,0); quad(v+8,32,8,48,24,0.5f,0xff20c0e0);
    HR(IDirect3DVertexBuffer8_Lock(vb,0,0,(BYTE **)&to,0));
    memcpy(to,v,sizeof v);
    HR(IDirect3DVertexBuffer8_Unlock(vb));
    HR(IDirect3DIndexBuffer8_Lock(ib,0,0,(BYTE **)&order,0));
    memcpy(order,indices,sizeof indices);
    HR(IDirect3DIndexBuffer8_Unlock(ib));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,vb,sizeof *v));
    HR(IDirect3DDevice8_SetIndices(dev,ib,8));
    HR(IDirect3DDevice8_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,0,4,0,2));
    SHOWS("indices with a base",40,16,0x20c0e0);
    HR(IDirect3DDevice8_GetStreamSource(dev,0,&vbGot,&stride));
    HR(IDirect3DDevice8_GetIndices(dev,&ibGot,&base));
    CHECK(vbGot==vb && stride==sizeof *v && ibGot==ib && base==8);
    IDirect3DVertexBuffer8_Release(vbGot);
    IDirect3DIndexBuffer8_Release(ibGot);
    // A texture, with the settings of its sampler among those of the stage
    HR(IDirect3DDevice8_CreateTexture(dev,2,2,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&t));
    HR(IDirect3DTexture8_LockRect(t,0,&l,NULL,0));
    for (int i=0;i<4;i++) ((DWORD *)((BYTE *)l.pBits+i/2*l.Pitch))[i%2]=(DWORD[]){0xff0000,0x00ff00,0x0000ff,0xffff00}[i];
    HR(IDirect3DTexture8_UnlockRect(t,0));
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)t));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_COLORARG1,D3DTA_TEXTURE));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_ADDRESSU,D3DTADDRESS_CLAMP));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_MAGFILTER,D3DTEXF_POINT));
    HR(IDirect3DDevice8_GetTextureStageState(dev,0,D3DTSS_ADDRESSU,&value));
    CHECK(value==D3DTADDRESS_CLAMP);
    quad(v,8,28,40,44,0.5f,0xffffffff);
    v[1].u=v[3].u=2; // Beyond the right edge the last color goes on.
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    SHOWS("texture left",11,31,0xff0000);
    SHOWS("texture right",20,31,0x00ff00);
    SHOWS("texture held at its edge",36,31,0x00ff00);
    SHOWS("texture below",36,41,0xffff00);
    HR(IDirect3DDevice8_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice8_SetTextureStageState(dev,0,D3DTSS_COLOROP,D3DTOP_SELECTARG2));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,NULL,0));
    HR(IDirect3DDevice8_SetIndices(dev,NULL,0));
    CHECK(!IDirect3DTexture8_Release(t) && !IDirect3DVertexBuffer8_Release(vb) && !IDirect3DIndexBuffer8_Release(ib));
    // The old bias pulls a square in front of one at the same place.
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_ZFUNC,D3DCMP_LESS));
    quad(v,50,28,60,44,0.5f,0xff404040);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    quad(v,50,28,60,44,0.5f,0xffa0a0a0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    SHOWS("the same depth again",55,36,0x404040);
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_ZBIAS,1));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_ZBIAS,&value));
    CHECK(value==1);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    SHOWS("one step of bias",55,36,0xa0a0a0);
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_ZBIAS,0));
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_ZFUNC,D3DCMP_LESSEQUAL));
    HR(IDirect3DDevice8_EndScene(dev));
    puts("PASS vertices, indices, textures and bias");
    return 1;
}
static int shaders(IDirect3DDevice8 *dev) {
    // oPos = v0, oD0 = v5 + c5. The layout gives c5 its value and takes places and colors from two streams.
    const DWORD vs[]={0xfffe0101,0x1,0xc00f0000,0x90e40000,0x2,0xd00f0000,0x90e40005,0xa0e40005,0xffff};
    const DWORD ps[]={0xffff0101,0x5,0x800f0000,0x90e40000,0xa0e40001,0xffff}; // r0 = v0 * c1
    const float add[4]={0.25f,0,0,0}, half[4]={1,0.5f,1,1};
    DWORD layout[]={D3DVSD_STREAM(0),D3DVSD_SKIP(1),D3DVSD_REG(0,D3DVSDT_FLOAT4),D3DVSD_STREAM(1),D3DVSD_REG(5,D3DVSDT_D3DCOLOR),
        D3DVSD_CONST(5,1),0,0,0,0,D3DVSD_END()};
    memcpy(layout+6,add,16);
    struct { float unused, x, y, z, w; } places[4];
    DWORD colors[4], handle, other, got, size=0, back[16], *c;
    IDirect3DVertexBuffer8 *a, *b;
    void *to;
    for (int i=0;i<4;i++) { places[i].unused=9; places[i].x=i&1 ? 0.5f : -0.5f; places[i].y=i&2 ? -0.5f : 0.5f; places[i].z=0.5f; places[i].w=1; colors[i]=0xff408020; }
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof places,0,0,D3DPOOL_MANAGED,&a));
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof colors,0,0,D3DPOOL_MANAGED,&b));
    HR(IDirect3DVertexBuffer8_Lock(a,0,0,(BYTE **)&to,0));
    memcpy(to,places,sizeof places);
    HR(IDirect3DVertexBuffer8_Unlock(a));
    HR(IDirect3DVertexBuffer8_Lock(b,0,0,(BYTE **)&c,0));
    memcpy(c,colors,sizeof colors);
    HR(IDirect3DVertexBuffer8_Unlock(b));
    HR(IDirect3DDevice8_CreateVertexShader(dev,layout,vs,&handle,0));
    HR(IDirect3DDevice8_CreatePixelShader(dev,ps,&other));
    CHECK((handle&1) || !project);
    HR(IDirect3DDevice8_GetVertexShaderFunction(dev,handle,NULL,&size));
    CHECK(size==sizeof vs);
    HR(IDirect3DDevice8_GetVertexShaderFunction(dev,handle,back,&size));
    CHECK(!memcmp(back,vs,sizeof vs));
    HR(IDirect3DDevice8_GetVertexShaderDeclaration(dev,handle,NULL,&size));
    CHECK(size==sizeof layout);
    HR(IDirect3DDevice8_BeginScene(dev));
    HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,a,sizeof *places));
    HR(IDirect3DDevice8_SetStreamSource(dev,1,b,4));
    HR(IDirect3DDevice8_SetVertexShader(dev,handle));
    HR(IDirect3DDevice8_GetVertexShader(dev,&got));
    CHECK(got==handle);
    HR(IDirect3DDevice8_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
    SHOWS("a vertex shader with its own constant",32,24,0x808020);
    HR(IDirect3DDevice8_SetPixelShader(dev,other));
    HR(IDirect3DDevice8_GetPixelShader(dev,&got));
    CHECK(got==other);
    HR(IDirect3DDevice8_SetPixelShaderConstant(dev,1,half,1));
    HR(IDirect3DDevice8_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
    SHOWS("a pixel shader",32,24,0x804020);
    HR(IDirect3DDevice8_SetPixelShader(dev,0));
    HR(IDirect3DDevice8_DeletePixelShader(dev,other));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    HR(IDirect3DDevice8_DeleteVertexShader(dev,handle));
    REFUSED(IDirect3DDevice8_SetVertexShader(dev,handle));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,NULL,0));
    HR(IDirect3DDevice8_SetStreamSource(dev,1,NULL,0));
    HR(IDirect3DDevice8_EndScene(dev));
    CHECK(!IDirect3DVertexBuffer8_Release(a) && !IDirect3DVertexBuffer8_Release(b));
    puts("PASS shaders by number");
    return 1;
}
static int copies(IDirect3DDevice8 *dev) {
    IDirect3DSurface8 *image, *target, *level, *back, *depth;
    IDirect3DTexture8 *t, *managed;
    D3DLOCKED_RECT l;
    DWORD got[3];
    const RECT parts[2]={{0,0,4,4},{8,8,16,12}};
    const POINT places[2]={{20,2},{0,0}}, at[3]={{21,3},{3,3},{10,10}};
    HR(IDirect3DDevice8_CreateImageSurface(dev,32,16,D3DFMT_X8R8G8B8,&image));
    HR(IDirect3DSurface8_LockRect(image,&l,NULL,0));
    for (int y=0;y<16;y++) for (int x=0;x<32;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=x<8 ? 0x112233 : 0x445566;
    HR(IDirect3DSurface8_UnlockRect(image));
    // Memory to a target, in parts
    HR(IDirect3DDevice8_CreateRenderTarget(dev,32,16,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,FALSE,&target));
    HR(IDirect3DDevice8_GetRenderTarget(dev,&back));
    HR(IDirect3DDevice8_GetDepthStencilSurface(dev,&depth));
    HR(IDirect3DDevice8_SetRenderTarget(dev,target,NULL));
    HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET,0x778899,1,0));
    HR(IDirect3DDevice8_CopyRects(dev,image,parts,2,target,places));
    CHECK(look(dev,target,3,at,got));
    CHECK(got[0]==0x112233 && got[1]==0x445566 && got[2]==0x778899);
    HR(IDirect3DDevice8_SetRenderTarget(dev,back,depth));
    // A target to a texture that cannot be drawn into, and to one that the runtime manages
    HR(IDirect3DDevice8_CreateTexture(dev,32,16,1,0,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&t));
    HR(IDirect3DTexture8_GetSurfaceLevel(t,0,&level));
    HR(IDirect3DDevice8_CopyRects(dev,target,NULL,0,level,NULL));
    if (project) { CHECK(look(dev,level,3,at,got)); CHECK(got[0]==0x112233 && got[1]==0x445566 && got[2]==0x778899); }
    IDirect3DSurface8_Release(level);
    HR(IDirect3DDevice8_CreateTexture(dev,32,16,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&managed));
    HR(IDirect3DTexture8_GetSurfaceLevel(managed,0,&level));
    HR(IDirect3DDevice8_CopyRects(dev,target,NULL,0,level,NULL));
    CHECK(look(dev,level,3,at,got));
    CHECK(got[0]==0x112233 && got[1]==0x445566 && got[2]==0x778899);
    REFUSED(IDirect3DDevice8_CopyRects(dev,image,AREA(0,0,33,4),1,target,NULL));
    IDirect3DSurface8_Release(level);
    IDirect3DSurface8_Release(back);
    IDirect3DSurface8_Release(depth);
    CHECK(!IDirect3DSurface8_Release(image) && !IDirect3DSurface8_Release(target) && !IDirect3DTexture8_Release(t) && !IDirect3DTexture8_Release(managed));
    puts("PASS copies of parts");
    return 1;
}
static int blocks(IDirect3DDevice8 *dev) {
    DWORD all, some, value;
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_TEXTUREFACTOR,0x11));
    HR(IDirect3DDevice8_CreateStateBlock(dev,D3DSBT_ALL,&all));
    HR(IDirect3DDevice8_BeginStateBlock(dev));
    HR(IDirect3DDevice8_SetRenderState(dev,D3DRS_TEXTUREFACTOR,0x22));
    HR(IDirect3DDevice8_EndStateBlock(dev,&some));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_TEXTUREFACTOR,&value));
    CHECK(value==0x11 && all && some && all!=some);
    HR(IDirect3DDevice8_ApplyStateBlock(dev,some));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_TEXTUREFACTOR,&value));
    CHECK(value==0x22);
    HR(IDirect3DDevice8_ApplyStateBlock(dev,all));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_TEXTUREFACTOR,&value));
    CHECK(value==0x11);
    HR(IDirect3DDevice8_DeleteStateBlock(dev,all));
    HR(IDirect3DDevice8_DeleteStateBlock(dev,some));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_POINTSIZE_MIN,&value));
    printf("smallest point %08lx\n",value);
    puts("PASS state blocks by number");
    return 1;
}
#include "more.h"
static int run(void) {
    WNDCLASSA wc={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetal8"};
    char path[MAX_PATH], exe[MAX_PATH];
    HMODULE dll=LoadLibraryA("d3d8.dll");
    CHECK(dll && RegisterClassA(&wc));
    create8=(void *)GetProcAddress(dll,"Direct3DCreate8");
    CHECK(create8 && GetProcAddress(dll,"ValidateVertexShader") && GetProcAddress(dll,"ValidatePixelShader") && GetProcAddress(dll,"DebugSetMute"));
    GetModuleFileNameA(dll,path,MAX_PATH);
    GetModuleFileNameA(NULL,exe,MAX_PATH);
    // Wine reports a builtin at its place in the system folder.
    if (GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0)) CHECK(GetSystemDirectoryA(exe,MAX_PATH-10) && strcat(exe,"\\"));
    strcpy(strrchr(exe,'\\'),"\\d3d8.dll");
    CHECK(!project || !_stricmp(exe,path));
    win=CreateWindowA("LegacyMetal8","LegacyMetal Direct3D 8",WS_OVERLAPPEDWINDOW,140,80,W+40,H+60,NULL,NULL,NULL,NULL);
    CHECK(win);
    if (!hidden) { ShowWindow(win,SW_SHOW); SetWindowPos(win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE); SetForegroundWindow(win); Sleep(200); }
    IDirect3D8 *d3d=create8(D3D_SDK_VERSION);
    CHECK(d3d && adapters(d3d));
    IDirect3DDevice8 *dev;
    D3DPRESENT_PARAMETERS p=windowed();
    p.FullScreen_PresentationInterval=D3DPRESENT_INTERVAL_ONE; // Only for full screens
    if (SUCCEEDED(IDirect3D8_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&dev))) {
        puts("differs an interval in a window is accepted");
        CHECK(!project && !IDirect3DDevice8_Release(dev));
    }
    p=windowed();
    HR(IDirect3D8_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&dev));
    DWORD tested;
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_ZENABLE,&tested));
    CHECK(refs(dev)==1 && tested==D3DZB_TRUE);
    CHECK(more_checks(d3d,dev) && objects(d3d,dev) && draws(dev) && shaders(dev) && copies(dev) && blocks(dev));
    for (int i=0;i<2;i++) {
        HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET,i ? 0x3060c0 : 0xc06030,1,0));
        HR(IDirect3DDevice8_Present(dev,NULL,NULL,NULL,NULL));
        presents++;
        if (i) break;
        p=windowed();
        HR(IDirect3DDevice8_Reset(dev,&p));
        CHECK(draws(dev));
    }
    CHECK(windows(d3d,dev));
    if (project) CHECK(fullscreen(dev)); // Wine needs a display that has this mode
    CHECK(!GetModuleHandleA("d3d9.dll") || !project); // Nothing of the next version is loaded
    CHECK(IDirect3DDevice8_Release(dev)==0);
    CHECK(threads(d3d));
    CHECK(IDirect3D8_Release(d3d)==0);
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
    printf("PASS probe presents=%d\n",presents);
    return 0;
}
