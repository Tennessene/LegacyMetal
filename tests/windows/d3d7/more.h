// Fog by table, clip planes, stencil, and textures that hold more than plain colors. Included by probe.c.
static DDPIXELFORMAT kind(DWORD flags,DWORD fourcc,DWORD bits,DWORD a,DWORD b,DWORD c,DWORD alpha) {
    DDPIXELFORMAT p={.dwSize=sizeof p,.dwFlags=flags,.dwFourCC=fourcc};
    p.dwRGBBitCount=bits; p.dwRBitMask=a; p.dwGBitMask=b; p.dwBBitMask=c; p.dwRGBAlphaBitMask=alpha;
    return p;
}
static HRESULT CALLBACK list_color(DDPIXELFORMAT *f,void *c) {
    (void)c;
    printf("texture format flags %05lx code %.4s bits %2lu masks %08lx %08lx %08lx %08lx\n",f->dwFlags,f->dwFourCC ? (char *)&f->dwFourCC : "none",f->dwRGBBitCount,f->dwRBitMask,f->dwGBitMask,f->dwBBitMask,f->dwRGBAlphaBitMask);
    return D3DENUMRET_OK;
}
static DWORD bits(float f) { DWORD d; memcpy(&d,&f,4); return d; }

static int tablefog(void) {
    static const struct { DWORD mode; float z; DWORD wanted; } all[]={{D3DFOG_LINEAR,0.5f,0x80007f},{D3DFOG_LINEAR,0.25f,0xff0000},{D3DFOG_LINEAR,0.8f,0x0000ff},
        {D3DFOG_EXP,0.5f,0x5e00a1},{D3DFOG_EXP2,0.5f,0x5e00a1}};
    HR(IDirect3DDevice7_BeginScene(dev));
    STATE(D3DRENDERSTATE_FOGENABLE,TRUE);
    STATE(D3DRENDERSTATE_FOGCOLOR,0x0000ff);
    STATE(D3DRENDERSTATE_FOGVERTEXMODE,D3DFOG_NONE);
    STATE(D3DRENDERSTATE_FOGTABLESTART,bits(0.25f));
    STATE(D3DRENDERSTATE_FOGTABLEEND,bits(0.75f));
    STATE(D3DRENDERSTATE_FOGTABLEDENSITY,bits(2));
    for (size_t i=0;i<sizeof all/sizeof *all;i++) {
        STATE(D3DRENDERSTATE_FOGTABLEMODE,all[i].mode);
        WIPE(0);
        CHECK(square(0,0,32,32,all[i].z,0xffff0000));
        CLOSE("fog by table",16,16,all[i].wanted,3);
    }
    // Without a table the last byte of the second color is how clear a finished vertex is.
    STATE(D3DRENDERSTATE_FOGTABLEMODE,D3DFOG_NONE);
    Vertex v[4];
    quad(v,0,0,32,32,0.5f,0xffff0000);
    for (int i=0;i<4;i++) v[i].specular=0x40000000;
    WIPE(0);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,FLAT,v,4,0));
    CLOSE("fog by vertex",16,16,0x4000bf,3);
    STATE(D3DRENDERSTATE_FOGENABLE,FALSE);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS fog by table and by vertex");
    return 1;
}
static int planes(void) {
    D3DMATRIX one={._11=1,._22=1,._33=1,._44=1};
    const struct { float x, y, z; DWORD c; } v[]={{-1,1,0.5f,~0u},{1,1,0.5f,~0u},{-1,-1,0.5f,~0u},{1,-1,0.5f,~0u}};
    float left[]={-1,0,0,0}, top[]={0,1,0,-0.5f}, back[4];
    for (int i=D3DTRANSFORMSTATE_WORLD;i<=D3DTRANSFORMSTATE_PROJECTION;i++) HR(IDirect3DDevice7_SetTransform(dev,i,&one));
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0x102030);
    HR(IDirect3DDevice7_SetClipPlane(dev,0,left));
    HR(IDirect3DDevice7_SetClipPlane(dev,5,top));
    HR(IDirect3DDevice7_GetClipPlane(dev,5,back));
    CHECK(back[1]==1 && back[3]==-0.5f);
    STATE(D3DRENDERSTATE_CLIPPLANEENABLE,1);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZ|D3DFVF_DIFFUSE,(void *)v,4,0));
    SHOWS("before the first plane",W/2-3,H-4,0xffffff);
    SHOWS("behind it",W/2+3,H-4,0x102030);
    WIPE(0x102030);
    STATE(D3DRENDERSTATE_CLIPPLANEENABLE,0x21);
    HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZ|D3DFVF_DIFFUSE,(void *)v,4,0));
    SHOWS("before both planes",4,4,0xffffff);
    SHOWS("behind the second",4,H/2,0x102030);
    STATE(D3DRENDERSTATE_CLIPPLANEENABLE,0);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS clip planes");
    return 1;
}
static int stencils(void) {
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    DDPIXELFORMAT f={.dwSize=sizeof f,.dwFlags=DDPF_ZBUFFER|DDPF_STENCILBUFFER};
    f.dwZBufferBitDepth=32; f.dwStencilBitDepth=8; f.dwZBitMask=0xffffff; f.dwStencilBitMask=0xff000000;
    if (project) CHECK(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_STENCIL,0,1,0)==D3DERR_STENCILBUFFER_NOTPRESENT);
    Surf *t=surface(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_3DDEVICE,0,W,H,&rgb,0), *z=surface(DDSCAPS_ZBUFFER,0,W,H,&f,0), *before=target;
    CHECK(t && z);
    HR(IDirectDrawSurface7_AddAttachedSurface(t,z));
    HR(IDirect3DDevice7_SetRenderTarget(dev,t,0));
    target=t;
    HR(IDirect3DDevice7_BeginScene(dev));
    HR(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0x000000,1,3));
    STATE(D3DRENDERSTATE_STENCILENABLE,TRUE);
    STATE(D3DRENDERSTATE_STENCILFUNC,D3DCMP_ALWAYS);
    STATE(D3DRENDERSTATE_STENCILPASS,D3DSTENCILOP_INCR);
    CHECK(square(8,8,24,24,0.5f,0xff404040));
    STATE(D3DRENDERSTATE_STENCILPASS,D3DSTENCILOP_KEEP);
    STATE(D3DRENDERSTATE_STENCILFUNC,D3DCMP_EQUAL);
    STATE(D3DRENDERSTATE_STENCILREF,4);
    CHECK(square(0,0,32,32,0.4f,0xffff0000));
    SHOWS("where the stencil fits",16,16,0xff0000);
    SHOWS("where it does not",4,4,0);
    STATE(D3DRENDERSTATE_STENCILREF,3);
    CHECK(square(0,0,32,32,0.3f,0xff0000ff));
    SHOWS("the cleared stencil",4,4,0x0000ff);
    SHOWS("not the raised one",16,16,0xff0000);
    STATE(D3DRENDERSTATE_STENCILENABLE,FALSE);
    STATE(D3DRENDERSTATE_STENCILREF,0);
    STATE(D3DRENDERSTATE_STENCILFUNC,D3DCMP_ALWAYS);
    HR(IDirect3DDevice7_EndScene(dev));
    target=before;
    HR(IDirect3DDevice7_SetRenderTarget(dev,target,0));
    HR(IDirectDrawSurface7_DeleteAttachedSurface(t,0,z));
    CHECK(!IDirectDrawSurface7_Release(z) && !IDirectDrawSurface7_Release(t));
    puts("PASS stencil");
    return 1;
}
// Asks the device for a format, since CrossOver's own does not have all of them.
typedef struct { DDPIXELFORMAT want; int found; } Search;
static HRESULT CALLBACK on_search(DDPIXELFORMAT *f,void *p) {
    Search *s=p;
    if (f->dwFlags==s->want.dwFlags && f->dwFourCC==s->want.dwFourCC && (f->dwFourCC || (f->dwRGBBitCount==s->want.dwRGBBitCount && f->dwRBitMask==s->want.dwRBitMask))) s->found=1;
    return D3DENUMRET_OK;
}
static int offered(const DDPIXELFORMAT *f) {
    Search s={*f,0};
    return SUCCEEDED(IDirect3DDevice7_EnumTextureFormats(dev,on_search,&s)) && s.found;
}
static int gray(void) {
    HR(IDirect3DDevice7_EnumTextureFormats(dev,list_color,NULL));
    const struct { const char *name; DDPIXELFORMAT f; DWORD one, two, seen1, seen2; } all[]={
        {"L8",kind(DDPF_LUMINANCE,0,8,0xff,0,0,0),0x40,0xc0,0x404040,0xc0c0c0},
        {"A8L8",kind(DDPF_LUMINANCE|DDPF_ALPHAPIXELS,0,16,0xff,0,0,0xff00),0xff40,0x00c0,0x404040,0x0000ff},
        {"A8",kind(DDPF_ALPHA,0,8,0,0,0,0),0xff,0x00,0x000000,0x0000ff}};
    HR(IDirect3DDevice7_BeginScene(dev));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    for (size_t i=0;i<sizeof all/sizeof *all;i++) {
        if (!offered(&all[i].f)) { printf("%s %s is not offered\n",project ? "FAIL" : "differs",all[i].name); CHECK(!project); continue; }
        Surf *t=surface(DDSCAPS_TEXTURE,0,16,16,&all[i].f,0), *copy=surface(DDSCAPS_TEXTURE|DDSCAPS_SYSTEMMEMORY,0,16,16,&all[i].f,0);
        CHECK(t && copy && fill(copy,all[i].one,all[i].two));
        HR(IDirectDrawSurface7_Blt(t,NULL,copy,NULL,DDBLT_WAIT,NULL));
        HR(IDirect3DDevice7_SetTexture(dev,0,t));
        WIPE(0x0000ff);
        STATE(D3DRENDERSTATE_ALPHABLENDENABLE,i>0);
        STATE(D3DRENDERSTATE_SRCBLEND,D3DBLEND_SRCALPHA);
        STATE(D3DRENDERSTATE_DESTBLEND,D3DBLEND_INVSRCALPHA);
        CHECK(square(0,0,32,32,0.5f,~0u));
        SHOWS(all[i].name,4,16,all[i].seen1);
        SHOWS(all[i].name,28,16,all[i].seen2);
        HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
        HDC dc;
        if (project) CHECK(FAILED(IDirectDrawSurface7_GetDC(t,&dc)));
        CHECK(!IDirectDrawSurface7_Release(t) && !IDirectDrawSurface7_Release(copy));
    }
    STATE(D3DRENDERSTATE_ALPHABLENDENABLE,FALSE);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS gray and alpha textures");
    return 1;
}
// Blocks of four by four pixels. The left one is red, the right one green.
static int packed(int number,const DDPIXELFORMAT *f) {
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff), clear=color(32,0xff000000,0xff0000,0xff00,0xff);
    Surf *t=surface(DDSCAPS_TEXTURE|DDSCAPS_SYSTEMMEMORY,0,16,16,f,0), *from=surface(DDSCAPS_OFFSCREENPLAIN,0,16,16,&rgb,0), *see=surface(DDSCAPS_TEXTURE|DDSCAPS_SYSTEMMEMORY,0,16,16,&clear,0);
    CHECK(t && from && see && fill(from,0xff0000,0x00ff00));
    const HRESULT hr=IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT,NULL);
    printf("references: packing DXT%d gives %08lx\n",number,hr);
    // The same picture with colors that need steps between them, to compare by eye
    DDSURFACEDESC2 s={.dwSize=sizeof s};
    HR(IDirectDrawSurface7_Lock(from,NULL,&s,DDLOCK_WAIT,NULL));
    for (int y=0;y<16;y++) for (int x=0;x<16;x++) ((DWORD *)((BYTE *)s.lpSurface+y*s.lPitch))[x]=(DWORD)(x*17)<<16|(DWORD)(y*17)<<8|0x40;
    HR(IDirectDrawSurface7_Unlock(from,NULL));
    int most=0, sum=0;
    if (SUCCEEDED(hr) && SUCCEEDED(IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT,NULL)) && SUCCEEDED(IDirectDrawSurface7_Blt(see,NULL,t,NULL,DDBLT_WAIT,NULL)))
        for (int y=0;y<16;y++) for (int x=0;x<16;x++) for (int c=0;c<24;c+=8) {
            const int off=abs((int)(read_at(from,x,y)>>c&255)-(int)(read_at(see,x,y)>>c&255));
            sum+=off;
            if (off>most) most=off;
        }
    printf("references: DXT%d of a gradient is off by %d at most and %.1f on average\n",number,most,sum/768.);
    CHECK(fill(from,0xff0000,0x00ff00));
    if (project) HR(IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT,NULL));
    if (!project) { IDirectDrawSurface7_Release(t); IDirectDrawSurface7_Release(from); IDirectDrawSurface7_Release(see); return 1; }
    HR(hr);
