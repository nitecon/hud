#define _POSIX_C_SOURCE 200809L

#include "linux.h"
#include "portal.h"
#include "xlib.h"

#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* The Xlib functions used, loaded from libX11 by name. */
#define FUNCTIONS(X)                                                                                      \
    X(Display *, XOpenDisplay, (const char *))                                                            \
    X(int, XCloseDisplay, (Display *))                                                                    \
    X(int, XDefaultScreen, (Display *))                                                                   \
    X(Visual *, XDefaultVisual, (Display *, int))                                                         \
    X(int, XDefaultDepth, (Display *, int))                                                               \
    X(Window, XRootWindow, (Display *, int))                                                              \
    X(GC, XDefaultGC, (Display *, int))                                                                   \
    X(char *, XResourceManagerString, (Display *))                                                        \
    X(int, XConnectionNumber, (Display *))                                                                \
    X(Status, XInternAtoms, (Display *, char **, int, Bool, Atom *))                                      \
    X(XErrorHandler, XSetErrorHandler, (XErrorHandler))                                                   \
    X(XIOErrorHandler, XSetIOErrorHandler, (XIOErrorHandler))                                             \
    X(Window, XCreateWindow,                                                                              \
      (Display *, Window, int, int, unsigned, unsigned, unsigned, int, unsigned, Visual *, unsigned long, \
       XSetWindowAttributes *))                                                                           \
    X(int, XChangeProperty, (Display *, Window, Atom, Atom, int, int, const unsigned char *, int))        \
    X(int, XMapWindow, (Display *, Window))                                                               \
    X(int, XDestroyWindow, (Display *, Window))                                                           \
    X(int, XPending, (Display *))                                                                         \
    X(int, XNextEvent, (Display *, XEvent *))                                                             \
    X(int, XFlush, (Display *))                                                                           \
    X(Status, XInitImage, (XImage *))                                                                     \
    X(int, XPutImage, (Display *, Drawable, GC, XImage *, int, int, int, int, unsigned, unsigned))        \
    X(int, XGetWindowProperty,                                                                            \
      (Display *, Window, Atom, long, long, Bool, Atom, Atom *, int *, unsigned long *, unsigned long *,  \
       unsigned char **))                                                                                 \
    X(int, XFree, (void *))                                                                               \
    X(Status, XSendEvent, (Display *, Window, Bool, long, XEvent *))                                      \
    X(int, XUngrabPointer, (Display *, Time))                                                             \
    X(Status, XIconifyWindow, (Display *, Window, int))                                                   \
    X(Cursor, XCreateFontCursor, (Display *, unsigned))                                                   \
    X(int, XDefineCursor, (Display *, Window, Cursor))                                                    \
    X(unsigned char, XKeysymToKeycode, (Display *, XID))                                                  \
    X(int, XConvertSelection, (Display *, Atom, Atom, Atom, Window, Time))                                \
    X(Bool, XTranslateCoordinates, (Display *, Window, Window, int, int, int *, int *, Window *))         \
    X(int, XDeleteProperty, (Display *, Window, Atom))                                                    \
    X(Status, XMatchVisualInfo, (Display *, int, int, int, XVisualInfo *))                                \
    X(Colormap, XCreateColormap, (Display *, Window, Visual *, int))                                      \
    X(int, XFreeColormap, (Display *, Colormap))                                                          \
    X(GC, XCreateGC, (Display *, Drawable, unsigned long, void *))                                        \
    X(int, XFreeGC, (Display *, GC))                                                                      \
    X(int, XChangeActivePointerGrab, (Display *, unsigned, Cursor, Time))                                \
    X(Status, XQueryTree, (Display *, Window, Window *, Window *, Window **, unsigned *))                  \
    X(Status, XGetWindowAttributes, (Display *, Window, XWindowAttributes *))                             \
    X(int, XSetSelectionOwner, (Display *, Atom, Window, Time))                                           \
    X(int, XMoveWindow, (Display *, Window, int, int))

#define DECLARE(result, name, params) result(*name) params;
#define LOAD(result, name, params) &&(x.name = (result(*) params)dlsym(library, #name))

/* Every atom used. */
#define ATOMS(X)                                                   \
    X(WM_PROTOCOLS, "WM_PROTOCOLS")                                \
    X(WM_DELETE_WINDOW, "WM_DELETE_WINDOW")                        \
    X(UTF8_STRING, "UTF8_STRING")                                  \
    X(NET_WM_NAME, "_NET_WM_NAME")                                 \
    X(NET_WM_PID, "_NET_WM_PID")                                   \
    X(NET_WM_MOVERESIZE, "_NET_WM_MOVERESIZE")                     \
    X(NET_WM_STATE, "_NET_WM_STATE")                               \
    X(NET_WM_STATE_MAXIMIZED_HORZ, "_NET_WM_STATE_MAXIMIZED_HORZ") \
    X(NET_WM_STATE_MAXIMIZED_VERT, "_NET_WM_STATE_MAXIMIZED_VERT") \
    X(MOTIF_WM_HINTS, "_MOTIF_WM_HINTS")                           \
    X(GTK_SHOW_WINDOW_MENU, "_GTK_SHOW_WINDOW_MENU")               \
    X(GTK_THEME_VARIANT, "_GTK_THEME_VARIANT")                     \
    X(XDND_AWARE, "XdndAware")                                     \
    X(XDND_ENTER, "XdndEnter")                                     \
    X(XDND_POSITION, "XdndPosition")                               \
    X(XDND_STATUS, "XdndStatus")                                   \
    X(XDND_LEAVE, "XdndLeave")                                     \
    X(XDND_DROP, "XdndDrop")                                       \
    X(XDND_FINISHED, "XdndFinished")                               \
    X(XDND_SELECTION, "XdndSelection")                             \
    X(XDND_TYPE_LIST, "XdndTypeList")                              \
    X(XDND_ACTION_COPY, "XdndActionCopy")                          \
    X(XDND_PROXY, "XdndProxy")                                     \
    X(URI_LIST, "text/uri-list")                                   \
    X(TARGETS, "TARGETS")                                          \
    X(INCR, "INCR")

#define ATOM_ENUM(name, text) name,
#define ATOM_NAME(name, text) text,
enum { ATOMS(ATOM_ENUM) ATOM_COUNT };

/* _NET_WM_MOVERESIZE directions: 0 to 7 resize at the edges, clockwise from
   the top left corner, and MOVE moves. NOWHERE is the content. */
enum { NOWHERE = -1, MOVE = 8 };

/* The version of XDND spoken, and how long, in seconds, a source has to
   give the files' names after a drop, and a target to answer a position or
   a drop. */
enum { XDND_VERSION = 5 };
#define DROP_WAIT 2.0

struct hal_window {
    hal_window *next;
    Window id;
    hud_handle node;
    bool title_bar;
    bool transparent;
    /* A transparent window has a visual of 32 bits, where the display has
       one, with a colormap and GC of its own. Otherwise these are the
       display's, and colormap is 0. */
    int depth;
    GC gc;
    Colormap colormap;
    int width, height;                   /* the size now, in pixels */
    int reported_width, reported_height; /* the size last reported */
    bool maximized, reported_maximized;
    bool mapped;
    bool paint;   /* a paint was asked for */
    double wake_at;    /* when a paint is due, or 0 */
    double painted_at; /* when the last paint was delivered */
    bool pressed; /* the primary button went down here and has not come up */
    bool middle;  /* the middle button went down here and has not come up */
    int edge;     /* the resize direction at the pointer, or NOWHERE */
    hal_cursor content; /* the cursor asked for over the content */
    Cursor shown;
    /* A press where the window moves: still held, or released as the
       possible first click of a double click. When, and where on the screen. */
    enum { NO_CLICK, HELD, CLICKED } click;
    Time click_at;
    int click_x, click_y;
    /* An XDND drag over the window: its source, or 0, whether it offers
       files, where it is in pixels, and after a drop, until when its names
       are waited for, or 0. */
    Window source;
    bool files;
    int files_x, files_y;
    double drop_until;
};

