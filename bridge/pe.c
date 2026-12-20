#include <windows.h>
#include "protocol.h"

typedef LONG (WINAPI *Query)(HANDLE, LPCVOID, ULONG, PVOID, SIZE_T, SIZE_T *);
typedef LONG (WINAPI *Dispatch)(uint64_t, unsigned, void *);
extern IMAGE_DOS_HEADER __ImageBase;

__declspec(dllexport) LONG WINAPI LegacyMetalCall(Request *request) {
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    Query query = (Query)(void *)GetProcAddress(nt, "NtQueryVirtualMemory");
    Dispatch *dispatch = (Dispatch *)(void *)GetProcAddress(nt, "__wine_unix_call_dispatcher");
    if (!query || !dispatch || !*dispatch) return -10;
    uint64_t handle = 0;
    LONG status = query(GetCurrentProcess(), &__ImageBase, 1000, &handle, sizeof(handle), NULL);
    if (status) return status;
    return (*dispatch)(handle, 0, request);
}
