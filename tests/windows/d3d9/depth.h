// Depth, stencil, several targets, float formats, sRGB, fog, state blocks and queries.
// Included by probe.c after shader.h.
static DWORD bits(float f) { DWORD d; memcpy(&d,&f,4); return d; }
static int deep(IDirect3DDevice9 *dev,RECT r,DWORD color,float z) {
    Vertex v[4];
    quad(v,r,color,1,1);
    for (int i=0;i<4;i++) v[i].z=z;
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    return 1;
}
#define CLEARDEEP(z,s) HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0,z,s))

static int depth_tests(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    // Eight comparisons with a nearer, an equal and a farther quad.
    CHECK(wipe(dev,0xff000000));
    CLEARDEEP(0.5f,0);
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    STATE(D3DRS_ZWRITEENABLE,FALSE);
    for (int f=D3DCMP_NEVER;f<=D3DCMP_ALWAYS;f++) for (int i=0;i<3;i++) {
        const RECT r={f*7,i*8,f*7+5,i*8+5};
        const DWORD color=0xff102030+f*0x101010+i*0x40;
        STATE(D3DRS_ZFUNC,f);
        CHECK(deep(dev,r,color,0.25f+i*0.25f));
        if ((f-1)>>i&1) paint(&want,r,color);
    }
    MATCH(dev,target);
    // A written depth hides what comes behind it.
    STATE(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    STATE(D3DRS_ZWRITEENABLE,TRUE);
    CLEARDEEP(1,0);
    CHECK(wipe(dev,0xff000000) && deep(dev,AREA(10,10,40,40),0xffff0000,0.3f) && deep(dev,AREA(20,20,50,50),0xff00ff00,0.6f));
    paint(&want,AREA(20,20,50,50),0xff00ff00);
    paint(&want,AREA(10,10,40,40),0xffff0000);
    MATCH(dev,target);
    // Clearing a part makes room there only.
    D3DRECT part={12,12,18,18};
    HR(IDirect3DDevice9_Clear(dev,1,&part,D3DCLEAR_ZBUFFER,0,1,0));
    CHECK(deep(dev,AREA(5,5,45,45),0xff0000ff,0.9f));
    RECT all=AREA(5,5,45,45);
    Picture *before=malloc(sizeof *before);
    CHECK(before);
    *before=want;
    paint(&want,all,0xff0000ff);
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        const int hidden_=((x>=10 && x<40 && y>=10 && y<40) || (x>=20 && x<50 && y>=20 && y<50)) && !(x>=12 && x<18 && y>=12 && y<18);
        if (hidden_) want.pixels[y*SIDE+x]=before->pixels[y*SIDE+x];
    }
    free(before);
    MATCH(dev,target);

    // Stencil. Mark an area, then draw only inside and only outside of it.
    CLEARDEEP(1,1);
    CHECK(wipe(dev,0xff000000));
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    STATE(D3DRS_STENCILENABLE,TRUE);
    STATE(D3DRS_STENCILFUNC,D3DCMP_ALWAYS);
    STATE(D3DRS_STENCILPASS,D3DSTENCILOP_REPLACE);
    STATE(D3DRS_STENCILREF,5);
    STATE(D3DRS_COLORWRITEENABLE,0);
    CHECK(deep(dev,AREA(16,16,32,32),0xffffffff,0));
    STATE(D3DRS_COLORWRITEENABLE,15);
    STATE(D3DRS_STENCILPASS,D3DSTENCILOP_INCR);
    STATE(D3DRS_STENCILFUNC,D3DCMP_EQUAL);
    CHECK(deep(dev,AREA(8,8,24,24),0xffff0000,0)); // Marks 6 where it draws
    paint(&want,AREA(16,16,24,24),0xffff0000);
    CHECK(deep(dev,AREA(8,8,40,40),0xff00ff00,0)); // So this finds the rest
    paint(&want,AREA(16,16,32,32),0xff00ff00);
    paint(&want,AREA(16,16,24,24),0xffff0000);
    STATE(D3DRS_STENCILREF,1);
    CHECK(deep(dev,AREA(0,30,10,40),0xff0000ff,0));
    paint(&want,AREA(0,30,10,40),0xff0000ff);
    MATCH(dev,target);
    // Both sides apart. The quad turned round decrements what the front incremented.
    CLEARDEEP(1,4);
    CHECK(wipe(dev,0xff000000));
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    STATE(D3DRS_TWOSIDEDSTENCILMODE,TRUE);
    STATE(D3DRS_STENCILFUNC,D3DCMP_ALWAYS);
    STATE(D3DRS_CCW_STENCILFUNC,D3DCMP_ALWAYS);
    STATE(D3DRS_STENCILPASS,D3DSTENCILOP_INCR);
    STATE(D3DRS_CCW_STENCILPASS,D3DSTENCILOP_DECR);
    STATE(D3DRS_COLORWRITEENABLE,0);
    CHECK(deep(dev,AREA(10,10,30,30),0xffffffff,0));
    Vertex v[4], turned[4];
    quad(v,AREA(20,20,40,40),0xffffffff,1,1);
    for (int i=0;i<4;i++) turned[i]=v[i^1];
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,turned,sizeof *v));
    STATE(D3DRS_COLORWRITEENABLE,15);
    STATE(D3DRS_TWOSIDEDSTENCILMODE,FALSE);
    STATE(D3DRS_STENCILPASS,D3DSTENCILOP_KEEP);
    STATE(D3DRS_STENCILFUNC,D3DCMP_EQUAL);
    for (int i=3;i<=5;i++) {
        STATE(D3DRS_STENCILREF,i);
        CHECK(deep(dev,AREA(0,0,64,64),0xff000000|0x40<<(i-3)*8,0));
    }
    paint(&want,AREA(0,0,64,64),0xff004000);
    paint(&want,AREA(20,20,40,40),0xff000040);
    paint(&want,AREA(10,10,30,30),0xff400000);
    paint(&want,AREA(20,20,30,30),0xff004000);
    MATCH(dev,target);
    STATE(D3DRS_STENCILENABLE,FALSE);
    STATE(D3DRS_CULLMODE,D3DCULL_CCW);

    // A pixel shader that decides the depth itself.
    CLEARDEEP(0.5f,0);
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    CHECK(wipe(dev,0xff000000));
    CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0.25, 0, 1, 0\nmov oC0, c0.z\nmov oDepth, c0.x\n",NULL) && deep(dev,AREA(4,4,12,12),0,0.9f));
    CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0.75, 0, 1, 0\nmov oC0, c0.z\nmov oDepth, c0.x\n",NULL) && deep(dev,AREA(14,4,22,12),0,0.1f));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    paint(&want,AREA(4,4,12,12),0xffffffff);
    MATCH(dev,target);
    // Depth bias brings an equal surface to the front.
    const float bias=-0.1f;
    CLEARDEEP(0.5f,0);
    STATE(D3DRS_ZFUNC,D3DCMP_LESS);
    CHECK(wipe(dev,0xff000000) && deep(dev,AREA(4,4,12,12),0xffff0000,0.55f));
    STATE(D3DRS_DEPTHBIAS,bits(bias));
    CHECK(deep(dev,AREA(14,4,22,12),0xffff0000,0.55f));
    STATE(D3DRS_DEPTHBIAS,0);
    paint(&want,AREA(14,4,22,12),0xffff0000);
    MATCH(dev,target);
    STATE(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    puts("PASS depth, stencil, parts, both sides, depth output and bias");
    return 1;
}

