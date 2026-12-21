#pragma once
#include <windows.h>

// Change only the game's Win32 frame. The display remains at desktop resolution.
struct FullscreenWindow {
    HWND window=nullptr;
    RECT bounds{};
    LONG style=0, extended=0;
    bool changing=false;
    static constexpr DWORD frame=WS_OVERLAPPEDWINDOW|WS_POPUP;
    static constexpr DWORD edges=WS_EX_WINDOWEDGE|WS_EX_CLIENTEDGE|WS_EX_DLGMODALFRAME|WS_EX_STATICEDGE;
    static constexpr UINT flags=SWP_FRAMECHANGED|SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOOWNERZORDER;

    bool setBits(int index,DWORD mask,DWORD bits) {
        DWORD current=GetWindowLongW(window,index);
        DWORD next=(current & ~mask)|(bits & mask);
        if (current==next) return true;
        SetLastError(0);
        return SetWindowLongW(window,index,next)!=0 || !GetLastError();
    }
    bool move(const RECT &r) {
        return SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,flags);
    }
    bool restore() {
        if (changing) return false;
        if (!window) return true;
        DWORD pid=0;
        if (!GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId()) {
            window=nullptr;
            return true;
        }
        changing=true;
        bool ok=setBits(GWL_STYLE,frame,style);
        ok=setBits(GWL_EXSTYLE,edges,extended) && ok;
        ok=move(bounds) && ok;
        changing=false;
        if (ok) window=nullptr;
        return ok;
    }
    bool enter(HWND target) {
        if (changing) return false;
        if (window) return window==target;
        if (!IsWindow(target)) return false;
        // A minimized window has no usable client. Defer placement until
        // Restore publishes the primary after the game reopens its window.
        if (!IsWindowVisible(target) || IsIconic(target)) return true;
        style=GetWindowLongW(target,GWL_STYLE);
        extended=GetWindowLongW(target,GWL_EXSTYLE);
        if (style & (WS_CHILD|WS_MAXIMIZE)) return false;
        MONITORINFO info{};
        info.cbSize=sizeof info;
        if (!GetWindowRect(target,&bounds) ||
            !GetMonitorInfoW(MonitorFromWindow(target,MONITOR_DEFAULTTONEAREST),&info)) return false;
        changing=true;
        window=target;
        bool ok=setBits(GWL_STYLE,frame,WS_POPUP) && setBits(GWL_EXSTYLE,edges,0) && move(info.rcMonitor);
        changing=false;
        if (!ok) restore();
        return ok;
    }
};
