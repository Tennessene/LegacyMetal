// Patterns, spans, picking, and drawing on surfaces with a palette or three bytes for a pixel. Included by probe.c.
static HRESULT stated(IDirect3DDevice2 *dev,DWORD s,DWORD v) { return IDirect3DDevice2_SetRenderState(dev,s,v); }
static IDirect3DDevice2 *device2(IDirectDrawSurface *on,IDirect3DViewport2 **view) {
    IDirect3DDevice2 *dev=NULL;
    D3DVIEWPORT2 box={.dwSize=sizeof box,.dwWidth=W,.dwHeight=H,.dvClipX=-1,.dvClipY=1,.dvClipWidth=2,.dvClipHeight=2,.dvMaxZ=1};
    HRESULT hr=IDirect3D2_CreateDevice(d2,&IID_IDirect3DRGBDevice,on,&dev);
    if (FAILED(hr)) { printf("a device gives %08lx\n",hr); return NULL; }
    if (FAILED(IDirect3D2_CreateViewport(d2,view,NULL)) || FAILED(IDirect3DDevice2_AddViewport(dev,*view)) || FAILED(IDirect3DViewport2_SetViewport2(*view,&box)) ||
        FAILED(IDirect3DDevice2_SetCurrentViewport(dev,*view))) return NULL;
    stated(dev,D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    stated(dev,D3DRENDERSTATE_ZENABLE,FALSE);
    return dev;
}
static int square2(IDirect3DDevice2 *dev,float l,float t,float r,float b,DWORD c) {
    D3DTLVERTEX v[4];
    quad(v,l,t,r,b,0.5f,c);
    HR(IDirect3DDevice2_BeginScene(dev));
    HR(IDirect3DDevice2_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,D3DVT_TLVERTEX,v,4,0));
    HR(IDirect3DDevice2_EndScene(dev));
    return 1;
}
static int patterns(void) {
    IDirect3DViewport2 *view;
    IDirect3DDevice2 *dev=device2(target,&view);
    CHECK(dev);
    CHECK(square2(dev,0,0,W,H,0xff000000));
    // The left half of every row, and only the first two rows
    int refused=0;
    for (int i=0;i<32;i++) refused+=FAILED(stated(dev,D3DRENDERSTATE_STIPPLEPATTERN00+i,i<2 ? 0xffff0000 : 0));
    EXPECT(!refused);
    HR(stated(dev,D3DRENDERSTATE_STIPPLEENABLE,TRUE));
    CHECK(square2(dev,0,0,W,H,0xffff8000));
    HR(stated(dev,D3DRENDERSTATE_STIPPLEENABLE,FALSE));
    SHOWS("inside the pattern",3,0,0xff8000);
    SHOWS("its last pixel",15,1,0xff8000);
    SHOWS("the pixel after it",16,1,0);
    SHOWS("the row after it",3,2,0);
    SHOWS("the pattern again",35,33,0xff8000);
    CHECK(square2(dev,0,0,8,8,0xff00ff00));
    SHOWS("without the pattern",5,5,0x00ff00);
    // As many pixels as alpha says
    CHECK(square2(dev,0,0,W,H,0xff000000));
    HR(stated(dev,D3DRENDERSTATE_STIPPLEDALPHA,TRUE));
    CHECK(square2(dev,0,0,16,16,0x80ffffff));
    CHECK(square2(dev,16,0,32,16,0x40ffffff));
    CHECK(square2(dev,32,0,48,16,0xffffffff));
    CHECK(square2(dev,48,0,64,16,0x00ffffff));
    HR(stated(dev,D3DRENDERSTATE_STIPPLEDALPHA,FALSE));
    int n[4]={0};
    for (int i=0;i<4;i++) for (int y=0;y<16;y++) for (int x=0;x<16;x++) n[i]+=read_at(i*16+x,y)!=0;
    printf("references: pixels for half, a quarter, full and no alpha %d %d %d %d of 256\n",n[0],n[1],n[2],n[3]);
    EXPECT(n[0]==128 && n[1]==64 && n[2]==256 && n[3]==0);
    IDirect3DViewport2_Release(view);
    IDirect3DDevice2_Release(dev);
    puts("PASS patterns for triangles and for alpha");
    return 1;
}
// A picture of depths that every clear of the depth buffer copies: near on the left, far on the right, and only
// for the upper half of the target
static int backdrop(void) {
    IDirect3DViewport2 *view;
    IDirect3DDevice2 *dev=device2(target,&view);
    IDirectDrawSurface *depths=surface(DDSCAPS_ZBUFFER,W,H/2,NULL,16), *wide=surface(DDSCAPS_ZBUFFER,W,H,NULL,32), *got=NULL;
    CHECK(dev && depths && wide);
    DDSURFACEDESC d={.dwSize=sizeof d};
    HR(IDirectDrawSurface_Lock(depths,NULL,&d,DDLOCK_WAIT,NULL));
    for (DWORD y=0;y<H/2;y++) for (int x=0;x<W;x++) ((WORD *)((BYTE *)d.lpSurface+y*d.lPitch))[x]=(WORD)(x<W/2 ? 0x4000 : 0xc000);
    HR(IDirectDrawSurface_Unlock(depths,NULL));
    WINBOOL valid=TRUE;
    HR(IDirect3DViewport2_GetBackgroundDepth(view,&got,&valid));
    EXPECT(!valid && !got);
    got=NULL;
    if (project) CHECK(IDirect3DViewport2_SetBackgroundDepth(view,wide)==DDERR_INVALIDPARAMS);
    HR(IDirect3DViewport2_SetBackgroundDepth(view,depths));
    HR(IDirect3DViewport2_GetBackgroundDepth(view,&got,&valid));
    EXPECT(valid && got==depths);
    if (got) IDirectDrawSurface_Release(got);
    HR(stated(dev,D3DRENDERSTATE_ZENABLE,FALSE));
    CHECK(square2(dev,0,0,W,H,0xff000000));
    HR(stated(dev,D3DRENDERSTATE_ZENABLE,TRUE));
    HR(stated(dev,D3DRENDERSTATE_ZWRITEENABLE,FALSE));
    HR(stated(dev,D3DRENDERSTATE_ZFUNC,D3DCMP_LESS));
    D3DRECT all={{0},{0},{W},{H}};
    HR(IDirect3DViewport2_Clear(view,1,&all,D3DCLEAR_ZBUFFER));
    CHECK(square2(dev,0,0,W,H,0xffff0000)); // At one half
    EXPECT(read_at(5,5)==0 && read_at(W/2-1,H/2-1)==0);
    if (project) {
        SHOWS("behind the near half",W/2-1,H/2-1,0);
        SHOWS("before the far half",W/2,5,0xff0000);
        SHOWS("below the picture",5,H/2,0xff0000);
        // Without the picture, then with it in one rectangle only. Colors stay as they are.
        HR(IDirect3DViewport2_SetBackgroundDepth(view,NULL));
        HR(IDirect3DViewport2_Clear(view,1,&all,D3DCLEAR_ZBUFFER));
        HR(IDirect3DViewport2_SetBackgroundDepth(view,depths));
        D3DRECT some={{4},{4},{12},{12}};
        HR(IDirect3DViewport2_Clear(view,1,&some,D3DCLEAR_ZBUFFER));
        SHOWS("color after a clear of depth",W/2,5,0xff0000);
        CHECK(square2(dev,0,0,W,H,0xff0000ff));
        SHOWS("inside the rectangle",4,4,0); SHOWS("inside the rectangle",11,11,0);
        SHOWS("left of it",3,8,0x0000ff); SHOWS("right of it",12,8,0x0000ff); SHOWS("below it",8,12,0x0000ff);
        // The states of the program are still there: nothing was written into the depth buffer by the squares.
        DWORD v=9;
        HR(IDirect3DDevice2_GetRenderState(dev,D3DRENDERSTATE_ZFUNC,&v));
        CHECK(v==D3DCMP_LESS);
        CHECK(square2(dev,0,0,W,H,0xff00ff00));
        SHOWS("states after a clear",20,20,0x00ff00);
    }
    HR(IDirect3DViewport2_SetBackgroundDepth(view,NULL));
    IDirect3DViewport2_Release(view);
    IDirect3DDevice2_Release(dev);
    CHECK(!IDirectDrawSurface_Release(depths) && !IDirectDrawSurface_Release(wide));
    puts("PASS depth picture behind a viewport");
    return 1;
}
static int picks(void) {
    IDirect3DDevice *dev;
    IDirect3DViewport *view;
    IDirect3DExecuteBuffer *list;
    D3DVIEWPORT v=whole();
    D3DEXECUTEBUFFERDESC d={.dwSize=sizeof d,.dwFlags=D3DDEB_BUFSIZE,.dwBufferSize=2048};
    HR(IDirectDrawSurface_QueryInterface(target,&IID_IDirect3DHALDevice,(void **)&dev));
    HR(IDirect3D_CreateViewport(d1,&view,NULL));
    HR(IDirect3DDevice_AddViewport(dev,view));
    HR(IDirect3DViewport_SetViewport(view,&v));
    HR(IDirect3DDevice_CreateExecuteBuffer(dev,&d,&list,NULL));
    HR(IDirect3DExecuteBuffer_Lock(list,&d));
    D3DTLVERTEX *tl=d.lpData;
    quad(tl,0,0,32,32,0.25f,0xff00ff00);
    quad(tl+4,16,16,48,48,0.75f,0xff0000ff);
    quad(tl+8,0,0,W,H,0,0xff000000);
    // A span through three points of one row and one of the next
    for (int i=0;i<4;i++) { tl[12+i]=tl[0]; tl[12+i].sx=4.f+i*10; tl[12+i].sy=i<3 ? 40.5f : 44.5f; tl[12+i].color=0xffffffff; }
    at=(BYTE *)(tl+16);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_CULLMODE,D3DCULL_NONE);
    state(D3DOP_STATERENDER,D3DRENDERSTATE_ZENABLE,FALSE);
    process(D3DPROCESSVERTICES_COPY,0,16);
    triangles(8);
    const DWORD one_=(DWORD)(at-(BYTE *)d.lpData)+4;
    triangles(0);
    const DWORD two=(DWORD)(at-(BYTE *)d.lpData)+4;
    triangles(4);
    const D3DSPAN s={4,12};
    op(D3DOP_SPAN,sizeof s,1);
    put(&s,sizeof s);
    op(D3DOP_EXIT,0,0);
    D3DEXECUTEDATA e={.dwSize=sizeof e,.dwVertexCount=16,.dwInstructionOffset=16*32};
    e.dwInstructionLength=(DWORD)(at-(BYTE *)d.lpData)-e.dwInstructionOffset;
    HR(IDirect3DExecuteBuffer_Unlock(list));
    HR(IDirect3DExecuteBuffer_SetExecuteData(list,&e));
    HR(IDirect3DDevice_BeginScene(dev));
    HR(IDirect3DDevice_Execute(dev,list,view,D3DEXECUTE_UNCLIPPED));
    HR(IDirect3DDevice_EndScene(dev));
    SHOWS("a span",10,40,0xffffff);
    SHOWS("its second part",20,40,0xffffff);
    SHOWS("beyond its row",29,40,0x0000ff);
    SHOWS("under the span",4,42,0);
    D3DRECT place={{20},{20},{21},{21}};
    D3DPICKRECORD r[8];
    DWORD n=0;
    HRESULT hr=IDirect3DDevice_Pick(dev,list,view,D3DEXECUTE_UNCLIPPED,&place);
    printf("references: picking gives %08lx\n",hr);
    EXPECT(SUCCEEDED(hr));
    if (SUCCEEDED(hr)) {
        HR(IDirect3DDevice_GetPickRecords(dev,&n,NULL));
        EXPECT(n==3);
        n=8;
        HR(IDirect3DDevice_GetPickRecords(dev,&n,r));
        EXPECT(n==3 && r[0].dvZ==0 && fabsf(r[1].dvZ-0.25f)<1e-4f && fabsf(r[2].dvZ-0.75f)<1e-4f && r[1].bOpcode==D3DOP_TRIANGLE);
        // The place lies in the second triangle of the first square and in the first of the other.
        EXPECT(r[1].dwOffset==one_+sizeof(D3DTRIANGLE) && r[2].dwOffset==two);
        place.x1=60; place.y1=2;
        HR(IDirect3DDevice_Pick(dev,list,view,D3DEXECUTE_UNCLIPPED,&place));
        HR(IDirect3DDevice_GetPickRecords(dev,&n,NULL));
        EXPECT(n==1);
    }
    SHOWS("nothing drawn by it",29,40,0x0000ff);
    IDirect3DExecuteBuffer_Release(list);
    HR(IDirect3DDevice_DeleteViewport(dev,view));
    IDirect3DViewport_Release(view);
    IDirect3DDevice_Release(dev);
    puts("PASS spans and picking");
    return 1;
}
static DWORD byte_at(IDirectDrawSurface *s,int x,int y,int size) {
    DDSURFACEDESC d={.dwSize=sizeof d};
    DWORD out=0;
    if (FAILED(IDirectDrawSurface_Lock(s,NULL,&d,DDLOCK_WAIT|DDLOCK_READONLY,NULL))) return 0xdeadbeef;
    memcpy(&out,(BYTE *)d.lpSurface+y*d.lPitch+x*size,size);
    IDirectDrawSurface_Unlock(s,NULL);
    return out;
}
static int numbered(void) {
    PALETTEENTRY list[256]={{0}};
    IDirectDrawPalette *p;
    IDirect3DViewport2 *view;
    list[3]=(PALETTEENTRY){255,0,0,0}; list[9]=(PALETTEENTRY){0,255,0,0}; list[20]=(PALETTEENTRY){128,0,0,0}; list[21]=(PALETTEENTRY){0,0,255,0}; list[255]=(PALETTEENTRY){255,255,255,0};
    DDPIXELFORMAT f=color(8,0,0,0,0);
    f.dwFlags|=DDPF_PALETTEINDEXED8;
    IDirectDrawSurface *s=surface(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_3DDEVICE|DDSCAPS_SYSTEMMEMORY,W,H,&f,0);
    CHECK(s);
    HR(IDirectDraw_CreatePalette(dd,DDPCAPS_8BIT|DDPCAPS_ALLOW256,list,&p,NULL));
    HR(IDirectDrawSurface_SetPalette(s,p));
    CHECK(fill(s,21,21));
    IDirect3DDevice2 *dev=device2(s,&view);
    EXPECT(dev);
    if (dev) {
        CHECK(square2(dev,0,0,16,16,0xffff0000));
        CHECK(square2(dev,16,0,32,16,0xff00f008));
        CHECK(square2(dev,32,0,48,16,0xff850203));
        printf("references: numbers of drawn colors %lu %lu %lu %lu\n",byte_at(s,5,5,1),byte_at(s,20,5,1),byte_at(s,40,5,1),byte_at(s,5,30,1));
        EXPECT(byte_at(s,5,5,1)==3 && byte_at(s,20,5,1)==9 && byte_at(s,40,5,1)==20 && byte_at(s,5,30,1)==21);
        // New colors do not change the numbers that were drawn before.
        CHECK(square2(dev,0,16,16,32,0xffff0000));
        list[3]=(PALETTEENTRY){0,0,0,0}; list[50]=(PALETTEENTRY){255,0,0,0};
        HR(IDirectDrawPalette_SetEntries(p,0,3,1,list+3));
        HR(IDirectDrawPalette_SetEntries(p,0,50,1,list+50));
        CHECK(square2(dev,16,16,32,32,0xffff0000));
        EXPECT(byte_at(s,5,20,1)==3 && byte_at(s,20,20,1)==50);
        IDirect3DViewport2_Release(view);
        IDirect3DDevice2_Release(dev);
    }
    IDirectDrawSurface_Release(s);
    IDirectDrawPalette_Release(p);
    f=color(24,0,0xff0000,0xff00,0xff);
    s=surface(DDSCAPS_OFFSCREENPLAIN|DDSCAPS_3DDEVICE|DDSCAPS_SYSTEMMEMORY,W,H,&f,0);
    if (s && (dev=device2(s,&view))) {
        CHECK(square2(dev,0,0,16,16,0xff123456));
        EXPECT(byte_at(s,5,5,3)==0x123456 && byte_at(s,20,5,3)==0);
        IDirect3DViewport2_Release(view);
        IDirect3DDevice2_Release(dev);
    } else EXPECT(0);
    if (s) IDirectDrawSurface_Release(s);
    puts("PASS drawing on surfaces with a palette and with three bytes for a pixel");
    return 1;
}
