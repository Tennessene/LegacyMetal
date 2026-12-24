// Direct3D 1 to 3 of the project's ddraw.dll. With --control the runner's own one, whose differences are only listed.
#define COBJMACROS
#define DIRECT3D_VERSION 0x0600
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <math.h>
#include <stdio.h>
static int project=1, hidden;
static HWND win;
enum { W=64, H=48 };
#define CHECK(x) do { if (!(x)) { printf("%s line %d %s\n",project ? "FAIL" : "differs",__LINE__,#x); if (project) return 0; } } while (0)
#define HR(x) do { HRESULT h_=(x); if (FAILED(h_)) { printf("%s line %d %s %08lx\n",project ? "FAIL" : "differs",__LINE__,#x,h_); if (project) return 0; } } while (0)
// What another implementation may answer differently
#define EXPECT(x) do { if (!(x)) { printf("%s line %d %s\n",project ? "FAIL" : "differs",__LINE__,#x); if (project) return 0; } } while (0)
static IDirectDraw *dd;
static IDirect3D *d1;
static IDirect3D2 *d2;
static IDirect3D3 *d3;
static IDirectDrawSurface *target, *zbuffer;

static DDPIXELFORMAT color(DWORD bits,DWORD a,DWORD r,DWORD g,DWORD b) {
    DDPIXELFORMAT p={.dwSize=sizeof p,.dwFlags=DDPF_RGB|(a ? DDPF_ALPHAPIXELS : 0)};
    p.dwRGBBitCount=bits; p.dwRBitMask=r; p.dwGBitMask=g; p.dwBBitMask=b; p.dwRGBAlphaBitMask=a;
    return p;
}
static IDirectDrawSurface *surface(DWORD caps,DWORD w,DWORD h,const DDPIXELFORMAT *f,DWORD depth) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT|(f ? DDSD_PIXELFORMAT : 0)|(depth ? DDSD_ZBUFFERBITDEPTH : 0),.dwWidth=w,.dwHeight=h};
    d.ddsCaps.dwCaps=caps;
    if (f) d.ddpfPixelFormat=*f;
    if (depth) d.dwZBufferBitDepth=depth;
    IDirectDrawSurface *s=NULL;
    HRESULT hr=IDirectDraw_CreateSurface(dd,&d,&s,NULL);
    if (FAILED(hr)) printf("surface %lx %lux%lu gives %08lx\n",caps,w,h,hr);
    return s;
}
static DWORD read_at(int x,int y) {
    DDSURFACEDESC d={.dwSize=sizeof d};
    if (FAILED(IDirectDrawSurface_Lock(target,NULL,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL))) return 0xdeadbeef;
    const DWORD out=((DWORD *)((BYTE *)d.lpSurface+y*d.lPitch))[x]&0xffffff;
    IDirectDrawSurface_Unlock(target,NULL);
    return out;
}
static int same(DWORD a,DWORD b,int limit) {
    for (int i=0;i<24;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>limit) return 0;
    return 1;
}
static int shows(int line,const char *what,int x,int y,DWORD wanted,int limit) {
    const DWORD got=read_at(x,y);
    if (same(got,wanted,limit)) return 1;
    printf("%s line %d %s at %d,%d is %06lx not %06lx\n",project ? "FAIL" : "differs",line,what,x,y,got,wanted);
    return !project;
}
#define SHOWS(what,x,y,c) CHECK(shows(__LINE__,what,x,y,c,1))
#define CLOSE(what,x,y,c,l) CHECK(shows(__LINE__,what,x,y,c,l))
static int fill(IDirectDrawSurface *s,DWORD a,DWORD b) {
    DDSURFACEDESC d={.dwSize=sizeof d};
    HR(IDirectDrawSurface_Lock(s,NULL,&d,DDLOCK_WAIT,NULL));
    for (DWORD y=0;y<d.dwHeight;y++) for (DWORD x=0;x<d.dwWidth;x++) {
        BYTE *row=(BYTE *)d.lpSurface+y*d.lPitch;
        const DWORD c=x*2<d.dwWidth ? a : b;
        if (d.ddpfPixelFormat.dwRGBBitCount==32) ((DWORD *)row)[x]=c;
        else if (d.ddpfPixelFormat.dwRGBBitCount==16) ((WORD *)row)[x]=(WORD)c;
        else row[x]=(BYTE)c;
    }
    HR(IDirectDrawSurface_Unlock(s,NULL));
    return 1;
}
static void quad(D3DTLVERTEX *v,float l,float t,float r,float b,float z,DWORD c) {
    for (int i=0;i<4;i++) {
        memset(v+i,0,sizeof *v);
        v[i].sx=i&1 ? r : l; v[i].sy=i&2 ? b : t; v[i].sz=z; v[i].rhw=1; v[i].color=c; v[i].tu=(float)(i&1); v[i].tv=(float)(i>>1);
    }
}
static D3DVERTEX corner(float x,float y,float z) {
    D3DVERTEX v;
    memset(&v,0,sizeof v);
    v.x=x; v.y=y; v.z=z; v.nz=-1; v.tu=x>0; v.tv=y<0;
    return v;
}
static D3DMATRIX one={._11=1,._22=1,._33=1,._44=1}, eye={._11=1,._22=1,._33=1,._34=1,._43=-1};
static D3DVIEWPORT whole(void) {
    D3DVIEWPORT v={.dwSize=sizeof v,.dwWidth=W,.dwHeight=H,.dvScaleX=W/2.f,.dvScaleY=H/2.f,.dvMaxX=1,.dvMaxY=1,.dvMinZ=0,.dvMaxZ=1};
    return v;
}

