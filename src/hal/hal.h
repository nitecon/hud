/* hal: the platform function table (architecture 10). Each platform backend
   fills one in, and app calls the platform only through it.

   Events arrive through one function, always on the main thread, and never
   from inside a call to the table or to the function itself: the backend
   delivers them later instead. */
#ifndef HUD_HAL_H
#define HUD_HAL_H

#include "base.h"

#include <stdio.h>

typedef struct hal_window hal_window;

typedef enum {
    HAL_INPUT,           /* bytes: the next bytes read from the input */
    HAL_INPUT_ENDED,     /* failed: true if reading failed rather than reaching the end */
    HAL_RESIZED,         /* width and height of the content in pixels, the scale, and
                            maximized; also sent when only maximized changes */
    HAL_PAINT,           /* the content needs drawing and presenting, or a wake came */
    HAL_POINTER_MOVE,    /* x, y */
    HAL_POINTER_LEAVE,   /* the pointer left the window */
    HAL_POINTER_DOWN,    /* x, y: the primary button went down */
    HAL_POINTER_UP,      /* x, y: the primary button went up */
    HAL_CAPTURE_LOST,    /* a press ended without the button going up */
    HAL_SCROLL,          /* x, y, dx, dy: a wheel or trackpad moved over the window */
    HAL_CLOSE_REQUESTED, /* the user asked to close the window */
    HAL_ESCAPE,          /* the user pressed Escape in the window */
    /* A drag over the window from the system (architecture 7.9): files from
       another program, or the drag this process handed over with
       drag_start, which own marks. The backend refuses anything else
       itself. */
    HAL_DRAG_MOVE,       /* x, y, own, copy: it is over the window */
    HAL_DRAG_LEAVE,      /* it left the window, was cancelled, or a drop of files gave no paths */
    HAL_DRAG_DROP,       /* x, y, own, copy, and paths unless own: it was dropped, which ends it over
                            the window as leaving does */
    HAL_DRAG_ENDED,      /* the drag drag_start handed over ended, however it did; window is the one it
                            was handed over from, which may have closed since */
    HAL_THEME_CHANGED,   /* the system's theme may have changed: dark tells */
    HAL_KEY,             /* key, shift: one of the keys of hal_key went down in the window, or
                            repeats while held */
    HAL_ACTIVE,          /* active: the window became, or stopped being, the one the system gives keys
                            to */
    HAL_POINTER_MIDDLE   /* x, y: the middle button went up over the window after going down over it */
} hal_event_type;

/* The keys HAL_KEY reports. Escape has HAL_ESCAPE of its own. */
typedef enum {
    HAL_KEY_TAB,
    HAL_KEY_ENTER, /* Return, or Enter on the keypad */
    HAL_KEY_SPACE,
    HAL_KEY_LEFT, /* the arrow keys, then Home and End */
    HAL_KEY_RIGHT,
    HAL_KEY_UP,
    HAL_KEY_DOWN,
    HAL_KEY_HOME,
    HAL_KEY_END
} hal_key;

typedef struct {
    hal_event_type type;
    hud_handle window; /* the one given to window_open; HUD_NO_HANDLE for input */
    hud_str bytes;
    bool failed;
    int width, height;
    float scale;       /* device pixels per logical unit */
    float x, y;        /* in logical units, from the content's top left */
    double time;       /* of a window event, in seconds, all from one steady clock; only differences count */
    bool copy;         /* of a pointer or drag event: the copy key, Option on macOS and Ctrl elsewhere, is
                          held; always false for files from another program */
    bool own;          /* of a drag event: it is this process's own drag, from drag_start */
    bool maximized;
    hal_key key;       /* of HAL_KEY */
    bool shift;        /* of HAL_KEY: Shift is held */
    bool active;       /* of HAL_ACTIVE */
    /* Of HAL_SCROLL: how far to move the content, in logical units, positive
       where it moves so that later content shows, to the right and below. A
       wheel's step is HUD_WHEEL_STEP, and a part of a step from a precise
       wheel is that part of it. A trackpad's movement is as the system gives
       it. A vertical wheel with Shift held moves along x, where the system
       does not already do so. */
    float dx, dy;
    /* Of HAL_DRAG_DROP of files: at least one absolute path, in UTF-8 and the
       system's own form, of a file or folder. Valid during the handler. */
    const hud_str *paths;
    size_t path_count;
} hal_event;

typedef void (*hal_handler)(void *context, const hal_event *event);

/* What a point of a window without a title bar is (architecture 7.6). */
typedef enum {
    HAL_PART_CONTENT,  /* what the window's content handles */
    HAL_PART_DRAG,     /* moves the window, as a title bar does */
    HAL_PART_MAXIMIZE  /* the maximize button, where Windows offers snap layouts */
} hal_part;

