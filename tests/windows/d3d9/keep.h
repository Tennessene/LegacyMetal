// Textures with a palette, depth buffers that can be locked, and memory that several devices or the program share.
// Included by probe.c after rare.h.
static int palettes(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    PALETTEENTRY one[256], two[256];
    for (int i=0;i<256;i++) { one[i]=(PALETTEENTRY){i,255-i,i/2,255-i/4}; two[i]=(PALETTEENTRY){255-i,i,0x40,0x80}; }
#define COLOR_OF(p,i) ((DWORD)p[i].peFlags<<24|(DWORD)p[i].peRed<<16|(DWORD)p[i].peGreen<<8|p[i].peBlue)
    if (FAILED(IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,0,D3DRTYPE_TEXTURE,D3DFMT_P8)) && !project) { puts("no palettes here"); return 1; }
    HR(IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,0,D3DRTYPE_TEXTURE,D3DFMT_P8));
    HR(IDirect3DDevice9_SetPaletteEntries(dev,1,one));
    HR(IDirect3DDevice9_SetPaletteEntries(dev,2,two));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    for (int alpha=0;alpha<2;alpha++) for (int pool=0;pool<2;pool++) {
        const D3DFORMAT format=alpha ? D3DFMT_A8P8 : D3DFMT_P8;
        IDirect3DTexture9 *t, *memory;
        D3DLOCKED_RECT l;
        HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,format,pool ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED,&t,NULL));
        if (pool) {
            REFUSED(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
            HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,format,D3DPOOL_SYSTEMMEM,&memory,NULL));
        } else memory=t;
        HR(IDirect3DTexture9_LockRect(memory,0,&l,NULL,0));
        for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
            BYTE *p=(BYTE *)l.pBits+y*l.Pitch+x*(1+alpha);
            p[0]=y*32+x*3;
            if (alpha) p[1]=x*30;
        }
        HR(IDirect3DTexture9_UnlockRect(memory,0));
        if (pool) HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)t));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        for (int step=0;step<4;step++) {
            // Another palette, a changed one, and a changed pixel
            const PALETTEENTRY *now=step==1 ? two : one;
            HR(IDirect3DDevice9_SetCurrentTexturePalette(dev,step==1 ? 2 : 1));
            if (step>=2) { one[3]=(PALETTEENTRY){9,8,7,6*step}; HR(IDirect3DDevice9_SetPaletteEntries(dev,1,one)); }
            if (step==3 && !pool) {
                const RECT r={5,6,6,7};
                HR(IDirect3DTexture9_LockRect(t,0,&l,&r,0));
                *(BYTE *)l.pBits=77;
                HR(IDirect3DTexture9_UnlockRect(t,0));
            }
            CHECK(wipe(dev,0) && put(dev,AREA(0,0,8,8),0,1,1));
            for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
                const int i=step==3 && !pool && x==5 && y==6 ? 77 : y*32+x*3;
                want.pixels[y*SIDE+x]=alpha ? (COLOR_OF(now,i)&0xffffff)|(DWORD)(x*30)<<24 : COLOR_OF(now,i);
            }
            MATCH(dev,target);
        }
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        if (pool) CHECK(!IDirect3DTexture9_Release(memory));
        CHECK(!IDirect3DTexture9_Release(t));
    }
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    puts("PASS textures with a palette");
    return 1;
}
static int locked_depth(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const D3DFORMAT kinds[]={D3DFMT_D16_LOCKABLE,D3DFMT_D32F_LOCKABLE};
    for (int k=0;k<2;k++) {
        IDirect3DSurface9 *z;
        D3DLOCKED_RECT l;
        if (FAILED(IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_DEPTHSTENCIL,D3DRTYPE_SURFACE,kinds[k])) && !project) {
            printf("no lockable depth %d here\n",kinds[k]);
            continue;
        }
        HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,kinds[k],D3DMULTISAMPLE_NONE,0,FALSE,&z,NULL));
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,z));
        STATE(D3DRS_ZENABLE,D3DZB_TRUE);
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_ZBUFFER,0,1,0));
        CHECK(deep(dev,AREA(0,0,32,64),0,0.25f));
        // Read what was drawn, and put a nearer square into it.
        const HRESULT hr=IDirect3DSurface9_LockRect(z,&l,NULL,0);
        if (FAILED(hr) && !project) {
            puts("differs depth cannot be locked");
            STATE(D3DRS_ZENABLE,D3DZB_FALSE);
            HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
            CHECK(!IDirect3DSurface9_Release(z));
            continue;
        }
        HR(hr);
