// Shaders, assembled by the runner's own d3dcompiler. Included by probe.c after draw.h.
typedef HRESULT (WINAPI *Assemble)(const void *,SIZE_T,const char *,const void *,void *,UINT,ID3DBlob **,ID3DBlob **);
typedef HRESULT (WINAPI *Compile)(const void *,SIZE_T,const char *,const void *,void *,const char *,const char *,UINT,UINT,ID3DBlob **,ID3DBlob **);
static Assemble assemble;
static Compile compile;

static ID3DBlob *bytecode(const char *source,const char *profile) {
    ID3DBlob *code=NULL, *errors=NULL;
    HRESULT hr=profile ? compile(source,strlen(source),NULL,NULL,NULL,"main",profile,0,0,&code,&errors)
                       : assemble(source,strlen(source),NULL,NULL,NULL,0,&code,&errors);
    if (FAILED(hr) || !code) {
        printf("FAIL shader tools %08lx %s\n%s\n",(DWORD)hr,errors ? (char *)ID3D10Blob_GetBufferPointer(errors) : "",source);
        code=NULL;
    }
    if (errors) ID3D10Blob_Release(errors);
    return code;
}
static int use_pixel(IDirect3DDevice9 *dev,const char *source,const char *profile) {
    IDirect3DPixelShader9 *made;
    ID3DBlob *code=bytecode(source,profile);
    CHECK(code);
    HR(IDirect3DDevice9_CreatePixelShader(dev,ID3D10Blob_GetBufferPointer(code),&made));
    ID3D10Blob_Release(code);
    HR(IDirect3DDevice9_SetPixelShader(dev,made));
    CHECK(!IDirect3DPixelShader9_Release(made)); // Stays in use
    return 1;
}
static int use_vertex(IDirect3DDevice9 *dev,const char *source,const char *profile) {
    IDirect3DVertexShader9 *made;
    ID3DBlob *code=bytecode(source,profile);
    CHECK(code);
    HR(IDirect3DDevice9_CreateVertexShader(dev,ID3D10Blob_GetBufferPointer(code),&made));
    ID3D10Blob_Release(code);
    HR(IDirect3DDevice9_SetVertexShader(dev,made));
    CHECK(!IDirect3DVertexShader9_Release(made));
    return 1;
}
#define MARK 1 // The texel that belongs to the pixel

