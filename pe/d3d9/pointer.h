#pragma once
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../../bridge/frame.h"

// A fullscreen game believes that the display has its resolution. Here the desktop keeps its own size and
// the picture is stretched over it. So while a fullscreen picture is up, the program's own modules get
// sizes and pointer positions in the game's pixels, as after a mode change on Windows. The real pointer
// can reach the whole picture. Only the import tables of the program are changed. The modules of Windows,
// DirectInput among them, and this DLL keep seeing the desktop.
namespace pointer {

struct View {
    HWND window=nullptr;
    LONG width=0, height=0; // What the game believes
    Box box{};              // Where the picture is in the window
};
static View view;
static SRWLOCK lock=SRWLOCK_INIT;
static HHOOK hook;
static DWORD hooked;

// The first real pixel of a game's pixel, and the game's pixel that a real one belongs to.
static LONG edge(LONG at,LONG from,LONG to) { return LONG((LONGLONG(at)*to+from-1)/from); }
static LONG inside(LONG at,LONG size) { return at<0 ? 0 : at>=size ? size-1 : at; }
static LONG back(LONG at,LONG start,LONG real,LONG size) { return LONG(LONGLONG(inside(at-start,real))*size/real); }
// A place in the middle of the pixel, so that a small movement to either side counts the same.
static LONG middle(LONG at,LONG size,LONG real) {
    at=inside(at,size);
    const LONG first=edge(at,size,real), last=edge(at+1,size,real)-1;
    return inside(last>first ? (first+last)/2 : first,real);
}

struct Now : View {
    POINT origin{};
    bool on=false;
    Now() {
        AcquireSRWLockShared(&lock);
        static_cast<View &>(*this)=view;
        ReleaseSRWLockShared(&lock);
        on=window && !IsIconic(window) && ClientToScreen(window,&origin);
    }
    POINT client(POINT p) const { return {back(p.x,box.x,box.width,width),back(p.y,box.y,box.height,height)}; }
    POINT screen(POINT p) const {
        p=client({p.x-origin.x,p.y-origin.y});
        return {p.x+origin.x,p.y+origin.y};
    }
    POINT real(POINT p) const {
        return {origin.x+LONG(box.x)+middle(p.x-origin.x,width,box.width),origin.y+LONG(box.y)+middle(p.y-origin.y,height,box.height)};
    }
    RECT area() const {
        const LONG x=origin.x+box.x, y=origin.y+box.y;
        return {x,y,x+LONG(box.width),y+LONG(box.height)};
    }
};

static BOOL WINAPI getCursorPos(POINT *p) {
    if (!GetCursorPos(p)) return FALSE;
    const Now now;
    if (now.on) *p=now.screen(*p);
    return TRUE;
}
static BOOL WINAPI setCursorPos(int x,int y) {
    const Now now;
    if (!now.on) return SetCursorPos(x,y);
    // Games put the pointer back to the same place again and again and read how far it went. Movements
    // smaller than one of the game's pixels have to add up, so a pointer that is there already stays.
    POINT at;
    const RECT area=now.area();
    if (GetCursorPos(&at) && PtInRect(&area,at)) {
        at=now.screen(at);
        if (at.x==x && at.y==y) return TRUE;
    }
    at=now.real({x,y});
    return SetCursorPos(at.x,at.y);
}
static BOOL WINAPI getCursorInfo(CURSORINFO *info) {
    if (!GetCursorInfo(info)) return FALSE;
    const Now now;
    if (now.on) info->ptScreenPos=now.screen(info->ptScreenPos);
    return TRUE;
}
static DWORD WINAPI getMessagePos() {
    const DWORD at=GetMessagePos();
    const Now now;
    if (!now.on) return at;
    const POINT p=now.screen({SHORT(LOWORD(at)),SHORT(HIWORD(at))});
    return MAKELONG(p.x,p.y);
}
static BOOL WINAPI clipCursor(const RECT *r) {
    const Now now;
    // The next picture limits the pointer to the picture again.
    if (!r || !now.on) return ClipCursor(r);
    const LONG x=now.origin.x+now.box.x, y=now.origin.y+now.box.y;
    auto across=[&](LONG v) { return x+edge(std::clamp<LONG>(v-now.origin.x,0,now.width),now.width,now.box.width); };
    auto down=[&](LONG v) { return y+edge(std::clamp<LONG>(v-now.origin.y,0,now.height),now.height,now.box.height); };
    const RECT real={across(r->left),down(r->top),across(r->right),down(r->bottom)};
    return ClipCursor(&real);
}
static BOOL WINAPI getClipCursor(RECT *r) {
    if (!GetClipCursor(r)) return FALSE;
    const Now now;
    if (!now.on) return TRUE;
    const POINT first=now.screen({r->left,r->top}), last=now.screen({r->right-1,r->bottom-1});
    *r={first.x,first.y,last.x+1,last.y+1};
    return TRUE;
}
static BOOL WINAPI getClientRect(HWND window,RECT *r) {
    if (!GetClientRect(window,r)) return FALSE;
    const Now now;
    if (now.on && window==now.window) *r={0,0,now.width,now.height};
    return TRUE;
}
static BOOL WINAPI getWindowRect(HWND window,RECT *r) {
    if (!GetWindowRect(window,r)) return FALSE;
    const Now now;
    if (now.on && window==now.window) *r={now.origin.x,now.origin.y,now.origin.x+now.width,now.origin.y+now.height};
    return TRUE;
}
static int WINAPI getSystemMetrics(int index) {
    if (index==SM_CXSCREEN || index==SM_CYSCREEN) {
        const Now now;
        if (now.on) return index==SM_CXSCREEN ? now.width : now.height;
    }
    return GetSystemMetrics(index);
}

// Mouse messages carry their place with them. The program gets a copy, which is changed here.
static LRESULT CALLBACK message(int code,WPARAM w,LPARAM l) {
    if (code==HC_ACTION) {
        auto &m=*reinterpret_cast<MSG *>(l);
        const bool wheel=m.message==WM_MOUSEWHEEL || m.message==WM_MOUSEHWHEEL;
        const bool client=m.message>=WM_MOUSEFIRST && m.message<=WM_MOUSELAST && !wheel;
        const Now now;
        if (now.on) {
            m.pt=now.screen(m.pt);
            // A dialog in front of the picture has its real size, so places inside it stay.
            if ((client || wheel) && (m.hwnd==now.window || IsChild(now.window,m.hwnd))) {
                POINT p={SHORT(LOWORD(m.lParam)),SHORT(HIWORD(m.lParam))};
                if (wheel) p=now.screen(p);
                else {
                    MapWindowPoints(m.hwnd,now.window,&p,1);
                    p=now.client(p);
                    MapWindowPoints(now.window,m.hwnd,&p,1);
                }
                m.lParam=MAKELPARAM(p.x,p.y);
            }
        }
    }
    return CallNextHookEx(nullptr,code,w,l);
}

struct Swap { const char *name; void *ours, *theirs; };
static Swap swaps[]={
#define SWAP(name,ours) {#name,reinterpret_cast<void *>(ours),nullptr}
    SWAP(GetCursorPos,getCursorPos), SWAP(SetCursorPos,setCursorPos), SWAP(GetCursorInfo,getCursorInfo),
    SWAP(GetMessagePos,getMessagePos), SWAP(ClipCursor,clipCursor), SWAP(GetClipCursor,getClipCursor),
    SWAP(GetClientRect,getClientRect), SWAP(GetWindowRect,getWindowRect), SWAP(GetSystemMetrics,getSystemMetrics),
#undef SWAP
};

static void redirect(HMODULE module) {
    auto base=reinterpret_cast<BYTE *>(module);
    auto dos=reinterpret_cast<IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE) return;
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS *>(base+dos->e_lfanew);
    if (nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR_MAGIC) return;
    const auto &where=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!where.VirtualAddress || !where.Size) return;
    for (auto d=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base+where.VirtualAddress);d->Name && d->FirstThunk;d++) {
        if (lstrcmpiA(reinterpret_cast<char *>(base+d->Name),"user32.dll")) continue;
        for (auto slot=reinterpret_cast<void **>(base+d->FirstThunk);*slot;slot++) for (const Swap &s : swaps) {
            if (!s.theirs || *slot!=s.theirs) continue;
            DWORD old;
            if (VirtualProtect(slot,sizeof *slot,PAGE_READWRITE,&old)) {
                *slot=s.ours;
                VirtualProtect(slot,sizeof *slot,old,&old);
            }
            break;
        }
    }
}
static bool ofProgram(HMODULE module) {
    if (module==reinterpret_cast<HMODULE>(&__ImageBase)) return false;
    WCHAR path[1024], windows[MAX_PATH];
    const DWORD length=GetModuleFileNameW(module,path,ARRAYSIZE(path));
    const UINT root=GetWindowsDirectoryW(windows,ARRAYSIZE(windows));
    if (!length || length>=ARRAYSIZE(path) || !root || root>=ARRAYSIZE(windows)) return false;
    if (length>root && path[root]==L'\\' && CompareStringOrdinal(path,root,windows,root,TRUE)==CSTR_EQUAL) return false;
    // DLLs of DirectX that lie beside the game work with the desktop as well.
    const WCHAR *name=wcsrchr(path,L'\\');
    name=name ? name+1 : path;
    for (const WCHAR *other : {L"ddraw.dll",L"d3d8.dll",L"d3d9.dll",L"dinput.dll",L"dinput8.dll"}) if (!lstrcmpiW(name,other)) return false;
    return true;
}
static void redirectProgram() {
    static bool first=true;
    if (first) {
        first=false;
        // Programs may keep the addresses, so this DLL has to stay.
        HMODULE self;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN|GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&view),&self);
        const HMODULE user=GetModuleHandleW(L"user32.dll");
        for (Swap &s : swaps) s.theirs=reinterpret_cast<void *>(GetProcAddress(user,s.name));
    }
    // Newer systems keep this function in kernel32 under another name, older ones in psapi.
    using List=BOOL (WINAPI *)(HANDLE,HMODULE *,DWORD,DWORD *);
    static const auto list=reinterpret_cast<List>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32EnumProcessModules")));
    HMODULE modules[1024];
    DWORD bytes=0;
    if (!list || !list(GetCurrentProcess(),modules,sizeof modules,&bytes)) return redirect(GetModuleHandleW(nullptr));
    const DWORD count=std::min<DWORD>(bytes/sizeof *modules,ARRAYSIZE(modules));
    for (DWORD i=0;i<count;i++) if (ofProgram(modules[i])) redirect(modules[i]);
}

