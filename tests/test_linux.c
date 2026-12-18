/* Runs the Linux backend with a real window and real pipe input. A second
   connection finds the window and sends it events with XSendEvent, as a
   window manager would, so the real mouse is never used. Without a display,
   only the failure to start is tested, and the rest is skipped. */
#define _POSIX_C_SOURCE 200809L

#include "linux.h"
#include "test.h"
#include "xlib.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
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
    X(XImage *, XGetImage, (Display *, Drawable, int, int, unsigned, unsigned, unsigned long, int))             \
    X(int, XSelectInput, (Display *, Window, long))                                                             \
    X(int, XPending, (Display *))                                                                               \
    X(int, XNextEvent, (Display *, XEvent *))                                                                   \
    X(Status, XGetGeometry,                                                                                     \
      (Display *, Drawable, Window *, int *, int *, unsigned *, unsigned *, unsigned *, unsigned *))            \
    X(int, XChangeProperty, (Display *, Window, Atom, Atom, int, int, const unsigned char *, int))             \
    X(unsigned char, XKeysymToKeycode, (Display *, XID))                                                        \
    X(Window, XCreateSimpleWindow,                                                                              \
      (Display *, Window, int, int, unsigned, unsigned, unsigned, unsigned long, unsigned long))                \
    X(int, XDestroyWindow, (Display *, Window))                                                                 \
    X(int, XSetSelectionOwner, (Display *, Atom, Window, Time))                                                 \
    X(Bool, XTranslateCoordinates, (Display *, Window, Window, int, int, int *, int *, Window *))              \
    X(int, XMoveWindow, (Display *, Window, int, int))                                                          \
    X(Status, XMatchVisualInfo, (Display *, int, int, int, XVisualInfo *))                                      \
    X(int, XDefaultScreen, (Display *))                                                                         \
    X(Window, XGetSelectionOwner, (Display *, Atom))                                                            \
    X(int, XConvertSelection, (Display *, Atom, Atom, Atom, Window, Time))                                      \
    X(int, XChangeWindowAttributes, (Display *, Window, unsigned long, XSetWindowAttributes *))                \
    X(int, XMapRaised, (Display *, Window))                                                                     \
    X(Status, XGetWindowAttributes, (Display *, Window, XWindowAttributes *))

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
    int wheels, keys, middles;
    bool moved, pressed, released, inactive, reactivated, escaped, close_requested, lost, ended;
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

/* The deepest window below parent with the UTF-8 name, or 0. The deepest,
   as a window manager's frame may copy the title. */
static Window find_named(Window parent, const char *name)
{
    Window root, up, *children = NULL, found = 0;
    unsigned count = 0;
    if (!x.XQueryTree(x.display, parent, &root, &up, &children, &count))
        return 0;
    size_t size = strlen(name);
    for (unsigned i = 0; i < count && !found; i++) {
        found = find_named(children[i], name);
        unsigned long len;
        unsigned char *got = found ? NULL : property(children[i], "_NET_WM_NAME", atom("UTF8_STRING"), &len);
        if (got && len == size && memcmp(got, name, len) == 0)
            found = children[i];
        if (got)
            x.XFree(got);
    }
    if (children)
        x.XFree(children);
    return found;
}

/* The window with our title. */
static Window find(Window parent)
{
    return find_named(parent, title);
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
static bool shows(Window id, int px, int py, uint32_t color)
{
    for (int tries = 0; tries < 100; tries++, nap()) {
        XImage *image = x.XGetImage(x.display, id, px, py, 1, 1, ~0UL, ZPixmap);
        CHECK(image);
        uint32_t shown = (uint32_t)image->f.get_pixel(image, 0, 0) & 0xFFFFFF;
        image->f.destroy_image(image);
        if (shown == color)
            return true;
    }
    return false;
}

static void send_to(Window id, XEvent e)
{
    e.xany.window = id;
    CHECK(x.XSendEvent(x.display, id, 0, 0, &e));
}

static void send(XEvent e)
{
    send_to(t.id, e);
}

static void send_button(int type, int px, int py)
{
    send((XEvent){.xbutton = {.type = type, .x = px, .y = py, .button = Button1, .same_screen = 1}});
}

static void send_key(unsigned keycode, unsigned state)
{
    send((XEvent){.xkey = {.type = KeyPress, .keycode = keycode, .state = state, .same_screen = 1}});
}

static void send_focus(int type, int mode)
{
    send((XEvent){.xfocus = {.type = type, .mode = mode}});
}

static void send_size(int width, int height)
{
    send((XEvent){.xconfigure = {.type = ConfigureNotify, .configured = t.id, .width = width, .height = height}});
}

/* The close request, which the window ignores until the host acts on it. */
static void send_close(Window id)
{
    send_to(id, (XEvent){.xclient = {.type = ClientMessage,
                                     .message_type = atom("WM_PROTOCOLS"),
                                     .format = 32,
                                     .data.l = {(long)atom("WM_DELETE_WINDOW")}}});
}

static void present(hal_window *window, int width, int height)
{
    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = 0xFF336699;
    p->window_present(window, pixels, width, height);
    free(pixels);
}

static void on_input(const hal_event *e)
{
    t.inputs++;
    if (t.inputs == 1) {
        /* Three bytes, though the reader asks for more. */
        CHECK(e->bytes.len == 3 && memcmp(e->bytes.data, "abc", 3) == 0);
        t.window = p->window_open(node, (hud_str){title, sizeof title - 1}, 300, 200, true, false);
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
    CHECK(e->scale >= 0.5f && e->scale <= 4 && !e->maximized);
    if (t.resizes == 1) {
        /* Before any paint, at the size asked for. */
        CHECK(t.paints == 0);
        CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
        return;
    }
    /* The merged sizes were never reported. */
    CHECK(t.resizes == 2 && e->width == 400 && e->height == 240);
    /* The pointer, once resized, pressed with Ctrl held, then other keys
       and Escape. */
    send((XEvent){.xmotion = {.type = MotionNotify, .x = 10, .y = 20, .same_screen = 1}});
    /* The wheel: a step down, one up with Shift held, which moves along x,
       and one to the right. */
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 10, .y = 20, .button = 5, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 10, .y = 20, .state = ShiftMask, .button = 4, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 10, .y = 20, .button = 7, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 10, .y = 20, .state = ControlMask, .button = Button1,
                              .same_screen = 1}});
    send_button(ButtonRelease, 30, 40);
    /* A key that is not reported, Tab, Tab with Shift, Return, Enter on the
       keypad and Space, then focus lost to a grab, which changes nothing,
       lost and back, and Escape. */
    unsigned escape = x.XKeysymToKeycode(x.display, XK_Escape);
    send_key(escape + 1, 0);
    send_key(x.XKeysymToKeycode(x.display, XK_Tab), 0);
    send_key(x.XKeysymToKeycode(x.display, XK_Tab), ShiftMask);
    send_key(x.XKeysymToKeycode(x.display, XK_Return), 0);
    send_key(x.XKeysymToKeycode(x.display, XK_KP_Enter), 0);
    send_key(x.XKeysymToKeycode(x.display, XK_space), 0);
    static const unsigned long more[] = {XK_Left, XK_Right, XK_Up, XK_Down, XK_Home, XK_End};
    for (size_t i = 0; i < sizeof more / sizeof *more; i++)
        send_key(x.XKeysymToKeycode(x.display, more[i]), 0);
    /* A middle release without a press is nothing, nor is one outside the
       window after a press, and one over it after a press is a middle
       press. */
    send((XEvent){.xbutton = {.type = ButtonRelease, .x = 40, .y = 50, .button = Button2, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 40, .y = 50, .button = Button2, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonRelease, .x = -5, .y = 50, .button = Button2, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonPress, .x = 40, .y = 50, .button = Button2, .same_screen = 1}});
    send((XEvent){.xbutton = {.type = ButtonRelease, .x = 42, .y = 52, .button = Button2, .same_screen = 1}});
    send_focus(FocusOut, NotifyGrab);
    send_focus(FocusOut, NotifyNormal);
    send_focus(FocusIn, NotifyNormal);
    send_key(escape, 0);
    send_close(t.id);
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
    present(t.window, t.width, t.height);
    CHECK(shows(t.id, 5, 5, 0x336699));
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
        if (same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale)) {
            CHECK(!e->copy);
            t.moved = true;
        }
        break;
    case HAL_POINTER_LEAVE:
        break; /* the real pointer */
    case HAL_SCROLL:
        CHECK(same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale) && !t.pressed);
        t.wheels++;
        if (t.wheels == 1)
            CHECK(e->dx == 0 && e->dy == HUD_WHEEL_STEP);
        else if (t.wheels == 2)
            CHECK(e->dx == -HUD_WHEEL_STEP && e->dy == 0);
        else
            CHECK(t.wheels == 3 && e->dx == HUD_WHEEL_STEP && e->dy == 0);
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
        CHECK(t.keys == 11 && same(e->x, 42.5f / t.scale) && same(e->y, 52.5f / t.scale));
        t.middles++;
        break;
    case HAL_ACTIVE:
        /* The system's own may come too, as the window opens. */
        if (t.keys == 11 && t.middles == 1 && !e->active)
            t.inactive = true;
        else if (t.inactive && e->active)
            t.reactivated = true;
        break;
    case HAL_ESCAPE:
        CHECK(t.keys == 11 && t.middles == 1 && t.reactivated && !t.escaped);
        t.escaped = true;
        break;
    case HAL_POINTER_DOWN:
        if (!t.pressed) {
            CHECK(t.moved && same(e->x, 10.5f / t.scale) && same(e->y, 20.5f / t.scale) && e->copy);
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
        CHECK(t.pressed && same(e->x, 30.5f / t.scale) && same(e->y, 40.5f / t.scale) && !e->copy);
        t.released = true;
        break;
    case HAL_CLOSE_REQUESTED:
        CHECK(t.escaped);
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
    default:
        CHECK(false);
    }
}

