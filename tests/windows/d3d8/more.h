// Textures of all kinds, light, curves, palettes, samples, windows, threads and shader models. Included by probe.c.
#include <d3dcommon.h>
#include <math.h>
typedef HRESULT (WINAPI *Assemble)(const void *,SIZE_T,const char *,const void *,void *,UINT,ID3DBlob **,ID3DBlob **);
#define STATE(s,v) HR(IDirect3DDevice8_SetRenderState(dev,s,v))
#define STAGE(n,s,v) HR(IDirect3DDevice8_SetTextureStageState(dev,n,s,v))
#define WIPE(c) HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,c,1,0))
#define STRIP(v) HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *(v)))
static DWORD bits(float f) { DWORD d; memcpy(&d,&f,4); return d; }
static DWORD rgb(double r,double g,double b) {
    const double c[]={r,g,b};
    DWORD out=0;
    for (int i=0;i<3;i++) out=out<<8|(DWORD)((c[i]<0 ? 0 : c[i]>1 ? 1 : c[i])*255+0.5);
    return out;
}
static int near_to(IDirect3DDevice8 *dev,int line,const char *what,int x,int y,DWORD wanted,int limit) {
    IDirect3DSurface8 *target;
    DWORD got;
    const POINT at={x,y};
    HR(IDirect3DDevice8_GetRenderTarget(dev,&target));
    CHECK(look(dev,target,1,&at,&got));
    IDirect3DSurface8_Release(target);
    if (same(got,wanted&0xffffff,limit)) return 1;
    printf("%s line %d %s at %d,%d is %06lx not %06lx\n",project ? "FAIL" : "differs",line,what,x,y,got,wanted&0xffffff);
    return !project;
}
#define CLOSE(what,x,y,c,l) CHECK(near_to(dev,__LINE__,what,x,y,c,l))
static int fill(IDirect3DVertexBuffer8 *b,const void *data,UINT size) {
    BYTE *to;
    HR(IDirect3DVertexBuffer8_Lock(b,0,size,&to,0));
    memcpy(to,data,size);
    HR(IDirect3DVertexBuffer8_Unlock(b));
    return 1;
}
static int textured(IDirect3DDevice8 *dev,int on) {
    STAGE(0,D3DTSS_COLOROP,on ? D3DTOP_SELECTARG1 : D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    if (!on) HR(IDirect3DDevice8_SetTexture(dev,0,NULL));
    return 1;
}

typedef struct { float x, y, z, w, u[3]; } Solid;
#define SOLID (D3DFVF_XYZRHW|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE3(0))
static int solid(IDirect3DDevice8 *dev,const float *u) {
    Solid v[4];
    for (int i=0;i<4;i++) { v[i]=(Solid){i&1 ? W : 0,i&2 ? H : 0,0.5f,1,{u[0],u[1],u[2]}}; }
    STRIP(v);
    return 1;
}
static int solids(IDirect3DDevice8 *dev) {
    IDirect3DCubeTexture8 *cube, *whole;
    IDirect3DVolumeTexture8 *t, *all;
    IDirect3DSurface8 *face, *back, *depth;
    IDirect3DVolume8 *level;
    D3DLOCKED_RECT l;
    D3DLOCKED_BOX b;
    D3DVOLUME_DESC d;
    HR(IDirect3DDevice8_SetVertexShader(dev,SOLID));
    CHECK(textured(dev,1));
    HR(IDirect3DDevice8_CreateCubeTexture(dev,2,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&cube));
    CHECK(IDirect3DCubeTexture8_GetType(cube)==D3DRTYPE_CUBETEXTURE);
    for (int f=0;f<6;f++) {
        HR(IDirect3DCubeTexture8_LockRect(cube,f,0,&l,NULL,0));
        for (int i=0;i<4;i++) ((DWORD *)((BYTE *)l.pBits+i/2*l.Pitch))[i%2]=(f+1)*0x200000|i*0x3000|0x10;
        HR(IDirect3DCubeTexture8_UnlockRect(cube,f,0));
    }
    HR(IDirect3DCubeTexture8_GetCubeMapSurface(cube,D3DCUBEMAP_FACE_NEGATIVE_Y,0,&face));
    HR(IDirect3DSurface8_GetContainer(face,&IID_IDirect3DCubeTexture8,(void **)&whole));
    CHECK(whole==cube);
    IDirect3DCubeTexture8_Release(whole);
    IDirect3DSurface8_Release(face);
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)cube));
    STAGE(0,D3DTSS_MAGFILTER,D3DTEXF_POINT);
    for (int f=0;f<6;f++) for (int i=0;i<4;i++) {
        const float s=i&1 ? 0.5f : -0.5f, u=i&2 ? 0.5f : -0.5f;
        const float way[6][3]={{1,-u,-s},{-1,-u,s},{s,1,u},{s,-1,-u},{s,-u,1},{-s,-u,-1}};
        CHECK(solid(dev,way[f]));
        SHOWS("a side of a cube",20,20,(DWORD)((f+1)*0x200000|i*0x3000|0x10));
    }
    CHECK(textured(dev,0) && !IDirect3DCubeTexture8_Release(cube));
    // Draw into the sides, then look at them
    HR(IDirect3DDevice8_CreateCubeTexture(dev,64,1,D3DUSAGE_RENDERTARGET,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&cube));
    HR(IDirect3DDevice8_GetRenderTarget(dev,&back));
    HR(IDirect3DDevice8_GetDepthStencilSurface(dev,&depth));
    for (int f=0;f<6;f++) {
        HR(IDirect3DCubeTexture8_GetCubeMapSurface(cube,f,0,&face));
        HR(IDirect3DDevice8_SetRenderTarget(dev,face,NULL));
        HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET,(f+1)*0x102030,1,0));
        IDirect3DSurface8_Release(face);
    }
    HR(IDirect3DDevice8_SetRenderTarget(dev,back,depth));
    IDirect3DSurface8_Release(back);
    IDirect3DSurface8_Release(depth);
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)cube));
    CHECK(textured(dev,1));
    for (int f=0;f<6;f++) {
        const float way[3]={f==0 ? 1 : f==1 ? -1 : 0,f==2 ? 1 : f==3 ? -1 : 0,f==4 ? 1 : f==5 ? -1 : 0};
        CHECK(solid(dev,way));
        SHOWS("a drawn side of a cube",20,20,(DWORD)(f+1)*0x102030);
    }
    CHECK(textured(dev,0) && !IDirect3DCubeTexture8_Release(cube));
    HR(IDirect3DDevice8_CreateVolumeTexture(dev,2,2,4,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&t));
    HR(IDirect3DVolumeTexture8_GetVolumeLevel(t,0,&level));
    HR(IDirect3DVolume8_GetContainer(level,&IID_IDirect3DVolumeTexture8,(void **)&all));
    HR(IDirect3DVolume8_GetDesc(level,&d));
    CHECK(all==t && d.Width==2 && d.Height==2 && d.Depth==4 && d.Size==64 && d.Type==D3DRTYPE_VOLUME);
    IDirect3DVolumeTexture8_Release(all);
    HR(IDirect3DVolume8_LockBox(level,&b,NULL,0));
    for (int i=0;i<16;i++) ((DWORD *)((BYTE *)b.pBits+i/4*b.SlicePitch+i/2%2*b.RowPitch))[i%2]=i*0x0f0a05;
    HR(IDirect3DVolume8_UnlockBox(level));
    IDirect3DVolume8_Release(level);
    const D3DBOX part={1,0,2,1,2,3};
    HR(IDirect3DVolumeTexture8_LockBox(t,0,&b,&part,0));
    *(DWORD *)b.pBits=0xabcdef;
    HR(IDirect3DVolumeTexture8_UnlockBox(t,0));
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)t));
    CHECK(textured(dev,1));
    for (int i=0;i<16;i++) {
        const float at[3]={(i%2)*0.5f+0.25f,(i/2%2)*0.5f+0.25f,(i/4)*0.25f+0.125f};
        CHECK(solid(dev,at));
        SHOWS("a texel of a volume",20,20,i==9 ? 0xabcdef : (DWORD)i*0x0f0a05);
    }
    CHECK(textured(dev,0) && !IDirect3DVolumeTexture8_Release(t));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    puts("PASS cube and volume textures");
    return 1;
}