// The checked pixel is 20,20 of a quad from 10,10 to 26,26 over a texture of 16 by 16.
static const struct { const char *name, *source; DWORD expected; } pixels[]={
    {"mov","ps_2_0\nmov oC0, c0\n",0xff8040bf},
    {"mad","ps_2_0\nmad r0, c0, c1, c2\nmov oC0, r0\n",0xff009933},
    {"sub","ps_2_0\nsub r0, c0, c2\nmov oC0, r0\n",0xbfff00ff},
    {"lrp","ps_2_0\nmov r1, c1\nlrp r0, r1, c0, c2\nmov oC0, r0\n",0xd9006659},
    {"cmp","ps_2_0\ncmp r0, c2, c0, c1\nmov oC0, r0\n",0xff334099},
    {"dp3","ps_2_0\ndp3 r0, c0, c1\nmov oC0, r0\n",0xa6a6a6a6},
    {"dp4","ps_2_0\ndp4 r0, c0, c2\nmov oC0, r0\n",0x00000000},
    {"dp2add","ps_2_0\ndp2add r0, c0, c1, c2.y\nmov oC0, r0\n",0xb3b3b3b3},
    {"scalars","ps_2_0\nrcp r0.x, c3.x\nrsq r0.y, c3.y\nexp r0.z, c2.x\nlog r0.w, c3.y\nmov oC0, r0\n",0xff55b4b4},
    {"pow","ps_2_0\npow r0, c0.x, c3.y\nmov oC0, r0\n",0x40404040},
    {"frc","ps_2_0\nmul r0, c3, c0\nfrc r0, r0\nmov oC0, r0\n",0x808080bf},
    {"nrm","ps_2_0\nnrm r0.xyz, c3\nmov r0.w, c0.w\nmov oC0, r0\n",0xffcc8844},
    {"crs","ps_2_0\ncrs r0.xyz, c1, c3\nmul r0.xyz, -r0, c0.y\nmov r0.w, c0.w\nmov oC0, r0\n",0xff330033},
    {"min max","ps_2_0\nmin r0, c0, c1\nmax r0, r0, c2\nmov oC0, r0\n",0xcc338099},
    {"abs","ps_2_0\nabs r0, c2\nmov oC0, r0\n",0x40808040},
    {"mask and saturate","ps_2_0\nmov r0, c0\nmov_sat r0.yz, c3\nmov oC0, r0\n",0xff80ffff},
    {"def","ps_2_0\ndef c0, 0.2, 0.4, 0.6, 0.8\nmov oC0, c0\n",0xcc336699},
    {"diffuse","ps_2_0\ndcl v0\nmov oC0, v0\n",0x40804060},
    {"texld","ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0\n",MARK},
    {"texldp","ps_2_0\ndcl t0.xy\ndcl_2d s0\nadd r1, t0, t0\nmov r1.w, c3.y\ntexldp r0, r1, s0\nmov oC0, r0\n",MARK},
    {"texkill","ps_2_0\nmov r0, c2\ntexkill r0\nmov oC0, c0\n",0xff000000},
    {"no texture","ps_2_0\ndcl t0.xy\ndcl_2d s5\ntexld r0, t0, s5\nmov oC0, r0\n",0xff000000},
    {"swizzle","ps_3_0\nmov oC0, c1.wzyx\n",0x33cc9966},
    {"sincos","ps_3_0\nsincos r0.xy, c0.x\nmov r0.zw, c0\nmov oC0, r0\n",0xffe07abf},
    {"rep","ps_3_0\ndef c4, 0.1, 0.2, 0.05, 0.3\nmov r0, c2.x\nadd r0, r0, c0.x\nrep i0\nadd r0, r0, c4\nendrep\nmov oC0, r0\n",0xe64d9926},
    {"break","ps_3_0\ndef c4, 0.1, 0.2, 0.05, 0.3\ndef c5, 0, 0.15, 0, 0\nmov r0, c5.x\nrep i0\nadd r0, r0, c4\nbreak_gt r0.x, c5.y\nendrep\nmov oC0, r0\n",0x9933661a},
    {"if flag","ps_3_0\nif b1\nmov r0, c0\nelse\nmov r0, c1\nendif\nmov oC0, r0\n",0xcc336699},
    {"if compare","ps_3_0\nmov r0, c1\nif_gt c3.x, c3.y\nmov r0, c0\nendif\nmov oC0, r0\n",0xff8040bf},
    {"predicate","ps_3_0\nsetp_gt p0, c0, c1\nmov r0, c1\n(p0) mov r0, c0\nmov oC0, r0\n",0xff8066bf},
    {"call","ps_3_0\nmov r0, c1\ncall l0\nmov oC0, r0\nret\nlabel l0\nmov r0, c0\nret\n",0xff8040bf},
    // Wine's assembler does not know these two registers, but its compiler does.
    {"position","float4 k : register(c0);\nfloat4 main(float2 p : VPOS) : COLOR { return float4(p/64,k.zw); }",0xff5050bf},
    {"face","float4 k : register(c0), l : register(c1);\nfloat4 main(float f : VFACE) : COLOR { return f>=0 ? k : l; }",0xff8040bf},
    {"gradient","ps_3_0\ndef c5, 4, 0, 0, 0\ndcl_texcoord v0.xy\ndsx r0.xy, v0\nmul r0.xy, r0, c5.x\nmov r0.zw, c0\nmov oC0, r0\n",0xff4000bf},
    {"texldl","ps_3_0\ndcl_texcoord v0.xy\ndcl_2d s0\nmov r1, c2.x\nadd r1, r1, c0.x\nmov r1.xy, v0\ntexldl r0, r1, s0\nmov oC0, r0\n",MARK},
    {"texldd","ps_3_0\ndcl_texcoord v0.xy\ndcl_2d s0\ndsx r1, v0.xyxy\ndsy r2, v0.xyxy\ntexldd r0, v0, s0, r1, r2\nmov oC0, r0\n",MARK},
    {"1.1 constant","ps_1_1\nmov r0, c3\n",0x80ffffff}, // Kept between -1 and 1
    {"1.1 half","ps_1_1\nadd_d2 r0, c0, c1\n",0xe65953ac},
    {"1.1 complement","ps_1_1\nmov r0, 1-v0\n",0xbf7fbf9f},
    {"1.1 bias","ps_1_1\nmov r0, v0_bx2\n",0x00000000},
    {"1.1 tex","ps_1_1\ntex t0\nmov r0, t0\n",MARK},
    {"1.1 texcoord","ps_1_1\ntexcoord t0\nmov r0, t0\n",0xff9f9f00},
    {"1.1 cnd","ps_1_1\nmov r0, c0\ncnd r0, r0.a, c1, c0\n",0xcc336699},
    {"1.4 texld","ps_1_4\ntexld r0, t0\nphase\nmov r0, r0\n",MARK},
    {"matrices","ps_2_0\ndef c4, 0.5, 0, 0, 0.1\ndef c5, 0, 0.5, 0, 0.2\ndef c6, 0, 0, 0.5, 0.3\ndef c7, 0.2, 0.2, 0.2, 0.4\nmov r1, c0\nm4x3 r0.xyz, r1, c4\nm3x2 r2.xy, r1, c4\n"
        "mov r0.w, r2.x\nmov oC0, r0\n",0x405953ac},
    {"m3x4","ps_2_0\ndef c4, 0.5, 0, 0, 0.1\ndef c5, 0, 0.5, 0, 0.2\ndef c6, 0, 0, 0.5, 0.3\ndef c7, 0.2, 0.2, 0.2, 0.4\nmov r1, c0\nm3x4 r0, r1, c4\nmov oC0, r0\n",0x4d402060},
    {"m3x3","ps_2_0\ndef c4, 0.5, 0, 0, 0.1\ndef c5, 0, 0.5, 0, 0.2\ndef c6, 0, 0, 0.5, 0.3\nmov r1, c0\nm3x3 r0.xyz, r1, c4\nmov r0.w, c0.w\nmov oC0, r0\n",0xff402060},
    {"defi","ps_3_0\ndef c4, 0.1, 0.2, 0.05, 0.25\ndef c5, 0, 0, 0, 0\ndefi i5, 4, 0, 0, 0\nmov r0, c5\nrep i5\nadd r0, r0, c4\nendrep\nmov oC0, r0\n",0xff66cc33},
    {"defb","ps_3_0\ndefb b5, false\nif b5\nmov r0, c1\nelse\nmov r0, c0\nendif\nif !b5\nmov r0.x, c1\nendif\nnop\nmov oC0, r0\n",0xff3340bf},
    {"breakp","ps_3_0\ndef c4, 0.1, 0.2, 0.05, 0.25\ndef c5, 0, 0, 0, 0\nmov r0, c5\nsetp_gt p0, c3, c0\nrep i0\nadd r0, r0, c4\nbreakp p0.x\nendrep\nmov oC0, r0\n",0x401a330d},
    {"not predicate","ps_3_0\nsetp_gt p0, c0, c1\nmov r0, c1\n(!p0) mov r0, c0\nmov oC0, r0\n",0xcc334099},
    {"texldb","ps_2_0\ndcl t0.xy\ndcl_2d s0\nmov r1, c2.x\nadd r1, r1, c0.x\nmov r1.xy, t0\ntexldb r0, r1, s0\nmov oC0, r0\n",MARK},
    {"abs of a source","ps_3_0\nadd r0, c0, -c2_abs\nmov oC0, r0\n",0xbf000080},
    {"every comparison","ps_3_0\ndef c4, 0.125, 0, 1, 0\nmov r0, c4.y\nif_gt c3.x, c3.y\nadd r0.x, r0, c4.x\nendif\nif_lt c3.y, c3.x\nadd r0.x, r0, c4.x\nendif\nif_ge c3.y, c3.y\nadd r0.y, r0, c4.x\nendif\n"
        "if_le c3.y, c3.y\nadd r0.y, r0, c4.x\nendif\nif_eq c3.y, c3.y\nadd r0.z, r0, c4.x\nendif\nif_ne c3.y, c3.x\nadd r0.z, r0, c4.x\nendif\n"
        "if_gt c3.y, c3.y\nmov r0.w, c4.z\nendif\nif_ne c3.y, c3.y\nmov r0.w, c4.z\nendif\nmov oC0, r0\n",0x00404040},
    {"1.1 x4","ps_1_1\nmul_x4 r0, c0, c0\n",0xffff40ff},
    {"1.4 x8","ps_1_4\nmul_x8 r0, c0, c1\n",0xffccccff},
    {"1.4 d8","ps_1_4\nmov_d8 r0, c0\n",0x20100818},
    {"1.4 d4","ps_1_4\nmov_d4 r0, c0\n",0x40201030},
    {"1.1 less","ps_1_1\nmov r0, v0_bias\n",0x00000000},
    {"1.4 divided","ps_1_4\ntexcrd r0.rg, t0_dw.xyw\nmov r0.b, c0\n+mov r0.a, c0\n",0xff9f9fbf},
    {"1.4 texcrd","ps_1_4\ntexcrd r0.rgb, t0\nmov r0.a, c0\n",0xff9f9f00},
};

