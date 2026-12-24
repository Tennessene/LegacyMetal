// What the device says about itself has to be true. Included by probe.c after pools.h.
// Every difference is printed before a check gives up, so one run shows them all.
static int broken_promises;
#define PROMISE(ok,...) do { if (!(ok)) { printf(project ? "FAIL " : "differs "); printf(__VA_ARGS__); putchar('\n'); broken_promises++; } } while (0)
#define KEPT do { const int n_=broken_promises; broken_promises=0; CHECK(!n_ || !project); } while (0)

#define LETTERS(a,b,c,d) ((D3DFORMAT)MAKEFOURCC(a,b,c,d))
static const D3DFORMAT every[]={D3DFMT_R8G8B8,D3DFMT_A8R8G8B8,D3DFMT_X8R8G8B8,D3DFMT_R5G6B5,D3DFMT_X1R5G5B5,D3DFMT_A1R5G5B5,D3DFMT_A4R4G4B4,
    D3DFMT_R3G3B2,D3DFMT_A8,D3DFMT_A8R3G3B2,D3DFMT_X4R4G4B4,D3DFMT_A2B10G10R10,D3DFMT_A8B8G8R8,D3DFMT_X8B8G8R8,D3DFMT_G16R16,D3DFMT_A2R10G10B10,
    D3DFMT_A16B16G16R16,D3DFMT_A8P8,D3DFMT_P8,D3DFMT_L8,D3DFMT_A8L8,D3DFMT_A4L4,D3DFMT_V8U8,D3DFMT_L6V5U5,D3DFMT_X8L8V8U8,D3DFMT_Q8W8V8U8,
    D3DFMT_V16U16,D3DFMT_A2W10V10U10,D3DFMT_UYVY,D3DFMT_YUY2,D3DFMT_DXT1,D3DFMT_DXT2,D3DFMT_DXT3,D3DFMT_DXT4,D3DFMT_DXT5,D3DFMT_D16_LOCKABLE,
    D3DFMT_D32,D3DFMT_D15S1,D3DFMT_D24S8,D3DFMT_D24X8,D3DFMT_D24X4S4,D3DFMT_D16,D3DFMT_D32F_LOCKABLE,D3DFMT_D24FS8,D3DFMT_L16,D3DFMT_Q16W16V16U16,
    D3DFMT_R16F,D3DFMT_G16R16F,D3DFMT_A16B16G16R16F,D3DFMT_R32F,D3DFMT_G32R32F,D3DFMT_A32B32G32R32F,D3DFMT_CxV8U8,D3DFMT_A1,
    LETTERS('I','N','T','Z'),LETTERS('D','F','2','4'),LETTERS('D','F','1','6'),LETTERS('A','T','I','1'),LETTERS('A','T','I','2'),
    LETTERS('N','U','L','L'),LETTERS('R','E','S','Z'),LETTERS('Y','V','1','2')};
