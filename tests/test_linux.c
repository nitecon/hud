/* Runs the Linux backend with a real window and real pipe input. A second
   connection finds the window and sends it events with XSendEvent, as a
   window manager would, so the real mouse is never used. Without a display,
   only the failure to start is tested, and the rest is skipped. */
#define _POSIX_C_SOURCE 200809L

#include "linux.h"
#include "test.h"
#include "xlib.h"

#include <dlfcn.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { SKIPPED = 77 };

static const hal_platform *const p = &linux_platform;
static const hud_handle node = {7, 1};
static const char title[] = "hud test_linux \xC3\xA9";

/* The test's own connection. */
#define FUNCTIONS(X)                                                                                            \
    X(Display *, XOpenDisplay, (const char *))                                                                  \
    X(Window, XDefaultRootWindow, (Display *))                                                                  \
    X(Atom, XInternAtom, (Display *, const char *, Bool))                                                       \
    X(Status, XQueryTree, (Display *, Window, Window *, Window *, Window **, unsigned *))                        \
    X(int, XGetWindowProperty,                                                                                  \
      (Display *, Window, Atom, long, long, Bool, Atom, Atom *, int *, unsigned long *, unsigned long *,         \
       unsigned char **))                                                                                       \
    X(int, XFree, (void *))                                                                                     \
    X(Status, XSendEvent, (Display *, Window, Bool, long, XEvent *))                                            \
    X(int, XResizeWindow, (Display *, Window, unsigned, unsigned))                                              \
    X(int, XSync, (Display *, Bool))                                                                            \
    X(XImage *, XGetImage, (Display *, Drawable, int, int, unsigned, unsigned, unsigned long, int))

#define DECLARE(result, name, params) result(*name) params;
#define LOAD(result, name, params) &&(x.name = (result(*) params)dlsym(library, #name))

static struct {
    FUNCTIONS(DECLARE)
    Display *display;
    Window root;
} x;

static struct {
    int write; /* the test's end of the pipe */
    hal_window *window;
    Window id;
    int width, height;
    float scale;
    int inputs, resizes, paints;
    double written_at;
    bool moved, pressed, released, close_requested, lost, ended;
} t;

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void nap(void)
{
    nanosleep(&(struct timespec){.tv_nsec = 10000000}, NULL);
}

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

static Atom atom(const char *name)
{
    return x.XInternAtom(x.display, name, 0);
}

/* A property of the window, of the given type, or NULL. Free it with XFree. */
static unsigned char *property(Window w, const char *name, Atom type, unsigned long *count)
{
    Atom actual = 0;
    int format;
    unsigned long after;
    unsigned char *data = NULL;
    x.XGetWindowProperty(x.display, w, atom(name), 0, 1024, 0, type, &actual, &format, count, &after, &data);
    if (data && actual != type) {
        x.XFree(data);
        data = NULL;
    }
    return data;
}

/* The deepest window below parent with our title as its UTF-8 name, or 0.
   The deepest, as a window manager's frame may copy the title. */
static Window find(Window parent)
{
    Window root, up, *children = NULL, found = 0;
    unsigned count = 0;
    if (!x.XQueryTree(x.display, parent, &root, &up, &children, &count))
        return 0;
    for (unsigned i = 0; i < count && !found; i++) {
        found = find(children[i]);
        unsigned long len;
        unsigned char *name = found ? NULL : property(children[i], "_NET_WM_NAME", atom("UTF8_STRING"), &len);
        if (name && len == sizeof title - 1 && memcmp(name, title, len) == 0)
            found = children[i];
        if (name)
            x.XFree(name);
    }
    if (children)
        x.XFree(children);
    return found;
}

