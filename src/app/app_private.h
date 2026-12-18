/* Private to app: what its files share. */
#ifndef HUD_APP_PRIVATE_H
#define HUD_APP_PRIVATE_H

#include "app.h"
#include "hal.h"
#include "image.h"
#include "layout.h"
#include "paint.h"
#include "protocol.h"
#include "session.h"
#include "store.h"
#include "style.h"
#include "text.h"

/* The size last sent in a resized event for a node, in logical units. */
typedef struct {
    hud_handle node;
    float width, height;
    bool dragged; /* the last was sent while a handle was held */
    bool seen;    /* in the paint being checked */
} app_resized;

/* A node's user sizes, under HUD_KEY_USER_SIZE and HUD_KEY_OPEN_USER_SIZE, as they were. */
typedef struct {
    hud_handle node;
    hud_value size, open_size;
} app_size;

/* A section that opens or closes (architecture 7.8): moving from `from`
   at `start` towards open, if `to`, or closed. */
typedef struct {
    hud_handle node;
    float from;
    double start;
    bool to;
} app_move;

/* A section that opens on hover, which the pointer is in, or has left
   while it is open, or which a press in it holds. since: when the pointer
   last came in or left, or that press ended. done: it has been open since
   the pointer came in, so it does not open again before it leaves. */
typedef struct {
    hud_handle node;
    bool inside, pressed, done;
    double since;
} app_hover;

/* A window shown on screen. */
typedef struct {
    hud_handle node;
    hal_window *hal;
    uint64_t revision; /* when a paint was last asked for */
    int width, height; /* in pixels; 0 until the platform reports them */
    float scale;
    hal_cursor cursor; /* the last one asked for */
    /* The section whose handle the user holds, the axis it moves along, and
       how far past its line it was grabbed. dragged: its size changed. */
    hud_handle held;
    int axis;
    float offset;
    bool dragged;
    /* The handle last pressed, and when, for a double click. */
    hud_handle pressed;
    double pressed_at;
    /* The user sizes of the children of the held handle's dock when it was
       pressed, which Escape puts back. */
    app_size *sizes;
    size_t size_count, size_capacity;
    /* A drag of a node with drag: its state, from state_drag, the source,
       where it was pressed and where the pointer is, in logical units, and
       whether the copy key was held at the last pointer event. */
    int drag;
    hud_handle source;
    float press_x, press_y, x, y;
    bool copy;
    /* What a drag from the system has over the window, at x, y: files from
       another program, or the drag handed over from one of these windows. */
    enum { OVER_NOTHING, OVER_FILES, OVER_OWN } over;
    app_resized *resized; /* for each node that asks for resized */
    size_t resized_count, resized_capacity;
    app_move *moves; /* the sections that open or close */
    size_t move_count, move_capacity;
    app_hover *hovers;
    size_t hover_count, hover_capacity;
    /* Whether the pointer is over the window, and where, in logical units. */
    bool pointer_in;
    float pointer_x, pointer_y;
} app_window;

typedef struct {
    FILE *out;
    const hal_platform *platform; /* NULL when headless */
    hud_store *store;
    hud_style *style;
    uint64_t style_revision; /* the style's, when windows were last drawn again for it */
    hud_session *session;
    protocol_input *input;
    hud_layout *layout;
    hud_paint *paint;
    text_engine *text;
    image_library *images;
    app_window *windows;
    size_t window_count, window_capacity;
    /* A drag handed to the system (architecture 7.9), until it ends, and
       its source. */
    bool handed;
    hud_handle handed_source;
    bool theme_asked;  /* the platform was asked for the system's theme */
    bool stopping;     /* the platform was told to stop */
    const char *error; /* why, if something went wrong */
} app;

/* Where a drag would be dropped. */
typedef struct {
    hud_handle target; /* HUD_NO_HANDLE if nothing there accepts it */
    size_t index;      /* the target's in the placed list */
    bool between;      /* the target has drop_between */
    hud_handle before; /* with between: the child it lands before, or HUD_NO_HANDLE for the end */
    hud_rect line;     /* with between: where it lands, without thickness */
} app_drop;

/* app.c */

/* The window's record, or NULL if it is not shown. */
app_window *app_find(app *a, hud_handle node);

/* The kind of what is dragged in the window: HUD_KIND_FILES while files
   from another program are over it, or else its source's, which is the
   handed over drag's while that is over it. Empty if there is none. */
hud_str app_drag_kind(app *a, const app_window *w);

/* Where the window's drag, or the drag from the system over it, at x, y,
   would be dropped, in the placed list of its last layout_arrange. The
   source's own places among its siblings change nothing, so nothing
   accepts it there. */
app_drop app_drop_at(app *a, const app_window *w, const hud_placed *placed, size_t count);

/* The picture of the window's drag for the system: its source's copy, or
   its label, as the window shows them at the pointer, drawn with the
   pointer where the drag was pressed and cut to what is not clear. Sets
   its size, and where the pointer is in it, in pixels. 0 x 0 if there is
   nothing. Release with free(). */
uint32_t *app_drag_picture(app *a, const app_window *w, int *width, int *height, int *x, int *y);

/* Each returns NULL, or a description of what went wrong. */

/* Handles the bytes from the host, answering each complete line. */
const char *app_receive(app *a, hud_str bytes);

/* Writes a line to the host. An empty line writes nothing. */
const char *app_send(app *a, hud_str line);

/* Sends context_changed for each window whose context changed, if it asked
   (architecture 8.3). */
const char *app_send_contexts(app *a);

/* After a change of style, draws every window again, with the system's
   parts of it in the theme in use. */
void app_restyle(app *a);

/* Gives the system's parts of the window, such as its title bar, the theme
   in use. */
void app_window_dark(app *a, hal_window *window);

/* Draws the window at this scale onto an image of width x height pixels,
   0xAARRGGBB with premultiplied alpha, to be released with free(): white,
   or clear for a transparent window. With its drag if one is under way, and
   its sections that open or close as they end if final. Sets *placed and
   *count to the window's nodes as layout_arrange placed them, valid until
   it is next called. */
uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height, bool final,
                   const hud_placed **placed, size_t *count);

/* app_platform.c */

/* Runs the platform until the input ends or something goes wrong. */
const char *app_run_platform(app *a, FILE *in);

#endif