static int pixel_shaders(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const float rows[4][4]={{0.5f,0.25f,0.75f,1},{0.2f,0.4f,0.6f,0.8f},{-0.5f,0.5f,-0.25f,0.25f},{3,2,1,0.5f}};
    const int counts[4]={3,0,1,0};
    const BOOL flags[2]={TRUE,FALSE};
    float back[4];
    IDirect3DPixelShader9 *got;
    DWORD color;
    int failed=0;
    HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,rows[0],4));
    HR(IDirect3DDevice9_GetPixelShaderConstantF(dev,2,back,1));
    CHECK(!memcmp(back,rows[2],sizeof back));
    REFUSED(IDirect3DDevice9_SetPixelShaderConstantF(dev,223,rows[0],2));
    HR(IDirect3DDevice9_SetPixelShaderConstantI(dev,0,counts,1));
    HR(IDirect3DDevice9_SetPixelShaderConstantB(dev,0,flags,2));
    for (size_t i=0;i<sizeof pixels/sizeof *pixels;i++) {
        if (!use_pixel(dev,pixels[i].source,strncmp(pixels[i].source,"float4",6) ? NULL : "ps_3_0")) { failed++; continue; }
        CHECK(wipe(dev,0xff000000) && put(dev,AREA(10,10,26,26),0x40804060,1,1) && sample(dev,target,&color));
        const DWORD expected=pixels[i].expected==MARK ? mark(10,10) : pixels[i].expected;
        if (!near_color(color,expected,3)) { printf("%s pixel shader %s is %08lx not %08lx\n",project ? "FAIL" : "differs",pixels[i].name,color,expected); failed++; }
    }
    CHECK(!failed || !project);
    HR(IDirect3DDevice9_GetPixelShader(dev,&got));
    CHECK(got && IDirect3DPixelShader9_Release(got)==0);
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    printf("PASS %d pixel shaders\n",(int)(sizeof pixels/sizeof *pixels));
    return 1;
}