/* Asked only for windows without a title bar. */
static hal_part never_hit(void *context, hud_handle window, float hx, float hy)
{
    (void)context, (void)window, (void)hx, (void)hy;
    CHECK(false);
    return HAL_PART_CONTENT;
}

static void test_window(void)
{
    FILE *in = pipe_input(&t.write);
    put(t.write, "abc");
    CHECK(p->run(in, handler, never_hit, &t));
    CHECK(t.ended && t.close_requested && t.paints >= 1 && t.resizes == 2 && t.wheels == 3);

    /* The window outlives run: closing it is up to the caller. */
    CHECK(find(x.root) == t.id);
    p->window_close(t.window);
    for (int tries = 0; tries < 100 && find(x.root); tries++)
        nap();
    CHECK(!find(x.root));
    fclose(in);
}

/* A window without a title bar. The test watches what it asks the window
   manager for on the root window. Most steps end with a close request as a
   marker: the window handles events in order, so by then it has handled the
   step's events. The others wait for the window manager. */
static struct {
    int write;
    hal_window *window;
    Window id;
    int width, height, first_width, first_height, band; /* in pixels */
    float scale;
    bool maximized;
    int step, hits, downs, ups, leaves;
    double down_at; /* the time of the last press */
} n;

enum { CANCEL = 11 }; /* _NET_WM_MOVERESIZE_CANCEL */

static int pixel(float logical)
{
    return (int)(logical * n.scale);
}

/* The window moves where y < 30, except from x 250, where it maximizes. */
static hal_part hit(void *context, hud_handle window, float hx, float hy)
{
    CHECK(context == &n && hud_handle_equal(window, node));
    n.hits++;
    return hy >= 30 ? HAL_PART_CONTENT : hx >= 250 ? HAL_PART_MAXIMIZE : HAL_PART_DRAG;
}

/* The screen is taken to be 100 pixels off the window, either way. */
static void click(unsigned button, int type, int px, int py, Time time)
{
    send_to(n.id, (XEvent){.xbutton = {.type = type,
                                       .x = px,
                                       .y = py,
                                       .x_root = px + 100,
                                       .y_root = py + 100,
                                       .time = time,
                                       .button = button,
                                       .same_screen = 1}});
}

/* The pointer moves to px, py, with the button held. */
static void move_to(int px, int py)
{
    send_to(n.id, (XEvent){.xmotion = {.type = MotionNotify,
                                       .x = px,
                                       .y = py,
                                       .x_root = px + 100,
                                       .y_root = py + 100,
                                       .state = 1 << 8, /* Button1Mask */
                                       .same_screen = 1}});
}

/* Whether a client message about the window arrives on the root window within
   tries naps. */
static bool message(XClientMessageEvent *m, int tries)
{
    for (; tries > 0; tries--, nap()) {
        x.XSync(x.display, 0);
        while (x.XPending(x.display)) {
            XEvent e;
            x.XNextEvent(x.display, &e);
            if (e.type != ClientMessage || e.xclient.window != n.id ||
                (e.xclient.message_type == atom("_NET_WM_MOVERESIZE") && e.xclient.data.l[2] == CANCEL))
                continue; /* not the window's, or the test's own */
            *m = e.xclient;
            return true;
        }
    }
    return false;
}

/* Checks the next client message about the window on the root window. */
static void expect(const char *type, long l0, long l1, long l2, long l3, long l4)
{
    XClientMessageEvent m;
    CHECK(message(&m, 100));
    const long *l = m.data.l;
    CHECK(m.message_type == atom(type) && m.format == 32);
    CHECK(l[0] == l0 && l[1] == l1 && l[2] == l2 && l[3] == l3 && l[4] == l4);
}

/* The window sent everything before the marker, so it has arrived. */
static void expect_nothing(void)
{
    XClientMessageEvent m;
    CHECK(!message(&m, 5));
}

/* No button is really down, so the window manager may still be waiting to
   move or resize: this ends it. */
static void expect_move(int px, int py, long direction)
{
    expect("_NET_WM_MOVERESIZE", px + 100, py + 100, direction, Button1, 1);
    XEvent e = {.xclient = {.type = ClientMessage,
                            .window = n.id,
                            .message_type = atom("_NET_WM_MOVERESIZE"),
                            .format = 32,
                            .data.l = {0, 0, CANCEL, 0, 1}}};
    CHECK(x.XSendEvent(x.display, x.root, 0, SubstructureRedirectMask | SubstructureNotifyMask, &e));
}

static void expect_toggle(void)
{
    expect("_NET_WM_STATE", 2, (long)atom("_NET_WM_STATE_MAXIMIZED_HORZ"),
           (long)atom("_NET_WM_STATE_MAXIMIZED_VERT"), 1, 0);
}

/* Sets _NET_WM_STATE as the window manager would. */
static void set_state(int count)
{
    long states[] = {(long)atom("_NET_WM_STATE_MAXIMIZED_HORZ"), (long)atom("_NET_WM_STATE_MAXIMIZED_VERT")};
    x.XChangeProperty(x.display, n.id, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace,
                      (const unsigned char *)states, count);
    x.XSync(x.display, 0);
}

/* The window's ancestor below the root: the window manager's frame, if any. */
static Window top_level(Window id)
{
    for (;;) {
        Window root, parent, *children = NULL;
        unsigned count;
        CHECK(x.XQueryTree(x.display, id, &root, &parent, &children, &count));
        if (children)
            x.XFree(children);
        if (parent == root)
            return id;
        id = parent;
    }
}

static void check_undecorated(void)
{
    unsigned long len;
    long *hints = (long *)property(n.id, "_MOTIF_WM_HINTS", atom("_MOTIF_WM_HINTS"), &len);
    CHECK(hints && len == 5 && hints[0] == 2 && hints[2] == 0); /* decorations, and none */
    x.XFree(hints);

    Window root;
    int gx, gy;
    unsigned width, height, border, depth;
    CHECK(x.XGetGeometry(x.display, top_level(n.id), &root, &gx, &gy, &width, &height, &border, &depth));
    CHECK((int)width == n.width && (int)height == n.height);
}

