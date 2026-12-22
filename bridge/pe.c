#include "unix.h"
#include "frame.h"

extern IMAGE_DOS_HEADER __ImageBase;

static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static UnixLibrary library;

static BOOL CALLBACK resolve(PINIT_ONCE init, void *param, void **context) {
    (void)init;
    (void)param;
    (void)context;
    return findUnixLibrary(&__ImageBase, &library);
}

__declspec(dllexport) LONG WINAPI LegacyMetalCall(void *request) {
    if (!InitOnceExecuteOnce(&once, resolve, NULL, NULL)) return -10;
    return (*library.dispatch)(library.handle, 0, request);
}
