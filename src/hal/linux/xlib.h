/* Private to linux: the few Xlib types and constants it uses, declared here
   because libX11 is loaded at run time and its headers may not be installed.
   They match Xlib.h and X.h, whose layout is fixed by the libX11 ABI. */
#ifndef HUD_XLIB_H
#define HUD_XLIB_H

typedef unsigned long XID, Atom, VisualID, Time;
typedef XID Window, Drawable, Pixmap, Colormap, Cursor;
typedef int Bool, Status;
typedef struct _XDisplay Display;
typedef struct _XGC *GC;

typedef struct {
    void *ext_data;
    VisualID visualid;
    int visual_class;
    unsigned long red_mask, green_mask, blue_mask;
    int bits_per_rgb, map_entries;
} Visual;

typedef struct {
    Visual *visual;
    VisualID visualid;
    int screen, depth, visual_class;
    unsigned long red_mask, green_mask, blue_mask;
    int colormap_size, bits_per_rgb;
} XVisualInfo;

typedef struct {
    Pixmap background_pixmap;
    unsigned long background_pixel;
    Pixmap border_pixmap;
    unsigned long border_pixel;
    int bit_gravity, win_gravity, backing_store;
    unsigned long backing_planes, backing_pixel;
    Bool save_under;
    long event_mask, do_not_propagate_mask;
    Bool override_redirect;
    Colormap colormap;
    Cursor cursor;
} XSetWindowAttributes;

typedef struct {
    int x, y, width, height, border_width, depth;
    Visual *visual;
    Window root;
    int window_class, bit_gravity, win_gravity, backing_store;
    unsigned long backing_planes, backing_pixel;
    Bool save_under;
    Colormap colormap;
    Bool map_installed;
    int map_state;
    long all_event_masks, your_event_mask, do_not_propagate_mask;
    Bool override_redirect;
    void *screen;
} XWindowAttributes;

typedef struct _XImage {
    int width, height, xoffset, format;
    char *data;
    int byte_order, bitmap_unit, bitmap_bit_order, bitmap_pad, depth, bytes_per_line, bits_per_pixel;
    unsigned long red_mask, green_mask, blue_mask;
    char *obdata;
    struct {
        struct _XImage *(*create_image)(Display *, Visual *, unsigned, int, int, char *, unsigned, unsigned, int,
                                        int);
        int (*destroy_image)(struct _XImage *);
        unsigned long (*get_pixel)(struct _XImage *, int, int);
        int (*put_pixel)(struct _XImage *, int, int, unsigned long);
        struct _XImage *(*sub_image)(struct _XImage *, int, int, unsigned, unsigned);
        int (*add_pixel)(struct _XImage *, long);
    } f;
} XImage;

/* The events used, each starting with the same fields. */
#define XLIB_EVENT_HEADER \
    int type;             \
    unsigned long serial; \
    Bool send_event;      \
    Display *display;     \
    Window window /* for ConfigureNotify, the window it is reported to */

typedef struct {
    XLIB_EVENT_HEADER;
} XAnyEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Window root, subwindow;
    Time time;
    int x, y, x_root, y_root;
    unsigned state, button;
    Bool same_screen;
} XButtonEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Window root, subwindow;
    Time time;
    int x, y, x_root, y_root;
    unsigned state;
    char is_hint;
    Bool same_screen;
} XMotionEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Window root, subwindow;
    Time time;
    int x, y, x_root, y_root;
    unsigned state, keycode;
    Bool same_screen;
} XKeyEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Window root, subwindow;
    Time time;
    int x, y, x_root, y_root, mode, detail;
    Bool same_screen, focus;
    unsigned state;
} XCrossingEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    int mode, detail;
} XFocusChangeEvent;
typedef struct {
    XLIB_EVENT_HEADER;
    Window configured;
    int x, y, width, height, border_width;
    Window above;
    Bool override_redirect;
} XConfigureEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Atom atom;
    Time time;
    int state;
} XPropertyEvent;