enum { EVERY=sizeof every/sizeof *every };
static HRESULT make(IDirect3DDevice9 *dev,D3DRESOURCETYPE kind,DWORD usage,D3DFORMAT f,IUnknown **out) {
    *out=NULL;
    if (kind==D3DRTYPE_TEXTURE) return IDirect3DDevice9_CreateTexture(dev,16,16,usage & D3DUSAGE_AUTOGENMIPMAP ? 0 : 1,usage,f,D3DPOOL_DEFAULT,(IDirect3DTexture9 **)out,NULL);
    if (kind==D3DRTYPE_CUBETEXTURE) return IDirect3DDevice9_CreateCubeTexture(dev,16,usage & D3DUSAGE_AUTOGENMIPMAP ? 0 : 1,usage,f,D3DPOOL_DEFAULT,(IDirect3DCubeTexture9 **)out,NULL);
    if (kind==D3DRTYPE_VOLUMETEXTURE) return IDirect3DDevice9_CreateVolumeTexture(dev,16,16,4,1,usage,f,D3DPOOL_DEFAULT,(IDirect3DVolumeTexture9 **)out,NULL);
    if (usage & D3DUSAGE_DEPTHSTENCIL) return IDirect3DDevice9_CreateDepthStencilSurface(dev,16,16,f,D3DMULTISAMPLE_NONE,0,FALSE,(IDirect3DSurface9 **)out,NULL);
    if (usage & D3DUSAGE_RENDERTARGET) return IDirect3DDevice9_CreateRenderTarget(dev,16,16,f,D3DMULTISAMPLE_NONE,0,FALSE,(IDirect3DSurface9 **)out,NULL);
    return IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,f,D3DPOOL_DEFAULT,(IDirect3DSurface9 **)out,NULL);
}
// A format that is offered can be made.
static int offered(IDirect3DDevice9 *dev) {
    static const DWORD usages[]={0,D3DUSAGE_DYNAMIC,D3DUSAGE_RENDERTARGET,D3DUSAGE_DEPTHSTENCIL,D3DUSAGE_AUTOGENMIPMAP,D3DUSAGE_RENDERTARGET|D3DUSAGE_AUTOGENMIPMAP};
    static const struct { D3DRESOURCETYPE kind; const char *name; } kinds[]={{D3DRTYPE_SURFACE,"surface"},{D3DRTYPE_TEXTURE,"texture"},
        {D3DRTYPE_CUBETEXTURE,"cube"},{D3DRTYPE_VOLUMETEXTURE,"volume"}};
    IUnknown *made;
    int yes=0;
    for (int f=0;f<EVERY;f++) for (int k=0;k<4;k++) for (int u=0;u<6;u++) {
        if (!k && (usages[u] & (D3DUSAGE_DYNAMIC|D3DUSAGE_AUTOGENMIPMAP))) continue; // Surfaces have no such choice
        const HRESULT said=IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,usages[u],kinds[k].kind,every[f]);
        if (FAILED(said)) continue;
        const HRESULT did=make(dev,kinds[k].kind,usages[u],every[f],&made);
        PROMISE(SUCCEEDED(did),"format %08x as %s with usage %lx: said %08lx, making it gives %08lx",every[f],kinds[k].name,usages[u],said,did);
        PROMISE(!made==!!FAILED(did),"format %08x as %s with usage %lx: result and object disagree",every[f],kinds[k].name,usages[u]);
        yes++;
        if (made) IUnknown_Release(made);
    }
    // Samples, for color and depth
    static const D3DMULTISAMPLE_TYPE counts[]={D3DMULTISAMPLE_NONE,D3DMULTISAMPLE_NONMASKABLE,D3DMULTISAMPLE_2_SAMPLES,D3DMULTISAMPLE_3_SAMPLES,
        D3DMULTISAMPLE_4_SAMPLES,D3DMULTISAMPLE_8_SAMPLES,D3DMULTISAMPLE_16_SAMPLES};
    for (int f=0;f<EVERY;f++) for (int d=0;d<2;d++) {
        if (FAILED(IDirect3D9_CheckDeviceFormat(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,d ? D3DUSAGE_DEPTHSTENCIL : D3DUSAGE_RENDERTARGET,D3DRTYPE_SURFACE,every[f]))) continue;
        for (int i=0;i<7;i++) {
            IDirect3DSurface9 *s=NULL;
            DWORD levels=0;
            const HRESULT said=IDirect3D9_CheckDeviceMultiSampleType(device_parent,0,D3DDEVTYPE_HAL,every[f],TRUE,counts[i],&levels);
            if (FAILED(said)) continue;
            const HRESULT did=d ? IDirect3DDevice9_CreateDepthStencilSurface(dev,16,16,every[f],counts[i],0,FALSE,&s,NULL) :
                                  IDirect3DDevice9_CreateRenderTarget(dev,16,16,every[f],counts[i],0,FALSE,&s,NULL);
            PROMISE(SUCCEEDED(did),"%d samples of format %08x: said %08lx, making it gives %08lx",counts[i],every[f],said,did);
            PROMISE(levels,"%d samples of format %08x without a quality",counts[i],every[f]);
            if (s) IDirect3DSurface9_Release(s);
        }
    }
    printf("offered %d combinations of format, kind and usage\n",yes);
    KEPT;
    puts("PASS formats and samples as offered");
    return 1;
}
// A conversion that is offered copies a color, with what the smaller format can hold.
static int conversions(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *whole, *from, *to, *plain, *read;
    D3DLOCKED_RECT l;
    int count=0;
    HR(IDirect3DDevice9_CreateRenderTarget(dev,16,16,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&whole,NULL));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,16,16,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&plain,NULL));
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&read,NULL));
    HR(IDirect3DDevice9_ColorFill(dev,whole,NULL,0xff3366cc));
    for (int a=0;a<EVERY;a++) for (int b=0;b<EVERY;b++) {
        if (FAILED(IDirect3D9_CheckDeviceFormatConversion(device_parent,0,D3DDEVTYPE_HAL,every[a],every[b]))) continue;
        const HRESULT target=IDirect3DDevice9_CreateRenderTarget(dev,16,16,every[b],D3DMULTISAMPLE_NONE,0,FALSE,&to,NULL);
        // Only what can be drawn into is a place for a conversion.
        PROMISE(SUCCEEDED(target),"conversion of %08x into %08x offered, but that is no target",every[a],every[b]);
        if (FAILED(target)) continue;
        if (SUCCEEDED(IDirect3DDevice9_CreateRenderTarget(dev,16,16,every[a],D3DMULTISAMPLE_NONE,0,FALSE,&from,NULL))) {
            HR(IDirect3DDevice9_StretchRect(dev,whole,NULL,from,NULL,D3DTEXF_NONE));
            const HRESULT hr=IDirect3DDevice9_StretchRect(dev,from,NULL,to,NULL,D3DTEXF_NONE);
            PROMISE(SUCCEEDED(hr),"conversion of %08x into %08x gives %08lx",every[a],every[b],hr);
            HR(IDirect3DDevice9_StretchRect(dev,to,NULL,plain,NULL,D3DTEXF_NONE));
            HR(IDirect3DDevice9_GetRenderTargetData(dev,plain,read));
            HR(IDirect3DSurface9_LockRect(read,&l,NULL,D3DLOCK_READONLY));
            const DWORD c=((DWORD *)l.pBits)[5];
            HR(IDirect3DSurface9_UnlockRect(read));
            PROMISE(every[a]==LETTERS('N','U','L','L') || every[b]==LETTERS('N','U','L','L') || abs((int)(c>>16&255)-0x33)<=9,"conversion of %08x into %08x shows %08lx",every[a],every[b],c); // Red is in all of them
            count++;
            IDirect3DSurface9_Release(from);
        } else if (SUCCEEDED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,every[a],D3DPOOL_DEFAULT,&from,NULL))) {
            const HRESULT hr=IDirect3DDevice9_StretchRect(dev,from,NULL,to,NULL,D3DTEXF_NONE);
            PROMISE(SUCCEEDED(hr),"conversion of %08x into %08x gives %08lx",every[a],every[b],hr);
            count++;
            IDirect3DSurface9_Release(from);
        } else PROMISE(0,"conversion of %08x offered, but there is no such surface",every[a]);
        IDirect3DSurface9_Release(to);
    }
    // Every color with every depth that fits, used together
    for (int a=0;a<EVERY;a++) for (int b=0;b<EVERY;b++) {
        if (FAILED(IDirect3D9_CheckDepthStencilMatch(device_parent,0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,every[a],every[b]))) continue;
        const HRESULT c=IDirect3DDevice9_CreateRenderTarget(dev,16,16,every[a],D3DMULTISAMPLE_NONE,0,FALSE,&to,NULL);
        const HRESULT d=IDirect3DDevice9_CreateDepthStencilSurface(dev,16,16,every[b],D3DMULTISAMPLE_NONE,0,FALSE,&from,NULL);
        PROMISE(SUCCEEDED(c) && SUCCEEDED(d),"color %08x with depth %08x: %08lx %08lx",every[a],every[b],c,d);
        if (SUCCEEDED(c)) IDirect3DSurface9_Release(to);
        if (SUCCEEDED(d)) IDirect3DSurface9_Release(from);
    }
    IDirect3DSurface9_Release(whole); IDirect3DSurface9_Release(plain); IDirect3DSurface9_Release(read);
    printf("converted %d pairs of formats\n",count);
    KEPT;
    puts("PASS conversions and depth matches as offered");
    return 1;
}

// Plain surfaces in formats that nothing can draw into keep what a lock, an update or another one brings.
static int undrawn(IDirect3DDevice9 *dev) {
    static const struct { D3DFORMAT f; int row, rows; } kinds[]={{D3DFMT_L8,16,16},{D3DFMT_A8L8,32,16},{D3DFMT_V8U8,32,16},{D3DFMT_L6V5U5,32,16},
        {D3DFMT_X8L8V8U8,64,16},{D3DFMT_A4R4G4B4,32,16},{D3DFMT_DXT1,32,4},{D3DFMT_DXT5,64,4}};
    int count=0;
    for (int k=0;k<8;k++) {
        IDirect3DSurface9 *memory, *a, *b;
        D3DLOCKED_RECT l;
        const int blocks=kinds[k].rows==4, height=blocks ? 1 : 4;
        if (FAILED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,kinds[k].f,D3DPOOL_DEFAULT,&a,NULL))) { PROMISE(0,"no plain surface of format %08x",kinds[k].f); continue; }
        HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,kinds[k].f,D3DPOOL_DEFAULT,&b,NULL));
        HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,16,16,kinds[k].f,D3DPOOL_SYSTEMMEM,&memory,NULL));
        HR(IDirect3DSurface9_LockRect(a,&l,NULL,0));
        for (int y=0;y<kinds[k].rows;y++) for (int x=0;x<kinds[k].row;x++) ((BYTE *)l.pBits)[y*l.Pitch+x]=(BYTE)(y*31+x*7+1);
        HR(IDirect3DSurface9_UnlockRect(a));
        HR(IDirect3DSurface9_LockRect(memory,&l,NULL,0));
        for (int y=0;y<kinds[k].rows;y++) memset((BYTE *)l.pBits+y*l.Pitch,0xee,kinds[k].row);
        HR(IDirect3DSurface9_UnlockRect(memory));
        // Everything into the second, then four rows from memory over it
        const HRESULT hr=IDirect3DDevice9_StretchRect(dev,a,NULL,b,NULL,D3DTEXF_NONE);
        PROMISE(SUCCEEDED(hr),"copy between plain surfaces of format %08x gives %08lx",kinds[k].f,hr);
        { const POINT below={0,4}; HR(IDirect3DDevice9_UpdateSurface(dev,memory,&AREA(0,0,16,4),b,&below)); }
        for (int second=0;second<2;second++) {
            IDirect3DSurface9 *s=second ? b : a;
            int bad=0;
            // Reading a part and letting go of it changes nothing.
            HR(IDirect3DSurface9_LockRect(s,&l,&AREA(4,4,8,8),0));
            HR(IDirect3DSurface9_UnlockRect(s));
            HR(IDirect3DSurface9_LockRect(s,&l,NULL,D3DLOCK_READONLY));
            for (int y=0;y<kinds[k].rows;y++) for (int x=0;x<kinds[k].row;x++) {
                const BYTE wanted=second && y>=height && y<2*height ? 0xee : (BYTE)(y*31+x*7+1);
                bad+=((BYTE *)l.pBits)[y*l.Pitch+x]!=wanted;
            }
            HR(IDirect3DSurface9_UnlockRect(s));
            PROMISE(!bad,"plain surface %d of format %08x has %d wrong bytes",second,kinds[k].f,bad);
        }
        CHECK(!IDirect3DSurface9_Release(a) && !IDirect3DSurface9_Release(b) && !IDirect3DSurface9_Release(memory));
        count++;
    }
    printf("kept %d kinds of plain surfaces\n",count);
    KEPT;
    puts("PASS plain surfaces that nothing draws into");
    return 1;
}