typedef struct { float x, y, z, nx, ny, nz; } Lit;
static int lights(IDirect3DDevice8 *dev) {
    const D3DMATERIAL8 m={.Diffuse={1,0.5f,1,1},.Ambient={0.5f,1,0.25f,0},.Specular={1,1,1,0},.Emissive={0.1f,0,0.2f,0},.Power=10};
    const D3DLIGHT8 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={0.8f,0.4f,0.2f,0},.Direction={0,0,3}},
        lamp={.Type=D3DLIGHT_POINT,.Diffuse={0.4f,0.8f,0.4f,0},.Position={0,0,-1.5f},.Range=10,.Attenuation0=0,.Attenuation1=1};
    D3DLIGHT8 got;
    D3DMATERIAL8 back;
    BOOL on;
    Lit v[4];
    for (int i=0;i<4;i++) v[i]=(Lit){i&1 ? 0.1f : -0.1f,i&2 ? -0.1f : 0.1f,0.5f,0,0,-1};
    HR(IDirect3DDevice8_SetVertexShader(dev,D3DFVF_XYZ|D3DFVF_NORMAL));
    HR(IDirect3DDevice8_SetMaterial(dev,&m));
    HR(IDirect3DDevice8_GetMaterial(dev,&back));
    CHECK(!memcmp(&back,&m,sizeof m));
    STATE(D3DRS_LIGHTING,TRUE);
    STATE(D3DRS_AMBIENT,0x336699);
    WIPE(0);
    STRIP(v);
    CLOSE("ambient light",32,24,rgb(0.1+0.5*0.2,0.4,0.2+0.25*0.6),2);
    HR(IDirect3DDevice8_SetLight(dev,2,&sun));
    HR(IDirect3DDevice8_GetLight(dev,2,&got));
    CHECK(!memcmp(&got,&sun,sizeof sun));
    HR(IDirect3DDevice8_LightEnable(dev,2,TRUE));
    HR(IDirect3DDevice8_GetLightEnable(dev,2,&on));
    CHECK(on);
    STATE(D3DRS_AMBIENT,0);
    STRIP(v);
    CLOSE("a distant light",32,24,rgb(0.1+0.8,0.2,0.2+0.2),2);
    HR(IDirect3DDevice8_LightEnable(dev,2,FALSE));
    HR(IDirect3DDevice8_SetLight(dev,0,&lamp));
    HR(IDirect3DDevice8_LightEnable(dev,0,TRUE));
    STRIP(v);
    CLOSE("a lamp two units away",32,24,rgb(0.1+0.2,0.2,0.2+0.2),2);
    HR(IDirect3DDevice8_LightEnable(dev,0,FALSE));
    STATE(D3DRS_LIGHTING,FALSE);
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    puts("PASS lights and materials");
    return 1;
}
static int stages(IDirect3DDevice8 *dev) {
    Vertex v[4];
    quad(v,0,0,W,H,0.5f,0xff804020);
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    // Diffuse into the spare register, then factor + diffuse * spare
    STATE(D3DRS_TEXTUREFACTOR,0xff102030);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_RESULTARG,D3DTA_TEMP);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_MULTIPLYADD);
    STAGE(1,D3DTSS_COLORARG0,D3DTA_TFACTOR);
    STAGE(1,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
    STAGE(1,D3DTSS_COLORARG2,D3DTA_TEMP);
    STRIP(v);
    CLOSE("two stages with a spare register",20,20,rgb(16/255.+128*128/65025.,32/255.+64*64/65025.,48/255.+32*32/65025.),2);
    STAGE(0,D3DTSS_RESULTARG,D3DTA_CURRENT);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    STAGE(1,D3DTSS_COLORARG0,D3DTA_CURRENT);
    puts("PASS texture stages with three arguments and a spare register");
    return 1;
}

