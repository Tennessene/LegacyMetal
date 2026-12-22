// Triangles and textures. Included by probe.c, which has the picture helpers.
typedef struct { float x, y, z, w; DWORD color; float u, v; } Vertex;
#define VERTEX (D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1)
enum { SIDE=64 };

// Two triangles as a strip that cover the pixels of a rectangle and a range of a texture.
static void quad(Vertex *v,RECT r,DWORD color,float u,float w) {
    for (int i=0;i<4;i++) v[i]=(Vertex){(float)(i&1 ? r.right : r.left),(float)(i&2 ? r.bottom : r.top),0.5f,1,color,i&1 ? u : 0,i&2 ? w : 0};
}
static int put(IDirect3DDevice9 *dev,RECT r,DWORD color,float u,float w) {
    Vertex v[4];
    quad(v,r,color,u,w);
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    return 1;
}
static int wipe(IDirect3DDevice9 *dev,DWORD color) {
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,color,1,0));
    blank(&want,SIDE,SIDE,color);
    return 1;
}
#define STATE(s,v) HR(IDirect3DDevice9_SetRenderState(dev,s,v))
#define STAGE(n,s,v) HR(IDirect3DDevice9_SetTextureStageState(dev,n,s,v))
#define SAMPLER(s,v) HR(IDirect3DDevice9_SetSamplerState(dev,0,s,v))

static int primitives(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const DWORD color=0x80c86432;
    const RECT area={10,12,40,30};
    Vertex v[6], fan[4];
    WORD list[]={9,9,0,1,2,2,1,3}, round[]={0,1,3,2};
    DWORD wide[]={0,1,2,2,1,3};
    IDirect3DVertexBuffer9 *buffer, *same;
    IDirect3DIndexBuffer9 *indices, *wider;
    UINT offset, stride;
    void *p;
    quad(v,area,color,1,1);
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,32+sizeof v,D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&buffer,NULL));
    HR(IDirect3DDevice9_CreateIndexBuffer(dev,sizeof list,0,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&indices,NULL));
    HR(IDirect3DDevice9_CreateIndexBuffer(dev,sizeof wide,0,D3DFMT_INDEX32,D3DPOOL_MANAGED,&wider,NULL));
    HR(IDirect3DVertexBuffer9_Lock(buffer,32+sizeof *v,4*sizeof *v,&p,0)); // One vertex and 32 bytes to skip
    memcpy(p,v,4*sizeof *v);
    HR(IDirect3DVertexBuffer9_Unlock(buffer));
    HR(IDirect3DIndexBuffer9_Lock(indices,0,0,&p,0));
    memcpy(p,list,sizeof list);
    HR(IDirect3DIndexBuffer9_Unlock(indices));
    HR(IDirect3DIndexBuffer9_Lock(wider,0,0,&p,0));
    memcpy(p,wide,sizeof wide);
    HR(IDirect3DIndexBuffer9_Unlock(wider));
    REFUSED(IDirect3DVertexBuffer9_Lock(buffer,33+sizeof v,0,&p,0));
    for (int i=0;i<4;i++) fan[i]=v[round[i]];
    for (int kind=0;kind<8;kind++) {
        CHECK(wipe(dev,0xff101820));
        HR(IDirect3DDevice9_SetStreamSource(dev,0,buffer,32,sizeof *v));
        HR(IDirect3DDevice9_SetIndices(dev,kind==4 ? wider : indices));
        switch (kind) {
            case 0: HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,1,2)); break;
            case 1: HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v)); break;
            case 2: HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLEFAN,2,fan,sizeof *v)); break;
            case 3: HR(IDirect3DDevice9_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,1,0,4,2,2)); break;
            case 4: HR(IDirect3DDevice9_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,1,0,4,0,2)); break;
            case 5: HR(IDirect3DDevice9_DrawIndexedPrimitiveUP(dev,D3DPT_TRIANGLELIST,0,4,2,list+2,D3DFMT_INDEX16,v,sizeof *v)); break;
            case 6: HR(IDirect3DDevice9_DrawIndexedPrimitiveUP(dev,D3DPT_TRIANGLELIST,0,4,2,wide,D3DFMT_INDEX32,v,sizeof *v)); break;
            case 7: HR(IDirect3DDevice9_DrawIndexedPrimitiveUP(dev,D3DPT_TRIANGLEFAN,0,4,2,round,D3DFMT_INDEX16,v,sizeof *v)); break;
        }
        paint(&want,area,color);
        if (!matches(dev,target,__LINE__)) { printf("primitive kind %d\n",kind); return 0; }
    }
    // Drawing from program memory clears the first stream.
    HR(IDirect3DDevice9_GetStreamSource(dev,0,&same,&offset,&stride));
    CHECK(!same);
    HR(IDirect3DDevice9_SetStreamSource(dev,0,buffer,32,sizeof *v));
    CHECK(refs(buffer)==1); // The device's own hold does not count
    // The winding decides which side is culled. The strip starts clockwise.
    STATE(D3DRS_CULLMODE,D3DCULL_CW);
    CHECK(wipe(dev,0xff000000) && put(dev,area,color,1,1));
    MATCH(dev,target);
    STATE(D3DRS_CULLMODE,D3DCULL_CCW);
    CHECK(put(dev,area,color,1,1));
    paint(&want,area,color);
    MATCH(dev,target);
    // One vertex decides the color of a flat triangle, for lists and fans alike.
    for (int i=0;i<4;i++) fan[i].color=v[i].color=0xff000000|0x3f<<i*5;
    STATE(D3DRS_SHADEMODE,D3DSHADE_FLAT);
    CHECK(wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
    IDirect3DSurface9 *copy;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    DWORD flat=((DWORD *)((BYTE *)l.pBits+14*l.Pitch))[12];
    HR(IDirect3DSurface9_UnlockRect(copy));
    CHECK(flat==v[0].color);
    CHECK(wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLEFAN,2,fan,sizeof *v));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    flat=((DWORD *)((BYTE *)l.pBits+14*l.Pitch))[36];
    HR(IDirect3DSurface9_UnlockRect(copy));
    printf("flat fan color %08lx of %08lx %08lx %08lx\n",flat,fan[0].color,fan[1].color,fan[2].color);
    CHECK(flat==fan[1].color);
    STATE(D3DRS_SHADEMODE,D3DSHADE_GOURAUD);
    CHECK(!IDirect3DSurface9_Release(copy) && !IDirect3DVertexBuffer9_Release(buffer));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    CHECK(!IDirect3DIndexBuffer9_Release(indices) && !IDirect3DIndexBuffer9_Release(wider));
    puts("PASS strips, lists, fans, indices, culling and flat colors");
    return 1;
}

