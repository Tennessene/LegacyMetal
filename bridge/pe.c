#include <windows.h>
#include "frame.h"

typedef LONG (WINAPI *Query)(HANDLE, LPCVOID, ULONG, PVOID, SIZE_T, SIZE_T *);
typedef LONG (WINAPI *Dispatch)(uint64_t, unsigned, void *);
extern IMAGE_DOS_HEADER __ImageBase;

static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static Dispatch *dispatch;
static uint64_t handle;

static BOOL CALLBACK resolve(PINIT_ONCE init, void *param, void **context) {
    (void)init;
    (void)param;
    (void)context;
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    Query query = (Query)(void *)GetProcAddress(nt, "NtQueryVirtualMemory");
    dispatch = (Dispatch *)(void *)GetProcAddress(nt, "__wine_unix_call_dispatcher");
    if (!query || !dispatch || !*dispatch) return FALSE;
    LONG status = query(GetCurrentProcess(), &__ImageBase, 1000, &handle, sizeof(handle), NULL);
    return !status && handle;
}

__declspec(dllexport) LONG WINAPI LegacyMetalCall(void *request) {
    if (!InitOnceExecuteOnce(&once, resolve, NULL, NULL)) return -10;
    return (*dispatch)(handle, 0, request);
}
