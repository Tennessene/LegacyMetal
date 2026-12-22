// Several threads on one device, and Direct3D 9Ex. Included by probe.c.
enum { THREADS=4, ROUNDS=400 };
typedef struct { IDirect3DDevice9 *dev; int number, ok; } Job;
static int busy(Job *job) {
    IDirect3DDevice9 *dev=job->dev;
    Vertex v[4];
    quad(v,AREA(job->number*16,0,job->number*16+16,64),0xff000000|0x305070<<job->number,1,1);
    for (int i=0;i<ROUNDS;i++) {
        IDirect3DTexture9 *t;
        IDirect3DVertexBuffer9 *b;
        IDirect3DSurface9 *s;
        D3DLOCKED_RECT l;
        void *p;
        HR(IDirect3DDevice9_CreateTexture(dev,16,16,0,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
        HR(IDirect3DTexture9_GetSurfaceLevel(t,1,&s));
        IDirect3DSurface9_Release(s);
        CHECK(!IDirect3DTexture9_Release(t));
        HR(IDirect3DDevice9_CreateVertexBuffer(dev,sizeof v,D3DUSAGE_DYNAMIC,0,D3DPOOL_DEFAULT,&b,NULL));
        HR(IDirect3DVertexBuffer9_Lock(b,0,0,&p,D3DLOCK_DISCARD));
        memcpy(p,v,sizeof v);
        HR(IDirect3DVertexBuffer9_Unlock(b));
        CHECK(!IDirect3DVertexBuffer9_Release(b));
        HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,8,8,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&s,NULL));
        HR(IDirect3DSurface9_LockRect(s,&l,NULL,0));
        HR(IDirect3DSurface9_UnlockRect(s));
        CHECK(!IDirect3DSurface9_Release(s));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    }
    return 1;
}
static DWORD WINAPI work(void *p) { Job *j=p; j->ok=busy(j); return 0; }
static int threads(IDirect3D9 *d3d,HWND win) {
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    IDirect3DDevice9 *dev;
    IDirect3DSurface9 *target;
    Job jobs[THREADS];
    HANDLE all[THREADS];
    HR(IDirect3D9_CreateDevice(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MULTITHREADED,&p,&dev));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    CHECK(wipe(dev,BLACK));
    HR(IDirect3DDevice9_BeginScene(dev));
    for (int i=0;i<THREADS;i++) { jobs[i]=(Job){dev,i,0}; all[i]=CreateThread(NULL,0,work,jobs+i,0,NULL); CHECK(all[i]); }
    CHECK(WaitForMultipleObjects(THREADS,all,TRUE,60000)<THREADS);
    HR(IDirect3DDevice9_EndScene(dev));
    for (int i=0;i<THREADS;i++) {
        CloseHandle(all[i]);
        CHECK(jobs[i].ok);
        paint(&want,AREA(i*16,0,i*16+16,64),0xff000000|0x305070<<i);
    }
    MATCH(dev,target);
    CHECK(!IDirect3DSurface9_Release(target) && !IDirect3DDevice9_Release(dev));
    puts("PASS four threads on one device");
    return 1;
}
static int newer(HWND win) {
    HRESULT (WINAPI *create)(UINT,IDirect3D9Ex **)=(void *)GetProcAddress(dll,"Direct3DCreate9Ex");
    IDirect3D9Ex *d3d;
    IDirect3D9 *old;
    IDirect3DDevice9Ex *dev, *same;
    IDirect3DSwapChain9 *chain;
    IDirect3DSwapChain9Ex *chainEx;
    IDirect3DSurface9 *kept, *copy;
    IDirect3DTexture9 *t=NULL;
    D3DPRESENT_PARAMETERS p=windowed(0,0);
    D3DDISPLAYMODEEX m={.Size=sizeof m};
    D3DDISPLAYMODEFILTER f={sizeof f,D3DFMT_X8R8G8B8,D3DSCANLINEORDERING_PROGRESSIVE};
    D3DDISPLAYROTATION turned=0;
    D3DLOCKED_RECT l;
    LUID id={0};
    UINT n=0;
    DWORD state;
    // An object of the older kind does not know the newer interface.
    CHECK((old=create9(D3D_SDK_VERSION)));
    CHECK(IDirect3D9_QueryInterface(old,&IID_IDirect3D9Ex,(void **)&d3d)==E_NOINTERFACE);
    IDirect3D9_Release(old);
    HR(create(D3D_SDK_VERSION,&d3d));
    HR(IDirect3D9Ex_QueryInterface(d3d,&IID_IDirect3D9Ex,(void **)&old));
    CHECK((void *)old==(void *)d3d && IDirect3D9_Release(old)==1);
    HR(IDirect3D9Ex_GetAdapterDisplayModeEx(d3d,0,&m,&turned));
    CHECK(m.Width && turned==D3DDISPLAYROTATION_IDENTITY && IDirect3D9Ex_GetAdapterModeCountEx(d3d,0,&f)>0);
    HR(IDirect3D9Ex_EnumAdapterModesEx(d3d,0,&f,0,&m));
    CHECK(m.Width && m.Format==D3DFMT_X8R8G8B8);
    HR(IDirect3D9Ex_GetAdapterLUID(d3d,0,&id));
    CHECK(id.LowPart || id.HighPart);
    HR(IDirect3D9Ex_CreateDeviceEx(d3d,0,D3DDEVTYPE_HAL,win,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,NULL,&dev));
    HR(IDirect3DDevice9Ex_QueryInterface(dev,&IID_IDirect3DDevice9Ex,(void **)&same));
    CHECK(same==dev && IDirect3DDevice9Ex_Release(same)==1);
    HR(IDirect3DDevice9Ex_GetSwapChain(dev,0,&chain));
    HR(IDirect3DSwapChain9_QueryInterface(chain,&IID_IDirect3DSwapChain9Ex,(void **)&chainEx));
    HR(IDirect3DSwapChain9Ex_GetDisplayModeEx(chainEx,&m,NULL));
    IDirect3DSwapChain9Ex_Release(chainEx);
    CHECK(!IDirect3DSwapChain9_Release(chain));
    REFUSED(IDirect3DDevice9Ex_CreateTexture(dev,4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,NULL));
    HR(IDirect3DDevice9Ex_SetMaximumFrameLatency(dev,1));
    HR(IDirect3DDevice9Ex_GetMaximumFrameLatency(dev,&n));
    CHECK(n==1);
    if (project) HR(IDirect3DDevice9Ex_WaitForVBlank(dev,0)); // Wine does not have it
    CHECK(IDirect3DDevice9Ex_TestCooperativeLevel(dev)==D3D_OK && SUCCEEDED(IDirect3DDevice9Ex_CheckDeviceState(dev,win)));
    CHECK(shared_memory(d3d,dev,win) && letters(dev));
    // Surfaces and states live through a reset.
    HR(IDirect3DDevice9Ex_CreateRenderTargetEx(dev,16,16,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&kept,NULL,0));
    HR(IDirect3DDevice9Ex_ColorFill(dev,kept,NULL,0xff5080c0));
    HR(IDirect3DDevice9Ex_SetRenderState(dev,D3DRS_ALPHAREF,77));
    p=windowed(120,90);
    HR(IDirect3DDevice9Ex_ResetEx(dev,&p,NULL));
    HR(IDirect3DDevice9Ex_GetRenderState(dev,D3DRS_ALPHAREF,&state));
    CHECK(state==77);
    HR(IDirect3DDevice9Ex_CreateOffscreenPlainSurface(dev,16,16,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9Ex_GetRenderTargetData(dev,kept,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    CHECK(*(DWORD *)l.pBits==0xff5080c0);
    HR(IDirect3DSurface9_UnlockRect(copy));
    CHECK(!IDirect3DSurface9_Release(copy) && !IDirect3DSurface9_Release(kept));
    p=windowed(120,90);
    p.SwapEffect=D3DSWAPEFFECT_FLIPEX;
    p.BackBufferCount=2;
    p.BackBufferFormat=D3DFMT_A8R8G8B8;
    HR(IDirect3DDevice9Ex_ResetEx(dev,&p,NULL));
    HR(IDirect3DDevice9Ex_Clear(dev,0,NULL,D3DCLEAR_TARGET,0xff4060a0,1,0));
    HR(IDirect3DDevice9Ex_PresentEx(dev,NULL,NULL,NULL,NULL,0));
    presents++;
    CHECK(!IDirect3DDevice9Ex_Release(dev) && !IDirect3D9Ex_Release(d3d));
    puts("PASS Direct3D 9Ex objects, modes, reset and presentation");
    return 1;
}