static int devices, hardware, formats, indexed;
static HRESULT CALLBACK on_device(GUID *id,char *text,char *name,D3DDEVICEDESC *hal,D3DDEVICEDESC *hel,void *c) {
    (void)c;
    devices++;
    hardware+=hal->dcmColorModel!=0;
    printf("device %s, %s, %08lx models %lx %lx sizes %lu %lu\n",name,text,id->Data1,(DWORD)hal->dcmColorModel,(DWORD)hel->dcmColorModel,hal->dwSize,hel->dwSize);
    return D3DENUMRET_OK;
}
static int modern;
static HRESULT CALLBACK on_format(DDSURFACEDESC *d,void *c) { (void)c; formats++; modern+=(d->ddpfPixelFormat.dwFlags & ~(DDPF_RGB|DDPF_ALPHAPIXELS|DDPF_PALETTEINDEXED8))!=0; indexed+=(d->ddpfPixelFormat.dwFlags & DDPF_PALETTEINDEXED8)!=0; return D3DENUMRET_OK; }

static int start(void) {
    D3DFINDDEVICESEARCH want={.dwSize=sizeof want,.dwFlags=D3DFDS_HARDWARE,.bHardware=TRUE};
    D3DFINDDEVICERESULT found={.dwSize=sizeof found};
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    HR(IDirectDraw_QueryInterface(dd,&IID_IDirect3D,(void **)&d1));
    HR(IDirect3D_QueryInterface(d1,&IID_IDirect3D2,(void **)&d2));
    HR(IDirect3D_EnumDevices(d1,on_device,NULL));
    CHECK(devices>=2 && hardware>=1);
    HR(IDirect3D_FindDevice(d1,&want,&found));
    EXPECT(IsEqualGUID(&found.guid,&IID_IDirect3DHALDevice) && found.ddHwDesc.dcmColorModel);
    target=surface(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_3DDEVICE,W,H,&rgb,0);
    zbuffer=surface(DDSCAPS_ZBUFFER,W,H,NULL,16);
    CHECK(target && zbuffer);
    HR(IDirectDrawSurface_AddAttachedSurface(target,zbuffer));
    puts("PASS discovery");
    return 1;
}