static void next_step(void)
{
    int w = n.width, h = n.height, b = n.band;
    int dx = pixel(100), dy = pixel(15); /* where the window moves */
    switch (n.step++) {
    case 0:
        /* The edges resize, and come before hit. */
        send_to(n.id, (XEvent){.xmotion = {.type = MotionNotify, .x = 0, .y = h / 2, .same_screen = 1}});
        click(Button1, ButtonPress, 0, h / 2, 0);
        click(Button1, ButtonPress, w - 1, h - b - 1, 0);
        click(Button1, ButtonPress, w / 2, 0, 0);
        break;
    case 1:
        expect_move(0, h / 2, 7);
        expect_move(w - 1, h - b - 1, 4);
        expect_move(w / 2, 0, 1);
        CHECK(n.hits == 0 && n.downs == 0 && n.leaves >= 3);
        /* Where the window moves, a click and a small motion send nothing. */
        click(Button1, ButtonPress, dx, dy, 1000);
        move_to(dx + pixel(3), dy + pixel(3));
        click(Button1, ButtonRelease, dx + pixel(3), dy + pixel(3), 1050);
        /* Too slow for a double click. A larger motion moves the window from
           where the press was, once. */
        click(Button1, ButtonPress, dx, dy, 1600);
        move_to(dx + pixel(10), dy);
        move_to(dx + pixel(20), dy);
        click(Button1, ButtonRelease, dx + pixel(20), dy, 1700);
        /* A click after a move is no first click, and the next is too far. */
        click(Button1, ButtonPress, dx, dy, 1750);
        click(Button1, ButtonRelease, dx, dy, 1800);
        click(Button1, ButtonPress, dx + pixel(10), dy, 1900);
        click(Button1, ButtonRelease, dx + pixel(10), dy, 1950);
        break;
    case 2:
        expect_move(dx, dy, 8);
        expect_nothing();
        CHECK(n.hits == 4 && n.downs == 0 && n.ups == 0);
        /* Two quick clicks. */
        click(Button1, ButtonPress, dx + pixel(12), dy + pixel(2), 2000);
        click(Button1, ButtonRelease, dx + pixel(12), dy + pixel(2), 2050);
        break;
    case 3:
        /* The double click maximizes, through the window manager. */
        expect_toggle();
        expect_nothing();
        CHECK(n.hits == 5 && n.downs == 0 && n.ups == 0);
        return;
    case 4:
        /* Maximized, the edges are content, and so is the maximize button. */
        click(Button1, ButtonPress, 0, h / 2, 2000);
        click(Button1, ButtonRelease, 0, h / 2, 2050);
        click(Button1, ButtonPress, pixel(260), dy, 2100);
        click(Button1, ButtonRelease, pixel(260), dy, 2150);
        break;
    case 5:
        CHECK(n.hits == 7 && n.downs == 2 && n.ups == 2);
        CHECK(n.down_at <= now() && now() - n.down_at < 5); /* the steady clock, in seconds */
        /* The content's cursor; X has no way to read it back. */
        p->window_cursor(n.window, HAL_CURSOR_RESIZE_X);
        p->window_cursor(n.window, HAL_CURSOR_RESIZE_Y);
        p->window_cursor(n.window, HAL_CURSOR_MOVE);
        p->window_cursor(n.window, HAL_CURSOR_COPY);
        p->window_cursor(n.window, HAL_CURSOR_NOT_ALLOWED);
        p->window_cursor(n.window, HAL_CURSOR_ARROW);
        p->window_control(n.window, HAL_TOGGLE_MAXIMIZE);
        expect_toggle();
        return;
    case 6:
        /* Restored. Then only the state changes, and it takes both. */
        set_state(2);
        return;
    case 7:
        set_state(1);
        return;
    case 8:
        /* The secondary button asks for the window menu where the window moves. */
        click(Button3, ButtonPress, dx, dy, 3000);
        click(Button3, ButtonPress, dx, pixel(100), 3100);
        break;
    case 9:
        expect("_GTK_SHOW_WINDOW_MENU", 0, dx + 100, dy + 100, 0, 0);
        CHECK(n.hits == 9 && n.downs == 2);
        p->window_control(n.window, HAL_MINIMIZE);
        break;
    case 10:
        expect("WM_CHANGE_STATE", 3, 0, 0, 0, 0); /* iconic */
        close(n.write);
        return;
    }
    send_close(n.id);
    x.XSync(x.display, 0);
}

/* Whether the window has reached the state the step waits for. */
static bool reached(void)
{
    bool first_size = n.width == n.first_width && n.height == n.first_height;
    switch (n.step) {
    case 4:
        return n.maximized;
    case 6:
        return !n.maximized && first_size;
    case 7:
        return n.maximized && first_size;
    case 8:
        return !n.maximized && first_size;
    }
    return false;
}

static void no_title_bar_handler(void *context, const hal_event *e)
{
    CHECK(context == &n);
    switch (e->type) {
    case HAL_INPUT:
        n.window = p->window_open(node, (hud_str){title, sizeof title - 1}, 300, 200, false, false);
        CHECK(n.window);
        break;
    case HAL_RESIZED:
        n.width = e->width;
        n.height = e->height;
        n.maximized = e->maximized;
        if (!n.first_width) {
            /* The content is the whole window, at the size asked for. */
            n.scale = e->scale;
            n.band = (int)(6 * e->scale + 0.5f);
            n.first_width = e->width;
            n.first_height = e->height;
            CHECK(e->width == (int)(300 * e->scale + 0.5f) && e->height == (int)(200 * e->scale + 0.5f));
            CHECK(!e->maximized);
        } else if (reached()) {
            next_step();
        }
        break;
    case HAL_PAINT:
        if (!n.id) {
            n.id = find(x.root);
            CHECK(n.id);
            check_properties(n.id);
            check_undecorated();
        }
        present(n.window, n.width, n.height);
        CHECK(shows(n.id, 0, 0, 0x336699));
        if (n.step == 0)
            next_step();
        break;
    case HAL_POINTER_DOWN:
        n.downs++;
        n.down_at = e->time;
        break;
    case HAL_POINTER_UP:
        n.ups++;
        break;
    case HAL_POINTER_LEAVE:
        n.leaves++;
        break;
    case HAL_CLOSE_REQUESTED:
        CHECK(n.step == 1 || n.step == 2 || n.step == 3 || n.step == 5 || n.step == 9 || n.step == 10);
        next_step();
        break;
    case HAL_INPUT_ENDED:
        CHECK(n.step == 11);
        p->stop();
        break;
    default:
        break;
    }
}

static void test_no_title_bar(void)
{
    x.XSelectInput(x.display, x.root, SubstructureNotifyMask);
    FILE *in = pipe_input(&n.write);
    put(n.write, "x");
    CHECK(p->run(in, no_title_bar_handler, hit, &n));
    p->window_close(n.window);
    for (int tries = 0; tries < 100 && find(x.root); tries++)
        nap();
    CHECK(!find(x.root));
    fclose(in);
    x.XSelectInput(x.display, x.root, 0);
}

static void stop_on_input(void *context, const hal_event *e)
{
    hal_window **window = context;
    /* Events already on their way may still arrive after stop. */
    if (*window)
        return;
    CHECK(e->type == HAL_INPUT);
    *window = p->window_open(node, HUD_STR("hud test_linux"), 300, 200, true, false);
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

/* Wakes: a later one replaces an earlier one, 0 is a frame at 60 a second,
   and one comes for each that is asked for. */
static struct {
    hal_window *window;
    int step;
    double asked_at;
} wake;

static void wake_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_INPUT && !wake.window)
        wake.window = p->window_open(node, HUD_STR("hud test_linux"), 300, 200, true, false);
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
        CHECK(since >= 0.015 && since < 0.2);
        p->window_wake(wake.window, wake.step < 9 ? 0 : 0.3);
    } else {
        CHECK(since >= 0.299 && since < 1);
        p->stop();
    }
    wake.step++;
    wake.asked_at = time;
    CHECK(!p->reduce_motion());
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

/* The system's theme, from the desktop portal over D-Bus: without a bus,
   with a private bus of the test's own without a portal, and with a fake
   portal there, which reads dark and then changes to light. The user's own
   bus is never used. */

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;
typedef struct {
    void *opaque[16];
} DBusMessageIter;

