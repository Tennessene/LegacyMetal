// Vertices that are processed into a buffer, blended between matrices and between two shapes.
// Included by probe.c after light.h.
static int fill_buffer(IDirect3DVertexBuffer9 *b,const void *from,UINT size) {
    void *p;
    HR(IDirect3DVertexBuffer9_Lock(b,0,size,&p,0));
    memcpy(p,from,size);
    HR(IDirect3DVertexBuffer9_Unlock(b));
    return 1;
}
static int same(const char *name,const float *got,const float *expected,int count,float limit) {
    for (int i=0;i<count;i++) if (!(fabsf(got[i]-expected[i])<=limit)) {
        printf("%s %s value %d is %g not %g\n",project ? "FAIL" : "differs",name,i,got[i],expected[i]);
        failures++;
        break;
    }
    return 1;
}
typedef struct { float x, y, z, w; DWORD color, bright; float u, v; } Done;
#define DONE (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_SPECULAR|D3DFVF_TEX1)
static int read_done(IDirect3DVertexBuffer9 *b,UINT first,UINT count,Done *out) {
    void *p;
    HR(IDirect3DVertexBuffer9_Lock(b,first*sizeof *out,count*sizeof *out,&p,D3DLOCK_READONLY));
    memcpy(out,p,count*sizeof *out);
    HR(IDirect3DVertexBuffer9_Unlock(b));
    return 1;
}
static int processed(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    // Two vertices to skip, then a quad.
    const Lit in[6]={{9,9,9,0,0,1,0,0,0},{9,9,9,0,0,1,0,0,0},{-0.5f,0.5f,1,0,0,-1,0xff4080c0,0,0},{0.5f,0.5f,1,0,0,-1,0xff4080c0,1,0},
                     {-0.5f,-0.5f,1,0,0,-1,0xff4080c0,0,1},{0.5f,-0.5f,1,0,0,-1,0xff4080c0,1,1}};
    const D3DVIEWPORT9 part={8,16,32,24,0.25f,0.75f};
    D3DVIEWPORT9 whole;
    // A projection that divides by z: z from 0.5 to 2.
    D3DMATRIX p={0}, world=unit(), one=unit(), t=unit();
    IDirect3DVertexBuffer9 *from, *to, *plain;
    Done out[8], start[8];
    p.m[0][0]=p.m[1][1]=1; p.m[2][2]=4/3.f; p.m[2][3]=1; p.m[3][2]=-2/3.f;
    world.m[3][2]=1; // Two units away
    HR(IDirect3DDevice9_GetViewport(dev,&whole));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof in,0,LIT,D3DPOOL_SYSTEMMEM,&from,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,8*sizeof *out,0,DONE,D3DPOOL_SYSTEMMEM,&to,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,8*sizeof *out,0,0,D3DPOOL_SYSTEMMEM,&plain,NULL));
    memset(start,0x55,sizeof start);
    CHECK(fill_buffer(from,in,sizeof in) && fill_buffer(to,start,sizeof start));
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,from,0,sizeof *in));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&world));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_PROJECTION,&p));
    HR(IDirect3DDevice9_SetViewport(dev,&part));
    HR(IDirect3DDevice9_ProcessVertices(dev,2,1,4,to,NULL,0));
    CHECK(read_done(to,0,8,out));
    CHECK(!memcmp(out,start,sizeof *out) && !memcmp(out+5,start+5,3*sizeof *out)); // Only those four
    for (int i=0;i<4;i++) {
        const float expected[4]={24+(i&1 ? 4.f : -4.f),28+(i&2 ? 3.f : -3.f),0.75f,0.5f};
        same("processed place",&out[1+i].x,expected,4,0.001f);
        if (out[1+i].color!=0xff4080c0 || out[1+i].u!=(i&1) || out[1+i].v!=(i&2)/2) { printf("%s processed color %08lx at %g,%g\n",project ? "FAIL" : "differs",out[1+i].color,out[1+i].u,out[1+i].v); failures++; }
    }
    // They draw at the same pixels as the source does.
    HR(IDirect3DDevice9_SetViewport(dev,&whole));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_SetFVF(dev,DONE));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,to,0,sizeof *out));
    HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,1,2));
    paint(&want,AREA(20,25,28,31),0xff4080c0);
    MATCH(dev,target);
    // Twice into one buffer without looking, each drawn before the next call, then a part changed by hand
    HR(IDirect3DDevice9_SetViewport(dev,&whole));
    CHECK(wipe(dev,BLACK));
    for (int i=0;i<3;i++) {
        const D3DVIEWPORT9 spot={i*20,i*16,16,16,0,1};
        HR(IDirect3DDevice9_SetViewport(dev,&spot));
        HR(IDirect3DDevice9_SetFVF(dev,LIT));
        HR(IDirect3DDevice9_SetStreamSource(dev,0,from,0,sizeof *in));
        HR(IDirect3DDevice9_ProcessVertices(dev,2,2,4,to,NULL,0));
        HR(IDirect3DDevice9_SetViewport(dev,&whole));
        DWORD color=0xff4080c0;
        if (i==2) {
            Done *v;
            color=0xffe0a020;
            HR(IDirect3DVertexBuffer9_Lock(to,2*sizeof *v,4*sizeof *v,(void **)&v,0));
            for (int n=0;n<4;n++) v[n].color=color;
            HR(IDirect3DVertexBuffer9_Unlock(to));
        }
        HR(IDirect3DDevice9_SetFVF(dev,DONE));
        HR(IDirect3DDevice9_SetStreamSource(dev,0,to,0,sizeof *out));
        HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,2,2));
        paint(&want,AREA(i*20+6,i*16+6,i*20+10,i*16+10),color);
    }
    MATCH(dev,target);
    // The buffer is current right after the call, also for a second one that reads it.
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,from,0,sizeof *in));
    if (project) {
        REFUSED(IDirect3DDevice9_ProcessVertices(dev,0,5,4,to,NULL,0)); // One too many
        REFUSED(IDirect3DDevice9_ProcessVertices(dev,0,0,4,plain,NULL,0)); // No layout
        REFUSED(IDirect3DDevice9_ProcessVertices(dev,0,0,4,NULL,NULL,0));
        // Lights, a texture transform and fog
        const D3DMATERIAL9 m={.Diffuse={1,1,1,0.4f}};
        const D3DLIGHT9 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={0.8f,0.4f,0.2f,0},.Direction={0,0.6f,0.8f}};
        HR(IDirect3DDevice9_SetMaterial(dev,&m));
        HR(IDirect3DDevice9_SetLight(dev,0,&sun));
        HR(IDirect3DDevice9_LightEnable(dev,0,TRUE));
        STATE(D3DRS_LIGHTING,TRUE);
        STATE(D3DRS_COLORVERTEX,FALSE);
        STATE(D3DRS_FOGENABLE,TRUE);
        STATE(D3DRS_FOGVERTEXMODE,D3DFOG_LINEAR);
        STATE(D3DRS_FOGSTART,bits(1));
        STATE(D3DRS_FOGEND,bits(5));
        t.m[0][0]=2; t.m[2][1]=0.25f;
        HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&t));
        STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_COUNT2);
        CHECK(fill_buffer(to,start,sizeof start));
        HR(IDirect3DDevice9_ProcessVertices(dev,2,0,4,to,NULL,0));
        CHECK(read_done(to,0,8,out));
        const float moved[2]={2,1.25f};
        same("processed coordinate",&out[3].u,moved,2,0.001f);
        if (!near_color(out[3].color,rgb(0.64,0.32,0.16,0.4),1) || !near_color(out[3].bright,0xbf000000,1)) { printf("FAIL processed light %08lx %08lx\n",out[3].color,out[3].bright); failures++; }
        // Without the copy only what was worked out is written.
        STATE(D3DRS_LIGHTING,FALSE);
        STATE(D3DRS_FOGENABLE,FALSE);
        STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
        CHECK(fill_buffer(to,start,sizeof start));
        HR(IDirect3DDevice9_ProcessVertices(dev,2,0,4,to,NULL,D3DPV_DONOTCOPYDATA));
        CHECK(read_done(to,0,8,out));
        CHECK(fabsf(out[0].z-1)<0.001f && out[0].color==0x55555555 && !memcmp(&out[0].u,&start[0].u,8));
        // A shader that only moves vertices in the world. Normals come from the source or stay.
        const Lit one_lit={1,2,3,0.25f,0.5f,0.75f,0,0,0};
        struct { float place[3], normal[3], u, v; } still, *now;
        IDirect3DVertexBuffer9 *posed;
        HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof still,D3DUSAGE_DYNAMIC,D3DFVF_XYZ|D3DFVF_NORMAL|D3DFVF_TEX1,D3DPOOL_SYSTEMMEM,&posed,NULL));
        CHECK(fill_buffer(from,&one_lit,sizeof one_lit));
        CHECK(use_vertex(dev,"vs_1_1\ndcl_position v0\ndef c0, 10, 20, 30, 0\nadd oPos, v0, c0\nmov oT0, c0.zxyw\n",NULL));
        for (int i=0;i<2;i++) {
            memset(&still,0x55,sizeof still);
            CHECK(fill_buffer(posed,&still,sizeof still));
            HR(IDirect3DDevice9_ProcessVertices(dev,0,0,1,posed,NULL,i ? D3DPV_DONOTCOPYDATA : 0));
            HR(IDirect3DVertexBuffer9_Lock(posed,0,0,(void **)&now,D3DLOCK_READONLY));
            const float moved_to[3]={11,22,33}, spot[2]={30,10};
            same("place in the world",now->place,moved_to,3,0);
            same("coordinate from a shader",&now->u,spot,2,0);
            CHECK(!memcmp(now->normal,i ? still.normal : &one_lit.nx,12));
            HR(IDirect3DVertexBuffer9_Unlock(posed));
        }
        CHECK(!IDirect3DVertexBuffer9_Release(posed) && fill_buffer(from,in,sizeof in));
        // A vertex shader, into a layout with small types and a value of its own
        static const D3DVERTEXELEMENT9 layout[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITIONT,0},{0,16,D3DDECLTYPE_SHORT2N,0,D3DDECLUSAGE_TEXCOORD,3},
            {0,20,D3DDECLTYPE_FLOAT16_2,0,D3DDECLUSAGE_NORMAL,0},{0,24,D3DDECLTYPE_UBYTE4,0,D3DDECLUSAGE_TANGENT,0},D3DDECL_END()};
        const float rows[2][4]={{0.5f,-0.25f,7,200},{0,0.5f,0.5f,2}};
        struct { float place[4]; SHORT small[2]; WORD halves[2]; BYTE bytes[4]; } *got;
        IDirect3DVertexDeclaration9 *d;
        HR(IDirect3DDevice9_CreateVertexDeclaration(dev,layout,&d));
        CHECK(use_vertex(dev,"vs_3_0\ndcl_position v0\ndcl_position o0\ndcl_texcoord3 o1\ndcl_normal o2\ndcl_tangent o3\nmov r0, c1\nmov r0.x, v0.x\nmov o0, r0\nmov o1, c0\nmov o2, c0\nmov o3, c0.wzzw\n",NULL));
        HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,rows[0],2));
        HR(IDirect3DDevice9_ProcessVertices(dev,2,0,4,plain,d,0));
        HR(IDirect3DVertexBuffer9_Lock(plain,0,0,(void **)&got,D3DLOCK_READONLY));
        const float expected[4]={40,24,0.25f,0.5f};
        same("place from a shader",got[1].place,expected,4,0.001f);
        if (got[1].small[0]!=16384 || got[1].small[1]!=-8192 || got[1].halves[0]!=0x3800 || got[1].halves[1]!=0xb400 || got[1].bytes[0]!=200 || got[1].bytes[1]!=7) {
            printf("FAIL values from a shader %d %d %04x %04x %d %d\n",got[1].small[0],got[1].small[1],got[1].halves[0],got[1].halves[1],got[1].bytes[0],got[1].bytes[1]); failures++; }
        HR(IDirect3DVertexBuffer9_Unlock(plain));
        HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
        CHECK(!IDirect3DVertexDeclaration9_Release(d));
        HR(IDirect3DDevice9_LightEnable(dev,0,FALSE));
        STATE(D3DRS_COLORVERTEX,TRUE);
        STATE(D3DRS_FOGVERTEXMODE,D3DFOG_NONE);
        STATE(D3DRS_FOGSTART,0);
        STATE(D3DRS_FOGEND,bits(1));
    }
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    for (int i=0;i<2;i++) HR(IDirect3DDevice9_SetTransform(dev,i ? D3DTS_WORLD : D3DTS_PROJECTION,&one));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_TEXTURE0,&one));
    CHECK(!IDirect3DVertexBuffer9_Release(from) && !IDirect3DVertexBuffer9_Release(to) && !IDirect3DVertexBuffer9_Release(plain));
    if (project) CHECK(!failures);
    puts("PASS processed vertices");
    return 1;
}
// A quad of 16 by 16 pixels that each matrix moves somewhere else.
#define BLEND_MATRIX(n) D3DTS_WORLDMATRIX(n)
static D3DMATRIX moved_by(float x,float y,float z) { D3DMATRIX m=unit(); m.m[3][0]=x; m.m[3][1]=y; m.m[3][2]=z; return m; }
static int blended(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const D3DMATRIX one=unit(), right=moved_by(0.5f,0,0), down=moved_by(0,-0.5f,0), left=moved_by(-1,0,0), up=moved_by(0,0.5f,0);
    struct { float x, y, z, a; DWORD color; } w1[4];
    struct { float x, y, z, a, b, c; DWORD color; } w3[4];
    struct { float x, y, z, a; BYTE which[4]; DWORD color; } wi[4];
    struct { float x, y, z; DWORD which, color; } w0[4];
    struct { float x, y, z, a, nx, ny, nz; DWORD color; } wn[4];
    struct { float x, y, z, nx, ny, nz, x2, y2, z2, nx2, ny2, nz2; } two[4];
    D3DMATRIX got;
    D3DCAPS9 caps;
    HR(IDirect3DDevice9_GetDeviceCaps(dev,&caps));
    printf("%d blended matrices, last index %d\n",(int)caps.MaxVertexBlendMatrices,(int)caps.MaxVertexBlendMatrixIndex);
    if (project) CHECK(caps.MaxVertexBlendMatrices==4 && caps.VertexProcessingCaps & D3DVTXPCAPS_TWEENING);
    HR(IDirect3DDevice9_SetTransform(dev,BLEND_MATRIX(255),&left));
    HR(IDirect3DDevice9_GetTransform(dev,BLEND_MATRIX(255),&got));
    CHECK(!memcmp(&got,&left,sizeof got));
    for (int i=0;i<4;i++) {
        const float x=i&1 ? 0.25f : -0.25f, y=i&2 ? -0.25f : 0.25f;
        w1[i].x=w3[i].x=wi[i].x=w0[i].x=x; w1[i].y=w3[i].y=wi[i].y=w0[i].y=y; w1[i].z=w3[i].z=wi[i].z=w0[i].z=0.5f;
        w1[i].a=wi[i].a=0.25f; w3[i].a=0.5f; w3[i].b=0.25f; w3[i].c=0.125f;
        w1[i].color=w3[i].color=wi[i].color=w0[i].color=0xff20c040;
        wi[i].which[0]=6; wi[i].which[1]=3; wi[i].which[2]=wi[i].which[3]=0;
        w0[i].which=0x00060000|3<<8; // The first index is the red part
        wn[i].x=x/5; wn[i].y=y/5; wn[i].z=0; wn[i].a=0.5f; wn[i].nx=wn[i].ny=0; wn[i].nz=-1; wn[i].color=0xffffffff;
        two[i].x=x; two[i].y=y; two[i].z=two[i].z2=0.5f; two[i].x2=x+0.5f; two[i].y2=y; two[i].nx=two[i].ny=two[i].nx2=two[i].nz2=0; two[i].nz=-1; two[i].ny2=1;
    }
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&right));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD1,&down));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD2,&left));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD3,&up));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZB1|D3DFVF_DIFFUSE));
    STATE(D3DRS_VERTEXBLEND,D3DVBF_1WEIGHTS);
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,w1,sizeof *w1));
    paint(&want,AREA(28,36,44,52),0xff20c040); // 4 to the right, 12 down
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZB3|D3DFVF_DIFFUSE));
    STATE(D3DRS_VERTEXBLEND,D3DVBF_3WEIGHTS);
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,w3,sizeof *w3));
    paint(&want,AREA(28,26,44,42),0xff20c040); // 8-4 to the right, 4-2 down
    MATCH(dev,target);
    if (caps.MaxVertexBlendMatrixIndex>=6 || project) {
        HR(IDirect3DDevice9_SetTransform(dev,BLEND_MATRIX(6),&left));
        STATE(D3DRS_INDEXEDVERTEXBLENDENABLE,TRUE);
        STATE(D3DRS_VERTEXBLEND,D3DVBF_1WEIGHTS);
        HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZB2|D3DFVF_LASTBETA_UBYTE4|D3DFVF_DIFFUSE));
        CHECK(wipe(dev,BLACK));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wi,sizeof *wi));
        paint(&want,AREA(16,12,32,28),0xff20c040); // 8 to the left, 12 up
        MATCH(dev,target);
        STATE(D3DRS_VERTEXBLEND,D3DVBF_0WEIGHTS);
        HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZB1|D3DFVF_LASTBETA_D3DCOLOR|D3DFVF_DIFFUSE));
        CHECK(wipe(dev,BLACK));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,w0,sizeof *w0));
        paint(&want,AREA(0,24,8,40),0xff20c040); // 32 to the left, half of it outside
        MATCH(dev,target);
        STATE(D3DRS_INDEXEDVERTEXBLENDENABLE,FALSE);
        HR(IDirect3DDevice9_SetTransform(dev,BLEND_MATRIX(6),&one));
    }
    // Normals turn with the same weights: one as it is, one by a quarter turn.
    const D3DMATERIAL9 m={.Diffuse={1,1,1,1}};
    const D3DLIGHT9 sun={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={1,0.5f,0.25f,0},.Direction={0,0,1}};
    const D3DMATRIX back=moved_by(0,0,0.5f);
    D3DMATRIX turn=back;
    turn.m[1][1]=turn.m[2][2]=0; turn.m[1][2]=1; turn.m[2][1]=-1;
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&back));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD1,&turn));
    HR(IDirect3DDevice9_SetMaterial(dev,&m));
    HR(IDirect3DDevice9_SetLight(dev,0,&sun));
    HR(IDirect3DDevice9_LightEnable(dev,0,TRUE));
    STATE(D3DRS_LIGHTING,TRUE);
    STATE(D3DRS_COLORVERTEX,FALSE);
    STATE(D3DRS_VERTEXBLEND,D3DVBF_1WEIGHTS);
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZB1|D3DFVF_NORMAL|D3DFVF_DIFFUSE));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wn,sizeof *wn));
    CHECK(expect(dev,target,"blended normal",32,32,rgb(0.5,0.25,0.125,1),2));
    // Between two shapes, places and normals alike
    static const D3DVERTEXELEMENT9 shapes[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,0},
        {0,24,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,1},{0,36,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_NORMAL,1},D3DDECL_END()};
    IDirect3DVertexDeclaration9 *d;
    HR(IDirect3DDevice9_CreateVertexDeclaration(dev,shapes,&d));
    HR(IDirect3DDevice9_SetVertexDeclaration(dev,d));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&one));
    STATE(D3DRS_VERTEXBLEND,D3DVBF_TWEENING);
    STATE(D3DRS_TWEENFACTOR,bits(0.25f));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,two,sizeof *two));
    if (project) {
        paint(&want,AREA(28,24,44,40),rgb(0.75,0.375,0.1875,1));
        MATCH(dev,target);
    } else CHECK(expect(dev,target,"tweening",42,32,rgb(0.75,0.375,0.1875,1),2));
    STATE(D3DRS_TWEENFACTOR,0);
    STATE(D3DRS_VERTEXBLEND,D3DVBF_DISABLE);
    STATE(D3DRS_CULLMODE,D3DCULL_CCW);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_COLORVERTEX,TRUE);
    HR(IDirect3DDevice9_LightEnable(dev,0,FALSE));
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    CHECK(!IDirect3DVertexDeclaration9_Release(d));
    for (int i=0;i<4;i++) HR(IDirect3DDevice9_SetTransform(dev,BLEND_MATRIX(i),&one));
    if (project) CHECK(!failures);
    puts("PASS blended matrices and shapes");
    return 1;
}
// A texture of one color in the middle and a border around it. The texture has 2 by 2 texels of 16 pixels.
static int borders(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const D3DFORMAT kinds[]={D3DFMT_A8R8G8B8,D3DFMT_L8};
    const DWORD border=0xffa04020;
    Vertex v[4];
    IDirect3DTexture9 *t;
    IDirect3DVolumeTexture9 *deep;
    D3DLOCKED_RECT l;
    D3DLOCKED_BOX b;
    for (int i=0;i<4;i++) v[i]=(Vertex){i&1 ? 64 : 0,i&2 ? 64 : 0,0.5f,1,0xffffffff,i&1 ? 1.5f : -0.5f,i&2 ? 1.5f : -0.5f};
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_BORDER);
    SAMPLER(D3DSAMP_ADDRESSV,D3DTADDRESS_BORDER);
    SAMPLER(D3DSAMP_BORDERCOLOR,border);