// Direct3D 1
static BYTE *at;
static void op(BYTE code,BYTE size,WORD count) { D3DINSTRUCTION i={code,size,count}; memcpy(at,&i,4); at+=4; }
static void put(const void *data,size_t size) { memcpy(at,data,size); at+=size; }
static void state(BYTE code,DWORD n,DWORD value) { const DWORD s[]={n,value}; op(code,8,1); put(s,8); }
static void triangles(WORD first) {
    const D3DTRIANGLE t[]={{{first},{first+1},{first+2},D3DTRIFLAG_EDGEENABLETRIANGLE},{{first+2},{first+1},{first+3},D3DTRIFLAG_EDGEENABLETRIANGLE}};
    op(D3DOP_TRIANGLE,sizeof *t,2);
    put(t,sizeof t);
}
static void process(DWORD how,WORD start,DWORD count) {
    const D3DPROCESSVERTICES p={how,start,start,count,0};
    op(D3DOP_PROCESSVERTICES,sizeof p,1);
    put(&p,sizeof p);
}
static int first(void) {
    IDirect3DDevice *dev;
    IDirect3DViewport *view;
    IDirect3DMaterial *red, *back;
    IDirect3DLight *lamp;
    IDirect3DExecuteBuffer *list;
    IDirect3DTexture *t;
    D3DMATRIXHANDLE world, look, seen, spare;
    D3DMATERIALHANDLE reds, backs;
    D3DTEXTUREHANDLE named;
    D3DDEVICEDESC hal={.dwSize=172}, hel={.dwSize=172};
    D3DVIEWPORT v=whole();
    D3DRECT all={{0},{0},{W},{H}};
    HR(IDirectDrawSurface_QueryInterface(target,&IID_IDirect3DHALDevice,(void **)&dev));
    HR(IDirect3DDevice_GetCaps(dev,&hal,&hel));
    CHECK(hal.dwSize==172 && hal.dcmColorModel);
    HR(IDirect3DDevice_EnumTextureFormats(dev,on_format,NULL));
    CHECK(formats>4 && indexed==1);
    printf("references: texture formats %d, %d with a palette, %d newer than DirectX 5\n",formats,indexed,modern);
    CHECK(!project || !modern);
    HR(IDirect3D_CreateViewport(d1,&view,NULL));
    HR(IDirect3DDevice_AddViewport(dev,view));
    HR(IDirect3DViewport_SetViewport(view,&v));
    HR(IDirect3D_CreateMaterial(d1,&red,NULL));
    HR(IDirect3D_CreateMaterial(d1,&back,NULL));
    D3DMATERIAL m={.dwSize=sizeof m};
    m.diffuse.r=1; m.diffuse.a=1; m.ambient.b=1; m.dwRampSize=1;
    HR(IDirect3DMaterial_SetMaterial(red,&m));
    HR(IDirect3DMaterial_GetHandle(red,dev,&reds));
    memset(&m,0,sizeof m);
    m.dwSize=sizeof m; m.diffuse.g=0.5f; m.diffuse.a=1; m.dwRampSize=1;
    HR(IDirect3DMaterial_SetMaterial(back,&m));
    HR(IDirect3DMaterial_GetHandle(back,dev,&backs));
    CHECK(reds && backs && reds!=backs);
    HR(IDirect3DViewport_SetBackground(view,backs));
    HR(IDirect3DViewport_Clear(view,1,&all,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER));
    CLOSE("the background",5,5,0x008000,1);
    HR(IDirect3D_CreateLight(d1,&lamp,NULL));
    D3DLIGHT l={.dwSize=sizeof l,.dltType=D3DLIGHT_DIRECTIONAL};
    l.dcvColor.r=l.dcvColor.g=l.dcvColor.b=1;
    l.dvDirection.z=1;
    HR(IDirect3DLight_SetLight(lamp,&l));
    HR(IDirect3DViewport_AddLight(view,lamp));
    HR(IDirect3DDevice_CreateMatrix(dev,&world));
    HR(IDirect3DDevice_CreateMatrix(dev,&look));
    HR(IDirect3DDevice_CreateMatrix(dev,&seen));
    HR(IDirect3DDevice_CreateMatrix(dev,&spare));
    HR(IDirect3DDevice_SetMatrix(dev,world,&one));
    HR(IDirect3DDevice_SetMatrix(dev,look,&one));
    HR(IDirect3DDevice_SetMatrix(dev,seen,&eye));
    const DDPIXELFORMAT f=color(16,0,0xf800,0x7e0,31);
    IDirectDrawSurface *picture=surface(DDSCAPS_TEXTURE,16,16,&f,0);
    CHECK(picture && fill(picture,0xf800,31));
    HR(IDirectDrawSurface_QueryInterface(picture,&IID_IDirect3DTexture,(void **)&t));
    HR(IDirect3DTexture_GetHandle(t,dev,&named));
    CHECK(named);

    D3DEXECUTEBUFFERDESC d={.dwSize=sizeof d,.dwFlags=D3DDEB_BUFSIZE,.dwBufferSize=4096};
    HR(IDirect3DDevice_CreateExecuteBuffer(dev,&d,&list,NULL));
    memset(&d,0,sizeof d);
    d.dwSize=sizeof d;
    HR(IDirect3DExecuteBuffer_Lock(list,&d));
    CHECK(d.lpData && d.dwBufferSize==4096);
    D3DTLVERTEX *tl=d.lpData;
    quad(tl,0,0,16,16,0.5f,0xff00ff00);             // 0: copied
    quad(tl+4,16,0,32,16,0.5f,0xffffffff);          // 4: with a texture
    D3DVERTEX *lit=(D3DVERTEX *)tl+8;               // 8: transformed and lit, a square in the middle
    for (int i=0;i<4;i++) lit[i]=corner(i&1 ? 0.5f : -0.5f,i&2 ? -0.5f : 0.5f,2);
    D3DLVERTEX *own=(D3DLVERTEX *)tl+12;            // 12: transformed, with own colors, moved to the right
    memset(own,0,4*sizeof *own);
    for (int i=0;i<4;i++) { own[i].x=i&1 ? 0.5f : -0.5f; own[i].y=i&2 ? -0.5f : 0.5f; own[i].z=2; own[i].color=0xffff00ff; }
    quad(tl+16,0,32,16,48,0.5f,0xffffff00);         // 16: skipped or not
    at=(BYTE *)(tl+20);
    state(D3DOP_STATETRANSFORM,D3DTRANSFORMSTATE_WORLD,world);
    state(D3DOP_STATETRANSFORM,D3DTRANSFORMSTATE_VIEW,look);
    state(D3DOP_STATETRANSFORM,D3DTRANSFORMSTATE_PROJECTION,seen);
    state(D3DOP_STATELIGHT,D3DLIGHTSTATE_MATERIAL,reds);
    state(D3DOP_STATELIGHT,D3DLIGHTSTATE_AMBIENT,0x40);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_ZENABLE,FALSE);
    process(D3DPROCESSVERTICES_COPY,0,8);
    process(D3DPROCESSVERTICES_TRANSFORMLIGHT,8,4);
    triangles(0);
    triangles(8);
    // The world is moved after the first square was worked out and before the second.
    D3DMATRIXLOAD load={spare,world};
    op(D3DOP_MATRIXLOAD,sizeof load,1);
    put(&load,sizeof load);
    D3DMATRIXHANDLE moved;
    D3DMATRIX move=one;
    move._41=1.4f;
    HR(IDirect3DDevice_CreateMatrix(dev,&moved));
    HR(IDirect3DDevice_SetMatrix(dev,moved,&move));
    D3DMATRIXMULTIPLY times={world,spare,moved};
    op(D3DOP_MATRIXMULTIPLY,sizeof times,1);
    put(&times,sizeof times);
    process(D3DPROCESSVERTICES_TRANSFORM,12,4);
    triangles(12);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_TEXTUREHANDLE,named);
    triangles(4);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_TEXTUREHANDLE,0);
    // A branch that is taken, over a square, and one that is not
    const D3DSTATUS set={D3DSETSTATUS_STATUS,5,{{0},{0},{0},{0}}};
    op(D3DOP_SETSTATUS,sizeof set,1);
    put(&set,sizeof set);
    process(D3DPROCESSVERTICES_COPY,16,4);
    D3DBRANCH jump={7,5,FALSE,4+sizeof(D3DBRANCH)+4+2*sizeof(D3DTRIANGLE)};
    op(D3DOP_BRANCHFORWARD,sizeof jump,1);
    put(&jump,sizeof jump);
    triangles(16);
    op(D3DOP_EXIT,0,0);
    D3DEXECUTEDATA e={.dwSize=sizeof e,.dwVertexCount=20,.dwInstructionOffset=20*32};
    e.dwInstructionLength=(DWORD)(at-(BYTE *)d.lpData)-e.dwInstructionOffset;
    HR(IDirect3DExecuteBuffer_Unlock(list));
    HR(IDirect3DExecuteBuffer_SetExecuteData(list,&e));
    HR(IDirect3DDevice_BeginScene(dev));
    HR(IDirect3DDevice_Execute(dev,list,view,D3DEXECUTE_CLIPPED));
    HR(IDirect3DDevice_EndScene(dev));
    SHOWS("a copied square",8,8,0x00ff00);
    CLOSE("a lit square",32,24,0xff0040,2);
    CLOSE("its corner",25,19,0xff0040,2);
    SHOWS("beside it",22,24,0x008000);
    CLOSE("the moved square",54,24,0xff00ff,1);
    SHOWS("the left half of a texture",18,8,0xff0000);
    SHOWS("its right half",30,8,0x0000ff);
    SHOWS("a square that a branch leaves out",8,40,0x008000);
    // The same with the opposite condition
    HR(IDirect3DExecuteBuffer_Lock(list,&d));
    D3DBRANCH *j=(D3DBRANCH *)(at-4-(4+2*sizeof(D3DTRIANGLE))-sizeof(D3DBRANCH));
    CHECK(j->dwMask==7);
    j->bNegate=TRUE;
    HR(IDirect3DExecuteBuffer_Unlock(list));
    HR(IDirect3DDevice_SetMatrix(dev,world,&one));
    HR(IDirect3DDevice_BeginScene(dev));
    HR(IDirect3DDevice_Execute(dev,list,view,D3DEXECUTE_CLIPPED));
    HR(IDirect3DDevice_EndScene(dev));
    SHOWS("the square without the branch",8,40,0xffff00);
    // Out of the view on the right, a branch can tell.
    HR(IDirect3DExecuteBuffer_Lock(list,&d));
    at=(BYTE *)(tl+20);
    move._41=20;
    HR(IDirect3DDevice_SetMatrix(dev,world,&move));
    const D3DSTATUS fresh={D3DSETSTATUS_STATUS,D3DSTATUS_DEFAULT,{{0},{0},{0},{0}}};
    op(D3DOP_SETSTATUS,sizeof fresh,1);
    put(&fresh,sizeof fresh);
    process(D3DPROCESSVERTICES_TRANSFORM,12,4);
    op(D3DOP_EXIT,0,0);
    e.dwInstructionLength=(DWORD)(at-(BYTE *)d.lpData)-e.dwInstructionOffset;
    HR(IDirect3DExecuteBuffer_Unlock(list));
    HR(IDirect3DExecuteBuffer_SetExecuteData(list,&e));
    HR(IDirect3DDevice_BeginScene(dev));
    HR(IDirect3DDevice_Execute(dev,list,view,D3DEXECUTE_CLIPPED));
    HR(IDirect3DDevice_EndScene(dev));
    HR(IDirect3DExecuteBuffer_GetExecuteData(list,&e));
    printf("status of a square on the right %08lx\n",e.dsStatus.dwStatus);
    EXPECT((e.dsStatus.dwStatus & 0x3f03f)==0x2002);

    HR(IDirect3DDevice_DeleteMatrix(dev,moved));
    HR(IDirect3DDevice_DeleteMatrix(dev,spare));
    IDirect3DExecuteBuffer_Release(list);
    IDirect3DTexture_Release(t);
    CHECK(!IDirectDrawSurface_Release(picture));
    HR(IDirect3DViewport_DeleteLight(view,lamp));
    CHECK(!IDirect3DLight_Release(lamp));
    HR(IDirect3DDevice_DeleteViewport(dev,view));
    CHECK(!IDirect3DViewport_Release(view));
    CHECK(!IDirect3DMaterial_Release(red) && !IDirect3DMaterial_Release(back));
    printf("references of the target after the first device %lu\n",IDirect3DDevice_Release(dev));
    puts("PASS Direct3D 1, execute buffers and branches");
    return 1;
}

