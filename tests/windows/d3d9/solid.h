// Cube and volume textures and automatic mip levels. Included by probe.c after depth.h.
static DWORD cube_color(int face,int level,int x,int y) { return 0xff000000|(face*40+20)<<16|(level*80+20)<<8|(x*60+y*120+20); }

// Which way each corner texel of a face lies, by the rules of the documentation.
static void corner_of(int face,int x,int y,float *d) {
    const float s=x ? 0.5f : -0.5f, t=y ? 0.5f : -0.5f;
    const float all[6][3]={{1,-t,-s},{-1,-t,s},{s,1,t},{s,-1,-t},{s,-t,1},{-s,-t,-1}};
    memcpy(d,all[face],12);
}
static int cubes(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const char *const shaders[]={"ps_2_0\ndcl_cube s0\nmov r0, c0\ntexld r0, r0, s0\nmov oC0, r0\n",
        "ps_3_0\ndcl_cube s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n"};
    IDirect3DCubeTexture9 *cube, *memory;
    IDirect3DSurface9 *face, *back;
    D3DSURFACE_DESC d;
    D3DLOCKED_RECT l;
    DWORD color;
    HR(IDirect3DDevice9_CreateCubeTexture(dev,2,0,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateCubeTexture(dev,2,0,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&cube,NULL));
    CHECK(IDirect3DCubeTexture9_GetLevelCount(cube)==2 && IDirect3DCubeTexture9_GetType(cube)==D3DRTYPE_CUBETEXTURE);
    for (int f=0;f<6;f++) for (int i=0;i<2;i++) {
        HR(IDirect3DCubeTexture9_LockRect(memory,f,i,&l,NULL,0));
        for (int y=0;y<2>>i;y++) for (int x=0;x<2>>i;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=cube_color(f,i,x,y);
        HR(IDirect3DCubeTexture9_UnlockRect(memory,f,i));
    }
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)cube));
    CHECK(!IDirect3DCubeTexture9_Release(memory));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)cube));
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_POINT);
    for (int i=0;i<2;i++) {
        CHECK(use_pixel(dev,shaders[i],NULL));
        for (int f=0;f<6;f++) for (int n=0;n<4;n++) {
            float way[4]={0,0,0,(float)i};
            corner_of(f,n&1,n>>1,way);
            HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,way,1));
            CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
            const DWORD expected=i ? cube_color(f,1,0,0) : cube_color(f,0,n&1,n>>1);
            if (!near_color(color,expected,0)) { printf("FAIL cube face %d corner %d level %d is %08lx not %08lx\n",f,n,i,color,expected); return 0; }
        }
    }
    // Model 1 shaders and the fixed pipeline do not say what kind of texture they read.
    struct { float x, y, z, w, u, v, s; } wall[4];
    for (int i=0;i<4;i++) { wall[i].x=i&1 ? 30 : 10; wall[i].y=i&2 ? 30 : 10; wall[i].z=0; wall[i].w=1; corner_of(3,1,0,&wall[i].u); }
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZRHW|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE3(0)));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    for (int i=0;i<2;i++) {
        if (i) HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
        else CHECK(use_pixel(dev,"ps_1_1\ntex t0\nmov r0, t0\n",NULL));
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0,1,0));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wall,sizeof *wall));
        CHECK(sample(dev,target,&color));
        if (!near_color(color,cube_color(3,0,1,0),0)) { printf("FAIL cube without a declaration %d is %08lx\n",i,color); return 0; }
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DCubeTexture9_Release(cube));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    // Draw into each face, then look at them.
    HR(IDirect3DDevice9_CreateCubeTexture(dev,16,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&cube,NULL));
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    for (int f=0;f<6;f++) {
        HR(IDirect3DCubeTexture9_GetCubeMapSurface(cube,f,0,&face));
        HR(IDirect3DSurface9_GetDesc(face,&d));
        CHECK(d.Width==16 && refs(cube)==2);
        HR(IDirect3DDevice9_SetRenderTarget(dev,0,face));
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff000000,1,0));
        CHECK(put(dev,AREA(8,0,16,8),0xff000000|(f+1)*0x102030,1,1)); // The corner on the right at the top
        CHECK(IDirect3DSurface9_Release(face)==1);
    }
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    IDirect3DSurface9_Release(back);
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)cube));
    CHECK(use_pixel(dev,shaders[0],NULL));
    for (int f=0;f<6;f++) for (int n=0;n<4;n++) {
        float way[4]={0};
        corner_of(f,n&1,n>>1,way);
        HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,way,1));
        CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
        const DWORD expected=n==1 ? 0xff000000|(f+1)*0x102030 : 0xff000000;
        if (!near_color(color,expected,0)) { printf("FAIL drawn face %d corner %d is %08lx not %08lx\n",f,n,color,expected); return 0; }
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DCubeTexture9_Release(cube));
    puts("PASS cube textures, their directions, levels and drawing into faces");
    return 1;
}

