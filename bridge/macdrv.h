#pragma once
#include <dlfcn.h>
// CrossOver 26.3 private macdrv ABI, x86_64. macdrv owns AppKit dispatch.
struct WindowData { void *hwnd, *window, *view, *client; };
struct Driver {
    void *init;
    WindowData *(*acquire)(void *);
    void (*release)(WindowData *);
    void *window, *device, *releaseDevice;
    void *(*attach)(void *, void *);
    void *(*layer)(void *);
    void (*detach)(void *);
};

static Driver *driver;
static void *view;
static CAMetalLayer *layer;
static uint32_t owner;

static void closeView() {
    layer = nil;
    if (view) driver->detach(view);
    view = nullptr;
    owner = 0;
}

static bool attachView(uint32_t hwnd, id<MTLDevice> device) {
#ifndef __x86_64__
    // The ARM64 runner ABI must be verified before dereferencing a private table.
    (void)hwnd;
    (void)device;
    return false;
#else
    if (!view) {
        driver = (Driver *)dlsym(RTLD_DEFAULT, "macdrv_functions");
        if (!driver || !driver->acquire || !driver->release || !driver->attach || !driver->layer || !driver->detach) return false;
        auto data = driver->acquire((void *)(uintptr_t)hwnd);
        if (!data) return false;
        if (data->client) view = driver->attach(data->client, (__bridge void *)device);
        driver->release(data);
        if (!view) return false;
        layer = (__bridge CAMetalLayer *)driver->layer(view);
        if (!layer) { closeView(); return false; }
        owner = hwnd;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly = NO;
    }
    if (owner != hwnd) return false;
    return true;
#endif
}