#define STATE(s,v) HR(IDirect3DDevice2_SetRenderState(dev,s,v))
static int second(void) {
    IDirect3DDevice2 *dev;
    IDirect3DViewport2 *view, *got;
    IDirect3DMaterial2 *back;
    D3DMATERIALHANDLE backs;
    D3DTLVERTEX v[4];
    D3DRECT all={{0},{0},{W},{H}};
    D3DVIEWPORT2 box={.dwSize=sizeof box,.dwWidth=W,.dwHeight=H,.dvClipX=-1,.dvClipY=1,.dvClipWidth=2,.dvClipHeight=2,.dvMinZ=0,.dvMaxZ=1};
    DWORD value;
    HR(IDirect3D2_CreateDevice(d2,&IID_IDirect3DHALDevice,target,&dev));
    static const struct { DWORD state, value; } fresh[]={{7,1},{14,1},{17,1},{18,1},{19,2},{20,1},{21,2},{22,3},{23,4},{27,0},{28,0},{29,1},{41,0},{44,1},{45,1}};
    for (size_t i=0;i<sizeof fresh/sizeof *fresh;i++) {
        HR(IDirect3DDevice2_GetRenderState(dev,fresh[i].state,&value));
        if (value!=fresh[i].value) { printf("%s state %lu starts as %08lx not %08lx\n",project ? "FAIL" : "differs",fresh[i].state,value,fresh[i].value); if (project) return 0; }
    }
    HR(IDirect3D2_CreateViewport(d2,&view,NULL));
    HR(IDirect3DDevice2_AddViewport(dev,view));
    HR(IDirect3DViewport2_SetViewport2(view,&box));
    CHECK(IDirect3DDevice2_GetCurrentViewport(dev,&got)==D3DERR_NOCURRENTVIEWPORT);
    HR(IDirect3DDevice2_SetCurrentViewport(dev,view));
    HR(IDirect3DDevice2_GetCurrentViewport(dev,&got));
    CHECK(got==view);
    IDirect3DViewport2_Release(got);
    HR(IDirect3D2_CreateMaterial(d2,&back,NULL));
    D3DMATERIAL m={.dwSize=sizeof m};
    m.diffuse.b=1; m.dwRampSize=1;
    HR(IDirect3DMaterial2_SetMaterial(back,&m));
    HR(IDirect3DMaterial2_GetHandle(back,dev,&backs));
    HR(IDirect3DViewport2_SetBackground(view,backs));
    HR(IDirect3DViewport2_Clear(view,1,&all,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER));
    SHOWS("the background",3,3,0x0000ff);
    HR(IDirect3DViewport2_Clear(view,0,NULL,D3DCLEAR_TARGET));
    HR(IDirect3DDevice2_BeginScene(dev));
    STATE(D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    quad(v,0,0,20,20,0.5f,0xff804020);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("a square",10,10,0x804020);
    // One vertex after another
    quad(v,20,0,40,20,0.5f,0xff00ff80);
    HR(IDirect3DDevice2_Begin(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,0));
    for (int i=0;i<4;i++) HR(IDirect3DDevice2_Vertex(dev,v+i));
    HR(IDirect3DDevice2_End(dev,0));
    SHOWS("single vertices",30,10,0x00ff80);
    quad(v,40,0,60,20,0.5f,0xffc0c0c0);
    HR(IDirect3DDevice2_BeginIndexed(dev,D3DPT_TRIANGLELIST,D3DVT_TLVERTEX,v,4,0));
    static const WORD order[]={0,1,2,2,1,3};
    for (int i=0;i<6;i++) HR(IDirect3DDevice2_Index(dev,order[i]));
    HR(IDirect3DDevice2_End(dev,0));
    EXPECT(shows(__LINE__,"single indices",50,10,0xc0c0c0,1));
    // Ways to mix a texture in, and its key
    const DDPIXELFORMAT f=color(16,0,0xf800,0x7e0,31), g=color(16,0xf000,0xf00,0xf0,15);
    IDirectDrawSurface *plain=surface(DDSCAPS_TEXTURE,16,16,&f,0), *clear=surface(DDSCAPS_TEXTURE,16,16,&g,0);
    CHECK(plain && clear && fill(plain,0xffff,0xf81f) && fill(clear,0x8f00,0xff00));
    IDirect3DTexture2 *t, *u;
    D3DTEXTUREHANDLE one_, two_;
    HR(IDirectDrawSurface_QueryInterface(plain,&IID_IDirect3DTexture2,(void **)&t));
    HR(IDirectDrawSurface_QueryInterface(clear,&IID_IDirect3DTexture2,(void **)&u));
    HR(IDirect3DTexture2_GetHandle(t,dev,&one_));
    HR(IDirect3DTexture2_GetHandle(u,dev,&two_));
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,one_);
    STATE(D3DRENDERSTATE_TEXTUREMAPBLEND,D3DTBLEND_DECAL);
    quad(v,0,20,16,36,0.5f,0xff204060);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("a decal",2,30,0xffffff);
    STATE(D3DRENDERSTATE_TEXTUREMAPBLEND,D3DTBLEND_MODULATE);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("a modulated texture",2,30,0x204060);
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,two_);
    STATE(D3DRENDERSTATE_TEXTUREMAPBLEND,D3DTBLEND_DECALALPHA);
    quad(v,0,20,16,36,0.4f,0xff0000ff);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    CLOSE("a decal with alpha",2,30,0x880077,2);
    HR(IDirect3DDevice2_SwapTextureHandles(dev,t,u));
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,two_);
    STATE(D3DRENDERSTATE_TEXTUREMAPBLEND,D3DTBLEND_DECAL);
    DDCOLORKEY key={0xf81f,0xf81f};
    HR(IDirectDrawSurface_SetColorKey(plain,DDCKEY_SRCBLT,&key));
    STATE(D3DRENDERSTATE_COLORKEYENABLE,TRUE);
    quad(v,20,20,36,36,0.4f,~0u);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("a swapped handle",22,30,0xffffff);
    SHOWS("texels of the key",34,30,0x0000ff);
    STATE(D3DRENDERSTATE_TEXTUREMAG,D3DFILTER_LINEAR);
    quad(v,40,20,56,36,0.4f,~0u);
    v[1].sx=v[3].sx=62;
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("near the key with a filter",49,30,0xffffff);
    STATE(D3DRENDERSTATE_COLORKEYENABLE,FALSE);
    quad(v,20,20,36,36,0.3f,~0u);
    STATE(D3DRENDERSTATE_TEXTUREMAG,D3DFILTER_NEAREST);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("the color of the key",34,30,0xff00ff);
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,0);
    // Loading one texture into another
    IDirectDrawSurface *copy=surface(DDSCAPS_TEXTURE|DDSCAPS_ALLOCONLOAD,16,16,&f,0);
    IDirect3DTexture2 *c;
    CHECK(copy);
    HR(IDirectDrawSurface_QueryInterface(copy,&IID_IDirect3DTexture2,(void **)&c));
    CHECK(fill(plain,0x7e0,0x7e0));
    HR(IDirect3DTexture2_Load(c,t));
    HR(IDirect3DTexture2_GetHandle(c,dev,&one_));
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,one_);
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    SHOWS("a loaded texture",25,30,0x00ff00);
    STATE(D3DRENDERSTATE_TEXTUREHANDLE,0);
    // Space, with a viewport that shows a wider part of it
    HR(IDirect3DDevice2_SetTransform(dev,D3DTRANSFORMSTATE_WORLD,&one));
    HR(IDirect3DDevice2_SetTransform(dev,D3DTRANSFORMSTATE_VIEW,&one));
    HR(IDirect3DDevice2_SetTransform(dev,D3DTRANSFORMSTATE_PROJECTION,&one));
    box.dvClipX=0; box.dvClipY=4; box.dvClipWidth=4; box.dvClipHeight=4;
    HR(IDirect3DViewport2_SetViewport2(view,&box));
    HR(IDirect3DViewport2_Clear(view,1,&all,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER));
    D3DLVERTEX w[4];
    memset(w,0,sizeof w);
    for (int i=0;i<4;i++) { w[i].x=i&1 ? 2 : 0; w[i].y=i&2 ? 2 : 4; w[i].z=0.5f; w[i].color=0xffff8000; }
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_LVERTEX,w,4,0));
    SHOWS("a quarter of the box",30,22,0xff8000);
    SHOWS("right of it",34,22,0x0000ff);
    SHOWS("below it",30,26,0x0000ff);
    // Where vertices go
    D3DHVERTEX h[4];
    D3DTLVERTEX out[4];
    D3DTRANSFORMDATA data={.dwSize=sizeof data,.lpIn=w,.dwInSize=sizeof *w,.lpOut=out,.dwOutSize=sizeof *out,.lpHOut=h,.dwClipIntersection=~0u};
    DWORD off=9;
    HR(IDirect3DViewport2_TransformVertices(view,4,&data,D3DTRANSFORM_CLIPPED,&off));
    printf("transformed %g %g %g %g, sides %lx %lx, off %lx\n",out[3].sx,out[3].sy,out[3].sz,out[3].rhw,data.dwClipUnion,data.dwClipIntersection,off);
    CHECK(fabsf(out[3].sx-W/2.f)<0.01f && fabsf(out[3].sy-H/2.f)<0.01f && !off);
    w[0].x=w[1].x=w[2].x=w[3].x=9;
    HR(IDirect3DViewport2_TransformVertices(view,4,&data,D3DTRANSFORM_CLIPPED,&off));
    CHECK(off==D3DCLIP_RIGHT && h[0].dwFlags==D3DCLIP_RIGHT);
    HR(IDirect3DDevice2_EndScene(dev));
    IDirect3DTexture2_Release(c); IDirect3DTexture2_Release(t); IDirect3DTexture2_Release(u);
    CHECK(!IDirectDrawSurface_Release(copy) && !IDirectDrawSurface_Release(plain) && !IDirectDrawSurface_Release(clear));
    IDirect3DMaterial2_Release(back);
    HR(IDirect3DDevice2_DeleteViewport(dev,view));
    CHECK(!IDirect3DViewport2_Release(view));
    CHECK(!IDirect3DDevice2_Release(dev));
    puts("PASS Direct3D 2, single vertices, ways to mix, color keys, viewports");
    return 1;
}
#undef STATE
#define STATE(s,v) HR(IDirect3DDevice3_SetRenderState(dev,s,v))