static int volumes(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DVolumeTexture9 *t;
    IDirect3DVolume9 *level;
    D3DVOLUME_DESC d;
    D3DLOCKED_BOX l;
    D3DBOX part={1,0,2,1,2,4};
    DWORD color;
    HR(IDirect3DDevice9_CreateVolumeTexture(dev,2,2,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,NULL));
    HR(IDirect3DVolumeTexture9_GetVolumeLevel(t,0,&level));
    HR(IDirect3DVolume9_GetDesc(level,&d));
    CHECK(d.Width==2 && d.Height==2 && d.Depth==4 && refs(t)==2);
    HR(IDirect3DVolume9_LockBox(level,&l,NULL,0));
    for (int z=0;z<4;z++) for (int y=0;y<2;y++) for (int x=0;x<2;x++)
        ((DWORD *)((BYTE *)l.pBits+z*l.SlicePitch+y*l.RowPitch))[x]=0xff000000|(z*50+20)<<16|(y*80+20)<<8|(x*80+20);
    HR(IDirect3DVolume9_UnlockBox(level));
    CHECK(IDirect3DVolume9_Release(level)==1);
    HR(IDirect3DVolumeTexture9_LockBox(t,0,&l,&part,0)); // Two slices of one texel
    for (int z=0;z<2;z++) *(DWORD *)((BYTE *)l.pBits+z*l.SlicePitch)=0xff0000f0+z;
    HR(IDirect3DVolumeTexture9_UnlockBox(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(use_pixel(dev,"ps_2_0\ndcl_volume s0\nmov r0, c0\ntexld r0, r0, s0\nmov oC0, r0\n",NULL));
    for (int z=0;z<4;z++) for (int n=0;n<4;n++) {
        const float at[4]={(n&1)*0.5f+0.25f,(n>>1)*0.5f+0.25f,z*0.25f+0.125f,0};
        HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,at,1));
        CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
        const DWORD expected=n==1 && z>=2 ? 0xff0000f0+z-2 : 0xff000000|(z*50+20)<<16|((n>>1)*80+20)<<8|((n&1)*80+20);
        if (!near_color(color,expected,0)) { printf("FAIL volume slice %d texel %d is %08lx not %08lx\n",z,n,color,expected); return 0; }
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DVolumeTexture9_Release(t));
    puts("PASS volume textures and partial locks");
    return 1;
}

static int automatic(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DTexture9 *t;
    IDirect3DSurface9 *level;
    D3DLOCKED_RECT l;
    DWORD color;
    const float last[4]={0.5f,0.5f,0,2};
    HR(IDirect3DDevice9_CreateTexture(dev,4,4,0,D3DUSAGE_AUTOGENMIPMAP,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,NULL));
    CHECK(IDirect3DTexture9_GetLevelCount(t)==1);
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=x<2 ? 0xffff0000 : 0xff0000ff;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_2d s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n",NULL));
    HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,last,1));
    CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (!near_color(color,0xff800080,project ? 2 : 64)) { printf("FAIL automatic level is %08lx\n",color); return 0; }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    // The same after drawing into it.
    HR(IDirect3DDevice9_CreateTexture(dev,4,4,0,D3DUSAGE_AUTOGENMIPMAP|D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
    HR(IDirect3DTexture9_GetSurfaceLevel(t,0,&level));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,level));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff00ff00,1,0));
    CHECK(put(dev,AREA(0,0,4,2),0xffff0000,1,1));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_2d s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n",NULL));
    CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (!near_color(color,0xff808000,project ? 2 : 64)) { printf("FAIL automatic level after drawing is %08lx\n",color); return 0; }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    CHECK(IDirect3DSurface9_Release(level)==1 && !IDirect3DTexture9_Release(t));
    puts("PASS automatic mip levels");
    return 1;
}

