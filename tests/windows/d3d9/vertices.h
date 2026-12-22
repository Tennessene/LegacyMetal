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
static int vertex_checks(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    return processed(dev,target);
}
