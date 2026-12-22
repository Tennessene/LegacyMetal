// Lights, materials, texture coordinates that are generated or transformed, clip planes, points and
// bump mapping. Included by probe.c. The expected colors follow the documented formulas.
typedef struct { float x, y, z, nx, ny, nz; DWORD color; float u, v; } Lit;
#define LIT (D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_DIFFUSE|D3DFVF_TEX1)
static int failures;
static int pixel_at(IDirect3DDevice9 *dev,IDirect3DSurface9 *target,int x,int y,DWORD *out) {
    IDirect3DSurface9 *copy;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    *out=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x];
    HR(IDirect3DSurface9_UnlockRect(copy));
    IDirect3DSurface9_Release(copy);
    return 1;
}
static DWORD rgb(double r,double g,double b,double a) {
    const double c[]={a,r,g,b};
    DWORD out=0;
    for (int i=0;i<4;i++) out=out<<8|(DWORD)((c[i]<0 ? 0 : c[i]>1 ? 1 : c[i])*255+0.5);
    return out;
}
// A small quad around a place that faces the viewer. Small, so that light hardly differs across it.
static int facing(IDirect3DDevice9 *dev,float x,float y,float z,float half,DWORD color,float u,float v) {
    const Lit q[4]={{x-half,y+half,z,0,0,-1,color,u,v},{x+half,y+half,z,0,0,-1,color,u,v},{x-half,y-half,z,0,0,-1,color,u,v},{x+half,y-half,z,0,0,-1,color,u,v}};
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,q,sizeof *q));
    return 1;
}
static int expect(IDirect3DDevice9 *dev,IDirect3DSurface9 *target,const char *name,int x,int y,DWORD expected,int limit) {
    DWORD got;
    CHECK(pixel_at(dev,target,x,y,&got));
    if (!near_color(got,expected,limit)) { printf("%s %s is %08lx not %08lx\n",project ? "FAIL" : "differs",name,got,expected); failures++; }
    return 1;
}
#define BLACK 0xff000000
#define SHOW(name,expected) CHECK(wipe(dev,BLACK) && facing(dev,0,0,0.5f,0.05f,color,0,0) && expect(dev,target,name,SIDE/2,SIDE/2,expected,2))
static D3DMATRIX unit(void) { D3DMATRIX m={0}; for (int i=0;i<4;i++) m.m[i][i]=1; return m; }