static float part(DWORD c,int i) { return (c>>(i==3 ? 24 : 16-i*8)&255)/255.f; }
static DWORD whole_color(const float *v) {
    DWORD c=0;
    for (int i=0;i<4;i++) { const float x=v[i]<0 ? 0 : v[i]>1 ? 1 : v[i]; c|=(DWORD)(x*255+0.5f)<<(i==3 ? 24 : 16-i*8); }
    return c;
}
static float factor(int kind,int i,DWORD s,DWORD d,DWORD k) {
    switch (kind) {
        case D3DBLEND_ZERO: return 0;
        case D3DBLEND_ONE: return 1;
        case D3DBLEND_SRCCOLOR: return part(s,i);
        case D3DBLEND_INVSRCCOLOR: return 1-part(s,i);
        case D3DBLEND_SRCALPHA: return part(s,3);
        case D3DBLEND_INVSRCALPHA: return 1-part(s,3);
        case D3DBLEND_DESTALPHA: return part(d,3);
        case D3DBLEND_INVDESTALPHA: return 1-part(d,3);
        case D3DBLEND_DESTCOLOR: return part(d,i);
        case D3DBLEND_INVDESTCOLOR: return 1-part(d,i);
        case D3DBLEND_SRCALPHASAT: return i==3 ? 1 : min(part(s,3),1-part(d,3));
        case D3DBLEND_BLENDFACTOR: return part(k,i);
        default: return 1-part(k,i);
    }
}
static float joined(int op,float s,float d,float fs,float fd) {
    switch (op) {
        case D3DBLENDOP_ADD: return s*fs+d*fd;
        case D3DBLENDOP_SUBTRACT: return s*fs-d*fd;
        case D3DBLENDOP_REVSUBTRACT: return d*fd-s*fs;
        case D3DBLENDOP_MIN: return min(s,d); // Without the factors
        default: return max(s,d);
    }
}
// Each cell of the picture is one combination, so a whole table costs one read.
static int picture(IDirect3DDevice9 *dev,IDirect3DSurface9 *target,DWORD *out) {
    IDirect3DSurface9 *copy;
    D3DLOCKED_RECT l;
    HR(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL));
    HR(IDirect3DDevice9_GetRenderTargetData(dev,target,copy));
    HR(IDirect3DSurface9_LockRect(copy,&l,NULL,D3DLOCK_READONLY));
    for (int y=0;y<SIDE;y++) memcpy(out+y*SIDE,(BYTE *)l.pBits+y*l.Pitch,SIDE*4);
    HR(IDirect3DSurface9_UnlockRect(copy));
    IDirect3DSurface9_Release(copy);
    return 1;
}
#define CELL(i) AREA((i)%16*4,(i)/16*4,(i)%16*4+3,(i)/16*4+3)
#define SEEN(i) shot[((i)/16*4+1)*SIDE+(i)%16*4+1]
static DWORD shot[SIDE*SIDE];
static int blend_table(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const DWORD s=0x60b05020, d=0xa0306090, k=0xc0408020;
    int shown=0;
    STATE(D3DRS_ALPHABLENDENABLE,TRUE);
    STATE(D3DRS_BLENDFACTOR,k);
    // Every source with every destination, for each of the five ways to join them. Fifteen factors.
    for (int op=1;op<=5;op++) {
        STATE(D3DRS_BLENDOP,op);
        CHECK(wipe(dev,d));
        for (int i=0;i<225;i++) {
            STATE(D3DRS_SRCBLEND,i/15+1);
            STATE(D3DRS_DESTBLEND,i%15+1);
            CHECK(put(dev,CELL(i),s,1,1));
        }
        CHECK(picture(dev,target,shot));
        for (int i=0;i<225;i++) {
            int a=i/15+1, b=i%15+1;
            if (a==D3DBLEND_BOTHSRCALPHA) { a=D3DBLEND_SRCALPHA; b=D3DBLEND_INVSRCALPHA; }
            else if (a==D3DBLEND_BOTHINVSRCALPHA) { a=D3DBLEND_INVSRCALPHA; b=D3DBLEND_SRCALPHA; }
            else if (b==D3DBLEND_BOTHSRCALPHA || b==D3DBLEND_BOTHINVSRCALPHA) continue; // Only a source may ask for both
            float v[4];
            for (int n=0;n<4;n++) v[n]=joined(op,part(s,n),part(d,n),factor(a,n,s,d,k),factor(b,n,s,d,k));
            PROMISE(near_color(SEEN(i),whole_color(v),2),"blend op %d of %d and %d is %08lx not %08lx",op,i/15+1,i%15+1,SEEN(i),whole_color(v));
            shown++;
        }
    }
    // Alpha on its own, with other factors than the color
    STATE(D3DRS_SEPARATEALPHABLENDENABLE,TRUE);
    STATE(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    STATE(D3DRS_SRCBLEND,D3DBLEND_ONE);
    STATE(D3DRS_DESTBLEND,D3DBLEND_ZERO);
    CHECK(wipe(dev,d));
    for (int i=0;i<55;i++) {
        STATE(D3DRS_BLENDOPALPHA,i%5+1);
        STATE(D3DRS_SRCBLENDALPHA,i/5+1);
        STATE(D3DRS_DESTBLENDALPHA,11-i/5);
        CHECK(put(dev,CELL(i),s,1,1));
    }
    CHECK(picture(dev,target,shot));
    for (int i=0;i<55;i++) {
        float v[4]={part(s,0),part(s,1),part(s,2),joined(i%5+1,part(s,3),part(d,3),factor(i/5+1,3,s,d,k),factor(11-i/5,3,s,d,k))};
        PROMISE(near_color(SEEN(i),whole_color(v),2),"alpha op %d of %d and %d is %08lx not %08lx",i%5+1,i/5+1,11-i/5,SEEN(i),whole_color(v));
    }
    STATE(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
    STATE(D3DRS_BLENDFACTOR,~0u);
    STATE(D3DRS_ALPHABLENDENABLE,FALSE);
    printf("blended %d combinations\n",shown+55);
    KEPT;
    puts("PASS every blend factor and operation");
    return 1;
}

// All eight operations at the ends and in the middle, when the test passes, fails, and fails by depth. Then all comparisons.
static int stencil_table(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const DWORD starts[]={0,1,0x7f,0xff};
    const DWORD ref=0x35, keep=0x0f;
    IDirect3DSurface9 *depth;
    HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,FALSE,&depth,NULL));
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,depth));
    STATE(D3DRS_STENCILENABLE,TRUE);
    for (int masked=0;masked<2;masked++) for (int why=0;why<3;why++) {
        CLEARDEEP(0.5f,0);
        STATE(D3DRS_ZENABLE,D3DZB_TRUE);
        STATE(D3DRS_ZWRITEENABLE,FALSE);
        STATE(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
        STATE(D3DRS_COLORWRITEENABLE,0);
        for (int i=0;i<32;i++) {
            const RECT r=CELL(i);
            const D3DRECT cell={r.left,r.top,r.right,r.bottom};
            HR(IDirect3DDevice9_Clear(dev,1,&cell,D3DCLEAR_STENCIL,0,1,starts[i%4]));
            STATE(D3DRS_STENCILWRITEMASK,masked ? keep : 0xff);
            STATE(D3DRS_STENCILREF,ref);
            STATE(D3DRS_STENCILFUNC,why==1 ? D3DCMP_NEVER : D3DCMP_ALWAYS);
            STATE(D3DRS_STENCILPASS,why==0 ? i/4+1 : D3DSTENCILOP_KEEP);
            STATE(D3DRS_STENCILFAIL,why==1 ? i/4+1 : D3DSTENCILOP_KEEP);
            STATE(D3DRS_STENCILZFAIL,why==2 ? i/4+1 : D3DSTENCILOP_KEEP);
            CHECK(deep(dev,r,0xffffffff,why==2 ? 0.75f : 0.25f));
        }
        STATE(D3DRS_COLORWRITEENABLE,15);
        STATE(D3DRS_ZENABLE,D3DZB_FALSE);
        STATE(D3DRS_STENCILWRITEMASK,0xff);
        STATE(D3DRS_STENCILFAIL,D3DSTENCILOP_KEEP);
        STATE(D3DRS_STENCILZFAIL,D3DSTENCILOP_KEEP);
        STATE(D3DRS_STENCILPASS,D3DSTENCILOP_KEEP);
        STATE(D3DRS_STENCILFUNC,D3DCMP_EQUAL);
        CHECK(wipe(dev,0xff000000));
        for (int i=0;i<32;i++) {
            const DWORD v=starts[i%4];
            const DWORD all[]={v,0,ref,v==255 ? 255 : v+1,v ? v-1 : 0,~v&255,(v+1)&255,(v-1)&255};
            STATE(D3DRS_STENCILREF,masked ? (v & ~keep & 255)|(all[i/4] & keep) : all[i/4]);
            CHECK(put(dev,CELL(i),0xffffffff,1,1));
        }
        CHECK(picture(dev,target,shot));
        for (int i=0;i<32;i++) PROMISE(SEEN(i)==0xffffffff,"stencil operation %d on %02lx, case %d, mask %d",i/4+1,starts[i%4],why,masked);
    }
    // The reference stands on the left of the comparison, and both sides pass the mask first.
    HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_STENCIL,0,1,0xf5));
    CHECK(wipe(dev,0xff000000));
    STATE(D3DRS_STENCILMASK,0x0f);
    for (int i=0;i<24;i++) {
        STATE(D3DRS_STENCILFUNC,i/3+1);
        STATE(D3DRS_STENCILREF,0xa4+i%3);
        CHECK(put(dev,CELL(i),0xffffffff,1,1));
    }
    CHECK(picture(dev,target,shot));
    for (int i=0;i<24;i++) PROMISE((SEEN(i)==0xffffffff)==(i/3>>i%3&1),"stencil comparison %d with a reference %d",i/3+1,i%3-1);
    STATE(D3DRS_STENCILMASK,~0u);
    STATE(D3DRS_STENCILWRITEMASK,~0u);
    STATE(D3DRS_STENCILREF,0);
    STATE(D3DRS_STENCILFUNC,D3DCMP_ALWAYS);
    STATE(D3DRS_STENCILENABLE,FALSE);
    STATE(D3DRS_ZWRITEENABLE,TRUE);
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
    CHECK(!IDirect3DSurface9_Release(depth));
    KEPT;
    puts("PASS every stencil operation and comparison");
    return 1;
}

