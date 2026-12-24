// Commands wait together before they go to the graphics card. A program may never see that.
// A long random row of draws, copies, locks and releases is compared with a model on the processor.
static DWORD seed_=1;
static int any(int below) { seed_=seed_*1664525u+1013904223u; return (int)((seed_>>8)%(DWORD)below); }
static RECT any_area(void) {
    const int x=any(SIDE-1), y=any(SIDE-1);
    return AREA(x,y,x+1+any(SIDE-x),y+1+any(SIDE-y));
}
static int same_picture(IDirect3DSurface9 *s,const DWORD *model,int step,const char *how) {
    D3DLOCKED_RECT l;
    HR(IDirect3DSurface9_LockRect(s,&l,NULL,D3DLOCK_READONLY));
    int bad=0;
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        const DWORD got=((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x];
        if (got!=model[y*SIDE+x] && !bad++) printf("FAIL after step %d, read by %s: %d,%d is %08lx not %08lx\n",step,how,x,y,got,model[y*SIDE+x]);
    }
    HR(IDirect3DSurface9_UnlockRect(s));
    return !bad;
}
static int random_order(IDirect3DDevice9 *dev,int steps) {
    enum { TARGETS=3, KINDS=14 };
    static DWORD model[TARGETS][SIDE*SIDE];
    IDirect3DSurface9 *t[TARGETS], *memory;
    IDirect3DTexture9 *moving;
    IDirect3DVertexBuffer9 *corners;
    DWORD texel=0, constant=0;
    RECT cut={0,0,SIDE,SIDE};
    int now=0, reads=0, done[KINDS]={0};
    for (int i=0;i<TARGETS;i++) {
        HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,TRUE,&t[i],NULL));
        HR(IDirect3DDevice9_ColorFill(dev,t[i],NULL,0));
        memset(model[i],0,sizeof model[i]);
    }
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&memory,NULL));
    HR(IDirect3DDevice9_CreateTexture(dev,1,1,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&moving,NULL));
    CHECK(paint_texture(moving,NULL,D3DLOCK_DISCARD,0));
    HR(IDirect3DDevice9_CreateVertexBuffer(dev,4*sizeof(Vertex),0,VERTEX,D3DPOOL_MANAGED,&corners,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,t[0]));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STATE(D3DRS_SCISSORTESTENABLE,TRUE);
    HR(IDirect3DDevice9_BeginScene(dev));
#define FILL(which,area,clip,c) do { RECT r_=area; if (!(clip) || IntersectRect(&r_,&r_,&cut)) \
        for (LONG y_=r_.top;y_<r_.bottom;y_++) for (LONG x_=r_.left;x_<r_.right;x_++) model[which][y_*SIDE+x_]=c; } while (0)
    for (int step=0;step<steps;step++) {
        const int kind=any(KINDS), other=(now+1+any(TARGETS-1))%TARGETS;
        const RECT r=any_area();
        const DWORD c=(DWORD)any(1<<24)<<8|(DWORD)any(256);
        D3DLOCKED_RECT l;
        done[kind]++;
        switch (kind) {
        case 0: case 1: // The color of the corners, and memory that is gone right after the call
            CHECK(put(dev,r,c,1,1));
            FILL(now,r,1,c);
            break;
        case 2: { // One buffer for all, written again before each draw
            Vertex *v;
            HR(IDirect3DVertexBuffer9_Lock(corners,0,0,(void **)&v,0));
            quad(v,r,c,1,1);
            HR(IDirect3DVertexBuffer9_Unlock(corners));
            HR(IDirect3DDevice9_SetStreamSource(dev,0,corners,0,sizeof *v));
            HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
            FILL(now,r,1,c);
            break;
        }
        case 3: // A texture whose pixel changes between draws
            if (any(2)) { texel=c; CHECK(paint_texture(moving,NULL,any(2) ? D3DLOCK_DISCARD : 0,c)); }
            HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)moving));
            CHECK(put(dev,r,0,1,1));
            HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
            FILL(now,r,1,texel);
            break;
        case 4: { // A texture that the program lets go of before anything was sent
            IDirect3DTexture9 *once;
            CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&once) && paint_texture(once,NULL,0,c));
            HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)once));
            CHECK(put(dev,r,0,1,1));
            HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
            CHECK(!IDirect3DTexture9_Release(once));
            FILL(now,r,1,c);
            break;
        }
        case 5: { // A constant of a shader, not always a new one
            if (any(3)) constant=c;
            const float v[4]={part(constant,0),part(constant,1),part(constant,2),part(constant,3)};
            CHECK(use_pixel(dev,"ps_2_0\nmov oC0, c0\n",NULL));
            HR(IDirect3DDevice9_SetPixelShaderConstantF(dev,0,v,1));
            CHECK(put(dev,r,0,1,1));
            HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
            FILL(now,r,1,constant);
            break;
        }
        case 6: cut=r; HR(IDirect3DDevice9_SetScissorRect(dev,&cut)); break;
        case 7: { // Clears obey the scissor rectangle too
            const D3DRECT area={r.left,r.top,r.right,r.bottom};
            HR(IDirect3DDevice9_Clear(dev,1,&area,D3DCLEAR_TARGET,c,1,0));
            FILL(now,r,1,c);
            break;
        }
        case 8: HR(IDirect3DDevice9_ColorFill(dev,t[other],&r,c)); FILL(other,r,0,c); break;
        case 9: // The new target brings a scissor rectangle of its own size
            HR(IDirect3DDevice9_SetRenderTarget(dev,0,t[other]));
            now=other;
            cut=AREA(0,0,SIDE,SIDE);
            break;
        case 10: // From the target into another surface, while it stays the target
            HR(IDirect3DDevice9_StretchRect(dev,t[now],&r,t[other],&r,D3DTEXF_NONE));
            for (LONG y=r.top;y<r.bottom;y++) memcpy(&model[other][y*SIDE+r.left],&model[now][y*SIDE+r.left],(r.right-r.left)*4);
            break;
        case 11: // Written by the processor
            HR(IDirect3DSurface9_LockRect(t[other],&l,&r,0));
            for (LONG y=0;y<r.bottom-r.top;y++) for (LONG x=0;x<r.right-r.left;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=c;
            HR(IDirect3DSurface9_UnlockRect(t[other]));
            FILL(other,r,0,c);
            break;
        case 12: // Read by the processor. Seldom, so that many commands gather in between.
            if (any(4)) break;
            reads++;
            if (any(2)) CHECK(same_picture(t[now],model[now],step,"a lock"));
            else {
                HR(IDirect3DDevice9_GetRenderTargetData(dev,t[now],memory));
                CHECK(same_picture(memory,model[now],step,"a copy to memory"));
            }
            break;
        case 13: // A state block changes the scissor rectangle and brings it back
            if (any(8)) break;
            {
                IDirect3DStateBlock9 *block;
                HR(IDirect3DDevice9_CreateStateBlock(dev,D3DSBT_ALL,&block));
                HR(IDirect3DDevice9_SetScissorRect(dev,&r));
                CHECK(put(dev,AREA(0,0,SIDE,SIDE),c,1,1));
                FILL(now,r,0,c);
                HR(IDirect3DStateBlock9_Apply(block));
                CHECK(!IDirect3DStateBlock9_Release(block));
            }
            break;
        }
    }
    for (int i=0;i<TARGETS;i++) CHECK(same_picture(t[i],model[i],steps,"the last lock"));
    HR(IDirect3DDevice9_EndScene(dev));
    STATE(D3DRS_SCISSORTESTENABLE,FALSE);
    HR(IDirect3DDevice9_SetStreamSource(dev,0,NULL,0,0));
    printf("order: %d steps, %d reads, fewest of a kind %d\n",steps,reads,done[0]<done[13] ? done[0] : done[13]);
    for (int i=0;i<TARGETS;i++) CHECK(!IDirect3DSurface9_Release(t[i])); // One of them is still in use
    CHECK(!IDirect3DTexture9_Release(moving) && !IDirect3DVertexBuffer9_Release(corners) && !IDirect3DSurface9_Release(memory));
    return 1;