#define PLACE "m4x4 oPos, v0, c0\n"
#define START(v) v "\ndcl_position v0\ndcl_color v1\ndcl_texcoord v2\n"
static const struct { const char *name, *source; DWORD expected; } vertices[]={
    {"2.0 input",START("vs_2_0") PLACE "mov oD0, v1\n",0x40804060},
    {"2.0 constant",START("vs_2_0") PLACE "mov oD0, c4\n",0xff8040bf},
    {"1.1 address",START("vs_1_1") PLACE "mov a0.x, c5.x\nmov oD0, c[a0.x+6]\n",0xffff0000}, // 1.6 down to 1
    {"2.0 address",START("vs_2_0") PLACE "mova a0.x, c5.x\nmov oD0, c[a0.x+6]\n",0xff00ff00}, // 1.6 rounds to 2
    {"address to def",START("vs_2_0") "def c8, 0, 0, 1, 1\n" PLACE "mova a0.x, c5.x\nmov oD0, c[a0.x+6]\n",0xff0000ff},
    {"loop",START("vs_2_0") PLACE "mov r0, c9\nloop aL, i0\nadd r0, r0, c[aL+6]\nendloop\nmov oD0, r0\n",0xffffff33},
    {"call flag",START("vs_2_0") PLACE "mov r0, c4\ncallnz l1, b2\nmov oD0, r0\nret\nlabel l1\nmov r0, c7\nret\n",0xffff0000},
    {"lit",START("vs_1_1") PLACE "lit oD0, c10\n",0xffff8040},
    {"dst",START("vs_1_1") PLACE "dst oD0, c4, c10\n",0xffff20bf},
    {"sge slt",START("vs_1_1") PLACE "sge r0, c4, c10\nslt r1, c4, c10\nmov r0.zw, r1\nmov oD0, r0\n",0xffff0000},
    {"expp",START("vs_1_1") PLACE "expp oD0, c11.x\n",0xff8080b4},
    {"sgn",START("vs_2_0") "def c20, -3, 0, 2, 1\ndef c21, 0.5, 0.5, 0.5, 0.5\n" PLACE "mov r3, c20\nsgn r0, r3, r1, r2\nmad oD0, r0, c21, c21\n",0xff0080ff},
    {"logp",START("vs_1_1") PLACE "logp r0, c4.x\nmul oD0, r0, -c4.y\n",0x40404040},
    {"m4x3",START("vs_1_1") "def c20, 0.5, 0, 0, 0.1\ndef c21, 0, 0.5, 0, 0.2\ndef c22, 0, 0, 0.5, 0.3\n" PLACE "mov r1, c4\nm4x3 r0.xyz, r1, c20\nmov r0.w, c4.w\nmov oD0, r0\n",0xff5953ac},
    {"clamped",START("vs_2_0") PLACE "add oD0, c4, c4\n",0xffff80ff},
};
static int vertex_shaders(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const float rows[12][4]={{2.f/SIDE,0,0,-1},{0,-2.f/SIDE,0,1},{0,0,0,0.5f},{0,0,0,1},{0.5f,0.25f,0.75f,1},{1.6f,0,0,0},
        {0,0,0.2f,0.4f},{1,0,0,1},{0,1,0,1},{0,0,0,0},{0.5f,0.5f,0.7f,2},{-0.5f,0,0,0}};
    const int counts[4]={3,0,1,0};
    const BOOL flags[3]={FALSE,FALSE,TRUE};
    struct { float x, y, z; DWORD color; float u, v; } corner[4];
    DWORD color;
    int failed=0;
    for (int i=0;i<4;i++) {
        corner[i].x=i&1 ? 26 : 10; corner[i].y=i&2 ? 26 : 10; corner[i].z=0.5f; corner[i].color=0x40804060;
        corner[i].u=i&1; corner[i].v=(i&2)/2;
    }
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,rows[0],12));
    HR(IDirect3DDevice9_SetVertexShaderConstantI(dev,0,counts,1));
    HR(IDirect3DDevice9_SetVertexShaderConstantB(dev,0,flags,3));
    REFUSED(IDirect3DDevice9_SetVertexShaderConstantF(dev,255,rows[0],2));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