/* The connection to the display. The first run that succeeds opens it, and it
   stays open, as windows outlive run. */
static struct {
    bool loaded;
    FUNCTIONS(DECLARE)
    Display *display;
    int screen;
    Window root;
    GC gc;
    int depth;
    float scale;
    Atom atoms[ATOM_COUNT];
    Cursor cursors[8]; /* by resize direction */
    Cursor content[6]; /* by hal_cursor; None for the arrow, also for a move or a copy, which X has no cursor for */
    Cursor accept;     /* a drag can be dropped on another program there */
    unsigned escape;   /* the key code of Escape */
    unsigned keys[10]; /* those of Tab, Return, Enter on the keypad, Space, the arrows, Home and End */
    hal_window *windows;
} x;

/* What run is doing. */
static struct {
    hal_handler handler;
    hal_hit hit;
    void *context;
    int in; /* the input's file descriptor, or -1 once it has ended */
    bool stopping;
    char buffer[4096];
} platform;

static bool load(void)
{
    if (!x.loaded) {
        void *library = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
        x.loaded = library FUNCTIONS(LOAD);
    }
    return x.loaded;
}

static int on_error(Display *display, XErrorEvent *error)
{
    (void)display;
    fprintf(stderr, "hud: X error %d from request %d\n", error->error_code, error->request_code);
    return 0;
}

/* Xlib cannot go on once the connection is gone, and exits if this returns. */
static int on_io_error(Display *display)
{
    (void)display;
    fputs("hud: lost the connection to the X display\n", stderr);
    exit(1);
}

/* Xft.dpi from the desktop's X resources, over 96. It is 1 if not set, or if
   outside the scales that a snapshot can be drawn at. */
static float scale_from(const char *resources)
{
    static const char key[] = "Xft.dpi:";
    for (const char *line = resources; line; line = strchr(line, '\n')) {
        if (*line == '\n')
            line++;
        if (strncmp(line, key, sizeof key - 1) == 0) {
            double dpi = strtod(line + sizeof key - 1, NULL);
            return dpi >= 48 && dpi <= 384 ? (float)(dpi / 96) : 1;
        }
    }
    return 1;
}

static bool open_display(void)
{
    static char *names[ATOM_COUNT] = {ATOMS(ATOM_NAME)};
    /* From cursorfont.h, by resize direction. */
    static const unsigned shapes[8] = {134, 138, 136, 96, 14, 16, 12, 70};
    if (!load()) {
        fputs("hud: cannot load libX11.so.6\n", stderr);
        return false;
    }
    Display *display = x.XOpenDisplay(NULL);
    if (!display) {
        fputs("hud: cannot open the X display\n", stderr);
        return false;
    }
    /* The pixels are 0xAARRGGBB, which such a display takes as they are. */
    int screen = x.XDefaultScreen(display);
    const Visual *visual = x.XDefaultVisual(display, screen);
    int depth = x.XDefaultDepth(display, screen);
    if (visual->visual_class != TrueColor || (depth != 24 && depth != 32) || visual->red_mask != 0xFF0000 ||
        visual->green_mask != 0xFF00 || visual->blue_mask != 0xFF) {
        fputs("hud: the X display does not use 24 or 32 bit TrueColor\n", stderr);
        x.XCloseDisplay(display);
        return false;
    }
    x.XSetErrorHandler(on_error);
    x.XSetIOErrorHandler(on_io_error);
    x.XInternAtoms(display, names, ATOM_COUNT, 0, x.atoms);
    for (int i = 0; i < 8; i++)
        x.cursors[i] = x.XCreateFontCursor(display, shapes[i]);
    x.content[HAL_CURSOR_RESIZE_X] = x.XCreateFontCursor(display, 108); /* sb_h_double_arrow */
    x.content[HAL_CURSOR_RESIZE_Y] = x.XCreateFontCursor(display, 116); /* sb_v_double_arrow */
    x.content[HAL_CURSOR_NOT_ALLOWED] = x.XCreateFontCursor(display, 24); /* circle, which themes show as not allowed */
    x.accept = x.XCreateFontCursor(display, 68);                           /* left_ptr */
    x.escape = x.XKeysymToKeycode(display, XK_Escape);
    static const unsigned long keysyms[10] = {XK_Tab,  XK_Return, XK_KP_Enter, XK_space, XK_Left,
                                              XK_Right, XK_Up,    XK_Down,     XK_Home,  XK_End};
    for (int i = 0; i < 10; i++)
        x.keys[i] = x.XKeysymToKeycode(display, keysyms[i]);
    x.display = display;
    x.screen = screen;
    x.root = x.XRootWindow(display, screen);
    x.gc = x.XDefaultGC(display, screen);
    x.depth = depth;
    x.scale = scale_from(x.XResourceManagerString(display));
    return true;
}

/* The steady clock of every event, in seconds. */
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void deliver(hal_event event)
{
    event.time = now();
    platform.handler(platform.context, &event);
}

/* state: the X event's keys and buttons. */
static void pointer(hal_window *w, hal_event_type type, int px, int py, unsigned state)
{
    /* The middle of the pixel. */
    deliver((hal_event){.type = type,
                        .window = w->node,
                        .x = ((float)px + 0.5f) / x.scale,
                        .y = ((float)py + 0.5f) / x.scale,
                        .copy = (state & ControlMask) != 0});
}

/* Delivers a wheel's step, which X gives as a press of button 4 for up, 5
   for down, 6 for left and 7 for right, as HUD_WHEEL_STEP. The vertical
   wheel moves along x while Shift is held. Other buttons do nothing. */
static void wheel(hal_window *w, const XButtonEvent *b)
{
    if (b->button < 4 || b->button > 7)
        return;
    float move = b->button % 2 ? HUD_WHEEL_STEP : -HUD_WHEEL_STEP;
    bool sideways = b->button >= 6 || (b->state & ShiftMask);
    deliver((hal_event){.type = HAL_SCROLL,
                        .window = w->node,
                        .x = ((float)b->x + 0.5f) / x.scale,
                        .y = ((float)b->y + 0.5f) / x.scale,
                        .dx = sideways ? move : 0,
                        .dy = sideways ? 0 : move});
}

/* Ends a press that X ended without the button coming up. */
static void lose(hal_window *w)
{
    w->click = NO_CLICK;
    if (!w->pressed)
        return;
    w->pressed = false;
    deliver((hal_event){.type = HAL_CAPTURE_LOST, .window = w->node});
}

/* Asks the window manager for something, as a client message to the root
   window. A window manager without it ignores it: hud does not check
   _NET_SUPPORTED, so without _NET_WM_MOVERESIZE such a window just does not
   move or resize. */