// The window shows a fullscreen picture of this size from now on. Runs with every picture.
static void enter(HWND window,LONG width,LONG height) {
    RECT client;
    if (IsIconic(window) || !GetClientRect(window,&client) || IsRectEmpty(&client)) return;
    View next;
    next.window=window;
    next.width=width;
    next.height=height;
    next.box=picture_box(width,height,client.right,client.bottom);
    AcquireSRWLockExclusive(&lock);
    const bool fresh=view.window!=window;
    view=next;
    if (fresh) {
        redirectProgram();
        const DWORD thread=GetWindowThreadProcessId(window,nullptr);
        if (hook && hooked!=thread) { UnhookWindowsHookEx(hook); hook=nullptr; }
        if (!hook) hook=SetWindowsHookExW(WH_GETMESSAGE,message,nullptr,hooked=thread);
        if (!hook) std::fprintf(stderr,"LegacyMetal cannot change mouse messages, error %lu\n",GetLastError());
    }
    ReleaseSRWLockExclusive(&lock);
}
static void leave(HWND window) {
    AcquireSRWLockExclusive(&lock);
    if (view.window==window) {
        view=View();
        if (hook) UnhookWindowsHookEx(hook);
        hook=nullptr;
    }
    ReleaseSRWLockExclusive(&lock);
}

}