#define CORNERS HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,corner,sizeof *corner))
    for (size_t i=0;i<sizeof vertices/sizeof *vertices;i++) {
        if (!use_vertex(dev,vertices[i].source,NULL)) { failed++; continue; }
        CHECK(wipe(dev,0xff000000));
        CORNERS;
        CHECK(sample(dev,target,&color));
        if (!near_color(color,vertices[i].expected,3)) { printf("%s vertex shader %s is %08lx not %08lx\n",project ? "FAIL" : "differs",vertices[i].name,color,vertices[i].expected); failed++; }
    }
    CHECK(!failed || !project);
    // The matrix put the quad on exact pixels.
    CHECK(use_vertex(dev,vertices[0].source,NULL) && wipe(dev,0xff000000));
    CORNERS;
    paint(&want,AREA(10,10,26,26),0x40804060);
    MATCH(dev,target);
    // The fixed pixel pipeline and a pixel shader both read what a vertex shader passes on.
    CHECK(use_vertex(dev,START("vs_2_0") PLACE "mov oD0, v1\nmov oT0, v2\n",NULL) && wipe(dev,0xff000000));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    CORNERS;
    CHECK(sample(dev,target,&color) && near_color(color&0xffffff,mark(10,10)&0xffffff,0));
    CHECK(use_pixel(dev,pixels[18].source,NULL) && wipe(dev,0xff000000));
    CORNERS;
    CHECK(sample(dev,target,&color) && near_color(color,mark(10,10),0));
    // Model 3 shares registers between values and links them by their meaning.
    CHECK(use_vertex(dev,"vs_3_0\ndcl_position v0\ndcl_texcoord v2\ndcl_position o3\ndcl_texcoord0 o1.xy\ndcl_texcoord4 o1.zw\ndcl_normal o0\n"
                         "m4x4 o3, v0, c0\nmov o1.xy, v2\nmov o1.zw, c4\nmov o0, c10\n",NULL));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_normal v5\ndcl_texcoord4 v1.zw\ndcl_texcoord0 v2.xy\nmov r0.x, v5.z\nmov r0.y, v1.z\nmov r0.z, v2.x\nmov r0.w, v1.w\nmov oC0, r0\n",NULL));
    CHECK(wipe(dev,0xff000000));
    CORNERS;
    CHECK(sample(dev,target,&color));
    if (!near_color(color,0xffb3bf9f,3)) { printf("%s model 3 link is %08lx\n",project ? "FAIL" : "differs",color); if (project) return 0; }
    // Compiled from the higher language, with a light, a loop and a texture.
    CHECK(use_vertex(dev,"float4x4 m : register(c0); struct V { float4 p : POSITION; float2 t : TEXCOORD0; float3 n : TEXCOORD1; };\n"
        "V main(float3 p : POSITION, float2 t : TEXCOORD0) { V o; o.p = mul(float4(p,1),m); o.p.z = 0.5; o.t = t; o.n = float3(0,3,4); return o; }","vs_3_0"));
    CHECK(use_pixel(dev,"sampler s : register(s0); float4 k[4] : register(c0);\n"
        "float4 main(float2 t : TEXCOORD0, float3 n : TEXCOORD1) : COLOR { float3 l = 0; n = normalize(n);\n"
        "for (int i = 0; i < 3; i++) l += saturate(dot(n,float3(0,1,0)))*k[0].xyz*0.5; return float4(tex2D(s,t).rgb*l,k[0].a); }","ps_3_0"));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,rows[0],4));
    CHECK(wipe(dev,0xff000000));
    CORNERS;
    CHECK(sample(dev,target,&color));
    const DWORD texel=mark(10,10);
    const DWORD lit=0xff000000|(DWORD)((texel>>16&255)*0.45f)<<16|(DWORD)((texel>>8&255)*0.225f)<<8|(DWORD)((texel&255)*0.675f);
    if (!near_color(color,lit,3)) { printf("FAIL compiled shaders give %08lx not %08lx\n",color,lit); return 0; }
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    printf("PASS %d vertex shaders, links between stages and compiled shaders\n",(int)(sizeof vertices/sizeof *vertices));
    return 1;
}