static void ask(hal_window *w, int atom, const long data[5])
{
    XEvent e = {.xclient = {.type = ClientMessage, .window = w->id, .message_type = x.atoms[atom], .format = 32}};
    memcpy(e.xclient.data.l, data, sizeof e.xclient.data.l);
    x.XSendEvent(x.display, x.root, 0, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    x.XFlush(x.display);
}

static void toggle_maximized(hal_window *w)
{
    /* Toggle, from a normal application. */
    ask(w, NET_WM_STATE,
        (long[5]){2, (long)x.atoms[NET_WM_STATE_MAXIMIZED_HORZ], (long)x.atoms[NET_WM_STATE_MAXIMIZED_VERT], 1});
}

/* Whether _NET_WM_STATE has both maximized states. */
static bool maximized(Window id)
{
    Atom type;
    int format;
    unsigned long count = 0, after;
    unsigned char *data = NULL;
    bool horizontal = false, vertical = false;
    if (x.XGetWindowProperty(x.display, id, x.atoms[NET_WM_STATE], 0, 64, 0, XA_ATOM, &type, &format, &count,
                             &after, &data) != Success)
        return false;
    for (unsigned long i = 0; data && format == 32 && i < count; i++) {
        Atom state = ((const Atom *)data)[i]; /* Xlib gives 32 bit items as longs */
        horizontal |= state == x.atoms[NET_WM_STATE_MAXIMIZED_HORZ];
        vertical |= state == x.atoms[NET_WM_STATE_MAXIMIZED_VERT];
    }
    if (data)
        x.XFree(data);
    return horizontal && vertical;
}

/* The resize direction at px, py, or NOWHERE. A window without a title bar
   has no frame, so the outer 6 units of its content resize it, and at the
   corners 12 along each edge. A transparent window has no edge to see. */
static int edge(const hal_window *w, int px, int py)
{
    int band = (int)(6 * x.scale + 0.5f), corner = 2 * band;
    if (w->title_bar || w->transparent || w->maximized ||
        (px >= band && py >= band && px < w->width - band && py < w->height - band))
        return NOWHERE;
    bool left = px < corner, right = px >= w->width - corner;
    if (py < corner)
        return left ? 0 : right ? 2 : 1;
    if (py >= w->height - corner)
        return right ? 4 : left ? 6 : 5;
    return right ? 3 : 7;
}

/* What a press at px, py does: a direction to move or resize the window in,
   or NOWHERE for the content. The edges come before hit. */
static int part(hal_window *w, int px, int py)
{
    int direction = edge(w, px, py);
    if (direction != NOWHERE || w->title_bar || !platform.hit)
        return direction;
    /* The middle of the pixel. */
    hal_part answer =
        platform.hit(platform.context, w->node, ((float)px + 0.5f) / x.scale, ((float)py + 0.5f) / x.scale);
    return answer == HAL_PART_DRAG ? MOVE : NOWHERE;
}

/* Gives a press to the window manager, which needs X's grab of the pointer.
   The pointer is then no longer the content's. */
static void hand_over(hal_window *w, int atom, const long data[5])
{
    x.XUngrabPointer(x.display, CurrentTime);
    ask(w, atom, data);
    deliver((hal_event){.type = HAL_POINTER_LEAVE, .window = w->node});
}

/* Whether the pointer at x_root, y_root is more than 4 units from the
   remembered press. */
static bool moved_away(const hal_window *w, int x_root, int y_root)
{
    int limit = (int)(4 * x.scale + 0.5f);
    return abs(x_root - w->click_x) > limit || abs(y_root - w->click_y) > limit;
}

/* A press where the window moves is remembered, and the window manager moves
   the window only once the pointer moves away, as GTK does, so that it does
   not take the second click of a double click. Edges resize at once. */
static void press(hal_window *w, const XButtonEvent *b)
{
    int direction = part(w, b->x, b->y);
    bool twice = direction == MOVE && w->click == CLICKED && b->time - w->click_at < 400 &&
                 !moved_away(w, b->x_root, b->y_root);
    w->click = NO_CLICK;
    if (direction == NOWHERE) {
        /* X grabs the pointer for this window until the button comes up. */
        w->pressed = true;
        pointer(w, HAL_POINTER_DOWN, b->x, b->y, b->state);
    } else if (twice) {
        toggle_maximized(w);
    } else if (direction == MOVE) {
        w->click = HELD;
        w->click_at = b->time;
        w->click_x = b->x_root;
        w->click_y = b->y_root;
    } else {
        hand_over(w, NET_WM_MOVERESIZE, (long[5]){b->x_root, b->y_root, direction, Button1, 1});
    }
}

/* Shows the cursor of the resize edge at the pointer, or else the content's. */
static void show_cursor(hal_window *w)
{
    Cursor cursor = w->edge != NOWHERE ? x.cursors[w->edge] : x.content[w->content];
    if (cursor != w->shown)
        x.XDefineCursor(x.display, w->id, cursor);
    w->shown = cursor;
}

/* Files from another program, over XDND (architecture 7.9) */

/* Sends an XDND message to a window about another, from the sender. */
static void xdnd_send(Window to, Window about, Window from, int atom, long l1, long l2, long l3, long l4)
{
    XEvent e = {.xclient = {.type = ClientMessage,
                            .window = about,
                            .message_type = x.atoms[atom],
                            .format = 32,
                            .data.l = {(long)from, l1, l2, l3, l4}}};
    x.XSendEvent(x.display, to, 0, 0, &e);
    x.XFlush(x.display);
}

/* Sends an XDND message about the window to the source. */
static void tell(hal_window *w, Window source, int atom, long l1, long l2, long l4)
{
    xdnd_send(source, source, w->id, atom, l1, l2, 0, l4);
}

/* Whether the cursor the window last asked for lets files be dropped. */
static bool allows_drop(const hal_window *w)
{
    return w->content == HAL_CURSOR_COPY || w->content == HAL_CURSOR_MOVE;
}

/* Whether XdndEnter says its source offers text/uri-list, among the three
   types it names or in the source's XdndTypeList. */
static bool offers_files(const XClientMessageEvent *m)
{
    Atom want = x.atoms[URI_LIST];
    if (!(m->data.l[1] & 1))
        return (Atom)m->data.l[2] == want || (Atom)m->data.l[3] == want || (Atom)m->data.l[4] == want;
    Atom type;
    int format;
    unsigned long count = 0, after;
    unsigned char *data = NULL;
    bool found = false;
    if (x.XGetWindowProperty(x.display, (Window)m->data.l[0], x.atoms[XDND_TYPE_LIST], 0, 1024, 0, XA_ATOM, &type,
                             &format, &count, &after, &data) != Success)
        return false;
    for (unsigned long i = 0; data && format == 32 && i < count; i++)
        found |= ((const Atom *)data)[i] == want; /* Xlib gives 32 bit items as longs */
    if (data)
        x.XFree(data);
    return found;
}

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* Whether the bytes are UTF-8, without NUL. */
static bool is_utf8(const unsigned char *s, size_t len)
{
    for (size_t i = 0; i < len;) {
        unsigned c = s[i++];
        if (c == 0)
            return false;
        if (c < 0x80)
            continue;
        size_t more = c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 0;
        if (!more || len - i < more)
            return false;
        uint32_t code = c & (0x3Fu >> more);
        for (size_t k = 0; k < more; k++) {
            if ((s[i] & 0xC0) != 0x80)
                return false;
            code = code << 6 | (s[i++] & 0x3Fu);
        }
        /* Not a longer form than needed, a surrogate, or beyond Unicode. */
        if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000) || (code >= 0xD800 && code <= 0xDFFF) ||
            code > 0x10FFFF)
            return false;
    }
    return true;
}

/* Whether a file URI's host is this machine. */
static bool this_host(const char *host, size_t len)
{
    char name[256] = "";
    if (len == 0 || (len == 9 && memcmp(host, "localhost", 9) == 0))
        return true;
    return gethostname(name, sizeof name - 1) == 0 && strlen(name) == len && memcmp(name, host, len) == 0;
}

/* The path of a file URI of this machine, decoded in place, or an empty
   string if it is another URI or the path is not UTF-8. */