/* The fake portal's functions, loaded from libdbus. */
#define DBUS_FUNCTIONS(X)                                                                                 \
    X(DBusConnection *, dbus_connection_open_private, (const char *, void *))                             \
    X(unsigned, dbus_bus_register, (DBusConnection *, void *))                                            \
    X(int, dbus_bus_request_name, (DBusConnection *, const char *, unsigned, void *))                     \
    X(unsigned, dbus_connection_read_write, (DBusConnection *, int))                                      \
    X(DBusMessage *, dbus_connection_pop_message, (DBusConnection *))                                     \
    X(unsigned, dbus_connection_send, (DBusConnection *, DBusMessage *, uint32_t *))                      \
    X(void, dbus_connection_flush, (DBusConnection *))                                                    \
    X(unsigned, dbus_message_is_method_call, (DBusMessage *, const char *, const char *))                 \
    X(DBusMessage *, dbus_message_new_method_return, (DBusMessage *))                                     \
    X(DBusMessage *, dbus_message_new_signal, (const char *, const char *, const char *))                 \
    X(void, dbus_message_unref, (DBusMessage *))                                                          \
    X(void, dbus_message_iter_init_append, (DBusMessage *, DBusMessageIter *))                            \
    X(unsigned, dbus_message_iter_append_basic, (DBusMessageIter *, int, const void *))                   \
    X(unsigned, dbus_message_iter_open_container, (DBusMessageIter *, int, const char *, DBusMessageIter *)) \
    X(unsigned, dbus_message_iter_close_container, (DBusMessageIter *, DBusMessageIter *))

#define DBUS_LOAD(result, name, params) &&(bus.name = (result(*) params)dlsym(library, #name))

static struct {
    DBUS_FUNCTIONS(DECLARE)
} bus;

#define SETTINGS "org.freedesktop.portal.Settings"

/* Appends the setting's value, a variant of a uint32, inside another
   variant if twice, as the portal's Read gives it. */
static void append_value(DBusMessage *m, uint32_t value, bool twice)
{
    DBusMessageIter it, outer, inner;
    bus.dbus_message_iter_init_append(m, &it);
    bus.dbus_message_iter_open_container(&it, 'v', twice ? "v" : "u", &outer);
    if (twice) {
        bus.dbus_message_iter_open_container(&outer, 'v', "u", &inner);
        bus.dbus_message_iter_append_basic(&inner, 'u', &value);
        bus.dbus_message_iter_close_container(&outer, &inner);
    } else {
        bus.dbus_message_iter_append_basic(&outer, 'u', &value);
    }
    bus.dbus_message_iter_close_container(&it, &outer);
}

static void send_setting(DBusConnection *c, const char *key, uint32_t value)
{
    DBusMessage *m = bus.dbus_message_new_signal("/org/freedesktop/portal/desktop", SETTINGS, "SettingChanged");
    const char *space = "org.freedesktop.appearance";
    DBusMessageIter it;
    bus.dbus_message_iter_init_append(m, &it);
    bus.dbus_message_iter_append_basic(&it, 's', &space);
    bus.dbus_message_iter_append_basic(&it, 's', &key);
    append_value(m, value, false);
    bus.dbus_connection_send(c, m, NULL);
    bus.dbus_message_unref(m);
}

/* The fake portal, in a child process: says when it has its name on the
   bus, answers Read with dark, and once told to go on, changes another
   setting and then color-scheme to light. It ends when go closes. */
static void fake_portal(const char *address, int ready, int go)
{
    DBusConnection *c = bus.dbus_connection_open_private(address, NULL);
    if (!c || !bus.dbus_bus_register(c, NULL) ||
        bus.dbus_bus_request_name(c, "org.freedesktop.portal.Desktop", 0, NULL) != 1)
        _exit(1);
    if (write(ready, "r", 1) != 1)
        _exit(1);
    for (bool answered = false; !answered;) {
        bus.dbus_connection_read_write(c, 100);
        DBusMessage *m;
        while ((m = bus.dbus_connection_pop_message(c))) {
            if (bus.dbus_message_is_method_call(m, SETTINGS, "Read")) {
                DBusMessage *reply = bus.dbus_message_new_method_return(m);
                append_value(reply, 1, true);
                bus.dbus_connection_send(c, reply, NULL);
                bus.dbus_message_unref(reply);
                bus.dbus_connection_flush(c);
                answered = true;
            }
            bus.dbus_message_unref(m);
        }
    }
    char byte;
    if (read(go, &byte, 1) == 1) {
        send_setting(c, "accent-color", 1);
        send_setting(c, "color-scheme", 0);
        bus.dbus_connection_flush(c);
    }
    while (read(go, &byte, 1) > 0)
        ;
    _exit(0);
}

typedef struct {
    hal_window *window;
    Window id;
    int paints, changes;
    int go; /* tells the fake portal to go on, or -1 */
} theme_test;

static theme_test th;

static void theme_handler(void *context, const hal_event *e)
{
    (void)context;
    if (e->type == HAL_THEME_CHANGED) {
        CHECK(hud_handle_equal(e->window, HUD_NO_HANDLE) && th.go >= 0);
        th.changes++;
        CHECK(!p->dark());
        p->stop();
        return;
    }
    if (e->type == HAL_INPUT && !th.window) {
        th.window = p->window_open(node, HUD_STR("hud test_linux theme"), 300, 200, true, false);
        /* The portal's answer is there from the first event on. */
        if (th.go >= 0) {
            CHECK(p->dark());
            put(th.go, "g");
        }
    }
    /* Without a portal: light, and nothing changes in a while. Meanwhile the
       title bar is made dark and light, each seen at the next paint, once
       the change has been sent. */
    if (e->type != HAL_PAINT || th.go >= 0)
        return;
    CHECK(!p->dark());
    if (th.paints == 0) {
        th.id = find_named(x.root, "hud test_linux theme");
        CHECK(th.id);
    } else {
        const char *want = th.paints == 1 ? "dark" : "light";
        unsigned long len;
        unsigned char *variant = property(th.id, "_GTK_THEME_VARIANT", atom("UTF8_STRING"), &len);
        CHECK(variant && len == strlen(want) && memcmp(variant, want, len) == 0);
        x.XFree(variant);
    }
    if (th.paints < 2) {
        p->window_dark(th.window, th.paints == 0, false);
        p->window_wake(th.window, 0.15);
    } else {
        p->stop();
    }
    th.paints++;
}

static void run_theme(int go)
{
    int write_end;
    FILE *in = pipe_input(&write_end);
    put(write_end, "x");
    th = (theme_test){.go = go};
    CHECK(p->run(in, theme_handler, NULL, NULL));
    CHECK(th.changes == (go < 0 ? 0 : 1) && !p->dark());
    p->window_close(th.window);
    close(write_end);
    fclose(in);
}

/* Starts a bus of the test's own, setting its address. It is configured
   as the usual session bus, but starts no services, so no real portal
   comes to answer. Returns its process, or -1 if it cannot. */