/* Its window is the requestor. */
typedef struct {
    XLIB_EVENT_HEADER;
    Atom selection, target, property;
    Time time;
} XSelectionEvent;

/* Its window is the owner. */
typedef struct {
    XLIB_EVENT_HEADER;
    Window requestor;
    Atom selection, target, property;
    Time time;
} XSelectionRequestEvent;

typedef struct {
    XLIB_EVENT_HEADER;
    Atom message_type;
    int format;
    union {
        char b[20];
        short s[10];
        long l[5];
    } data;
} XClientMessageEvent;

typedef union {
    int type;
    XAnyEvent xany;
    XKeyEvent xkey;
    XButtonEvent xbutton;
    XMotionEvent xmotion;
    XCrossingEvent xcrossing;
    XFocusChangeEvent xfocus;
    XConfigureEvent xconfigure;
    XPropertyEvent xproperty;
    XSelectionEvent xselection;
    XSelectionRequestEvent xselectionrequest;
    XClientMessageEvent xclient;
    long pad[24];
} XEvent;

typedef struct {
    int type;
    Display *display;
    XID resourceid;
    unsigned long serial;
    unsigned char error_code, request_code, minor_code;
} XErrorEvent;

typedef int (*XErrorHandler)(Display *, XErrorEvent *);
typedef int (*XIOErrorHandler)(Display *);

enum {
    /* Event types */
    KeyPress = 2,
    ButtonPress = 4,
    ButtonRelease = 5,
    MotionNotify = 6,
    LeaveNotify = 8,
    FocusIn = 9,
    FocusOut = 10,
    Expose = 12,
    UnmapNotify = 18,
    MapNotify = 19,
    ConfigureNotify = 22,
    PropertyNotify = 28,
    SelectionRequest = 30,
    SelectionNotify = 31,
    ClientMessage = 33,
    /* Crossing and focus modes, and focus details */
    NotifyNormal = 0,
    NotifyGrab = 1,
    NotifyUngrab = 2,
    NotifyInferior = 2,
    NotifyPointer = 5,
    /* Predefined atoms */
    AnyPropertyType = 0,
    XA_ATOM = 4,
    XA_CARDINAL = 6,
    XA_STRING = 31,
    XA_WINDOW = 33,
    XA_WM_CLASS = 67,
    /* Others */
    ShiftMask = 1 << 0,
    ControlMask = 1 << 2,
    XK_Escape = 0xFF1B,
    XK_Tab = 0xFF09,
    XK_Return = 0xFF0D,
    XK_KP_Enter = 0xFF8D,
    XK_space = 0x0020,
    XK_Home = 0xFF50,
    XK_Left = 0xFF51,
    XK_Up = 0xFF52,
    XK_Right = 0xFF53,
    XK_Down = 0xFF54,
    XK_End = 0xFF57,
    Button1 = 1,
    Button2 = 2,
    Button3 = 3,
    CurrentTime = 0,
    Success = 0,
    InputOutput = 1,
    NorthWestGravity = 1,
    PropModeReplace = 0,
    TrueColor = 4,
    ZPixmap = 2,
    LSBFirst = 0,
    AllocNone = 0,
    IsViewable = 2,
};

enum {
    KeyPressMask = 1L << 0,
    ButtonPressMask = 1L << 2,
    ButtonReleaseMask = 1L << 3,
    LeaveWindowMask = 1L << 5,
    PointerMotionMask = 1L << 6,
    ExposureMask = 1L << 15,
    StructureNotifyMask = 1L << 17,
    SubstructureNotifyMask = 1L << 19,
    SubstructureRedirectMask = 1L << 20,
    FocusChangeMask = 1L << 21,
    PropertyChangeMask = 1L << 22,
    CWBackPixmap = 1L << 0,
    CWBorderPixel = 1L << 3,
    CWBitGravity = 1L << 4,
    CWOverrideRedirect = 1L << 9,
    CWEventMask = 1L << 11,
    CWColormap = 1L << 13,
};

#endif