// The number of pixels that passed the depth test, as Halo asks for its glows.
static int counted(IDirect3DQuery9 *q,DWORD *pixels) {
    const DWORD start=GetTickCount();
    HRESULT hr;
    while ((hr=IDirect3DQuery9_GetData(q,pixels,sizeof *pixels,D3DGETDATA_FLUSH))==S_FALSE && GetTickCount()-start<5000) Sleep(0);
    HR(hr);
    CHECK(hr==S_OK);
    return 1;
}
#define COUNTED(q,wanted) do { DWORD n_=~0u; CHECK(counted(q,&n_)); if (n_!=(DWORD)(wanted)) \
    { printf("%s line %d counted %lu pixels, not %d\n",project ? "FAIL" : "differs",__LINE__,n_,(int)(wanted)); if (project) return 0; } } while (0)
static int counts(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DQuery9 *a, *b;
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_OCCLUSION,NULL));
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_OCCLUSION,&a));
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_OCCLUSION,&b));
    CHECK(IDirect3DQuery9_GetType(a)==D3DQUERYTYPE_OCCLUSION && IDirect3DQuery9_GetDataSize(a)==4);
    CHECK(wipe(dev,0xff000000));
    CLEARDEEP(1,0);
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    CHECK(deep(dev,AREA(0,0,8,16),0xff00ff00,0.2f)); // Hides the left half of what follows
    paint(&want,AREA(0,0,8,16),0xff00ff00);
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_BEGIN));
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_END));
    COUNTED(a,0);
    // Nothing has to be written, only to pass.
    STATE(D3DRS_COLORWRITEENABLE,0);
    STATE(D3DRS_ZWRITEENABLE,FALSE);
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_BEGIN));
    CHECK(deep(dev,AREA(0,0,8,8),0,0.5f));
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_END));
    HR(IDirect3DQuery9_Issue(b,D3DISSUE_BEGIN));
    CHECK(deep(dev,AREA(3,0,13,10),0,0.5f));
    HR(IDirect3DQuery9_Issue(b,D3DISSUE_END));
    CHECK(deep(dev,AREA(0,0,16,16),0,0.1f)); // Outside of both
    COUNTED(b,50);
    COUNTED(a,0);
    // Overlapping ones, which Wine cannot count, with a clear and a read between the draws.
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_BEGIN));
    CHECK(deep(dev,AREA(10,0,14,4),0,0.5f));
    HR(IDirect3DQuery9_Issue(b,D3DISSUE_BEGIN));
    CLEARDEEP(1,0);
    CHECK(deep(dev,AREA(0,0,10,2),0,0.5f));
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_END));
    MATCH(dev,target);
    CHECK(deep(dev,AREA(0,0,3,3),0,0.5f));
    HR(IDirect3DQuery9_Issue(b,D3DISSUE_END));
    COUNTED(a,36);
    COUNTED(b,29);
    COUNTED(a,36); // The answer stays
    // More queries in one picture than fit one pass of the Metal side.
    IDirect3DQuery9 *many[150];
    for (int i=0;i<150;i++) {
        HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_OCCLUSION,many+i));
        HR(IDirect3DQuery9_Issue(many[i],D3DISSUE_BEGIN));
        CHECK(deep(dev,AREA(0,0,1+i%20,1+i/20),0,0.5f));
        HR(IDirect3DQuery9_Issue(many[i],D3DISSUE_END));
    }
    for (int i=0;i<150;i++) {
        COUNTED(many[i],(1+i%20)*(1+i/20));
        CHECK(!IDirect3DQuery9_Release(many[i]));
    }
    // One that is released while it counts.
    HR(IDirect3DQuery9_Issue(a,D3DISSUE_BEGIN));
    CHECK(!IDirect3DQuery9_Release(a) && deep(dev,AREA(0,0,3,3),0,0.5f) && !IDirect3DQuery9_Release(b));
    STATE(D3DRS_COLORWRITEENABLE,15);
    STATE(D3DRS_ZWRITEENABLE,TRUE);
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    puts("PASS occlusion queries");
    return 1;
}
static int targets(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DSurface9 *second, *got;
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&second,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,1,second));
    HR(IDirect3DDevice9_GetRenderTarget(dev,1,&got));
    CHECK(got==second && IDirect3DSurface9_Release(got)==1);
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff112233,1,0)); // Every target
    CHECK(use_pixel(dev,"ps_2_0\ndef c0, 1, 0, 0.5, 1\nmov oC0, c0\nmov oC1, c0.zyxw\n",NULL));
    STATE(D3DRS_COLORWRITEENABLE1,D3DCOLORWRITEENABLE_BLUE);
    CHECK(put(dev,AREA(10,10,30,30),0,1,1));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    CHECK(put(dev,AREA(40,40,50,50),0xffffffff,1,1)); // Without a shader only the first is drawn
    HR(IDirect3DDevice9_SetRenderTarget(dev,1,NULL));
    CHECK(IDirect3DDevice9_GetRenderTarget(dev,1,&got)==D3DERR_NOTFOUND);
    STATE(D3DRS_COLORWRITEENABLE1,15);
    blank(&want,SIDE,SIDE,0xff112233);
    paint(&want,AREA(10,10,30,30),0xffff0080);
    paint(&want,AREA(40,40,50,50),0xffffffff);
    MATCH(dev,target);
    blank(&want,SIDE,SIDE,0xff112233);
    paint(&want,AREA(10,10,30,30),0xff1122ff);
    MATCH(dev,second);
    CHECK(!IDirect3DSurface9_Release(second));

    // Values beyond one survive in float targets, and read back through a texture.
    static const struct { D3DFORMAT format; DWORD expected; } wide[]={{D3DFMT_A16B16G16R16F,0x80804020},{D3DFMT_R32F,0x20802020},{D3DFMT_G16R16F,0x20804020},{D3DFMT_A32B32G32R32F,0x80804020}};
    for (int i=0;i<4;i++) {
        IDirect3DTexture9 *t;
        DWORD color;
        HR(IDirect3DDevice9_CreateTexture(dev,SIDE,SIDE,1,D3DUSAGE_RENDERTARGET,wide[i].format,D3DPOOL_DEFAULT,&t,NULL));
        HR(IDirect3DTexture9_GetSurfaceLevel(t,0,&got));
        HR(IDirect3DDevice9_SetRenderTarget(dev,0,got));
        CHECK(use_pixel(dev,"ps_2_0\ndef c0, 4, 2, 1, 4\nmov oC0, c0\n",NULL) && put(dev,AREA(0,0,64,64),0,1,1));
        HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0.125, 0, 0, 0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmul r0, r0, c0.x\nmov oC0, r0\n",NULL));
        CHECK(wipe(dev,0) && put(dev,AREA(0,0,64,64),0,1,1) && sample(dev,target,&color));
        if (!near_color(color,wide[i].expected,1)) { printf("FAIL float format %d is %08lx not %08lx\n",wide[i].format,color,wide[i].expected); return 0; }
        HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        CHECK(IDirect3DSurface9_Release(got)==1 && !IDirect3DTexture9_Release(t));
    }
    puts("PASS two targets, their masks and four float formats");
    return 1;
}