// The texture operations that draw.h leaves out, a constant for each stage, and the second place for a result.
static int stage_rest(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    const DWORD texel=0x80c04020, diffuse=0x40804060, constant=0xc0204080;
    static const D3DTEXTUREOP ops[]={D3DTOP_BLENDTEXTUREALPHAPM,D3DTOP_BLENDCURRENTALPHA,D3DTOP_MODULATEALPHA_ADDCOLOR,D3DTOP_MODULATECOLOR_ADDALPHA,
        D3DTOP_MODULATEINVALPHA_ADDCOLOR,D3DTOP_MODULATEINVCOLOR_ADDALPHA,D3DTOP_DOTPRODUCT3};
    IDirect3DTexture9 *t;
    DWORD got;
    CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&t) && paint_texture(t,NULL,0,texel));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
    STAGE(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    STAGE(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    STAGE(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    for (int i=0;i<7;i++) {
        float v[4]={0,0,0,part(texel,3)}, dot=0;
        const float a=part(texel,3), now=part(diffuse,3);
        for (int n=0;n<3;n++) dot+=4*(part(texel,n)-0.5f)*(part(diffuse,n)-0.5f);
        for (int n=0;n<3;n++) {
            const float x=part(texel,n), y=part(diffuse,n);
            const float all[]={x+y*(1-a),x*now+y*(1-now),x+a*y,x*y+a,(1-a)*y+x,(1-x)*y+a,dot};
            v[n]=all[i];
        }
        if (i==6) v[3]=dot;
        STAGE(0,D3DTSS_COLOROP,ops[i]);
        CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),diffuse,1,1) && sample(dev,target,&got));
        PROMISE(near_color(got,whole_color(v),3),"texture operation %d is %08lx not %08lx",ops[i],got,whole_color(v));
    }
    // Two stages with their own constants, the first of them into the second place
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1); STAGE(0,D3DTSS_COLORARG1,D3DTA_CONSTANT); STAGE(0,D3DTSS_CONSTANT,constant);
    STAGE(0,D3DTSS_RESULTARG,D3DTA_TEMP);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_SELECTARG1); STAGE(1,D3DTSS_COLORARG1,D3DTA_CONSTANT); STAGE(1,D3DTSS_CONSTANT,0x10101010);
    STAGE(1,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1); STAGE(1,D3DTSS_ALPHAARG1,D3DTA_CONSTANT);
    STAGE(2,D3DTSS_COLOROP,D3DTOP_ADD); STAGE(2,D3DTSS_COLORARG1,D3DTA_CURRENT); STAGE(2,D3DTSS_COLORARG2,D3DTA_TEMP);
    STAGE(2,D3DTSS_ALPHAOP,D3DTOP_ADD); STAGE(2,D3DTSS_ALPHAARG1,D3DTA_CURRENT); STAGE(2,D3DTSS_ALPHAARG2,D3DTA_TEMP);
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),diffuse,1,1) && sample(dev,target,&got));
    PROMISE(near_color(got,0x90305090,2),"constants and the second place give %08lx not 90305090",got);
    STAGE(0,D3DTSS_RESULTARG,D3DTA_CURRENT);
    // Eight stages with eight textures, each adding its own part
    IDirect3DTexture9 *each[8];
    for (int i=0;i<8;i++) {
        CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&each[i]) && paint_texture(each[i],NULL,0,i<4 ? 1u<<(i+20) : 1u<<(i+8)));
        HR(IDirect3DDevice9_SetTexture(dev,i,(IDirect3DBaseTexture9 *)each[i]));
        STAGE(i,D3DTSS_COLOROP,i ? D3DTOP_ADD : D3DTOP_SELECTARG1);
        STAGE(i,D3DTSS_COLORARG1,D3DTA_TEXTURE);
        STAGE(i,D3DTSS_COLORARG2,D3DTA_CURRENT);
        STAGE(i,D3DTSS_TEXCOORDINDEX,0);
        STAGE(i,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
        STAGE(i,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
    }
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0xffffffff,1,1) && sample(dev,target,&got));
    PROMISE(near_color(got,0xfff0f000,1),"eight stages give %08lx not fff0f000",got);
    for (int i=0;i<8;i++) {
        HR(IDirect3DDevice9_SetTexture(dev,i,NULL));
        STAGE(i,D3DTSS_COLOROP,i ? D3DTOP_DISABLE : D3DTOP_MODULATE);
        STAGE(i,D3DTSS_ALPHAOP,i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1);
        STAGE(i,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
        STAGE(i,D3DTSS_ALPHAARG2,D3DTA_CURRENT);
        STAGE(i,D3DTSS_TEXCOORDINDEX,i);
        CHECK(!IDirect3DTexture9_Release(each[i]));
    }
    CHECK(!IDirect3DTexture9_Release(t));
    KEPT;
    puts("PASS the other texture operations and eight stages");
    return 1;
}