// A triangle with three colors, against the same sums done here.
static int smooth(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    Vertex v[3]={{5.3f,4.2f,0,1,0xffff0000,0,0},{58.6f,20.4f,0,1,0xff00ff00,0,0},{17.1f,55.7f,0,1,0xff0000ff,0,0}};
    IDirect3DSurface9 *copy;
    D3DLOCKED_RECT l;
    int covered=0, worst=0;
    CHECK(wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    double all=(v[1].x-v[0].x)*(v[2].y-v[0].y)-(v[2].x-v[0].x)*(v[1].y-v[0].y);
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        double part[3], least=1;
        for (int i=0;i<3;i++) {
            Vertex *a=v+(i+1)%3, *b=v+(i+2)%3;
            part[i]=((b->x-a->x)*(y-a->y)-(x-a->x)*(b->y-a->y))/all;
            if (part[i]<least) least=part[i];
        }
        DWORD got=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x];
        if (least>-0.001 && least<0.001) continue; // Too close to an edge to call
        if (least<0) {
            if (got!=0xff000000) { printf("FAIL drawn outside at %d,%d\n",x,y); return 0; }
            continue;
        }
        covered++;
        for (int i=0;i<3;i++) worst=max(worst,abs((int)(got>>(16-8*i)&255)-(int)(part[i]*255+0.5)));
        if (got>>24!=255) worst=255;
    }
    HR(IDirect3DSurface9_UnlockRect(copy));
    CHECK(!IDirect3DSurface9_Release(copy));
    printf("smooth triangle %d pixels, largest difference %d\n",covered,worst);
    CHECK(covered>1000 && worst<=2+!project);
    puts("PASS smooth colors");
    return 1;
}

