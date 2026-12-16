/* AppKit, with automatic reference counting. A hal_window is the window's
   content view, retained until window_close. */
#import <AppKit/AppKit.h>

#include "macos.h"

#include <pthread.h>
#include <stdatomic.h>
#include <sys/select.h>
#include <unistd.h>

/* The content view, which is also the window's delegate. Points are logical
   units, and the view is flipped so that y runs down from the top left. */
@interface HudView : NSView <NSWindowDelegate> {
@public
    hud_handle node;
    bool open;         /* until window_close */
    bool pressed;      /* the primary button went down here and not yet up */
    int width, height; /* the size last reported, in pixels */
    float scale;
}
@end

/* Turns Quit into a close request for every window, so the host decides. */
@interface HudQuit : NSObject <NSApplicationDelegate>
@end

/* The one platform of the process: the main thread's, while run runs. */
static struct {
    hal_handler handler;
    void *context;
    int busy;            /* inside the handler or a table function */
    unsigned generation; /* counts runs, so work left over from one is dropped */
    int in;
    int wake[2]; /* written to stop the reader */
    pthread_t thread;
    atomic_bool stopping;
    char buffer[4096];
} platform = {.wake = {-1, -1}};

static dispatch_semaphore_t handled; /* signalled when the main thread is done with the buffer */
static HudQuit *quit;

static void deliver(hal_event event)
{
    if (!platform.handler)
        return;
    platform.busy++;
    platform.handler(platform.context, &event);
    platform.busy--;
}

/* Runs the block on the main thread soon, in any run loop mode, so also while
   a window is being resized. It is dropped if run has returned by then. */
static void later(void (^block)(void))
{
    unsigned generation = platform.generation;
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        if (platform.generation == generation)
            block();
    });
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

/* Delivers a window event now, or later if that would be inside a call. */
static void notify(HudView *view, hal_event_type type, NSPoint point)
{
    if (!view->open)
        return;
    if (platform.busy) {
        later(^{
            notify(view, type, point);
        });
        return;
    }
    hal_event event = {.type = type, .window = view->node, .x = (float)point.x, .y = (float)point.y};
    if (type == HAL_RESIZED) {
        NSSize size = [view convertSizeToBacking:view.bounds.size];
        float scale = (float)view.window.backingScaleFactor;
        int width = (int)lround(size.width), height = (int)lround(size.height);
        if (width == view->width && height == view->height && scale == view->scale)
            return;
        view->width = event.width = width;
        view->height = event.height = height;
        view->scale = event.scale = scale;
    }
    deliver(event);
}

static NSPoint location(HudView *view, NSEvent *event)
{
    return [view convertPoint:event.locationInWindow fromView:nil];
}

@implementation HudView

- (BOOL)isFlipped
{
    return YES;
}

- (BOOL)wantsUpdateLayer
{
    return YES;
}

/* Called while the window displays, so during a live resize the new size is
   drawn before it is shown. */
- (void)updateLayer
{
    notify(self, HAL_RESIZED, NSZeroPoint); /* in case it has not been reported yet */
    notify(self, HAL_PAINT, NSZeroPoint);
}

- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    notify(self, HAL_RESIZED, NSZeroPoint);
}

/* As when the window moves to a display with another scale. */
- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    notify(self, HAL_RESIZED, NSZeroPoint);
}

- (void)mouseMoved:(NSEvent *)event
{
    notify(self, HAL_POINTER_MOVE, location(self, event));
}

- (void)mouseDragged:(NSEvent *)event
{
    notify(self, HAL_POINTER_MOVE, location(self, event));
}

- (void)mouseExited:(NSEvent *)event
{
    (void)event;
    notify(self, HAL_POINTER_LEAVE, NSZeroPoint);
}

- (void)mouseDown:(NSEvent *)event
{
    if (pressed) /* the last press ended without its button going up here */
        notify(self, HAL_CAPTURE_LOST, NSZeroPoint);
    pressed = true;
    notify(self, HAL_POINTER_DOWN, location(self, event));
}

- (void)mouseUp:(NSEvent *)event
{
    pressed = false;
    notify(self, HAL_POINTER_UP, location(self, event));
}

/* As when another application takes over during a press. */
- (void)windowDidResignKey:(NSNotification *)notification
{
    (void)notification;
    if (pressed) {
        pressed = false;
        notify(self, HAL_CAPTURE_LOST, NSZeroPoint);
    }
}

- (BOOL)windowShouldClose:(NSWindow *)window
{
    (void)window;
    notify(self, HAL_CLOSE_REQUESTED, NSZeroPoint); /* the host decides */
    return NO;
}

@end

@implementation HudQuit

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)application
{
    for (NSWindow *window in application.windows)
        if ([window.delegate isKindOfClass:[HudView class]])
            notify((HudView *)window.delegate, HAL_CLOSE_REQUESTED, NSZeroPoint);
    return NSTerminateCancel;
}

@end

/* Reads a chunk at a time, and waits for the main thread to handle it before
   reading the next, so the buffer is never shared. read returns as soon as a
   pipe has any data. Waiting in select as well lets stop wake it. */
static void *read_input(void *unused)
{
    (void)unused;
    for (;;) {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(platform.in, &ready);
        FD_SET(platform.wake[0], &ready);
        select((platform.in > platform.wake[0] ? platform.in : platform.wake[0]) + 1, &ready, NULL, NULL, NULL);
        if (atomic_load(&platform.stopping))
            return NULL;
        ssize_t len = read(platform.in, platform.buffer, sizeof platform.buffer);
        if (len <= 0) {
            bool failed = len < 0;
            later(^{
                deliver((hal_event){.type = HAL_INPUT_ENDED, .failed = failed});
            });
            return NULL;
        }
        later(^{
            deliver((hal_event){.type = HAL_INPUT, .bytes = {platform.buffer, (size_t)len}});
            dispatch_semaphore_signal(handled);
        });
        dispatch_semaphore_wait(handled, DISPATCH_TIME_FOREVER);
        if (atomic_load(&platform.stopping))
            return NULL;
    }
}

