#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL enumeration %d %s\n",__LINE__,#e); return 0; } } while (0)

struct visit {
    IDirectDrawSurface *a,*b;
    unsigned seen;
    int cancel,drop;
};

static HRESULT WINAPI visit_surface(IDirectDrawSurface *s,DDSURFACEDESC *d,void *context) {
    struct visit *v=context;
    unsigned bit=s==v->a ? 1 : s==v->b ? 2 : 0;
    if (!bit || (v->seen & bit) || d->dwSize!=sizeof *d || d->dwWidth!=(bit==1 ? 8u : 12u))
        v->seen|=4;
    if (v->drop && !v->seen) {
        // Release both application references before the second callback runs.
        IDirectDrawSurface_Release(v->a);
        IDirectDrawSurface_Release(v->b);
    }
    v->seen|=bit;
    d->dwWidth=0;
    IDirectDrawSurface_Release(s);
    return v->cancel ? DDENUMRET_CANCEL : DDENUMRET_OK;
}

int test_enumeration(IDirectDraw *dd) {
    const DWORD all=DDENUMSURFACES_DOESEXIST|DDENUMSURFACES_ALL;
    const DWORD match=DDENUMSURFACES_DOESEXIST|DDENUMSURFACES_MATCH;
    struct visit v={0};
    CHECK(IDirectDraw_EnumSurfaces(dd,all,NULL,&v,visit_surface)==DD_OK && !v.seen);
    CHECK(IDirectDraw_EnumSurfaces(dd,match,NULL,&v,visit_surface)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDraw_EnumSurfaces(dd,all|match,NULL,&v,visit_surface)==DDERR_INVALIDPARAMS);
    CHECK(IDirectDraw_EnumSurfaces(dd,all,NULL,&v,NULL)==DDERR_INVALIDPARAMS);

    DDSURFACEDESC d={.dwSize=sizeof d,.dwFlags=DDSD_CAPS|DDSD_WIDTH|DDSD_HEIGHT,
        .dwWidth=8,.dwHeight=4,.ddsCaps={DDSCAPS_SYSTEMMEMORY|DDSCAPS_OFFSCREENPLAIN}};
    CHECK(IDirectDraw_CreateSurface(dd,&d,&v.a,NULL)==DD_OK);
    d.dwWidth=12;
    CHECK(IDirectDraw_CreateSurface(dd,&d,&v.b,NULL)==DD_OK);
    IDirectDraw2 *two=NULL;
    CHECK(IDirectDraw_QueryInterface(dd,&IID_IDirectDraw2,(void **)&two)==S_OK);
    d.ddsCaps.dwCaps=DDSCAPS_OFFSCREENPLAIN;
    CHECK(IDirectDraw2_EnumSurfaces(two,match,&d,&v,visit_surface)==DD_OK && v.seen==2);
    IDirectDraw2_Release(two);
    v.seen=0;
    CHECK(IDirectDraw_EnumSurfaces(dd,DDENUMSURFACES_DOESEXIST|DDENUMSURFACES_NOMATCH,
                                   &d,&v,visit_surface)==DD_OK && v.seen==1);
    v.seen=0;
    v.cancel=1;
    CHECK(IDirectDraw_EnumSurfaces(dd,all,NULL,&v,visit_surface)==DD_OK && (v.seen==1 || v.seen==2));
    CHECK(IDirectDrawSurface_AddRef(v.a)==2 && IDirectDrawSurface_Release(v.a)==1);
    CHECK(IDirectDrawSurface_AddRef(v.b)==2 && IDirectDrawSurface_Release(v.b)==1);
    v.seen=0;
    v.cancel=0;
    v.drop=1;
    CHECK(IDirectDraw_EnumSurfaces(dd,all,NULL,&v,visit_surface)==DD_OK && v.seen==3);
    v=(struct visit){0};
    CHECK(IDirectDraw_EnumSurfaces(dd,all,NULL,&v,visit_surface)==DD_OK && !v.seen);
    puts("PASS surface enumeration filters, cancellation and callback releases");
    return 1;
}
