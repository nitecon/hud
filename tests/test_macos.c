/* Runs the macOS backend with a real window and real pipe input. This file is
   compiled as Objective-C. Pointer input is posted to the application's own
   event queue, so the real mouse is never used. */
#import <AppKit/AppKit.h>

#include "test.h"
#include "macos.h"

#include <fcntl.h>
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
    bool moved, pressed, released, lost, ended;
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

/* The color of a pixel of the content, from the view's own layer drawn at
   the window's scale. */
static uint32_t shown(int x, int y)
{
    /* The whole window's layers, so the content is placed as on the screen. */
    NSView *frame = t.ns.contentView.superview;
    NSRect content = [t.ns.contentView convertRect:t.ns.contentView.bounds toView:frame];
    CHECK(!frame.isFlipped);
    size_t width = (size_t)lround(frame.bounds.size.width * t.scale);
    size_t height = (size_t)lround(frame.bounds.size.height * t.scale);
    x += (int)lround(content.origin.x * t.scale);
    y += (int)lround((frame.bounds.size.height - NSMaxY(content)) * t.scale);

    uint32_t *pixels = hud_realloc(NULL, width * height, sizeof *pixels);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels, width, height, 8, width * sizeof *pixels, space,
                                                 kCGBitmapByteOrder32Little | (CGBitmapInfo)kCGImageAlphaPremultipliedFirst);
    CHECK(context);
    CGContextScaleCTM(context, t.scale, t.scale);
    [frame.layer renderInContext:context];
    uint32_t color = pixels[(size_t)y * width + (size_t)x];
    CGContextRelease(context);
    CGColorSpaceRelease(space);
    free(pixels);
    return color;
}

/* Blue, but the top left pixel red. */
static void present(void)
{
    size_t count = (size_t)t.width * (size_t)t.height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = 0xFF336699;
    pixels[0] = 0xFFCC0000;
    p->window_present(t.window, pixels, t.width, t.height);
    free(pixels);
}

/* Hands a mouse event at x, y, in logical units from the content's top left,
   to the content view soon. It goes straight to the view, as AppKit would
   pass it on, since the window need not be key while testing. */
static void mouse(NSEventType type, double x, double y)
{
    NSView *view = t.ns.contentView;
    NSEvent *event = [NSEvent mouseEventWithType:type
                                        location:[view convertPoint:NSMakePoint(x, y) toView:nil]
                                   modifierFlags:0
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

static void on_input(const hal_event *e)
{
    t.inputs++;
    if (t.inputs == 1) {
        /* Three bytes, though the reader asks for more. */
        CHECK(e->bytes.len == 3 && memcmp(e->bytes.data, "abc", 3) == 0);
        t.window = p->window_open(node, HUD_STR("hud test_macos \xC3\xA9"), 300, 200, true);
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
    CHECK(e->scale >= 1 && e->scale <= 4);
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
    present();
    /* Sharp, the right way up and in sRGB. */
    CHECK(shown(0, 0) == 0xFFCC0000);
    CHECK(shown(1, 0) == 0xFF336699 && shown(0, 1) == 0xFF336699);
    CHECK(shown(t.width - 1, t.height - 1) == 0xFF336699);
    if (t.paints > 1)
        return;
    /* The pointer, once the window is drawn, then the close button and Quit. */
    mouse(NSEventTypeMouseMoved, 10, 20);
    mouse(NSEventTypeLeftMouseDown, 10, 20);
    mouse(NSEventTypeLeftMouseUp, 30, 40);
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
        CHECK(!t.moved && same(e->x, 10) && same(e->y, 20));
        t.moved = true;
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer is elsewhere */
    case HAL_POINTER_DOWN:
        t.downs++;
        if (t.downs == 1) {
            CHECK(t.moved && same(e->x, 10) && same(e->y, 20));
            t.pressed = true;
        } else if (t.downs == 2) {
            CHECK(t.close_requests == 2 && same(e->x, 5) && same(e->y, 5));
        } else {
            CHECK(t.downs == 3 && t.lost);
            close(t.write); /* the end of the input */
        }
        break;
    case HAL_POINTER_UP:
        CHECK(t.pressed && same(e->x, 30) && same(e->y, 40));
        t.released = true;
        break;
    case HAL_CLOSE_REQUESTED:
        /* From the close button, then from Quit. */
        CHECK(t.released && t.ns.visible); /* left to the host */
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
    *window = p->window_open(node, HUD_STR("hud test_macos"), 300, 200, true);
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
    }
    return 0;
}
