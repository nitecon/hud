/* AppKit, with automatic reference counting. A hal_window is the window's
   content view, retained until window_close. */
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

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
    bool title_bar;
    bool transparent;
    bool open;         /* until window_close */
    bool pressed;      /* the primary button went down here and not yet up */
    int width, height; /* the size last reported, in pixels */
    float scale;
    bool maximized;    /* as last reported */
    hal_cursor cursor; /* over the content */
    bool files;        /* files from another program are over it */
    NSTimer *timer;    /* a wake after some time */
    CADisplayLink *link; /* a wake at the display's next frame, paused when none is asked for */
}
@end

/* A transparent window, which has no title bar or frame of its own, yet
   takes keys and zooms as any other. AppKit does not zoom a window that
   cannot be resized, so it zooms itself, to the screen's visible frame. */
@interface HudWindow : NSWindow {
    NSRect unzoomed; /* the frame before it last zoomed */
}
@end

/* Turns Quit into a close request for every window, so the host decides. */
@interface HudQuit : NSObject <NSApplicationDelegate>
@end

/* The one platform of the process: the main thread's, while run runs. */
static struct {
    hal_handler handler;
    hal_hit hit;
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

/* Delivers a window event now, or later if that would be inside a call.
   time and copy: a pointer event's, from its NSEvent, in seconds, and
   whether the copy key, Option, was held. Other events have 0 for the time,
   and are given the time they are delivered, from the same clock. */
static void notify(HudView *view, hal_event_type type, NSPoint point, double time, bool copy)
{
    if (!view->open)
        return;
    if (platform.busy) {
        later(^{
            notify(view, type, point, time, copy);
        });
        return;
    }
    if (time == 0)
        time = NSProcessInfo.processInfo.systemUptime;
    hal_event event = {
        .type = type, .window = view->node, .x = (float)point.x, .y = (float)point.y, .time = time, .copy = copy};
    if (type == HAL_RESIZED) {
        NSSize size = [view convertSizeToBacking:view.bounds.size];
        float scale = (float)view.window.backingScaleFactor;
        int width = (int)lround(size.width), height = (int)lround(size.height);
        platform.busy++; /* isZoomed may call the delegate */
        bool maximized = view.window.zoomed;
        platform.busy--;
        if (width == view->width && height == view->height && scale == view->scale && maximized == view->maximized)
            return;
        view->width = event.width = width;
        view->height = event.height = height;
        view->scale = event.scale = scale;
        view->maximized = event.maximized = maximized;
    }
    deliver(event);
}

static NSPoint location(HudView *view, NSEvent *event)
{
    return [view convertPoint:event.locationInWindow fromView:nil];
}

static void pointer(HudView *view, hal_event_type type, NSEvent *event)
{
    notify(view, type, location(view, event), event.timestamp,
           (event.modifierFlags & NSEventModifierFlagOption) != 0);
}

/* What the content says is under a press, in a window without a title bar. */
static hal_part part(HudView *view, NSEvent *event)
{
    if (view->title_bar || platform.busy || !platform.hit)
        return HAL_PART_CONTENT;
    NSPoint at = location(view, event);
    return platform.hit(platform.context, view->node, (float)at.x, (float)at.y);
}

static NSCursor *cursor_for(hal_cursor cursor)
{
    switch (cursor) {
    case HAL_CURSOR_RESIZE_X:
        return NSCursor.columnResizeCursor;
    case HAL_CURSOR_RESIZE_Y:
        return NSCursor.rowResizeCursor;
    case HAL_CURSOR_COPY:
        return NSCursor.dragCopyCursor;
    case HAL_CURSOR_NOT_ALLOWED:
        return NSCursor.operationNotAllowedCursor;
    case HAL_CURSOR_ARROW:
    case HAL_CURSOR_MOVE:
        break;
    }
    return NSCursor.arrowCursor;
}

/* The file URLs that a drag offers, and nothing else. */
static NSArray<NSURL *> *file_urls(id<NSDraggingInfo> info)
{
    return [info.draggingPasteboard readObjectsForClasses:@[ NSURL.class ]
                                                  options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
}

/* Delivers files moving over the view, or leaving it, and answers AppKit
   with the cursor the handler then asks for: a copy, never a move, as a
   source told it moved may delete the files. Only files are taken, and
   only if the source lets them be copied. */
static NSDragOperation files_moved(HudView *view, hal_event_type type, id<NSDraggingInfo> info)
{
    /* The handler may close the window, which lets the view go. */
    __attribute__((objc_precise_lifetime)) HudView *held = view;
    (void)held;
    if (type == HAL_FILES_MOVE && !view->files)
        view->files = (info.draggingSourceOperationMask & NSDragOperationCopy) && file_urls(info).count > 0;
    if (!view->files || platform.busy)
        return NSDragOperationNone;
    if (type == HAL_FILES_LEAVE)
        view->files = false;
    notify(view, type, [view convertPoint:info.draggingLocation fromView:nil], 0, false);
    return view->open && (view->cursor == HAL_CURSOR_COPY || view->cursor == HAL_CURSOR_MOVE) ? NSDragOperationCopy
                                                                                                : NSDragOperationNone;
}

/* What a double click on a title bar does, by the user's setting. */
static void double_click(NSWindow *window)
{
    NSString *action = [NSUserDefaults.standardUserDefaults stringForKey:@"AppleActionOnDoubleClick"];
    if ([action isEqualToString:@"Minimize"])
        [window miniaturize:nil];
    else if (![action isEqualToString:@"None"])
        [window zoom:nil];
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
    notify(self, HAL_RESIZED, NSZeroPoint, 0, false); /* in case it has not been reported yet */
    notify(self, HAL_PAINT, NSZeroPoint, 0, false);
}

- (void)frame:(CADisplayLink *)sender
{
    sender.paused = YES; /* until the next wake */
    notify(self, HAL_PAINT, NSZeroPoint, 0, false);
}

/* AppKit keeps the cursor over the content to this, also after showing its
   own, as at the window's edges. */
- (void)resetCursorRects
{
    [self addCursorRect:self.visibleRect cursor:cursor_for(cursor)];
}

/* So that it receives Escape. */
- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (void)keyDown:(NSEvent *)event
{
    if (event.keyCode == 53) /* kVK_Escape */
        notify(self, HAL_ESCAPE, NSZeroPoint, 0, false);
    else
        [super keyDown:event];
}

/* Only the content's answers move the window, also where it lies under the
   system's title bar. */
- (BOOL)mouseDownCanMoveWindow
{
    return NO;
}

/* As on a title bar, a press that moves the window also activates it. */
- (BOOL)acceptsFirstMouse:(NSEvent *)event
{
    return part(self, event) == HAL_PART_DRAG;
}

- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    notify(self, HAL_RESIZED, NSZeroPoint, 0, false);
}

/* As when the window moves to a display with another scale. */
- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    notify(self, HAL_RESIZED, NSZeroPoint, 0, false);
}

