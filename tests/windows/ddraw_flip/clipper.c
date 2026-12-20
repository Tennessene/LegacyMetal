#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL clipper %d %s\n",__LINE__,#e); return 0; } } while (0)
typedef HRESULT (WINAPI *CreateClipper)(DWORD,IDirectDrawClipper **,IUnknown *);

static int poll_change(IDirectDrawClipper *clip,BOOL expected) {
    BOOL changed=!expected;
    CHECK(IDirectDrawClipper_IsClipListChanged(clip,&changed)==DD_OK && changed==expected);
    changed=TRUE;
    CHECK(IDirectDrawClipper_IsClipListChanged(clip,&changed)==DD_OK && !changed);
    return 1;
}

static int query(IDirectDrawClipper *clip,HWND win,int project) {
    POINT origin={0};
    RECT client;
    CHECK(GetClientRect(win,&client) && ClientToScreen(win,&origin));
    OffsetRect(&client,origin.x,origin.y);
    DWORD size=0;
    CHECK(IDirectDrawClipper_GetClipList(clip,NULL,NULL,&size)==DD_OK);
    CHECK(size>=sizeof(RGNDATAHEADER));
    RGNDATA *data=malloc(size);
    CHECK(data);
    DWORD bytes=size;
    CHECK(IDirectDrawClipper_GetClipList(clip,NULL,data,&bytes)==DD_OK);
    CHECK(bytes==size && data->rdh.iType==RDH_RECTANGLES);
    CHECK(size==sizeof(RGNDATAHEADER)+data->rdh.nCount*sizeof(RECT));
    if (!IsWindowVisible(win)) {
        CHECK(data->rdh.nCount==0 && IsRectEmpty(&data->rdh.rcBound));
    } else {
        CHECK(EqualRect(&client,&data->rdh.rcBound));
        RECT filter={client.left-4,client.top+2,client.left+7,client.top+11};
        CHECK(IDirectDrawClipper_GetClipList(clip,&filter,data,&bytes)==DD_OK);
        filter.left=client.left;
        CHECK(data->rdh.nCount==1 && EqualRect(&filter,&data->rdh.rcBound));
    }
    if (project) {
        bytes=size-1;
        CHECK(IDirectDrawClipper_GetClipList(clip,NULL,data,&bytes)==DDERR_REGIONTOOSMALL);
        CHECK(bytes==size);
    }
    free(data);
    return 1;
}

int test_clipper(HMODULE dll,HWND win,int project) {
    FARPROC proc=GetProcAddress(dll,"DirectDrawCreateClipper");
    CHECK(proc && proc==GetProcAddress(dll,MAKEINTRESOURCEA(7)));
    CreateClipper create=(CreateClipper)(void *)proc;
    IDirectDrawClipper *clip=NULL;
    CHECK(create(0,&clip,NULL)==DD_OK && clip);
    DWORD bytes=0;
    CHECK(IDirectDrawClipper_GetClipList(clip,NULL,NULL,&bytes)==DDERR_NOCLIPLIST);
    HWND helper=CreateWindowA("STATIC","",WS_POPUP,45,55,110,80,NULL,NULL,NULL,NULL);
    CHECK(helper);
    if (project) {
        struct { RGNDATAHEADER header; RECT rect; } list={
            {sizeof(RGNDATAHEADER),RDH_RECTANGLES,1,sizeof(RECT),{1,2,10,11}},
            {1,2,10,11}
        };
        RGNDATA *data=(RGNDATA *)&list;
        CHECK(poll_change(clip,FALSE));
        CHECK(IDirectDrawClipper_SetClipList(clip,data,0)==DD_OK);
        CHECK(IDirectDrawClipper_IsClipListChanged(clip,NULL)==DDERR_INVALIDPARAMS);
        CHECK(poll_change(clip,TRUE));
        CHECK(IDirectDrawClipper_SetClipList(clip,data,0)==DD_OK);
        CHECK(poll_change(clip,FALSE));
        list.rect.right=0;
        CHECK(IDirectDrawClipper_SetClipList(clip,data,0)==DDERR_INVALIDPARAMS);
        CHECK(poll_change(clip,FALSE));
        list.header.rcBound.right=list.rect.right=12;
        CHECK(IDirectDrawClipper_SetClipList(clip,data,0)==DD_OK);
        CHECK(poll_change(clip,TRUE));
        CHECK(IDirectDrawClipper_SetClipList(clip,NULL,0)==DD_OK);
        CHECK(poll_change(clip,TRUE));
    }
    CHECK(IDirectDrawClipper_SetHWnd(clip,0,helper)==DD_OK);
    CHECK(query(clip,helper,project));
    if (project) CHECK(poll_change(clip,TRUE));
    CHECK(IDirectDrawClipper_SetClipList(clip,NULL,0)==DDERR_CLIPPERISUSINGHWND);
    if (project) CHECK(poll_change(clip,FALSE));
    if (IsWindowVisible(win)) {
        CHECK(SetWindowPos(helper,HWND_TOPMOST,50,80,110,80,SWP_SHOWWINDOW|SWP_NOACTIVATE));
        CHECK(query(clip,helper,project));
        if (project) CHECK(poll_change(clip,TRUE));
        CHECK(MoveWindow(helper,81,120,140,90,TRUE));
        CHECK(query(clip,helper,project));
        if (project) CHECK(poll_change(clip,TRUE));
        ShowWindow(helper,SW_HIDE);
        CHECK(query(clip,helper,project));
        if (project) CHECK(poll_change(clip,TRUE));
        puts("PASS visible and moved HWND clip filters");
    }
    CHECK(IDirectDrawClipper_SetHWnd(clip,0,NULL)==DD_OK);
    CHECK(IDirectDrawClipper_GetClipList(clip,NULL,NULL,&bytes)==DDERR_NOCLIPLIST);
    if (project) {
        CHECK(poll_change(clip,TRUE));
        puts("PASS explicit and hidden HWND clip change polling");
    }
    CHECK(IDirectDrawClipper_Release(clip)==0);
    CHECK(DestroyWindow(helper));
    puts("PASS standalone clipper ordinal 7 and hidden HWND list");
    return 1;
}
