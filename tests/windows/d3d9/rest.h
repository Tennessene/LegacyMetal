// Repeated draws, private data and small calls. Included by probe.c.
static int copies_of_one(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const D3DVERTEXELEMENT9 parts[]={{0,0,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_POSITION,0},{1,0,D3DDECLTYPE_FLOAT2,0,D3DDECLUSAGE_TEXCOORD,0},
        {1,8,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_COLOR,0},D3DDECL_END()};
    const float corners[4][2]={{0,0},{8,0},{0,8},{8,8}};
    const struct { float x, y; DWORD color; } places[]={{4,4,0xffff0000},{20,12,0xff00ff00},{40,40,0xff0000ff},{52,8,0xffffff00}};
    const WORD list[]={0,1,2,2,1,3};
    const float scale[2][4]={{2.f/SIDE,-2.f/SIDE,0,0},{-1,1,0.5f,1}};
    IDirect3DVertexDeclaration9 *layout;
    IDirect3DVertexBuffer9 *shape, *each;
    IDirect3DIndexBuffer9 *indices;
    UINT often;
    void *p;
    HR(IDirect3DDevice9_CreateVertexDeclaration(dev,parts,&layout));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof corners,0,0,D3DPOOL_DEFAULT,&shape,NULL));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof places,0,0,D3DPOOL_DEFAULT,&each,NULL));
    HR(IDirect3DDevice9_CreateIndexBuffer(dev,sizeof list,0,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&indices,NULL));
    HR(IDirect3DVertexBuffer9_Lock(shape,0,0,&p,0)); memcpy(p,corners,sizeof corners); HR(IDirect3DVertexBuffer9_Unlock(shape));
    HR(IDirect3DVertexBuffer9_Lock(each,0,0,&p,0)); memcpy(p,places,sizeof places); HR(IDirect3DVertexBuffer9_Unlock(each));
    HR(IDirect3DIndexBuffer9_Lock(indices,0,0,&p,0)); memcpy(p,list,sizeof list); HR(IDirect3DIndexBuffer9_Unlock(indices));
    CHECK(use_vertex(dev,"vs_3_0\ndef c4, 0.5, 1, 0, 0\ndcl_position v0\ndcl_texcoord v1\ndcl_color v2\ndcl_position o0\ndcl_color o1\nadd r0, v0, v1\nmul r0.xy, r0, c0\nadd r0.xy, r0, c1\nmov r0.zw, c4.xyxy\nmov o0, r0\nmov o1, v2\n",NULL));
    CHECK(use_pixel(dev,"ps_3_0\ndcl_color v0\nmov oC0, v0\n",NULL));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,scale[0],2));
    HR(IDirect3DDevice9_SetVertexDeclaration(dev,layout));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,shape,0,8));
    HR(IDirect3DDevice9_SetStreamSource(dev,1,each,0,12));
    HR(IDirect3DDevice9_SetIndices(dev,indices));
    REFUSED(IDirect3DDevice9_SetStreamSourceFreq(dev,0,D3DSTREAMSOURCE_INSTANCEDATA|1));
    REFUSED(IDirect3DDevice9_SetStreamSourceFreq(dev,1,0));
    HR(IDirect3DDevice9_SetStreamSourceFreq(dev,0,D3DSTREAMSOURCE_INDEXEDDATA|3));
    HR(IDirect3DDevice9_SetStreamSourceFreq(dev,1,D3DSTREAMSOURCE_INSTANCEDATA|1));
    HR(IDirect3DDevice9_GetStreamSourceFreq(dev,0,&often));
    CHECK(often==(D3DSTREAMSOURCE_INDEXEDDATA|3));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawIndexedPrimitive(dev,D3DPT_TRIANGLELIST,0,0,4,0,2));
    for (int i=0;i<3;i++) paint(&want,AREA(places[i].x,places[i].y,places[i].x+8,places[i].y+8),places[i].color);
    MATCH(dev,target);
    HR(IDirect3DDevice9_SetStreamSourceFreq(dev,0,1));
    HR(IDirect3DDevice9_SetStreamSourceFreq(dev,1,1));
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    HR(IDirect3DDevice9_SetStreamSource(dev,1,NULL,0,0));
    HR(IDirect3DDevice9_SetIndices(dev,NULL));
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(!IDirect3DVertexDeclaration9_Release(layout) && !IDirect3DVertexBuffer9_Release(shape) && !IDirect3DVertexBuffer9_Release(each) &&
          !IDirect3DIndexBuffer9_Release(indices));
    // A texture stage can divide the coordinates of an old pixel shader.
    IDirect3DTexture9 *t;
    D3DLOCKED_RECT l;
    struct { float x, y, z, w; float u[4]; } v[4];
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    for (int y=0;y<4;y++) for (int x=0;x<4;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tile(x,y);
    HR(IDirect3DTexture9_UnlockRect(t,0));
    for (int i=0;i<4;i++) { v[i].x=i&1 ? 64 : 0; v[i].y=i&2 ? 64 : 0; v[i].z=0.5f; v[i].w=1; v[i].u[0]=0.75f; v[i].u[1]=1.25f; v[i].u[2]=0; v[i].u[3]=2; }
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZRHW|D3DFVF_TEX1|D3DFVF_TEXCOORDSIZE4(0)));
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_COUNT4|D3DTTFF_PROJECTED);
    CHECK(use_pixel(dev,"ps_1_1\ntex t0\nmov r0, t0\n",NULL) && wipe(dev,BLACK));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    SAYS("divided coordinate of an old shader",20,20,tile(1,2),~0u,1);
    STAGE(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(!IDirect3DTexture9_Release(t));
    if (project) CHECK(!failures);
    puts("PASS repeated draws and divided coordinates");
    return 1;
}
static int small_calls(IDirect3DDevice9 *dev) {
    static const GUID name={0x4c4d1234,1,2,{3,4,5,6,7,8,9,10}};
    IDirect3DSurface9 *s, *other;
    IDirect3DTexture9 *t;
    PALETTEENTRY in[256], out[256];
    D3DRASTER_STATUS line;
    BYTE text[8]="LegacyM", got[8]={0};
    IUnknown *object=NULL;
    DWORD size=4;
    UINT number;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,8,8,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&s,NULL));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,8,8,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&other,NULL));
    CHECK(IDirect3DSurface9_GetPrivateData(s,&name,got,&size)==D3DERR_NOTFOUND && IDirect3DSurface9_FreePrivateData(s,&name)==D3DERR_NOTFOUND);
    HR(IDirect3DSurface9_SetPrivateData(s,&name,text,8,0));
    size=4;
    CHECK(IDirect3DSurface9_GetPrivateData(s,&name,got,&size)==D3DERR_MOREDATA && size==8);
    HR(IDirect3DSurface9_GetPrivateData(s,&name,got,&size));
    CHECK(!memcmp(got,text,8));
    HR(IDirect3DSurface9_SetPrivateData(s,&name,other,sizeof other,D3DSPD_IUNKNOWN));
    CHECK(refs(other)==2);
    size=sizeof object;
    HR(IDirect3DSurface9_GetPrivateData(s,&name,&object,&size));
    CHECK(object==(IUnknown *)other && IUnknown_Release(object)==2);
    CHECK(!IDirect3DSurface9_Release(s) && !IDirect3DSurface9_Release(other)); // The first one let go of the second
    CHECK(texture(dev,4,1,D3DFMT_A8R8G8B8,&t));
    HR(IDirect3DTexture9_SetPrivateData(t,&name,text,8,0));
    HR(IDirect3DTexture9_FreePrivateData(t,&name));
    CHECK(!IDirect3DTexture9_Release(t));
    for (int i=0;i<256;i++) in[i]=(PALETTEENTRY){i,255-i,i/2,255};
    if (project) { // Wine keeps no palettes
        HR(IDirect3DDevice9_SetPaletteEntries(dev,3,in));
        HR(IDirect3DDevice9_GetPaletteEntries(dev,3,out));
        HR(IDirect3DDevice9_SetCurrentTexturePalette(dev,3));
        HR(IDirect3DDevice9_GetCurrentTexturePalette(dev,&number));
        CHECK(number==3 && !memcmp(in,out,sizeof in));
    }
    if (project) HR(IDirect3DDevice9_GetRasterStatus(dev,0,&line));
    HR(IDirect3DDevice9_SetNPatchMode(dev,0));
    puts("PASS private data, palettes and small calls");
    return 1;
}