typedef struct { float x, y, z; DWORD color; } Bent;
static int curves(IDirect3DDevice8 *dev) {
    if (!project) { puts("differs no curved patches here"); return 1; }
    const float four[4]={4,4,4,4}, three[3]={6,6,6};
    const D3DRECTPATCH_INFO info={0,0,4,4,4,D3DBASIS_BEZIER,D3DORDER_CUBIC};
    const D3DTRIPATCH_INFO corner={0,10,D3DBASIS_BEZIER,D3DORDER_CUBIC};
    Bent grid[16], tri[10];
    IDirect3DVertexBuffer8 *b;
    DWORD handle, plain[]={D3DVSD_STREAM(0),D3DVSD_REG(D3DVSDE_POSITION,D3DVSDT_FLOAT3),D3DVSD_REG(D3DVSDE_DIFFUSE,D3DVSDT_D3DCOLOR),D3DVSD_END()},
        made[]={D3DVSD_STREAM(0),D3DVSD_REG(D3DVSDE_POSITION,D3DVSDT_FLOAT3),D3DVSD_STREAM_TESS(),D3DVSD_TESSNORMAL(D3DVSDE_POSITION,D3DVSDE_NORMAL),D3DVSD_TESSUV(D3DVSDE_TEXCOORD0),D3DVSD_END()};
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof grid,0,0,D3DPOOL_MANAGED,&b));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,b,sizeof *grid));
    HR(IDirect3DDevice8_CreateVertexShader(dev,plain,NULL,&handle,0));
    HR(IDirect3DDevice8_SetVertexShader(dev,handle));
    for (int i=0;i<16;i++) grid[i]=(Bent){-0.5f+(i&3)/3.f,0.5f-(i>>2)/3.f,0.5f,i/4==1 || i/4==2 ? 0xff800000 : 0xff000000};
    CHECK(fill(b,grid,sizeof grid));
    WIPE(0x0000ff);
    HR(IDirect3DDevice8_DrawRectPatch(dev,3,four,&info));
    CLOSE("the middle of a patch",32,24,rgb(128/255.*0.75,0,0),2);
    CLOSE("beside a patch",10,24,0x0000ff,0);
    WIPE(0);
    HR(IDirect3DDevice8_DrawRectPatch(dev,3,NULL,NULL));
    CLOSE("a patch that is kept",32,24,rgb(128/255.*0.75,0,0),2);
    HR(IDirect3DDevice8_DeletePatch(dev,3));
    REFUSED(IDirect3DDevice8_DeletePatch(dev,3));
    for (int row=0,i=0;row<4;row++) for (int c=0;c<=row;c++,i++) tri[i]=(Bent){(c-row/2.f)/2,0.75f-row*0.5f,0.5f,i==4 ? 0xffff0000 : 0xff000000};
    CHECK(fill(b,tri,sizeof tri));
    WIPE(0x0000ff);
    HR(IDirect3DDevice8_DrawTriPatch(dev,0,three,&corner));
    CLOSE("the middle of a triangle",32,30,rgb(6/27.,0,0),2);
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    HR(IDirect3DDevice8_DeleteVertexShader(dev,handle));
    // The layout asks the patch for a normal and for coordinates.
    const D3DMATERIAL8 m={.Diffuse={1,1,1,1}};
    const D3DLIGHT8 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={1,0.5f,0.25f,0},.Direction={0,0,1}};
    IDirect3DTexture8 *t;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice8_CreateVertexShader(dev,made,NULL,&handle,0));
    HR(IDirect3DDevice8_SetVertexShader(dev,handle));
    HR(IDirect3DDevice8_SetMaterial(dev,&m));
    HR(IDirect3DDevice8_SetLight(dev,0,&sun));
    HR(IDirect3DDevice8_LightEnable(dev,0,TRUE));
    STATE(D3DRS_LIGHTING,TRUE);
    STATE(D3DRS_NORMALIZENORMALS,TRUE);
    CHECK(fill(b,grid,sizeof grid));
    WIPE(0);
    HR(IDirect3DDevice8_DrawRectPatch(dev,0,four,&info));
    CLOSE("a normal that the patch made",32,24,rgb(1,0.5,0.25),2);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_NORMALIZENORMALS,FALSE);
    HR(IDirect3DDevice8_LightEnable(dev,0,FALSE));
    HR(IDirect3DDevice8_CreateTexture(dev,2,2,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&t));
    HR(IDirect3DTexture8_LockRect(t,0,&l,NULL,0));
    for (int i=0;i<4;i++) ((DWORD *)((BYTE *)l.pBits+i/2*l.Pitch))[i%2]=0x203040*(i+1);
    HR(IDirect3DTexture8_UnlockRect(t,0));
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)t));
    CHECK(textured(dev,1));
    HR(IDirect3DDevice8_DrawRectPatch(dev,0,four,&info));
    for (int i=0;i<4;i++) CLOSE("coordinates that the patch made",i&1 ? 40 : 24,i&2 ? 30 : 18,0x203040*(i+1),1);
    CHECK(textured(dev,0) && !IDirect3DTexture8_Release(t));
    // Triangles that are rounded by their normals
    const Lit v[3]={{-0.5f,0,0.5f,-0.6f,0.8f,0},{0.5f,0,0.5f,0.6f,0.8f,0},{0,-0.75f,0.5f,0,-1,0}};
    HR(IDirect3DDevice8_SetVertexShader(dev,D3DFVF_XYZ|D3DFVF_NORMAL));
    for (int i=0;i<2;i++) {
        STATE(D3DRS_PATCHSEGMENTS,bits(i ? 6.f : 1.f));
        WIPE(0x0000ff);
        HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
        printf("rounded %d: ",i);
        const POINT at[2]={{32,22},{32,27}};
        DWORD got[2];
        IDirect3DSurface8 *target;
        HR(IDirect3DDevice8_GetRenderTarget(dev,&target));
        CHECK(look(dev,target,2,at,got));
        IDirect3DSurface8_Release(target);
        printf("above the edge %06lx below %06lx\n",got[0],got[1]);
        CHECK(got[1]!=0xff && (got[0]!=0xff)==i);
    }
    STATE(D3DRS_PATCHSEGMENTS,bits(1));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    HR(IDirect3DDevice8_DeleteVertexShader(dev,handle));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,NULL,0));
    CHECK(!IDirect3DVertexBuffer8_Release(b));
    puts("PASS curved patches with made normals, and rounded triangles");
    return 1;
}

static int palettes(IDirect3D8 *d3d,IDirect3DDevice8 *dev) {
    PALETTEENTRY one[256], two[256], got[256];
    IDirect3DTexture8 *t;
    D3DLOCKED_RECT l;
    UINT now;
    Vertex v[4];
    if (FAILED(IDirect3D8_CheckDeviceFormat(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,0,D3DRTYPE_TEXTURE,D3DFMT_P8))) { CHECK(!project); puts("differs no palettes here"); return 1; }
    for (int i=0;i<256;i++) { one[i]=(PALETTEENTRY){i,255-i,i/2,255}; two[i]=(PALETTEENTRY){255-i,i,0x40,255}; }
    HR(IDirect3DDevice8_SetPaletteEntries(dev,1,one));
    HR(IDirect3DDevice8_SetPaletteEntries(dev,2,two));
    HR(IDirect3DDevice8_GetPaletteEntries(dev,2,got));
    CHECK(!memcmp(got,two,sizeof two));
    HR(IDirect3DDevice8_CreateTexture(dev,2,2,1,0,D3DFMT_P8,D3DPOOL_MANAGED,&t));
    HR(IDirect3DTexture8_LockRect(t,0,&l,NULL,0));
    for (int i=0;i<4;i++) ((BYTE *)l.pBits)[i/2*l.Pitch+i%2]=i*70+10;
    HR(IDirect3DTexture8_UnlockRect(t,0));
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)t));
    CHECK(textured(dev,1));
    quad(v,0,0,W,H,0.5f,0);
    for (int p=1;p<3;p++) {
        const PALETTEENTRY *e=p==1 ? one : two;
        HR(IDirect3DDevice8_SetCurrentTexturePalette(dev,p));
        HR(IDirect3DDevice8_GetCurrentTexturePalette(dev,&now));
        CHECK(now==(UINT)p);
        STRIP(v);
        for (int i=0;i<4;i++) { const PALETTEENTRY c=e[i*70+10]; CLOSE("a palette",i&1 ? 48 : 16,i&2 ? 36 : 12,(DWORD)(c.peRed<<16|c.peGreen<<8|c.peBlue),1); }
    }
    CHECK(textured(dev,0) && !IDirect3DTexture8_Release(t));
    puts("PASS palettes");
    return 1;
}

