/* Runs the macOS backend with a real window and real pipe input. This file is
   compiled as Objective-C. Pointer input is posted to the application's own
   event queue, so the real mouse is never used. */
#import <AppKit/AppKit.h>

#include "test.h"
#include "macos.h"

#include <fcntl.h>
#include <math.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

static const hal_platform *const p = &macos_platform;
static const hud_handle node = {7, 1};

static struct {
    int write; /* the test's end of the pipe */
    hal_window *window;
    NSWindow *ns;
    int width, height;
    float scale;
    int inputs, resizes, paints, close_requests, downs;
    double written_at;
    int keys, middles;
    bool moved, pressed, released, inactive, reactivated, escaped, lost, ended;
} t;

static FILE *pipe_input(int *write_end)
{
    int fds[2];
    CHECK(pipe(fds) == 0);
    *write_end = fds[1];
    FILE *in = fdopen(fds[0], "rb");
    CHECK(in);
    return in;
}

static void put(int fd, const char *text)
{
    size_t len = strlen(text);
    CHECK(write(fd, text, len) == (ssize_t)len);
}

static bool same(float a, float b)
{
    return a - b < 0.0001f && b - a < 0.0001f;
}

static double now(void)
{
    return NSProcessInfo.processInfo.systemUptime;
}

/* The color of a pixel of the window's content, from its layers drawn at its
   scale. */
static uint32_t shown(NSWindow *window, float scale, int x, int y)
{
    /* The whole window's layers, so the content is placed as on the screen. */
    NSView *frame = window.contentView.superview;
    NSRect content = [window.contentView convertRect:window.contentView.bounds toView:frame];
    CHECK(!frame.isFlipped);
    size_t width = (size_t)lround(frame.bounds.size.width * scale);
    size_t height = (size_t)lround(frame.bounds.size.height * scale);
    x += (int)lround(content.origin.x * scale);
    y += (int)lround((frame.bounds.size.height - NSMaxY(content)) * scale);

    /* Clear, as a transparent window shows what is beneath it. */
    uint32_t *pixels = hud_realloc(NULL, width * height, sizeof *pixels);
    memset(pixels, 0, width * height * sizeof *pixels);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels, width, height, 8, width * sizeof *pixels, space,
                                                 kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
    CHECK(context);
    CGContextScaleCTM(context, scale, scale);
    [frame.layer renderInContext:context];
    uint32_t color = pixels[(size_t)y * width + (size_t)x];
    CGContextRelease(context);
    CGColorSpaceRelease(space);
    free(pixels);
    return color;
}

/* Blue, but the top left pixel red. */
static void present(hal_window *window, int width, int height)
{
    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = 0xFF336699;
    pixels[0] = 0xFFCC0000;
    p->window_present(window, pixels, width, height);
    free(pixels);
}

/* Hands a mouse event at x, y, in logical units from the content's top left,
   to the content view soon. It goes straight to the view, as AppKit would
   pass it on, since the window need not be key while testing. */
static void mouse_with(NSEventType type, double x, double y, NSEventModifierFlags flags)
{
    NSView *view = t.ns.contentView;
    NSEvent *event = [NSEvent mouseEventWithType:type
                                        location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                   modifierFlags:flags
                                       timestamp:now()
                                    windowNumber:t.ns.windowNumber
                                         context:nil
                                     eventNumber:0
                                      clickCount:1
                                        pressure:1];
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        if (type == NSEventTypeMouseMoved)
            [view mouseMoved:event];
        else if (type == NSEventTypeLeftMouseDown)
            [view mouseDown:event];
        else
            [view mouseUp:event];
    });
}

static void mouse(NSEventType type, double x, double y)
{
    mouse_with(type, x, y, 0);
}

/* Hands a press or release of a button other than the primary one, its
   number given, at x, y as mouse_with does, to the content view soon. */
static void other_mouse(NSEventType type, int button, double x, double y)
{
    NSView *view = t.ns.contentView;
    NSPoint in_window = [view convertPoint:NSMakePoint(x, y) toView:nil];
    NSEvent *base = [NSEvent mouseEventWithType:type
                                       location:in_window
                                  modifierFlags:0
                                      timestamp:now()
                                   windowNumber:t.ns.windowNumber
                                        context:nil
                                    eventNumber:0
                                     clickCount:1
                                       pressure:1];
    CGEventRef copy = CGEventCreateCopy(base.CGEvent);
    CGEventSetIntegerValueField(copy, kCGMouseEventButtonNumber, button);
    /* The event then has no window, and AppKit works out its location in
       the window from its place on the screen in a way it does not say, so
       two places find where to put it. */
    NSPoint probe[2];
    for (int i = 0; i < 2; i++) {
        CGEventSetLocation(copy, CGPointMake(100 * i, 100 * i));
        probe[i] = [NSEvent eventWithCGEvent:copy].locationInWindow;
    }
    CGEventSetLocation(copy, CGPointMake(100 * (in_window.x - probe[0].x) / (probe[1].x - probe[0].x),
                                         100 * (in_window.y - probe[0].y) / (probe[1].y - probe[0].y)));
    NSEvent *event = [NSEvent eventWithCGEvent:copy];
    CFRelease(copy);
    CHECK(event.buttonNumber == button && same((float)event.locationInWindow.x, (float)in_window.x) &&
          same((float)event.locationInWindow.y, (float)in_window.y));
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        if (type == NSEventTypeOtherMouseDown)
            [view otherMouseDown:event];
        else
            [view otherMouseUp:event];
    });
}

/* Hands a key to the content view soon, as AppKit would. */
static void key(unsigned short code, NSString *characters, NSEventModifierFlags flags)
{
    NSView *view = t.ns.contentView;
    NSEvent *event = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                      location:NSZeroPoint
                                 modifierFlags:flags
                                     timestamp:now()
                                  windowNumber:t.ns.windowNumber
                                       context:nil
                                    characters:characters
                   charactersIgnoringModifiers:characters
                                     isARepeat:NO
                                       keyCode:code];
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        [view keyDown:event];
    });
}

/* Tells the content view, the window's delegate, that the window stopped
   or started being the key window, soon, as AppKit would. */
static void key_window(bool key)
{
    id view = t.ns.contentView;
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        if (key)
            [view windowDidBecomeKey:[NSNotification notificationWithName:NSWindowDidBecomeKeyNotification
                                                                    object:t.ns]];
        else
            [view windowDidResignKey:[NSNotification notificationWithName:NSWindowDidResignKeyNotification
                                                                    object:t.ns]];
    });
}