- (void)mouseMoved:(NSEvent *)event
{
    pointer(self, HAL_POINTER_MOVE, event);
}

- (void)mouseDragged:(NSEvent *)event
{
    pointer(self, HAL_POINTER_MOVE, event);
}

- (void)mouseExited:(NSEvent *)event
{
    (void)event;
    notify(self, HAL_POINTER_LEAVE, NSZeroPoint, 0, false);
}

- (void)mouseDown:(NSEvent *)event
{
    if (pressed) { /* the last press ended without its button going up here */
        pressed = false;
        notify(self, HAL_CAPTURE_LOST, NSZeroPoint, 0, false);
    }
    if (part(self, event) == HAL_PART_DRAG) {
        if (event.clickCount == 2)
            double_click(self.window);
        else
            [self.window performWindowDragWithEvent:event];
        return;
    }
    pressed = true;
    pointer(self, HAL_POINTER_DOWN, event);
}

- (void)mouseUp:(NSEvent *)event
{
    if (!pressed) /* as after a press that moved the window */
        return;
    pressed = false;
    pointer(self, HAL_POINTER_UP, event);
}

/* As when another application takes over during a press. */
- (void)windowDidResignKey:(NSNotification *)notification
{
    (void)notification;
    if (pressed) {
        pressed = false;
        notify(self, HAL_CAPTURE_LOST, NSZeroPoint, 0, false);
    }
}

