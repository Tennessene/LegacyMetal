#pragma once
#include <windows.h>

// Change only the game's Win32 frame. The display remains at desktop resolution.
struct FullscreenWindow {
    HWND window=nullptr;
    RECT bounds{}, screen{};
    LONG style=0, extended=0;
    bool changing=false, zoomed=false;
    WINDOWPLACEMENT place{};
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
    // Games often size their window to the mode they set, which filled the monitor on
    // period hardware. Here the desktop is larger, so cover the monitor again.
    bool cover() {
        RECT now;
        if (changing || !window || IsIconic(window) || !GetWindowRect(window,&now) || EqualRect(&now,&screen)) return true;
        changing=true;
        bool ok=setBits(GWL_STYLE,frame,WS_POPUP) && setBits(GWL_EXSTYLE,edges,0) && move(screen);
        changing=false;
        return ok;
    }
    // A game in a 640x480 mode reads pointer positions as 640x480 pixels, but the
    // desktop keeps its own size. Keep the pointer inside the mode's area so every
    // position is valid. Windows drops the limit when another window activates, so
    // this runs again with each presented frame.
    bool confined=false;
    void confine(LONG width,LONG height) { confine(RECT{0,0,width,height}); }
    void confine(RECT area) {
        POINT origin{};
        RECT clip, inner;
        if (!window || GetForegroundWindow()!=window || !ClientToScreen(window,&origin) ||
            !GetClipCursor(&clip)) return;
        OffsetRect(&area,origin.x,origin.y);
        // Leave a smaller region chosen by the game alone.
        if (!IntersectRect(&inner,&clip,&area)) inner=area;
        if (!EqualRect(&inner,&clip) && ClipCursor(&inner)) confined=true;
    }
    void release() {
        if (confined && GetForegroundWindow()==window) ClipCursor(nullptr);
        confined=false;
    }
    bool restore() {
        if (changing) return false;
        release();
        if (!window) return true;
        DWORD pid=0;
        if (!GetWindowThreadProcessId(window,&pid) || pid!=GetCurrentProcessId()) {
            window=nullptr;
            return true;
        }
        changing=true;
        bool ok=setBits(GWL_STYLE,frame,style);
        ok=setBits(GWL_EXSTYLE,edges,extended) && ok;
        if (zoomed) {
            // Put back the place to return to first, then maximize over it.
            // Wine can choose a slightly different spot than before, so move there as well.
            ok=SetWindowPlacement(window,&place) && ok;
            zoomed=false;
        }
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
        if (style & WS_CHILD) return false;
        MONITORINFO info{};
        info.cbSize=sizeof info;
        if (!GetWindowRect(target,&bounds) ||
            !GetMonitorInfoW(MonitorFromWindow(target,MONITOR_DEFAULTTONEAREST),&info)) return false;
        screen=info.rcMonitor;
        changing=true;
        window=target;
        zoomed=style & WS_MAXIMIZE;
        place.length=sizeof place;
        if (zoomed && !GetWindowPlacement(target,&place)) zoomed=false;
        bool ok=setBits(GWL_STYLE,frame|(zoomed ? WS_MAXIMIZE : 0),WS_POPUP) && setBits(GWL_EXSTYLE,edges,0) && move(screen);
        changing=false;
        if (!ok) restore();
        return ok;
    }
};