static int lights(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const DWORD color=0xc0804020;
    D3DMATERIAL9 m={.Diffuse={1,0.5f,1,0.6f},.Ambient={0.5f,1,0.25f,0},.Specular={1,1,0.5f,0},.Emissive={0.1f,0,0.2f,0},.Power=10}, plain={.Diffuse={1,1,1,1}};
    D3DLIGHT9 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={0.8f,0.4f,0.2f,0},.Direction={0,0,3}}, lamp, got;
    BOOL on;
    D3DMATRIX world=unit();
    IDirect3DStateBlock9 *block;
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    STATE(D3DRS_LIGHTING,TRUE);
    STATE(D3DRS_COLORVERTEX,FALSE);
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    STATE(D3DRS_AMBIENT,0xff336699);
    SHOW("ambient",rgb(0.1+0.5*0.2,0.4,0.2+0.25*0.6,0.6));
    REFUSED(IDirect3DDevice9_GetLight(dev,7,&got));
    REFUSED(IDirect3DDevice9_GetLightEnable(dev,7,&on));
    lamp=sun;
    lamp.Type=0;
    REFUSED(IDirect3DDevice9_SetLight(dev,7,&lamp));
    HR(IDirect3DDevice9_SetLight(dev,7,&sun));
    HR(IDirect3DDevice9_GetLight(dev,7,&got));
    HR(IDirect3DDevice9_GetLightEnable(dev,7,&on));
    CHECK(!memcmp(&got,&sun,sizeof sun) && !on);
    HR(IDirect3DDevice9_LightEnable(dev,7,TRUE));
    HR(IDirect3DDevice9_GetLightEnable(dev,7,&on));
    CHECK(on);
    STATE(D3DRS_AMBIENT,0);
    SHOW("directional",rgb(0.9,0.2,0.4,0.6));
    HR(IDirect3DDevice9_SetMaterial(dev,&plain));
    sun.Direction=(D3DVECTOR){0,0.6f,0.8f};
    HR(IDirect3DDevice9_SetLight(dev,7,&sun));
    SHOW("directional at an angle",rgb(0.64,0.32,0.16,1));
    sun.Direction=(D3DVECTOR){0,0,-1};
    HR(IDirect3DDevice9_SetLight(dev,7,&sun));
    SHOW("light from behind",BLACK);
    HR(IDirect3DDevice9_LightEnable(dev,7,FALSE));
    // Two units away, with one half left by the attenuation.
    lamp=(D3DLIGHT9){.Type=D3DLIGHT_POINT,.Diffuse={1,0.5f,0.25f,0},.Ambient={0,0.2f,0,0},.Position={0,0,-1.5f},.Range=10,.Attenuation0=0.5f,.Attenuation1=0.25f,.Attenuation2=0.25f};
    HR(IDirect3DDevice9_SetLight(dev,100000,&lamp));
    HR(IDirect3DDevice9_LightEnable(dev,100000,TRUE));
    plain.Ambient=(D3DCOLORVALUE){1,1,1,1};
    HR(IDirect3DDevice9_SetMaterial(dev,&plain));
    SHOW("point",rgb(0.5,0.35,0.125,1));
    lamp.Range=1.9f;
    HR(IDirect3DDevice9_SetLight(dev,100000,&lamp));
    SHOW("point out of range",BLACK);
    lamp=(D3DLIGHT9){.Type=D3DLIGHT_SPOT,.Diffuse={1,0.5f,0.25f,0},.Position={0,0,-1.5f},.Direction={0,0,1},.Range=10,.Attenuation0=1,.Falloff=2,
                     .Theta=0.34906585f,.Phi=1.04719755f};
    HR(IDirect3DDevice9_SetLight(dev,100000,&lamp));
    SHOW("spot",rgb(1,0.5,0.25,1));
    lamp.Direction=(D3DVECTOR){0.34202014f,0,0.93969262f}; // Turned by 20 degrees, between both cones
    HR(IDirect3DDevice9_SetLight(dev,100000,&lamp));
    SHOW("spot at its edge",rgb(0.3846,0.1923,0.0962,1));
    lamp.Direction=(D3DVECTOR){0.6f,0,0.8f};
    HR(IDirect3DDevice9_SetLight(dev,100000,&lamp));
    SHOW("spot outside",BLACK);
    HR(IDirect3DDevice9_LightEnable(dev,100000,FALSE));
    // Highlights
    sun=(D3DLIGHT9){.Type=D3DLIGHT_DIRECTIONAL,.Specular={0.5f,0.4f,0.8f,0},.Direction={0,0.6f,0.8f}};
    HR(IDirect3DDevice9_SetLight(dev,7,&sun));
    HR(IDirect3DDevice9_LightEnable(dev,7,TRUE));
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    STATE(D3DRS_SPECULARENABLE,TRUE);
    SHOW("specular",rgb(0.1+0.5*0.5905,0.4*0.5905,0.2+0.4*0.5905,0.6));
    STATE(D3DRS_LOCALVIEWER,FALSE);
    SHOW("specular from afar",rgb(0.1+0.5*0.5905,0.4*0.5905,0.2+0.4*0.5905,0.6));
    STATE(D3DRS_LOCALVIEWER,TRUE);
    STATE(D3DRS_SPECULARENABLE,FALSE);
    SHOW("specular off",rgb(0.1,0,0.2,0.6));
    // Vertex colors in place of the material
    sun=(D3DLIGHT9){.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={1,1,1,0},.Direction={0,0,1}};
    HR(IDirect3DDevice9_SetLight(dev,7,&sun));
    STATE(D3DRS_COLORVERTEX,TRUE);
    SHOW("vertex color",rgb(0.1+128/255.,64/255.,0.2+32/255.,192/255.));
    STATE(D3DRS_DIFFUSEMATERIALSOURCE,D3DMCS_MATERIAL);
    STATE(D3DRS_EMISSIVEMATERIALSOURCE,D3DMCS_COLOR1);
    m.Diffuse=(D3DCOLORVALUE){0.25f,0.25f,0.25f,0.6f};
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    SHOW("emissive vertex color",rgb(0.25+128/255.,0.25+64/255.,0.25+32/255.,0.6));
    STATE(D3DRS_DIFFUSEMATERIALSOURCE,D3DMCS_COLOR1);
    STATE(D3DRS_EMISSIVEMATERIALSOURCE,D3DMCS_MATERIAL);
    STATE(D3DRS_COLORVERTEX,FALSE);
    // A larger object has shorter normals until they are normalized.
    HR(IDirect3DDevice9_SetMaterial(dev,&plain));
    for (int i=0;i<3;i++) world.m[i][i]=2;
    world.m[3][2]=-0.5f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&world));
    SHOW("scaled normal",rgb(0.5,0.5,0.5,1));
    STATE(D3DRS_NORMALIZENORMALS,TRUE);
    SHOW("normalized normal",0xffffffff);
    STATE(D3DRS_NORMALIZENORMALS,FALSE);
    world=unit();
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&world));
    // Lights belong to a state block of the vertex side.
    HR(IDirect3DDevice9_CreateStateBlock(dev,D3DSBT_VERTEXSTATE,&block));
    HR(IDirect3DDevice9_LightEnable(dev,7,FALSE));
    lamp=sun;
    lamp.Diffuse.r=0;
    HR(IDirect3DDevice9_SetLight(dev,7,&lamp));
    HR(IDirect3DStateBlock9_Apply(block));
    CHECK(!IDirect3DStateBlock9_Release(block));
    SHOW("light from a state block",0xffffffff);
    HR(IDirect3DDevice9_LightEnable(dev,7,FALSE));
    // A light that was only switched on is white and shines along z.
    HR(IDirect3DDevice9_LightEnable(dev,3,TRUE));
    SHOW("light that was never set",0xffffffff);
    HR(IDirect3DDevice9_LightEnable(dev,3,FALSE));
    STATE(D3DRS_COLORVERTEX,TRUE);
    STATE(D3DRS_LIGHTING,FALSE);
    CHECK(!failures);
    puts("PASS lights, materials, highlights and normals");
    return 1;
}