static Assemble assemble;
static int bytecode(const char *source,ID3DBlob **code) {
    ID3DBlob *errors=NULL;
    HRESULT hr=assemble(source,strlen(source),NULL,NULL,NULL,0,code,&errors);
    if (FAILED(hr)) printf("FAIL %08lx %s\n%s\n",(DWORD)hr,errors ? (char *)errors->lpVtbl->GetBufferPointer(errors) : "",source);
    if (errors) errors->lpVtbl->Release(errors);
    return SUCCEEDED(hr);
}
typedef struct { float x, y, z, w; DWORD color; float t[4][3]; } Wide;
#define WIDE (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX4|D3DFVF_TEXCOORDSIZE3(0)|D3DFVF_TEXCOORDSIZE3(1)|D3DFVF_TEXCOORDSIZE3(2)|D3DFVF_TEXCOORDSIZE3(3))
static DWORD tile(int x,int y) { return 0xff000000|(x*60+30)<<16|(y*60+30)<<8|0x40; }
static int models(IDirect3DDevice8 *dev) {
    static const struct { const char *name, *source; DWORD first; float t[4][3]; DWORD expected; } all[]={
        {"cnd","ps_1_1\ndef c1, 1, 0, 0, 1\ndef c2, 0, 1, 0, 1\nmov r0.a, v0.a\ncnd r0, r0.a, c1, c2\n",0,{{0}},0xff0000},
        {"scaled results","ps_1_1\nmov_x2 r0, v0\nmul_d2 r0, r0, c0\n",0,{{0}},0x804020},
        {"bias and complement","ps_1_1\nmov r0, 1-v0\nadd r0, r0, v0_bias\n",0,{{0}},0x808080},
        {"cmp","ps_1_2\ndef c1, -1, 1, 0, 1\ndef c2, 0.2, 0.4, 0.6, 1\ncmp r0, c1, c2, v0\n",0,{{0}},0x806699},
        {"dp4","ps_1_2\ndef c1, 0.5, 0.25, 0.5, 0.125\ndp4 r0, c1, c0\n",0,{{0}},0xffffff},
        {"texreg2rgb","ps_1_2\ntex t0\ntexreg2rgb t1, t0\nmov r0, t1\n",0xff60e000,{{0}},0x5ad240},
        {"texdp3tex","ps_1_2\ntex t0\ntexdp3tex t1, t0\nmov r0, t1\n",0xffff00ff,{{0},{0.25f,9,0.375f}},0x961e40},
        {"texm3x2tex","ps_1_3\ntex t0\ntexm3x2pad t1, t0\ntexm3x2tex t2, t0\nmov r0, t2\n",0xffff00ff,{{0},{0.25f,9,0.375f},{0.125f,9,0.25f}},0x965a40},
        {"phases","ps_1_4\ntexld r0, t0\ntexcrd r1.rgb, t1\nadd r2.rgb, r0, r1\nphase\ntexld r1, r2\nmov r0, r1\n",0xff400000,{{0},{0.375f,0.375f,0}},0x965a40},
        {"bem","ps_1_4\ntexld r0, t0\ntexcrd r2.rgb, t1\nphase\nbem r1.rg, r2, r0\nmov r0, r1.r\n",0xffff00ff,{{0},{0.25f,0,0}},0x808080},
        {"colors after the phase","ps_1_4\ntexcrd r0.rgb, t0\nphase\nadd r0.rgb, r0, v0\nmov r0.a, c0.a\n",0,{{0.25f,0,0.5f}},0xc040a0},
    };
    const float white[4]={1,1,1,1};
    IDirect3DTexture8 *one, *tiles;
    D3DLOCKED_RECT l;
    HMODULE tools=LoadLibraryA("d3dcompiler_47.dll");
    DWORD handle;
    ID3DBlob *code;
    Wide v[4];
    CHECK(tools && (assemble=(void *)GetProcAddress(tools,"D3DAssemble")));
    HR(IDirect3DDevice8_CreateTexture(dev,1,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&one));
    HR(IDirect3DDevice8_CreateTexture(dev,4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tiles));
    HR(IDirect3DTexture8_LockRect(tiles,0,&l,NULL,0));
    for (int i=0;i<16;i++) ((DWORD *)((BYTE *)l.pBits+i/4*l.Pitch))[i%4]=tile(i%4,i/4);
    HR(IDirect3DTexture8_UnlockRect(tiles,0));
    HR(IDirect3DDevice8_SetTexture(dev,0,(IDirect3DBaseTexture8 *)one));
    for (int i=1;i<4;i++) HR(IDirect3DDevice8_SetTexture(dev,i,(IDirect3DBaseTexture8 *)tiles));
    HR(IDirect3DDevice8_SetVertexShader(dev,WIDE));
    STAGE(1,D3DTSS_BUMPENVMAT00,bits(0.25f));
    for (size_t i=0;i<sizeof all/sizeof *all;i++) {
        HR(IDirect3DTexture8_LockRect(one,0,&l,NULL,0));
        *(DWORD *)l.pBits=all[i].first;
        HR(IDirect3DTexture8_UnlockRect(one,0));
        CHECK(bytecode(all[i].source,&code));
        HR(IDirect3DDevice8_CreatePixelShader(dev,code->lpVtbl->GetBufferPointer(code),&handle));
        code->lpVtbl->Release(code);
        HR(IDirect3DDevice8_SetPixelShader(dev,handle));
        HR(IDirect3DDevice8_SetPixelShaderConstant(dev,0,white,1));
        for (int n=0;n<4;n++) { v[n]=(Wide){n&1 ? W : 0,n&2 ? H : 0,0.5f,1,0xff804020,{{0}}}; memcpy(v[n].t,all[i].t,sizeof v[n].t); }
        // In model 1.4 the third stage reads what was looked up, so it takes the tiles as well.
        STRIP(v);
        CLOSE(all[i].name,20,20,all[i].expected,2);
        HR(IDirect3DDevice8_SetPixelShader(dev,0));
        HR(IDirect3DDevice8_DeletePixelShader(dev,handle));
    }
    STAGE(1,D3DTSS_BUMPENVMAT00,0);
    for (int i=0;i<4;i++) HR(IDirect3DDevice8_SetTexture(dev,i,NULL));
    CHECK(!IDirect3DTexture8_Release(one) && !IDirect3DTexture8_Release(tiles));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    puts("PASS pixel shaders of models 1.1 to 1.4");
    return 1;
}
static int layouts(IDirect3DDevice8 *dev) {
    // Several kinds of numbers, constants by an address, and a matrix
    static const char source[]="vs_1_1\ndef c9, 0.5, 0, 0, 1\nmov r0, c9.yyxw\nmad r0.xy, v0, c8.x, r0\nm4x4 oPos, r0, c4\nmov a0.x, v3.x\nmov r1, c[a0.x+20]\nadd oD0, r1, v5\n";
    const float unit[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}, scale[4]={1/100.f,0,0,0}, colors[2][4]={{0.25f,0,0,0},{0,0.25f,0,0}};
    const DWORD layout[]={D3DVSD_STREAM(0),D3DVSD_REG(0,D3DVSDT_SHORT2),D3DVSD_REG(3,D3DVSDT_FLOAT1),D3DVSD_REG(5,D3DVSDT_D3DCOLOR),D3DVSD_NOP(),D3DVSD_END()};
    struct { short x, y; float which; DWORD color; } v[4];
    ID3DBlob *code;
    DWORD handle;
    float got[4];
    CHECK(bytecode(source,&code));
    HR(IDirect3DDevice8_CreateVertexShader(dev,layout,code->lpVtbl->GetBufferPointer(code),&handle,0));
    code->lpVtbl->Release(code);
    HR(IDirect3DDevice8_SetVertexShader(dev,handle));
    HR(IDirect3DDevice8_SetVertexShaderConstant(dev,4,unit,4));
    HR(IDirect3DDevice8_SetVertexShaderConstant(dev,8,scale,1));
    HR(IDirect3DDevice8_SetVertexShaderConstant(dev,20,colors,2));
    HR(IDirect3DDevice8_GetVertexShaderConstant(dev,21,got,1));
    CHECK(!memcmp(got,colors[1],16));
    for (int w=0;w<2;w++) {
        for (int i=0;i<4;i++) { v[i].x=i&1 ? 50 : -50; v[i].y=i&2 ? -50 : 50; v[i].which=w; v[i].color=0xff204060; }
        WIPE(0);
        STRIP(v);
        CLOSE("a constant by its address",32,24,w ? 0x208060 : 0x604060,1);
        CLOSE("beside it",10,24,0,0);
    }
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    HR(IDirect3DDevice8_DeleteVertexShader(dev,handle));
    puts("PASS layouts with several types, address register and matrix");
    return 1;
}