// World, view and projection place a quad on known pixels, through a declaration with two streams.
static int transforms(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const D3DVERTEXELEMENT9 layout[]={{0,4,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{1,0,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},D3DDECL_END()};
    const float places[]={9,0,0,2, 9,1,0,2, 9,0,1,2, 9,1,1,2};
    DWORD colors[]={0xff4080c0,0xff4080c0,0xff4080c0,0xff4080c0}, fvf;
    D3DVERTEXELEMENT9 back[8];
    UINT count=0;
    IDirect3DVertexDeclaration9 *made, *got;
    IDirect3DVertexBuffer9 *a, *b;
    void *p;
    // Rows as Direct3D has them. World scales, view moves, projection maps pixels to the clip space.
    D3DMATRIX world={{{20,0,0,0, 0,10,0,0, 0,0,1,0, 0,0,0,1}}}, view={{{1,0,0,0, 0,1,0,0, 0,0,1,0, 6,8,0,1}}};
    D3DMATRIX projection={{{2.f/SIDE,0,0,0, 0,-2.f/SIDE,0,0, 0,0,0.25f,0, -1,1,0,1}}}, read;
    HR(IDirect3DDevice9_CreateVertexDeclaration(dev,layout,&made));
    HR(IDirect3DVertexDeclaration9_GetDeclaration(made,back,&count));
    CHECK(count==3 && !memcmp(back,layout,sizeof layout));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof places,0,0,D3DPOOL_MANAGED,&a,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof colors,0,0,D3DPOOL_MANAGED,&b,NULL));
    HR(IDirect3DVertexBuffer9_Lock(a,0,0,&p,0));
    memcpy(p,places,sizeof places);
    HR(IDirect3DVertexBuffer9_Unlock(a));
    HR(IDirect3DVertexBuffer9_Lock(b,0,0,&p,0));
    memcpy(p,colors,sizeof colors);
    HR(IDirect3DVertexBuffer9_Unlock(b));
    HR(IDirect3DDevice9_SetVertexDeclaration(dev,made));
    HR(IDirect3DDevice9_GetVertexDeclaration(dev,&got));
    CHECK(got==made && IDirect3DVertexDeclaration9_Release(got)==1);
    HR(IDirect3DDevice9_GetFVF(dev,&fvf));
    CHECK(!fvf);
    HR(IDirect3DDevice9_SetStreamSource(dev,0,a,0,16));
    HR(IDirect3DDevice9_SetStreamSource(dev,1,b,0,4));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_WORLD,&world));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_VIEW,&view));
    HR(IDirect3DDevice9_SetTransform(dev,D3DTS_PROJECTION,&projection));
    HR(IDirect3DDevice9_GetTransform(dev,D3DTS_VIEW,&read));
    CHECK(!memcmp(&read,&view,sizeof read));
    STATE(D3DRS_LIGHTING,FALSE);
    CHECK(wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
    paint(&want,AREA(6,8,26,18),0xff4080c0);
    MATCH(dev,target);
    // A viewport of half the size halves the quad and moves it.
    D3DVIEWPORT9 half={16,32,32,32,0,1}, whole={0,0,SIDE,SIDE,0,1};
    HR(IDirect3DDevice9_SetViewport(dev,&half));
    HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
    paint(&want,AREA(19,36,29,41),0xff4080c0);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetViewport(dev,&whole));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    HR(IDirect3DDevice9_SetStreamSource(dev,1,NULL,0,0));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    HR(IDirect3DDevice9_GetFVF(dev,&fvf));
    CHECK(fvf==VERTEX);
    CHECK(!IDirect3DVertexDeclaration9_Release(made) && !IDirect3DVertexBuffer9_Release(a) && !IDirect3DVertexBuffer9_Release(b));
    puts("PASS transforms, viewport, declarations and two streams");
    return 1;
}