static void check_properties(Window w)
{
    unsigned long len;
    unsigned char *class_hint = property(w, "WM_CLASS", XA_STRING, &len);
    CHECK(class_hint && len == 8 && memcmp(class_hint, "hud\0hud\0", 8) == 0);
    x.XFree(class_hint);

    long *pid = (long *)property(w, "_NET_WM_PID", XA_CARDINAL, &len);
    CHECK(pid && len == 1 && pid[0] == getpid());
    x.XFree(pid);

    long *protocols = (long *)property(w, "WM_PROTOCOLS", XA_ATOM, &len);
    CHECK(protocols && len == 1 && (Atom)protocols[0] == atom("WM_DELETE_WINDOW"));
    x.XFree(protocols);
}

/* Whether the window's content soon shows the color at x, y. The drawing
   travels on the other connection, so it may not have arrived yet. */
static bool shows(int px, int py, uint32_t color)
{
    for (int tries = 0; tries < 100; tries++, nap()) {
        XImage *image = x.XGetImage(x.display, t.id, px, py, 1, 1, ~0UL, ZPixmap);
        CHECK(image);
        uint32_t shown = (uint32_t)image->f.get_pixel(image, 0, 0) & 0xFFFFFF;
        image->f.destroy_image(image);
        if (shown == color)
            return true;
    }
    return false;
}

static void send(XEvent e)
{
    e.xany.window = t.id;
    CHECK(x.XSendEvent(x.display, t.id, 0, 0, &e));
}

static void send_button(int type, int px, int py)
{
    send((XEvent){.xbutton = {.type = type, .x = px, .y = py, .button = Button1, .same_screen = 1}});
}

static void send_size(int width, int height)
{
    send((XEvent){.xconfigure = {.type = ConfigureNotify, .configured = t.id, .width = width, .height = height}});
}

static void present(void)
{
    size_t count = (size_t)t.width * (size_t)t.height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = 0xFF336699;
    p->window_present(t.window, pixels, t.width, t.height);
    free(pixels);
}

static void on_input(const hal_event *e)
{
    t.inputs++;
    if (t.inputs == 1) {
        /* Three bytes, though the reader asks for more. */
        CHECK(e->bytes.len == 3 && memcmp(e->bytes.data, "abc", 3) == 0);
        t.window = p->window_open(node, (hud_str){title, sizeof title - 1}, 300, 200, true);
        CHECK(t.window);
        CHECK(t.resizes == 0); /* not inside the call */
        return;
    }
    /* Written while the reader was waiting, and handed over at once. */
    CHECK(t.inputs == 2 && e->bytes.len == 3 && memcmp(e->bytes.data, "def", 3) == 0);
    CHECK(now() - t.written_at < 1);
    /* A press, and then X ends it. */
    send_button(ButtonPress, 1, 1);
    x.XSync(x.display, 0);
}

static void on_resized(const hal_event *e)
{
    t.resizes++;
    t.width = e->width;
    t.height = e->height;
    t.scale = e->scale;
    CHECK(e->scale >= 0.5f && e->scale <= 4);
    if (t.resizes == 1) {
        /* Before any paint, at the size asked for. */
        CHECK(t.paints == 0);
        CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
        return;
    }
    /* The merged sizes were never reported. */
    CHECK(t.resizes == 2 && e->width == 400 && e->height == 240);
    /* The pointer, once resized. */
    send((XEvent){.xmotion = {.type = MotionNotify, .x = 10, .y = 20, .same_screen = 1}});
    send_button(ButtonPress, 10, 20);
    send_button(ButtonRelease, 30, 40);
    send((XEvent){.xclient = {.type = ClientMessage,
                              .message_type = atom("WM_PROTOCOLS"),
                              .format = 32,
                              .data.l = {(long)atom("WM_DELETE_WINDOW")}}});
    x.XSync(x.display, 0);
}

