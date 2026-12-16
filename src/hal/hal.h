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
    HAL_RESIZED,         /* width and height of the content in pixels, and the scale */
    HAL_PAINT,           /* the content needs drawing and presenting */
    HAL_POINTER_MOVE,    /* x, y */
    HAL_POINTER_LEAVE,   /* the pointer left the window */
    HAL_POINTER_DOWN,    /* x, y: the primary button went down */
    HAL_POINTER_UP,      /* x, y: the primary button went up */
    HAL_CAPTURE_LOST,    /* a press ended without the button going up */
    HAL_CLOSE_REQUESTED  /* the user asked to close the window */
} hal_event_type;

typedef struct {
    hal_event_type type;
    hud_handle window; /* the one given to window_open; HUD_NO_HANDLE for input */
    hud_str bytes;
    bool failed;
    int width, height;
    float scale;       /* device pixels per logical unit */
    float x, y;        /* in logical units, from the content's top left */
} hal_event;

typedef void (*hal_handler)(void *context, const hal_event *event);

typedef struct hal_platform {
    /* Reads the input on its own, delivering what arrives, and runs the event
       loop until stop is called. A chunk of input is delivered as soon as it
       arrives, and the next is read only after the handler returns. Events
       already on their way may still arrive after stop. Returns false if the
       platform cannot start. Windows still open stay open. */
    bool (*run)(FILE *in, hal_handler handler, void *context);
    void (*stop)(void);

    /* Opens a window with content of width x height logical units, and
       reports its size in pixels with HAL_RESIZED before asking for paint.
       Returns NULL on failure. */
    hal_window *(*window_open)(hud_handle window, hud_str title, double width, double height);
    void (*window_close)(hal_window *window);
    /* Asks for HAL_PAINT. Many requests before it give one paint. */
    void (*window_repaint)(hal_window *window);
    /* Shows pixels, 0xAARRGGBB in rows from the top without padding, at the
       content's top left. */
    void (*window_present)(hal_window *window, const uint32_t *pixels, int width, int height);
} hal_platform;

#endif