static int texture(IDirect3DDevice9 *dev,UINT size,UINT levels,D3DFORMAT format,IDirect3DTexture9 **out) {
    HR(IDirect3DDevice9_CreateTexture(dev,size,size,levels,0,format,D3DPOOL_MANAGED,out,NULL));
    return 1;
}
static int textures(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const struct { D3DFORMAT format; DWORD raw[2], shown[2]; } kinds[]={
        {D3DFMT_A8R8G8B8,{0x80402010,0xff0000ff},{0x80402010,0xff0000ff}},
        {D3DFMT_X8R8G8B8,{0x00402010,0x7f0000ff},{0xff402010,0xff0000ff}},
        {D3DFMT_R5G6B5,{0xf800,0x07ff},{0xffff0000,0xff00ffff}},
        {D3DFMT_X1R5G5B5,{0x7c00,0x801f},{0xffff0000,0xff0000ff}},
        {D3DFMT_A1R5G5B5,{0x7c00,0x801f},{0x00ff0000,0xff0000ff}},
        {D3DFMT_A4R4G4B4,{0x8f42,0xf00f},{0x88ff4422,0xff0000ff}},
        {D3DFMT_X4R4G4B4,{0x8f42,0x000f},{0xffff4422,0xff0000ff}},
        {D3DFMT_A8,{0x40,0xc0},{0x40000000,0xc0000000}},
        {D3DFMT_L8,{0x40,0xc0},{0xff404040,0xffc0c0c0}},
        {D3DFMT_A8L8,{0x8040,0x30c0},{0x80404040,0x30c0c0c0}},
    };
    IDirect3DTexture9 *t, *bound;
    IDirect3DSurface9 *level;
    D3DLOCKED_RECT l;
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    for (int k=0;k<10;k++) {
        const int bytes=k<2 ? 4 : k==7 || k==8 ? 1 : 2;
        CHECK(texture(dev,16,1,kinds[k].format,&t));
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
        for (int y=0;y<16;y++) for (int x=0;x<16;x++) memcpy((BYTE *)l.pBits+y*l.Pitch+x*bytes,&kinds[k].raw[(x+y*y)%3==0],bytes);
        HR(IDirect3DTexture9_UnlockRect(t,0));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        CHECK(refs(t)==1);
        CHECK(wipe(dev,0xff123456) && put(dev,AREA(5,7,21,23),0xffffffff,1,1));
        for (int y=0;y<16;y++) for (int x=0;x<16;x++) want.pixels[(y+7)*SIDE+x+5]=kinds[k].shown[(x+y*y)%3==0];
        if (!matches(dev,target,__LINE__)) { printf("texture format %d\n",kinds[k].format); return 0; }
        // Still bound when the program lets go of it.
        CHECK(!IDirect3DTexture9_Release(t));
        CHECK(put(dev,AREA(30,7,46,23),0xffffffff,1,1));
        for (int y=0;y<16;y++) for (int x=0;x<16;x++) want.pixels[(y+7)*SIDE+x+30]=kinds[k].shown[(x+y*y)%3==0];
        MATCH(dev,target);
    }
    // Compressed blocks of one color each. The two-bit indices are all zero, the first color.
    static const D3DFORMAT packed[]={D3DFMT_DXT1,D3DFMT_DXT3,D3DFMT_DXT5};
    for (int k=0;k<3;k++) {
        static const WORD ends[]={0xf800,0x07e0,0x001f,0xffff};
        static const DWORD shown[]={0xffff0000,0xff00ff00,0xff0000ff,0xffffffff};
        CHECK(texture(dev,8,0,packed[k],&t));
        CHECK(IDirect3DTexture9_GetLevelCount(t)==4);
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
        CHECK(l.Pitch==(k ? 32 : 16));
        for (int b=0;b<4;b++) {
            BYTE *at=(BYTE *)l.pBits+b/2*l.Pitch+b%2*(k ? 16 : 8);
            if (k) { memset(at,k==1 ? 0xff : 0,8); if (k==2) at[0]=0xff; at+=8; }
            memset(at,0,8);
            memcpy(at,&ends[b],2);
        }
        HR(IDirect3DTexture9_UnlockRect(t,0));
        HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
        CHECK(wipe(dev,0xff123456) && put(dev,AREA(4,4,12,12),0xffffffff,1,1));
        for (int b=0;b<4;b++) paint(&want,AREA(4+b%2*4,4+b/2*4,8+b%2*4,8+b/2*4),shown[b]);
        MATCH(dev,target);
        CHECK(!IDirect3DTexture9_Release(t));
    }
    // Every level has its own color. Drawing smaller picks the matching one.
    CHECK(texture(dev,16,0,D3DFMT_A8R8G8B8,&t));
    CHECK(IDirect3DTexture9_GetLevelCount(t)==5);
    static const DWORD tints[]={0xff800000,0xff008000,0xff000080,0xff808000,0xff008080};
    for (int i=0;i<5;i++) {
        D3DSURFACE_DESC d;
        HR(IDirect3DTexture9_GetLevelDesc(t,i,&d));
        CHECK(d.Width==16u>>i && d.Height==16u>>i);
        HR(IDirect3DTexture9_GetSurfaceLevel(t,i,&level));
        CHECK(refs(t)==2); // A level shares the references of its texture
        HR(IDirect3DSurface9_GetContainer(level,&IID_IDirect3DTexture9,(void **)&bound));
        CHECK(bound==t && IDirect3DTexture9_Release(bound)==2);
        HR(IDirect3DSurface9_LockRect(level,&l,NULL,0));
        for (UINT y=0;y<d.Height;y++) for (UINT x=0;x<d.Width;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tints[i];
        HR(IDirect3DSurface9_UnlockRect(level));
        CHECK(IDirect3DSurface9_Release(level)==1);
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    HR(IDirect3DDevice9_GetTexture(dev,0,(IDirect3DBaseTexture9 **)&bound));
    CHECK(bound==t && IDirect3DTexture9_Release(bound)==1);
    CHECK(wipe(dev,0xff000000));
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_POINT);
    for (int i=0;i<4;i++) CHECK(put(dev,AREA(i*16,0,i*16+(16>>i),16>>i),0xffffffff,1,1));
    for (int i=0;i<4;i++) paint(&want,AREA(i*16,0,i*16+(16>>i),16>>i),tints[i]);
    SAMPLER(D3DSAMP_MAXMIPLEVEL,2);
    CHECK(put(dev,AREA(0,20,16,36),0xffffffff,1,1));
    paint(&want,AREA(0,20,16,36),tints[2]);
    SAMPLER(D3DSAMP_MAXMIPLEVEL,0);
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_NONE);
    CHECK(put(dev,AREA(20,20,24,24),0xffffffff,1,1));
    paint(&want,AREA(20,20,24,24),tints[0]);
    MATCH(dev,target);
    // Part of a level changes and the rest stays.
    HR(IDirect3DTexture9_LockRect(t,0,&l,&AREA(3,5,7,6),0));
    for (int x=0;x<4;x++) ((DWORD *)l.pBits)[x]=0xffabcdef;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    CHECK(put(dev,AREA(40,40,56,56),0xffffffff,1,1));
    paint(&want,AREA(40,40,56,56),tints[0]);
    paint(&want,AREA(43,45,47,46),0xffabcdef);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));

    // Addresses outside the texture. Two texels, drawn from 0 to 3 times their size.
    CHECK(texture(dev,2,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<2;y++) { ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[0]=0xffff0000; ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[1]=0xff00ff00; }
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    static const char *const rows[]={"RGRGRG","RGGRRG","RGGGGG"};
    CHECK(wipe(dev,0xff000000));
    for (int m=0;m<3;m++) {
        SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP+m);
        CHECK(put(dev,AREA(8,m*10,14,m*10+4),0xffffffff,3,1));
        for (int x=0;x<6;x++) paint(&want,AREA(8+x,m*10,9+x,m*10+4),rows[m][x]=='R' ? 0xffff0000 : 0xff00ff00);
    }
    SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    puts("PASS thirteen texture formats, levels, partial locks and addressing");
    return 1;
}