// Every way to store a vertex element, read by a shader. Then sixteen of them from sixteen streams.
static int elements(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    static const float rows[5][4]={{2.f/SIDE,0,0,-1},{0,-2.f/SIDE,0,1},{0,0,0,0.5f},{0,0,0,1},{0,0,0,0}};
    static const struct { const char *name; BYTE type; DWORD cap; int size; union { float f[4]; WORD w[4]; BYTE b[16]; DWORD d; } raw; float scale; DWORD expected; } kinds[]={
        {"FLOAT1",D3DDECLTYPE_FLOAT1,0,4,{.f={0.5f}},1,0xff800000},
        {"FLOAT2",D3DDECLTYPE_FLOAT2,0,8,{.f={0.5f,0.25f}},1,0xff804000},
        {"FLOAT3",D3DDECLTYPE_FLOAT3,0,12,{.f={0.5f,0.25f,0.75f}},1,0xff8040bf},
        {"FLOAT4",D3DDECLTYPE_FLOAT4,0,16,{.f={0.5f,0.25f,0.75f,0.4f}},1,0x668040bf},
        {"D3DCOLOR",D3DDECLTYPE_D3DCOLOR,0,4,{.d=0x80402010},1,0x80402010},
        {"UBYTE4",D3DDECLTYPE_UBYTE4,D3DDTCAPS_UBYTE4,4,{.b={2,5,8,10}},0.1f,0xff3380cc},
        {"SHORT2",D3DDECLTYPE_SHORT2,0,4,{.w={2,5}},0.1f,0x1a338000},
        {"SHORT4",D3DDECLTYPE_SHORT4,0,8,{.w={2,5,8,10}},0.1f,0xff3380cc},
        {"UBYTE4N",D3DDECLTYPE_UBYTE4N,D3DDTCAPS_UBYTE4N,4,{.b={0x11,0x22,0x33,0x44}},1,0x44112233},
        {"SHORT2N",D3DDECLTYPE_SHORT2N,D3DDTCAPS_SHORT2N,4,{.w={16384,8192}},1,0xff804000},
        {"SHORT4N",D3DDECLTYPE_SHORT4N,D3DDTCAPS_SHORT4N,8,{.w={16384,8192,24575,32767}},1,0xff8040bf},
        {"USHORT2N",D3DDECLTYPE_USHORT2N,D3DDTCAPS_USHORT2N,4,{.w={32768,49152}},1,0xff80bf00},
        {"USHORT4N",D3DDECLTYPE_USHORT4N,D3DDTCAPS_USHORT4N,8,{.w={32768,49152,16384,65535}},1,0xff80bf40},
        {"UDEC3",D3DDECLTYPE_UDEC3,D3DDTCAPS_UDEC3,4,{.d=2|5<<10|8<<20},0.1f,0x1a3380cc},
        {"DEC3N",D3DDECLTYPE_DEC3N,D3DDTCAPS_DEC3N,4,{.d=256|128<<10|383<<20},1,0xff8040bf},
        {"FLOAT16_2",D3DDECLTYPE_FLOAT16_2,D3DDTCAPS_FLOAT16_2,4,{.w={0x3800,0x3400}},1,0xff804000},
        {"FLOAT16_4",D3DDECLTYPE_FLOAT16_4,D3DDTCAPS_FLOAT16_4,8,{.w={0x3800,0x3400,0x3a00,0x3c00}},1,0xff8040bf},
    };
    D3DCAPS9 caps;
    IDirect3DVertexDeclaration9 *layout;
    DWORD got;
    int count=0;
    HR(IDirect3DDevice9_GetDeviceCaps(dev,&caps));
    HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,rows[0],5));
    CHECK(use_vertex(dev,"vs_2_0\ndcl_position v0\ndcl_texcoord3 v1\n" PLACE "mul oD0, v1, c4.x\n",NULL));
    CHECK(use_pixel(dev,"ps_2_0\ndcl v0\nmov oC0, v0\n",NULL));
    for (int k=0;k<17;k++) {
        if (kinds[k].cap && !(caps.DeclTypes & kinds[k].cap)) { printf("not offered: %s\n",kinds[k].name); continue; }
        const D3DVERTEXELEMENT9 list[]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0},{0,12,kinds[k].type,0,D3DDECLUSAGE_TEXCOORD,3},D3DDECL_END()};
        const float scale[4]={kinds[k].scale};
        BYTE v[4][28];
        for (int i=0;i<4;i++) {
            const float at[3]={i&1 ? 30.f : 10.f,i&2 ? 30.f : 10.f,0};
            memcpy(v[i],at,12);
            memcpy(v[i]+12,&kinds[k].raw,16);
        }
        HR(IDirect3DDevice9_CreateVertexDeclaration(dev,list,&layout));
        HR(IDirect3DDevice9_SetVertexDeclaration(dev,layout));
        IDirect3DVertexDeclaration9_Release(layout);
        HR(IDirect3DDevice9_SetVertexShaderConstantF(dev,4,scale,1));
        CHECK(wipe(dev,0x01020304));
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        CHECK(sample(dev,target,&got));
        PROMISE(near_color(got,kinds[k].expected,2),"vertex element %s is %08lx not %08lx",kinds[k].name,got,kinds[k].expected);
        count++;
    }
    // One element in each stream. The shader weighs them, so that a missing or swapped one shows.
    CHECK(caps.MaxStreams==16);
    IDirect3DVertexBuffer9 *streams[16];
    D3DVERTEXELEMENT9 many[17]={{0,0,D3DDECLTYPE_FLOAT3,0,D3DDECLUSAGE_POSITION,0}};
    const D3DVERTEXELEMENT9 end=D3DDECL_END();
    char source[2000]="vs_3_0\ndcl_position v0\ndcl_position o0\ndcl_color o1\n";
    for (int i=1;i<16;i++) sprintf(source+strlen(source),"dcl_texcoord%d v%d\n",i,i);
    strcat(source,"m4x4 o0, v0, c0\nmov r0, v1\n");
    for (int i=2;i<16;i++) sprintf(source+strlen(source),"add r0, r0, v%d\n",i);
    strcat(source,"mov o1, r0\n");
    for (int i=0;i<16;i++) {
        float *p;
        HR(IDirect3DDevice9_CreateVertexBuffer(dev,4*508,D3DUSAGE_WRITEONLY,0,D3DPOOL_MANAGED,&streams[i],NULL));
        HR(IDirect3DVertexBuffer9_Lock(streams[i],0,0,(void **)&p,0));
        memset(p,0,4*508);
        // The largest step between vertices as well
        for (int c=0;c<4;c++) {
            float *at=p+c*127;
            if (!i) { at[0]=c&1 ? 30.f : 10.f; at[1]=c&2 ? 30.f : 10.f; }
            else at[(i-1)/4]=(1<<(i-1)%4)*16/255.f;
        }
        HR(IDirect3DVertexBuffer9_Unlock(streams[i]));
        HR(IDirect3DDevice9_SetStreamSource(dev,i,streams[i],0,508));
        if (i) many[i]=(D3DVERTEXELEMENT9){(WORD)i,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,(BYTE)i};
    }
    many[16]=end;
    HR(IDirect3DDevice9_CreateVertexDeclaration(dev,many,&layout));
    HR(IDirect3DDevice9_SetVertexDeclaration(dev,layout));
    IDirect3DVertexDeclaration9_Release(layout);
    CHECK(use_vertex(dev,source,NULL) && use_pixel(dev,"ps_3_0\ndcl_color v0\nmov oC0, v0\n",NULL) && wipe(dev,0x01020304));
    HR(IDirect3DDevice9_DrawPrimitive(dev,D3DPT_TRIANGLESTRIP,0,2));
    CHECK(sample(dev,target,&got));
    PROMISE(near_color(got,0x70f0f0f0,2),"sixteen streams give %08lx not 70f0f0f0",got);
    for (int i=0;i<16;i++) {
        HR(IDirect3DDevice9_SetStreamSource(dev,i,NULL,0,0));
        CHECK(!IDirect3DVertexBuffer9_Release(streams[i]));
    }
    HR(IDirect3DDevice9_SetVertexShader(dev,NULL));
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    printf("read %d kinds of vertex elements\n",count);
    KEPT;
    puts("PASS every offered vertex element and sixteen streams");
    return 1;
}

