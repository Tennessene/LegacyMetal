#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL primary %d %s\n",__LINE__,#e); return 0; } } while (0)
#define OK(e) do { HRESULT hr=(e); if (hr!=DD_OK) { printf("FAIL primary %s %08lx\n",#e,(unsigned long)hr); return 0; } } while (0)

enum { BG=0x173b58, INK=0x83b5ea };
static int client_rect(HWND win, RECT *r) {
    POINT origin={0};
    return GetClientRect(win,r) && ClientToScreen(win,&origin) && OffsetRect(r,origin.x,origin.y);
}

static int compare(IDirectDrawSurface *primary, RECT client, const DWORD *expected, const char *label) {
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(primary,&client,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
    int w=client.right-client.left, h=client.bottom-client.top;
    for (int y=0;y<h;y++) {
        const DWORD *row=(const DWORD *)((const char *)l.lpSurface+y*l.lPitch);
        for (int x=0;x<w;x++) {
            if ((row[x]&0xffffff)!=expected[y*w+x]) {
                printf("FAIL primary %s (%d,%d) %08lx expected %08lx\n",label,x,y,row[x],expected[y*w+x]);
                IDirectDrawSurface_Unlock(primary,l.lpSurface);
                return 0;
            }
        }
    }
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    printf("PASS primary %s %dx%d\n",label,w,h);
    return 1;
}

static int updates(HWND win, IDirectDrawSurface *primary, IDirectDrawSurface *src, int project,
                   RECT client, DWORD *expected) {
    int w=client.right-client.left, h=client.bottom-client.top;
    DDBLTFX fx={.dwSize=sizeof fx};
    fx.dwFillColor=BG;
    OK(IDirectDrawSurface_Blt(src,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    OK(IDirectDrawSurface_Blt(primary,&client,src,NULL,DDBLT_WAIT,NULL));
    for (int i=0;i<w*h;i++) expected[i]=BG;

    // Mutate the source immediately. A saved pointer to it cannot reconstruct the background.
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(src,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<16;y++) for (int x=0;x<16;x++)
        ((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]=1+x+16*y;
    OK(IDirectDrawSurface_Unlock(src,l.lpSurface));

    RECT crop={1,2,8,7};
    RECT pieces[]={{-2,12,5,17},{w-3,18,w+4,23},{25,-1,32,4},{34,h-2,41,h+3},{-12,-10,-5,-5}};
    for (unsigned i=0;i<sizeof pieces/sizeof *pieces;i++) {
        RECT dst=pieces[i];
        OffsetRect(&dst,client.left,client.top);
        OK(IDirectDrawSurface_Blt(primary,&dst,src,&crop,DDBLT_WAIT,NULL));
        for (int y=0;y<5;y++) for (int x=0;x<7;x++) {
            int px=pieces[i].left+x,py=pieces[i].top+y;
            if (px>=0 && px<w && py>=0 && py<h) expected[py*w+px]=34+x+16*y;
        }
    }
    CHECK(compare(primary,client,expected,"edges"));

    RECT from={1,2,4,4}, dst={-2,-1,5,4};
    OffsetRect(&dst,client.left,client.top);
    OK(IDirectDrawSurface_Blt(primary,&dst,src,&from,DDBLT_WAIT,NULL));
    const int columns[]={0,0,1,1,2};
    for (int y=0;y<4;y++) for (int x=0;x<5;x++) expected[y*w+x]=34+columns[x]+16*(y/2);
    CHECK(compare(primary,client,expected,"offset stretch"));

    RECT fill={client.left+1,client.top+1,client.left+4,client.top+3};
    fx.dwFillColor=INK;
    OK(IDirectDrawSurface_Blt(primary,&fill,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    for (int y=1;y<3;y++) for (int x=1;x<4;x++) expected[y*w+x]=INK;
    CHECK(compare(primary,client,expected,"fill"));
    RECT empty={client.left,client.top,client.left,client.bottom};
    CHECK(IDirectDrawSurface_Blt(primary,&empty,src,&from,0,NULL)==DDERR_INVALIDRECT);

    RECT sprite={0,0,4,2}, patch={client.left+31,client.top+8,client.left+39,client.top+12};
    DDCOLORKEY key={2,2};
    OK(IDirectDrawSurface_SetColorKey(src,DDCKEY_SRCBLT,&key));
    OK(IDirectDrawSurface_Blt(primary,&patch,src,&sprite,DDBLT_WAIT|DDBLT_KEYSRC,NULL));
    for (int y=0;y<4;y++) for (int x=0;x<8;x++) {
        DWORD c=1+x/2+16*(y/2);
        if (c!=2) expected[(y+8)*w+x+31]=c;
    }
    CHECK(compare(primary,client,expected,"source key stretch"));
    OK(IDirectDrawSurface_SetColorKey(src,DDCKEY_SRCBLT,NULL));
    RECT override={client.left-1,client.top+26,client.left+3,client.top+28};
    fx.ddckSrcColorkey=(DDCOLORKEY){2,3};
    OK(IDirectDrawSurface_Blt(primary,&override,src,&sprite,DDBLT_WAIT|DDBLT_KEYSRCOVERRIDE,&fx));
    for (int y=0;y<2;y++) for (int x=0;x<3;x++) {
        DWORD c=2+x+16*y;
        if (c>3) expected[(y+26)*w+x]=c;
    }
    CHECK(compare(primary,client,expected,"source override crop"));

    RECT mask={client.left+32,client.top+9,client.left+36,client.top+11};
    fx.dwFillColor=0x5863ac;
    OK(IDirectDrawSurface_Blt(primary,&mask,NULL,NULL,DDBLT_WAIT|DDBLT_COLORFILL,&fx));
    for (int y=9;y<11;y++) for (int x=32;x<36;x++) expected[y*w+x]=0x5863ac;
    DDCOLORKEY destKey={0x5863ac,0x5863ac};
    OK(IDirectDrawSurface_SetColorKey(primary,DDCKEY_DESTBLT,&destKey));
    OK(IDirectDrawSurface_Blt(primary,&patch,src,&sprite,DDBLT_WAIT|DDBLT_KEYDEST,NULL));
    int unchanged=0;
    if (!project) {
        OK(IDirectDrawSurface_Lock(primary,&mask,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
        unchanged=(*(DWORD *)l.lpSurface&0xffffff)==0x5863ac;
        OK(IDirectDrawSurface_Unlock(primary,NULL));
    }
    if (unchanged) {
        CHECK(compare(primary,client,expected,"unchanged destination control"));
        puts("DIVERGENCE builtin destination key left primary unchanged");
    } else {
        for (int y=0;y<4;y++) for (int x=0;x<8;x++) {
            DWORD *c=&expected[(y+8)*w+x+31];
            if (*c==0x5863ac) *c=1+x/2+16*(y/2);
        }
        CHECK(compare(primary,client,expected,"destination key"));
    }
    OK(IDirectDrawSurface_SetColorKey(primary,DDCKEY_DESTBLT,NULL));
    fx.dwFillColor=INK;
    if (project) {
        fx.ddckDestColorkey=(DDCOLORKEY){1,4};
        fx.ddckSrcColorkey=(DDCOLORKEY){17,18};
        RECT second={0,1,4,3};
        OK(IDirectDrawSurface_Blt(primary,&patch,src,&second,DDBLT_WAIT|DDBLT_KEYDESTOVERRIDE|DDBLT_KEYSRCOVERRIDE,&fx));
        for (int y=0;y<4;y++) for (int x=0;x<8;x++) {
            DWORD *c=&expected[(y+8)*w+x+31];
            DWORD s=17+x/2+16*(y/2);
            if (*c>=1 && *c<=4 && s>18) *c=s;
        }
        CHECK(compare(primary,client,expected,"combined key overrides"));
        CHECK(IDirectDrawSurface_Blt(primary,&patch,src,&sprite,DDBLT_KEYDEST,NULL)==DDERR_INVALIDPARAMS);
        fx.ddckSrcColorkey=(DDCOLORKEY){3,1};
        CHECK(IDirectDrawSurface_Blt(primary,&patch,src,&sprite,DDBLT_KEYSRCOVERRIDE,&fx)==DDERR_INVALIDPARAMS);
    }

    RECT write={client.left+7,client.top+9,client.left+18,client.top+12};
    OK(IDirectDrawSurface_Lock(primary,&write,&l,DDLOCK_WAIT|DDLOCK_WRITEONLY,NULL));
    CHECK(l.lPitch>=44);
    for (int y=0;y<3;y++) for (int x=0;x<11;x++) {
        DWORD color=0x234501+x+16*y;
        ((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]=color;
        expected[(y+9)*w+x+7]=color;
    }
    if (project) {
        CHECK(IDirectDrawSurface_Unlock(primary,(BYTE *)l.lpSurface+4)==DDERR_INVALIDPARAMS);
        CHECK(IDirectDrawSurface_Blt(primary,&write,src,&from,0,NULL)==DDERR_SURFACEBUSY);
    }
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    CHECK(compare(primary,client,expected,"write-only lock"));
    OK(IDirectDrawSurface_Lock(primary,&write,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<3;y++) for (int x=0;x<11;x++) {
        DWORD *pixel=(DWORD *)((BYTE *)l.lpSurface+y*l.lPitch)+x;
        CHECK((*pixel&0xffffff)==expected[(y+9)*w+x+7]);
        if (x==y+1) expected[(y+9)*w+x+7]=*pixel=0x913572;
    }
    OK(IDirectDrawSurface_Unlock(primary,NULL));
    CHECK(compare(primary,client,expected,"read-modify-write lock"));
    if (project) {
        CHECK(IDirectDrawSurface_Unlock(primary,NULL)==DDERR_NOTLOCKED);
        CHECK(IDirectDrawSurface_Lock(primary,&write,&l,DDLOCK_READONLY|DDLOCK_WRITEONLY,NULL)==DDERR_INVALIDPARAMS);
    }

    if (project) {
        RECT read={client.left+1,client.top+1,client.left+4,client.top+3};
        OK(IDirectDrawSurface_Lock(primary,&read,&l,DDLOCK_WAIT|DDLOCK_READONLY,NULL));
        CHECK(l.lPitch>=12);
        for (int y=0;y<2;y++) for (int x=0;x<3;x++)
            CHECK((((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]&0xffffff)==INK);
        CHECK(IDirectDrawSurface_Blt(primary,&fill,NULL,NULL,DDBLT_COLORFILL,&fx)==DDERR_SURFACEBUSY);
        OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
        read.left=client.left-1;
        CHECK(IDirectDrawSurface_Lock(primary,&read,&l,DDLOCK_READONLY,NULL)==DDERR_INVALIDRECT);
        puts("PASS primary sublock and busy state");
        RECT box;
        CHECK(GetWindowRect(win,&box));
        CHECK(MoveWindow(win,110,130,box.right-box.left+32,box.bottom-box.top+24,TRUE));
        RECT larger;
        CHECK(client_rect(win,&larger));
        int nw=larger.right-larger.left,nh=larger.bottom-larger.top;
        CHECK(nw==w+32 && nh==h+24);
        for (int y=h-1;y>=0;y--) {
            memmove(expected+y*nw,expected+y*w,w*sizeof(DWORD));
            memset(expected+y*nw+w,0,(nw-w)*sizeof(DWORD));
        }
        memset(expected+h*nw,0,(nh-h)*nw*sizeof(DWORD));
        RECT update={larger.right-3,larger.bottom-2,larger.right,larger.bottom};
        OK(IDirectDrawSurface_Blt(primary,&update,src,&from,DDBLT_WAIT,NULL));
        for (int y=0;y<2;y++) for (int x=0;x<3;x++) expected[(nh-2+y)*nw+nw-3+x]=34+x+16*y;
        CHECK(compare(primary,larger,expected,"resize"));
        CHECK(MoveWindow(win,box.left,box.top,box.right-box.left,box.bottom-box.top,TRUE));
        CHECK(client_rect(win,&client) && client.right-client.left==w && client.bottom-client.top==h);
        for (int y=0;y<h;y++) memmove(expected+y*w,expected+y*nw,w*sizeof(DWORD));
        OK(IDirectDrawSurface_Blt(primary,&fill,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
        CHECK(compare(primary,client,expected,"shrink"));
    }
    return 1;
}

int test_primary(HWND win,IDirectDrawSurface *primary,IDirectDrawSurface *src,int project) {
    RECT r;
    CHECK(client_rect(win,&r));
    int w=r.right-r.left,h=r.bottom-r.top;
    CHECK(w>=64 && h>=64 && w<=4096 && h<=4096);
    DWORD *expected=calloc((w+32)*(h+24),sizeof(DWORD));
    CHECK(expected);
    int ok=updates(win,primary,src,project,r,expected);
    free(expected);
    return ok;
}

enum { SW=16, SH=8 };
static int poke(IDirectDrawSurface *s,DWORD *model,int x,int y,DWORD color) {
    RECT one={x,y,x+1,y+1};
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(s,&one,&l,DDLOCK_WAIT,NULL));
    *(DWORD *)l.lpSurface=model[y*SW+x]=color;
    OK(IDirectDrawSurface_Unlock(s,l.lpSurface));
    return 1;
}

static int stretched(IDirectDrawSurface *primary,RECT client,const DWORD *model,const char *label) {
    int w=client.right-client.left,h=client.bottom-client.top;
    DWORD *expected=malloc(w*h*sizeof(DWORD));
    CHECK(expected);
    for (int y=0;y<h;y++) for (int x=0;x<w;x++) expected[y*w+x]=model[y*SH/h*SW+x*SW/w];
    int ok=compare(primary,client,expected,label);
    free(expected);
    return ok;
}

// Small source edits followed by full-client draws. tools/crossover.sh checks the upload
// sizes of every frame whose first pixel is 6b1d00, so no step may change that pixel.
static int test_bounded(IDirectDraw *dd,IDirectDrawSurface *primary,RECT client) {
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=SW,.dwHeight=SH};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *s=NULL,*twin=NULL,*other=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&s,NULL));
    OK(IDirectDraw_CreateSurface(dd,&d,&other,NULL));
    OK(IDirectDraw_DuplicateSurface(dd,s,&twin));
    DWORD model[SW*SH];
    DDSURFACEDESC l={.dwSize=sizeof l};
    DDBLTFX fx={.dwSize=sizeof fx};
    OK(IDirectDrawSurface_Lock(s,NULL,&l,DDLOCK_WAIT,NULL));
    for (int y=0;y<SH;y++) for (int x=0;x<SW;x++)
        ((DWORD *)((BYTE *)l.lpSurface+y*l.lPitch))[x]=model[y*SW+x]=0x6b1d00+16*y+x;
    OK(IDirectDrawSurface_Unlock(s,NULL));
#define DRAW(source) OK(IDirectDrawSurface_Blt(primary,&client,source,NULL,DDBLT_WAIT,NULL))
    DRAW(s);
    DRAW(s);
    RECT one={5,3,6,4};
    OK(IDirectDrawSurface_Lock(s,&one,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    OK(IDirectDrawSurface_Unlock(s,NULL));
    DRAW(s);
    CHECK(poke(s,model,5,3,0x11aa22));
    DRAW(s);
    CHECK(poke(twin,model,9,6,0x33bb44));
    DRAW(s);
    CHECK(poke(s,model,1,1,0x55cc66));
    CHECK(poke(twin,model,14,5,0x77dd88));
    DRAW(twin);
    CHECK(stretched(primary,client,model,"disjoint source edits"));
    DRAW(s);
    RECT box={2,2,6,4};
    fx.dwFillColor=0x99ee12;
    OK(IDirectDrawSurface_Blt(s,&box,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    for (int y=2;y<4;y++) for (int x=2;x<6;x++) model[y*SW+x]=0x99ee12;
    DRAW(s);
    // The readback must keep the retained upload eligible for a small edit.
    CHECK(stretched(primary,client,model,"source fill"));
    CHECK(poke(s,model,15,7,0xabcd01));
    DRAW(s);
    CHECK(stretched(primary,client,model,"edit after readback"));
    // Another source replaces the retained upload, so the next edit has no base.
    OK(IDirectDrawSurface_Blt(other,NULL,NULL,NULL,DDBLT_COLORFILL|DDBLT_WAIT,&fx));
    DRAW(other);
    CHECK(poke(s,model,7,0,0x1234ab));
    DRAW(s);
    // GDI does not report which pixels it changed.
    HDC dc;
    OK(IDirectDrawSurface_GetDC(s,&dc));
    CHECK(SetPixelV(dc,8,4,RGB(1,2,3)));
    OK(IDirectDrawSurface_ReleaseDC(s,dc));
    model[4*SW+8]=0x010203;
    DRAW(s);
#undef DRAW
    CHECK(stretched(primary,client,model,"edit without base"));
    IDirectDrawSurface_Release(other);
    IDirectDrawSurface_Release(twin);
    IDirectDrawSurface_Release(s);
    puts("PASS bounded source edits, duplicate, disjoint, readback and fallbacks");
    return 1;
}

// Each draw is compared with the live source by the verification host.
// The last lock also exercises deferred reads with asynchronous submission.
int test_reuse(HWND win,IDirectDraw *dd,IDirectDrawSurface *primary,IDirectDrawSurface *source) {
    RECT client;
    CHECK(client_rect(win,&client));
    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,.dwWidth=3,.dwHeight=2};
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN|DDSCAPS_SYSTEMMEMORY;
    IDirectDrawSurface *s=NULL;
    OK(IDirectDraw_CreateSurface(dd,&d,&s,NULL));
    DDBLTFX fx={.dwSize=sizeof fx};
    for (int step=0;step<7;step++) {
        if (step==0 || step==2) {
            fx.dwFillColor=0x593102+step;
            OK(IDirectDrawSurface_Blt(s,NULL,NULL,NULL,DDBLT_COLORFILL,&fx));
        } else if (step==1 || step==5) {
            DDSURFACEDESC l={.dwSize=sizeof l};
            OK(IDirectDrawSurface_Lock(s,NULL,&l,step==1?DDLOCK_READONLY:DDLOCK_WAIT,NULL));
            if (step==5) *(DWORD *)l.lpSurface=0x123457;
            OK(IDirectDrawSurface_Unlock(s,NULL));
        } else if (step==3) {
            HDC dc;
            OK(IDirectDrawSurface_GetDC(s,&dc));
            CHECK(SetPixelV(dc,0,0,RGB(234,120,78)));
            OK(IDirectDrawSurface_ReleaseDC(s,dc));
        } else if (step==4) {
            RECT crop={1,1,4,3};
            OK(IDirectDrawSurface_BltFast(s,0,0,source,&crop,DDBLTFAST_WAIT));
        }
        OK(IDirectDrawSurface_Blt(primary,&client,s,NULL,DDBLT_WAIT,NULL));
    }
    IDirectDrawSurface_Release(s);
    RECT one={client.left,client.top,client.left+1,client.top+1};
    DDSURFACEDESC l={.dwSize=sizeof l};
    OK(IDirectDrawSurface_Lock(primary,&one,&l,DDLOCK_READONLY|DDLOCK_WAIT,NULL));
    CHECK((*(DWORD *)l.lpSurface&0xffffff)==0x123457);
    OK(IDirectDrawSurface_Unlock(primary,l.lpSurface));
    puts("PASS repeated full draws and invalidation after fill, GDI, BltFast and Lock");
    return test_bounded(dd,primary,client);
}