static hud_str uri_path(char *uri, size_t len)
{
    static const hud_str none = {"", 0};
    if (len < 5 || memcmp(uri, "file:", 5) != 0)
        return none;
    char *at = uri + 5, *end = uri + len;
    if (end - at >= 2 && at[0] == '/' && at[1] == '/') {
        char *host = at + 2;
        at = memchr(host, '/', (size_t)(end - host));
        if (!at || !this_host(host, (size_t)(at - host)))
            return none;
    }
    if (at == end || *at != '/')
        return none;
    char *path = at, *out = at;
    for (; at < end; at++) {
        if (*at != '%') {
            *out++ = *at;
            continue;
        }
        if (end - at < 3 || hex(at[1]) < 0 || hex(at[2]) < 0)
            return none;
        *out++ = (char)(hex(at[1]) * 16 + hex(at[2]));
        at += 2;
    }
    hud_str decoded = {path, (size_t)(out - path)};
    return is_utf8((const unsigned char *)decoded.data, decoded.len) ? decoded : none;
}

/* The paths of the file URIs of a text/uri-list, decoded in place. Lines
   end with CR LF, or LF alone, and those starting with # are comments.
   Release the result with free(). */
static hud_str *uri_paths(char *text, size_t len, size_t *count)
{
    size_t lines = 1;
    for (size_t i = 0; i < len; i++)
        if (text[i] == '\n')
            lines++;
    hud_str *paths = hud_realloc(NULL, lines, sizeof *paths);
    *count = 0;
    for (char *line = text, *end = text + len; line < end;) {
        char *next = memchr(line, '\n', (size_t)(end - line));
        size_t n = (size_t)((next ? next : end) - line);
        if (n && line[n - 1] == '\r')
            n--;
        hud_str path = n && line[0] != '#' ? uri_path(line, n) : (hud_str){"", 0};
        if (path.len)
            paths[(*count)++] = path;
        if (!next)
            break;
        line = next + 1;
    }
    return paths;
}

/* Ends a drop: tells the source whether the files were taken, which they
   are if there are paths, and then delivers those, or a leave. The window
   may be closed after. */
static void finish_drop(hal_window *w, const hud_str *paths, size_t count)
{
    bool files = w->files;
    tell(w, w->source, XDND_FINISHED, count > 0, count > 0 ? (long)x.atoms[XDND_ACTION_COPY] : 0, 0);
    w->source = 0;
    w->files = false;
    w->drop_until = 0;
    if (files)
        deliver((hal_event){.type = count ? HAL_DRAG_DROP : HAL_DRAG_LEAVE,
                            .window = w->node,
                            .x = ((float)w->files_x + 0.5f) / x.scale,
                            .y = ((float)w->files_y + 0.5f) / x.scale,
                            .paths = paths,
                            .path_count = count});
}

/* Reads the names the source gave after a drop, as a text/uri-list in the
   property, and ends the drop. A list too large for one property, which the
   source would send in parts (INCR), is refused. */
static void receive_drop(hal_window *w, Atom property)
{
    Atom type = 0;
    int format = 0;
    unsigned long len = 0, after = 0;
    unsigned char *data = NULL;
    if (property)
        x.XGetWindowProperty(x.display, w->id, property, 0, 1L << 24, 0, AnyPropertyType, &type, &format, &len,
                             &after, &data);
    size_t count = 0;
    hud_str *paths = data && format == 8 && type != x.atoms[INCR] && after == 0
                         ? uri_paths((char *)data, len, &count)
                         : NULL;
    if (property && type != x.atoms[INCR])
        x.XDeleteProperty(x.display, w->id, property);
    finish_drop(w, paths, count);
    free(paths);
    if (data)
        x.XFree(data);
}

/* Follows an XDND message to the window. Each position is answered with
   whether the cursor the handler then asks for lets files be dropped there,
   as a copy, never a move, as a source told they moved may delete them. A
   drop asks the source for the names, which arrive later, and messages
   from it wait meanwhile. */
static void xdnd(hal_window *w, const XClientMessageEvent *m)
{
    Atom type = m->message_type;
    Window source = (Window)m->data.l[0];
    if (w->drop_until > 0)
        return;
    if (type == x.atoms[XDND_ENTER]) {
        w->source = source;
        w->files = offers_files(m);
        return;
    }
    if (source != w->source || !source)
        return;
    if (type == x.atoms[XDND_POSITION]) {
        unsigned long at = (unsigned long)m->data.l[2];
        Window child;
        if (!x.XTranslateCoordinates(x.display, x.root, w->id, (int)(at >> 16 & 0xFFFF), (int)(at & 0xFFFF),
                                     &w->files_x, &w->files_y, &child))
            w->files = false;
        if (w->files)
            pointer(w, HAL_DRAG_MOVE, w->files_x, w->files_y, 0);
        bool yes = w->files && allows_drop(w);
        tell(w, source, XDND_STATUS, yes, 0, yes ? (long)x.atoms[XDND_ACTION_COPY] : 0);
    } else if (type == x.atoms[XDND_LEAVE]) {
        bool files = w->files;
        w->source = 0;
        w->files = false;
        if (files)
            deliver((hal_event){.type = HAL_DRAG_LEAVE, .window = w->node});
    } else if (type == x.atoms[XDND_DROP]) {
        if (!w->files || !allows_drop(w)) {
            finish_drop(w, NULL, 0);
            return;
        }
        x.XConvertSelection(x.display, x.atoms[XDND_SELECTION], x.atoms[URI_LIST], x.atoms[XDND_SELECTION], w->id,
                            (Time)m->data.l[2]);
        x.XFlush(x.display);
        w->drop_until = now() + DROP_WAIT;
    }
}

static void put_pixels(Window id, GC gc, int depth, const uint32_t *pixels, int width, int height)
{
    /* The pixels as they are in memory, on the little-endian machines that hud
       runs on (architecture D6). Xlib converts them if the server wants
       another order, and splits what is too big for one request. */
    XImage image = {
        .width = width,
        .height = height,
        .format = ZPixmap,
        .data = (char *)pixels,
        .byte_order = LSBFirst,
        .bitmap_unit = 32,
        .bitmap_bit_order = LSBFirst,
        .bitmap_pad = 32,
        .depth = depth,
        .bytes_per_line = width * 4,
        .bits_per_pixel = 32,
        .red_mask = 0xFF0000,
        .green_mask = 0xFF00,
        .blue_mask = 0xFF,
    };
    x.XInitImage(&image);
    x.XPutImage(x.display, id, gc, &image, 0, 0, 0, 0, (unsigned)width, (unsigned)height);
}

/* A drag handed to the system (architecture 7.9), over XDND as its source.
   The button's own grab brings the pointer's events to the window it came
   from, which owns the selection and is the source that messages name. To
   a window of this process the drag is delivered directly. */
static struct drag {
    bool active;     /* from drag_start until HAL_DRAG_ENDED */
    hud_handle node; /* the window it came from */
    hal_window *from; /* that window, until it closes */
    Window source;
    char *names;     /* the files as a text/uri-list, or NULL */
    size_t names_len;
    /* The picture, an override-redirect window at the pointer, or 0. */
    Window picture;
    GC gc;
    Colormap colormap;
    int depth;
    uint32_t *pixels;
    int width, height, x, y;
    bool shown; /* once the pointer has moved */
    /* The pointer, last, on the screen. moved: it is to be followed. */
    int x_root, y_root;
    unsigned state;
    Time time;
    bool moved, released;
    hal_window *own; /* this process's window it is over, or NULL */
    /* Another program's window it is over, where its messages go, through
       XdndProxy, and the version they speak, or 0. */
    Window target, proxy;
    int version;
    bool accepted; /* the target's last status took it */
    bool waiting;  /* for the target to answer a position, or after a drop to finish, until `until` */
    bool dropped;
    double until;
    bool ending;   /* ends at the next chance */
} drag;

