#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL adapters %d %s\n",__LINE__,#e); return 0; } } while (0)
typedef HRESULT (WINAPI *EnumerateA)(LPDDENUMCALLBACKA,void *);
typedef HRESULT (WINAPI *EnumerateW)(LPDDENUMCALLBACKW,void *);
typedef HRESULT (WINAPI *Create)(GUID *,IDirectDraw **,IUnknown *);
static struct { unsigned calls; BOOL more; Create create; } state;

static BOOL accept_adapter(GUID *id,void *context,BOOL valid) {
    if (context!=&state || id || !valid) {
        state.calls=100;
        return FALSE;
    }
    IDirectDraw *dd=NULL;
    if (state.create(id,&dd,NULL)!=DD_OK || !dd || IDirectDraw_Release(dd)!=0) {
        state.calls=100;
        return FALSE;
    }
    ++state.calls;
    return state.more;
}
static BOOL CALLBACK ansi(GUID *id,char *description,char *name,void *context) {
    return accept_adapter(id,context,description && *description && name && *name);
}
static BOOL CALLBACK wide(GUID *id,WCHAR *description,WCHAR *name,void *context) {
    return accept_adapter(id,context,description && *description && name && *name);
}
static BOOL CALLBACK ansi_ex(GUID *id,char *description,char *name,void *context,HMONITOR monitor) {
    return ansi(id,description,monitor ? NULL : name,context);
}
static BOOL CALLBACK wide_ex(GUID *id,WCHAR *description,WCHAR *name,void *context,HMONITOR monitor) {
    return wide(id,description,monitor ? NULL : name,context);
}

int test_adapters(HMODULE dll) {
    const char *names[]={"DirectDrawEnumerateA","DirectDrawEnumerateExA",
                         "DirectDrawEnumerateExW","DirectDrawEnumerateW"};
    FARPROC api[4];
    for (int i=0;i<4;++i) {
        api[i]=GetProcAddress(dll,names[i]);
        CHECK(api[i] && api[i]==GetProcAddress(dll,MAKEINTRESOURCEA(i+9)));
    }
    EnumerateA a=(EnumerateA)(void *)api[0];
    LPDIRECTDRAWENUMERATEEXA ax=(LPDIRECTDRAWENUMERATEEXA)(void *)api[1];
    LPDIRECTDRAWENUMERATEEXW wx=(LPDIRECTDRAWENUMERATEEXW)(void *)api[2];
    EnumerateW w=(EnumerateW)(void *)api[3];
    state.create=(Create)(void *)GetProcAddress(dll,"DirectDrawCreate");
    CHECK(state.create);
    state.calls=0;
    CHECK(a(NULL,NULL)==DDERR_INVALIDPARAMS && w(NULL,NULL)==DDERR_INVALIDPARAMS);
    CHECK(ax(ansi_ex,&state,8)==DDERR_INVALIDPARAMS && wx(wide_ex,&state,8)==DDERR_INVALIDPARAMS);
    CHECK(!state.calls);
    for (int i=0;i<2;++i) {
        state.calls=0;
        state.more=i;
        DWORD flags=i ? DDENUM_ATTACHEDSECONDARYDEVICES | DDENUM_DETACHEDSECONDARYDEVICES |
                        DDENUM_NONDISPLAYDEVICES : 0;
        CHECK(a(ansi,&state)==DD_OK && state.calls==1);
        CHECK(w(wide,&state)==DD_OK && state.calls==2);
        CHECK(ax(ansi_ex,&state,flags)==DD_OK && state.calls==3);
        CHECK(wx(wide_ex,&state,flags)==DD_OK && state.calls==4);
    }
    puts("PASS adapter enumeration ordinals 9-12 and callback device creation");
    return 1;
}