static void on_input(const hal_event *e)
{
    t.inputs++;
    if (t.inputs == 1) {
        /* Three bytes, though the reader asks for more. */
        CHECK(e->bytes.len == 3 && memcmp(e->bytes.data, "abc", 3) == 0);
        t.window = p->window_open(node, HUD_STR("hud test_macos \xC3\xA9"), 300, 200, true, false);
        CHECK(t.window);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos é"])
                t.ns = window;
        CHECK(t.ns && t.ns.visible);
        CHECK(t.resizes == 0); /* not inside the call */
        return;
    }
    /* Written while the reader was waiting, and handed over at once. */
    CHECK(t.inputs == 2 && e->bytes.len == 3 && memcmp(e->bytes.data, "def", 3) == 0);
    CHECK(now() - t.written_at < 1);
    /* Two presses without a release between them: the first was lost. */
    mouse(NSEventTypeLeftMouseDown, 5, 5);
    mouse(NSEventTypeLeftMouseDown, 5, 5);
}

static void on_resized(const hal_event *e)
{
    t.resizes++;
    t.width = e->width;
    t.height = e->height;
    t.scale = e->scale;
    CHECK(e->scale >= 1 && e->scale <= 4 && !e->maximized);
    if (t.resizes == 1) {
        /* Before any paint, at the size asked for. */
        CHECK(t.paints == 0);
        CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
        [t.ns setContentSize:NSMakeSize(400, 240)];
        CHECK(t.resizes == 1);
        return;
    }
    CHECK(t.resizes == 2 && e->width == (int)(400 * e->scale + 0.5f) && e->height == (int)(240 * e->scale + 0.5f));
}

static void on_paint(void)
{
    CHECK(t.resizes >= 1);
    t.paints++;
    present(t.window, t.width, t.height);
    /* Sharp, the right way up and in sRGB. */
    CHECK(shown(t.ns, t.scale, 0, 0) == 0xFFCC0000);
    CHECK(shown(t.ns, t.scale, 1, 0) == 0xFF336699 && shown(t.ns, t.scale, 0, 1) == 0xFF336699);
    CHECK(shown(t.ns, t.scale, t.width - 1, t.height - 1) == 0xFF336699);
    if (t.paints > 1)
        return;
    /* The cursor asked for is shown, and put back at once. */
    p->window_cursor(t.window, HAL_CURSOR_RESIZE_X);
    CHECK(NSCursor.currentCursor == NSCursor.columnResizeCursor);
    p->window_cursor(t.window, HAL_CURSOR_RESIZE_Y);
    CHECK(NSCursor.currentCursor == NSCursor.rowResizeCursor);
    p->window_cursor(t.window, HAL_CURSOR_COPY);
    CHECK(NSCursor.currentCursor == NSCursor.dragCopyCursor);
    p->window_cursor(t.window, HAL_CURSOR_NOT_ALLOWED);
    CHECK(NSCursor.currentCursor == NSCursor.operationNotAllowedCursor);
    p->window_cursor(t.window, HAL_CURSOR_MOVE);
    CHECK(NSCursor.currentCursor == NSCursor.arrowCursor);
    p->window_cursor(t.window, HAL_CURSOR_RESIZE_X);
    p->window_cursor(t.window, HAL_CURSOR_ARROW);
    CHECK(NSCursor.currentCursor == NSCursor.arrowCursor);
    /* The view takes the keys. */
    CHECK(t.ns.firstResponder == t.ns.contentView);
    /* The pointer, once the window is drawn, pressed with Option held, then
       Tab, Tab with Shift, Return, Enter on the
       keypad and Space, the window stopping and starting being the key
       window, Escape, the close button and Quit. */
    mouse(NSEventTypeMouseMoved, 10, 20);
    mouse_with(NSEventTypeLeftMouseDown, 10, 20, NSEventModifierFlagOption);
    mouse(NSEventTypeLeftMouseUp, 30, 40);
    key(48, @"\t", 0);
    key(48, @"\x19", NSEventModifierFlagShift);
    key(36, @"\r", 0);
    key(76, @"\x03", 0);
    key(49, @" ", 0);
    key(123, @"\uF702", 0);
    key(124, @"\uF703", 0);
    key(126, @"\uF700", 0);
    key(125, @"\uF701", 0);
    key(115, @"\uF729", 0);
    key(119, @"\uF72B", 0);
    /* A middle release without a press is nothing, nor is one outside the
       view after a press, nor another button's, and one over it after a
       press is a middle press. */
    other_mouse(NSEventTypeOtherMouseUp, 2, 40, 50);
    other_mouse(NSEventTypeOtherMouseDown, 2, 40, 50);
    other_mouse(NSEventTypeOtherMouseUp, 2, -5, 50);
    other_mouse(NSEventTypeOtherMouseDown, 3, 40, 50);
    other_mouse(NSEventTypeOtherMouseUp, 3, 40, 50);
    other_mouse(NSEventTypeOtherMouseDown, 2, 40, 50);
    other_mouse(NSEventTypeOtherMouseUp, 2, 42, 52);
    key_window(false);
    key_window(true);
    key(53, @"\x1b", 0);
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        [t.ns performClose:nil];
        [NSApp terminate:nil];
    });
}

static void handler(void *context, const hal_event *e)
{
    CHECK(context == &t);
    CHECK(e->type == HAL_INPUT || e->type == HAL_INPUT_ENDED ? hud_handle_equal(e->window, HUD_NO_HANDLE)
                                                             : hud_handle_equal(e->window, node));
    switch (e->type) {
    case HAL_INPUT:
        on_input(e);
        break;
    case HAL_RESIZED:
        on_resized(e);
        break;
    case HAL_PAINT:
        on_paint();
        break;
    case HAL_POINTER_MOVE:
        CHECK(!t.moved && same(e->x, 10) && same(e->y, 20) && !e->copy);
        t.moved = true;
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer is elsewhere */
    case HAL_POINTER_DOWN:
        t.downs++;
        if (t.downs == 1) {
            CHECK(t.moved && same(e->x, 10) && same(e->y, 20) && e->copy);
            CHECK(e->time > 0 && e->time <= now() && now() - e->time < 5); /* the NSEvent's */
            t.pressed = true;
        } else if (t.downs == 2) {
            CHECK(t.close_requests == 2 && same(e->x, 5) && same(e->y, 5));
        } else {
            CHECK(t.downs == 3 && t.lost);
            close(t.write); /* the end of the input */
        }
        break;
    case HAL_POINTER_UP:
        CHECK(t.pressed && same(e->x, 30) && same(e->y, 40) && !e->copy);
        t.released = true;
        break;
    case HAL_KEY: {
        static const hal_key expected[] = {HAL_KEY_TAB,  HAL_KEY_TAB,   HAL_KEY_ENTER, HAL_KEY_ENTER,
                                           HAL_KEY_SPACE, HAL_KEY_LEFT, HAL_KEY_RIGHT, HAL_KEY_UP,
                                           HAL_KEY_DOWN,  HAL_KEY_HOME, HAL_KEY_END};
        CHECK(t.released && t.keys < 11 && e->key == expected[t.keys] && e->shift == (t.keys == 1));
        t.keys++;
        break;
    }
    case HAL_POINTER_MIDDLE:
        CHECK(t.keys == 11 && same(e->x, 42) && same(e->y, 52));
        t.middles++;
        break;
    case HAL_ACTIVE:
        /* The system's own come too, as the window opens. */
        if (t.keys == 11 && t.middles == 1 && !e->active)
            t.inactive = true;
        else if (t.inactive && e->active)
            t.reactivated = true;
        break;
    case HAL_ESCAPE:
        CHECK(t.keys == 11 && t.middles == 1 && t.reactivated && !t.escaped);
        t.escaped = true;
        break;
    case HAL_CLOSE_REQUESTED:
        /* From the close button, then from Quit. */
        CHECK(t.escaped && t.ns.visible); /* left to the host */
        if (++t.close_requests == 2) {
            put(t.write, "def");
            t.written_at = now();
        }
        break;
    case HAL_CAPTURE_LOST:
        CHECK(t.inputs == 2 && t.downs == 2);
        t.lost = true;
        break;
    case HAL_INPUT_ENDED:
        CHECK(!e->failed && t.lost);
        t.ended = true;
        p->stop();
        break;
    default:
        CHECK(false);
    }
}

