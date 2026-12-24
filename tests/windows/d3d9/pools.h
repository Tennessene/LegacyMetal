// Compressed cubes and volumes, levels of volumes, memory pools and the rules of queries. Included by probe.c.
// What Wine's own may answer differently is only noted there.
#define EXPECT(e) do { if (!(e)) { printf("%s line %d %s\n",project ? "FAIL" : "differs",__LINE__,#e); if (project) return 0; } } while (0)
static DWORD small_color(int a,int b) { return (DWORD)(a*5+1)<<11|(DWORD)(b*15+3)<<5|(DWORD)(31-a*3-b); } // As 565
static DWORD full_color(DWORD c) { return 0xff000000|spread(c>>11,31)<<16|spread(c>>5&63,63)<<8|spread(c&31,31); }
static void solid_blocks(BYTE *to,int count,D3DFORMAT f,DWORD c) {
    const int size=f==D3DFMT_DXT1 ? 8 : 16;
    for (int i=0;i<count;i++,to+=size) {
        memset(to,0,size);
        if (size==16) to[0]=to[1]=255;
        ((WORD *)(to+size-8))[0]=((WORD *)(to+size-8))[1]=(WORD)c;
    }
}
static int probed(IDirect3DDevice9 *dev,IDirect3DSurface9 *target,const float *at,DWORD wanted,int limit,const char *what,int a,int b) {
    DWORD color;
    HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,at,1));
    CHECK(put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&color));
    if (near_color(color,wanted,limit)) return 1;
    printf("FAIL %s %d level %d is %08lx not %08lx\n",what,a,b,color,wanted);
    return 0;
}
static int packed_solids(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const D3DFORMAT kinds[]={D3DFMT_DXT1,D3DFMT_DXT5};
    D3DLOCKED_RECT l;
    D3DLOCKED_BOX box;
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_POINT);
    for (int k=0;k<2;k++) {
        IDirect3DCubeTexture9 *from, *cube;
        HR(IDirect3DDevice9_CreateCubeTexture(dev,8,0,0,kinds[k],D3DPOOL_SYSTEMMEM,&from,NULL));
        HR(IDirect3DDevice9_CreateCubeTexture(dev,8,0,0,kinds[k],D3DPOOL_DEFAULT,&cube,NULL));
        CHECK(IDirect3DCubeTexture9_GetLevelCount(cube)==4);
        for (int f=0;f<6;f++) for (int i=0;i<4;i++) {
            HR(IDirect3DCubeTexture9_LockRect(from,f,i,&l,NULL,0));
            CHECK(l.Pitch>=(i ? 1 : 2)*(k ? 16 : 8));
            for (int y=0;y<(i ? 1 : 2);y++) solid_blocks((BYTE *)l.pBits+y*l.Pitch,i ? 1 : 2,kinds[k],small_color(f,i));
            HR(IDirect3DCubeTexture9_UnlockRect(from,f,i));
        }
        HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)from,(IDirect3DBaseTexture9 *)cube));
        CHECK(!IDirect3DCubeTexture9_Release(from));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)cube));
        CHECK(use_pixel(dev,"ps_3_0\ndcl_cube s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n",NULL));
        for (int f=0;f<6;f++) for (int i=0;i<4;i++) {
            float way[4]={0,0,0,(float)i};
            way[f/2]=f%2 ? -1 : 1;
            CHECK(probed(dev,target,way,full_color(small_color(f,i)),1,"compressed cube face",f,i));
        }
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        CHECK(!IDirect3DCubeTexture9_Release(cube));
        // Eight by eight by four, down to a single pixel
        IDirect3DVolumeTexture9 *deep;
        const HRESULT hr=IDirect3DDevice9_CreateVolumeTexture(dev,8,8,4,0,0,kinds[k],D3DPOOL_MANAGED,&deep,NULL);
        EXPECT(SUCCEEDED(hr));
        if (FAILED(hr)) continue;
        CHECK(IDirect3DVolumeTexture9_GetLevelCount(deep)==4);
        for (int i=0;i<4;i++) {
            HR(IDirect3DVolumeTexture9_LockBox(deep,i,&box,NULL,0));
            for (int z=0;z<(i<2 ? 4>>i : 1);z++) for (int y=0;y<(i ? 1 : 2);y++)
                solid_blocks((BYTE *)box.pBits+z*box.SlicePitch+y*box.RowPitch,i ? 1 : 2,kinds[k],small_color(z,i));
            HR(IDirect3DVolumeTexture9_UnlockBox(deep,i));
        }
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)deep));
        CHECK(use_pixel(dev,"ps_3_0\ndcl_volume s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n",NULL));
        for (int i=0;i<4;i++) for (int z=0;z<(i<2 ? 4>>i : 1);z++) {
            const float at[4]={0.5f,0.5f,(z+0.5f)/(i<2 ? 4>>i : 1),(float)i};
            CHECK(probed(dev,target,at,full_color(small_color(z,i)),1,"compressed volume slice",z,i));
        }
        HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
        CHECK(!IDirect3DVolumeTexture9_Release(deep));
    }
    // Levels of a plain volume, loaded from memory. Then only one box of it changes.
    IDirect3DVolumeTexture9 *memory, *deep;
    HR(IDirect3DDevice9_CreateVolumeTexture(dev,4,4,4,0,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateVolumeTexture(dev,4,4,4,0,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&deep,NULL));
    CHECK(IDirect3DVolumeTexture9_GetLevelCount(deep)==3);
#define VOXEL(i,z) (0xff000000|(DWORD)((i)*90+10)<<16|(DWORD)((z)*60+10)<<8|77)
    for (int i=0;i<3;i++) {
        HR(IDirect3DVolumeTexture9_LockBox(memory,i,&box,NULL,0));
        for (int z=0;z<4>>i;z++) for (int y=0;y<4>>i;y++) for (int x=0;x<4>>i;x++) ((DWORD *)((BYTE *)box.pBits+z*box.SlicePitch+y*box.RowPitch))[x]=VOXEL(i,z);
        HR(IDirect3DVolumeTexture9_UnlockBox(memory,i));
    }
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)deep));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)deep));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_volume s0\nmov r0, c0\ntexldl r0, r0, s0\nmov oC0, r0\n",NULL));
    for (int i=0;i<3;i++) for (int z=0;z<4>>i;z++) {
        const float at[4]={0.5f,0.5f,(z+0.5f)/(4>>i),(float)i};
        CHECK(probed(dev,target,at,VOXEL(i,z),0,"volume slice",z,i));
    }
    const D3DBOX one={0,0,4,4,2,3};
    HR(IDirect3DVolumeTexture9_LockBox(memory,0,&box,&one,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)box.pBits+y*box.RowPitch))[x]=0xffabcdef;
    HR(IDirect3DVolumeTexture9_UnlockBox(memory,0));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)deep));
    for (int z=0;z<4;z++) {
        const float at[4]={0.5f,0.5f,(z+0.5f)/4,0};
        CHECK(probed(dev,target,at,z==2 ? 0xffabcdef : VOXEL(0,z),0,"volume slice after an update",z,0));
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DVolumeTexture9_Release(memory) && !IDirect3DVolumeTexture9_Release(deep));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    puts("PASS compressed cubes and volumes, levels of volumes");
    return 1;
}
static int paint_texture(IDirect3DTexture9 *t,const RECT *r,DWORD flags,DWORD c) {
    D3DLOCKED_RECT l;
    D3DSURFACE_DESC d;
    HR(IDirect3DTexture9_GetLevelDesc(t,0,&d));
    HR(IDirect3DTexture9_LockRect(t,0,&l,r,flags));
    for (UINT y=0;y<(r ? (UINT)(r->bottom-r->top) : d.Height);y++) for (UINT x=0;x<(r ? (UINT)(r->right-r->left) : d.Width);x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=c;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    return 1;
}
static int texel_is(IDirect3DDevice9 *dev,IDirect3DTexture9 *t,int x,int y,DWORD wanted,int line,int strict) {
    IDirect3DSurface9 *back, *small;
    DWORD c=0;
    float at[4]={(x+0.5f)/8,(y+0.5f)/8,0,0};
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&small,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,small));
    HR(IDirect3DDevice9_BeginScene(dev));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(use_pixel(dev,"ps_2_0\ndcl_2d s0\nmov r0, c0\ntexld r0, r0, s0\nmov oC0, r0\n",NULL));
    HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,at,1));
    CHECK(put(dev,AREA(0,0,8,8),0,1,1));
    HR(IDirect3DDevice9_EndScene(dev));
    CHECK(pixel_at(dev,small,3,3,&c));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(small));
    IDirect3DSurface9_Release(back);
    if ((c&0xffffff)==(wanted&0xffffff)) return 1;
    printf("%s line %d texel %d,%d is %06lx not %06lx\n",strict ? "FAIL" : "differs",line,x,y,c&0xffffff,wanted&0xffffff);
    return !strict;
}
#define TEXEL(t,x,y,c) CHECK(texel_is(dev,t,x,y,c,__LINE__,1))
#define MAYBE(t,x,y,c) CHECK(texel_is(dev,t,x,y,c,__LINE__,project))
// Without anything of video memory in the program's hands, since it resets the device
static int pools(IDirect3DDevice9 *dev) {
    IDirect3DTexture9 *kept, *memory, *card, *scratch, *moving;
    IDirect3DVertexBuffer9 *corners;
    D3DLOCKED_RECT l;
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    STATE(D3DRS_LIGHTING,FALSE);
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&kept,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_X8R8G8B8,D3DPOOL_SCRATCH,&scratch,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,64,0,0,D3DPOOL_MANAGED,&corners,NULL));
    CHECK(paint_texture(kept,NULL,0,0x112233) && paint_texture(memory,NULL,0,0x445566) && paint_texture(scratch,NULL,0,0x778899));
    void *bytes;
    HR(IDirect3DVertexBuffer9_Lock(corners,0,0,&bytes,0));
    memset(bytes,0x5a,64);
    HR(IDirect3DVertexBuffer9_Unlock(corners));
    TEXEL(kept,1,1,0x112233);
    // What the runtime manages, and what lies in memory, outlives a reset and an eviction.
    HR(IDirect3DDevice9_EvictManagedResources(dev));
    TEXEL(kept,2,2,0x112233);
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    STATE(D3DRS_LIGHTING,FALSE);
    TEXEL(kept,3,3,0x112233);
    HR(IDirect3DVertexBuffer9_Lock(corners,0,0,&bytes,D3DLOCK_READONLY));
    CHECK(((BYTE *)bytes)[63]==0x5a);
    HR(IDirect3DVertexBuffer9_Unlock(corners));
    HR(IDirect3DTexture9_LockRect(scratch,0,&l,NULL,D3DLOCK_READONLY));
    CHECK(*(DWORD *)l.pBits==0x778899);
    HR(IDirect3DTexture9_UnlockRect(scratch,0));
    // Priorities and levels of detail belong to managed ones only.
    CHECK(IDirect3DTexture9_SetPriority(kept,7)==0 && IDirect3DTexture9_GetPriority(kept)==7 && IDirect3DVertexBuffer9_SetPriority(corners,3)==0 && IDirect3DVertexBuffer9_GetPriority(corners)==3);
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&card,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,D3DUSAGE_DYNAMIC,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&moving,NULL));
    CHECK(!IDirect3DTexture9_SetPriority(card,5) && !IDirect3DTexture9_GetPriority(card) && !IDirect3DTexture9_SetLOD(card,1) && !IDirect3DTexture9_GetLOD(card));
    // Who may be locked, bound and copied
    REFUSED(IDirect3DTexture9_LockRect(card,0,&l,NULL,0));
    CHECK(paint_texture(moving,NULL,D3DLOCK_DISCARD,0x00aa00));
    TEXEL(moving,0,0,0x00aa00);
    REFUSED(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)scratch));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    REFUSED(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)kept,(IDirect3DBaseTexture9 *)card));
    REFUSED(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)kept));
    REFUSED(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)scratch,(IDirect3DBaseTexture9 *)card));
    IDirect3DTexture9 *no=NULL;
    REFUSED(IDirect3DDevice9_CreateTexture(dev,8,8,1,D3DUSAGE_RENDERTARGET,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&no,NULL));
    REFUSED(IDirect3DDevice9_CreateTexture(dev,8,8,1,D3DUSAGE_DYNAMIC,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&no,NULL));
    // An update only moves what changed since the last one.
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)card));
    TEXEL(card,7,7,0x445566);
    CHECK(paint_texture(memory,&AREA(0,0,2,2),0,0xff0000));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)card));
    TEXEL(card,1,1,0xff0000); TEXEL(card,2,2,0x445566);
    CHECK(paint_texture(memory,&AREA(4,4,6,6),D3DLOCK_NO_DIRTY_UPDATE,0x00ff00));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)card));
    MAYBE(card,5,5,0x445566);
    HR(IDirect3DTexture9_AddDirtyRect(memory,&AREA(4,4,6,6)));
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)card));
    TEXEL(card,5,5,0x00ff00);
    // The same for the hidden copy of a managed one
    CHECK(paint_texture(kept,&AREA(4,4,6,6),D3DLOCK_NO_DIRTY_UPDATE,0x00ff00));
    MAYBE(kept,5,5,0x112233);
    HR(IDirect3DTexture9_AddDirtyRect(kept,NULL));
    TEXEL(kept,5,5,0x00ff00);
    CHECK(!IDirect3DTexture9_Release(card) && !IDirect3DTexture9_Release(moving) && !IDirect3DTexture9_Release(kept));
    CHECK(!IDirect3DTexture9_Release(memory) && !IDirect3DTexture9_Release(scratch) && !IDirect3DVertexBuffer9_Release(corners));
    puts("PASS memory pools, resets, eviction and partial updates");
    return 1;
}
static int asking(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *small;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&small,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,small));
    HR(IDirect3DDevice9_BeginScene(dev));
    IDirect3DQuery9 *q;
    IDirect3DDevice9 *same=NULL;
    // The ones for developers. Cards do not have them.
    static const D3DQUERYTYPE none[]={D3DQUERYTYPE_VCACHE,D3DQUERYTYPE_RESOURCEMANAGER,D3DQUERYTYPE_VERTEXSTATS,D3DQUERYTYPE_PIPELINETIMINGS,
        D3DQUERYTYPE_INTERFACETIMINGS,D3DQUERYTYPE_VERTEXTIMINGS,D3DQUERYTYPE_PIXELTIMINGS,D3DQUERYTYPE_BANDWIDTHTIMINGS,D3DQUERYTYPE_CACHEUTILIZATION};
    for (int i=0;i<9;i++) {
        const HRESULT hr=IDirect3DDevice9_CreateQuery(dev,none[i],NULL);
        if (hr!=D3DERR_NOTAVAILABLE) { printf("%s query %d gives %08lx\n",project ? "FAIL" : "differs",none[i],hr); CHECK(!project); }
    }
    CHECK(FAILED(IDirect3DDevice9_CreateQuery(dev,(D3DQUERYTYPE)99,NULL)));
    // An event has no beginning, and it can be asked for without a place for the answer.
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_EVENT,&q));
    HR(IDirect3DQuery9_GetDevice(q,&same));
    CHECK(same==dev && IDirect3DQuery9_GetType(q)==D3DQUERYTYPE_EVENT && IDirect3DQuery9_GetDataSize(q)==4);
    IDirect3DDevice9_Release(same);
    REFUSED(IDirect3DQuery9_Issue(q,D3DISSUE_BEGIN));
    CHECK(put(dev,AREA(0,0,8,8),0xff010203,1,1));
    HR(IDirect3DQuery9_Issue(q,D3DISSUE_END));
    HRESULT hr=S_FALSE;
    for (int i=0;i<2000 && hr==S_FALSE;i++) { hr=IDirect3DQuery9_GetData(q,NULL,0,D3DGETDATA_FLUSH); if (hr==S_FALSE) Sleep(1); }
    CHECK(hr==S_OK);
    // Behind a lot of work it only comes when that is done. A read of the target waits for the same work.
    int early=0;
    for (int round=0;round<5;round++) {
        for (int i=0;i<300;i++) CHECK(put(dev,AREA(0,0,SIDE,SIDE),0xff000000|(DWORD)i,1,1));
        HR(IDirect3DQuery9_Issue(q,D3DISSUE_END));
        early+=IDirect3DQuery9_GetData(q,NULL,0,D3DGETDATA_FLUSH)==S_FALSE;
        DWORD c;
        CHECK(pixel_at(dev,small,3,3,&c));
        for (int i=0;i<2000 && (hr=IDirect3DQuery9_GetData(q,NULL,0,D3DGETDATA_FLUSH))==S_FALSE;i++) Sleep(1);
        CHECK(hr==S_OK);
    }
    printf("references: %d of 5 events were not there at once\n",early);
    // A short place gets the first bytes only.
    BYTE part[8];
    memset(part,0xa5,sizeof part);
    CHECK(IDirect3DQuery9_GetData(q,part,1,0)==S_OK && part[0]==1 && part[1]==0xa5);
    memset(part,0xa5,sizeof part);
    CHECK(IDirect3DQuery9_GetData(q,part,4,0)==S_OK && *(BOOL *)part==TRUE && part[4]==0xa5);
    CHECK(!IDirect3DQuery9_Release(q));
    // One that counts: it can begin again, and there is no answer while it runs.
    DWORD n=77;
    HR(IDirect3DDevice9_CreateQuery(dev,D3DQUERYTYPE_OCCLUSION,&q));
    HR(IDirect3DQuery9_Issue(q,D3DISSUE_BEGIN));
    CHECK(put(dev,AREA(0,0,8,8),0xff010203,1,1));
    REFUSED(IDirect3DQuery9_GetData(q,&n,4,D3DGETDATA_FLUSH));
    HR(IDirect3DQuery9_Issue(q,D3DISSUE_BEGIN));
    CHECK(put(dev,AREA(0,0,4,4),0xff010203,1,1));
    HR(IDirect3DQuery9_Issue(q,D3DISSUE_END));
    COUNTED(q,16);
    CHECK(!IDirect3DQuery9_Release(q));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(small));
    IDirect3DSurface9_Release(back);
    puts("PASS rules of queries");
    return 1;
}
