// Several samples for each pixel, GDI drawing, more windows and more back buffers. Included by probe.c.
static int smooth_edges(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const D3DMULTISAMPLE_TYPE kinds[]={D3DMULTISAMPLE_4_SAMPLES,D3DMULTISAMPLE_2_SAMPLES,D3DMULTISAMPLE_NONMASKABLE};
    IDirect3DSurface9 *color, *depth, *copy, *no=NULL;
    D3DLOCKED_RECT l;
    for (int k=0;k<3;k++) {
        DWORD levels=0;
        HRESULT hr=IDirect3D9_CheckDeviceMultiSampleType(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_A8R8G8B8,TRUE,kinds[k],&levels);
        if (hr!=D3D_OK && !project) { printf("no %d samples here\n",kinds[k]); continue; }
        CHECK(hr==D3D_OK && levels);
        HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,kinds[k],0,FALSE,&color,NULL));
        HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,D3DFMT_D24S8,kinds[k],0,TRUE,&depth,NULL));
        HR(IDirect3DDevice9_SetRenderTarget(dev,0,color));
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,depth));
        STATE(D3DRS_ZENABLE,D3DZB_TRUE);
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0xff000000,1,0));
        // A part of both, which later draws have to respect
        const D3DRECT corner={40,0,64,20};
        HR(IDirect3DDevice9_Clear(dev,1,&corner,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff0000ff,0.1f,0));
        // Half a pixel up and left, so that the straight edges run between pixels
        Vertex v[3]={{-0.5f,-0.5f,0.5f,1,0xffffffff,0,0},{63.5f,-0.5f,0.5f,1,0xffffffff,0,0},{-0.5f,63.5f,0.5f,1,0xffffffff,0,0}};
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,1,v,sizeof *v));
        STATE(D3DRS_ZENABLE,D3DZB_FALSE);
        HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
        HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
        HR(IDirect3DDevice9_StretchRect(dev,color,NULL,target,NULL,D3DTEXF_NONE));
        REFUSED(IDirect3DSurface9_LockRect(color,&l,NULL,0));
        HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
        HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
        HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
        int between=0, wrong=0;
        for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
            const DWORD got=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x];
            const int in=x+y, near_=x>=40 && y<20;
            if (near_ ? got!=0xff0000ff : in<61 ? got!=0xffffffff : in>66 && got!=0xff000000) wrong++;
            if (!near_ && got!=0xffffffff && got!=0xff000000) between++;
        }
        HR(IDirect3DSurface9_UnlockRect(copy));
        printf("%d samples, %d mixed pixels, %d wrong\n",kinds[k],between,wrong);
        CHECK(!wrong && between>20 && !IDirect3DSurface9_Release(copy) && !IDirect3DSurface9_Release(color) && !IDirect3DSurface9_Release(depth));
    }
    REFUSED(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_4_SAMPLES,0,TRUE,&no,NULL)); // Never lockable
    if (no) IDirect3DSurface9_Release(no);
    puts("PASS several samples, their depth, clears and copies");
    return 1;
}

static int gdi(IDirect3DDevice9 *dev) {
    const D3DFORMAT kinds[]={D3DFMT_X8R8G8B8,D3DFMT_R5G6B5,D3DFMT_X1R5G5B5,D3DFMT_A8R8G8B8};
    IDirect3DSurface9 *s;
    D3DLOCKED_RECT l;
    HDC dc, second;
    HRESULT hr;
    for (int k=0;k<4;k++) for (int target=0;target<2;target++) {
        if (target) HR(IDirect3DDevice9_CreateRenderTarget(dev,21,13,kinds[k],D3DMULTISAMPLE_NONE,0,TRUE,&s,NULL));
        else HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,21,13,kinds[k],D3DPOOL_SYSTEMMEM,&s,NULL));
        HR(IDirect3DSurface9_LockRect(s,&l,NULL,0));
        for (int y=0;y<13;y++) memset((BYTE *)l.pBits+y*l.Pitch,0,21*(k==1 || k==2 ? 2 : 4));
        HR(IDirect3DSurface9_UnlockRect(s));
        HR(IDirect3DSurface9_GetDC(s,&dc));
        REFUSED(IDirect3DSurface9_GetDC(s,&second));
        REFUSED(IDirect3DSurface9_LockRect(s,&l,NULL,0));
        HBRUSH brush=CreateSolidBrush(RGB(255,0,255));
        const RECT r={3,2,17,9};
        FillRect(dc,&r,brush);
        DeleteObject(brush);
        CHECK(GetPixel(dc,4,3)==RGB(255,0,255) && !GetPixel(dc,2,2));
        HR(IDirect3DSurface9_ReleaseDC(s,dc));
        REFUSED(IDirect3DSurface9_ReleaseDC(s,dc));
        HR(IDirect3DSurface9_LockRect(s,&l,NULL,D3DLOCK_READONLY));
        for (int y=0;y<13;y++) for (int x=0;x<21;x++) {
            const DWORD got=unpack((BYTE *)l.pBits+y*l.Pitch,x,kinds[k])&0xffffff;
            if (got!=(PtInRect(&r,(POINT){x,y}) ? 0xff00ff : 0)) { printf("FAIL GDI format %d target %d at %d,%d %06lx\n",kinds[k],target,x,y,got); return 0; }
        }
        HR(IDirect3DSurface9_UnlockRect(s));
        CHECK(!IDirect3DSurface9_Release(s));
    }
    HR(IDirect3DDevice9_CreateRenderTarget(dev,21,13,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&s,NULL));
    if (SUCCEEDED(hr=IDirect3DSurface9_GetDC(s,&dc))) { printf("%s a surface without locks gave a DC\n",project ? "FAIL" : "differs"); IDirect3DSurface9_ReleaseDC(s,dc); }
    if (project) CHECK(hr==D3DERR_INVALIDCALL);
    CHECK(!IDirect3DSurface9_Release(s));
    puts("PASS GDI drawing into surfaces");
    return 1;
}