static void on_paint(void)
{
    CHECK(t.resizes >= 1);
    t.paints++;
    if (t.paints == 1) {
        t.id = find(x.root);
        CHECK(t.id);
        check_properties(t.id);
    }
    present();
    CHECK(shows(5, 5, 0x336699));
    if (t.paints > 1)
        return;
    /* Sizes that arrive together merge into the last, which is the current
       one, so nothing is reported. Then a real resize. */
    send_size(333, 222);
    send_size(t.width, t.height);
    x.XSync(x.display, 0);
    x.XResizeWindow(x.display, t.id, 400, 240);
    x.XSync(x.display, 0);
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
        /* Others would be the real pointer. */
        if (same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale))
            t.moved = true;
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer */
    case HAL_POINTER_DOWN:
        if (!t.pressed) {
            CHECK(t.moved && same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale));
            t.pressed = true;
        } else {
            CHECK(t.close_requested && same(e->x, 1.5f / t.scale));
            /* Another window takes the pointer. */
            send((XEvent){.xcrossing = {.type = LeaveNotify, .mode = NotifyGrab, .same_screen = 1}});
            x.XSync(x.display, 0);
            CHECK(!t.lost); /* later, not inside the handler */
        }
        break;
    case HAL_POINTER_UP:
        CHECK(t.pressed && same(e->x, 30.5f / t.scale) && same(e->y, 40.5f / t.scale));
        t.released = true;
        break;
    case HAL_CLOSE_REQUESTED:
        CHECK(t.released);
        CHECK(find(x.root) == t.id); /* left to the host */
        t.close_requested = true;
        put(t.write, "def");
        t.written_at = now();
        break;
    case HAL_CAPTURE_LOST:
        CHECK(t.inputs == 2);
        t.lost = true;
        close(t.write); /* the end of the input */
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
    CHECK(t.ended && t.close_requested && t.paints >= 1 && t.resizes == 2);

    /* The window outlives run: closing it is up to the caller. */
    CHECK(find(x.root) == t.id);
    p->window_close(t.window);
    for (int tries = 0; tries < 100 && find(x.root); tries++)
        nap();
    CHECK(!find(x.root));
    fclose(in);
}

static void stop_on_input(void *context, const hal_event *e)
{
    hal_window **window = context;
    /* Events already on their way may still arrive after stop. */
    if (*window)
        return;
    CHECK(e->type == HAL_INPUT);
    *window = p->window_open(node, HUD_STR("hud test_linux"), 300, 200, true);
    p->stop();
}

static void test_stop_while_reading(void)
{
    /* The pipe stays open, so the input has nothing more when run stops. */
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
    /* A directory opens, but cannot be read. */
    FILE *in = fopen("/", "rb");
    CHECK(in);
    bool failed = false;
    CHECK(p->run(in, expect_failure, NULL, &failed));
    CHECK(failed);
    fclose(in);
}

static void never(void *context, const hal_event *e)
{
    (void)context;
    (void)e;
    CHECK(false);
}

/* Without a display, run fails at once instead of crashing. */
static void test_no_display(void)
{
    const char *display = getenv("DISPLAY");
    char *saved = display ? strdup(display) : NULL;
    CHECK(setenv("DISPLAY", ":4095", 1) == 0);
    int write_end;
    FILE *in = pipe_input(&write_end);
    CHECK(!p->run(in, never, NULL, NULL));
    close(write_end);
    fclose(in);
    CHECK(saved ? setenv("DISPLAY", saved, 1) == 0 : unsetenv("DISPLAY") == 0);
    free(saved);
}

static void timed_out(int number)
{
    (void)number;
    static const char message[] = "test_linux: timed out\n";
    (void)!write(2, message, sizeof message - 1);
    _exit(1);
}

int main(void)
{
    signal(SIGALRM, timed_out);
    alarm(20);
    test_no_display();

    void *library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (!(library FUNCTIONS(LOAD)) || !(x.display = x.XOpenDisplay(NULL))) {
        fputs("test_linux: no display, so skipped\n", stderr);
        return SKIPPED;
    }
    x.root = x.XDefaultRootWindow(x.display);
    test_window();
    test_stop_while_reading();
    test_read_fails();
    return 0;
}