// The largest sizes, the last sampler of both stages, four targets, eight lights and six planes
static int limits_kept(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    D3DCAPS9 caps;
    IDirect3DTexture9 *t, *each[16];
    IDirect3DCubeTexture9 *cube;
    IDirect3DVolumeTexture9 *deep;
    IDirect3DSurface9 *more[4];
    DWORD got;
    HR(IDirect3DDevice9_GetDeviceCaps(dev,&caps));
    HR(IDirect3DDevice9_CreateTexture(dev,caps.MaxTextureWidth,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&t,NULL));
    // Its last pixel
    D3DLOCKED_RECT l;
    HR(IDirect3DTexture9_LockRect(t,0,&l,NULL,0));
    memset(l.pBits,0,caps.MaxTextureWidth*4);
    ((DWORD *)l.pBits)[caps.MaxTextureWidth-1]=0xff70a0c0;
    HR(IDirect3DTexture9_UnlockRect(t,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    const float last[4]={(caps.MaxTextureWidth-0.5f)/caps.MaxTextureWidth,0.5f};
    CHECK(use_pixel(dev,"ps_3_0\ndcl_2d s0\ntexld r0, c0, s0\nmov oC0, r0\n",NULL) && probed(dev,target,last,0xff70a0c0,0,"widest texture",caps.MaxTextureWidth,0));
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    HR(IDirect3DDevice9_CreateTexture(dev,1,caps.MaxTextureHeight,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    HR(IDirect3DDevice9_CreateVolumeTexture(dev,1,1,caps.MaxVolumeExtent,1,0,D3DFMT_L8,D3DPOOL_DEFAULT,&deep,NULL));
    CHECK(!IDirect3DVolumeTexture9_Release(deep));
#define TOO_LARGE(e,made,kind) do { made=NULL; REFUSED(e); if (made) kind##_Release(made); } while (0)
    TOO_LARGE(IDirect3DDevice9_CreateTexture(dev,caps.MaxTextureWidth*2,1,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&t,NULL),t,IDirect3DTexture9);
    TOO_LARGE(IDirect3DDevice9_CreateVolumeTexture(dev,1,1,caps.MaxVolumeExtent*2,1,0,D3DFMT_L8,D3DPOOL_DEFAULT,&deep,NULL),deep,IDirect3DVolumeTexture9);
    TOO_LARGE(IDirect3DDevice9_CreateCubeTexture(dev,caps.MaxTextureWidth*2,1,0,D3DFMT_L8,D3DPOOL_DEFAULT,&cube,NULL),cube,IDirect3DCubeTexture9);
    // Sixteen samplers of a pixel shader, each with a bit of its own
    char source[2500]="ps_3_0\ndef c1, 0.5, 0.5, 0, 0\n";
    for (int i=0;i<16;i++) {
        const DWORD c=1u<<(i*2%8)<<(i/4*8); // Four in each channel, two bits apart
        CHECK(texture(dev,1,1,D3DFMT_A8R8G8B8,&each[i]) && paint_texture(each[i],NULL,0,c));
        HR(IDirect3DDevice9_SetTexture(dev,i,(IDirect3DBaseTexture9 *)each[i]));
        sprintf(source+strlen(source),"dcl_2d s%d\n",i);
    }
    strcat(source,"mov r0, c1.z\n");
    for (int i=0;i<16;i++) sprintf(source+strlen(source),"texld r1, c1, s%d\nadd r0, r0, r1\n",i);
    strcat(source,"mov oC0, r0\n");
    CHECK(use_pixel(dev,source,NULL) && wipe(dev,0) && put(dev,AREA(10,10,30,30),0,1,1) && sample(dev,target,&got));
    PROMISE(got==0x55555555,"sixteen samplers give %08lx not 55555555",got);
    for (int i=0;i<16;i++) {
        HR(IDirect3DDevice9_SetTexture(dev,i,NULL));
        CHECK(!IDirect3DTexture9_Release(each[i]));
    }
    // Four targets at once
    CHECK(caps.NumSimultaneousRTs==4 && use_pixel(dev,"ps_3_0\ndef c1, 0.2, 0.4, 0.6, 0.8\nmov oC0, c1.x\nmov oC1, c1.y\nmov oC2, c1.z\nmov oC3, c1.w\n",NULL));
    for (int i=1;i<4;i++) {
        HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&more[i],NULL));
        HR(IDirect3DDevice9_SetRenderTarget(dev,i,more[i]));
    }
    REFUSED(IDirect3DDevice9_SetRenderTarget(dev,4,more[1]));
    more[0]=target;
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0,1,1));
    for (int i=0;i<4;i++) {
        if (i) HR(IDirect3DDevice9_SetRenderTarget(dev,i,NULL));
        CHECK(sample(dev,more[i],&got));
        PROMISE(got==0x33333333u*(i+1),"target %d is %08lx",i,got);
        if (i) CHECK(!IDirect3DSurface9_Release(more[i]));
    }
    HR(IDirect3DDevice9_SetPixelShader(dev,NULL));
    // Eight lights from the front, each with a sixteenth of the brightness
    struct { float x, y, z, nx, ny, nz; } v[4];
    const D3DMATERIAL9 white={.Diffuse={1,1,1,1}};
    for (int i=0;i<4;i++) { v[i].x=i&1 ? 1 : -1; v[i].y=i&2 ? -1 : 1; v[i].z=0.5f; v[i].nx=v[i].ny=0; v[i].nz=-1; }
    CHECK(caps.MaxActiveLights>=8 && caps.MaxUserClipPlanes>=6);
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZ|D3DFVF_NORMAL));
    STATE(D3DRS_LIGHTING,TRUE);
    HR(IDirect3DDevice9_SetMaterial(dev,&white));
    for (int i=0;i<8;i++) {
        const D3DLIGHT9 light={.Type=D3DLIGHT_DIRECTIONAL,.Diffuse={i<4 ? 0.125f : 0,i<4 ? 0 : 0.125f,0.0625f,0},.Direction={0,0,1}};
        HR(IDirect3DDevice9_SetLight(dev,i,&light));
        HR(IDirect3DDevice9_LightEnable(dev,i,TRUE));
    }
    CHECK(wipe(dev,0));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    CHECK(sample(dev,target,&got));
    PROMISE(near_color(got&0xffffff,0x808080,2),"eight lights give %08lx not 808080",got);
    // Six planes. Each cuts another edge or corner of the picture.
    static const float planes[6][4]={{1,0,0,0.75f},{-1,0,0,0.75f},{0,1,0,0.75f},{0,-1,0,0.75f},{1,1,0,1},{-1,-1,0,1}};
    for (int i=0;i<6;i++) HR(IDirect3DDevice9_SetClipPlane(dev,i,planes[i]));
    STATE(D3DRS_CLIPPLANEENABLE,63);
    CHECK(wipe(dev,0));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    CHECK(picture(dev,target,shot));
    int wrong=0;
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        const float px=(x+0.5f)/SIDE*2-1, py=1-(y+0.5f)/SIDE*2;
        int inside=1, edge=0;
        for (int i=0;i<6;i++) { const float d=planes[i][0]*px+planes[i][1]*py+planes[i][3]; inside&=d>0; edge|=fabsf(d)<0.04f; }
        wrong+=!edge && inside!=(shot[y*SIDE+x]!=0);
    }
    PROMISE(!wrong,"six planes leave %d pixels wrong",wrong);
    STATE(D3DRS_CLIPPLANEENABLE,0);
    STATE(D3DRS_LIGHTING,FALSE);
    for (int i=0;i<8;i++) HR(IDirect3DDevice9_LightEnable(dev,i,FALSE));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    KEPT;
    puts("PASS largest sizes, sixteen samplers, four targets, eight lights and six planes");
    return 1;
}

