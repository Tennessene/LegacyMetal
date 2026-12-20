#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

static void pump(void) {
    MSG msg;
    while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

// The helper owns only this popup. Exit even if the parent probe fails.
int activation_helper(void) {
    HWND popup=CreateWindowExW(WS_EX_TOPMOST,L"STATIC",L"LegacyMetal activation test",
                               WS_POPUP,32,32,120,60,NULL,NULL,NULL,NULL);
    if (!popup) return 1;
    ShowWindow(popup,SW_SHOW);
    SetForegroundWindow(popup);
    DWORD start=GetTickCount();
    while (GetTickCount()-start<8000) {
        pump();
        if (!IsWindow(popup)) return 0;
        Sleep(5);
    }
    DestroyWindow(popup);
    return 2;
}

static HWND foreground_for(DWORD pid,HANDLE child) {
    DWORD start=GetTickCount();
    do {
        pump();
        HWND active=GetForegroundWindow();
        DWORD owner=0;
        if (active && GetWindowThreadProcessId(active,&owner) && owner==pid) return active;
        if (child && WaitForSingleObject(child,0)!=WAIT_TIMEOUT) return NULL;
        Sleep(5);
    } while (GetTickCount()-start<(child ? 30000u : 5000u));
    return NULL;
}

#define CHECK(e) do { if (!(e)) { printf("FAIL process focus %d %s\n",__LINE__,#e); return 0; } } while (0)

int test_process_activation(HWND win,IDirectDrawSurface *front,IDirectDrawSurface *back) {
    WCHAR path[MAX_PATH],command[]=L"probe.exe --activation-helper";
    DWORD length=GetModuleFileNameW(NULL,path,MAX_PATH);
    CHECK(length && length<MAX_PATH);
    CHECK(foreground_for(GetCurrentProcessId(),NULL)==win);
    CHECK(IDirectDrawSurface_IsLost(front)==DD_OK);
    DDSURFACEDESC locked={.dwSize=sizeof locked};
    CHECK(IDirectDrawSurface_Lock(back,NULL,&locked,DDLOCK_WAIT|DDLOCK_READONLY,NULL)==DD_OK);
    STARTUPINFOW startup={.cb=sizeof startup};
    PROCESS_INFORMATION child={0};
    CHECK(CreateProcessW(path,command,NULL,NULL,FALSE,0,NULL,NULL,&startup,&child));
    CloseHandle(child.hThread);
    DWORD launch=GetTickCount();
    HWND other=foreground_for(child.dwProcessId,child.hProcess);
    printf("foreground acquisition ms=%lu\n",GetTickCount()-launch);
    HRESULT frontState=IDirectDrawSurface_IsLost(front);
    HRESULT backState=IDirectDrawSurface_IsLost(back);
    HRESULT restore=IDirectDrawSurface_Restore(front);
    printf("process focus parent=%lu helper=%lu active=%d front=%08lx back=%08lx restore=%08lx\n",
           GetCurrentProcessId(),child.dwProcessId,!!other,(DWORD)frontState,(DWORD)backState,(DWORD)restore);
    if (other) PostMessageW(other,WM_CLOSE,0,0);
    HWND returned=foreground_for(GetCurrentProcessId(),NULL);
    DWORD code=STILL_ACTIVE;
    DWORD start=GetTickCount();
    while (WaitForSingleObject(child.hProcess,5)==WAIT_TIMEOUT && GetTickCount()-start<6000) pump();
    GetExitCodeProcess(child.hProcess,&code);
    CloseHandle(child.hProcess);
    printf("helper exit=%lu returned=%d\n",code,returned==win);
    CHECK(other && code==0 && returned==win);
    CHECK(frontState==DDERR_SURFACELOST && backState==DDERR_SURFACELOST);
    CHECK(restore==DDERR_NOEXCLUSIVEMODE);
    CHECK(IDirectDrawSurface_IsLost(front)==DDERR_SURFACELOST);
    CHECK(IDirectDrawSurface_Restore(front)==DDERR_SURFACEBUSY);
    CHECK(IDirectDrawSurface_Unlock(back,NULL)==DD_OK);
    CHECK(IDirectDrawSurface_Restore(front)==DD_OK);
    CHECK(IDirectDrawSurface_IsLost(back)==DD_OK && IDirectDrawSurface_IsLost(front)==DD_OK);
    puts("PASS cross-process loss, locked back buffer and foreground restoration");
    return 1;
}
