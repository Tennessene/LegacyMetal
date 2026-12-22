// Depth textures, textures in vertex shaders and less common formats. Included by probe.c.
#define FOUR(a,b,c,d) ((D3DFORMAT)MAKEFOURCC(a,b,c,d))
#define SAYS(what,x,y,expected,mask,limit) do { DWORD got_; CHECK(pixel_at(dev,target,x,y,&got_)); if (!near_color(got_&(mask),(expected)&(mask),limit)) { \
    printf("%s %s is %08lx not %08lx\n",project ? "FAIL" : "differs",what,got_,(DWORD)(expected)); failures++; } } while (0)
static int shadows(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const struct { D3DFORMAT format; int compares; } kinds[]={{D3DFMT_D24S8,1},{D3DFMT_D24X8,1},{D3DFMT_D16,1},{FOUR('I','N','T','Z'),0},{FOUR('D','F','2','4'),0}};
    for (int k=0;k<5;k++) {
        IDirect3DTexture9 *t, *no=NULL;
        IDirect3DSurface9 *s;
        const HRESULT hr=IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DUSAGE_DEPTHSTENCIL,D3DRTYPE_TEXTURE,kinds[k].format);
        if (hr!=D3D_OK && !project) { printf("no depth texture %08x here\n",kinds[k].format); continue; }
        CHECK(hr==D3D_OK);
        if (project) REFUSED(IDirect3DDevice9_CreateTexture(dev,SIDE,SIDE,1,0,kinds[k].format,D3DPOOL_MANAGED,&no,NULL));
        HR(IDirect3DDevice9_CreateTexture(dev,SIDE,SIDE,1,D3DUSAGE_DEPTHSTENCIL,kinds[k].format,D3DPOOL_DEFAULT,&t,NULL));
        HR(IDirect3DTexture9_GetSurfaceLevel(t,0,&s));
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,s));
        STATE(D3DRS_ZENABLE,D3DZB_TRUE);
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,BLACK,1,0));
        CHECK(deep(dev,AREA(0,0,32,64),0xffffffff,0.25f));
        STATE(D3DRS_ZENABLE,D3DZB_FALSE);
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0, 0, 0.5, 1\ndcl t0.xy\ndcl_2d s0\nmov r0, c0\nmov r0.xy, t0\ntexld r0, r0, s0\nmov r0, r0.x\nmov oC0, r0\n",NULL));
        CHECK(wipe(dev,0xff123456) && put(dev,AREA(0,0,64,64),0,1,1));
        SAYS("near depth",10,20,kinds[k].compares ? 0 : 0x40404040,~0u,1);
        SAYS("far depth",50,20,0xffffffff,~0u,1);
        // Everything divided by the fourth value, also the depth
        CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0, 0, 0.4, 2\ndef c1, 2, 2, 0, 0\ndcl t0.xy\ndcl_2d s0\nmov r0, c0\nmul r0.xy, t0, c1\ntexldp r0, r0, s0\nmov r0, r0.x\nmov oC0, r0\n",NULL));
        CHECK(wipe(dev,0xff123456) && put(dev,AREA(0,0,64,64),0,1,1));
        SAYS("divided depth",10,20,kinds[k].compares ? 0xffffffff : 0x40404040,~0u,1);
        HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
        if (!kinds[k].compares) {
            // Tested and read at once, as for soft smoke
            HR(IDirect3DDevice9_SetDepthStencilSurface(dev,s));
            STATE(D3DRS_ZENABLE,D3DZB_TRUE);
            STATE(D3DRS_ZWRITEENABLE,FALSE);
            CHECK(use_pixel(dev,"ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov r0, r0.x\nmov oC0, r0\n",NULL));
            CHECK(wipe(dev,0xff123456));
            Vertex v[4];
            quad(v,AREA(0,0,64,64),0,1,1);
            for (int i=0;i<4;i++) v[i].z=0.2f;
            HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
            SAYS("depth in use",10,20,0x40404040,~0u,1);
            SAYS("far depth in use",50,20,0xffffffff,~0u,1);
            HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
            STATE(D3DRS_ZWRITEENABLE,TRUE);
            STATE(D3DRS_ZENABLE,D3DZB_FALSE);
            HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
        }
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        IDirect3DSurface9_Release(s);
        CHECK(!IDirect3DTexture9_Release(t));
    }
    if (project) CHECK(!failures);
    puts("PASS depth textures, compared, plain and in use");
    return 1;
}
static int vertex_textures(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const D3DFORMAT kinds[]={D3DFMT_A32B32G32R32F,D3DFMT_R32F,D3DFMT_A8R8G8B8};
    const DWORD shown[]={0xcc336699,0xff33ffff,0xcc336699};
    struct { float x, y, z; DWORD color; } v[4];
    for (int i=0;i<4;i++) { v[i].x=i&1 ? 1 : -1; v[i].y=i&2 ? -1 : 1; v[i].z=0.5f; v[i].color=0; }
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_DIFFUSE));
    CHECK(use_vertex(dev,"vs_3_0\ndef c0, 0.75, 0.25, 0, 0\ndcl_position v0\ndcl_position o0\ndcl_color o1\ndcl_2d s2\ntexldl r0, c0, s2\nmov o0, v0\nmov o1, r0\n",NULL));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_color v0\nmov oC0, v0\n",NULL));
    for (int k=0;k<3;k++) {
        IDirect3DTexture9 *t;
        IDirect3DBaseTexture9 *got;
        D3DLOCKED_RECT l;
        CHECK(texture(dev,2,1,kinds[k],&t));
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
        memset(l.pBits,0,l.Pitch*2);
        const float c[4]={0.2f,0.4f,0.6f,0.8f};
        if (k==0) memcpy((BYTE *)l.pBits+16,c,16);
        if (k==1) memcpy((BYTE *)l.pBits+4,c,4);
        if (k==2) ((DWORD *)l.pBits)[1]=0xcc336699;
        HR(IDirect3DTexture9_UnlockRect(t,0));
        HR(IDirect3DDevice9_SetTexture(dev,D3DVERTEXTEXTURESAMPLER2,(IDirect3DBaseTexture9 *)t));
        HR(IDirect3DDevice9_GetTexture(dev,D3DVERTEXTEXTURESAMPLER2,&got));
        CHECK(got==(IDirect3DBaseTexture9 *)t);
        IDirect3DBaseTexture9_Release(got);
        CHECK(wipe(dev,BLACK));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        SAYS("vertex texture",20,20,shown[k],~0u,1);
        HR(IDirect3DDevice9_SetTexture(dev,D3DVERTEXTEXTURESAMPLER2,NULL));
        CHECK(!IDirect3DTexture9_Release(t));
    }
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    if (project) CHECK(!failures);
    puts("PASS textures in vertex shaders");
    return 1;
}
static int rare_formats(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    // Shown as half of the value plus one half, so that signed ones fit.
    static const struct { const char *name; D3DFORMAT format; int bytes; BYTE raw[16]; DWORD shown, mask; } kinds[]={
        {"L16",D3DFMT_L16,2,{0,0x80},0xffc0c0c0,~0u},
        {"V8U8",D3DFMT_V8U8,2,{0x40,0x81},0xffc000ff,~0u},
        {"V16U16",D3DFMT_V16U16,4,{0,0x40,1,0x80},0xffc000ff,~0u},
        {"Q8W8V8U8",D3DFMT_Q8W8V8U8,4,{0x40,0x81,0,0x7f},0xffc00080,~0u},
        {"A2B10G10R10",D3DFMT_A2B10G10R10,4,{0xff,3,0,0xc0},0xffff8080,~0u},
        {"ATI1",FOUR('A','T','I','1'),8,{0x80,0x80},0x00c00000,0x00ff0000},
        {"ATI2",FOUR('A','T','I','2'),16,{0x80,0x80,0,0,0,0,0,0,0x33,0x33},0x0099c000,0x00ffff00},
    };
    CHECK(use_pixel(dev,"ps_2_0\ndef c0, 0.5, 0, 0, 0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmad r0, r0, c0.x, c0.x\nmov oC0, r0\n",NULL));
    for (int k=0;k<7;k++) {
        IDirect3DTexture9 *t;
        D3DLOCKED_RECT l;
        const HRESULT hr=IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,0,D3DRTYPE_TEXTURE,kinds[k].format);
        if (hr!=D3D_OK && !project) { printf("no %s here\n",kinds[k].name); continue; }
        CHECK(hr==D3D_OK && texture(dev,4,1,kinds[k].format,&t));
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
        if (k>=5) memcpy(l.pBits,kinds[k].raw,kinds[k].bytes);
        else for (int y=0;y<4;y++) for (int x=0;x<4;x++) memcpy((BYTE *)l.pBits+y*l.Pitch+x*kinds[k].bytes,kinds[k].raw,kinds[k].bytes);
        HR(IDirect3DTexture9_UnlockRect(t,0));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        CHECK(wipe(dev,BLACK) && put(dev,AREA(0,0,64,64),0,1,1));
        SAYS(kinds[k].name,20,20,kinds[k].shown,kinds[k].mask,1);
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        CHECK(!IDirect3DTexture9_Release(t));
    }
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    if (project) CHECK(!failures);
    puts("PASS signed, deep and two-channel formats");
    return 1;
}