// A texture of 4x4 colors tells which place was read.
static DWORD tile(int x,int y) { return 0xff000000|(x*60+20)<<16|(y*60+20)<<8|0x40; }
static int coordinates(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const DWORD color=0xffffffff;
    IDirect3DTexture9 *t, *bump;
    D3DLOCKED_RECT l;
    D3DMATRIX m=unit(), world=unit();
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t) && texture(dev,1,1,D3DFMT_A8R8G8B8,&bump));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tile(x,y);
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
#define TILE(name,x,y,u,v) CHECK(wipe(dev,BLACK) && facing(dev,0,0,0.5f,0.05f,color,u,v) && expect(dev,target,name,SIDE/2,SIDE/2,tile(x,y),1))
    TILE("plain coordinate",1,2,0.375f,0.625f);
    // The third row moves a coordinate with two values.
    m.m[0][0]=0.5f; m.m[2][0]=0.25f; m.m[2][1]=0.5f; m.m[3][0]=0.3f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&m));
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_COUNT2);
    TILE("moved coordinate",2,2,0.75f,0.125f); // 0.625, 0.625
    m=unit();
    m.m[2][2]=2;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&m));
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_COUNT3|D3DTTFF_PROJECTED);
    TILE("divided coordinate",1,2,0.75f,1.25f); // By 2
    // From the place of the vertex in front of the viewer, which is 0, 0, 0.5
    m=unit();
    m.m[2][0]=0.75f; m.m[3][1]=0.875f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&m));
    STAGE(0,D3DTSS_TEXCOORDINDEX,D3DTSS_TCI_CAMERASPACEPOSITION);
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_COUNT2);
    TILE("coordinate from the position",1,3,0,0); // 0.375, 0.875
    // From the normal, which is 0, 0, -1
    m=unit();
    m.m[2][0]=-0.625f; m.m[3][1]=0.375f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&m));
    STAGE(0,D3DTSS_TEXCOORDINDEX,D3DTSS_TCI_CAMERASPACENORMAL);
    TILE("coordinate from the normal",2,1,0,0);
    // The view along z comes straight back.
    STAGE(0,D3DTSS_TEXCOORDINDEX,D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR);
    TILE("coordinate from the reflection",2,1,0,0);
    // The middle of a sphere map shows what is behind the viewer.
    STAGE(0,D3DTSS_TEXCOORDINDEX,D3DTSS_TCI_SPHEREMAP);
    m=unit();
    m.m[3][0]=0.125f; m.m[3][1]=-0.125f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&m));
    TILE("coordinate of a sphere map",2,1,0,0);
    STAGE(0,D3DTSS_TEXCOORDINDEX,0);
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
    // The first stage moves the place that the second one reads.
    HR(IDirect3DTexture9_LockRect(bump,0,&l,NULL,0));
    *(DWORD *)l.pBits=0xffff00ff;
    HR(IDirect3DTexture9_UnlockRect(bump,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)bump));
    HR(IDirect3DDevice9_SetTexture(dev,1,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_BUMPENVMAP);
    STAGE(0,D3DTSS_BUMPENVMAT00,bits(0.25f));
    STAGE(0,D3DTSS_BUMPENVMAT01,bits(0.5f));
    STAGE(1,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(1,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(1,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(1,D3DTSS_TEXCOORDINDEX,0);
    TILE("bump mapping",2,3,0.375f,0.375f);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    STAGE(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    STAGE(1,D3DTSS_TEXCOORDINDEX,1);
    STAGE(0,D3DTSS_BUMPENVMAT00,0);
    STAGE(0,D3DTSS_BUMPENVMAT01,0);
    HR(IDirect3DDevice9_SetTexture(dev,1,NULL));
    // Fog by the straight distance, which is 1 at this place, and not by the depth
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&world));
    STATE(D3DRS_FOGENABLE,TRUE);
    STATE(D3DRS_FOGCOLOR,0);
    STATE(D3DRS_FOGVERTEXMODE,D3DFOG_LINEAR);
    STATE(D3DRS_FOGSTART,0);
    STATE(D3DRS_FOGEND,bits(2));
    STATE(D3DRS_RANGEFOGENABLE,TRUE);
    CHECK(wipe(dev,BLACK) && facing(dev,0.6f,0,0.8f,0.03f,color,0,0) && expect(dev,target,"fog by range",51,32,0xff808080,3));
    STATE(D3DRS_RANGEFOGENABLE,FALSE);
    CHECK(wipe(dev,BLACK) && facing(dev,0.6f,0,0.8f,0.03f,color,0,0) && expect(dev,target,"fog by depth",51,32,0xff999999,3));
    STATE(D3DRS_FOGENABLE,FALSE);
    STATE(D3DRS_FOGVERTEXMODE,D3DFOG_NONE);
    STATE(D3DRS_FOGEND,bits(1));
    CHECK(!failures && !IDirect3DTexture9_Release(t) && !IDirect3DTexture9_Release(bump));
    puts("PASS generated and transformed coordinates, bump mapping and fog by range");
    return 1;
}

static int planes_and_points(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const float half[4]={1,0,0,-0.01f}, low[4]={0,-1,0,0.49f}; // Right of the middle, and below a quarter
    float back[4];
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    struct { float x, y, z, size; DWORD color; } dot={-0.5f,0.5f,0.5f,8,0xff00ff00};
    D3DMATRIX m=unit();
    HR(IDirect3DDevice9_SetClipPlane(dev,0,half));
    HR(IDirect3DDevice9_SetClipPlane(dev,3,low));
    HR(IDirect3DDevice9_GetClipPlane(dev,3,back));
    CHECK(!memcmp(back,low,sizeof low));
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    STATE(D3DRS_CLIPPLANEENABLE,1);
    CHECK(wipe(dev,BLACK) && facing(dev,0,0,0.5f,1,0xff8040c0,0,0));
    paint(&want,AREA(33,0,64,64),0xff8040c0);
    MATCH(dev,target);
    STATE(D3DRS_CLIPPLANEENABLE,1|8);
    CHECK(wipe(dev,BLACK) && facing(dev,0,0,0.5f,1,0xff8040c0,0,0));
    paint(&want,AREA(33,17,64,64),0xff8040c0);
    MATCH(dev,target);
    // The planes stay in the world when the object moves.
    m.m[3][0]=-0.5f;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&m));
    CHECK(wipe(dev,BLACK) && facing(dev,0.5f,0,0.5f,1,0xff8040c0,0,0));
    paint(&want,AREA(33,17,64,64),0xff8040c0);
    MATCH(dev,target);
    m=unit();
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&m));
    // A vertex shader has them in clip space.
    CHECK(use_vertex(dev,"vs_2_0\ndcl_position v0\ndcl_color v1\nmov oPos, v0\nmov oD0, v1\n",NULL));
    CHECK(wipe(dev,BLACK) && facing(dev,0,0,0.5f,1,0xff8040c0,0,0));
    paint(&want,AREA(33,17,64,64),0xff8040c0);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    STATE(D3DRS_CLIPPLANEENABLE,0);

    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_PSIZE|D3DFVF_DIFFUSE));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_POINTLIST,1,&dot,sizeof dot));
    paint(&want,AREA(12,12,20,20),0xff00ff00);
    MATCH(dev,target);
    STATE(D3DRS_POINTSIZE_MAX,bits(4));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_POINTLIST,1,&dot,sizeof dot));
    paint(&want,AREA(14,14,18,18),0xff00ff00);
    MATCH(dev,target);
    STATE(D3DRS_POINTSIZE_MAX,bits(64));
    // By distance: 64 pixels, a size of 0.1 and a factor of one over the root of 0.64
    STATE(D3DRS_POINTSCALEENABLE,TRUE);
    STATE(D3DRS_POINTSCALE_A,bits(0.64f));
    dot.size=0.1f;
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_POINTLIST,1,&dot,sizeof dot));
    paint(&want,AREA(12,12,20,20),0xff00ff00);
    MATCH(dev,target);
    STATE(D3DRS_POINTSCALEENABLE,FALSE);
    STATE(D3DRS_POINTSCALE_A,bits(1));
    // A sprite shows a whole texture.
    CHECK(texture(dev,2,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int i=0;i<4;i++) ((DWORD *)((BYTE *)l.pBits+(i>>1)*l.Pitch))[i&1]=0xff202020+i*0x303030;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STATE(D3DRS_POINTSPRITEENABLE,TRUE);
    dot.size=8;
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_POINTLIST,1,&dot,sizeof dot));
    for (int i=0;i<4;i++) paint(&want,AREA(12+(i&1)*4,12+(i>>1)*4,16+(i&1)*4,16+(i>>1)*4),0xff202020+i*0x303030);
    MATCH(dev,target);
    STATE(D3DRS_POINTSPRITEENABLE,FALSE);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    puts("PASS clip planes, points and point sprites");
    return 1;
}

static int vertex_checks(IDirect3DDevice9 *dev,IDirect3DSurface9 *target); // In vertices.h
static int light_checks(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    HR(IDirect3DDevice9_BeginScene(dev));
    const D3DMATRIX same=unit();
    const D3DTRANSFORMSTATETYPE all[]={D3DTS_WORLD,D3DTS_VIEW,D3DTS_PROJECTION,D3DTS_TEXTURE0};
    D3DMATRIX before[4];
    for (int i=0;i<4;i++) { HR(IDirect3DDevice9_GetTransform(dev,all[i],before+i)); HR(IDirect3DDevice9_SetTransform(dev,all[i],&same)); }
    CHECK(lights(dev,target) && coordinates(dev,target) && planes_and_points(dev,target) && vertex_checks(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    for (int i=0;i<4;i++) HR(IDirect3DDevice9_SetTransform(dev,all[i],before+i));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(back));
    return 1;
}
