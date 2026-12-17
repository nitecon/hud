/* Private to app: what its files share. */
#ifndef HUD_APP_PRIVATE_H
#define HUD_APP_PRIVATE_H

#include "app.h"
#include "hal.h"
#include "layout.h"
#include "paint.h"
#include "protocol.h"
#include "session.h"
#include "store.h"
#include "text.h"

/* The size last sent in a resized event for a node, in logical units. */
typedef struct {
    hud_handle node;
    float width, height;
    bool dragged; /* the last was sent while a handle was held */
    bool seen;    /* in the paint being checked */
} app_resized;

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
    app_resized *resized; /* for each node that asks for resized */
    size_t resized_count, resized_capacity;
} app_window;

typedef struct {
    FILE *out;
    const hal_platform *platform; /* NULL when headless */
    hud_store *store;
    hud_session *session;
    protocol_input *input;
    hud_layout *layout;
    hud_paint *paint;
    text_engine *text;
    app_window *windows;
    size_t window_count, window_capacity;
    bool stopping;     /* the platform was told to stop */
    const char *error; /* why, if something went wrong */
} app;

/* app.c */

/* Each returns NULL, or a description of what went wrong. */

/* Handles the bytes from the host, answering each complete line. */
const char *app_receive(app *a, hud_str bytes);

/* Writes a line to the host. An empty line writes nothing. */
const char *app_send(app *a, hud_str line);

/* Draws the window at this scale onto a white image of width x height pixels,
   0xAARRGGBB, to be released with free(). Sets *placed and *count to the
   window's nodes as layout_arrange placed them, valid until it is next
   called. */
uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height, const hud_placed **placed,
                   size_t *count);

/* app_platform.c */

/* Runs the platform until the input ends or something goes wrong. */
const char *app_run_platform(app *a, FILE *in);

#endif