#define SEEN(x,y,c) do { HR(IDirectDrawSurface7_Blt(see,NULL,t,NULL,DDBLT_WAIT,NULL)); const DWORD got=read_at(see,x,y); if (got!=(c)) { printf("FAIL line %d DXT%d at %d,%d is %06lx not %06lx\n",__LINE__,number,x,y,got,(DWORD)(c)); return 0; } } while (0)
    SEEN(0,0,0xff0000); SEEN(7,15,0xff0000); SEEN(8,0,0x00ff00); SEEN(15,15,0x00ff00);
    // Into the middle of blocks, twice as large as before. The rest of these blocks stays.
    CHECK(fill(from,0x0000ff,0xffffff));
    RECT part={6,6,10,10}, to={2,2,10,10};
    HR(IDirectDrawSurface7_Blt(t,&to,from,&part,DDBLT_WAIT,NULL));
    // Only blocks with two colors can hold them exactly.
    SEEN(1,5,0xff0000); SEEN(2,2,0x0000ff); SEEN(3,9,0x0000ff); SEEN(3,10,0xff0000); SEEN(5,5,0x0000ff); SEEN(6,6,0xffffff); SEEN(9,5,0xffffff); SEEN(12,3,0x00ff00);
    // Mirrored, from a compressed picture and into one
    CHECK(fill(from,0xff0000,0x00ff00));
    HR(IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT,NULL));
    DDBLTFX fx={.dwSize=sizeof fx,.dwDDFX=DDBLTFX_MIRRORLEFTRIGHT};
    Surf *other=surface(DDSCAPS_TEXTURE|DDSCAPS_SYSTEMMEMORY,0,16,16,f,0);
    CHECK(other);
    HR(IDirectDrawSurface7_Blt(other,NULL,t,NULL,DDBLT_WAIT|DDBLT_DDFX,&fx));
    HR(IDirectDrawSurface7_Blt(t,NULL,other,NULL,DDBLT_WAIT,NULL));
    SEEN(0,0,0x00ff00); SEEN(15,15,0xff0000);
    IDirectDrawSurface7_Release(other);
    // With a color key: only the green half goes over the blue one.
    CHECK(fill(from,0x0000ff,0x0000ff));
    HR(IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT,NULL));
    CHECK(fill(from,0xff0000,0x00ff00));
    DDBLTFX key={.dwSize=sizeof key};
    key.ddckSrcColorkey.dwColorSpaceLowValue=key.ddckSrcColorkey.dwColorSpaceHighValue=0xff0000;
    HR(IDirectDrawSurface7_Blt(t,NULL,from,NULL,DDBLT_WAIT|DDBLT_KEYSRCOVERRIDE,&key));
    SEEN(3,3,0x0000ff); SEEN(12,3,0x00ff00);
    // Alpha goes in and comes out. The first format only has clear and solid.
    CHECK(fill(see,0xffff0000,number==1 ? 0 : 0x8800ff00));
    HR(IDirectDrawSurface7_Blt(t,NULL,see,NULL,DDBLT_WAIT,NULL));
    CHECK(fill(see,0,0));
    HR(IDirectDrawSurface7_Blt(see,NULL,t,NULL,DDBLT_WAIT,NULL));
    DDSURFACEDESC2 d={.dwSize=sizeof d};
    HR(IDirectDrawSurface7_Lock(see,NULL,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    const DWORD solid=((DWORD *)d.lpSurface)[2], half=((DWORD *)d.lpSurface)[13];
    HR(IDirectDrawSurface7_Unlock(see,NULL));
    if (solid!=0xffff0000 || half!=(number==1 ? 0 : 0x8800ff00)) { printf("FAIL alpha of DXT%d is %08lx and %08lx\n",number,solid,half); return 0; }
#undef SEEN
    CHECK(!IDirectDrawSurface7_Release(t) && !IDirectDrawSurface7_Release(from) && !IDirectDrawSurface7_Release(see));
    return 1;
}
static int blocks(void) {
    static const char *const names[]={"DXT1","DXT2","DXT3","DXT4","DXT5"};
    HR(IDirect3DDevice7_BeginScene(dev));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    for (int i=0;i<5;i++) {
        const DDPIXELFORMAT f=kind(DDPF_FOURCC,MAKEFOURCC('D','X','T','1'+i),0,0,0,0,0);
        const DWORD size=i ? 16 : 8;
        if (!offered(&f)) { printf("%s %s is not offered\n",project ? "FAIL" : "differs",names[i]); CHECK(!project); continue; }
        Surf *t=surface(DDSCAPS_TEXTURE|DDSCAPS_MIPMAP|DDSCAPS_COMPLEX,0,8,8,&f,0), *from=surface(DDSCAPS_TEXTURE|DDSCAPS_MIPMAP|DDSCAPS_COMPLEX|DDSCAPS_SYSTEMMEMORY,0,8,8,&f,0);
        CHECK(t && from);
        DDSURFACEDESC2 d={.dwSize=sizeof d};
        HR(IDirectDrawSurface7_GetSurfaceDesc(from,&d));
        CHECK((d.dwFlags & DDSD_LINEARSIZE) && d.dwLinearSize==4*size && d.ddpfPixelFormat.dwFourCC==f.dwFourCC && d.dwMipMapCount==4);
        Surf *level=from, *next;
        DDSCAPS2 want={DDSCAPS_TEXTURE|DDSCAPS_MIPMAP,0,0,{0}};
        for (int n=0;n<4;n++) {
            HR(IDirectDrawSurface7_Lock(level,NULL,&d,DDLOCK_WAIT,NULL));
            const int count=n ? 1 : 4;
            for (int b=0;b<count;b++) {
                BYTE *to=(BYTE *)d.lpSurface+b*size;
                memset(to,0,size);
                if (i==1 || i==2) memset(to,b&1 ? 0x88 : 0xff,8);
                if (i>2) to[0]=to[1]=b&1 ? 0x88 : 0xff;
                const WORD c=n ? 31 : b&1 ? 0x7e0 : 0xf800;
                memcpy(to+size-8,&c,2);
            }
            HR(IDirectDrawSurface7_Unlock(level,NULL));
            const HRESULT hr=IDirectDrawSurface7_GetAttachedSurface(level,&want,&next);
            if (n) IDirectDrawSurface7_Release(level);
            level=SUCCEEDED(hr) ? next : NULL;
            CHECK(level || n==3);
        }
        HR(IDirect3DDevice7_Load(dev,t,NULL,from,NULL,0));
        HR(IDirect3DDevice7_SetTexture(dev,0,t));
        WIPE(0);
        CHECK(square(0,0,32,32,0.5f,~0u));
        SHOWS(names[i],4,16,0xff0000);
        SHOWS(names[i],28,16,0x00ff00);
        STATE(D3DRENDERSTATE_ALPHABLENDENABLE,TRUE);
        STATE(D3DRENDERSTATE_SRCBLEND,D3DBLEND_SRCALPHA);
        STATE(D3DRENDERSTATE_DESTBLEND,D3DBLEND_INVSRCALPHA);
        WIPE(0x0000ff);
        CHECK(square(0,0,32,32,0.5f,~0u));
        CLOSE("the alpha of blocks",28,16,i ? 0x008877 : 0x00ff00,2);
        STATE(D3DRENDERSTATE_ALPHABLENDENABLE,FALSE);
        STAGE(0,D3DTSS_MIPFILTER,D3DTFP_POINT);
        WIPE(0);
        CHECK(square(0,0,2,2,0.5f,~0u));
        SHOWS("a small level of blocks",0,0,0x0000ff);
        STAGE(0,D3DTSS_MIPFILTER,D3DTFP_NONE);
        HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
        // Unpacked by a copy
        const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
        Surf *open=surface(DDSCAPS_OFFSCREENPLAIN,0,8,8,&rgb,0);
        CHECK(open);
        HRESULT hr=IDirectDrawSurface7_Blt(open,NULL,from,NULL,DDBLT_WAIT,NULL);
        printf("unpacking %s gives %08lx %06lx %06lx\n",names[i],hr,read_at(open,1,1),read_at(open,6,6));
        if (project) CHECK(SUCCEEDED(hr) && read_at(open,1,1)==0xff0000 && read_at(open,6,6)==0x00ff00);
        IDirectDrawSurface7_Release(open);
        CHECK(!IDirectDrawSurface7_Release(t) && !IDirectDrawSurface7_Release(from));
        CHECK(packed(i+1,&f));
    }
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    HR(IDirect3DDevice7_EndScene(dev));
    puts("PASS compressed textures");
    return 1;
}
// The first texture moves the place where the second one is read.
static int bumps(void) {
    const struct { const char *name; DDPIXELFORMAT f; DWORD flat, right; } all[]={
        {"V8U8",kind(DDPF_BUMPDUDV,0,16,0xff,0xff00,0,0),0,0x40},
        {"L6V5U5",kind(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,0,16,0x1f,0x3e0,0xfc00,0),0xfc00,0xfc08},
        {"X8L8V8U8",kind(DDPF_BUMPDUDV|DDPF_BUMPLUMINANCE,0,32,0xff,0xff00,0xff0000,0),0xff0000,0xff0040}};
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    Surf *picture=surface(DDSCAPS_TEXTURE,0,16,16,&rgb,0);
    CHECK(picture && fill(picture,0xff0000,0x00ff00));
    HR(IDirect3DDevice7_BeginScene(dev));
    for (size_t i=0;i<sizeof all/sizeof *all;i++) {
        if (!offered(&all[i].f)) { printf("%s %s is not offered\n",project ? "FAIL" : "differs",all[i].name); CHECK(!project); continue; }
        Surf *t=surface(DDSCAPS_TEXTURE,0,16,16,&all[i].f,0);
        CHECK(t);
        HR(IDirect3DDevice7_SetTexture(dev,0,t));
        HR(IDirect3DDevice7_SetTexture(dev,1,picture));
        STAGE(0,D3DTSS_COLOROP,i ? D3DTOP_BUMPENVMAPLUMINANCE : D3DTOP_BUMPENVMAP);
        STAGE(0,D3DTSS_BUMPENVMAT00,bits(1)); STAGE(0,D3DTSS_BUMPENVMAT01,0);
        STAGE(0,D3DTSS_BUMPENVMAT10,0); STAGE(0,D3DTSS_BUMPENVMAT11,bits(1));
        STAGE(0,D3DTSS_BUMPENVLSCALE,bits(1)); STAGE(0,D3DTSS_BUMPENVLOFFSET,0);
        STAGE(1,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
        STAGE(1,D3DTSS_TEXCOORDINDEX,0);
        CHECK(fill(t,all[i].flat,all[i].flat));
        WIPE(0);
        CHECK(square(0,0,32,32,0.5f,~0u));
        SHOWS(all[i].name,2,16,0xff0000);
        SHOWS(all[i].name,14,16,0xff0000);
        CHECK(fill(t,all[i].right,all[i].right));
        CHECK(square(0,0,32,32,0.4f,~0u));
        CLOSE("moved by half",2,16,0x00ff00,2);
        CLOSE("moved by half",14,16,0x00ff00,2);
        CLOSE("moved past the end",22,16,0xff0000,2);
        for (int s=0;s<2;s++) HR(IDirect3DDevice7_SetTexture(dev,s,NULL));
        CHECK(!IDirectDrawSurface7_Release(t));
    }
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    STAGE(1,D3DTSS_TEXCOORDINDEX,1);
    HR(IDirect3DDevice7_EndScene(dev));
    CHECK(!IDirectDrawSurface7_Release(picture));
    puts("PASS bump maps");
    return 1;
}
static int cubes(void) {
    static const DWORD sides[]={DDSCAPS2_CUBEMAP_POSITIVEX,DDSCAPS2_CUBEMAP_NEGATIVEX,DDSCAPS2_CUBEMAP_POSITIVEY,DDSCAPS2_CUBEMAP_NEGATIVEY,DDSCAPS2_CUBEMAP_POSITIVEZ,DDSCAPS2_CUBEMAP_NEGATIVEZ};
    static const DWORD tints[]={0xff0000,0x00ff00,0x0000ff,0xffff00,0xff00ff,0x00ffff};
    static const float to[][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    Surf *all[2];
    if (project) CHECK(!surface(DDSCAPS_TEXTURE|DDSCAPS_COMPLEX,DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES,16,8,&rgb,0));
    for (int k=0;k<2;k++) {
        Surf *cube=all[k]=surface(DDSCAPS_TEXTURE|DDSCAPS_COMPLEX|DDSCAPS_MIPMAP|(k ? 0 : DDSCAPS_SYSTEMMEMORY),DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES,16,16,&rgb,2);
        CHECK(cube);
        int attached=0;
        HR(IDirectDrawSurface7_EnumAttachedSurfaces(cube,&attached,on_attached));
        CHECK(attached==6); // Five sides and one level
        for (int i=0;i<6;i++) {
            DDSCAPS2 want={DDSCAPS_TEXTURE,DDSCAPS2_CUBEMAP|sides[i],0,{0}}, small={DDSCAPS_TEXTURE|DDSCAPS_MIPMAP,DDSCAPS2_MIPMAPSUBLEVEL,0,{0}}, is;
            Surf *side=cube, *level;
            if (i) HR(IDirectDrawSurface7_GetAttachedSurface(cube,&want,&side));
            HR(IDirectDrawSurface7_GetCaps(side,&is));
            CHECK((is.dwCaps2 & (DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES))==(DDSCAPS2_CUBEMAP|sides[i]));
            HR(IDirectDrawSurface7_GetAttachedSurface(side,&small,&level));
            if (!k) CHECK(fill(side,tints[i],tints[i]) && fill(level,tints[i]>>1&0x7f7f7f,tints[i]>>1&0x7f7f7f));
            IDirectDrawSurface7_Release(level);
            if (i) IDirectDrawSurface7_Release(side);
        }
    }
    HR(IDirect3DDevice7_Load(dev,all[1],NULL,all[0],NULL,DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES));
    HR(IDirect3DDevice7_BeginScene(dev));
    HR(IDirect3DDevice7_SetTexture(dev,0,all[1]));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    for (int pass=0;pass<2;pass++) {
        if (pass) STAGE(0,D3DTSS_MIPFILTER,D3DTFP_POINT);
        for (int i=0;i<6;i++) {
            struct { float x, y, z, w, u, v, r; } v[4];
            for (int n=0;n<4;n++) {
                v[n].x=n&1 ? 8.f : 0; v[n].y=n&2 ? 8.f : 0; v[n].z=0.5f; v[n].w=1;
                float *c=&v[n].u;
                const float a=pass ? n&1 ? 1.f : -1.f : 0, b=pass ? n&2 ? 1.f : -1.f : 0;
                for (int k=0,left=0;k<3;k++) c[k]=to[i][k] ? to[i][k] : left++ ? b : a;
            }
            WIPE(0);
            HR(IDirect3DDevice7_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DFVF_XYZRHW|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE3(0),v,4,0));
            CLOSE(pass ? "the level of a side" : "a side of the cube",4,4,pass ? tints[i]>>1&0x7f7f7f : tints[i],2);
        }
    }
    STAGE(0,D3DTSS_MIPFILTER,D3DTFP_NONE);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    HR(IDirect3DDevice7_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice7_EndScene(dev));
    for (int k=0;k<2;k++) CHECK(!IDirectDrawSurface7_Release(all[k]));
    // Drawn on side by side, as reflections are
    Surf *drawn=surface(DDSCAPS_TEXTURE|DDSCAPS_COMPLEX|DDSCAPS_3DDEVICE,DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_ALLFACES,W,W,&rgb,0), *side;
    DDSCAPS2 last={DDSCAPS_TEXTURE,DDSCAPS2_CUBEMAP|DDSCAPS2_CUBEMAP_NEGATIVEZ,0,{0}};
    CHECK(drawn);
    HR(IDirectDrawSurface7_GetAttachedSurface(drawn,&last,&side));
    HR(IDirect3DDevice7_SetRenderTarget(dev,side,0));
    HR(IDirect3DDevice7_BeginScene(dev));
    HR(IDirect3DDevice7_Clear(dev,0,NULL,D3DCLEAR_TARGET,0x336699,1,0));
    HR(IDirect3DDevice7_EndScene(dev));
    HR(IDirect3DDevice7_SetRenderTarget(dev,target,0));
    CHECK(read_at(side,W-1,3)==0x336699 && read_at(drawn,3,3)==0);
    IDirectDrawSurface7_Release(side);
    CHECK(!IDirectDrawSurface7_Release(drawn));
    puts("PASS cube textures");
    return 1;
}
// Four threads make, fill, copy, draw with and drop their own things on one device.
enum { THREADS=4, ROUNDS=150 };
typedef struct { int number, failed; } Job;
static DWORD WINAPI work(void *p) {
    Job *job=p;
    const DDPIXELFORMAT rgb=color(32,0,0xff0000,0xff00,0xff);
    const DWORD tint=0x305070u<<job->number&0xffffff;
    for (int i=0;i<ROUNDS && !job->failed;i++) {
        Surf *a=surface(DDSCAPS_TEXTURE,0,16,16,&rgb,0), *b=surface(DDSCAPS_TEXTURE,0,16,16,&rgb,0);
        IDirect3DVertexBuffer7 *v=NULL;
        D3DVERTEXBUFFERDESC d={sizeof d,0,FLAT,4};
        void *to;
        DWORD value;
        job->failed=!a || !b || !fill(a,tint,tint) || FAILED(IDirectDrawSurface7_Blt(b,NULL,a,NULL,DDBLT_WAIT,NULL)) || FAILED(IDirect3DDevice7_PreLoad(dev,b)) ||
            read_at(b,7,7)!=tint || FAILED(IDirect3D7_CreateVertexBuffer(d3d,&d,&v,0)) || FAILED(IDirect3DVertexBuffer7_Lock(v,DDLOCK_WAIT,&to,NULL));
        if (!job->failed) {
            quad(to,job->number*16.f,0,job->number*16.f+16,32,0.5f,0xff000000|tint);
            job->failed=FAILED(IDirect3DVertexBuffer7_Unlock(v)) || FAILED(IDirect3DDevice7_DrawPrimitiveVB(dev,D3DPT_TRIANGLESTRIP,v,0,4,0)) ||
                FAILED(IDirect3DDevice7_GetRenderState(dev,D3DRENDERSTATE_CULLMODE,&value)) || value!=D3DCULL_NONE;
        }
        if (v) IDirect3DVertexBuffer7_Release(v);
        if (a) job->failed|=IDirectDrawSurface7_Release(a)!=0;
        if (b) job->failed|=IDirectDrawSurface7_Release(b)!=0;
    }
    return 0;
}
static int threads(void) {
    Job jobs[THREADS];
    HANDLE all[THREADS];
    HR(IDirectDraw7_SetCooperativeLevel(dd,win,DDSCL_NORMAL|DDSCL_MULTITHREADED));
    HR(IDirect3DDevice7_BeginScene(dev));
    WIPE(0);
    STATE(D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    STATE(D3DRENDERSTATE_ZENABLE,FALSE);
    for (int i=0;i<THREADS;i++) { jobs[i]=(Job){i,0}; all[i]=CreateThread(NULL,0,work,jobs+i,0,NULL); CHECK(all[i]); }
    CHECK(WaitForMultipleObjects(THREADS,all,TRUE,40000)<THREADS);
    HR(IDirect3DDevice7_EndScene(dev));
    for (int i=0;i<THREADS;i++) {
        CloseHandle(all[i]);
        CHECK(!jobs[i].failed);
        SHOWS("what a thread drew",i*16+8,20,(0x305070u<<i)&0xffffff);
    }
    STATE(D3DRENDERSTATE_ZENABLE,TRUE);
    puts("PASS four threads on one device");
    return 1;
}