#define DEEP(x,y) ((BYTE *)l.pBits+(y)*l.Pitch+(x)*(k ? 4 : 2))
        const float near_=k ? *(float *)DEEP(10,20) : *(WORD *)DEEP(10,20)/65535.f, far_=k ? *(float *)DEEP(50,20) : *(WORD *)DEEP(50,20)/65535.f;
        if (fabsf(near_-0.25f)>0.0001f || far_!=1) { printf("%s locked depth is %g and %g\n",project ? "FAIL" : "differs",near_,far_); failures++; }
        for (int y=40;y<50;y++) for (int x=36;x<60;x++) if (k) *(float *)DEEP(x,y)=0.1f; else *(WORD *)DEEP(x,y)=6554;
        HR(IDirect3DSurface9_UnlockRect(z));
        CHECK(wipe(dev,BLACK) && deep(dev,AREA(0,0,64,64),0xff40a0e0,0.5f));
        paint(&want,AREA(32,0,64,64),0xff40a0e0);
        paint(&want,AREA(36,40,60,50),BLACK);
        MATCH(dev,target);
        STATE(D3DRS_ZENABLE,D3DZB_FALSE);
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
        CHECK(!IDirect3DSurface9_Release(z));
    }
    if (project) CHECK(!failures);
    puts("PASS depth buffers that can be locked");
    return 1;
}
// Letters of one bit for each pixel, put together in every way
typedef struct { USHORT X, Y, Width, Height; } D3DCOMPOSERECTDESC; // Not in every header
typedef struct { USHORT SrcRectIndex, Reserved, X, Y; } D3DCOMPOSERECTDESTINATION;
static int letters(IDirect3DDevice9Ex *ex) {
    IDirect3DDevice9 *dev=(IDirect3DDevice9 *)ex;
    IDirect3DTexture9 *memory, *from, *to;
    IDirect3DSurface9 *a, *b, *back, *target;
    IDirect3DVertexBuffer9 *parts, *places;
    D3DLOCKED_RECT l;
    const D3DCOMPOSERECTDESC piece[2]={{0,0,4,2},{4,0,6,3}};
    const D3DCOMPOSERECTDESTINATION spot[2]={{1,0,3,2},{0,0,12,5}};
    BYTE now[16][16]={{0}};
    if (!project) return 1; // Wine has no one-bit textures
    HR(IDirect3DDevice9_CreateTexture(dev,16,16,1,D3DUSAGE_TEXTAPI,D3DFMT_A1,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,16,16,1,D3DUSAGE_TEXTAPI,D3DFMT_A1,D3DPOOL_DEFAULT,&from,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,16,16,1,D3DUSAGE_TEXTAPI,D3DFMT_A1,D3DPOOL_DEFAULT,&to,NULL));
    HR(IDirect3DTexture9_LockRect(memory,0,&l,NULL,0));
    static const BYTE rows[3][2]={{0xae,0x40},{0x5b,0x80},{0x05,0x40}};
    for (int y=0;y<16;y++) for (int x=0;x<2;x++) ((BYTE *)l.pBits)[y*l.Pitch+x]=y<3 ? rows[y][x] : 0;
    HR(IDirect3DTexture9_UnlockRect(memory,0));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)from));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof piece,0,0,D3DPOOL_DEFAULT,&parts,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof spot,0,0,D3DPOOL_DEFAULT,&places,NULL));
    CHECK(fill_buffer(parts,piece,sizeof piece) && fill_buffer(places,spot,sizeof spot));
    HR(IDirect3DTexture9_GetSurfaceLevel(from,0,&a));
    HR(IDirect3DTexture9_GetSurfaceLevel(to,0,&b));
    REFUSED(IDirect3DDevice9Ex_ComposeRects(ex,a,a,parts,2,places,D3DCOMPOSERECTS_COPY,0,0));
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)to));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    static const struct { D3DCOMPOSERECTSOP how; int right, down; } steps[]={{D3DCOMPOSERECTS_COPY,0,0},{D3DCOMPOSERECTS_OR,1,1},{D3DCOMPOSERECTS_AND,0,1},{D3DCOMPOSERECTS_COPY,-5,3},{D3DCOMPOSERECTS_NEG,1,0}};
    for (int s=0;s<5;s++) {
        HR(IDirect3DDevice9Ex_ComposeRects(ex,a,b,parts,2,places,steps[s].how,steps[s].right,steps[s].down));
        for (int i=0;i<2;i++) for (int y=0;y<piece[spot[i].SrcRectIndex].Height;y++) for (int x=0;x<piece[spot[i].SrcRectIndex].Width;x++) {
            const int sx=piece[spot[i].SrcRectIndex].X+x, sy=piece[spot[i].SrcRectIndex].Y+y, u=spot[i].X+steps[s].right+x, v=spot[i].Y+steps[s].down+y;
            const int bit=rows[sy][sx/8]>>(7-sx%8)&1;
            if (u<0 || v<0 || u>15 || v>15) continue;
            BYTE *d=&now[v][u];
            *d=s==0 || s==3 ? bit : s==1 ? *d|bit : s==2 ? *d&bit : *d&!bit;
        }
        HR(IDirect3DDevice9_BeginScene(dev));
        CHECK(wipe(dev,0) && put(dev,AREA(8,8,24,24),0x00336699,1,1));
        HR(IDirect3DDevice9_EndScene(dev));
        for (int y=0;y<16;y++) for (int x=0;x<16;x++) want.pixels[(y+8)*SIDE+x+8]=0x00336699|(now[y][x] ? 0xff000000 : 0);
        MATCH(dev,target);
    }
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    IDirect3DSurface9_Release(back); IDirect3DSurface9_Release(a); IDirect3DSurface9_Release(b);
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DTexture9_Release(memory) && !IDirect3DTexture9_Release(from) && !IDirect3DTexture9_Release(to));
    CHECK(!IDirect3DVertexBuffer9_Release(parts) && !IDirect3DVertexBuffer9_Release(places));
    puts("PASS letters of one bit");
    return 1;
}
// Two devices of the newer kind draw with one texture, and one reads the program's own memory.
static int shared_memory(IDirect3D9Ex *d3d,IDirect3DDevice9Ex *dev,HWND win) {
    IDirect3DDevice9Ex *other;
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    HANDLE handle=NULL;
    IDirect3DTexture9 *made, *opened, *no=NULL;
    IDirect3DSurface9 *level, *target;
    IDirect3DVertexBuffer9 *corners, *same_corners;
    Vertex v[4];
    void *at;
    DWORD pixels[4*4];
    HRESULT hr=IDirect3DDevice9Ex_CreateTexture(dev,16,16,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&made,&handle);
    if (FAILED(hr) && !project) puts("no shared handles here");
    else {
        HR(hr);
        CHECK(handle || !project);
        if (handle) {
            HR(IDirect3D9Ex_CreateDeviceEx(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,NULL,&other));
            if (project) REFUSED(IDirect3DDevice9Ex_CreateTexture(other,8,16,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&no,&handle));
            HR(IDirect3DDevice9Ex_CreateTexture(other,16,16,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&opened,&handle));
            // One device writes it and goes away, the other one draws with it.
            HR(IDirect3DTexture9_GetSurfaceLevel(made,0,&level));
            HR(IDirect3DDevice9Ex_ColorFill(dev,level,NULL,0xff8040c0));
            IDirect3DSurface9_Release(level);
            IDirect3DQuery9 *q;
            BOOL done;
            HR(IDirect3DDevice9Ex_CreateQuery(dev,D3DQUERYTYPE_EVENT,&q));
            HR(IDirect3DQuery9_Issue(q,D3DISSUE_END));
            CHECK(late(q,&done,4));
            IDirect3DQuery9_Release(q);
            CHECK(!IDirect3DTexture9_Release(made));
            // Corners travel the same way.
            handle=NULL;
            quad(v,AREA(4,6,20,22),0,1,1);
            HR(IDirect3DDevice9Ex_CreateVertexBuffer(dev,sizeof v,0,VERTEX,D3DPOOL_DEFAULT,&corners,&handle));
            HR(IDirect3DDevice9Ex_CreateVertexBuffer(other,sizeof v,0,VERTEX,D3DPOOL_DEFAULT,&same_corners,&handle));
            HR(IDirect3DVertexBuffer9_Lock(corners,0,0,&at,0));
            memcpy(at,v,sizeof v);
            HR(IDirect3DVertexBuffer9_Unlock(corners));
            HR(IDirect3DDevice9Ex_CreateQuery(dev,D3DQUERYTYPE_EVENT,&q));
            CHECK(late(q,&done,4));
            IDirect3DQuery9_Release(q);
            IDirect3DDevice9 *d=(IDirect3DDevice9 *)other;
            HR(IDirect3DDevice9_CreateRenderTarget(d,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
            HR(IDirect3DDevice9_SetRenderTarget(d,0,target));
            HR(IDirect3DDevice9_SetTexture(d,0,(IDirect3DBaseTexture9 *)opened));
            HR(IDirect3DDevice9_SetFVF(d,VERTEX));
            HR(IDirect3DDevice9_SetStreamSource(d,0,same_corners,0,sizeof *v));
            HR(IDirect3DDevice9_SetTextureStageState(d,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));
            HR(IDirect3DDevice9_BeginScene(d));
            CHECK(wipe(d,BLACK));
            HR(IDirect3DDevice9_DrawPrimitive(d,D3DPT_TRIANGLESTRIP,0,2));
            HR(IDirect3DDevice9_EndScene(d));
            paint(&want,AREA(4,6,20,22),0xff8040c0);
            MATCH(d,target);
            HR(IDirect3DDevice9_SetTexture(d,0,NULL));
            HR(IDirect3DDevice9_SetStreamSource(d,0,NULL,0,0));
            CHECK(!IDirect3DTexture9_Release(opened) && !IDirect3DVertexBuffer9_Release(corners) && !IDirect3DVertexBuffer9_Release(same_corners));
            CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DDevice9Ex_Release(other));
        } else CHECK(!IDirect3DTexture9_Release(made));
    }
    // A texture over an array of the program
    for (int i=0;i<16;i++) pixels[i]=0xff000000|i*0x0a0603;
    void *mine=pixels;
    hr=IDirect3DDevice9Ex_CreateTexture(dev,4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&made,(HANDLE *)&mine);
    if (FAILED(hr) && !project) { puts("no textures over program memory here"); return 1; }
    HR(hr);
    D3DLOCKED_RECT l;
    HR(IDirect3DTexture9_LockRect(made,0,&l,NULL,0));
    CHECK(l.pBits==pixels && l.Pitch==16);
    HR(IDirect3DTexture9_UnlockRect(made,0));
    HR(IDirect3DDevice9Ex_CreateTexture(dev,4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&opened,NULL));
    HR(IDirect3DDevice9Ex_UpdateTexture(dev,(IDirect3DBaseTexture9 *)made,(IDirect3DBaseTexture9 *)opened));
    IDirect3DDevice9 *d=(IDirect3DDevice9 *)dev;
    IDirect3DSurface9 *back;
    HR(IDirect3DDevice9_GetRenderTarget(d,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(d,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(d,0,target));
    HR(IDirect3DDevice9_SetTexture(d,0,(IDirect3DBaseTexture9 *)opened));
    HR(IDirect3DDevice9_SetFVF(d,VERTEX));
    HR(IDirect3DDevice9_SetTextureStageState(d,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));
    HR(IDirect3DDevice9_BeginScene(d));
    CHECK(wipe(d,BLACK) && put(d,AREA(2,3,6,7),0,1,1));
    HR(IDirect3DDevice9_EndScene(d));
    for (int i=0;i<16;i++) want.pixels[(3+i/4)*SIDE+2+i%4]=pixels[i];
    MATCH(d,target);
    HR(IDirect3DDevice9_SetTexture(d,0,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(d,0,back));
    IDirect3DSurface9_Release(back);
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DTexture9_Release(made) && !IDirect3DTexture9_Release(opened));
    puts("PASS shared handles and memory of the program");
    return 1;
}