static int near_color(DWORD a,DWORD b,int limit) {
    for (int i=0;i<32;i+=8) if (abs((int)(a>>i&255)-(int)(b>>i&255))>limit) return 0;
    return 1;
}
static int sample(IDirect3DDevice9 *dev,IDirect3DSurface9 *target,DWORD *out) {
    IDirect3DSurface9 *copy;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    *out=((DWORD *)((BYTE *)l.pBits+20*l.Pitch))[20];
    HR(IDirect3DSurface9_UnlockRect(copy));
    IDirect3DSurface9_Release(copy);
    return 1;
}
// Texel 80c04020, diffuse 40804060, factor c0204080. Expected colors worked out by hand.
static int stages(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const struct { const char *name; DWORD op, a, b, c, alpha, expected; } cases[]={
        {"modulate",D3DTOP_MODULATE,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_MODULATE,0x2060100c},
        {"modulate2x",D3DTOP_MODULATE2X,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80c02018},
        {"modulate4x",D3DTOP_MODULATE4X,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG2,0x40ff4030},
        {"add",D3DTOP_ADD,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_ADD,0xc0ff8080},
        {"signed",D3DTOP_ADDSIGNED,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80c00000},
        {"signed2x",D3DTOP_ADDSIGNED2X,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80ff0000},
        {"subtract",D3DTOP_SUBTRACT,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SUBTRACT,0x40400000},
        {"smooth",D3DTOP_ADDSMOOTH,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80e07074},
        {"diffuse alpha",D3DTOP_BLENDDIFFUSEALPHA,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80904050},
        {"texture alpha",D3DTOP_BLENDTEXTUREALPHA,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80a04040},
        {"factor alpha",D3DTOP_BLENDFACTORALPHA,D3DTA_TEXTURE,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG1,0x80b04030},
        {"factor",D3DTOP_SELECTARG1,D3DTA_TFACTOR,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG2,0x40204080},
        {"complement",D3DTOP_SELECTARG1,D3DTA_TEXTURE|D3DTA_COMPLEMENT,D3DTA_DIFFUSE,0,D3DTOP_SELECTARG2,0x403fbfdf},
        {"replicate",D3DTOP_SELECTARG2,D3DTA_TEXTURE,D3DTA_TFACTOR|D3DTA_ALPHAREPLICATE,0,D3DTOP_SELECTARG1,0x80c0c0c0},
        {"multiply add",D3DTOP_MULTIPLYADD,D3DTA_TEXTURE,D3DTA_DIFFUSE,D3DTA_TFACTOR,D3DTOP_SELECTARG1,0x8080508c},
        {"lerp",D3DTOP_LERP,D3DTA_TEXTURE,D3DTA_DIFFUSE,D3DTA_TFACTOR,D3DTOP_SELECTARG1,0x80884040},
    };
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    DWORD got;
    CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    *(DWORD *)l.pBits=0x80c04020;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STATE(D3DRS_TEXTUREFACTOR,0xc0204080);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    for (int i=0;i<16;i++) {
        STAGE(0,D3DTSS_COLOROP,cases[i].op);
        STAGE(0,D3DTSS_COLORARG1,cases[i].a);
        STAGE(0,D3DTSS_COLORARG2,cases[i].b);
        STAGE(0,D3DTSS_COLORARG0,cases[i].c);
        STAGE(0,D3DTSS_ALPHAOP,cases[i].alpha);
        CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0x40804060,1,1) && sample(dev,target,&got));
        if (!near_color(got,cases[i].expected,2)) { printf("FAIL stage %s is %08lx not %08lx\n",cases[i].name,got,cases[i].expected); return 0; }
    }
    // Two stages. The second doubles what the first made.
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_ADD);
    STAGE(1,D3DTSS_COLORARG1,D3DTA_CURRENT);
    STAGE(1,D3DTSS_COLORARG2,D3DTA_CURRENT);
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0x40804060,1,1) && sample(dev,target,&got));
    CHECK(near_color(got&0xffffff,0xc02018,2));
    STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    // Without a texture the diffuse color passes through, which plain colored triangles rely on.
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0x40804060,1,1) && sample(dev,target,&got));
    CHECK(near_color(got,0x40804060,0));
    CHECK(!IDirect3DTexture9_Release(t));
    puts("PASS sixteen texture operations, two stages and no texture");
    return 1;
}