static void test_window(void)
{
    FILE *in = pipe_input(&t.write);
    put(t.write, "abc");
    CHECK(p->run(in, handler, NULL, &t));
    CHECK(t.ended && t.close_requests == 2 && t.paints >= 1);

    /* The window outlives run: closing it is up to the caller. */
    CHECK(t.ns.visible);
    p->window_close(t.window);
    CHECK(!t.ns.visible);
    fclose(in);
}

static void stop_on_input(void *context, const hal_event *e)
{
    hal_window **window = context;
    /* Events already on their way may still arrive after stop. */
    if (*window)
        return;
    CHECK(e->type == HAL_INPUT);
    *window = p->window_open(node, HUD_STR("hud test_macos"), 300, 200, true, false);
    p->stop();
}

static void test_stop_while_reading(void)
{
    /* The pipe stays open, so the reader is blocked when run stops. */
    int write_end;
    FILE *in = pipe_input(&write_end);
    put(write_end, "x");
    hal_window *window = NULL;
    double start = now();
    CHECK(p->run(in, stop_on_input, NULL, &window));
    CHECK(window && now() - start < 2);
    p->window_close(window);
    close(write_end);
    fclose(in);
}

static void expect_failure(void *context, const hal_event *e)
{
    CHECK(e->type == HAL_INPUT_ENDED && e->failed);
    *(bool *)context = true;
    p->stop();
}

static void test_read_fails(void)
{
    /* A folder cannot be read as a stream. */
    FILE *in = fdopen(open(".", O_RDONLY), "rb");
    CHECK(in);
    bool failed = false;
    CHECK(p->run(in, expect_failure, NULL, &failed));
    CHECK(failed);
    fclose(in);
}

/* A window without a title bar: its size, the content's answers deciding
   between moving the window and a press, double clicks by the user's
   setting, and its buttons' commands. */
static struct {
    int write;
    hal_window *window;
    NSWindow *ns;
    float scale;
    int hits, downs, ups, moves, drags, minimizes, paints;
    enum { OPENED, ZOOMING, RESTORING, MINIMIZING, DONE } stage;
    bool ended;
} u;

/* Records a drag instead of starting one, so the real pointer takes no part,
   and counts minimizing, which a process started over ssh cannot do. */
@interface TestWindow : NSWindow
@end

@implementation TestWindow
- (void)performWindowDragWithEvent:(NSEvent *)event
{
    (void)event;
    u.drags++;
}

- (void)miniaturize:(id)sender
{
    u.minimizes++;
    [super miniaturize:sender];
}
@end

/* A header 30 tall that moves the window, except from 200 on. */
static hal_part bar_hit(void *context, hud_handle window, float x, float y)
{
    CHECK(context == &u && hud_handle_equal(window, node));
    u.hits++;
    return y < 30 && x < 200 ? HAL_PART_DRAG : HAL_PART_CONTENT;
}

/* A mouse event at x, y, in logical units from the content's top left. */
static NSEvent *bar_event(NSEventType type, double x, double y, NSInteger clicks)
{
    return [NSEvent mouseEventWithType:type
                              location:[u.ns.contentView convertPoint:NSMakePoint(x, y) toView:nil]
                         modifierFlags:0
                             timestamp:now()
                          windowNumber:u.ns.windowNumber
                               context:nil
                           eventNumber:0
                            clickCount:clicks
                              pressure:1];
}

/* Posts a click to the window, as the window server would. */
static void bar_click(double x, double y, NSInteger clicks)
{
    [u.ns sendEvent:bar_event(NSEventTypeLeftMouseDown, x, y, clicks)];
    [u.ns sendEvent:bar_event(NSEventTypeLeftMouseUp, x, y, clicks)];
}

/* What a double click on a title bar does, for this process only. */
static void double_click_does(NSString *action)
{
    [NSUserDefaults.standardUserDefaults setVolatileDomain:@{@"AppleActionOnDoubleClick" : action}
                                                   forName:NSArgumentDomain];
}

static void soon(void (^block)(void))
{
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, block);
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

/* Outside the handler, as the window server delivers clicks at any time. */
static void check_bar(void)
{
    NSView *view = u.ns.contentView;
    /* The content gets clicks in the top strip, under the system's title bar,
       which never moves the window by itself. */
    NSView *frame = view.superview;
    CHECK([frame hitTest:[view convertPoint:NSMakePoint(250, 10) toView:nil]] == view);
    CHECK([frame hitTest:[view convertPoint:NSMakePoint(50, 10) toView:nil]] == view);
    CHECK(!view.mouseDownCanMoveWindow);

    /* The system's buttons fit the space kept for them, with as much space
       before them as after. */
    NSButton *first = [u.ns standardWindowButton:NSWindowCloseButton];
    NSButton *last = [u.ns standardWindowButton:NSWindowZoomButton];
    NSRect left = [first convertRect:first.bounds toView:view], right = [last convertRect:last.bounds toView:view];
    CHECK(left.origin.x > 0 && NSMaxX(right) > left.origin.x);
    CHECK(fabs(p->buttons_width - (left.origin.x + NSMaxX(right))) <= 1);
    CHECK(left.origin.y >= 0 && NSMaxY(right) <= 30);

    /* A press where the content says so, and a move. */
    int hits = u.hits;
    [view mouseMoved:bar_event(NSEventTypeMouseMoved, 250, 10, 0)];
    [view mouseDown:bar_event(NSEventTypeLeftMouseDown, 250, 10, 1)];
    [view mouseUp:bar_event(NSEventTypeLeftMouseUp, 250, 10, 1)];
    CHECK(u.hits == hits + 1 && u.moves == 1 && u.downs == 2 && u.ups == 2 && u.drags == 0);

    /* Elsewhere the window is moved, also when it is not active, and the
       content sees nothing of it. */
    bar_click(50, 10, 1);
    CHECK(u.hits > hits + 1 && u.drags == 1 && u.downs == 2 && u.ups == 2);

    /* A double click there does nothing, if the user says so. */
    double_click_does(@"None");
    bar_click(50, 10, 2);
    CHECK(u.drags == 1 && u.downs == 2 && u.ups == 2 && !u.ns.zoomed);

    /* Then it zooms. */
    u.stage = ZOOMING;
    double_click_does(@"Maximize");
    bar_click(50, 10, 2);
}

