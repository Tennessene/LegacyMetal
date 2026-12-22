#pragma once
#include <windows.h>
#include <stdint.h>

// Calls the Unix library that Wine pairs with a builtin PE module. The query fails for a
// module loaded as native, which has no such library.
typedef LONG (WINAPI *UnixQuery)(HANDLE, LPCVOID, ULONG, PVOID, SIZE_T, SIZE_T *);
typedef LONG (WINAPI *UnixDispatch)(uint64_t, unsigned, void *);
typedef struct { UnixDispatch *dispatch; uint64_t handle; } UnixLibrary;

static inline BOOL findUnixLibrary(const void *module, UnixLibrary *out) {
    enum { MemoryWineUnixFuncs = 1000 };
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    UnixQuery query = (UnixQuery)(void *)GetProcAddress(nt, "NtQueryVirtualMemory");
    out->dispatch = (UnixDispatch *)(void *)GetProcAddress(nt, "__wine_unix_call_dispatcher");
    out->handle = 0;
    return query && out->dispatch && *out->dispatch &&
           !query(GetCurrentProcess(), module, MemoryWineUnixFuncs, &out->handle, sizeof(out->handle), NULL) &&
           out->handle;
}