// Dashed lines. A dashed line has to have the pixels of the whole one, at the places that the pattern picks.
typedef struct { float x, y, z; DWORD color; } Point3;
typedef struct { float x, y, z, w; DWORD color; } Point4;
#define PLACED (D3DFVF_XYZRHW|D3DFVF_DIFFUSE)
#define PATTERN(times,bits) ((DWORD)(bits)<<16|(times))
static int all_pixels(IDirect3DDevice8 *dev,DWORD *out) {
    static POINT at[W*H];
    IDirect3DSurface8 *target;
    for (int i=0;i<W*H;i++) at[i]=(POINT){i%W,i/W};
    HR(IDirect3DDevice8_GetRenderTarget(dev,&target));
    CHECK(look(dev,target,W*H,at,out));
    IDirect3DSurface8_Release(target);
    return 1;
}
// Lines or a strip of them, each longer to the side given by its larger step. Goes along every line pixel by pixel.
static int dashed(IDirect3DDevice8 *dev,const char *what,int strip,int lines,const void *v,UINT stride,const Point4 *on_screen,DWORD pattern) {
    static DWORD whole[W*H], cut[W*H], wanted[W*H];
    const D3DPRIMITIVETYPE type=strip ? D3DPT_LINESTRIP : D3DPT_LINELIST;
    int passed=0;
    STATE(D3DRS_LINEPATTERN,0);
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,type,lines,v,stride));
    CHECK(all_pixels(dev,whole));
    STATE(D3DRS_LINEPATTERN,pattern);
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,type,lines,v,stride));
    CHECK(all_pixels(dev,cut));
    STATE(D3DRS_LINEPATTERN,0);
    memset(wanted,0,sizeof wanted);
    for (int l=0;l<lines;l++) {
        const Point4 *a=on_screen+(strip ? l : l*2), *b=a+1;
        const float dx=b->x-a->x, dy=b->y-a->y;
        const int flat=fabsf(dx)>=fabsf(dy), from=(int)floorf((flat ? a->x : a->y)+0.5f), to=(int)floorf((flat ? b->x : b->y)+0.5f), way=to<from ? -1 : 1;
        if (!strip) passed=0;
        // The last pixel is only there when the line ends beyond its center. In a strip the next line begins with it.
        for (int p=from,last=strip && l+1<lines;last ? p!=to : p!=to+way;p+=way,passed++) {
            if (!(pattern>>(16+passed/(pattern&0xffff)%16)&1)) continue;
            // The pixel of the whole line in this row or column, near the exact place
            const float other=flat ? a->y+dy*(p-a->x)/dx : a->x+dx*(p-a->y)/dy;
            for (int o=(int)floorf(other);o<=(int)floorf(other)+1;o++) {
                const int x=flat ? p : o, y=flat ? o : p;
                if (x>=0 && y>=0 && x<W && y<H) wanted[y*W+x]=whole[y*W+x];
            }
        }
    }
    int drawn=0, wrong=0;
    for (int i=0;i<W*H;i++) {
        drawn+=cut[i]!=0;
        if (!same(cut[i],wanted[i],2) && wrong++<4) printf("%s %s at %d,%d is %06lx not %06lx, whole %06lx\n",project ? "FAIL" : "differs",what,i%W,i/W,cut[i],wanted[i],whole[i]);
    }
    if (project) CHECK(!wrong && drawn);
    return 1;
}
static int patterns(IDirect3DDevice8 *dev) {
    static DWORD now[W*H], before[W*H];
    const DWORD white=0xffffffff;
    D3DCAPS8 caps;
    DWORD value, block;
    HR(IDirect3DDevice8_GetDeviceCaps(dev,&caps));
    if (project) CHECK((caps.RasterCaps & D3DPRASTERCAPS_PAT) && (caps.PrimitiveMiscCaps & D3DPMISCCAPS_LINEPATTERNREP));
    else if (!(caps.RasterCaps & D3DPRASTERCAPS_PAT)) puts("differs patterned lines are not reported");
    HR(IDirect3DDevice8_SetVertexShader(dev,PLACED));
    CHECK(textured(dev,0));
    STATE(D3DRS_ZENABLE,FALSE);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    // In all directions, with a pattern that is not symmetrical
    const float ends[][4]={{4,10,52,10},{52,10,4,10},{8,4,8,44},{8,44,8,4},{4,4,52,30},{52,30,4,4},{50,3,30,45},{3.3f,5.7f,55.2f,20.4f},{-20,8,90,24},{30,-30,34,70}};
    for (size_t i=0;i<sizeof ends/sizeof *ends;i++) {
        const Point4 v[]={{ends[i][0],ends[i][1],0.5f,1,0xffff2010},{ends[i][2],ends[i][3],0.5f,1,0xff10ff80}};
        for (int times=1;times<4;times++) CHECK(dashed(dev,"a line",0,1,v,sizeof *v,v,PATTERN(times,0x0f35)));
        CHECK(dashed(dev,"a line of dots",0,1,v,sizeof *v,v,PATTERN(1,0xcccc)));
        CHECK(dashed(dev,"a line with every bit",0,1,v,sizeof *v,v,PATTERN(7,0xffff)));
    }
    // The pattern goes on along a strip and starts again with every line of a list.
    const Point4 bent[]={{5,5,0.5f,1,white},{26,5,0.5f,1,white},{26,35,0.5f,1,white},{7,35,0.5f,1,white}};
    CHECK(dashed(dev,"a strip",1,3,bent,sizeof *bent,bent,PATTERN(2,0x30f1)));
    CHECK(dashed(dev,"a list",0,2,bent,sizeof *bent,bent,PATTERN(2,0x30f1)));
    // The same strip with indices
    const WORD order[]={0,1,2,3};
    STATE(D3DRS_LINEPATTERN,PATTERN(2,0x30f1));
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_LINESTRIP,3,bent,sizeof *bent));
    CHECK(all_pixels(dev,before));
    WIPE(0);
    HR(IDirect3DDevice8_DrawIndexedPrimitiveUP(dev,D3DPT_LINESTRIP,0,4,3,order,D3DFMT_INDEX16,bent,sizeof *bent));
    CHECK(all_pixels(dev,now) && !memcmp(now,before,sizeof now));
    // No bit set draws nothing, and no length of a bit means no pattern.
    STATE(D3DRS_LINEPATTERN,PATTERN(1,0));
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_LINESTRIP,3,bent,sizeof *bent));
    if (project) SHOWS("a line without bits",10,5,0);
    STATE(D3DRS_LINEPATTERN,PATTERN(0,0x5555));
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_LINESTRIP,3,bent,sizeof *bent));
    SHOWS("a line without a length",10,5,0xffffff);
    SHOWS("its next pixel",11,5,0xffffff);
    // One color for each line
    Point4 one[]={{4,10,0.5f,1,0xffc04020},{52,10,0.5f,1,0xff20c040}};
    STATE(D3DRS_SHADEMODE,D3DSHADE_FLAT);
    CHECK(dashed(dev,"a flat line",0,1,one,sizeof *one,one,PATTERN(3,0x00f5)));
    STATE(D3DRS_SHADEMODE,D3DSHADE_GOURAUD);
    // Into the distance, where colors do not change evenly. Both ends are in front of the eye, then one is behind it.
    const D3DMATRIX away={{{1,0,0,0,0,1,0,0,0,0,1,1,0,0,-0.1f,0}}}, still={{{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}}};
    HR(IDirect3DDevice8_SetTransform(dev,D3DTS_WORLD,&still));
    HR(IDirect3DDevice8_SetTransform(dev,D3DTS_VIEW,&still));
    HR(IDirect3DDevice8_SetTransform(dev,D3DTS_PROJECTION,&away));
    HR(IDirect3DDevice8_SetVertexShader(dev,D3DFVF_XYZ|D3DFVF_DIFFUSE));
    const Point3 deep[]={{-0.8f,-0.5f,1,0xffff0000},{3,2,5,0xff00ff00}};
    const Point4 seen[]={{(1-0.8f)*W/2,(1+0.5f)*H/2,0,1,0},{1.6f*W/2,0.6f*H/2,0,1,0}};
    CHECK(dashed(dev,"a line into the distance",0,1,deep,sizeof *deep,seen,PATTERN(2,0x0f35)));
    const Point3 behind[]={{0.3f,0.2f,2,white},{0.3f,-3,-1,white}};
    STATE(D3DRS_LINEPATTERN,PATTERN(1,0x5555));
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_LINELIST,1,behind,sizeof *behind));
    CHECK(all_pixels(dev,now));
    int lit=0;
    for (int i=0;i<W*H;i++) lit+=now[i]!=0;
    if (project) CHECK(lit>4 && lit<H/2+2);
    HR(IDirect3DDevice8_SetTransform(dev,D3DTS_PROJECTION,&still));
    // Edges of triangles. One side of them can be left out.
    HR(IDirect3DDevice8_SetVertexShader(dev,PLACED));
    const Point4 corner[]={{6,6,0.5f,1,white},{46,6,0.5f,1,white},{6,40,0.5f,1,white}};
    STATE(D3DRS_FILLMODE,D3DFILL_WIREFRAME);
    STATE(D3DRS_LINEPATTERN,PATTERN(4,0x5555));
    for (int side=0;side<3;side++) {
        STATE(D3DRS_CULLMODE,side==0 ? D3DCULL_NONE : side==1 ? D3DCULL_CCW : D3DCULL_CW);
        WIPE(0);
        HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,corner,sizeof *corner));
        if (!project) continue;
        SHOWS("a dash of an edge",8,6,side<2 ? 0xffffff : 0);
        SHOWS("a gap of an edge",12,6,0);
        SHOWS("the next dash",16,6,side<2 ? 0xffffff : 0);
        SHOWS("the inside",12,12,0);
    }
    STATE(D3DRS_FILLMODE,D3DFILL_SOLID);
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    WIPE(0);
    HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,corner,sizeof *corner));
    SHOWS("a filled triangle has no pattern",12,12,0xffffff);
    // Blocks keep it.
    HR(IDirect3DDevice8_CreateStateBlock(dev,D3DSBT_PIXELSTATE,&block));
    STATE(D3DRS_LINEPATTERN,0);
    HR(IDirect3DDevice8_ApplyStateBlock(dev,block));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_LINEPATTERN,&value));
    CHECK(value==PATTERN(4,0x5555));
    HR(IDirect3DDevice8_DeleteStateBlock(dev,block));
    STATE(D3DRS_LINEPATTERN,0);
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    puts("PASS dashed lines");
    return 1;
}