static void bar_handler(void *context, const hal_event *e)
{
    CHECK(context == &u);
    switch (e->type) {
    case HAL_INPUT:
        u.window = p->window_open(node, HUD_STR("hud test_macos bar"), 300, 200, false, false);
        CHECK(u.window);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos bar"])
                u.ns = window;
        /* The title is kept for the Dock, but not shown. */
        CHECK(u.ns && u.ns.visible && u.ns.titleVisibility == NSWindowTitleHidden && u.ns.titlebarAppearsTransparent);
        CHECK(object_getClass(u.ns) == [NSWindow class]);
        object_setClass(u.ns, [TestWindow class]);
        break;
    case HAL_RESIZED:
        u.scale = e->scale;
        if (u.stage == OPENED) {
            /* The size asked for is the whole window, all of it content. */
            CHECK(!e->maximized && e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            CHECK(NSEqualSizes(u.ns.frame.size, NSMakeSize(300, 200)));
            CHECK(NSEqualRects(u.ns.contentView.frame, NSMakeRect(0, 0, 300, 200)));
            /* Inside the handler hit is not asked, and a press is a press. */
            NSView *view = u.ns.contentView;
            [view mouseDown:bar_event(NSEventTypeLeftMouseDown, 50, 10, 1)];
            [view mouseUp:bar_event(NSEventTypeLeftMouseUp, 50, 10, 1)];
            CHECK(u.hits == 0 && u.downs == 0);
        } else if (u.stage == ZOOMING && e->maximized) {
            CHECK(u.ns.zoomed && e->width > (int)(300 * e->scale + 0.5f));
            u.stage = RESTORING;
            soon(^{
                p->window_control(u.window, HAL_TOGGLE_MAXIMIZE);
                CHECK(u.ns.zoomed); /* later */
            });
        } else if (u.stage == RESTORING && !e->maximized && e->width == (int)(300 * e->scale + 0.5f) &&
                   e->height == (int)(200 * e->scale + 0.5f)) {
            /* Back to where it was. Then a double click minimizes, if the
               user says so, and so does the button. */
            u.stage = MINIMIZING;
            soon(^{
                double_click_does(@"Minimize");
                bar_click(50, 10, 2);
                CHECK(u.minimizes == 1 && u.downs == 2);
                p->window_control(u.window, HAL_MINIMIZE);
                CHECK(u.minimizes == 1); /* later */
                soon(^{
                    CHECK(u.minimizes == 2);
                    u.stage = DONE;
                    close(u.write); /* the end of the input */
                });
            });
        }
        break;
    case HAL_PAINT:
        /* The content reaches the top, beneath the title bar. */
        present(u.window, (int)lround(300 * u.scale), (int)lround(200 * u.scale));
        if (++u.paints == 1) {
            CHECK(shown(u.ns, u.scale, 150, 2) == 0xFF336699 && shown(u.ns, u.scale, 150, 20) == 0xFF336699);
            soon(^{
                check_bar();
            });
        }
        break;
    case HAL_POINTER_MOVE:
        /* The real pointer may cross the window too. */
        if (same(e->x, 250) && same(e->y, 10))
            u.moves++;
        break;
    case HAL_POINTER_DOWN:
        u.downs++;
        CHECK(u.downs == 1 ? same(e->x, 50) && same(e->y, 10) : same(e->x, 250) && same(e->y, 10));
        break;
    case HAL_POINTER_UP:
        u.ups++;
        CHECK(u.ups == u.downs);
        break;
    case HAL_INPUT_ENDED:
        CHECK(u.stage == DONE);
        u.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_no_title_bar(void)
{
    NSDictionary *arguments = [NSUserDefaults.standardUserDefaults volatileDomainForName:NSArgumentDomain];
    FILE *in = pipe_input(&u.write);
    put(u.write, "x");
    CHECK(p->run(in, bar_handler, bar_hit, &u));
    CHECK(u.ended && u.drags == 1 && u.downs == 2 && u.minimizes == 2);
    [NSUserDefaults.standardUserDefaults setVolatileDomain:arguments forName:NSArgumentDomain];
    p->window_close(u.window);
    fclose(in);
}

/* Wakes: a later one replaces an earlier one, 0 is the display's next
   frame, and one comes for each that is asked for. */
static struct {
    hal_window *window;
    int step;
    double asked_at;
} wake;

static void wake_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wake.window)
        wake.window = p->window_open(node, HUD_STR("hud test_macos"), 300, 200, true, false);
    if (e->type != HAL_PAINT)
        return;
    double time = now();
    CHECK(e->time <= time && time - e->time < 0.05);
    double since = time - wake.asked_at;
    if (wake.step == 0) { /* the first paint */
        p->window_wake(wake.window, 5);
        p->window_wake(wake.window, 0.1);
    } else if (wake.step == 1) {
        CHECK(since >= 0.099 && since < 1);
        p->window_wake(wake.window, 0);
    } else if (wake.step < 10) {
        CHECK(since < 0.2);
        p->window_wake(wake.window, wake.step < 9 ? 0 : 0.3);
    } else {
        CHECK(since >= 0.299 && since < 1);
        p->stop();
    }
    wake.step++;
    wake.asked_at = time;
    CHECK(p->reduce_motion() == NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion);
}

static void test_wake(void)
{
    int write_end;
    FILE *in = pipe_input(&write_end);
    put(write_end, "x");
    CHECK(p->run(in, wake_handler, NULL, NULL));
    CHECK(wake.window && wake.step == 11);
    p->window_close(wake.window);
    close(write_end);
    fclose(in);
}

/* The system's theme: what dark answers, a change of the application's
   effective appearance, which the test makes by giving the application an
   appearance of its own, never changing the system's, and a window's. */
static struct {
    hal_window *window;
    NSWindow *ns;
    bool want; /* what dark should answer at the change */
    int changes;
} th;

static bool effective_dark(void)
{
    NSAppearanceName name =
        [NSApp.effectiveAppearance bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]];
    return [name isEqualToString:NSAppearanceNameDarkAqua];
}

