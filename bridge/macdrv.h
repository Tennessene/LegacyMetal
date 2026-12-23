#pragma once
#include <dlfcn.h>
#include <pthread.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CADisplayLink.h>
#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CAShapeLayer.h>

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

// Stock Wine has no table of driver functions. Its Cocoa windows still name their HWND,
// so the host can add its own Metal view to one.
@protocol LMWineWindow
@property(readonly) void *hwnd;
@end
@interface LMView : NSView
@property BOOL primed;
@end
@implementation LMView
- (CALayer *)makeBackingLayer { return [CAMetalLayer layer]; }
- (NSView *)hitTest:(NSPoint)point { return nil; } // Wine's own view handles input.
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

static LMView *ownView;
// AppKit work belongs on the main thread. Never wait forever, since that thread can be busy.
static bool onMain(void (^work)(void)) {
    if (pthread_main_np()) {
        work();
        return true;
    }
    auto finished = dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_main_queue(), ^{
        work();
        dispatch_semaphore_signal(finished);
    });
    return !dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC));
}
#ifdef __x86_64__
static LMView *addView(uint32_t hwnd) {
    __block LMView *made = nil;
    __block bool abandoned = false;
    bool ok = onMain(^{
        for (NSWindow *window in abandoned ? @[] : NSApp.windows) {
            if (![window respondsToSelector:@selector(hwnd)]) continue;
            if ((uint32_t)(uintptr_t)((id<LMWineWindow>)window).hwnd != hwnd) continue;
            NSView *content = window.contentView;
            LMView *added = [[LMView alloc] initWithFrame:content.bounds];
            added.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            added.wantsLayer = YES;
            added.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
            [content addSubview:added];
            made = added;
            return;
        }
    });
    if (!ok) abandoned = true;
    return ok ? made : nil;
}
#endif
// The content area also holds a menu bar above the client. Wine counts one unit per
// point, or two in its high-resolution mode.
#ifdef __x86_64__
// macOS drops the first pictures of a new layer without showing them, and sometimes also
// after a pause. A program may draw only once, so repeat the last picture, or black, until
// one is confirmed on the display.
static void primeView(CAMetalLayer *fresh, id<MTLTexture> last) {
    CGSize size = fresh.drawableSize;
    bool repeat = last && last.width==size.width && last.height==size.height && last.pixelFormat==fresh.pixelFormat;
    if (repeat) fresh.framebufferOnly = NO;
    auto queue = [fresh.device newCommandQueue];
    for (int i = 0; queue && i < 10; i++) {
        auto drawable = [fresh nextDrawable];
        if (!drawable) return;
        auto finished = dispatch_semaphore_create(0);
        __block bool visible = false;
        [drawable addPresentedHandler:^(id<MTLDrawable> d) {
            visible = d.presentedTime > 0;
            dispatch_semaphore_signal(finished);
        }];
        auto commands = [queue commandBuffer];
        if (repeat) {
            auto blit = [commands blitCommandEncoder];
            [blit copyFromTexture:last toTexture:drawable.texture];
            [blit endEncoding];
        } else {
            auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
            pass.colorAttachments[0].texture = drawable.texture;
            pass.colorAttachments[0].loadAction = MTLLoadActionClear;
            pass.colorAttachments[0].storeAction = MTLStoreActionStore;
            pass.colorAttachments[0].clearColor = MTLClearColorMake(0,0,0,1);
            [[commands renderCommandEncoderWithDescriptor:pass] endEncoding];
        }
        [commands presentDrawable:drawable];
        [commands commit];
        if (!dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC/4)) && visible) return;
    }
}
#endif
static void placeView(CGSize client, CAMetalLayer *placed) {
    LMView *target = ownView;
    if (!target) return;
    onMain(^{
        NSView *content = target.superview;
        if (!content) return;
        NSRect area = content.bounds;
        CGFloat scale = client.width > area.size.width*1.5 ? 0.5 : 1;
        CGFloat height = MIN(client.height*scale, area.size.height), top = area.size.height-height;
        target.frame = NSMakeRect(0, content.flipped ? top : 0, MIN(client.width*scale,area.size.width), height);
        [CATransaction flush];
    });
#ifdef __x86_64__
    // A drawable shown before the new geometry reaches the screen is dropped.
    commitView(placed,true);
    if (!target.primed) {
        target.primed = YES;
        primeView(placed,nil);
    }
#else
    (void)placed;
#endif
}

// The parts of the client that show the picture. Elsewhere Wine's own drawing is visible,
// such as a button inside a game window.
static std::vector<Box> &shape = *new std::vector<Box>;
static CGSize shapeSize;
static bool shapeChanged;
static void applyShape() {
    shapeChanged = false;
    CAMetalLayer *target = layer;
    if (!target) return;
    auto boxes = shape;
    CGSize client = shapeSize;
    onMain(^{
        [CATransaction begin];
        CATransaction.disableActions = YES;
        CAShapeLayer *mask = nil;
        if (!boxes.empty()) {
            CGRect area = target.bounds;
            CGFloat sx = area.size.width/client.width, sy = area.size.height/client.height;
            CGMutablePathRef path = CGPathCreateMutable();
            for (auto &b : boxes) {
                CGFloat top = target.contentsAreFlipped ? b.y*sy : area.size.height-(b.y+b.height)*sy;
                CGPathAddRect(path,nullptr,CGRectMake(b.x*sx,top,b.width*sx,b.height*sy));
            }
            mask = [CAShapeLayer layer];
            mask.frame = area;
            mask.path = path;
            CGPathRelease(path);
        }
        target.mask = mask;
        [CATransaction commit];
        [CATransaction flush];
    });
}

static void closeView() {
    shapeChanged = !shape.empty(); // A new view needs it again.
    layer = nil;
    if (ownView) {
        LMView *old = ownView;
        ownView = nil;
        onMain(^{ [old removeFromSuperview]; });
    } else if (view) driver->detach(view);
    view = nullptr;
    owner = 0;
}


static bool newView; // Attached and not shown yet. Our own views are primed when they are placed.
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
        if (!driver) {
            ownView = addView(hwnd);
            if (!ownView) return false;
            view = (__bridge void *)ownView;
            layer = (CAMetalLayer *)ownView.layer;
            layer.device = device;
            // A Retina display enlarges the picture. Keep pixels sharp there, as Wine's own Metal view does.
            layer.magnificationFilter = kCAFilterNearest;
            fprintf(stderr,"LegacyMetal attached its own view\n");
        } else {
            if (!driver->acquire || !driver->release || !driver->attach || !driver->layer || !driver->detach) return false;
            auto data = driver->acquire((void *)(uintptr_t)hwnd);
            if (!data) return false;
            if (data->client) view = driver->attach(data->client, (__bridge void *)device);
            driver->release(data);
            if (!view) return false;
            layer = (__bridge CAMetalLayer *)driver->layer(view);
        }
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly = NO;
        if (!layer || !commitView(layer,restoring)) {
            closeView();
            if (restoring) owner = hwnd;
            return false;
        }
        owner = hwnd;
        newView = !ownView;
    }
    if (owner != hwnd) return false;
    return true;
#endif
}