static int colors(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    DWORD color;
    CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    *(DWORD *)l.pBits=0x80808080;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    SAMPLER(D3DSAMP_SRGBTEXTURE,TRUE);
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (!near_color(color,0x80373737,2)) { printf("FAIL sRGB read %08lx\n",color); return 0; }
    STATE(D3DRS_SRGBWRITEENABLE,TRUE);
    CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (!near_color(color,0x80808080,2)) { printf("FAIL sRGB both ways %08lx\n",color); return 0; }
    SAMPLER(D3DSAMP_SRGBTEXTURE,FALSE);
    CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (!near_color(color,0x80bcbcbc,2)) { printf("FAIL sRGB write %08lx\n",color); return 0; }
    STATE(D3DRS_SRGBWRITEENABLE,FALSE);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    // Fog from the depth of the pixel, then from the distance of the vertex.
    const float start=0, end=1, density=2, far_=20;
    STATE(D3DRS_FOGENABLE,TRUE);
    STATE(D3DRS_FOGCOLOR,0x000000ff);
    STATE(D3DRS_FOGTABLEMODE,D3DFOG_LINEAR);
    STATE(D3DRS_FOGSTART,bits(start));
    STATE(D3DRS_FOGEND,bits(end));
    CHECK(deep(dev,AREA(10,10,30,30),0x80ff0000,0.25f) && sample(dev,target,&color));
    if (!near_color(color,0x80bf0040,2)) { printf("FAIL linear fog %08lx\n",color); return 0; }
    STATE(D3DRS_FOGTABLEMODE,D3DFOG_EXP);
    STATE(D3DRS_FOGDENSITY,bits(density));
    CHECK(deep(dev,AREA(10,10,30,30),0x80ff0000,0.5f) && sample(dev,target,&color));
    if (!near_color(color,0x805e00a1,2)) { printf("FAIL exponential fog %08lx\n",color); return 0; }
    STATE(D3DRS_FOGTABLEMODE,D3DFOG_NONE);
    STATE(D3DRS_FOGVERTEXMODE,D3DFOG_LINEAR);
    STATE(D3DRS_FOGEND,bits(far_));
    D3DMATRIX one={{{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}}}, flat={{{1,0,0,0, 0,1,0,0, 0,0,0.01f,0, 0,0,0,1}}};
    struct { float x, y, z; DWORD color; } wall[4]={{-1,1,5,0x80ff0000},{1,1,5,0x80ff0000},{-1,-1,5,0x80ff0000},{1,-1,5,0x80ff0000}};
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&one));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_VIEW,&one));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_PROJECTION,&flat));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_DIFFUSE));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wall,sizeof *wall));
    CHECK(sample(dev,target,&color));
    if (!near_color(color,0x80bf0040,2)) { printf("FAIL vertex fog %08lx\n",color); return 0; }
    // A perspective projection fogs by distance.
    D3DMATRIX away={{{5,0,0,0, 0,5,0,0, 0,0,0.5f,1, 0,0,0,0}}};
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_PROJECTION,&away));
    STATE(D3DRS_FOGVERTEXMODE,D3DFOG_NONE);
    STATE(D3DRS_FOGTABLEMODE,D3DFOG_LINEAR);
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wall,sizeof *wall));
    CHECK(sample(dev,target,&color));
    if (!near_color(color,0x80bf0040,2)) { printf("FAIL distance fog %08lx\n",color); return 0; }
    STATE(D3DRS_FOGENABLE,FALSE);
    STATE(D3DRS_FOGTABLEMODE,D3DFOG_NONE);
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    puts("PASS sRGB and fog");
    return 1;
}