// What a new device knows, and states of this version that the next one lost
static int states(IDirect3DDevice8 *dev) {
    static const struct { DWORD state, value; } fresh[]={{D3DRS_ZBIAS,0},{D3DRS_PATCHSEGMENTS,0x3f800000},{D3DRS_POINTSIZE_MIN,0},{D3DRS_ZVISIBLE,0},{D3DRS_LINEPATTERN,0},
        {D3DRS_EDGEANTIALIAS,0},{D3DRS_SOFTWAREVERTEXPROCESSING,0},{D3DRS_POSITIONORDER,D3DORDER_CUBIC},{D3DRS_NORMALORDER,D3DORDER_LINEAR}};
    DWORD value, all, some;
    IDirect3DSurface8 *large, *depth, *image;
    D3DVIEWPORT8 view;
    D3DCAPS8 caps;
    D3DLOCKED_RECT l;
    for (size_t i=0;i<sizeof fresh/sizeof *fresh;i++) {
        HR(IDirect3DDevice8_GetRenderState(dev,fresh[i].state,&value));
        if (value!=fresh[i].value) { printf("FAIL state %lu starts as %08lx\n",fresh[i].state,value); return 0; }
    }
    HR(IDirect3DDevice8_GetDeviceCaps(dev,&caps));
    CHECK(caps.Caps2 & D3DCAPS2_CANRENDERWINDOWED);
    STATE(D3DRS_POSITIONORDER,D3DORDER_LINEAR);
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_POSITIONORDER,&value));
    CHECK(value==D3DORDER_LINEAR);
    STATE(D3DRS_POSITIONORDER,D3DORDER_CUBIC);
    STATE(D3DRS_ZBIAS,3);
    HR(IDirect3DDevice8_CreateStateBlock(dev,D3DSBT_ALL,&all));
    HR(IDirect3DDevice8_BeginStateBlock(dev));
    STATE(D3DRS_ZBIAS,9);
    HR(IDirect3DDevice8_EndStateBlock(dev,&some));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_ZBIAS,&value));
    CHECK(value==3);
    HR(IDirect3DDevice8_ApplyStateBlock(dev,some));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_ZBIAS,&value));
    CHECK(value==9);
    HR(IDirect3DDevice8_ApplyStateBlock(dev,all));
    HR(IDirect3DDevice8_GetRenderState(dev,D3DRS_ZBIAS,&value));
    CHECK(value==3);
    STATE(D3DRS_ZBIAS,0);
    HR(IDirect3DDevice8_DeleteStateBlock(dev,all));
    HR(IDirect3DDevice8_DeleteStateBlock(dev,some));
    // A depth buffer has to cover its target, and a view has to lie inside.
    HR(IDirect3DDevice8_CreateRenderTarget(dev,128,96,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,FALSE,&large));
    HR(IDirect3DDevice8_GetDepthStencilSurface(dev,&depth));
    REFUSED(IDirect3DDevice8_SetRenderTarget(dev,large,depth));
    IDirect3DSurface8_Release(depth);
    CHECK(!IDirect3DSurface8_Release(large));
    HR(IDirect3DDevice8_GetViewport(dev,&view));
    CHECK(view.Width==W && view.Height==H);
    view.X=1;
    REFUSED(IDirect3DDevice8_SetViewport(dev,&view));
    // Pictures in memory of formats that no card draws with
    static const struct { D3DFORMAT f; INT bytes; } odd[]={{D3DFMT_R8G8B8,3},{D3DFMT_R3G3B2,1},{D3DFMT_A8R3G3B2,2},{D3DFMT_A4L4,1},{D3DFMT_UYVY,2},{D3DFMT_YUY2,2},{D3DFMT_W11V11U10,4}};
    for (size_t i=0;i<sizeof odd/sizeof *odd;i++) {
        IDirect3DSurface8 *second;
        const POINT to={4,2};
        HR(IDirect3DDevice8_CreateImageSurface(dev,20,10,odd[i].f,&image));
        HR(IDirect3DDevice8_CreateImageSurface(dev,20,10,odd[i].f,&second));
        HR(IDirect3DSurface8_LockRect(image,&l,NULL,0));
        CHECK(l.Pitch==20*odd[i].bytes);
        memset(l.pBits,0x5a,l.Pitch*10);
        HR(IDirect3DSurface8_UnlockRect(image));
        HR(IDirect3DDevice8_CopyRects(dev,image,AREA(0,0,4,4),1,second,&to));
        HR(IDirect3DSurface8_LockRect(second,&l,NULL,D3DLOCK_READONLY));
        const BYTE *row=(BYTE *)l.pBits+2*l.Pitch;
        CHECK(row[4*odd[i].bytes]==0x5a && row[8*odd[i].bytes-1]==0x5a && !row[4*odd[i].bytes-1] && !row[8*odd[i].bytes]);
        HR(IDirect3DSurface8_UnlockRect(second));
        CHECK(!IDirect3DSurface8_Release(image) && !IDirect3DSurface8_Release(second));
    }
    puts("PASS states of this version, limits and pictures in memory");
    return 1;
}
static int small(IDirect3DDevice8 *dev) {
    IDirect3DSurface8 *picture;
    D3DLOCKED_RECT l;
    D3DGAMMARAMP ramp, got;
    HR(IDirect3DDevice8_CreateImageSurface(dev,32,32,D3DFMT_A8R8G8B8,&picture));
    HR(IDirect3DSurface8_LockRect(picture,&l,NULL,0));
    for (int y=0;y<32;y++) for (int x=0;x<32;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=x<16 ? 0xffff8000 : 0;
    HR(IDirect3DSurface8_UnlockRect(picture));
    HR(IDirect3DDevice8_SetCursorProperties(dev,3,4,picture));
    REFUSED(IDirect3DDevice8_SetCursorProperties(dev,32,4,picture));
    CHECK(!IDirect3DDevice8_ShowCursor(dev,TRUE) && IDirect3DDevice8_ShowCursor(dev,FALSE));
    CHECK(!IDirect3DSurface8_Release(picture));
    for (int i=0;i<256;i++) { ramp.red[i]=i*257; ramp.green[i]=i*200; ramp.blue[i]=65535-i*257; }
    if (project) {
        HR(IDirect3DDevice8_GetFrontBuffer(dev,NULL)==D3DERR_INVALIDCALL ? S_OK : E_FAIL);
        IDirect3DDevice8_SetGammaRamp(dev,0,&ramp);
        IDirect3DDevice8_GetGammaRamp(dev,&got);
        CHECK(!memcmp(&ramp,&got,sizeof got));
        for (int i=0;i<256;i++) ramp.red[i]=ramp.green[i]=ramp.blue[i]=i*257;
        IDirect3DDevice8_SetGammaRamp(dev,0,&ramp);
    }
    // Vertices worked out in advance
    const Bent in[4]={{-0.5f,0.5f,0.5f,0xff30a050},{0.5f,0.5f,0.5f,0xff30a050},{-0.5f,-0.5f,0.5f,0xff30a050},{0.5f,-0.5f,0.5f,0xff30a050}};
    IDirect3DVertexBuffer8 *from, *to;
    Vertex *v;
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof in,0,D3DFVF_XYZ|D3DFVF_DIFFUSE,D3DPOOL_SYSTEMMEM,&from));
    HR(IDirect3DDevice8_CreateVertexBuffer(dev,4*sizeof *v,0,FLAT,D3DPOOL_SYSTEMMEM,&to));
    CHECK(fill(from,in,sizeof in));
    HR(IDirect3DDevice8_SetVertexShader(dev,D3DFVF_XYZ|D3DFVF_DIFFUSE));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,from,sizeof *in));
    HR(IDirect3DDevice8_ProcessVertices(dev,0,0,4,to,0));
    HR(IDirect3DVertexBuffer8_Lock(to,0,0,(BYTE **)&v,D3DLOCK_READONLY));
    if (v[1].x!=48 || v[1].y!=12 || v[2].x!=16 || v[2].y!=36 || v[3].color!=0xff30a050) { printf("%s worked out %f %f %f %f %08lx\n",project ? "FAIL" : "differs",v[1].x,v[1].y,v[2].x,v[2].y,v[3].color); if (project) return 0; }
    HR(IDirect3DVertexBuffer8_Unlock(to));
    HR(IDirect3DDevice8_SetStreamSource(dev,0,NULL,0));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    CHECK(!IDirect3DVertexBuffer8_Release(from) && !IDirect3DVertexBuffer8_Release(to));
    puts("PASS cursor, gamma and vertices worked out in advance");
    return 1;
}