static int output(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const RECT area={10,10,30,30};
    DWORD got;
    STATE(D3DRS_ALPHABLENDENABLE,TRUE);
    static const struct { DWORD from, to, op, expected; } blends[]={
        {D3DBLEND_SRCALPHA,D3DBLEND_INVSRCALPHA,D3DBLENDOP_ADD,0xa0603050}, // Alpha is blended too
        {D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_ADD,0xffc060a0},
        {D3DBLEND_ZERO,D3DBLEND_SRCCOLOR,D3DBLENDOP_ADD,0x60200818},
        {D3DBLEND_DESTCOLOR,D3DBLEND_ZERO,D3DBLENDOP_ADD,0x60200818},
        {D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_SUBTRACT,0x00402000},
        {D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_REVSUBTRACT,0x40000020},
        {D3DBLEND_ONE,D3DBLEND_ONE,D3DBLENDOP_MAX,0xc0804060},
    };
    for (int i=0;i<7;i++) {
        STATE(D3DRS_SRCBLEND,blends[i].from);
        STATE(D3DRS_DESTBLEND,blends[i].to);
        STATE(D3DRS_BLENDOP,blends[i].op);
        CHECK(wipe(dev,0xc0402060) && put(dev,area,0x80804040,1,1) && sample(dev,target,&got));
        if (!near_color(got,blends[i].expected,2)) { printf("FAIL blend %d is %08lx not %08lx\n",i,got,blends[i].expected); return 0; }
    }
    STATE(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    STATE(D3DRS_ALPHABLENDENABLE,FALSE);
    // Alpha test against 0x80 with an equal, a smaller and a larger value.
    STATE(D3DRS_ALPHATESTENABLE,TRUE);
    STATE(D3DRS_ALPHAREF,0x80);
    CHECK(wipe(dev,0xff000000));
    for (int f=D3DCMP_NEVER;f<=D3DCMP_ALWAYS;f++) for (int i=0;i<3;i++) {
        const DWORD color=0x7f0a1428u+i*0x01000000u;
        const RECT r={f*7,i*8,f*7+5,i*8+5};
        STATE(D3DRS_ALPHAFUNC,f);
        CHECK(put(dev,r,color,1,1));
        // Bits of the function are less, equal and greater, in that order.
        if ((f-1)>>i&1) paint(&want,r,color);
    }
    STATE(D3DRS_ALPHATESTENABLE,FALSE);
    MATCH(dev,target);
    STATE(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_BLUE);
    CHECK(wipe(dev,0xff000000)); // Clears ignore the mask
    CHECK(put(dev,area,0x12345678,1,1));
    paint(&want,area,0xff340078);
    STATE(D3DRS_COLORWRITEENABLE,15);
    RECT cut={20,0,25,64};
    HR(IDirect3DDevice9_SetScissorRect(dev,&cut));
    STATE(D3DRS_SCISSORTESTENABLE,TRUE);
    CHECK(put(dev,AREA(10,40,30,50),0xff778899,1,1));
    paint(&want,AREA(20,40,25,50),0xff778899);
    STATE(D3DRS_SCISSORTESTENABLE,FALSE);
    MATCH(dev,target);
    puts("PASS blending, alpha test, color mask and scissor");
    return 1;
}

// Many small batches through one dynamic buffer, as games draw text and particles.
static int dynamic(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    enum { ROOM=16 };
    IDirect3DVertexBuffer9 *buffer;
    IDirect3DTexture9 *t, *memory;
    D3DLOCKED_RECT l;
    Vertex *p;
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,ROOM*4*sizeof *p,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,VERTEX,D3DPOOL_DEFAULT,&buffer,NULL));
    CHECK(wipe(dev,0xff000000));
    for (int i=0;i<256;i++) {
        const RECT r={i%16*4,i/16*4,i%16*4+4,i/16*4+4};
        const DWORD color=0xff000000|i*0x010203;
        const int slot=i%ROOM;
        HR(IDirect3DVertexBuffer9_Lock(buffer,slot*4*sizeof *p,4*sizeof *p,(void **)&p,slot ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD));
        quad(p,r,color,1,1);
        HR(IDirect3DVertexBuffer9_Unlock(buffer));
        HR(IDirect3DDevice9_SetStreamSource(dev,0,buffer,0,sizeof *p));
        HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,slot*4,2));
        paint(&want,r,color);
    }
    MATCH(dev,target);
    // A plain lock between draws must not change what was already drawn.
    CHECK(wipe(dev,0xff000000));
    for (int i=0;i<32;i++) {
        const RECT r={i*2,i,i*2+2,i+9};
        HR(IDirect3DVertexBuffer9_Lock(buffer,0,4*sizeof *p,(void **)&p,0));
        quad(p,r,0xff000000|i*0x070503,1,1);
        HR(IDirect3DVertexBuffer9_Unlock(buffer));
        HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
        paint(&want,r,0xff000000|i*0x070503);
    }
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    CHECK(!IDirect3DVertexBuffer9_Release(buffer));

    // The same for a texture, and a copy from system memory into video memory.
    HR(IDirect3DDevice9_CreateTexture(dev,4,4,1,D3DUSAGE_DYNAMIC,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(wipe(dev,0xff000000));
    for (int i=0;i<16;i++) {
        HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,D3DLOCK_DISCARD));
        for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=i*0x0f0a05;
        HR(IDirect3DTexture9_UnlockRect(t,0));
        CHECK(put(dev,AREA(i*4,8,i*4+4,12),0xffffffff,1,1));
        paint(&want,AREA(i*4,8,i*4+4,12),0xff000000|i*0x0f0a05);
    }
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,8,8,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
    HR(IDirect3DTexture9_LockRect(memory,0,&l,NULL,0));
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=mark(x,y);
    HR(IDirect3DTexture9_UnlockRect(memory,0));
    REFUSED(IDirect3DTexture9_LockRect(t,0,&l,NULL,0)); // Only dynamic ones can be locked in video memory
    HR(IDirect3DDevice9_UpdateTexture(dev,(IDirect3DBaseTexture9 *)memory,(IDirect3DBaseTexture9 *)t));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(put(dev,AREA(20,30,28,38),0xffffffff,1,1));
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) want.pixels[(y+30)*SIDE+x+20]=mark(x,y);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t) && !IDirect3DTexture9_Release(memory));
    puts("PASS dynamic buffers and textures between draws");
    return 1;
}