static int blocks(IDirect3DDevice9 *dev) {
    IDirect3DStateBlock9 *all, *some;
    IDirect3DTexture9 *t, *got;
    IDirect3DQuery9 *query;
    IDirect3DSurface9 *picture;
    D3DVIEWPORT9 v={1,2,30,40,0,1}, whole={0,0,SIDE,SIDE,0,1}, read;
    D3DMATERIAL9 m={.Diffuse={0.1f,0.2f,0.3f,0.4f},.Power=7}, back;
    const float row[4]={9,8,7,6}, zero[4]={0};
    float value[4];
    DWORD state;
    BOOL done=FALSE;
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t));
    STATE(D3DRS_ALPHAREF,77);
    HR(IDirect3DDevice9_SetViewport(dev,&v));
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    HR(IDirect3DDevice9_SetTexture(dev,3,(IDirect3DBaseTexture9 *)t));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,100,row,1));
    HR(IDirect3DDevice9_CreateStateBlock(dev,D3DSBT_ALL,&all));
    STATE(D3DRS_ALPHAREF,1);
    HR(IDirect3DDevice9_SetViewport(dev,&whole));
    HR(IDirect3DDevice9_SetMaterial(dev,&(D3DMATERIAL9){.Power=1}));
    HR(IDirect3DDevice9_SetTexture(dev,3,NULL));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,100,zero,1));
    HR(IDirect3DStateBlock9_Apply(all));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_ALPHAREF,&state));
    HR(IDirect3DDevice9_GetViewport(dev,&read));
    HR(IDirect3DDevice9_GetMaterial(dev,&back));
    HR(IDirect3DDevice9_GetVertexShaderConstantF(dev,100,value,1));
    HR(IDirect3DDevice9_GetTexture(dev,3,(IDirect3DBaseTexture9 **)&got));
    CHECK(state==77 && !memcmp(&read,&v,sizeof v) && !memcmp(&back,&m,sizeof m) && !memcmp(value,row,sizeof row) && got==t);
    IDirect3DTexture9_Release(got);
    // Recording leaves the device alone. Capture then takes only what was recorded.
    HR(IDirect3DDevice9_BeginStateBlock(dev));
    REFUSED(IDirect3DDevice9_BeginStateBlock(dev));
    STATE(D3DRS_ALPHAREF,5);
    HR(IDirect3DDevice9_SetTexture(dev,3,NULL));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,100,zero,1));
    HR(IDirect3DDevice9_EndStateBlock(dev,&some));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_ALPHAREF,&state));
    CHECK(state==77);
    HR(IDirect3DStateBlock9_Apply(some));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_ALPHAREF,&state));
    HR(IDirect3DDevice9_GetVertexShaderConstantF(dev,100,value,1));
    HR(IDirect3DDevice9_GetTexture(dev,3,(IDirect3DBaseTexture9 **)&got));
    HR(IDirect3DDevice9_GetViewport(dev,&read));
    CHECK(state==5 && !value[0] && !got && !memcmp(&read,&v,sizeof v));
    STATE(D3DRS_ALPHAREF,6);
    HR(IDirect3DStateBlock9_Capture(some));
    STATE(D3DRS_ALPHAREF,1);
    HR(IDirect3DStateBlock9_Apply(some));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_ALPHAREF,&state));
    CHECK(state==6);
    // A block keeps its texture alive after the program lets go.
    CHECK(!IDirect3DTexture9_Release(t));
    HR(IDirect3DStateBlock9_Apply(all));
    HR(IDirect3DDevice9_GetTexture(dev,3,(IDirect3DBaseTexture9 **)&got));
    CHECK(got==t);
    IDirect3DTexture9_Release(got);
    HR(IDirect3DDevice9_SetTexture(dev,3,NULL));
    CHECK(!IDirect3DStateBlock9_Release(all) && !IDirect3DStateBlock9_Release(some));
    STATE(D3DRS_ALPHAREF,0);
    HR(IDirect3DDevice9_SetViewport(dev,&whole));

    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_EVENT,NULL));
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_EVENT,&query));
    HR(IDirect3DQuery9_Issue(query,D3DISSUE_END));
    for (int i=0;i<1000 && !done;i++) if (IDirect3DQuery9_GetData(query,&done,sizeof done,D3DGETDATA_FLUSH)!=S_OK) { done=FALSE; Sleep(1); }
    CHECK(done && !IDirect3DQuery9_Release(query));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,32,32,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&picture,NULL));
    HR(IDirect3DDevice9_SetCursorProperties(dev,3,4,picture));
    REFUSED(IDirect3DDevice9_SetCursorProperties(dev,32,4,picture));
    CHECK(!IDirect3DDevice9_ShowCursor(dev,TRUE) && IDirect3DDevice9_ShowCursor(dev,FALSE));
    CHECK(!IDirect3DSurface9_Release(picture));
    puts("PASS state blocks, recording, event query and cursor");
    return 1;
}