// Smaller promises: lines, the choice of levels, mirrored coordinates, the second color, slopes and brightness
static int looks(IDirect3DDevice9 *dev,IDirect3DSurface9 *target) {
    IDirect3DTexture9 *t, *bump;
    IDirect3DSurface9 *depth;
    D3DLOCKED_RECT l;
    DWORD got;
    // The last point of a line belongs to the next one. Both ends are left open here.
    Vertex p[5]={{10,20,0.5f,1,0xffffffff,0,0},{40,20,0.5f,1,0xffffffff,0,0},{10,30,0.5f,1,0xffffffff,0,0},{40,30,0.5f,1,0xffffffff,0,0},{40,50,0.5f,1,0xffffffff,0,0}};
    CHECK(wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_LINELIST,1,p,sizeof *p));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_LINESTRIP,2,p+2,sizeof *p));
    CHECK(picture(dev,target,shot));
    int wrong=0;
    for (int y=0;y<SIDE;y++) for (int x=0;x<SIDE;x++) {
        const int on=((y==20 || y==30) && x>10 && x<39) || (x==40 && y>31 && y<49), end=x>=9 && x<=41 && y>=19 && y<=51 && !on && (x<=11 || x>=38);
        wrong+=!end && on!=(shot[y*SIDE+x]==0xffffffff);
    }
    PROMISE(!wrong,"lines have %d wrong pixels",wrong);
    // The largest point, in the middle of the picture
    D3DCAPS9 caps;
    HR(IDirect3DDevice9_GetDeviceCaps(dev,&caps));
    p[0].x=p[0].y=SIDE/2;
    STATE(D3DRS_POINTSIZE,bits(SIDE));
    CHECK(caps.MaxPointSize>=SIDE && wipe(dev,0xff000000));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_POINTLIST,1,p,sizeof *p));
    CHECK(picture(dev,target,shot));
    wrong=0;
    for (int y=1;y<SIDE-1;y++) for (int x=1;x<SIDE-1;x++) wrong+=shot[y*SIDE+x]!=0xffffffff;
    PROMISE(!wrong,"the largest point misses %d pixels",wrong);
    STATE(D3DRS_POINTSIZE,bits(1));
    // Each level has its own color.
    static const DWORD tints[]={0xff800000,0xff008000,0xff000080,0xff808000,0xff008080};
    CHECK(texture(dev,16,0,D3DFMT_A8R8G8B8,&t));
    for (int i=0;i<5;i++) {
        HR(IDirect3DTexture9_LockRect(t,i,&l,NULL,0));
        for (int y=0;y<16>>i;y++) for (int x=0;x<16>>i;x++) ((DWORD *)((BYTE *)l.pBits+y*l.Pitch))[x]=tints[i];
        HR(IDirect3DTexture9_UnlockRect(t,i));
    }
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1); STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_POINT);
    for (int i=-1;i<=2;i++) {
        const float bias=(float)i;
        SAMPLER(D3DSAMP_MIPMAPLODBIAS,bits(bias));
        CHECK(wipe(dev,0) && put(dev,AREA(16,16,24,24),0,1,1) && sample(dev,target,&got)); // Half size, so the second level
        PROMISE(got==tints[1+i],"a bias of %d levels gives %08lx not %08lx",i,got,tints[1+i]);
    }
    SAMPLER(D3DSAMP_MIPMAPLODBIAS,0);
    // Squeezed in one direction only. Several samples along it make a sharper level possible.
    DWORD even;
    SAMPLER(D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
    CHECK(wipe(dev,0) && put(dev,AREA(16,20,32,22),0,1,1) && sample(dev,target,&even));
    SAMPLER(D3DSAMP_MINFILTER,D3DTEXF_ANISOTROPIC);
    SAMPLER(D3DSAMP_MAXANISOTROPY,8);
    CHECK(wipe(dev,0) && put(dev,AREA(16,20,32,22),0,1,1) && sample(dev,target,&got));
    PROMISE(even==tints[3] && (got==tints[0] || got==tints[1]),"squeezed eight times: level color %08lx, with anisotropy %08lx",even,got);
    SAMPLER(D3DSAMP_MINFILTER,D3DTEXF_POINT);
    SAMPLER(D3DSAMP_MAXANISOTROPY,1);
    SAMPLER(D3DSAMP_MIPFILTER,D3DTEXF_NONE);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    // Mirrored once around zero, then the edge
    CHECK(texture(dev,2,1,D3DFMT_A8R8G8B8,&t) && paint_texture(t,&AREA(0,0,1,2),0,0xffff0000) && paint_texture(t,&AREA(1,0,2,2),0,0xff00ff00));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)t));
    SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_MIRRORONCE);
    Vertex v[4];
    quad(v,AREA(16,16,24,24),0,1,1);
    for (int i=0;i<4;i++) v[i].u=i&1 ? 2.f : -2.f;
    CHECK(wipe(dev,0));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
    CHECK(picture(dev,target,shot));
    for (int x=0;x<8;x++) PROMISE(shot[20*SIDE+16+x]==("GGGRRGGG"[x]=='R' ? 0xffff0000 : 0xff00ff00),"mirrored once: pixel %d is %08lx",x,shot[20*SIDE+16+x]);
    SAMPLER(D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP);
    HR(IDirect3DDevice9_SetTexture(dev,0,NULL));
    CHECK(!IDirect3DTexture9_Release(t));
    // The second color of a vertex as an argument
    struct { float x, y, z, w; DWORD diffuse, second; } two[4];
    for (int i=0;i<4;i++) { two[i].x=i&1 ? 30 : 10; two[i].y=i&2 ? 30 : 10; two[i].z=0.5f; two[i].w=1; two[i].diffuse=0xff102030; two[i].second=0x00a0b0c0; }
    HR(IDirect3DDevice9_SetFVF(dev,D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_SPECULAR));
    STAGE(0,D3DTSS_COLORARG1,D3DTA_SPECULAR);
    CHECK(wipe(dev,0));
    HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,two,sizeof *two));
    CHECK(sample(dev,target,&got));
    PROMISE((got&0xffffff)==0xa0b0c0,"the second color is %08lx",got);
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    // A bump map without a direction, whose brightness halves the texture behind it
    CHECK(texture(dev,1,1,D3DFMT_X8L8V8U8,&bump) && paint_texture(bump,NULL,0,0x00800000) && texture(dev,1,1,D3DFMT_A8R8G8B8,&t) && paint_texture(t,NULL,0,0xff80c040));
    HR(IDirect3DDevice9_SetTexture(dev,0,(IDirect3DBaseTexture9 *)bump));
    HR(IDirect3DDevice9_SetTexture(dev,1,(IDirect3DBaseTexture9 *)t));
    STAGE(0,D3DTSS_COLOROP,D3DTOP_BUMPENVMAPLUMINANCE); STAGE(0,D3DTSS_COLORARG1,D3DTA_TEXTURE); STAGE(0,D3DTSS_COLORARG2,D3DTA_CURRENT);
    STAGE(0,D3DTSS_BUMPENVLSCALE,bits(1)); STAGE(0,D3DTSS_BUMPENVLOFFSET,0);
    STAGE(1,D3DTSS_COLOROP,D3DTOP_SELECTARG1); STAGE(1,D3DTSS_COLORARG1,D3DTA_TEXTURE); STAGE(1,D3DTSS_TEXCOORDINDEX,0);
    CHECK(wipe(dev,0) && put(dev,AREA(10,10,30,30),0xffffffff,1,1) && sample(dev,target,&got));
    PROMISE(near_color(got&0xffffff,0x406020,2),"a bump map with half brightness gives %08lx not 406020",got);
    STAGE(0,D3DTSS_BUMPENVLSCALE,0);
    STAGE(0,D3DTSS_COLOROP,D3DTOP_MODULATE); STAGE(1,D3DTSS_COLOROP,D3DTOP_DISABLE); STAGE(1,D3DTSS_TEXCOORDINDEX,1);
    for (int i=0;i<2;i++) HR(IDirect3DDevice9_SetTexture(dev,i,NULL));
    CHECK(!IDirect3DTexture9_Release(t) && !IDirect3DTexture9_Release(bump));
    // A bias that grows with the slope moves an inclined square, and leaves a flat one where it is.
    HR(IDirect3DDevice9_CreateDepthStencilSurface(dev,SIDE,SIDE,D3DFMT_D24X8,D3DMULTISAMPLE_NONE,0,FALSE,&depth,NULL));
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,depth));
    STATE(D3DRS_ZENABLE,D3DZB_TRUE);
    for (int flat=0;flat<2;flat++) for (int biased=0;biased<2;biased++) {
        quad(v,AREA(0,0,SIDE,SIDE),0xff0000ff,1,1);
        for (int i=0;i<4;i++) v[i].z=flat || !(i&1) ? 0.1f : 0.74f;
        HR(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0));
        STATE(D3DRS_ZFUNC,D3DCMP_ALWAYS);
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        for (int i=0;i<4;i++) v[i].color=0xffff0000;
        STATE(D3DRS_ZFUNC,D3DCMP_LESS);
        STATE(D3DRS_SLOPESCALEDEPTHBIAS,biased ? bits(-1) : 0);
        HR(IDirect3DDevice9_DrawPrimitiveUP(dev,D3DPT_TRIANGLESTRIP,2,v,sizeof *v));
        STATE(D3DRS_SLOPESCALEDEPTHBIAS,0);
        CHECK(sample(dev,target,&got));
        PROMISE(got==(biased && !flat ? 0xffff0000 : 0xff0000ff),"slope bias, flat %d, biased %d: %08lx",flat,biased,got);
    }
    STATE(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
    CHECK(!IDirect3DSurface9_Release(depth));
    KEPT;
    puts("PASS lines, chosen levels, anisotropy, mirroring once, the second color, bright bump maps and slopes");
    return 1;
}