#undef FILL
}
// More than fits together: vertices, one draw, and one texture that are each larger than what waits at most.
static int large_order(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    enum { MANY=400000, SPAN=2048 };
    const DWORD last=0xff7a5c3e;
    IDirect3DTexture9 *t;
    Vertex *v=malloc(MANY*3*sizeof *v);
    CHECK(v && wipe(dev,0xff000000));
    // Before and after the large ones, so that their order shows
    CHECK(put(dev,AREA(0,0,64,64),0xff0000ff,1,1));
    for (int i=0;i<MANY;i++) {
        Vertex q[4];
        const int x=i%SIDE, y=i/SIDE%32;
        quad(q,AREA(x,y,x+1,y+1),0xff000000|(DWORD)i,1,1);
        memcpy(v+i*3,q,3*sizeof *v); // Covers just the pixel in its corner
    }
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,MANY,v,sizeof *v));
    CHECK(put(dev,AREA(0,0,64,4),0xffff0000,1,1));
    HR(IDirect3DDevice9_CreateTexture(dev,SPAN,SPAN,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,NULL));
    CHECK(paint_texture(t,NULL,0,last));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    CHECK(put(dev,AREA(0,40,64,50),0,1,1));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    // Then the same amount in small pieces
    for (int i=0;i<MANY;i+=100) HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLELIST,100,v+i*3,sizeof *v));
    CHECK(put(dev,AREA(0,60,64,64),0xff00ff00,1,1));
    CHECK(picture(dev,target,shot));
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        DWORD c=0xff0000ff;
        if (y>=40 && y<50) c=last;
        if (y>=60) c=0xff00ff00;
        if (y<32) c=0xff000000|(DWORD)(y*SIDE+x+(MANY-1-y*SIDE-x)/(SIDE*32)*(SIDE*32)); // The last triangle there
        if (shot[y*SIDE+x]!=c) { printf("FAIL %d,%d is %08lx not %08lx\n",x,y,shot[y*SIDE+x],c); return 0; }
    }
    free(v);
    CHECK(!IDirect3DTexture9_Release(t));
    return 1;
}
static int orders(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    // Without a texture this gives the color of the corners.
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1); STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1); STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    seed_=20261223;
    CHECK(random_order(dev,project ? 6000 : 2000));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(large_order(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    CHECK(!IDirect3DSurface9_Release(target));
    IDirect3DSurface9_Release(back);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
    puts("PASS a random order of commands and more than waits together");
    return 1;
}