/* The application menu, with only Quit. */
static void make_menu(void)
{
    NSMenu *bar = [[NSMenu alloc] init];
    NSMenu *menu = [[NSMenu alloc] init];
    [menu addItemWithTitle:[@"Quit " stringByAppendingString:NSProcessInfo.processInfo.processName]
                    action:@selector(terminate:)
             keyEquivalent:@"q"];
    [bar addItemWithTitle:@"" action:NULL keyEquivalent:@""].submenu = menu;
    NSApp.mainMenu = bar;
}

/* hit is not asked yet: every window has a title bar. */
static bool run(FILE *in, hal_handler handler, hal_hit hit, void *context)
{
    (void)hit;
    /* Without a window server, AppKit cannot start. */
    CFDictionaryRef session = CGSessionCopyCurrentDictionary();
    if (!session)
        return false;
    CFRelease(session);

    bool started;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        if (!quit) {
            quit = [[HudQuit alloc] init];
            NSApp.delegate = quit;
            make_menu();
        }

        platform.handler = handler;
        platform.context = context;
        platform.busy = 0;
        atomic_store(&platform.stopping, false);
        platform.in = fileno(in);
        handled = dispatch_semaphore_create(0);
        started = pipe(platform.wake) == 0 && pthread_create(&platform.thread, NULL, read_input, NULL) == 0;

        if (started)
            [NSApp run];

        /* The reader may be waiting for the buffer, or in select. */
        atomic_store(&platform.stopping, true);
        if (started) {
            (void)write(platform.wake[1], "", 1);
            dispatch_semaphore_signal(handled);
            pthread_join(platform.thread, NULL);
        }
        for (int i = 0; i < 2; i++)
            if (platform.wake[i] >= 0)
                close(platform.wake[i]);
        platform.wake[0] = platform.wake[1] = -1;
        platform.handler = NULL;
        platform.context = NULL;
        platform.generation++;
        handled = nil;
    }
    return started;
}

static void stop(void)
{
    [NSApp stop:nil];
    /* stop takes effect after the next event, so send one. */
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0]
             atStart:YES];
}

/* title_bar is not followed yet. */
static hal_window *window_open(hud_handle node, hud_str title, double width, double height, bool title_bar)
{
    (void)title_bar;
    platform.busy++;
    NSWindow *window = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(0, 0, width, height)
                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                            NSWindowStyleMaskResizable
                    backing:NSBackingStoreBuffered
                      defer:NO];
    window.releasedWhenClosed = NO;
    NSString *text = [[NSString alloc] initWithBytes:title.data length:title.len encoding:NSUTF8StringEncoding];
    if (text)
        window.title = text;

    HudView *view = [[HudView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    view->node = node;
    view->open = true;
    view.wantsLayer = YES;
    /* Only a paint changes what is shown, and a smaller picture is never
       stretched to fit. */
    view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
    view.layerContentsPlacement = NSViewLayerContentsPlacementTopLeft;
    [view addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                       options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                                               NSTrackingActiveAlways | NSTrackingInVisibleRect
                                                         owner:view
                                                      userInfo:nil]];
    window.contentView = view;
    window.delegate = view;

    [window center];
    /* In front even if macOS does not let the application become active. */
    [window makeKeyAndOrderFront:nil];
    [window orderFrontRegardless];
    [NSApp activate];
    notify(view, HAL_RESIZED, NSZeroPoint); /* later, as this is inside a call */
    platform.busy--;
    return (__bridge_retained hal_window *)view;
}

static void window_close(hal_window *window)
{
    platform.busy++;
    HudView *view = (__bridge_transfer HudView *)window;
    view->open = false;
    [view.window close];
    platform.busy--;
}

static void window_repaint(hal_window *window)
{
    ((__bridge HudView *)window).needsDisplay = YES;
}

static void window_present(hal_window *window, const uint32_t *pixels, int width, int height)
{
    HudView *view = (__bridge HudView *)window;
    size_t size = (size_t)width * (size_t)height * sizeof *pixels;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef data = CGDataProviderCreateWithCFData((__bridge CFDataRef)[NSData dataWithBytes:pixels length:size]);
    /* 0xAARRGGBB in memory order, and the window is opaque. */
    CGImageRef image = CGImageCreate((size_t)width, (size_t)height, 8, 32, (size_t)width * sizeof *pixels, space,
                                     kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaNoneSkipFirst, data,
                                     NULL, false, kCGRenderingIntentDefault);
    /* One pixel of the picture to each pixel of the display. */
    view.layer.contentsScale = view->scale;
    view.layer.contents = (__bridge id)image;
    CGImageRelease(image);
    CGDataProviderRelease(data);
    CGColorSpaceRelease(space);
}

static void window_control(hal_window *window, hal_control control)
{
    NSWindow *ns = ((__bridge HudView *)window).window;
    if (control == HAL_MINIMIZE)
        [ns miniaturize:nil];
    else
        [ns zoom:nil];
}

const hal_platform macos_platform = {
    .run = run,
    .stop = stop,
    .window_open = window_open,
    .window_close = window_close,
    .window_repaint = window_repaint,
    .window_present = window_present,
    .window_control = window_control,
};