/* Whether the window, or the proxy its XdndProxy names, speaks XDND 3 or
   later. Sets where its messages go and the version spoken. */
static bool aware(Window w, Window *proxy, int *version)
{
    Atom type;
    int format;
    unsigned long count = 0, after;
    unsigned char *data = NULL;
    *proxy = w;
    if (x.XGetWindowProperty(x.display, w, x.atoms[XDND_PROXY], 0, 1, 0, XA_WINDOW, &type, &format, &count, &after,
                             &data) == Success &&
        data && format == 32 && count == 1)
        *proxy = (Window)((const long *)data)[0];
    if (data)
        x.XFree(data);
    data = NULL;
    /* A proxy names itself, or it is left over and not used. */
    if (*proxy != w) {
        Window self = 0;
        if (x.XGetWindowProperty(x.display, *proxy, x.atoms[XDND_PROXY], 0, 1, 0, XA_WINDOW, &type, &format, &count,
                                 &after, &data) == Success &&
            data && format == 32 && count == 1)
            self = (Window)((const long *)data)[0];
        if (data)
            x.XFree(data);
        data = NULL;
        if (self != *proxy)
            *proxy = w;
    }
    *version = 0;
    if (x.XGetWindowProperty(x.display, *proxy, x.atoms[XDND_AWARE], 0, 1, 0, XA_ATOM, &type, &format, &count, &after,
                             &data) == Success &&
        data && format == 32 && count == 1)
        *version = (int)((const long *)data)[0];
    if (data)
        x.XFree(data);
    if (*version > XDND_VERSION)
        *version = XDND_VERSION;
    return *version >= 3;
}

/* The window that speaks XDND under the point of the screen: the topmost
   shown child of the root there, other than the picture, or the first
   window down from it that speaks it. 0 if there is none. */
static Window aware_at(int x_root, int y_root, Window *proxy, int *version)
{
    Window root, parent, *children = NULL, top = 0;
    unsigned count = 0;
    if (x.XQueryTree(x.display, x.root, &root, &parent, &children, &count)) {
        for (unsigned i = count; i-- > 0 && !top;) {
            XWindowAttributes a;
            if (children[i] != drag.picture && x.XGetWindowAttributes(x.display, children[i], &a) &&
                a.map_state == IsViewable && x_root >= a.x && y_root >= a.y &&
                x_root < a.x + a.width + 2 * a.border_width && y_root < a.y + a.height + 2 * a.border_width)
                top = children[i];
        }
    }
    if (children)
        x.XFree(children);
    for (Window w = top; w;) {
        if (aware(w, proxy, version))
            return w;
        int cx, cy;
        Window child = 0;
        if (!x.XTranslateCoordinates(x.display, x.root, w, x_root, y_root, &cx, &cy, &child))
            break;
        w = child;
    }
    return 0;
}

static hal_window *window_of(Window id)
{
    hal_window *w = x.windows;
    while (w && w->id != id)
        w = w->next;
    return w;
}

/* Sends an XDND message from the drag's source to its target. */
static void tell_target(int atom, long l1, long l2, long l3, long l4)
{
    xdnd_send(drag.proxy, drag.target, drag.source, atom, l1, l2, l3, l4);
}

/* Delivers the drag's event to the window of this process it is over, at
   the pointer. */
static void deliver_own(hal_event_type type)
{
    hal_window *w = drag.own;
    int px = 0, py = 0;
    Window child;
    x.XTranslateCoordinates(x.display, x.root, w->id, drag.x_root, drag.y_root, &px, &py, &child);
    /* The middle of the pixel. */
    deliver((hal_event){.type = type,
                        .window = w->node,
                        .x = ((float)px + 0.5f) / x.scale,
                        .y = ((float)py + 0.5f) / x.scale,
                        .copy = (drag.state & ControlMask) != 0,
                        .own = true});
}

/* Shows whether the drag can be dropped where the pointer is. Over a
   window of this process, its own cursor says so. */
static void show_drag_cursor(void)
{
    Cursor cursor = drag.own ? 0 : drag.target && drag.accepted ? x.accept : x.content[HAL_CURSOR_NOT_ALLOWED];
    x.XChangeActivePointerGrab(x.display, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, cursor,
                               CurrentTime);
}

/* Ends the drag where it is and tells the handler. A target that took
   nothing yet is told the drag left. */
static void end_drag(void)
{
    if (drag.target && !drag.dropped)
        tell_target(XDND_LEAVE, 0, 0, 0, 0);
    if (drag.picture) {
        x.XDestroyWindow(x.display, drag.picture);
        if (drag.colormap) {
            x.XFreeGC(x.display, drag.gc);
            x.XFreeColormap(x.display, drag.colormap);
        }
    }
    /* Who asks for the names from now on is refused by the server. */
    if (drag.from && drag.names)
        x.XSetSelectionOwner(x.display, x.atoms[XDND_SELECTION], 0, CurrentTime);
    if (drag.from)
        x.XChangeActivePointerGrab(x.display, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, 0,
                                   CurrentTime);
    x.XFlush(x.display);
    free(drag.names);
    free(drag.pixels);
    hud_handle node = drag.node;
    drag = (struct drag){0};
    deliver((hal_event){.type = HAL_DRAG_ENDED, .window = node});
}

/* Finds what the drag is over now: a window of this process, which hears
   of it at once, or another program's, which is told where it is if it
   takes files and the drag has some. What it was over before hears that it
   left. */
static void follow_drag(void)
{
    drag.moved = false;
    if (drag.picture) {
        x.XMoveWindow(x.display, drag.picture, drag.x_root - drag.x, drag.y_root - drag.y);
        if (!drag.shown)
            x.XMapWindow(x.display, drag.picture);
        drag.shown = true;
    }
    Window proxy = 0;
    int version = 0;
    Window target = aware_at(drag.x_root, drag.y_root, &proxy, &version);
    hal_window *own = window_of(target);
    if (own || !drag.names)
        target = 0;
    if (drag.own && drag.own != own) {
        deliver_own(HAL_DRAG_LEAVE);
        drag.own = NULL;
    }
    if (drag.target && drag.target != target) {
        tell_target(XDND_LEAVE, 0, 0, 0, 0);
        drag.target = 0;
        drag.accepted = false;
    }
    drag.own = own;
    if (own)
        deliver_own(HAL_DRAG_MOVE);
    if (target && target != drag.target) {
        drag.target = target;
        drag.proxy = proxy;
        drag.version = version;
        tell_target(XDND_ENTER, (long)version << 24, (long)x.atoms[URI_LIST], 0, 0);
    }
    if (drag.target) {
        tell_target(XDND_POSITION, 0, (long)drag.x_root << 16 | drag.y_root, (long)drag.time,
                    (long)x.atoms[XDND_ACTION_COPY]);
        drag.waiting = true;
        drag.until = now() + DROP_WAIT;
    }
    show_drag_cursor();
}

/* The button went up and the target has answered: drops on a window of
   this process, or on another program that took the drag, which then asks
   for the names and says when it is done. Elsewhere the drag just ends. */
static void release_drag(void)
{
    if (drag.own) {
        deliver_own(HAL_DRAG_DROP);
        drag.own = NULL;
    }
    if (!drag.target || !drag.accepted) {
        end_drag();
        return;
    }
    tell_target(XDND_DROP, 0, (long)drag.time, 0, 0);
    drag.dropped = true;
    drag.waiting = true;
    drag.until = now() + DROP_WAIT;
}

/* Cancels the drag, as Escape does. */
static void cancel_drag(void)
{
    if (drag.own) {
        deliver_own(HAL_DRAG_LEAVE);
        drag.own = NULL;
    }
    end_drag();
}

