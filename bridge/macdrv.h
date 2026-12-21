#pragma once
#include <dlfcn.h>
#include <pthread.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CADisplayLink.h>
#import <AppKit/NSView.h>

API_AVAILABLE(macos(14.0))
@interface LMViewReady : NSObject { BOOL sawRefresh; }
@property(nonatomic,strong) dispatch_semaphore_t ready;
- (void)refresh:(CADisplayLink *)link;
@end

@implementation LMViewReady
- (void)refresh:(CADisplayLink *)link {
    // The first callback can already be pending at attachment. Wait for
    // a full display interval before acquiring a drawable at the new size.
    if (!sawRefresh) {
        sawRefresh=YES;
        return;
    }
    auto signal=_ready;
    [link invalidate];
    fprintf(stderr,"Metal restored view refresh complete\n");
    dispatch_semaphore_signal(signal);
}
@end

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

#ifdef __x86_64__
// Both setup and cancellation run on the main queue. The submitted blocks
// retain this attachment, never a later view that reused the same HWND.
static bool commitView(CAMetalLayer *attached, bool restoring) {
    if (pthread_main_np()) {
        [CATransaction flush];
        return true;
    }
    auto ready = dispatch_semaphore_create(0);
    __block id link = nil;
    dispatch_async(dispatch_get_main_queue(), ^{
        [CATransaction flush];
        if (@available(macOS 14.0, *)) {
            for (CALayer *node = restoring ? attached : nil; node; node = node.superlayer) {
                id target = node.delegate;
                if (![target isKindOfClass:NSClassFromString(@"NSView")]) continue;
                LMViewReady *listener = [LMViewReady new];
                listener.ready = ready;
                link = [(NSView *)target displayLinkWithTarget:listener selector:@selector(refresh:)];
                if (!link) break;
                [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
                return;
            }
        }
        dispatch_semaphore_signal(ready);
    });
    if (!dispatch_semaphore_wait(ready, dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))) return true;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (@available(macOS 14.0, *)) [(CADisplayLink *)link invalidate];
    });
    fprintf(stderr,"Metal view attachment timed out on the main thread\n");
    return false;
}
#endif

static bool attachView(uint32_t hwnd, id<MTLDevice> device) {
#ifndef __x86_64__
    // The ARM64 runner ABI must be verified before dereferencing a private table.
    (void)hwnd;
    (void)device;
    return false;
#else
    if (!view) {
        // A suspended view retains its owner until full device teardown.
        bool restoring = owner == hwnd;
        driver = (Driver *)dlsym(RTLD_DEFAULT, "macdrv_functions");
        if (!driver || !driver->acquire || !driver->release || !driver->attach || !driver->layer || !driver->detach) return false;
        auto data = driver->acquire((void *)(uintptr_t)hwnd);
        if (!data) return false;
        if (data->client) view = driver->attach(data->client, (__bridge void *)device);
        driver->release(data);
        if (!view) return false;
        layer = (__bridge CAMetalLayer *)driver->layer(view);
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly = NO;
        if (!layer || !commitView(layer,restoring)) {
            closeView();
            if (restoring) owner = hwnd;
            return false;
        }
        owner = hwnd;
    }
    if (owner != hwnd) return false;
    return true;
#endif
}
