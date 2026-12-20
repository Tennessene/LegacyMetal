#pragma once
#include <dlfcn.h>
#include <pthread.h>
#import <QuartzCore/CATransaction.h>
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
        // macdrv attaches the client view on the AppKit thread. Flush that
        // thread's pending layer tree once before acquiring the first drawable.
        if (pthread_main_np()) {
            [CATransaction flush];
        } else {
            auto ready = dispatch_semaphore_create(0);
            dispatch_async(dispatch_get_main_queue(), ^{
                [CATransaction flush];
                dispatch_semaphore_signal(ready);
            });
            if (dispatch_semaphore_wait(ready,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))) {
                fprintf(stderr,"Metal view attachment timed out on the main thread\n");
                closeView();
                return false;
            }
        }
    }
    if (owner != hwnd) return false;
    return true;
#endif
}