// Draw into a texture, then use it.
static int into_texture(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DTexture9 *t;
    IDirect3DSurface9 *level;
    HR(IDirect3DDevice9_CreateTexture(dev,32,32,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
    HR(IDirect3DTexture9_GetSurfaceLevel(t,0,&level));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,level));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff203040,1,0));
    CHECK(put(dev,AREA(4,6,20,12),0xffe0c0a0,1,1));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(wipe(dev,0xff000000) && put(dev,AREA(10,20,42,52),0xffffffff,1,1));
    paint(&want,AREA(10,20,42,52),0xff203040);
    paint(&want,AREA(14,26,30,32),0xffe0c0a0);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(IDirect3DSurface9_Release(level)==1 && !IDirect3DTexture9_Release(t));
    puts("PASS drawing into a texture");
    return 1;
}

static int draws(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    REFUSED(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLELIST,0,1)); // No vertex format yet
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(primitives(dev,target) && smooth(dev,target) && transforms(dev,target) && textures(dev,target) && stages(dev,target));
    CHECK(output(dev,target) && dynamic(dev,target) && into_texture(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DSurface9_Release(back));
    // A moving textured triangle on screen.
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    CHECK(texture(dev,8,1,D3DFMT_X8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<8;y++) for (int x=0;x<8;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=(x^y)&1 ? 0xffffff : 0x2060a0;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    for (int i=0;i<10;i++) {
        Vertex v[3]={{160.f+i*4,20,0,1,0xffff8080,0.5f,0},{280,200.f-i*3,0,1,0xff80ff80,1,1},{40.f+i*2,200,0,1,0xff8080ff,0,1}};
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff202020,1,0));
        HR(IDirect3DDevice9_BeginScene(dev));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
        HR(IDirect3DDevice9_EndScene(dev));
        HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
        presents++;
        pump(0);
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    puts("PASS textured triangle on screen");
    return 1;
}