#define SQUARE HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v))
    for (int kind=0;kind<2;kind++) {
        // Wine takes only the red part for a gray texture, so that border is gray too.
        const DWORD color=kind ? 0xff808080 : 0xff2080e0, border=kind ? 0xffa0a0a0 : 0xffa04020;
        SAMPLER(D3DSAMP_BORDERCOLOR,border);
        CHECK(texture(dev,2,1,kinds[kind],&t));
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
        for (int i=0;i<4;i++) {
            BYTE *at=(BYTE *)l.pBits+(i>>1)*l.Pitch;
            if (kind) at[i&1]=0x80; else ((DWORD *)at)[i&1]=color;
        }
        HR(IDirect3DTexture9_UnlockRect(t,0));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        for (int shader=0;shader<2;shader++) {
            if (shader) CHECK(use_pixel(dev,"ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0\n",NULL));
            CHECK(wipe(dev,BLACK));
            SQUARE;
            paint(&want,AREA(0,0,64,64),border);
            paint(&want,AREA(16,16,48,48),color);
            MATCH(dev,target);
            // A soft edge mixes both, by one axis here and by both in the corner.
            SAMPLER(D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
            CHECK(wipe(dev,BLACK));
            SQUARE;
            const double in[3]={(color>>16&255)/255.,(color>>8&255)/255.,(color&255)/255.}, out[3]={(border>>16&255)/255.,(border>>8&255)/255.,(border&255)/255.};
            CHECK(expect(dev,target,"soft border",20,32,rgb(in[0]*0.75+out[0]*0.25,in[1]*0.75+out[1]*0.25,in[2]*0.75+out[2]*0.25,1),2));
            CHECK(expect(dev,target,"soft corner",16,16,rgb(in[0]*0.25+out[0]*0.75,in[1]*0.25+out[1]*0.75,in[2]*0.25+out[2]*0.75,1),2));
            SAMPLER(D3DSAMP_MAGFILTER,D3DTEXF_POINT);
            HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
        }
        // Only one axis has a border.
        SAMPLER(D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
        CHECK(wipe(dev,BLACK));
        SQUARE;
        paint(&want,AREA(0,0,64,64),border);
        paint(&want,AREA(16,0,48,64),color);
        MATCH(dev,target);
        SAMPLER(D3DSAMP_ADDRESSV,D3DTADDRESS_BORDER);
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        CHECK(!IDirect3DTexture9_Release(t));
    }
    // Alpha of its own
    CHECK(texture(dev,2,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    SAMPLER(D3DSAMP_BORDERCOLOR,0x4000ff80);
    CHECK(wipe(dev,BLACK));
    SQUARE;
    CHECK(expect(dev,target,"border with alpha",4,4,0x4000ff80,1));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    // In front of and behind a volume
    struct { float x, y, z, w; DWORD color; float u, v, r; } q[4];
    for (int i=0;i<4;i++) { q[i].x=v[i].x; q[i].y=v[i].y; q[i].z=0.5f; q[i].w=1; q[i].color=0; q[i].u=q[i].v=0.5f; q[i].r=v[i].u; }
    HR(IDirect3DDevice9_CreateVolumeTexture(dev,2,2,2,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&deep,NULL));
    HR(IDirect3DVolumeTexture9_LockBox(deep,0,&b,NULL,0));
    for (int z=0;z<2;z++) for (int i=0;i<4;i++) ((DWORD *)((BYTE *)b.pBits+z*b.SlicePitch+(i>>1)*b.RowPitch))[i&1]=0xff102030;
    HR(IDirect3DVolumeTexture9_UnlockBox(deep,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)deep));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE3(0)));
    SAMPLER(D3DSAMP_ADDRESSW,D3DTADDRESS_BORDER);
    SAMPLER(D3DSAMP_BORDERCOLOR,border);
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,q,sizeof *q));
    paint(&want,AREA(0,0,64,64),border);
    paint(&want,AREA(16,0,48,64),0xff102030);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DVolumeTexture9_Release(deep));
    SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);
    SAMPLER(D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP);
    SAMPLER(D3DSAMP_ADDRESSW,D3DTADDRESS_WRAP);
    SAMPLER(D3DSAMP_BORDERCOLOR,0);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    HR(IDirect3DDevice9_SetFVF(dev,LIT));
    if (project) CHECK(!failures);
    puts("PASS border colors");
    return 1;
}
#include "curves.h"
static int vertex_checks(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    return processed(dev,target) && blended(dev,target) && borders(dev,target) && patches(dev,target) && rounded(dev,target) && wrapped(dev,target);
}