enum { UNFIT=10 }; // tools/d3d9.sh counts the messages about them
static int shader_checks(IDirect3DDevice9 *dev) {
    HMODULE tools=LoadLibraryA("d3dcompiler_47.dll");
    IDirect3DSurface9 *back, *target;
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    IDirect3DVertexShader9 *none=(void *)1;
    static const DWORD broken[]={0xfffe0200,0x0000004b,0x0000ffff};
    CHECK(tools);
    assemble=(Assemble)(void *)GetProcAddress(tools,"D3DAssemble");
    compile=(Compile)(void *)GetProcAddress(tools,"D3DCompile");
    CHECK(assemble && compile);
    if (project) {
        REFUSED(IDirect3DDevice9_CreateVertexShader(dev,broken,&none));
        CHECK(!none);
    }
    // Complete instructions that do not fit together are found when the shader is made.
    static const char *const unfit[UNFIT]={"rep i0\nmov r0, c0\n","mov r0, c0\nendrep\n","if b0\nmov r0, c0\n","else\nmov r0, c0\nendif\n",
        "rep i0\nif b0\nendrep\nendif\n","break\n","rep i0\nendloop\n","call l3\nret\n","call l1\nret\nlabel l1\ncall l1\nret\n","call l1\nret\nlabel l1\nif b0\nret\n"};
    for (int i=0;i<UNFIT;i++) {
        IDirect3DPixelShader9 *made=NULL;
        char source[200]="ps_3_0\n";
        ID3DBlob *code=bytecode(strcat(source,unfit[i]),NULL);
        CHECK(code);
        const HRESULT hr=IDirect3DDevice9_CreatePixelShader(dev,ID3D10Blob_GetBufferPointer(code),&made);
        ID3D10Blob_Release(code);
        if (SUCCEEDED(hr)) { printf("%s unfit shader %d was made\n",project ? "FAIL" : "differs",i); IDirect3DPixelShader9_Release(made); if (project) return 0; }
    }
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    CHECK(texture(dev,16,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<16;y++) for (int x=0;x<16;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=mark(x,y);
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(pixel_shaders(dev,target) && vertex_shaders(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DTexture9_Release(t) && !IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(back));
    return 1;
}