static int depth_checks(HWND win,IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target, *depth, *got;
    D3DSURFACE_DESC d;
    DWORD state;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,TRUE,&depth,NULL));
    REFUSED(IDirect3DDevice9_SetDepthStencilSurface(dev,target));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,depth));
    HR(IDirect3DDevice9_GetDepthStencilSurface(dev,&got));
    CHECK(got==depth && IDirect3DSurface9_Release(got)==1);
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(depth_tests(dev,target) && counts(dev,target));
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
    CHECK(IDirect3DDevice9_GetDepthStencilSurface(dev,&got)==D3DERR_NOTFOUND);
    HR(IDirect3DDevice9_SetSoftwareVertexProcessing(dev,FALSE)); // Halo sets it at the start
    CHECK(!IDirect3DDevice9_GetSoftwareVertexProcessing(dev));
    CHECK(targets(dev,target) && colors(dev,target) && blocks(dev));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(depth) && !IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(back));
    // A device that brings its own depth buffer, as most games ask for.
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    p.EnableAutoDepthStencil=TRUE;
    p.AutoDepthStencilFormat=D3DFMT_D24S8;
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_GetRenderState(dev,D3DRS_ZENABLE,&state));
    HR(IDirect3DDevice9_GetDepthStencilSurface(dev,&got));
    HR(IDirect3DSurface9_GetDesc(got,&d));
    CHECK(state==D3DZB_TRUE && d.Format==D3DFMT_D24S8 && d.Width==320 && d.Height==240 && d.Usage==D3DUSAGE_DEPTHSTENCIL);
    REFUSED(IDirect3DDevice9_Reset(dev,&p)); // The program holds it
    CHECK(!IDirect3DSurface9_Release(got));
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0xff203040,1,0));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(deep(dev,AREA(100,100,200,200),0xffff8000,0.5f) && deep(dev,AREA(50,50,150,150),0xff0080ff,0.7f));
    HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
    presents++;
    p=windowed(0,0);
    HR(IDirect3DDevice9_Reset(dev,&p));
    (void)win;
    puts("PASS automatic depth buffer");
    return 1;
}