static void theme_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !th.window) {
        th.window = p->window_open(node, HUD_STR("hud test_macos theme"), 300, 200, true, false);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos theme"])
                th.ns = window;
        CHECK(th.ns && p->dark() == effective_dark());
        th.want = !p->dark();
        NSApp.appearance = [NSAppearance appearanceNamed:th.want ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
        CHECK(th.changes == 0); /* later, as this is inside the handler */
    } else if (e->type == HAL_THEME_CHANGED && th.changes++ == 0) {
        CHECK(hud_handle_equal(e->window, HUD_NO_HANDLE) && p->dark() == th.want);
        NSApp.appearance = nil;
        p->stop();
    }
}

static void test_theme(void)
{
    int write_end;
    FILE *in = pipe_input(&write_end);
    put(write_end, "x");
    CHECK(p->run(in, theme_handler, NULL, NULL));
    CHECK(th.changes >= 1 && p->dark() == !th.want);

    /* A fixed theme gives the window that appearance, and following gives
       it none, so that it follows the application's. */
    p->window_dark(th.window, true, false);
    CHECK([th.ns.appearance.name isEqualToString:NSAppearanceNameDarkAqua]);
    p->window_dark(th.window, false, false);
    CHECK([th.ns.appearance.name isEqualToString:NSAppearanceNameAqua]);
    p->window_dark(th.window, true, true);
    CHECK(th.ns.appearance == nil);
    p->window_close(th.window);
    close(write_end);
    fclose(in);
}

/* Files dragged in from another program. The test calls the view's
   dragging methods as AppKit would, outside the handler, with a stand-in
   for the drag and a pasteboard of its own, so no real drag takes place. */
@interface TestDrag : NSObject
@property NSPoint draggingLocation; /* in the window */
@property NSDragOperation draggingSourceOperationMask;
@property NSPasteboard *draggingPasteboard;
@property id draggingSource; /* nil from another program */
@end

@implementation TestDrag
@end

static struct {
    int write;
    hal_window *window;
    NSWindow *ns;
    hal_cursor answer; /* what the handler asks for while files move */
    bool close_on_move;
    int moves, leaves, drops;
    float x, y;
    char paths[2048]; /* the last drop's, each followed by | */
    bool scheduled, checked, ended;
} f;

/* A drag at x, y in the content, of these objects, that the source lets be
   copied or not. */
static id<NSDraggingInfo> drag_of(NSArray *objects, double x, double y, bool copy)
{
    TestDrag *drag = [[TestDrag alloc] init];
    drag.draggingLocation = [f.ns.contentView convertPoint:NSMakePoint(x, y) toView:nil];
    drag.draggingSourceOperationMask = copy ? NSDragOperationEvery : NSDragOperationMove;
    drag.draggingPasteboard = [NSPasteboard pasteboardWithUniqueName];
    [drag.draggingPasteboard clearContents];
    CHECK([drag.draggingPasteboard writeObjects:objects]);
    return (id<NSDraggingInfo>)drag;
}

static void move_drag(id<NSDraggingInfo> drag, double x, double y)
{
    ((TestDrag *)drag).draggingLocation = [f.ns.contentView convertPoint:NSMakePoint(x, y) toView:nil];
}

static void forget(id<NSDraggingInfo> drag)
{
    [drag.draggingPasteboard releaseGlobally];
}

static void check_files(void)
{
    NSView<NSDraggingDestination> *view = (NSView<NSDraggingDestination> *)f.ns.contentView;
    CHECK([view.registeredDraggedTypes containsObject:NSPasteboardTypeFileURL]);
    NSURL *one = [NSURL fileURLWithPath:@"/tmp/a.txt"];

    /* Text and other URLs without files are refused, and the handler hears
       nothing of them. */
    id<NSDraggingInfo> text = drag_of(@[ @"text", [NSURL URLWithString:@"https://example.com/x"] ], 10, 20, true);
    CHECK([view draggingEntered:text] == NSDragOperationNone);
    CHECK([view draggingUpdated:text] == NSDragOperationNone);
    [view draggingExited:text];
    forget(text);
    /* Files the source would only move are refused too. */
    id<NSDraggingInfo> moved = drag_of(@[ one ], 10, 20, false);
    CHECK([view draggingEntered:moved] == NSDragOperationNone);
    [view draggingExited:moved];
    forget(moved);
    CHECK(f.moves == 0 && f.leaves == 0);

    /* The cursor the handler asks for is the answer, and it is always a
       copy. Leaving is told, once. */
    id<NSDraggingInfo> drag = drag_of(@[ one ], 10, 20, true);
    f.answer = HAL_CURSOR_NOT_ALLOWED;
    CHECK([view draggingEntered:drag] == NSDragOperationNone);
    CHECK(f.moves == 1 && same(f.x, 10) && same(f.y, 20));
    f.answer = HAL_CURSOR_COPY;
    move_drag(drag, 30, 40);
    CHECK([view draggingUpdated:drag] == NSDragOperationCopy);
    CHECK(f.moves == 2 && same(f.x, 30) && same(f.y, 40));
    f.answer = HAL_CURSOR_MOVE;
    CHECK([view draggingUpdated:drag] == NSDragOperationCopy);
    [view draggingExited:drag];
    [view draggingEnded:drag];
    CHECK(f.moves == 3 && f.leaves == 1);
    forget(drag);

    /* Several files and a folder, with spaces, accents and percent signs,
       in their form on disk. Other URLs are left out. */
    NSArray<NSString *> *names = @[ @"/tmp/My Files/caf\u00e9 100%.txt", @"/tmp/folder" ];
    drag = drag_of(@[ [NSURL fileURLWithPath:names[0]], [NSURL URLWithString:@"https://example.com/x"],
                      [NSURL fileURLWithPath:names[1] isDirectory:YES] ], 10, 20, true);
    f.answer = HAL_CURSOR_COPY;
    CHECK([view draggingEntered:drag] == NSDragOperationCopy);
    move_drag(drag, 50, 60);
    CHECK([view performDragOperation:drag]);
    [view draggingEnded:drag];
    char want[1024];
    snprintf(want, sizeof want, "%s|%s|", names[0].fileSystemRepresentation, names[1].fileSystemRepresentation);
    CHECK(f.drops == 1 && f.leaves == 1 && same(f.x, 50) && same(f.y, 60) && strcmp(f.paths, want) == 0);
    forget(drag);

    /* Without a file left, a drop is a leave. */
    drag = drag_of(@[ one ], 10, 20, true);
    CHECK([view draggingEntered:drag] == NSDragOperationCopy);
    [drag.draggingPasteboard clearContents];
    CHECK(![view performDragOperation:drag]);
    CHECK(f.drops == 1 && f.leaves == 2);
    forget(drag);

    /* The handler closing the window, and AppKit calling on after it closed. */
    drag = drag_of(@[ one ], 10, 20, true);
    f.close_on_move = true;
    CHECK([view draggingEntered:drag] == NSDragOperationNone);
    CHECK(!f.ns.visible);
    CHECK([view draggingUpdated:drag] == NSDragOperationNone);
    CHECK(![view performDragOperation:drag]);
    [view draggingExited:drag];
    CHECK(f.moves == 6 && f.drops == 1 && f.leaves == 2);
    forget(drag);
    f.checked = true;
    close(f.write); /* the end of the input */
}