/* Gives the names to another program that asks, as a text/uri-list, or the
   types there are. */
static void serve_names(const XSelectionRequestEvent *r)
{
    Atom property = r->property ? r->property : r->target;
    if (r->target == x.atoms[URI_LIST] && drag.names)
        x.XChangeProperty(x.display, r->requestor, property, r->target, 8, PropModeReplace,
                          (const unsigned char *)drag.names, (int)drag.names_len);
    else if (r->target == x.atoms[TARGETS])
        x.XChangeProperty(x.display, r->requestor, property, XA_ATOM, 32, PropModeReplace,
                          (const unsigned char *)(long[]){(long)x.atoms[TARGETS], (long)x.atoms[URI_LIST]}, 2);
    else
        property = 0;
    XEvent e = {.xselection = {.type = SelectionNotify,
                               .window = r->requestor,
                               .selection = r->selection,
                               .target = r->target,
                               .property = property,
                               .time = r->time}};
    x.XSendEvent(x.display, r->requestor, 0, 0, &e);
    x.XFlush(x.display);
}

/* Takes the X events that belong to the drag: the pointer's, wherever they
   are reported, Escape, the target's answers, requests for the names, and
   the picture's. Returns whether it took the event. */
static bool drag_event(const XEvent *e)
{
    if (!drag.active)
        return false;
    switch (e->type) {
    case MotionNotify:
        if (drag.released)
            return true;
        drag.x_root = e->xmotion.x_root;
        drag.y_root = e->xmotion.y_root;
        drag.state = e->xmotion.state;
        drag.time = e->xmotion.time;
        drag.moved = true;
        return true;
    case ButtonRelease:
        if (e->xbutton.button != Button1 || drag.released)
            return true;
        drag.moved |= e->xbutton.x_root != drag.x_root || e->xbutton.y_root != drag.y_root;
        drag.x_root = e->xbutton.x_root;
        drag.y_root = e->xbutton.y_root;
        drag.state = e->xbutton.state;
        drag.time = e->xbutton.time;
        drag.released = true;
        return true;
    case ButtonPress:
        return true;
    case KeyPress:
        if (e->xkey.keycode != x.escape || drag.dropped)
            return false;
        cancel_drag();
        return true;
    case ClientMessage:
        if (!drag.target || (Window)e->xclient.data.l[0] != drag.target)
            return false;
        /* Every answer counts, also one that comes without a new position,
           as from a target that changes its mind, such as one that mutter
           stands in for on Wayland. */
        if (e->xclient.message_type == x.atoms[XDND_STATUS] && !drag.dropped) {
            drag.accepted = e->xclient.data.l[1] & 1;
            drag.waiting = false;
            show_drag_cursor();
        } else if (e->xclient.message_type == x.atoms[XDND_FINISHED] && drag.dropped) {
            end_drag();
        }
        return true;
    case SelectionRequest:
        if (e->xselectionrequest.selection != x.atoms[XDND_SELECTION] || e->xany.window != drag.source)
            return false;
        serve_names(&e->xselectionrequest);
        return true;
    case Expose:
        if (e->xany.window != drag.picture)
            return false;
        put_pixels(drag.picture, drag.gc, drag.depth, drag.pixels, drag.width, drag.height);
        return true;
    }
    return false;
}

/* Does what the drag has waiting, which delivers events, and returns
   whether there was anything. A target that does not answer in time
   refuses the drag, and one that does not finish after a drop ends it. */
static bool drag_pending(void)
{
    if (!drag.active)
        return false;
    if (drag.ending || (drag.dropped && now() >= drag.until)) {
        end_drag();
        return true;
    }
    if (drag.waiting && now() >= drag.until) {
        drag.waiting = drag.accepted = false;
        show_drag_cursor();
    }
    if (drag.waiting)
        return false;
    if (drag.moved) {
        follow_drag();
        return true;
    }
    if (drag.released) {
        release_drag();
        return true;
    }
    return false;
}

/* Every unreserved character and / stay as they are, and the rest are
   percent-encoded. */
static char *uri_list(const hud_str *paths, size_t count, size_t *len)
{
    static const char digits[] = "0123456789ABCDEF";
    size_t size = 1;
    for (size_t i = 0; i < count; i++)
        size += 7 + 3 * paths[i].len + 2;
    char *text = hud_realloc(NULL, size, 1);
    size_t at = 0;
    for (size_t i = 0; i < count; i++) {
        memcpy(text + at, "file://", 7);
        at += 7;
        for (size_t k = 0; k < paths[i].len; k++) {
            unsigned char c = (unsigned char)paths[i].data[k];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~/", c)) {
                text[at++] = (char)c;
            } else {
                text[at++] = '%';
                text[at++] = digits[c >> 4];
                text[at++] = digits[c & 15];
            }
        }
        text[at++] = '\r';
        text[at++] = '\n';
    }
    *len = at;
    return text;
}

/* Delivers what an X event means at once, except sizes and paints, which
   wait for deliver_pending so that many become one. */
static void handle(const XEvent *e)
{
    if (drag_event(e))
        return;
    hal_window *w = window_of(e->xany.window);
    if (!w)
        return; /* closed since */

    switch (e->type) {
    case ConfigureNotify:
        w->width = e->xconfigure.width;
        w->height = e->xconfigure.height;
        break;
    case Expose:
        w->paint = true;
        break;
    case MapNotify:
        w->mapped = true;
        break;
    case UnmapNotify:
        w->mapped = false;
        lose(w); /* X releases the button's grab */
        break;
    case PropertyNotify:
        if (e->xproperty.atom == x.atoms[NET_WM_STATE])
            w->maximized = maximized(w->id);
        break;
    case MotionNotify:
        if (w->click == HELD && moved_away(w, e->xmotion.x_root, e->xmotion.y_root)) {
            w->click = NO_CLICK;
            hand_over(w, NET_WM_MOVERESIZE, (long[5]){w->click_x, w->click_y, MOVE, Button1, 1});
            break;
        }
        if (!w->pressed) {
            w->edge = edge(w, e->xmotion.x, e->xmotion.y);
            show_cursor(w);
        }
        pointer(w, HAL_POINTER_MOVE, e->xmotion.x, e->xmotion.y, e->xmotion.state);
        break;
    case KeyPress: {
        if (e->xkey.keycode == x.escape)
            deliver((hal_event){.type = HAL_ESCAPE, .window = w->node});
        static const hal_key keys[10] = {HAL_KEY_TAB,  HAL_KEY_ENTER, HAL_KEY_ENTER, HAL_KEY_SPACE, HAL_KEY_LEFT,
                                         HAL_KEY_RIGHT, HAL_KEY_UP,   HAL_KEY_DOWN,  HAL_KEY_HOME,  HAL_KEY_END};
        for (int i = 0; i < 10; i++)
            if (e->xkey.keycode == x.keys[i] && x.keys[i])
                deliver((hal_event){.type = HAL_KEY,
                                    .window = w->node,
                                    .key = keys[i],
                                    .shift = (e->xkey.state & ShiftMask) != 0});
        break;
    }
    /* Those a keyboard grab causes, or about the pointer or a window
       within this one, change nothing. */
    case FocusIn:
    case FocusOut:
        if (e->xfocus.mode != NotifyGrab && e->xfocus.mode != NotifyUngrab && e->xfocus.detail != NotifyInferior &&
            e->xfocus.detail != NotifyPointer)
            deliver((hal_event){.type = HAL_ACTIVE, .window = w->node, .active = e->type == FocusIn});
        break;
    case ButtonPress:
        if (e->xbutton.button == Button1)
            press(w, &e->xbutton);
        else if (e->xbutton.button == Button2)
            w->middle = true;
        else if (e->xbutton.button == Button3 && part(w, e->xbutton.x, e->xbutton.y) == MOVE)
            hand_over(w, GTK_SHOW_WINDOW_MENU, (long[5]){0, e->xbutton.x_root, e->xbutton.y_root});
        else
            wheel(w, &e->xbutton);
        break;
    case ButtonRelease:
        /* Only for a press that was delivered. One that stayed where the
           window moves may be the first of a double click. */
        if (e->xbutton.button == Button1 && w->click == HELD)
            w->click = CLICKED;
        if (e->xbutton.button == Button1 && w->pressed) {
            w->pressed = false;
            pointer(w, HAL_POINTER_UP, e->xbutton.x, e->xbutton.y, e->xbutton.state);
        }
        /* X sends the release here wherever the pointer is. */
        if (e->xbutton.button == Button2 && w->middle && e->xbutton.x >= 0 && e->xbutton.y >= 0 &&
            e->xbutton.x < w->width && e->xbutton.y < w->height)
            pointer(w, HAL_POINTER_MIDDLE, e->xbutton.x, e->xbutton.y, e->xbutton.state);
        if (e->xbutton.button == Button2)
            w->middle = false;
        break;
    case LeaveNotify:
        /* During a press the pointer still belongs here, so it leaves only
           once the button comes up. A grab starting or ending meanwhile is X
           ending the press. */
        if (!w->pressed)
            deliver((hal_event){.type = HAL_POINTER_LEAVE, .window = w->node});
        if (e->xcrossing.mode != NotifyNormal)
            lose(w);
        break;
    case ClientMessage:
        if (e->xclient.message_type == x.atoms[WM_PROTOCOLS] &&
            (Atom)e->xclient.data.l[0] == x.atoms[WM_DELETE_WINDOW])
            deliver((hal_event){.type = HAL_CLOSE_REQUESTED, .window = w->node}); /* the host decides */
        else
            xdnd(w, &e->xclient);
        break;
    case SelectionNotify:
        if (w->drop_until > 0 && e->xselection.selection == x.atoms[XDND_SELECTION])
            receive_drop(w, e->xselection.property);
        break;
    }
}