/* Answers at once what is at x, y, in logical units from the content's top
   left, changing nothing. Asked only for windows without a title bar, on the
   main thread, and never from inside the handler or a call to the table:
   then the backend takes the answer to be HAL_PART_CONTENT. */
typedef hal_part (*hal_hit)(void *context, hud_handle window, float x, float y);

typedef enum {
    HAL_MINIMIZE,
    HAL_TOGGLE_MAXIMIZE /* maximizes, or restores a maximized window */
} hal_control;

/* The pointer's shape over a window's content. */
typedef enum {
    HAL_CURSOR_ARROW,
    HAL_CURSOR_RESIZE_X, /* resizes along x: left and right */
    HAL_CURSOR_RESIZE_Y,
    HAL_CURSOR_MOVE,       /* a drag would be moved where it is dropped */
    HAL_CURSOR_COPY,       /* it would be copied; the arrow where the system has no such cursor */
    HAL_CURSOR_NOT_ALLOWED /* nothing there accepts it */
} hal_cursor;

typedef struct hal_platform {
    /* Reads the input on its own, delivering what arrives, and runs the event
       loop until stop is called. A chunk of input is delivered as soon as it
       arrives, and the next is read only after the handler returns. Events
       already on their way may still arrive after stop. Returns false if the
       platform cannot start. Windows still open stay open. The handler and
       hit are both given the context. */
    bool (*run)(FILE *in, hal_handler handler, hal_hit hit, void *context);
    void (*stop)(void);

    /* Opens a window with content of width x height logical units, and
       reports its size in pixels with HAL_RESIZED before asking for paint.
       Without a title bar, the content reaches the top edge, and hit says
       which parts of it move the window. A transparent window, which never
       has a title bar, has no border, shadow or rounded corners from the
       system either, and the user cannot resize it at its edges: the desktop
       shows through its pixels as their alpha says, where the system can.
       Returns NULL on failure. */
    hal_window *(*window_open)(hud_handle window, hud_str title, double width, double height, bool title_bar,
                               bool transparent);
    void (*window_close)(hal_window *window);
    /* Asks for HAL_PAINT. Many requests before it give one paint. */
    void (*window_repaint)(hal_window *window);
    /* Shows pixels, 0xAARRGGBB with premultiplied alpha in rows from the
       top without padding, at the content's top left. They are opaque
       unless the window is transparent. */
    void (*window_present)(hal_window *window, const uint32_t *pixels, int width, int height);
    /* Does what a window button does. A change of size is reported later
       with HAL_RESIZED. */
    void (*window_control)(hal_window *window, hal_control control);
    /* Shows the cursor over the content, from now on and also while a
       button is held, until changed. The window's own resize edges keep
       their cursors. While a drag from the system is over the window, the
       system shows its own, and the last one asked for tells it whether the
       drag can be dropped there: HAL_CURSOR_COPY or HAL_CURSOR_MOVE for yes.
       Another program is then always told its files would be copied. */
    void (*window_cursor)(hal_window *window, hal_cursor cursor);
    /* Asks for HAL_PAINT after this many seconds, or at the display's next
       frame for 0, also while the system moves or resizes the window. It
       replaces a wake of the window asked for before and not yet come. */
    void (*window_wake)(hal_window *window, double seconds);

    /* Hands the drag under way in the window, whose primary button is held,
       to the system, which runs it until HAL_DRAG_ENDED, also over this
       process's own windows, where it arrives as drag events marked own.
       Other programs are offered the files at these absolute paths, in UTF-8
       and the system's own form, as a copy and never a move, or nothing if
       there are none. The picture, shown at the pointer, is width x height
       pixels as window_present takes them, with alpha, at the window's
       scale, with the pointer at x, y from its top left, which may be outside
       it. It may be empty. Everything is
       copied. HAL_DRAG_ENDED always follows, also if the drag cannot start
       or the window closes meanwhile, and drag_start is not called again
       before it. */
    void (*drag_start)(hal_window *window, const hud_str *paths, size_t path_count, const uint32_t *pixels,
                       int width, int height, int x, int y);

    /* Whether the user asked the system for less animation, now. */
    bool (*reduce_motion)(void);
    /* Whether the system's theme is dark, now: false where it states no
       preference. Asked only while run runs. */
    bool (*dark)(void);
    /* Makes what the system draws of the window, such as its title bar,
       dark or light. follow: dark is the system's own theme, which the
       window may then follow by itself. */
    void (*window_dark)(hal_window *window, bool dark, bool follow);

    /* 0 if hud draws a window's buttons. Otherwise the system draws them on a
       window without a title bar that is not transparent, at the content's
       top left, within this width in logical units. */
    float buttons_width;
} hal_platform;

#endif
