// Things that few programs use: old pixel shader instructions, addresses that change while a shader runs, sample
// masks, corners as points and state blocks for one side. Included by probe.c after more.h.
#define WHERE(name,x,y,expected,limit) CHECK(expect(dev,target,name,x,y,expected,limit))
typedef struct { float x, y, z, w; DWORD color; float t[4][4]; } Wide;
#define WIDE (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX4|D3DFVF_TEXCOORDSIZE4(0)|D3DFVF_TEXCOORDSIZE4(1)|D3DFVF_TEXCOORDSIZE4(2)|D3DFVF_TEXCOORDSIZE4(3))
static int fill_one(IDirect3DTexture9 *t,DWORD color) {
    D3DLOCKED_RECT l;
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    *(DWORD *)l.pBits=color;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    return 1;
}
static int old_shaders(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
#define T(a,b,c,d) {a,b,c,d}
    // The first texture has one color, the others are the picture of tiles. Every corner has the same coordinates.
    static const struct { const char *name, *source; DWORD first; float t[4][4]; int x, y; DWORD plain; } all[]={
        {"texbem","ps_1_1\ntex t0\ntexbem t1, t0\nmov r0, t1\n",0xffff00ff,{T(0,0,0,1),T(0.375f,0.375f,0,1)},2,3,0},
        {"texbeml","ps_1_1\ntex t0\ntexbeml t1, t0\nmov r0, t1\n",0xffff00ff,{T(0,0,0,1),T(0.375f,0.375f,0,1)},0,0,1},
        {"texreg2ar","ps_1_1\ntex t0\ntexreg2ar t1, t0\nmov r0, t1\n",0x60a00000,{T(0,0,0,1)},1,2,0},
        {"texreg2gb","ps_1_1\ntex t0\ntexreg2gb t1, t0\nmov r0, t1\n",0xff00a060,{T(0,0,0,1)},2,1,0},
        {"texreg2rgb","ps_1_2\ntex t0\ntexreg2rgb t1, t0\nmov r0, t1\n",0xff60e000,{T(0,0,0,1)},1,3,0},
        {"texm3x2tex","ps_1_1\ntex t0\ntexm3x2pad t1, t0\ntexm3x2tex t2, t0\nmov r0, t2\n",0xffff00ff,{T(0,0,0,1),T(0.25f,9,0.375f,1),T(0.125f,9,0.25f,1)},2,1,0},
        {"texm3x3tex","ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3tex t3, t0\nmov r0, t3\n",0xffff00ff,{T(0,0,0,1),T(0.25f,9,0.375f,1),T(0.5f,9,0.375f,1),T(0,0,0,1)},2,3,0},
        {"texm3x3","ps_1_2\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3 t3, t0\nmov r0, t3\n",0xffff00ff,{T(0,0,0,1),T(0.25f,9,0.25f,1),T(0.5f,9,0.25f,1),T(1,9,0,1)},0,0,0xff80bfff},
        {"texm3x3spec","ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3spec t3, t0, c0\nmov r0, t3\n",0xffff00ff,{T(0,0,0,1),T(0,9,0,1),T(0,9,0,1),T(1,9,0,1)},1,2,0},
        {"texm3x3vspec","ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3vspec t3, t0\nmov r0, t3\n",0xffff00ff,{T(0,0,0,1),T(0,9,0,-0.625f),T(0,9,0,-0.375f),T(1,9,0,1)},2,1,0},
        {"texdp3","ps_1_2\ntex t0\ntexdp3 t1, t0\nmov r0, t1\n",0xffff00ff,{T(0,0,0,1),T(0.25f,9,0.25f,1)},0,0,0x80808080},
        {"texdp3tex","ps_1_2\ntex t0\ntexdp3tex t1, t0\nmov r0, t1\n",0xffff00ff,{T(0,0,0,1),T(0.25f,9,0.375f,1)},2,0,0},
        {"bem","ps_1_4\ntexld r0, t0\ntexcrd r2.rgb, t1\nphase\nbem r1.rg, r2, r0\nmov r0, r1.r\n",0xffff00ff,{T(0,0,0,1),T(0.25f,0,0,1)},0,0,0x80808080},
    };
    const float eye[4]={-0.375f,-0.625f,1,0}, white[4]={1,1,1,1};
    IDirect3DTexture9 *one, *tiles;
    IDirect3DSurface9 *z;
    D3DLOCKED_RECT l;
    Wide v[4];
    CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&one) && texture(dev,4,1,D3DFMT_A8R8G8B8,&tiles));
    HR(IDirect3DTexture9_LockRect(tiles,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tile(x,y);
    HR(IDirect3DTexture9_UnlockRect(tiles,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)one));
    for (int i=1;i<4;i++) HR(IDirect3DDevice9_SetTexture(dev,i,(IDirect3DBaseTexture9 *)tiles));
    HR(IDirect3DDevice9_SetFVF(dev,WIDE));
    STAGE(1,D3DTSS_BUMPENVMAT00,bits(0.25f));
    STAGE(1,D3DTSS_BUMPENVMAT01,bits(0.5f));
    STAGE(1,D3DTSS_BUMPENVLSCALE,bits(0.5f));
    for (size_t i=0;i<sizeof all/sizeof *all;i++) {
        // A half as bright tile
        const DWORD t=tile(2,3), dim=t>>1&0x7f7f7f7f; // With its alpha
        const DWORD expected=!strcmp(all[i].name,"texbeml") ? dim : all[i].plain ? all[i].plain : tile(all[i].x,all[i].y);
        CHECK(fill_one(one,all[i].first) && use_pixel(dev,all[i].source,NULL) && wipe(dev,BLACK));
        HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,eye,1));
        for (int n=0;n<4;n++) {
            v[n]=(Wide){n&1 ? 64 : 0,n&2 ? 64 : 0,0.5f,1,0,{{0}}};
            memcpy(v[n].t,all[i].t,sizeof v[n].t);
        }
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        WHERE(all[i].name,20,20,expected,2);
    }
    STAGE(1,D3DTSS_BUMPENVMAT00,0);
    STAGE(1,D3DTSS_BUMPENVMAT01,0);
    STAGE(1,D3DTSS_BUMPENVLSCALE,0);
    // Depth from a shader, in front of and behind what is there
    static const char *const depths[]={"ps_1_4\ntexcrd r5.rgb, t0\nphase\ntexdepth r5\nmov r0, c0\n","ps_1_3\ntex t0\ntexm3x2pad t1, t0\ntexm3x2depth t2, t0\nmov r0, c0\n"};
    CHECK(fill_one(one,0xffff0000));
    HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,D3DFMT_D24X8,D3DMULTISAMPLE_NONE,0,FALSE,&z,NULL));
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,z));
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,white,1));
    for (int i=0;i<4;i++) {
        const float near_=i&1 ? 0.6f : 0.4f;
        CHECK(use_pixel(dev,depths[i/2],NULL) && wipe(dev,BLACK));
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_ZBUFFER,0,0.5f,0));
        for (int n=0;n<4;n++) {
            v[n]=(Wide){n&1 ? 64 : 0,n&2 ? 64 : 0,i&1 ? 0.1f : 0.9f,1,0,{{near_,1,0,1},{near_*2,0,0,1},{2,0,0,1}}};
        }
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        WHERE(i/2 ? "texm3x2depth" : "texdepth",20,20,i&1 ? BLACK : 0xffffffff,0);
    }
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    for (int i=0;i<4;i++) HR(IDirect3DDevice9_SetTexture(dev,i,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(!IDirect3DTexture9_Release(one) && !IDirect3DTexture9_Release(tiles) && !IDirect3DSurface9_Release(z));
    if (project) CHECK(!failures);
    puts("PASS old pixel shader instructions");
    return 1;
}
// Assemblers do not write these addresses, so they are put into the finished code. The register of the marked operand
// gets the address flag and the token of the loop counter after it.
static int with_address(IDirect3DDevice9 *dev,const char *source,DWORD kind,int index,int write,int vertex) {
    ID3DBlob *code=bytecode(source,NULL);
    DWORD out[256], n=0, *in;
    int done=0;
    CHECK(code);
    in=ID3D10Blob_GetBufferPointer(code);
    out[n++]=*in++;
    while (*in!=0xffff) {
        const DWORD head=*in, count=head>>24&15, at=n;
        if ((head&0xffff)==0xfffe) { in+=(head>>16&0x7fff)+1; continue; }
        out[n++]=*in++;
        for (DWORD i=0;i<count;i++) {
            const DWORD t=*in++, type=(t>>28&7)|(t>>11&3)<<3;
            out[n++]=t;
            const int skip=(head&0xffff)==0x1f || (head&0xffff)==0x51 || (head&0xffff)==0x30; // Declarations and definitions
            if (!skip && !done && type==kind && (int)(t&0x7ff)==index && (write ? !i : i)) {
                out[n-1]|=1<<13;
                out[n++]=0xf0e40800; // aL
                out[at]+=1<<24;
                done=1;
            }
        }
    }
    out[n++]=0xffff;
    ID3D10Blob_Release(code);
    CHECK(done);
    if (vertex) {
        IDirect3DVertexShader9 *s;
        HR(IDirect3DDevice9_CreateVertexShader(dev,out,&s));
        HR(IDirect3DDevice9_SetVertexShader(dev,s));
        IDirect3DVertexShader9_Release(s);
    } else {
        IDirect3DPixelShader9 *s;
        HR(IDirect3DDevice9_CreatePixelShader(dev,out,&s));
        HR(IDirect3DDevice9_SetPixelShader(dev,s));
        IDirect3DPixelShader9_Release(s);
    }
    return 1;
}
static int moving_registers(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    struct { float x, y, z; float t[3][4]; } v[4];
    const int counts[4]={3,0,1,0};
    for (int i=0;i<4;i++) {
        v[i].x=i&1 ? 1 : -1; v[i].y=i&2 ? -1 : 1; v[i].z=0.5f;
        const float t[3][4]={{0.5f,0,0,0.25f},{0,0.25f,0,0.25f},{0,0,0.75f,0.5f}};
        memcpy(v[i].t,t,sizeof t);
    }
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_TEX3|D3DFVF_TEXCOORDSIZE4(0)|D3DFVF_TEXCOORDSIZE4(1)|D3DFVF_TEXCOORDSIZE4(2)));
    HR(IDirect3DDevice9_SetVertexShaderConstantI(dev,0,counts,1));
    HR(IDirect3DDevice9_SetPixelShaderConstantI(dev,0,counts,1));