// A mirror as TrackMania paints its metal: a table cube makes the view as long as one, and what it hits is
// read from a small cube at the place that the shader works out.
static int mirror(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DCubeTexture9 *table, *world;
    IDirect3DSurface9 *side;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateCubeTexture(dev,256,1,0,D3DFMT_A2B10G10R10,D3DPOOL_MANAGED,&table,NULL));
    HR(IDirect3DDevice9_CreateCubeTexture(dev,32,0,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&world,NULL));
    for (int f=0;f<6;f++) {
        HR(IDirect3DCubeTexture9_LockRect(table,f,0,&l,NULL,D3DLOCK_NO_DIRTY_UPDATE));
        for (int y=0;y<256;y++) for (int x=0;x<256;x++) {
            const float s=(x+0.5f)/128-1, t=(y+0.5f)/128-1, all[6][3]={{1,-t,-s},{-1,-t,s},{s,1,t},{s,-1,-t},{s,-t,1},{-s,-t,-1}};
            const float n=1/sqrtf(1+s*s+t*t);
            DWORD v=3u<<30;
            for (int i=0;i<3;i++) v|=(DWORD)((all[f][i]*n+1)*511.5f+0.5f)<<i*10;
            ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=v;
        }
        HR(IDirect3DCubeTexture9_UnlockRect(table,f,0));
        for (int i=0;i<6;i++) {
            HR(IDirect3DCubeTexture9_GetCubeMapSurface(world,f,i,&side));
            HR(IDirect3DSurface9_LockRect(side,&l,NULL,D3DLOCK_NO_DIRTY_UPDATE));
            for (int y=0;y<32>>i;y++) for (int x=0;x<32>>i;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=0xff000000|(f*40+20)<<16|(i*40+20)<<8|(y<<i)*8;
            HR(IDirect3DSurface9_UnlockRect(side));
            IDirect3DSurface9_Release(side);
        }
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)table));
    HR(IDirect3DDevice9_SetTexture(dev,2,(IDirect3DBaseTexture9 *)world));
    DWORD before[3][3];
    for (int i=0;i<3;i+=2) {
        for (int j=0;j<3;j++) HR(IDirect3DDevice9_GetSamplerState(dev,i,D3DSAMP_MAGFILTER+j,&before[i][j])); // Mag, min and mip follow each other
        HR(IDirect3DDevice9_SetSamplerState(dev,i,D3DSAMP_MINFILTER,D3DTEXF_LINEAR));
        HR(IDirect3DDevice9_SetSamplerState(dev,i,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR));
        HR(IDirect3DDevice9_SetSamplerState(dev,i,D3DSAMP_MIPFILTER,i ? D3DTEXF_LINEAR : D3DTEXF_NONE));
    }
    CHECK(use_pixel(dev,"ps_1_4\ntexld r0, t0\ntexcrd r2.xyz, t1\ndp3 r3, r0_bx2, r2\nmad r3.xyz, r2, -r3_x2, r0_bx2\nphase\ntexld r2, r3\nmov r0, r2\n",NULL));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZRHW|D3DFVF_TEX2|D3DFVF_TEXCOORDSIZE3(0)|D3DFVF_TEXCOORDSIZE3(1)));
    // Long views, as from the eye to a wall, straight, up, down and to the side
    static const float views[4][3]={{0,0,300},{0,250,300},{0,-200,300},{900,100,300}};
    int wrong=0;
    for (int k=0;k<4;k++) {
        struct { float x, y, z, w, view[3], normal[3]; } wall[4];
        for (int i=0;i<4;i++) {
            wall[i].x=i&1 ? 30 : 10; wall[i].y=i&2 ? 30 : 10; wall[i].z=0; wall[i].w=1;
            memcpy(wall[i].view,views[k],12);
            wall[i].view[0]+=i&1 ? 30 : -30; wall[i].view[1]+=i&2 ? -30 : 30;
            wall[i].normal[0]=wall[i].normal[1]=0; wall[i].normal[2]=-1;
        }
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0,1,0));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,wall,sizeof *wall));
        DWORD color;
        CHECK(sample(dev,target,&color));
        // It comes back with z turned around, so the wall shows what is behind the viewer.
        const float x=views[k][0], y=views[k][1], z=-300, most=fabsf(x)>fabsf(z) ? fabsf(x) : fabsf(z);
        const int face=fabsf(x)>fabsf(z) ? 0 : 5, row=(int)((1-y/most)*16*8);
        const DWORD expected=0xff000000|(face*40+20)<<16|20<<8|(row-4);
        printf("mirror %d shows %08lx, expected about %08lx\n",k,color,expected);
        if (abs((int)(color>>16&255)-(int)(expected>>16&255))>1 || abs((int)(color>>8&255)-20)>1 || abs((int)(color&255)-(int)(expected&255))>12) wrong++;
    }
    if (wrong) printf(project ? "FAIL mirror\n" : "differs mirror %d of 4\n",wrong);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetTexture(dev,2,NULL));
    for (int i=0;i<3;i+=2) {
        for (int j=0;j<3;j++) HR(IDirect3DDevice9_SetSamplerState(dev,i,D3DSAMP_MAGFILTER+j,before[i][j]));
    }
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(!IDirect3DCubeTexture9_Release(table) && !IDirect3DCubeTexture9_Release(world));
    if (!wrong) puts("PASS mirror");
    return !wrong || !project;
}
static int packed_solids(IDirect3DDevice9 *dev,IDirect3DSurface9 *target); // pools.h
static int solid_checks(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2); // Plain colors where no shader is set
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(cubes(dev,target) && mirror(dev,target) && volumes(dev,target) && packed_solids(dev,target) && automatic(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(back));
    return 1;
}