static int third(void) {
    IDirectDraw4 *dd4;
    IDirectDrawSurface4 *s4;
    IDirect3DDevice3 *dev;
    IDirect3DViewport3 *view;
    IDirect3DMaterial3 *stuff;
    IDirect3DLight *lamp;
    IDirect3DVertexBuffer *b;
    D3DMATERIALHANDLE h;
    D3DVIEWPORT2 box={.dwSize=sizeof box,.dwWidth=W,.dwHeight=H,.dvClipX=-1,.dvClipY=1,.dvClipWidth=2,.dvClipHeight=2,.dvMinZ=0,.dvMaxZ=1};
    D3DRECT all={{0},{0},{W},{H}};
    HR(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw4,(void **)&dd4));
    HR(IDirectDraw4_QueryInterface(dd4,&IID_IDirect3D3,(void **)&d3));
    HR(IDirectDrawSurface_QueryInterface(target,&IID_IDirectDrawSurface4,(void **)&s4));
    HR(IDirect3D3_CreateDevice(d3,&IID_IDirect3DHALDevice,s4,&dev,NULL));
    // The same as in Direct3D 2, but without highlights
    static const struct { DWORD state, value; } fresh[]={{7,1},{14,1},{17,1},{18,1},{19,2},{20,1},{21,2},{22,3},{23,4},{27,0},{28,0},{29,0},{41,0},{44,1},{45,1}};
    for (size_t i=0;i<sizeof fresh/sizeof *fresh;i++) {
        DWORD value=~0u;
        HR(IDirect3DDevice3_GetRenderState(dev,fresh[i].state,&value));
        if (value!=fresh[i].value) { printf("%s Direct3D 3 state %lu starts as %08lx not %08lx\n",project ? "FAIL" : "differs",fresh[i].state,value,fresh[i].value); if (project) return 0; }
    }
    HR(IDirect3D3_CreateViewport(d3,&view,NULL));
    HR(IDirect3DDevice3_AddViewport(dev,view));
    HR(IDirect3DViewport3_SetViewport2(view,&box));
    HR(IDirect3DDevice3_SetCurrentViewport(dev,view));
    HR(IDirect3DViewport3_Clear2(view,1,&all,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0x102030,1,0));
    SHOWS("a clear with a color",3,3,0x102030);
    HR(IDirect3D3_CreateMaterial(d3,&stuff,NULL));
    D3DMATERIAL m={.dwSize=sizeof m};
    m.diffuse.r=m.diffuse.g=m.diffuse.b=m.diffuse.a=1;
    HR(IDirect3DMaterial3_SetMaterial(stuff,&m));
    HR(IDirect3DMaterial3_GetHandle(stuff,dev,&h));
    HR(IDirect3DDevice3_SetLightState(dev,D3DLIGHTSTATE_MATERIAL,h));
    HR(IDirect3DDevice3_SetTransform(dev,D3DTRANSFORMSTATE_WORLD,&one));
    HR(IDirect3DDevice3_SetTransform(dev,D3DTRANSFORMSTATE_VIEW,&one));
    HR(IDirect3DDevice3_SetTransform(dev,D3DTRANSFORMSTATE_PROJECTION,&eye));
    STATE(D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    HR(IDirect3D3_CreateLight(d3,&lamp,NULL));
    D3DLIGHT2 l={.dwSize=sizeof l,.dltType=D3DLIGHT_DIRECTIONAL,.dwFlags=D3DLIGHT_ACTIVE};
    l.dcvColor.g=1;
    l.dvDirection.z=1;
    HR(IDirect3DLight_SetLight(lamp,(D3DLIGHT *)&l));
    HR(IDirect3DViewport3_AddLight(view,lamp));
    D3DVERTEX v[4];
    for (int i=0;i<4;i++) v[i]=corner(i&1 ? 1 : -1,i&2 ? -1 : 1,2);
    HR(IDirect3DDevice3_BeginScene(dev));
    HR(IDirect3DDevice3_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_VERTEX,v,4,0));
    CLOSE("a lit square",W/2,H/2,0x00ff00,2);
    l.dwFlags=0;
    HR(IDirect3DLight_SetLight(lamp,(D3DLIGHT *)&l));
    STATE(D3DRENDERSTATE_ZFUNC,D3DCMP_ALWAYS);
    HR(IDirect3DDevice3_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_VERTEX,v,4,0));
    EXPECT(shows(__LINE__,"a light that is off",W/2,H/2,0,2));
    HR(IDirect3DDevice3_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_VERTEX,v,4,D3DDP_DONOTLIGHT));
    CLOSE("a square without light",W/2,H/2,0xffffff,2);
    // A lamp with a range fades by what is left of it.
    memset(&l,0,sizeof l);
    l.dwSize=sizeof l; l.dltType=D3DLIGHT_POINT; l.dwFlags=D3DLIGHT_ACTIVE;
    l.dcvColor.r=1; l.dvRange=4; l.dvAttenuation1=1; l.dvPosition.z=1;
    HR(IDirect3DLight_SetLight(lamp,(D3DLIGHT *)&l));
    D3DVERTEX small[4];
    for (int i=0;i<4;i++) small[i]=corner(i&1 ? 0.05f : -0.05f,i&2 ? -0.05f : 0.05f,2);
    HR(IDirect3DDevice3_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_VERTEX,small,4,0));
    EXPECT(shows(__LINE__,"a lamp with three quarters of its range left",W/2,H/2,0xbf0000,3));
    // Stages and vertex buffers
    const DDPIXELFORMAT f=color(16,0,0xf800,0x7e0,31);
    IDirectDrawSurface *plain=surface(DDSCAPS_TEXTURE,16,16,&f,0);
    IDirect3DTexture2 *t, *got;
    CHECK(plain && fill(plain,0xf800,0x7e0));
    HR(IDirectDrawSurface_QueryInterface(plain,&IID_IDirect3DTexture2,(void **)&t));
    HR(IDirect3DDevice3_SetTexture(dev,0,t));
    HR(IDirect3DDevice3_GetTexture(dev,0,&got));
    CHECK(got==t);
    IDirect3DTexture2_Release(got);
    HR(IDirect3DDevice3_SetTextureStageState(dev,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));
    D3DVERTEXBUFFERDESC d={sizeof d,0,D3DFVF_TLVERTEX,4};
    void *p;
    HR(IDirect3D3_CreateVertexBuffer(d3,&d,&b,0,NULL));
    HR(IDirect3DVertexBuffer_Lock(b,DDLOCK_WAIT,&p,NULL));
    quad(p,0,0,16,16,0.5f,0xff0000ff);
    HR(IDirect3DVertexBuffer_Unlock(b));
    HR(IDirect3DDevice3_DrawPrimitiveVB(dev,D3DPT_TRIANGLESTRIP,b,0,4,0));
    SHOWS("a vertex buffer with a texture",2,8,0xff0000);
    SHOWS("its right half",14,8,0x00ff00);
    WORD list[]={0,1,2};
    HR(IDirect3DDevice3_SetTextureStageState(dev,0,D3DTSS_COLOROP,D3DTOP_SELECTARG2));
    HR(IDirect3DDevice3_DrawIndexedPrimitiveVB(dev,D3DPT_TRIANGLELIST,b,list,3,0));
    SHOWS("a triangle of it",2,2,0x0000ff);
    SHOWS("the rest",14,14,0x00ff00);
    HR(IDirect3DDevice3_SetTexture(dev,0,NULL));
    D3DVECTOR c[]={{{0},{0},{5}},{{5},{0},{5}},{{20},{0},{5}}};
    float radii[]={1,1,1};
    DWORD out[3];
    HR(IDirect3DDevice3_ComputeSphereVisibility(dev,c,radii,3,0,out));
    printf("spheres %lx %lx %lx\n",out[0],out[1],out[2]);
    HR(IDirect3DDevice3_EndScene(dev));
    IDirect3DVertexBuffer_Release(b);
    IDirect3DTexture2_Release(t);
    CHECK(!IDirectDrawSurface_Release(plain));
    HR(IDirect3DViewport3_DeleteLight(view,lamp));
    IDirect3DLight_Release(lamp);
    HR(IDirect3DDevice3_DeleteViewport(dev,view));
    IDirect3DViewport3_Release(view);
    IDirect3DMaterial3_Release(stuff);
    CHECK(!IDirect3DDevice3_Release(dev));
    IDirectDrawSurface4_Release(s4);
    IDirect3D3_Release(d3);
    IDirectDraw4_Release(dd4);
    puts("PASS Direct3D 3, lights, stages and vertex buffers");
    return 1;
}
#include "more.h"
static int run(void) {
    WNDCLASSA wc={.lpfnWndProc=DefWindowProcA,.hInstance=GetModuleHandleA(NULL),.lpszClassName="LegacyMetalOld"};
    char path[MAX_PATH], exe[MAX_PATH];
    HMODULE dll=LoadLibraryA("ddraw.dll");
    CHECK(dll && RegisterClassA(&wc));
    HRESULT (WINAPI *create)(GUID *,IDirectDraw **,IUnknown *)=(void *)GetProcAddress(dll,"DirectDrawCreate");
    GetModuleFileNameA(dll,path,MAX_PATH);
    GetModuleFileNameA(NULL,exe,MAX_PATH);
    if (GetEnvironmentVariableA("LEGACYMETAL_BUILTIN",NULL,0)) CHECK(GetSystemDirectoryA(exe,MAX_PATH-10) && strcat(exe,"\\"));
    strcpy(strrchr(exe,'\\'),"\\ddraw.dll");
    CHECK(create && (!project || !_stricmp(exe,path)));
    win=CreateWindowA("LegacyMetalOld","LegacyMetal Direct3D 1 to 3",WS_OVERLAPPEDWINDOW,140,80,W*4+40,H*4+60,NULL,NULL,NULL,NULL);
    CHECK(win);
    if (!hidden) { ShowWindow(win,SW_SHOW); SetWindowPos(win,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE); SetForegroundWindow(win); Sleep(200); }
    HR(create(NULL,&dd,NULL));
    HR(IDirectDraw_SetCooperativeLevel(dd,win,DDSCL_NORMAL));
    CHECK(start() && first() && second() && third() && patterns() && backdrop() && picks() && numbered());
    // Shown through DirectDraw
    IDirectDrawSurface *primary;
    IDirectDrawClipper *clip;
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS};
    d.ddsCaps.dwCaps=DDSCAPS_PRIMARYSURFACE;
    RECT r;
    HR(IDirectDraw_CreateSurface(dd,&d,&primary,NULL));
    HR(IDirectDraw_CreateClipper(dd,0,&clip,NULL));
    HR(IDirectDrawClipper_SetHWnd(clip,0,win));
    HR(IDirectDrawSurface_SetClipper(primary,clip));
    GetClientRect(win,&r);
    MapWindowPoints(win,NULL,(POINT *)&r,2);
    HR(IDirectDrawSurface_Blt(primary,&r,target,NULL,DDBLT_WAIT,NULL));
    if (!hidden) Sleep(300);
    IDirectDrawClipper_Release(clip);
    IDirectDrawSurface_Release(primary);
    IDirectDrawSurface_DeleteAttachedSurface(target,0,zbuffer);
    CHECK(!IDirectDrawSurface_Release(zbuffer) && !IDirectDrawSurface_Release(target));
    IDirect3D2_Release(d2);
    IDirect3D_Release(d1);
    CHECK(!IDirectDraw_Release(dd));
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