static int promises(IDirect3DDevice9 *dev) {
    IDirect3DSurface9 *back, *target, *depth=NULL;
    HR(IDirect3DDevice9_GetRenderTarget(dev,0,&back));
    if (IDirect3DDevice9_GetDepthStencilSurface(dev,&depth)==D3D_OK) HR(IDirect3DDevice9_SetDepthStencilSurface(dev,NULL));
    HR(IDirect3DDevice9_CreateRenderTarget(dev,SIDE,SIDE,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&target,NULL));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,target));
    HR(IDirect3DDevice9_SetFVF(dev,VERTEX));
    STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    STATE(D3DRS_LIGHTING,FALSE);
    STATE(D3DRS_ZENABLE,D3DZB_FALSE);
    CHECK(offered(dev) && conversions(dev) && undrawn(dev));
    HR(IDirect3DDevice9_BeginScene(dev));
    CHECK(blend_table(dev,target) && stencil_table(dev,target) && stage_rest(dev,target) && elements(dev,target) && limits_kept(dev,target) && looks(dev,target));
    HR(IDirect3DDevice9_EndScene(dev));
    HR(IDirect3DDevice9_SetRenderTarget(dev,0,back));
    if (depth) { HR(IDirect3DDevice9_SetDepthStencilSurface(dev,depth)); IDirect3DSurface9_Release(depth); }
    CHECK(!IDirect3DSurface9_Release(target));
    IDirect3DSurface9_Release(back);
    return 1;
}