static pid_t start_bus(char *address, size_t size)
{
    static const char config[] =
        "<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen>"
        "<auth>EXTERNAL</auth><policy context='default'><allow send_destination='*' eavesdrop='true'/>"
        "<allow eavesdrop='true'/><allow own='*'/></policy></busconfig>";
    char path[] = "/tmp/hud-test-bus-XXXXXX";
    int file = mkstemp(path);
    CHECK(file >= 0 && write(file, config, sizeof config - 1) == (ssize_t)(sizeof config - 1));
    close(file);
    int fds[2];
    CHECK(pipe(fds) == 0);
    pid_t pid = fork();
    if (pid == 0) {
        char arg[32], config_arg[64];
        snprintf(arg, sizeof arg, "--print-address=%d", fds[1]);
        snprintf(config_arg, sizeof config_arg, "--config-file=%s", path);
        close(fds[0]);
        /* It ends with the test, and keeps quiet. */
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0);
        dup2(null, 1);
        dup2(null, 2);
        execlp("dbus-daemon", "dbus-daemon", config_arg, "--nofork", arg, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    size_t len = 0;
    ssize_t got;
    while (len < size - 1 && !memchr(address, '\n', len) && (got = read(fds[0], address + len, size - 1 - len)) > 0)
        len += (size_t)got;
    close(fds[0]);
    unlink(path); /* read by now, or never */
    address[len] = 0;
    char *end = strchr(address, '\n');
    if (pid < 0 || !end) {
        if (pid > 0) {
            kill(pid, SIGTERM);
            waitpid(pid, NULL, 0);
        }
        return -1;
    }
    *end = 0;
    return pid;
}

static void test_theme(void)
{
    /* No bus. */
    CHECK(!getenv("DBUS_SESSION_BUS_ADDRESS"));
    run_theme(-1);

    void *library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
    char address[1024];
    pid_t bus_pid = -1;
    if (!(library DBUS_FUNCTIONS(DBUS_LOAD)) || (bus_pid = start_bus(address, sizeof address)) < 0) {
        fputs("test_linux: no libdbus or dbus-daemon, so the portal is not tested\n", stderr);
        return;
    }
    CHECK(setenv("DBUS_SESSION_BUS_ADDRESS", address, 1) == 0);

    /* A bus without a portal. */
    run_theme(-1);

    /* The fake portal. */
    int ready[2], go[2];
    CHECK(pipe(ready) == 0 && pipe(go) == 0);
    pid_t portal = fork();
    if (portal == 0) {
        close(ready[0]);
        close(go[1]);
        fake_portal(address, ready[1], go[0]);
    }
    close(ready[1]);
    close(go[0]);
    char byte;
    CHECK(portal > 0 && read(ready[0], &byte, 1) == 1);
    run_theme(go[1]);
    close(go[1]);
    close(ready[0]);
    waitpid(portal, NULL, 0);

    unsetenv("DBUS_SESSION_BUS_ADDRESS");
    kill(bus_pid, SIGTERM);
    waitpid(bus_pid, NULL, 0);
}

/* Files dragged in from another program. The test's connection is the
   source, speaking XDND to the window as a file manager would, so no real
   drag takes place. It runs a step at each paint, which it keeps asking
   for, as the window answers between paints. */

/* How the source answers a request for the names. */
enum { NAMES, NO_FILES, IN_PARTS, REFUSED, SILENT };

static struct {
    int write;
    hal_window *window;
    Window id, source;
    float scale;
    hal_cursor answer; /* what the handler asks for while files move */
    int step, answers;
    int moves, leaves, drops, requests;
    int statuses, finishes; /* messages the source got, and the last of each */
    long status[5], finished[5];
    float x, y;
    char paths[1024]; /* the last drop's, each followed by | */
    double dropped_at;
    bool ended;
} d;

/* Sends an XDND message from the source to the window. */
static void xdnd(const char *type, long l1, long l2, long l3, long l4)
{
    send_to(d.id, (XEvent){.xclient = {.type = ClientMessage,
                                       .message_type = atom(type),
                                       .format = 32,
                                       .data.l = {(long)d.source, l1, l2, l3, l4}}});
}

/* Enters with up to three types, or with more in XdndTypeList. */
static void enter(Atom type)
{
    xdnd("XdndEnter", (long)5 << 24, (long)type, 0, 0);
}

static void position(int px, int py)
{
    int rx, ry;
    Window child;
    CHECK(x.XTranslateCoordinates(x.display, d.id, x.root, px, py, &rx, &ry, &child));
    xdnd("XdndPosition", 0, (long)rx << 16 | ry, 0, (long)atom("XdndActionMove"));
}

static void drop_now(void)
{
    xdnd("XdndDrop", 0, 0, 0, 0);
}

/* Answers a request for the names as the mode says. */
static void answer(const XSelectionRequestEvent *r)
{
    static char names[512];
    char host[256] = "";
    CHECK(gethostname(host, sizeof host - 1) == 0);
    snprintf(names, sizeof names,
             "file:///tmp/a%%20b.txt\r\n# a comment\r\nfile://localhost/tmp/caf%%C3%%A9\r\nfile:///tmp/100%%25\r\n"
             "https://example.com/x\r\nfile://elsewhere.invalid/tmp/x\r\nfile:///tmp/bad%%FF\r\nfile:///tmp/bad%%2\r\n"
             "file:///tmp/nul%%00\r\n\r\nfile:///tmp/folder/\r\nfile://%s/tmp/here\nfile:/tmp/short",
             host);
    static const char no_files[] = "https://example.com/x\r\nfile://elsewhere.invalid/tmp/x\r\n";
    d.requests++;
    CHECK(r->requestor == d.id && r->selection == atom("XdndSelection") && r->target == atom("text/uri-list"));
    Atom property = r->property;
    if (d.answers == SILENT)
        return;
    if (d.answers == NAMES || d.answers == NO_FILES) {
        const char *text = d.answers == NAMES ? names : no_files;
        x.XChangeProperty(x.display, r->requestor, property, r->target, 8, PropModeReplace, (const unsigned char *)text,
                          (int)strlen(text));
    } else if (d.answers == IN_PARTS) {
        long size = 100000;
        x.XChangeProperty(x.display, r->requestor, property, atom("INCR"), 32, PropModeReplace,
                          (const unsigned char *)&size, 1);
    } else {
        property = 0;
    }
    send_to(r->requestor, (XEvent){.xselection = {.type = SelectionNotify,
                                                  .selection = r->selection,
                                                  .target = r->target,
                                                  .property = property,
                                                  .time = r->time}});
}

/* Takes what came to the source. */
static void receive(void)
{
    x.XSync(x.display, 0);
    while (x.XPending(x.display)) {
        XEvent e;
        x.XNextEvent(x.display, &e);
        if (e.type == SelectionRequest) {
            answer(&e.xselectionrequest);
        } else if (e.type == ClientMessage && e.xclient.window == d.source) {
            CHECK(e.xclient.data.l[0] == (long)d.id && e.xclient.format == 32);
            if (e.xclient.message_type == atom("XdndStatus")) {
                d.statuses++;
                memcpy(d.status, e.xclient.data.l, sizeof d.status);
            } else if (e.xclient.message_type == atom("XdndFinished")) {
                d.finishes++;
                memcpy(d.finished, e.xclient.data.l, sizeof d.finished);
            }
        }
    }
    x.XSync(x.display, 0);
}

static bool at(float logical_x, float logical_y, int px, int py)
{
    return same(logical_x, ((float)px + 0.5f) / d.scale) && same(logical_y, ((float)py + 0.5f) / d.scale);
}

/* A drop of files, with the source answering as the mode says. */
static void drop_files(int mode, hal_cursor cursor)
{
    d.answers = mode;
    d.answer = cursor;
    enter(atom("text/uri-list"));
    position(50, 60);
    drop_now();
}

/* Runs the next step once what the last one waits for has come. */
static void files_step(void)
{
    long copy = (long)atom("XdndActionCopy");
    receive();
    switch (d.step) {
    case 0: {
        /* The window says it speaks XDND 5. */
        unsigned long len;
        long *version = (long *)property(d.id, "XdndAware", XA_ATOM, &len);
        CHECK(version && len == 1 && version[0] == 5);
        x.XFree(version);
        /* Text without files is refused, and the handler hears nothing. */
        enter(atom("UTF8_STRING"));
        position(10, 20);
        break;
    }
    case 1:
        if (d.statuses < 1)
            return;
        CHECK(d.status[1] == 0 && d.status[4] == 0 && d.moves == 0);
        xdnd("XdndLeave", 0, 0, 0, 0);
        /* Files among more than three types. The handler's cursor is the
           answer. */
        {
            Atom types[] = {atom("UTF8_STRING"), atom("STRING"), atom("TEXT"), atom("text/uri-list")};
            x.XChangeProperty(x.display, d.source, atom("XdndTypeList"), XA_ATOM, 32, PropModeReplace,
                              (const unsigned char *)types, 4);
        }
        xdnd("XdndEnter", (long)5 << 24 | 1, (long)atom("UTF8_STRING"), (long)atom("STRING"), (long)atom("TEXT"));
        d.answer = HAL_CURSOR_NOT_ALLOWED;
        position(10, 20);
        break;
    case 2:
        if (d.statuses < 2)
            return;
        CHECK(d.status[1] == 0 && d.status[4] == 0 && d.moves == 1 && d.leaves == 0 && at(d.x, d.y, 10, 20));
        d.answer = HAL_CURSOR_COPY;
        position(30, 40);
        break;
    case 3:
        if (d.statuses < 3)
            return;
        /* Always a copy, though the source asked for a move. */
        CHECK(d.status[1] == 1 && d.status[4] == copy && d.moves == 2 && at(d.x, d.y, 30, 40));
        xdnd("XdndLeave", 0, 0, 0, 0);
        /* Dropped: the names are asked for, and those of this machine's
           files given, decoded. */
        x.XSetSelectionOwner(x.display, atom("XdndSelection"), d.source, 0);
        drop_files(NAMES, HAL_CURSOR_COPY);
        break;
    case 4:
        if (d.finishes < 1)
            return;
        CHECK(d.leaves == 1 && d.drops == 1 && d.requests == 1 && at(d.x, d.y, 50, 60));
        CHECK(d.finished[1] == 1 && d.finished[2] == copy);
        CHECK(strcmp(d.paths, "/tmp/a b.txt|/tmp/caf\xC3\xA9|/tmp/100%|/tmp/folder/|/tmp/here|/tmp/short|") == 0);
        /* Where the handler said no, the names are not asked for. */
        drop_files(NAMES, HAL_CURSOR_NOT_ALLOWED);
        break;
    case 5:
        if (d.finishes < 2)
            return;
        CHECK(d.finished[1] == 0 && d.finished[2] == 0 && d.leaves == 2 && d.drops == 1 && d.requests == 1);
        /* No files of this machine, a list in parts, and a refusal end as
           leaving does. */
        drop_files(NO_FILES, HAL_CURSOR_COPY);
        break;
    case 6:
    case 7:
    case 8:
        if (d.finishes < d.step - 3)
            return;
        CHECK(d.finished[1] == 0 && d.finished[2] == 0 && d.leaves == d.step - 3 && d.drops == 1);
        CHECK(d.requests == d.step - 4);
        if (d.step < 8) {
            drop_files(d.step == 6 ? IN_PARTS : REFUSED, HAL_CURSOR_COPY);
            break;
        }
        /* A source that never gives the names is not waited for long. */
        drop_files(SILENT, HAL_CURSOR_COPY);
        d.dropped_at = now();
        break;
    case 9:
        if (d.finishes < 6)
            return;
        CHECK(d.finished[1] == 0 && d.leaves == 6 && d.drops == 1 && d.requests == 5);
        CHECK(now() - d.dropped_at >= 1.9 && now() - d.dropped_at < 4);
        /* The window closing while the names are waited for. */
        drop_files(SILENT, HAL_CURSOR_COPY);
        break;
    case 10:
        if (d.requests < 6)
            return;
        p->window_close(d.window);
        d.window = NULL;
        receive();
        CHECK(d.finishes == 7 && d.finished[1] == 0 && d.leaves == 6);
        close(d.write); /* the end of the input */
        break;
    }
    d.step++;
}

static void files_handler(void *context, const hal_event *e)
{
    CHECK(context == &d);
    switch (e->type) {
    case HAL_INPUT:
        d.window = p->window_open(node, (hud_str){title, sizeof title - 1}, 300, 200, true, false);
        CHECK(d.window);
        break;
    case HAL_RESIZED:
        d.scale = e->scale;
        break;
    case HAL_PAINT:
        if (!d.window)
            break;
        if (!d.id) {
            d.id = find(x.root);
            CHECK(d.id);
        }
        files_step();
        if (d.window)
            p->window_wake(d.window, 0.02);
        break;
    case HAL_DRAG_MOVE:
        d.moves++;
        d.x = e->x;
        d.y = e->y;
        p->window_cursor(d.window, d.answer);
        break;
    case HAL_DRAG_LEAVE:
        d.leaves++;
        p->window_cursor(d.window, HAL_CURSOR_ARROW);
        break;
    case HAL_DRAG_DROP: {
        d.drops++;
        d.x = e->x;
        d.y = e->y;
        size_t len = 0;
        for (size_t i = 0; i < e->path_count; i++) {
            CHECK(len + e->paths[i].len + 1 < sizeof d.paths);
            memcpy(d.paths + len, e->paths[i].data, e->paths[i].len);
            len += e->paths[i].len;
            d.paths[len++] = '|';
        }
        d.paths[len] = 0;
        p->window_cursor(d.window, HAL_CURSOR_ARROW);
        break;
    }
    case HAL_INPUT_ENDED:
        d.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_files(void)
{
    d.source = x.XCreateSimpleWindow(x.display, x.root, 0, 0, 1, 1, 0, 0, 0);
    CHECK(d.source);
    FILE *in = pipe_input(&d.write);
    put(d.write, "x");
    CHECK(p->run(in, files_handler, NULL, &d));
    CHECK(d.ended && d.step == 11);
    x.XSetSelectionOwner(x.display, atom("XdndSelection"), 0, 0);
    x.XDestroyWindow(x.display, d.source);
    x.XSync(x.display, 0);
    fclose(in);
}

/* A transparent window: undecorated, of 32 bits where the display has such
   a visual, keeping its pixels' alpha, without edges to resize it by, and
   moved without a resize. */
static const char clear_title[] = "hud test_linux clear";

static struct {
    int write;
    hal_window *window;
    Window id;
    int width, height, resizes, paints, downs;
    float scale;
    bool argb, moved, ended;
} c;

static Window find_clear(Window parent)
{
    return find_named(parent, clear_title);
}

/* Whether the window soon holds the whole pixel at x, y, alpha too where it
   has 32 bits. */
static bool holds(int px, int py, uint32_t pixel)
{
    uint32_t mask = c.argb ? 0xFFFFFFFF : 0xFFFFFF;
    for (int tries = 0; tries < 100; tries++, nap()) {
        XImage *image = x.XGetImage(x.display, c.id, px, py, 1, 1, ~0UL, ZPixmap);
        CHECK(image);
        uint32_t held = (uint32_t)image->f.get_pixel(image, 0, 0) & mask;
        image->f.destroy_image(image);
        if (held == (pixel & mask))
            return true;
    }
    return false;
}

/* The left half red at half, and the right half clear. */
static void present_halves(void)
{
    size_t count = (size_t)c.width * (size_t)c.height;
    uint32_t *pixels = hud_realloc(NULL, count, sizeof *pixels);
    for (size_t i = 0; i < count; i++)
        pixels[i] = (int)(i % (size_t)c.width) < c.width / 2 ? 0x80800000 : 0;
    p->window_present(c.window, pixels, c.width, c.height);
    free(pixels);
}

static hal_part clear_hit(void *context, hud_handle window, float hx, float hy)
{
    (void)context, (void)window, (void)hx, (void)hy;
    return HAL_PART_CONTENT;
}

static void clear_handler(void *context, const hal_event *e)
{
    CHECK(context == &c);
    switch (e->type) {
    case HAL_INPUT:
        c.window = p->window_open(node, (hud_str){clear_title, sizeof clear_title - 1}, 300, 200, false, true);
        CHECK(c.window);
        break;
    case HAL_RESIZED:
        /* Only the first: moving does not resize it. */
        CHECK(++c.resizes == 1 && !e->maximized);
        c.width = e->width;
        c.height = e->height;
        c.scale = e->scale;
        break;
    case HAL_PAINT:
        present_halves();
        if (++c.paints > 1)
            break;
        c.id = find_clear(x.root);
        CHECK(c.id);
        Window root;
        int gx, gy;
        unsigned width, height, border, depth;
        CHECK(x.XGetGeometry(x.display, c.id, &root, &gx, &gy, &width, &height, &border, &depth));
        CHECK((int)width == c.width && (int)height == c.height && border == 0 && (!c.argb || depth == 32));
        unsigned long len;
        long *hints = (long *)property(c.id, "_MOTIF_WM_HINTS", atom("_MOTIF_WM_HINTS"), &len);
        CHECK(hints && len == 5 && hints[0] == 2 && hints[2] == 0); /* decorations, and none */
        x.XFree(hints);
        CHECK(holds(5, 5, 0x80800000) && holds(c.width - 5, 5, 0));
        /* The corner is content, not an edge, so the press is the content's. */
        send_to(c.id, (XEvent){.xbutton = {.type = ButtonPress, .x = 1, .y = 1, .button = Button1, .same_screen = 1}});
        send_to(c.id, (XEvent){.xbutton = {.type = ButtonRelease, .x = 1, .y = 1, .button = Button1, .same_screen = 1}});
        x.XMoveWindow(x.display, c.id, 40, 30);
        x.XSync(x.display, 0);
        break;
    case HAL_POINTER_DOWN:
        CHECK(same(e->x, 1.5f / c.scale) && same(e->y, 1.5f / c.scale));
        c.downs++;
        break;
    case HAL_POINTER_UP:
        /* By now the move has been handled too. */
        CHECK(c.downs == 1);
        for (int tries = 0; tries < 100 && !c.moved; tries++, nap()) {
            Window child;
            int sx, sy;
            CHECK(x.XTranslateCoordinates(x.display, c.id, x.root, 0, 0, &sx, &sy, &child));
            c.moved = sx == 40 && sy == 30;
        }
        CHECK(c.moved && holds(5, 5, 0x80800000));
        close(c.write); /* the end of the input */
        break;
    case HAL_INPUT_ENDED:
        c.ended = true;
        p->stop();
        break;
    default:
        break;
    }
}

static void test_transparent(void)
{
    XVisualInfo info;
    c.argb = x.XMatchVisualInfo(x.display, x.XDefaultScreen(x.display), 32, TrueColor, &info);
    if (!c.argb)
        fputs("test_linux: no visual of 32 bits, so the transparent window is opaque\n", stderr);
    FILE *in = pipe_input(&c.write);
    put(c.write, "x");
    CHECK(p->run(in, clear_handler, clear_hit, &c));
    CHECK(c.ended && c.moved && c.resizes == 1);
    p->window_close(c.window);
    for (int tries = 0; tries < 100 && find_clear(x.root); tries++)
        nap();
    CHECK(!find_clear(x.root));
    fclose(in);
}

/* Drags handed to X. The test's connection is another program, with a
   target at T and one at P that names Q as its proxy, beside a second
   window of hud's, B, and the source A. Its steps run at the windows'
   paints, which they keep asking for. */
static const char drag_a[] = "hud test_linux drag a", drag_b[] = "hud test_linux drag b";
static const hud_handle node_b = {8, 1};
enum { B_X = 300, B_Y = 50, T_X = 100, T_Y = 400, P_X = 350, P_Y = 400, TIME = 1000 };

typedef struct {
    Window id;
    int enters, positions, leaves, drops;
    long enter[5], position[5], drop[5];
} target;

static struct {
    int write;
    hal_window *a, *b;
    Window a_id, b_id, q, picture;
    target t, p;
    float scale;
    int step, moves, leaves, drops, ends;
    float x, y;
    bool copy, converted, ended;
    double released_at;
} g;

/* The shown window below the root at the point, topmost first, or 0. */
static Window top_at(int rx, int ry)
{
    Window root, up, *children = NULL, found = 0;
    unsigned count = 0;
    CHECK(x.XQueryTree(x.display, x.root, &root, &up, &children, &count));
    for (unsigned i = count; i-- > 0 && !found;) {
        XWindowAttributes a;
        if (x.XGetWindowAttributes(x.display, children[i], &a) && a.map_state == IsViewable && rx >= a.x &&
            ry >= a.y && rx < a.x + a.width && ry < a.y + a.height)
            found = children[i];
    }
    if (children)
        x.XFree(children);
    return found;
}

/* The window below the root at the place and size, or 0: the picture. */
static Window placed(int px, int py, int width, int height)
{
    Window root, up, *children = NULL, found = 0;
    unsigned count = 0;
    CHECK(x.XQueryTree(x.display, x.root, &root, &up, &children, &count));
    for (unsigned i = 0; i < count && !found; i++) {
        XWindowAttributes a;
        if (x.XGetWindowAttributes(x.display, children[i], &a) && a.map_state == IsViewable && a.x == px &&
            a.y == py && a.width == width && a.height == height && a.override_redirect)
            found = children[i];
    }
    if (children)
        x.XFree(children);
    return found;
}

static Window made(int px, int py, bool shown)
{
    Window w = x.XCreateSimpleWindow(x.display, x.root, px, py, 200, 200, 0, 0, 0);
    CHECK(w);
    XSetWindowAttributes attributes = {.override_redirect = 1};
    x.XChangeWindowAttributes(x.display, w, CWOverrideRedirect, &attributes);
    if (shown)
        x.XMapRaised(x.display, w);
    return w;
}

static void set_long(Window w, const char *name, Atom type, long value)
{
    x.XChangeProperty(x.display, w, atom(name), type, 32, PropModeReplace, (const unsigned char *)&value, 1);
}

/* The pointer, with the button down, at the point of the screen. */
static void pointer_to(int rx, int ry, unsigned state)
{
    send_to(g.a_id, (XEvent){.xmotion = {.type = MotionNotify,
                                         .x_root = rx,
                                         .y_root = ry,
                                         .state = state,
                                         .time = TIME,
                                         .same_screen = 1}});
}

static void release_at(int rx, int ry)
{
    send_to(g.a_id, (XEvent){.xbutton = {.type = ButtonRelease,
                                         .x_root = rx,
                                         .y_root = ry,
                                         .button = Button1,
                                         .time = TIME,
                                         .same_screen = 1}});
}

/* Answers the last position, from the target to the source. */
static void status(const target *to, bool yes)
{
    send_to(g.a_id, (XEvent){.xclient = {.type = ClientMessage,
                                         .message_type = atom("XdndStatus"),
                                         .format = 32,
                                         .data.l = {(long)to->id, yes, 0, 0,
                                                    yes ? (long)atom("XdndActionCopy") : 0}}});
}

/* Takes what came to the targets. */
static void collect(void)
{
    x.XSync(x.display, 0);
    while (x.XPending(x.display)) {
        XEvent e;
        x.XNextEvent(x.display, &e);
        if (e.type == SelectionNotify && e.xselection.window == g.t.id)
            g.converted = true;
        target *to = e.xclient.window == g.t.id ? &g.t : e.xclient.window == g.p.id ? &g.p : NULL;
        if (e.type != ClientMessage || !to)
            continue;
        CHECK(e.xclient.format == 32 && e.xclient.data.l[0] == (long)g.a_id);
        Atom type = e.xclient.message_type;
        if (type == atom("XdndEnter")) {
            to->enters++;
            memcpy(to->enter, e.xclient.data.l, sizeof to->enter);
        } else if (type == atom("XdndPosition")) {
            to->positions++;
            memcpy(to->position, e.xclient.data.l, sizeof to->position);
        } else if (type == atom("XdndLeave")) {
            to->leaves++;
        } else if (type == atom("XdndDrop")) {
            to->drops++;
            memcpy(to->drop, e.xclient.data.l, sizeof to->drop);
        }
    }
}

/* Three files, spaces, other letters and a percent sign among them. */
static void start(bool files, bool picture)
{
    static const hud_str paths[] = {{"/tmp/a b", 8}, {"/tmp/caf\xC3\xA9", 10}, {"/tmp/100%", 9}};
    uint32_t pixels[20 * 10];
    for (int i = 0; i < 20 * 10; i++)
        pixels[i] = 0x80800000;
    p->drag_start(g.a, paths, files ? 3 : 0, pixels, picture ? 20 : 0, picture ? 10 : 0, 5, 5);
}

static void drag_step(void)
{
    collect();
    long copy = (long)atom("XdndActionCopy");
    switch (g.step) {
    case 0:
        /* B beside A, and the targets below them. */
        x.XMoveWindow(x.display, top_level(g.b_id), 250, 0);
        g.t.id = made(0, 300, true);
        set_long(g.t.id, "XdndAware", XA_ATOM, 5);
        g.p.id = made(250, 300, true);
        g.q = made(0, 0, false);
        set_long(g.p.id, "XdndProxy", XA_WINDOW, (long)g.q);
        set_long(g.q, "XdndProxy", XA_WINDOW, (long)g.q);
        set_long(g.q, "XdndAware", XA_ATOM, 5);
        x.XSync(x.display, 0);
        break;
    case 1:
        /* Only on a display where nothing else is at the points, so that
           nothing is dropped on another program's window. */
        if (top_at(T_X, T_Y) != g.t.id || top_at(P_X, P_Y) != g.p.id || top_at(B_X, B_Y) != top_level(g.b_id)) {
            fputs("test_linux: other windows on the display, so the drag is skipped\n", stderr);
            close(g.write);
            g.step = 100;
            return;
        }
        /* Not started until the pointer moves. */
        start(true, true);
        collect();
        CHECK(g.t.enters == 0 && g.ends == 0);
        pointer_to(T_X, T_Y, 0);
        break;
    case 2:
        if (g.t.positions < 1)
            return;
        CHECK(g.t.enters == 1 && g.t.enter[1] >> 24 == 5 && g.t.enter[2] == (long)atom("text/uri-list"));
        CHECK(g.t.position[2] == ((long)T_X << 16 | T_Y) && g.t.position[3] == TIME && g.t.position[4] == copy);
        CHECK(x.XGetSelectionOwner(x.display, atom("XdndSelection")) == g.a_id);
        /* The picture at the pointer, which is over it, never a target. */
        g.picture = placed(T_X - 5, T_Y - 5, 20, 10);
        CHECK(g.picture);
        x.XConvertSelection(x.display, atom("XdndSelection"), atom("text/uri-list"), atom("HUD_TEST"), g.t.id, TIME);
        break;
    case 3: {
        if (!g.converted)
            return;
        static const char names[] = "file:///tmp/a%20b\r\nfile:///tmp/caf%C3%A9\r\nfile:///tmp/100%25\r\n";
        unsigned long len;
        unsigned char *got = property(g.t.id, "HUD_TEST", atom("text/uri-list"), &len);
        CHECK(got && len == sizeof names - 1 && memcmp(got, names, len) == 0);
        x.XFree(got);
        /* Refused, and then the next position is sent. */
        status(&g.t, false);
        pointer_to(T_X + 10, T_Y + 10, 0);
        break;
    }
    case 4:
        if (g.t.positions < 2)
            return;
        /* Refused, and then taken without a new position. */
        status(&g.t, false);
        status(&g.t, true);
        release_at(T_X + 10, T_Y + 10);
        break;
    case 5:
        /* Dropped, and over once the target says it is done. */
        if (g.t.drops < 1)
            return;
        CHECK(g.t.drop[2] == TIME && g.t.leaves == 0 && g.ends == 0);
        send_to(g.a_id, (XEvent){.xclient = {.type = ClientMessage,
                                             .message_type = atom("XdndFinished"),
                                             .format = 32,
                                             .data.l = {(long)g.t.id, 1, copy}}});
        break;
    case 6:
        if (g.ends < 1)
            return;
        CHECK(g.t.leaves == 0 && g.t.drops == 1 && !placed(T_X + 5, T_Y + 5, 20, 10));
        /* Over B, its own window, with Ctrl a copy, told directly. */
        start(true, false);
        pointer_to(B_X, B_Y, ControlMask);
        break;
    case 7:
        if (g.moves < 1)
            return;
        CHECK(same(g.x, (50 + 0.5f) / g.scale) && same(g.y, (50 + 0.5f) / g.scale) && g.copy);
        CHECK(g.t.enters == 1);
        pointer_to(T_X, T_Y, 0);
        break;
    case 8:
        if (g.t.positions < 3 || g.leaves < 1)
            return;
        /* A target that does not answer refuses. */
        CHECK(g.t.enters == 2);
        release_at(T_X, T_Y);
        g.released_at = now();
        break;
    case 9:
        if (g.ends < 2)
            return;
        /* From the position before it. */
        CHECK(now() - g.released_at >= 1.8 && now() - g.released_at < 4);
        CHECK(g.t.leaves == 1 && g.t.drops == 1 && g.drops == 0);
        start(true, false);
        pointer_to(T_X, T_Y, 0);
        break;
    case 10:
        if (g.t.positions < 4)
            return;
        /* Taken, and then refused without a new position. */
        CHECK(g.t.enters == 3);
        status(&g.t, true);
        status(&g.t, false);
        release_at(T_X, T_Y);
        break;
    case 11:
        if (g.ends < 3)
            return;
        CHECK(g.t.leaves == 2 && g.t.drops == 1 && g.drops == 0);
        /* Through the proxy, until Escape. */
        start(true, false);
        pointer_to(P_X, P_Y, 0);
        break;
    case 12:
        if (g.p.positions < 1)
            return;
        CHECK(g.p.enters == 1);
        send_to(g.a_id, (XEvent){.xkey = {.type = KeyPress,
                                          .keycode = x.XKeysymToKeycode(x.display, XK_Escape),
                                          .same_screen = 1}});
        break;
    case 13:
        if (g.ends < 4)
            return;
        CHECK(g.p.leaves == 1 && g.p.drops == 0);
        /* Without files another program hears nothing. */
        start(false, true);
        pointer_to(T_X, T_Y, 0);
        break;
    case 14:
        CHECK(g.t.enters == 3 && g.ends == 4);
        pointer_to(B_X, B_Y, 0);
        release_at(B_X, B_Y);
        break;
    case 15:
        if (g.ends < 5)
            return;
        CHECK(g.drops == 1 && !g.copy && g.moves == 2 && g.leaves == 1 && g.t.enters == 3);
        /* The source closing in the middle ends it. */
        start(true, false);
        pointer_to(T_X, T_Y, 0);
        break;
    case 16:
        if (g.t.positions < 5)
            return;
        CHECK(g.t.enters == 4);
        p->window_close(g.a);
        g.a = NULL;
        break;
    case 17:
        if (g.ends < 6)
            return;
        CHECK(g.t.leaves == 3 && g.t.drops == 1);
        CHECK(x.XGetSelectionOwner(x.display, atom("XdndSelection")) == 0);
        p->window_close(g.b);
        g.b = NULL;
        close(g.write);
        break;
    }
    g.step++;
}

static void drag_handler(void *context, const hal_event *e)
{
    CHECK(context == &g);
    switch (e->type) {
    case HAL_INPUT:
        g.a = p->window_open(node, (hud_str){drag_a, sizeof drag_a - 1}, 100, 100, true, false);
        g.b = p->window_open(node_b, (hud_str){drag_b, sizeof drag_b - 1}, 100, 100, true, false);
        CHECK(g.a && g.b);
        break;
    case HAL_RESIZED:
        g.scale = e->scale;
        break;
    case HAL_PAINT:
        if (!g.a_id || !g.b_id) {
            g.a_id = find_named(x.root, drag_a);
            g.b_id = find_named(x.root, drag_b);
            if (!g.a_id || !g.b_id)
                break;
        }
        drag_step();
        if (g.a)
            p->window_wake(g.a, 0.02);
        if (g.b)
            p->window_wake(g.b, 0.02);
        break;
    case HAL_DRAG_MOVE:
    case HAL_DRAG_LEAVE:
    case HAL_DRAG_DROP:
        CHECK(hud_handle_equal(e->window, node_b) && e->own && e->path_count == 0);
        g.moves += e->type == HAL_DRAG_MOVE;
        g.leaves += e->type == HAL_DRAG_LEAVE;
        g.drops += e->type == HAL_DRAG_DROP;
        g.x = e->x;
        g.y = e->y;
        g.copy = e->copy;
        break;
    case HAL_DRAG_ENDED:
        CHECK(hud_handle_equal(e->window, node));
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
    FILE *in = pipe_input(&g.write);
    put(g.write, "x");
    CHECK(p->run(in, drag_handler, NULL, &g));
    CHECK(g.ended && (g.step == 18 || g.step == 100));
    if (g.a)
        p->window_close(g.a);
    if (g.b)
        p->window_close(g.b);
    x.XDestroyWindow(x.display, g.t.id);
    x.XDestroyWindow(x.display, g.p.id);
    x.XDestroyWindow(x.display, g.q);
    x.XSync(x.display, 0);
    fclose(in);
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
    /* The user's own bus is never used. */
    unsetenv("DBUS_SESSION_BUS_ADDRESS");
    test_no_display();

    void *library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (!(library FUNCTIONS(LOAD)) || !(x.display = x.XOpenDisplay(NULL))) {
        fputs("test_linux: no display, so skipped\n", stderr);
        return SKIPPED;
    }
    x.root = x.XDefaultRootWindow(x.display);
    test_window();
    test_no_title_bar();
    test_stop_while_reading();
    test_read_fails();
    test_wake();
    test_theme();
    test_files();
    test_transparent();
    test_drag();
    return 0;
}