/* Delivers one waiting size, or else one waiting paint, and returns whether
   there was one. A window's sizes merge, so a resize draws only the newest.
   A drop whose source did not give the names in time ends first. */
static bool deliver_pending(void)
{
    if (drag_pending())
        return true;
    for (hal_window *w = x.windows; w; w = w->next)
        if (w->drop_until > 0 && w->drop_until <= now()) {
            finish_drop(w, NULL, 0);
            return true;
        }
    for (hal_window *w = x.windows; w; w = w->next)
        if (w->width != w->reported_width || w->height != w->reported_height ||
            w->maximized != w->reported_maximized) {
            w->reported_width = w->width;
            w->reported_height = w->height;
            w->reported_maximized = w->maximized;
            deliver((hal_event){.type = HAL_RESIZED,
                                .window = w->node,
                                .width = w->width,
                                .height = w->height,
                                .scale = x.scale,
                                .maximized = w->maximized});
            return true;
        }
    double time = now();
    for (hal_window *w = x.windows; w; w = w->next) {
        bool due = w->wake_at > 0 && w->wake_at <= time;
        if (w->mapped && (w->paint || due)) {
            w->paint = false;
            if (due)
                w->wake_at = 0;
            w->painted_at = time;
            deliver((hal_event){.type = HAL_PAINT, .window = w->node});
            return true;
        }
    }
    return false;
}

/* Milliseconds until the first wake, or the end of a wait for a drop or
   for a target, that is due, for poll: -1 for none. */
static int until_wake(void)
{
    double first = 0;
    for (hal_window *w = x.windows; w; w = w->next) {
        if (w->mapped && w->wake_at > 0 && (first == 0 || w->wake_at < first))
            first = w->wake_at;
        if (w->drop_until > 0 && (first == 0 || w->drop_until < first))
            first = w->drop_until;
    }
    if (drag.waiting && (first == 0 || drag.until < first))
        first = drag.until;
    if (first == 0)
        return -1;
    double ms = (first - now()) * 1000;
    return ms <= 0 ? 0 : ms < 1e9 ? (int)ms + 1 : 1000000000;
}

static void end_input(bool failed)
{
    platform.in = -1;
    deliver((hal_event){.type = HAL_INPUT_ENDED, .failed = failed});
}

/* Reads only what is there, so the next chunk waits until this one is
   handled. */
static void read_input(void)
{
    ssize_t len = read(platform.in, platform.buffer, sizeof platform.buffer);
    if (len > 0)
        deliver((hal_event){.type = HAL_INPUT, .bytes = {platform.buffer, (size_t)len}});
    else if (len == 0 || (errno != EINTR && errno != EAGAIN))
        end_input(len < 0);
}

/* Events are handled only here, never inside the handler or a call to the
   table, so hit can always be asked. */
static bool run(FILE *in, hal_handler handler, hal_hit hit, void *context)
{
    if (!x.display && !open_display())
        return false;
    platform.handler = handler;
    platform.hit = hit;
    platform.context = context;
    platform.in = fileno(in);
    platform.stopping = false;
    portal_open();

    while (!platform.stopping) {
        /* The events queued now, and then what they left waiting. */
        for (int n = x.XPending(x.display); n > 0 && !platform.stopping; n--) {
            XEvent e;
            x.XNextEvent(x.display, &e);
            handle(&e);
        }
        while (!platform.stopping && deliver_pending())
            ;
        /* XPending also sends what was drawn. Xlib may have queued events
           while waiting for a reply, which poll would not see. */
        if (platform.stopping || x.XPending(x.display))
            continue;

        struct pollfd fds[] = {
            {.fd = x.XConnectionNumber(x.display), .events = POLLIN},
            {.fd = platform.in, .events = POLLIN}, /* ignored once -1 */
            portal_poll(),
        };
        if (poll(fds, 3, until_wake()) < 0) {
            if (errno != EINTR)
                end_input(true);
            continue;
        }
        if (fds[2].revents && portal_serve(fds[2].revents) && !platform.stopping)
            deliver((hal_event){.type = HAL_THEME_CHANGED});
        if (fds[1].revents && !platform.stopping)
            read_input();
    }
    portal_close();
    /* A drag of the run's ends with it. */
    if (drag.active)
        end_drag();
    platform.handler = NULL;
    platform.hit = NULL;
    return true;
}

static void stop(void)
{
    platform.stopping = true;
}

/* Rounded as a snapshot is, within what X allows. */
static int to_pixels(double logical)
{
    double pixels = logical * x.scale + 0.5;
    return pixels < 1 ? 1 : pixels > 32767 ? 32767 : (int)pixels;
}

/* Finds a visual of 32 bits whose pixels are 0xAARRGGBB, as a compositor
   gives. */
static bool argb_visual(XVisualInfo *info)
{
    return x.XMatchVisualInfo(x.display, x.screen, 32, TrueColor, info) && info->red_mask == 0xFF0000 &&
           info->green_mask == 0xFF00 && info->blue_mask == 0xFF;
}

/* A transparent window shows its pixels' alpha where the display has a
   visual for it and a compositor. Without a compositor it shows them over
   black, as they are premultiplied, and so it does without such a visual,
   on the display's own. It takes clicks in its whole rectangle. */