#define INPUTS "vs_3_0\ndef c0, 0, 0, 0, 0\ndcl_position v0\ndcl_texcoord v1\ndcl_texcoord1 v2\ndcl_texcoord2 v3\ndcl_position o0\n"
    // The sum of three inputs
    CHECK(with_address(dev,INPUTS "dcl_color o1\nmov r0, c0\nloop aL, i0\nadd r0, r0, v1\nendloop\nmov o0, v0\nmov o1, r0\n",1,1,0,1));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_color v0\nmov oC0, v0\n",NULL) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    WHERE("inputs by address",20,20,0xff8040bf,2);
    // Three outputs in a loop
    CHECK(with_address(dev,INPUTS "dcl_texcoord o1\ndcl_texcoord1 o2\ndcl_texcoord2 o3\ndef c1, 0.25, 0, 0, 0\nmov r0, c0\nloop aL, i0\nadd r0, r0, c1.x\nmov o1, r0\nendloop\nmov o0, v0\n",6,1,1,1));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_texcoord v0\ndcl_texcoord1 v1\ndcl_texcoord2 v2\nmov r0.x, v0.x\nmov r0.y, v1.x\nmov r0.zw, v2.x\nmov oC0, r0\n",NULL) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    WHERE("outputs by address",20,20,0xbf4080bf,2);
    // The sum of three inputs of a pixel shader
    CHECK(use_vertex(dev,INPUTS "dcl_texcoord o1\ndcl_texcoord1 o2\ndcl_texcoord2 o3\nmov o0, v0\nmov o1, v1\nmov o2, v2\nmov o3, v3\n",NULL));
    CHECK(with_address(dev,"ps_3_0\ndef c0, 0, 0, 0, 0\ndcl_texcoord v0\ndcl_texcoord1 v1\ndcl_texcoord2 v2\nmov r0, c0\nloop aL, i0\nadd r0, r0, v0\nendloop\nmov oC0, r0\n",1,0,0,0) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    WHERE("pixel inputs by address",20,20,0xff8040bf,2);
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    if (project) CHECK(!failures);
    puts("PASS registers that are chosen while a shader runs");
    return 1;
}
static int masks_and_points(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DSurface9 *four;
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_4_SAMPLES,0,FALSE,&four,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,four));
    for (int shader=0;shader<2;shader++) {
        if (shader) CHECK(use_pixel(dev,"ps_2_0\ndcl v0\nmov oC0, v0\n",NULL));
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,BLACK,1,0));
        STATE(D3DRS_MULTISAMPLEMASK,5);
        CHECK(put(dev,AREA(0,0,64,32),0xffffffff,1,1));
        STATE(D3DRS_MULTISAMPLEMASK,2);
        CHECK(put(dev,AREA(0,32,64,64),0xffffffff,1,1));
        STATE(D3DRS_MULTISAMPLEMASK,~0u);
        HR(IDirect3DDevice9_StretchRect(dev,four,NULL,target,NULL,D3DTEXF_NONE));
        WHERE("two of four samples",20,10,0xff808080,1);
        WHERE("one of four samples",20,50,0xff404040,1);
    }
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    CHECK(!IDirect3DSurface9_Release(four));
    // The corners of two triangles
    STATE(D3DRS_FILLMODE,D3DFILL_POINT);
    CHECK(wipe(dev,BLACK) && put(dev,AREA(10,12,40,30),0xff20ff60,1,1));
    for (int i=0;i<4;i++) want.pixels[(i&2 ? 30 : 12)*SIDE+(i&1 ? 40 : 10)]=0xff20ff60;
    MATCH(dev,target);
    STATE(D3DRS_FILLMODE,D3DFILL_SOLID);
    if (project) {
        // The first stage asks for a product with the next texture.
        IDirect3DTexture9 *t;
        CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&t) && fill_one(t,0x80ff8040));
        HR(IDirect3DDevice9_SetTexture(dev,1,(IDirect3DBaseTexture9 *)t));
        STAGE(0,D3DTSS_COLOROP,D3DTOP_PREMODULATE);
        STAGE(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
        STAGE(1,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
        STAGE(1,D3DTSS_COLORARG1,D3DTA_TEXTURE);
        STAGE(1,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
        STAGE(1,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
        CHECK(wipe(dev,BLACK) && put(dev,AREA(0,0,64,64),0xff8080ff,1,1));
        WHERE("premodulation",20,20,0x80804040,1);
        STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
        STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
        STAGE(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
        HR(IDirect3DDevice9_SetTexture(dev,1,NULL));
        CHECK(!IDirect3DTexture9_Release(t));
        CHECK(!failures);
    }
    puts("PASS sample masks, corners as points and premodulation");
    return 1;
}
static int one_sided_blocks(IDirect3DDevice9 *dev) {
    const struct { D3DRENDERSTATETYPE state; DWORD a, b; int pixel, vertex; } states[]={{D3DRS_ALPHAREF,7,9,1,0},{D3DRS_ZFUNC,2,3,1,0},{D3DRS_STENCILREF,4,5,1,0},
        {D3DRS_BLENDFACTOR,6,8,1,0},{D3DRS_CULLMODE,1,2,0,1},{D3DRS_AMBIENT,3,4,0,1},{D3DRS_POINTSIZE_MIN,0x3f800000,0x40000000,0,1},{D3DRS_FOGCOLOR,1,2,0,1},
        {D3DRS_FOGSTART,0,0x3f000000,1,1},{D3DRS_SHADEMODE,1,2,1,1}};
    const int n=sizeof states/sizeof *states;
    const float one[4]={1,2,3,4}, two[4]={5,6,7,8};
    for (int kind=0;kind<2;kind++) {
        IDirect3DStateBlock9 *b;
        DWORD before[16], got;
        float c[4];
        for (int i=0;i<n;i++) { HR(IDirect3DDevice9_GetRenderState(dev,states[i].state,before+i)); STATE(states[i].state,states[i].a); }
        HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,3,one,1));
        HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,3,one,1));
        SAMPLER(D3DSAMP_MAXANISOTROPY,3);
        STAGE(2,D3DTSS_COLORARG1,D3DTA_TFACTOR);
        HR(IDirect3DDevice9_CreateStateBlock(dev,kind ? D3DSBT_VERTEXSTATE : D3DSBT_PIXELSTATE,&b));
        for (int i=0;i<n;i++) STATE(states[i].state,states[i].b);
        HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,3,two,1));
        HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,3,two,1));
        SAMPLER(D3DSAMP_MAXANISOTROPY,1);
        STAGE(2,D3DTSS_COLORARG1,D3DTA_TEXTURE);
        HR(IDirect3DStateBlock9_Apply(b));
        for (int i=0;i<n;i++) {
            HR(IDirect3DDevice9_GetRenderState(dev,states[i].state,&got));
            const DWORD expected=(kind ? states[i].vertex : states[i].pixel) ? states[i].a : states[i].b;
            if (got!=expected) { printf("%s state %d in a block of kind %d is %lx\n",project ? "FAIL" : "differs",states[i].state,kind,got); failures++; }
            STATE(states[i].state,before[i]);
        }
        HR(IDirect3DDevice9_GetPixelShaderConstantF(dev,3,c,1));
        CHECK(!memcmp(c,kind ? two : one,16));
        HR(IDirect3DDevice9_GetVertexShaderConstantF(dev,3,c,1));
        CHECK(!memcmp(c,kind ? one : two,16));
        HR(IDirect3DDevice9_GetSamplerState(dev,0,D3DSAMP_MAXANISOTROPY,&got));
        CHECK(got==(kind ? 1 : 3));
        HR(IDirect3DDevice9_GetTextureStageState(dev,2,D3DTSS_COLORARG1,&got));
        CHECK(got==(kind ? D3DTA_TEXTURE : D3DTA_TFACTOR));
        SAMPLER(D3DSAMP_MAXANISOTROPY,1);
        STAGE(2,D3DTSS_COLORARG1,D3DTA_TEXTURE);
        CHECK(!IDirect3DStateBlock9_Release(b));
    }
    if (project) CHECK(!failures);
    puts("PASS state blocks for one side");
    return 1;
}
// A device that processes vertices in software has far more constants. Assemblers do not know its shaders, so the
// numbers of the registers and the version are changed in the finished code.
static ID3DBlob *processor_code(const char *source) {
    static const WORD far_ones[][2]={{100,300},{101,8191},{102,1200},{103,1191}};
    ID3DBlob *code=bytecode(source,NULL);
    if (!code) return NULL;
    DWORD *t=ID3D10Blob_GetBufferPointer(code);
    *t++|=0xff;
    while (*t!=0xffff) {
        const DWORD count=(*t&0xffff)==0xfffe ? *t>>16&0x7fff : *t>>24&15, skip=(*t&0xffff)==0xfffe || (*t&0xffff)==0x1f;
        t++;
        for (DWORD i=0;i<count;i++,t++) {
            const DWORD type=(*t>>28&7)|(*t>>11&3)<<3;
            if (skip || !(*t>>31)) continue;
            for (int n=0;n<4 && type==2;n++) if ((*t&0x7ff)==far_ones[n][0]) {
                const DWORD to=far_ones[n][1], bank=to>=2048 ? 10+to/2048 : 2;
                *t=(*t&~0x70001fff&~0x800u)|(to&0x7ff)|(bank&7)<<28|(bank>>3)<<11|(*t&0x2000);
                break;
            }
            if (type==7 && (*t&0x7ff)==1) *t+=999;
            if (type==14 && (*t&0x7ff)==2) *t+=1998;
        }
    }
    return code;
}
static int processor_shaders(IDirect3DDevice9 *dev,IDirect3DDevice9 *hardware) {
    const float far_[2][4]={{0.25f,0.5f,0.75f,1},{0.5f,0,0.25f,0}}, step[4]={7000,0,0,0};
    const int counts[4]={2,0,1,0};
    const BOOL on=TRUE;
    float got[4];
    IDirect3DSurface9 *target, *back;
    struct { float x, y, z; } v[4];
    ID3DBlob *code;
    IDirect3DVertexShader9 *no=NULL;
    if (!project) return 1; // Wine keeps to 256 constants
    for (int i=0;i<4;i++) { v[i].x=i&1 ? 1 : -1; v[i].y=i&2 ? -1 : 1; v[i].z=0.5f; }
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    REFUSED(IDirect3DDevice9_SetVertexShaderConstantF(hardware,300,far_[0],1));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,300,far_[0],1));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,8191,far_[1],1));
    HR(IDirect3DDevice9_GetVertexShaderConstantF(dev,8191,got,1));
    CHECK(!memcmp(got,far_[1],16));
    REFUSED(IDirect3DDevice9_SetVertexShaderConstantF(dev,8191,far_[0],2));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,step,1));
    HR(IDirect3DDevice9_SetVertexShaderConstantI(dev,1000,counts,1));
    HR(IDirect3DDevice9_SetVertexShaderConstantB(dev,2000,&on,1));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ));
    STATE(D3DRS_LIGHTING,FALSE);
    static const struct { const char *name, *source; DWORD expected; } all[]={
        {"far constants","vs_2_0\ndcl_position v0\nmov oPos, v0\nmov r0, c100\nadd oD0, r0, c101\n",0xffbf80ff},
        {"far constant by address","vs_2_0\ndcl_position v0\nmova a0.x, c0.x\nmov oPos, v0\nmov oD0, c[a0.x+103]\n",0x00800040},
        {"far count and flag","vs_2_0\ndcl_position v0\nmov r0, c102\nrep i1\nadd r0, r0, c101\nendrep\nif b2\nadd r0, r0, c101\nendif\nmov oPos, v0\nmov oD0, r0\n",0x00ff00bf},
    };
    HR(IDirect3DDevice9_BeginScene(dev));
    for (int i=0;i<3;i++) {
        IDirect3DVertexShader9 *s;
        CHECK((code=processor_code(all[i].source)));
        HR(IDirect3DDevice9_CreateVertexShader(dev,ID3D10Blob_GetBufferPointer(code),&s));
        if (!i) REFUSED(IDirect3DDevice9_CreateVertexShader(hardware,ID3D10Blob_GetBufferPointer(code),&no));
        ID3D10Blob_Release(code);
        HR(IDirect3DDevice9_SetVertexShader(dev,s));
        IDirect3DVertexShader9_Release(s);
        CHECK(wipe(dev,BLACK));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        WHERE(all[i].name,20,20,all[i].expected,2);
    }
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target));
    IDirect3DSurface9_Release(back);
    if (project) CHECK(!failures);
    puts("PASS shaders for the processor");
    return 1;
}