static void pump(DWORD ms) {
    const DWORD start=GetTickCount();
    MSG msg;
    do {
        while (PeekMessageA(&msg,NULL,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        if (ms) Sleep(5);
    } while (GetTickCount()-start<ms);
}
static int show(IDirect3DDevice8 *dev,DWORD color) {
    HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET,color,1,0));
    HR(IDirect3DDevice8_Present(dev,NULL,NULL,NULL,NULL));
    presents++;
    pump(0);
    return 1;
}
static int windows(IDirect3D8 *d3d,IDirect3DDevice8 *dev) {
    HWND other=CreateWindowA("LegacyMetal8","LegacyMetal second window",WS_OVERLAPPEDWINDOW,480,80,240,180,NULL,NULL,NULL,NULL);
    IDirect3DSwapChain8 *chain;
    IDirect3DSurface8 *back, *old, *depth;
    D3DPRESENT_PARAMETERS p=windowed();
    DWORD got;
    const POINT at={3,3};
    if (!hidden) { ShowWindow(other,SW_SHOW); SetWindowPos(other,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE); pump(200); } // Covered pictures get no timestamp
    p.hDeviceWindow=other;
    p.EnableAutoDepthStencil=FALSE;
    HR(IDirect3DDevice8_GetRenderTarget(dev,&old));
    HR(IDirect3DDevice8_GetDepthStencilSurface(dev,&depth));
    HR(IDirect3DDevice8_CreateAdditionalSwapChain(dev,&p,&chain));
    HR(IDirect3DSwapChain8_GetBackBuffer(chain,0,D3DBACKBUFFER_TYPE_MONO,&back));
    HR(IDirect3DDevice8_SetRenderTarget(dev,back,NULL));
    HR(IDirect3DDevice8_Clear(dev,0,NULL,D3DCLEAR_TARGET,0x30c060,1,0));
    CHECK(look(dev,back,1,&at,&got) && got==0x30c060);
    HR(IDirect3DDevice8_SetRenderTarget(dev,old,depth));
    IDirect3DSurface8_Release(old);
    IDirect3DSurface8_Release(depth);
    IDirect3DSurface8_Release(back);
    HR(IDirect3DSwapChain8_Present(chain,NULL,NULL,NULL,NULL));
    presents++;
    CHECK(!IDirect3DSwapChain8_Release(chain));
    DestroyWindow(other);
    // A back buffer with several samples, copied into an ordinary picture
    if (SUCCEEDED(IDirect3D8_CheckDeviceMultiSampleType(d3d,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,TRUE,D3DMULTISAMPLE_4_SAMPLES))) {
        IDirect3DSurface8 *copy;
        D3DLOCKED_RECT l;
        Vertex v[3];
        int between=0, wrong=0;
        p=windowed();
        p.MultiSampleType=D3DMULTISAMPLE_4_SAMPLES;
        HR(IDirect3DDevice8_Reset(dev,&p));
        STATE(D3DRS_LIGHTING,FALSE);
        STATE(D3DRS_CULLMODE,D3DCULL_NONE);
        CHECK(textured(dev,0));
        WIPE(0);
        HR(IDirect3DDevice8_BeginScene(dev));
        HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
        for (int i=0;i<3;i++) v[i]=(Vertex){i==1 ? 47.5f : -0.5f,i==2 ? 47.5f : -0.5f,0.5f,1,0xffffffff,0,0};
        HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
        HR(IDirect3DDevice8_EndScene(dev));
        HR(IDirect3DDevice8_GetBackBuffer(dev,0,D3DBACKBUFFER_TYPE_MONO,&back));
        HR(IDirect3DDevice8_CreateImageSurface(dev,W,H,D3DFMT_X8R8G8B8,&copy));
        HR(IDirect3DDevice8_CopyRects(dev,back,NULL,0,copy,NULL));
        HR(IDirect3DSurface8_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
            const DWORD c=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]&0xffffff;
            if (c && c!=0xffffff) between++;
            if (x+y<45 ? c!=0xffffff : x+y>50 && c) wrong++;
        }
        HR(IDirect3DSurface8_UnlockRect(copy));
        printf("%s4 samples, %d mixed pixels, %d wrong\n",between>20 && !wrong ? "" : "differs ",between,wrong);
        CHECK((between>20 && !wrong) || !project);
        IDirect3DSurface8_Release(back);
        CHECK(!IDirect3DSurface8_Release(copy) && show(dev,0x207050));
    } else CHECK(!project);
    p=windowed();
    p.BackBufferCount=2;
    p.SwapEffect=D3DSWAPEFFECT_FLIP;
    HR(IDirect3DDevice8_Reset(dev,&p));
    CHECK(show(dev,0xa06030) && show(dev,0x3060a0));
    p=windowed();
    HR(IDirect3DDevice8_Reset(dev,&p));
    CHECK(show(dev,0x604020));
    puts("PASS second window, several samples and flips");
    return 1;
}
static int fullscreen(IDirect3DDevice8 *dev) {
    D3DPRESENT_PARAMETERS p=windowed(), back=windowed();
    D3DDISPLAYMODE mode;
    RECT before, now;
    GetWindowRect(win,&before);
    p.BackBufferWidth=640; p.BackBufferHeight=480; p.Windowed=FALSE; p.BackBufferCount=2; p.SwapEffect=D3DSWAPEFFECT_FLIP;
    p.FullScreen_RefreshRateInHz=D3DPRESENT_RATE_DEFAULT;
    p.FullScreen_PresentationInterval=D3DPRESENT_INTERVAL_ONE;
    HR(IDirect3DDevice8_Reset(dev,&p));
    pump(hidden ? 0 : 300);
    HR(IDirect3DDevice8_GetDisplayMode(dev,&mode));
    CHECK(mode.Width==640 && mode.Height==480);
    for (int i=0;i<5;i++) CHECK(show(dev,0x2060a0));
    if (!hidden) {
        ShowWindow(win,SW_MINIMIZE);
        pump(500);
        CHECK(IDirect3DDevice8_TestCooperativeLevel(dev)==D3DERR_DEVICELOST);
        ShowWindow(win,SW_RESTORE);
        SetForegroundWindow(win);
        for (int i=0;i<10 && (i<1 || GetForegroundWindow()!=win);i++) pump(500);
        CHECK(IDirect3DDevice8_TestCooperativeLevel(dev)==D3DERR_DEVICENOTRESET);
        HR(IDirect3DDevice8_Reset(dev,&p));
        CHECK(show(dev,0xa06020) && show(dev,0xa06020));
        puts("PASS exclusive device lost and restored");
    }
    HR(IDirect3DDevice8_Reset(dev,&back));
    pump(hidden ? 0 : 300);
    GetWindowRect(win,&now);
    CHECK(EqualRect(&now,&before) && show(dev,0x20a060));
    puts("PASS fullscreen and back");
    return 1;
}