static hal_window *window_open(hud_handle node, hud_str title, double width, double height, bool title_bar,
                               bool transparent)
{
    static const char class_hint[] = "hud\0hud"; /* instance and class */
    static const long no_decorations[5] = {2}; /* MWM_HINTS_DECORATIONS, and none */
    XSetWindowAttributes attributes = {
        .background_pixmap = 0,             /* None: the paint covers it, so erasing would only flicker */
        .bit_gravity = NorthWestGravity,    /* keeps what is drawn while resizing */
        .event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask |
                      PointerMotionMask | LeaveWindowMask | PropertyChangeMask | FocusChangeMask,
    };
    hal_window *w = hud_realloc(NULL, 1, sizeof *w);
    *w = (hal_window){.next = x.windows,
                      .node = node,
                      .title_bar = title_bar,
                      .transparent = transparent,
                      .depth = x.depth,
                      .gc = x.gc,
                      .width = to_pixels(width),
                      .height = to_pixels(height),
                      .edge = NOWHERE};
    x.windows = w;

    Display *d = x.display;
    XVisualInfo argb;
    unsigned long mask = CWBackPixmap | CWBitGravity | CWEventMask;
    Visual *visual = NULL; /* CopyFromParent */
    if (transparent && argb_visual(&argb)) {
        /* Another depth than the root's needs its own colormap and border. */
        w->colormap = attributes.colormap = x.XCreateColormap(d, x.root, argb.visual, AllocNone);
        w->depth = 32;
        visual = argb.visual;
        mask |= CWColormap | CWBorderPixel;
    }
    w->id = x.XCreateWindow(d, x.root, 0, 0, (unsigned)w->width, (unsigned)w->height, 0,
                            w->colormap ? w->depth : 0, InputOutput, visual, mask, &attributes);
    if (w->colormap)
        w->gc = x.XCreateGC(d, w->id, 0, NULL);
    long pid = getpid();
    x.XChangeProperty(d, w->id, x.atoms[NET_WM_NAME], x.atoms[UTF8_STRING], 8, PropModeReplace,
                      (const unsigned char *)title.data, (int)title.len);
    x.XChangeProperty(d, w->id, XA_WM_CLASS, XA_STRING, 8, PropModeReplace, (const unsigned char *)class_hint,
                      sizeof class_hint);
    x.XChangeProperty(d, w->id, x.atoms[NET_WM_PID], XA_CARDINAL, 32, PropModeReplace,
                      (const unsigned char *)&pid, 1);
    x.XChangeProperty(d, w->id, x.atoms[WM_PROTOCOLS], XA_ATOM, 32, PropModeReplace,
                      (const unsigned char *)&x.atoms[WM_DELETE_WINDOW], 1);
    long version = XDND_VERSION;
    x.XChangeProperty(d, w->id, x.atoms[XDND_AWARE], XA_ATOM, 32, PropModeReplace, (const unsigned char *)&version, 1);
    if (!title_bar)
        x.XChangeProperty(d, w->id, x.atoms[MOTIF_WM_HINTS], x.atoms[MOTIF_WM_HINTS], 32, PropModeReplace,
                          (const unsigned char *)no_decorations, 5);
    x.XMapWindow(d, w->id);
    return w;
}

static void window_close(hal_window *w)
{
    /* A source waiting to hear whether its drop was taken is told no. */
    if (w->drop_until > 0)
        tell(w, w->source, XDND_FINISHED, 0, 0, 0);
    /* A drag from the window ends, as its selection goes with it. */
    if (drag.from == w) {
        drag.from = NULL;
        drag.ending = true;
    }
    if (drag.own == w)
        drag.own = NULL;
    hal_window **link = &x.windows;
    while (*link != w)
        link = &(*link)->next;
    *link = w->next;
    x.XDestroyWindow(x.display, w->id);
    if (w->colormap) {
        x.XFreeGC(x.display, w->gc);
        x.XFreeColormap(x.display, w->colormap);
    }
    x.XFlush(x.display); /* run may not be running to send it */
    free(w);
}

static void window_repaint(hal_window *w)
{
    w->paint = true;
}

/* X has no display frames to follow, so 0 is a frame at 60 a second. */
static void window_wake(hal_window *w, double seconds)
{
    double time = now();
    w->wake_at = seconds > 0 ? time + seconds : w->painted_at + 1.0 / 60;
    if (w->wake_at < time)
        w->wake_at = time;
}

static bool dark(void)
{
    return portal_dark();
}

/* The title bar that the window manager draws, where it reads this. It
   follows only what it is told. */
static void window_dark(hal_window *w, bool dark, bool follow)
{
    (void)follow;
    const char *variant = dark ? "dark" : "light";
    x.XChangeProperty(x.display, w->id, x.atoms[GTK_THEME_VARIANT], x.atoms[UTF8_STRING], 8, PropModeReplace,
                      (const unsigned char *)variant, (int)strlen(variant));
}

/* X has no setting for less motion. */
static bool reduce_motion(void)
{
    return false;
}

static void window_present(hal_window *w, const uint32_t *pixels, int width, int height)
{
    put_pixels(w->id, w->gc, w->depth, pixels, width, height);
}

static void window_control(hal_window *w, hal_control control)
{
    if (control == HAL_MINIMIZE)
        x.XIconifyWindow(x.display, w->id, x.screen);
    else
        toggle_maximized(w);
}

static void window_cursor(hal_window *w, hal_cursor cursor)
{
    w->content = cursor;
    show_cursor(w);
}

/* Waits for the pointer to move before it looks for a target or shows the
   picture, as where it is now is not known. */
static void drag_start(hal_window *window, const hud_str *paths, size_t path_count, const uint32_t *pixels,
                       int width, int height, int px, int py)
{
    Display *d = x.display;
    drag = (struct drag){.active = true, .node = window->node, .from = window, .source = window->id};
    window->pressed = false; /* its press is the drag's now */
    if (path_count > 0) {
        drag.names = uri_list(paths, path_count, &drag.names_len);
        x.XSetSelectionOwner(d, x.atoms[XDND_SELECTION], window->id, CurrentTime);
    }
    if (width > 0 && height > 0) {
        size_t size = (size_t)width * (size_t)height;
        drag.pixels = hud_realloc(NULL, size, sizeof *drag.pixels);
        memcpy(drag.pixels, pixels, size * sizeof *drag.pixels);
        drag.width = width;
        drag.height = height;
        drag.x = px;
        drag.y = py;
        /* Never managed or focused. Over black where there is no visual for
           alpha, as a transparent window is. */
        XSetWindowAttributes attributes = {.override_redirect = 1, .event_mask = ExposureMask};
        unsigned long mask = CWBackPixmap | CWOverrideRedirect | CWEventMask;
        XVisualInfo argb;
        Visual *visual = NULL;
        drag.depth = x.depth;
        drag.gc = x.gc;
        if (argb_visual(&argb)) {
            drag.colormap = attributes.colormap = x.XCreateColormap(d, x.root, argb.visual, AllocNone);
            drag.depth = 32;
            visual = argb.visual;
            mask |= CWColormap | CWBorderPixel;
        }
        drag.picture = x.XCreateWindow(d, x.root, 0, 0, (unsigned)width, (unsigned)height, 0,
                                       drag.colormap ? 32 : 0, InputOutput, visual, mask, &attributes);
        if (drag.colormap)
            drag.gc = x.XCreateGC(d, drag.picture, 0, NULL);
    }
    show_drag_cursor();
}

const hal_platform linux_platform = {
    .run = run,
    .stop = stop,
    .window_open = window_open,
    .window_close = window_close,
    .window_repaint = window_repaint,
    .window_present = window_present,
    .window_control = window_control,
    .window_cursor = window_cursor,
    .window_wake = window_wake,
    .drag_start = drag_start,
    .reduce_motion = reduce_motion,
    .dark = dark,
    .window_dark = window_dark,
};