static int read_first(IDirect3DDevice9 *dev,IDirect3DSurface9 *s,DWORD *out) {
    IDirect3DSurface9 *copy;
    D3DSURFACE_DESC d;
    D3DLOCKED_RECT l;
    HR(IDirect3DSurface9_GetDesc(s,&d));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,d.Width,d.Height,d.Format,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,s,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    *out=*(DWORD *)l.pBits&0xffffff;
    HR(IDirect3DSurface9_UnlockRect(copy));
    IDirect3DSurface9_Release(copy);
    return 1;
}
static int chains(HWND win,IDirect3DDevice9 *dev) {
    HWND other=window("LegacyMetal second window",480,200,150);
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    IDirect3DSwapChain9 *chain;
    IDirect3DSurface9 *back, *next, *old, *plain;
    D3DSURFACE_DESC d;
    DWORD color;
    RECT client;
    p.hDeviceWindow=other;
    GetClientRect(other,&client);
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&old));
    HR(IDirect3DDevice9_CreateAdditionalSwapChain(dev,&p,&chain));
    CHECK(p.BackBufferWidth==(UINT)client.right && p.BackBufferHeight==(UINT)client.bottom && IDirect3DDevice9_GetNumberOfSwapChains(dev)==1);
    HR(IDirect3DSwapChain9_GetBackBuffer(chain,0,D3DBACKBUFFER_TYPE_MONO,&back));
    HR(IDirect3DSurface9_GetDesc(back,&d));
    CHECK(d.Width==(UINT)client.right && d.Usage==D3DUSAGE_RENDERTARGET);
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff30c060,1,0));
    CHECK(read_first(dev,back,&color) && color==0x30c060);
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,old));
    IDirect3DSurface9_Release(old);
    IDirect3DSurface9_Release(back);
    HR(IDirect3DSwapChain9_Present(chain,NULL,NULL,NULL,NULL,0));
    presents++;
    if (project) REFUSED(IDirect3DDevice9_Reset(dev,&p)); // The program holds a part of the device
    CHECK(!IDirect3DSwapChain9_Release(chain));
    DestroyWindow(other);
    // The second back buffer is drawn into next.
    p=windowed(0,0);
    p.BackBufferCount=2;
    p.SwapEffect=D3DSWAPEFFECT_FLIP;
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    if (!project && FAILED(IDirect3DDevice9_GetBackBuffer(dev,0,1,D3DBACKBUFFER_TYPE_MONO,&next))) {
        puts("differs no second back buffer");
        IDirect3DSurface9_Release(back);
    } else {
        if (project) HR(IDirect3DDevice9_GetBackBuffer(dev,0,1,D3DBACKBUFFER_TYPE_MONO,&next));
        HR(IDirect3DDevice9_ColorFill(dev,back,NULL,0xffff0000));
        HR(IDirect3DDevice9_ColorFill(dev,next,NULL,0xff00ff00));
        HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
        presents++;
        CHECK(read_first(dev,back,&color));
        if (color!=0x00ff00) { printf("%s back buffer after a flip is %06lx\n",project ? "FAIL" : "differs",color); if (project) return 0; }
        IDirect3DSurface9_Release(back);
        IDirect3DSurface9_Release(next);
    }
    // A back buffer with four samples
    p=windowed(0,0);
    p.MultiSampleType=D3DMULTISAMPLE_4_SAMPLES;
    if (project) {
        p.SwapEffect=D3DSWAPEFFECT_FLIP;
        REFUSED(IDirect3DDevice9_Reset(dev,&p));
        p.SwapEffect=D3DSWAPEFFECT_DISCARD;
    }
    p.EnableAutoDepthStencil=TRUE;
    p.AutoDepthStencilFormat=D3DFMT_D24S8;
    HR(IDirect3DDevice9_Reset(dev,&p));
    HR(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    HR(IDirect3DSurface9_GetDesc(back,&d));
    CHECK(d.MultiSampleType==D3DMULTISAMPLE_4_SAMPLES);
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff204060,1,0));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(put(dev,AREA(-3,-3,50,50),0xffc08040,1,1));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,d.Width,d.Height,d.Format,D3DMULTISAMPLE_NONE,0,FALSE,&plain,NULL));
    HR(IDirect3DDevice9_StretchRect(dev,back,NULL,plain,NULL,D3DTEXF_NONE));
    CHECK(read_first(dev,plain,&color));
    CHECK((project ? color==0xc08040 : near_color(color,0xc08040,1)) && !IDirect3DSurface9_Release(plain));
    IDirect3DSurface9_Release(back);
    HR(IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL));
    presents++;
    p=windowed(0,0);
    HR(IDirect3DDevice9_Reset(dev,&p));
    (void)win;
    puts("PASS second window, flips and a back buffer with samples");
    return 1;
}
static int more_checks(HWND win,IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG2);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    HR(IDirect3DDevice9_BeginScene(dev));
    if (!project) failures=0;
    CHECK(smooth_edges(dev,target) && shadows(dev,target) && depth_copies(dev,target) && times(dev) && vertex_textures(dev,target) && rare_formats(dev,target) && copies_of_one(dev,target) &&
          old_shaders(dev,target) && moving_registers(dev,target) && masks_and_points(dev,target) && one_sided_blocks(dev) && palettes(dev,target) && locked_depth(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target));
    IDirect3DSurface9_Release(back);
    return gdi(dev) && small_calls(dev) && chains(win,dev);
}