enum { THREADS=4, ROUNDS=200 };
typedef struct { IDirect3DDevice8 *dev; int number, ok; } Job;
static int busy(Job *job) {
    static const DWORD ps[]={0xffff0101,0x1,0x800f0000,0x90e40000,0xffff}; // r0 = v0
    const DWORD layout[]={D3DVSD_STREAM(0),D3DVSD_REG(0,D3DVSDT_FLOAT3),D3DVSD_END()};
    IDirect3DDevice8 *dev=job->dev;
    Vertex v[4];
    quad(v,job->number*16,0,job->number*16+16,H,0.5f,0xff000000|0x305070<<job->number);
    for (int i=0;i<ROUNDS;i++) {
        IDirect3DTexture8 *t;
        IDirect3DSurface8 *s;
        IDirect3DVertexBuffer8 *b;
        DWORD pixel, vertex, block;
        HR(IDirect3DDevice8_CreateTexture(dev,16,16,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t));
        HR(IDirect3DTexture8_GetSurfaceLevel(t,1,&s));
        IDirect3DSurface8_Release(s);
        CHECK(!IDirect3DTexture8_Release(t));
        HR(IDirect3DDevice8_CreateVertexBuffer(dev,sizeof v,0,0,D3DPOOL_MANAGED,&b));
        CHECK(fill(b,v,sizeof v) && !IDirect3DVertexBuffer8_Release(b));
        HR(IDirect3DDevice8_CreatePixelShader(dev,ps,&pixel));
        HR(IDirect3DDevice8_CreateVertexShader(dev,layout,NULL,&vertex,0));
        HR(IDirect3DDevice8_CreateStateBlock(dev,D3DSBT_PIXELSTATE,&block));
        HR(IDirect3DDevice8_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        HR(IDirect3DDevice8_DeleteStateBlock(dev,block));
        HR(IDirect3DDevice8_DeleteVertexShader(dev,vertex));
        HR(IDirect3DDevice8_DeletePixelShader(dev,pixel));
    }
    return 1;
}
static DWORD WINAPI work(void *p) { Job *j=p; j->ok=busy(j); return 0; }
static int threads(IDirect3D8 *d3d) {
    IDirect3DDevice8 *dev;
    D3DPRESENT_PARAMETERS p=windowed();
    Job jobs[THREADS];
    HANDLE all[THREADS];
    HR(IDirect3D8_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MULTITHREADED,&p,&dev));
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    CHECK(textured(dev,0));
    HR(IDirect3DDevice8_SetVertexShader(dev,FLAT));
    WIPE(0);
    HR(IDirect3DDevice8_BeginScene(dev));
    for (int i=0;i<THREADS;i++) { jobs[i]=(Job){dev,i,0}; all[i]=CreateThread(NULL,0,work,jobs+i,0,NULL); CHECK(all[i]); }
    CHECK(WaitForMultipleObjects(THREADS,all,TRUE,40000)<THREADS);
    HR(IDirect3DDevice8_EndScene(dev));
    for (int i=0;i<THREADS;i++) {
        CloseHandle(all[i]);
        CHECK(jobs[i].ok);
        SHOWS("what a thread drew",i*16+8,20,(0x305070u<<i)&0xffffff);
    }
    CHECK(refs(dev)==1 && !IDirect3DDevice8_Release(dev));
    puts("PASS four threads on one device");
    return 1;
}
static int more_checks(IDirect3D8 *d3d,IDirect3DDevice8 *dev) {
    CHECK(states(dev));
    HR(IDirect3DDevice8_BeginScene(dev));
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    CHECK(solids(dev) && lights(dev) && stages(dev) && curves(dev) && palettes(d3d,dev) && models(dev) && layouts(dev) && small(dev) && patterns(dev));
    HR(IDirect3DDevice8_EndScene(dev));
    return 1;
}