/* Being zoomed can change without the size changing. */
- (void)windowDidMove:(NSNotification *)notification
{
    (void)notification;
    notify(self, HAL_RESIZED, NSZeroPoint, 0, false);
}

- (void)windowDidResize:(NSNotification *)notification
{
    (void)notification;
    notify(self, HAL_RESIZED, NSZeroPoint, 0, false);
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info
{
    files = false;
    return files_moved(self, HAL_FILES_MOVE, info);
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info
{
    return files_moved(self, HAL_FILES_MOVE, info);
}

- (void)draggingExited:(id<NSDraggingInfo>)info
{
    files_moved(self, HAL_FILES_LEAVE, info);
}

/* As after a drop that was refused. */
- (void)draggingEnded:(id<NSDraggingInfo>)info
{
    files_moved(self, HAL_FILES_LEAVE, info);
}

/* AppKit asks only after the last move was answered with a copy. The paths
   are each file's own name on disk. A drop without any is a leave. */
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info
{
    if (!files || platform.busy || !open)
        return NO;
    files = false;
    NSArray<NSURL *> *urls = file_urls(info);
    hud_str *paths = hud_realloc(NULL, urls.count ? urls.count : 1, sizeof *paths);
    size_t count = 0;
    for (NSURL *url in urls) {
        const char *path = url.fileSystemRepresentation;
        if (path)
            paths[count++] = (hud_str){path, strlen(path)};
    }
    NSPoint at = [self convertPoint:info.draggingLocation fromView:nil];
    deliver((hal_event){.type = count ? HAL_FILES_DROP : HAL_FILES_LEAVE,
                        .window = node,
                        .x = (float)at.x,
                        .y = (float)at.y,
                        .time = NSProcessInfo.processInfo.systemUptime,
                        .paths = paths,
                        .path_count = count});
    free(paths);
    return count > 0;
}

- (BOOL)windowShouldClose:(NSWindow *)window
{
    (void)window;
    notify(self, HAL_CLOSE_REQUESTED, NSZeroPoint, 0, false); /* the host decides */
    return NO;
}

@end

@implementation HudWindow

- (BOOL)canBecomeKeyWindow
{
    return YES;
}

- (BOOL)canBecomeMainWindow
{
    return YES;
}

- (NSRect)zoomedFrame
{
    return (self.screen ? self.screen : NSScreen.mainScreen).visibleFrame;
}

- (BOOL)isZoomed
{
    return NSEqualRects(self.frame, self.zoomedFrame);
}

- (void)zoom:(id)sender
{
    (void)sender;
    if (self.zoomed && NSIsEmptyRect(unzoomed))
        return; /* opened as large as the screen allows */
    NSRect frame = self.zoomed ? unzoomed : self.zoomedFrame;
    unzoomed = self.frame;
    [self setFrame:frame display:YES animate:YES];
}

@end

@implementation HudQuit

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)application
{
    for (NSWindow *window in application.windows)
        if ([window.delegate isKindOfClass:[HudView class]])
            notify((HudView *)window.delegate, HAL_CLOSE_REQUESTED, NSZeroPoint, 0, false);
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

static bool run(FILE *in, hal_handler handler, hal_hit hit, void *context)
{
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
        platform.hit = hit;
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
        platform.hit = NULL;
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

/* Without a title bar, the window keeps the system's, transparent and
   without its title, and the content reaches the top beneath it. So the
   system's buttons, corners, shadow, resizing, tiling and full screen stay.
   A transparent window has none of these: it is borderless, clear and
   without a shadow, and it can still be minimized and zoomed. */
static hal_window *window_open(hud_handle node, hud_str title, double width, double height, bool title_bar,
                               bool transparent)
{
    platform.busy++;
    NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                              NSWindowStyleMaskResizable;
    if (!title_bar)
        style |= NSWindowStyleMaskFullSizeContentView;
    if (transparent)
        style = NSWindowStyleMaskBorderless | NSWindowStyleMaskMiniaturizable;
    NSWindow *window = [[(transparent ? [HudWindow class] : [NSWindow class]) alloc]
        initWithContentRect:NSMakeRect(0, 0, width, height)
                  styleMask:style
                    backing:NSBackingStoreBuffered
                      defer:NO];
    window.releasedWhenClosed = NO;
    if (transparent) {
        window.opaque = NO;
        window.backgroundColor = NSColor.clearColor;
        window.hasShadow = NO;
    } else if (!title_bar) {
        window.titlebarAppearsTransparent = YES;
        window.titleVisibility = NSWindowTitleHidden;
    }
    /* Kept without a title bar too, for the Dock and Mission Control. */
    NSString *text = [[NSString alloc] initWithBytes:title.data length:title.len encoding:NSUTF8StringEncoding];
    if (text)
        window.title = text;

    HudView *view = [[HudView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    view->node = node;
    view->title_bar = title_bar;
    view->transparent = transparent;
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
    [view registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    window.contentView = view;
    window.delegate = view;
    [window makeFirstResponder:view];

    [window center];
    /* In front even if macOS does not let the application become active. */
    [window makeKeyAndOrderFront:nil];
    [window orderFrontRegardless];
    [NSApp activate];
    notify(view, HAL_RESIZED, NSZeroPoint, 0, false); /* later, as this is inside a call */
    platform.busy--;
    return (__bridge_retained hal_window *)view;
}

static void window_close(hal_window *window)
{
    platform.busy++;
    HudView *view = (__bridge_transfer HudView *)window;
    view->open = false;
    [view->timer invalidate];
    [view->link invalidate];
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
    /* 0xAARRGGBB in memory order, opaque unless the window is transparent. */
    CGImageAlphaInfo alpha = view->transparent ? kCGImageAlphaPremultipliedFirst : kCGImageAlphaNoneSkipFirst;
    CGImageRef image = CGImageCreate((size_t)width, (size_t)height, 8, 32, (size_t)width * sizeof *pixels, space,
                                     kCGBitmapByteOrder32Little | (CGBitmapInfo)alpha, data, NULL, false,
                                     kCGRenderingIntentDefault);
    /* One pixel of the picture to each pixel of the display. */
    view.layer.contentsScale = view->scale;
    view.layer.contents = (__bridge id)image;
    CGImageRelease(image);
    CGDataProviderRelease(data);
    CGColorSpaceRelease(space);
}

/* In any run loop mode, so also while a window is being resized. */
static void window_wake(hal_window *window, double seconds)
{
    HudView *view = (__bridge HudView *)window;
    [view->timer invalidate];
    view->timer = nil;
    view->link.paused = YES;
    if (seconds > 0) {
        view->timer = [NSTimer timerWithTimeInterval:seconds
                                             repeats:NO
                                               block:^(NSTimer *timer) {
                                                 (void)timer;
                                                 view->timer = nil;
                                                 notify(view, HAL_PAINT, NSZeroPoint, 0, false);
                                               }];
        [NSRunLoop.mainRunLoop addTimer:view->timer forMode:NSRunLoopCommonModes];
        return;
    }
    if (!view->link) {
        view->link = [view displayLinkWithTarget:view selector:@selector(frame:)];
        [view->link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
    view->link.paused = NO;
}

/* The setting "Reduce motion" in Accessibility. */
static bool reduce_motion(void)
{
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}

/* Later, as the buttons would, and not inside the caller: zooming animates. */
static void window_control(hal_window *window, hal_control control)
{
    HudView *view = (__bridge HudView *)window;
    later(^{
        if (!view->open)
            return;
        if (control == HAL_MINIMIZE)
            [view.window miniaturize:nil];
        else
            [view.window zoom:nil];
    });
}

static void window_cursor(hal_window *window, hal_cursor cursor)
{
    HudView *view = (__bridge HudView *)window;
    view->cursor = cursor;
    /* While files are dragged over it, AppKit shows its own. */
    if (view->files)
        return;
    [view.window invalidateCursorRectsForView:view];
    [cursor_for(cursor) set];
}

const hal_platform macos_platform = {
    .run = run,
    .stop = stop,
    .window_open = window_open,
    .window_close = window_close,
    .window_repaint = window_repaint,
    .window_present = window_present,
    .window_control = window_control,
    .window_cursor = window_cursor,
    .window_wake = window_wake,
    .reduce_motion = reduce_motion,
    /* The system's buttons lie 9 to 69 from the content's left, so as much
       space again follows them. */
    .buttons_width = 78,
};