static void files_handler(void *context, const hal_event *e)
{
    CHECK(context == &f);
    switch (e->type) {
    case HAL_INPUT:
        f.window = p->window_open(node, HUD_STR("hud test_macos files"), 300, 200, true, false);
        CHECK(f.window);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos files"])
                f.ns = window;
        CHECK(f.ns);
        break;
    case HAL_PAINT:
        if (!f.scheduled)
            soon(^{
                check_files();
            });
        f.scheduled = true;
        break;
    case HAL_DRAG_MOVE:
        f.moves++;
        f.x = e->x;
        f.y = e->y;
        p->window_cursor(f.window, f.answer);
        if (f.close_on_move)
            p->window_close(f.window);
        break;
    case HAL_DRAG_LEAVE:
        f.leaves++;
        p->window_cursor(f.window, HAL_CURSOR_ARROW);
        break;
    case HAL_DRAG_DROP: {
        f.drops++;
        f.x = e->x;
        f.y = e->y;
        size_t len = 0;
        for (size_t i = 0; i < e->path_count; i++) {
            CHECK(len + e->paths[i].len + 1 < sizeof f.paths);
            memcpy(f.paths + len, e->paths[i].data, e->paths[i].len);
            len += e->paths[i].len;
            f.paths[len++] = '|';
        }
        f.paths[len] = 0;
        p->window_cursor(f.window, HAL_CURSOR_ARROW);
        break;
    }
    case HAL_INPUT_ENDED:
        f.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_files(void)
{
    FILE *in = pipe_input(&f.write);
    put(f.write, "x");
    CHECK(p->run(in, files_handler, NULL, &f));
    CHECK(f.ended && f.checked);
    fclose(in);
}

/* A drag handed to AppKit, from window A, over window B. The test stands
   in for AppKit's session, so no real drag takes place, and calls the
   source's and B's dragging methods as AppKit would. */
static const hud_handle node_b = {8, 1};

static struct {
    int write;
    hal_window *a, *b;
    NSWindow *a_ns, *b_ns;
    /* What the last drag began with, and whether it fails to begin. */
    NSView *view;
    NSArray<NSDraggingItem *> *items;
    NSEvent *event;
    id<NSDraggingSource> source;
    id session;
    bool fail;
    hal_cursor answer; /* what the handler asks for over B */
    int begins, moves, leaves, drops, ends;
    float x, y;
    bool own, copy;
    size_t path_count;
    bool scheduled, checked, ended;
} g;

static id fake_begin(NSView *view, NSArray<NSDraggingItem *> *items, NSEvent *event, id<NSDraggingSource> source)
{
    g.begins++;
    g.view = view;
    g.items = items;
    g.event = event;
    g.source = source;
    g.session = g.fail ? nil : [[NSObject alloc] init];
    return g.session;
}

/* The drag over B at x, y, as AppKit gives it: the source when it is this
   process's, and the operations it offers, Copy alone while Option is held. */
static id<NSDraggingInfo> over_b(id source, NSArray *objects, NSDragOperation mask, double x, double y)
{
    TestDrag *drag = [[TestDrag alloc] init];
    drag.draggingLocation = [g.b_ns.contentView convertPoint:NSMakePoint(x, y) toView:nil];
    drag.draggingSourceOperationMask = mask;
    drag.draggingSource = source;
    drag.draggingPasteboard = [NSPasteboard pasteboardWithUniqueName];
    [drag.draggingPasteboard clearContents];
    CHECK([drag.draggingPasteboard writeObjects:objects]);
    return (id<NSDraggingInfo>)drag;
}

static void end_session(id session)
{
    [g.source draggingSession:(NSDraggingSession *)session endedAtPoint:NSZeroPoint operation:NSDragOperationNone];
}

static void check_drag(void)
{
    NSView<NSDraggingDestination> *b = (NSView<NSDraggingDestination> *)g.b_ns.contentView;
    CHECK([b.registeredDraggedTypes containsObject:@"hud.drag"]);
    NSDragOperation both = NSDragOperationCopy | NSDragOperationMove;

    /* Files with spaces, accents and a percent sign, and a picture of 20 by
       10 pixels with the pointer 5, 5 in. */
    hud_str paths[] = {HUD_STR("/tmp/My Files/caf\xC3\xA9 100%.txt"), HUD_STR("/tmp/folder")};
    uint32_t pixels[20 * 10];
    for (int i = 0; i < 20 * 10; i++)
        pixels[i] = 0x80800000;
    p->drag_start(g.a, paths, 2, pixels, 20, 10, 5, 5);
    CHECK(g.begins == 1 && g.view == g.a_ns.contentView && g.source && g.ends == 0);
    CHECK(g.event.type == NSEventTypeLeftMouseDragged && g.event.windowNumber == g.a_ns.windowNumber);
    CHECK(g.items.count == 3);
    NSPasteboardItem *mark = g.items[0].item;
    CHECK([mark isKindOfClass:NSPasteboardItem.class] && [mark.types containsObject:@"hud.drag"]);
    /* A file URL decomposes the accent, which the disk takes as the same. */
    CHECK([((NSURL *)g.items[1].item).path.precomposedStringWithCanonicalMapping
        isEqualToString:@"/tmp/My Files/caf\u00e9 100%.txt"]);
    CHECK([((NSURL *)g.items[2].item).path isEqualToString:@"/tmp/folder"]);
    /* In logical units, the pointer where it was asked for. */
    double scale = g.a_ns.backingScaleFactor;
    NSRect frame = g.items[0].draggingFrame;
    NSPoint at = [g.a_ns.contentView convertPoint:g.event.locationInWindow fromView:nil];
    CHECK(same((float)frame.size.width, (float)(20 / scale)) && same((float)frame.size.height, (float)(10 / scale)));
    CHECK(same((float)(at.x - frame.origin.x), (float)(5 / scale)) &&
          same((float)(at.y - frame.origin.y), (float)(5 / scale)));
    CHECK(g.items[0].imageComponents.count > 0);
    /* Other programs are offered a copy, and the process a move too. */
    NSDraggingSession *session = (NSDraggingSession *)g.session;
    CHECK([g.source draggingSession:session sourceOperationMaskForDraggingContext:NSDraggingContextOutsideApplication] ==
          NSDragOperationCopy);
    CHECK([g.source draggingSession:session sourceOperationMaskForDraggingContext:NSDraggingContextWithinApplication] ==
          both);

    /* Over B it is the process's own, with the handler's cursor the answer:
       a move, and with Option a copy. */
    NSArray *files = @[ [NSURL fileURLWithPath:@"/tmp/a.txt"] ];
    id<NSDraggingInfo> drag = over_b(g.source, files, both, 10, 20);
    g.answer = HAL_CURSOR_MOVE;
    CHECK([b draggingEntered:drag] == NSDragOperationMove);
    CHECK(g.moves == 1 && g.own && !g.copy && g.path_count == 0 && same(g.x, 10) && same(g.y, 20));
    ((TestDrag *)drag).draggingSourceOperationMask = NSDragOperationCopy;
    g.answer = HAL_CURSOR_COPY;
    CHECK([b draggingUpdated:drag] == NSDragOperationCopy);
    CHECK(g.moves == 2 && g.own && g.copy);
    g.answer = HAL_CURSOR_NOT_ALLOWED;
    CHECK([b draggingUpdated:drag] == NSDragOperationNone);
    [b draggingExited:drag];
    CHECK(g.moves == 3 && g.leaves == 1 && g.own);
    /* Dropped, without its files. */
    ((TestDrag *)drag).draggingSourceOperationMask = both;
    g.answer = HAL_CURSOR_MOVE;
    CHECK([b draggingEntered:drag] == NSDragOperationMove);
    ((TestDrag *)drag).draggingLocation = [g.b_ns.contentView convertPoint:NSMakePoint(30, 40) toView:nil];
    CHECK([b performDragOperation:drag]);
    [b draggingEnded:drag];
    CHECK(g.drops == 1 && g.own && !g.copy && g.path_count == 0 && same(g.x, 30) && same(g.y, 40));
    CHECK(g.leaves == 1 && g.ends == 0);
    [drag.draggingPasteboard releaseGlobally];

    /* Ended, once, and only by its own session. */
    end_session([[NSObject alloc] init]);
    CHECK(g.ends == 0);
    end_session(g.session);
    end_session(g.session);
    CHECK(g.ends == 1);

    /* Once it has ended, or from another hud, the mark is ignored: files
       are taken as from any program, and without files it is refused. */
    NSPasteboardItem *other = [[NSPasteboardItem alloc] init];
    [other setString:@"" forType:@"hud.drag"];
    drag = over_b(g.source, @[ other ], NSDragOperationCopy, 10, 20);
    CHECK([b draggingEntered:drag] == NSDragOperationNone);
    [b draggingExited:drag];
    [drag.draggingPasteboard releaseGlobally];
    drag = over_b(nil, files, NSDragOperationCopy, 10, 20);
    g.answer = HAL_CURSOR_COPY;
    CHECK([b draggingEntered:drag] == NSDragOperationCopy);
    CHECK(g.moves == 5 && !g.own && !g.copy);
    CHECK([b performDragOperation:drag]);
    CHECK(g.drops == 2 && !g.own && g.path_count == 1);
    [drag.draggingPasteboard releaseGlobally];

    /* Without files or a picture there is the mark alone, at a point, as
       AppKit refuses a frame without a size. One that cannot begin ends, but not inside the call. */
    g.fail = true;
    p->drag_start(g.a, NULL, 0, NULL, 0, 0, 0, 0);
    CHECK(g.begins == 2 && g.items.count == 1 && g.items[0].draggingFrame.size.width == 1 && g.ends == 1);
    soon(^{
        CHECK(g.ends == 2);
        /* The source window closing does not end it, AppKit does. */
        g.fail = false;
        hud_str folder = HUD_STR("/tmp/folder");
        p->drag_start(g.a, &folder, 1, NULL, 0, 0, 0, 0);
        CHECK(g.begins == 3 && g.items.count == 2);
        p->window_close(g.a);
        g.a = NULL;
        CHECK(g.ends == 2);
        end_session(g.session);
        CHECK(g.ends == 3);
        /* One still going when the run ends ends with it. */
        p->drag_start(g.b, NULL, 0, NULL, 0, 0, 0, 0);
        g.checked = true;
        close(g.write);
    });
}

static void drag_handler(void *context, const hal_event *e)
{
    CHECK(context == &g);
    switch (e->type) {
    case HAL_INPUT:
        g.a = p->window_open(node, HUD_STR("hud test_macos drag a"), 300, 200, true, false);
        g.b = p->window_open(node_b, HUD_STR("hud test_macos drag b"), 300, 200, true, false);
        CHECK(g.a && g.b);
        for (NSWindow *window in NSApp.windows) {
            if ([window.title isEqualToString:@"hud test_macos drag a"])
                g.a_ns = window;
            if ([window.title isEqualToString:@"hud test_macos drag b"])
                g.b_ns = window;
        }
        CHECK(g.a_ns && g.b_ns);
        break;
    case HAL_PAINT:
        if (!g.scheduled)
            soon(^{
                check_drag();
            });
        g.scheduled = true;
        break;
    case HAL_DRAG_MOVE:
    case HAL_DRAG_LEAVE:
    case HAL_DRAG_DROP:
        CHECK(hud_handle_equal(e->window, node_b));
        g.moves += e->type == HAL_DRAG_MOVE;
        g.leaves += e->type == HAL_DRAG_LEAVE;
        g.drops += e->type == HAL_DRAG_DROP;
        g.x = e->x;
        g.y = e->y;
        g.own = e->own;
        g.copy = e->copy;
        g.path_count = e->path_count;
        p->window_cursor(g.b, e->type == HAL_DRAG_MOVE ? g.answer : HAL_CURSOR_ARROW);
        break;
    case HAL_DRAG_ENDED:
        CHECK(hud_handle_equal(e->window, g.ends < 3 ? node : node_b));
        g.ends++;
        break;
    case HAL_INPUT_ENDED:
        g.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_drag(void)
{
    macos_drag_begin = fake_begin;
    FILE *in = pipe_input(&g.write);
    put(g.write, "x");
    CHECK(p->run(in, drag_handler, NULL, &g));
    CHECK(g.ended && g.checked && g.ends == 4);
    p->window_close(g.b);
    fclose(in);
}

/* A transparent window: borderless, clear and without a shadow, yet able to
   become key, showing its pixels' alpha, moved without a resize, and zoomed
   and restored as others are. */
static struct {
    int write;
    hal_window *window;
    NSWindow *ns;
    float scale;
    int resizes, paints;
    enum { CLEAR_OPENED, CLEAR_ZOOMING, CLEAR_RESTORING, CLEAR_DONE } stage;
    bool ended;
} c;

/* The left half red at half, and the right half clear. */
static void present_halves(int width, int height)
{
    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = (int)(i % (size_t)width) < width / 2 ? 0x80800000 : 0;
    p->window_present(c.window, pixels, width, height);
    free(pixels);
}

static void check_clear(void)
{
    /* Its layers keep the alpha, premultiplied. */
    CGImageRef image = (__bridge CGImageRef)c.ns.contentView.layer.contents;
    CHECK(image && CGImageGetAlphaInfo(image) == kCGImageAlphaPremultipliedFirst);
    CHECK(shown(c.ns, c.scale, 5, 5) == 0x80800000 && shown(c.ns, c.scale, (int)(295 * c.scale), 5) == 0);

    /* Moved, it keeps its size, so nothing is reported. */
    NSPoint origin = c.ns.frame.origin;
    [c.ns setFrameOrigin:NSMakePoint(origin.x + 30, origin.y - 20)];
    CHECK(c.ns.frame.origin.x == origin.x + 30 && c.resizes == 1);

    c.stage = CLEAR_ZOOMING;
    p->window_control(c.window, HAL_TOGGLE_MAXIMIZE);
}

static void clear_handler(void *context, const hal_event *e)
{
    CHECK(context == &c);
    switch (e->type) {
    case HAL_INPUT:
        c.window = p->window_open(node, HUD_STR("hud test_macos clear"), 300, 200, false, true);
        CHECK(c.window);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos clear"])
                c.ns = window;
        CHECK(c.ns && c.ns.visible && !c.ns.opaque && !c.ns.hasShadow && c.ns.backgroundColor.alphaComponent == 0);
        CHECK(!(c.ns.styleMask & (NSWindowStyleMaskTitled | NSWindowStyleMaskResizable)));
        CHECK(c.ns.canBecomeKeyWindow && c.ns.canBecomeMainWindow);
        CHECK(![c.ns standardWindowButton:NSWindowCloseButton]);
        break;
    case HAL_RESIZED:
        c.resizes++;
        c.scale = e->scale;
        if (c.stage == CLEAR_OPENED) {
            /* The size asked for is the whole window. */
            CHECK(!e->maximized && e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            CHECK(NSEqualSizes(c.ns.frame.size, NSMakeSize(300, 200)));
        } else if (c.stage == CLEAR_ZOOMING && e->maximized) {
            CHECK(c.ns.zoomed && e->width > (int)(300 * e->scale + 0.5f));
            c.stage = CLEAR_RESTORING;
            soon(^{
                p->window_control(c.window, HAL_TOGGLE_MAXIMIZE);
            });
        } else if (c.stage == CLEAR_RESTORING && !e->maximized && e->width == (int)(300 * e->scale + 0.5f)) {
            c.stage = CLEAR_DONE;
            soon(^{
                close(c.write); /* the end of the input */
            });
        }
        break;
    case HAL_PAINT:
        present_halves((int)lround(c.ns.frame.size.width * c.scale), (int)lround(c.ns.frame.size.height * c.scale));
        if (++c.paints == 1)
            soon(^{
                check_clear();
            });
        break;
    case HAL_INPUT_ENDED:
        CHECK(c.stage == CLEAR_DONE);
        c.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_transparent(void)
{
    FILE *in = pipe_input(&c.write);
    put(c.write, "x");
    CHECK(p->run(in, clear_handler, NULL, &c));
    CHECK(c.ended);
    p->window_close(c.window);
    fclose(in);
}

static void *watchdog(void *unused)
{
    (void)unused;
    sleep(20);
    fputs("test_macos: timed out\n", stderr);
    _exit(1);
}

/* Quit must not end the process, so getting here early is a failure. */
static void finished(void)
{
    if (!t.ended) {
        fputs("test_macos: exited early\n", stderr);
        _exit(1);
    }
}

/* The wheel, handed to the content view as AppKit would: a trackpad's
   movement in points, as it is, and a wheel's step, as HUD_WHEEL_STEP,
   both turned so that positive shows later content. */
static struct {
    hal_window *window;
    NSWindow *ns;
    int wheels;
} wh;

static void scroll_view(CGScrollEventUnit unit, int32_t down, int32_t right)
{
    CGEventRef cg = CGEventCreateScrollWheelEvent(NULL, unit, 2, -down, -right);
    CHECK(cg);
    CGEventSetTimestamp(cg, (CGEventTimestamp)(now() * 1e9));
    NSEvent *event = [NSEvent eventWithCGEvent:cg];
    CFRelease(cg);
    NSView *view = wh.ns.contentView;
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        [view scrollWheel:event];
    });
}

static void wheel_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wh.window) {
        wh.window = p->window_open(node, HUD_STR("hud test_macos wheel"), 300, 200, true, false);
        for (NSWindow *window in NSApp.windows)
            if ([window.title isEqualToString:@"hud test_macos wheel"])
                wh.ns = window;
        CHECK(wh.ns);
        scroll_view(kCGScrollEventUnitPixel, 30, -12);
        scroll_view(kCGScrollEventUnitLine, 1, 0);
        return;
    }
    if (e->type != HAL_SCROLL)
        return;
    CHECK(hud_handle_equal(e->window, node) && e->time > 0);
    wh.wheels++;
    if (wh.wheels == 1) {
        CHECK(same(e->dy, 30) && same(e->dx, -12));
    } else {
        /* A step, or more if the system speeds it up. */
        CHECK(e->dx == 0 && e->dy >= HUD_WHEEL_STEP);
        p->stop();
    }
}

static void test_wheel(void)
{
    int write_end;
    FILE *in = pipe_input(&write_end);
    put(write_end, "x");
    CHECK(p->run(in, wheel_handler, NULL, NULL));
    CHECK(wh.wheels == 2);
    p->window_close(wh.window);
    close(write_end);
    fclose(in);
}

int main(void)
{
    CFDictionaryRef session = CGSessionCopyCurrentDictionary();
    if (!session) {
        puts("test_macos: skipped, as there is no window server");
        return 77;
    }
    CFRelease(session);

    pthread_t thread;
    CHECK(pthread_create(&thread, NULL, watchdog, NULL) == 0);
    atexit(finished);
    @autoreleasepool {
        test_window();
        test_stop_while_reading();
        test_read_fails();
        test_no_title_bar();
        test_wake();
        test_wheel();
        test_theme();
        test_files();
        test_transparent();
        test_drag();
    }
    return 0;
}
