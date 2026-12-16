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

/* A window shown on screen. */
typedef struct {
    hud_handle node;
    hal_window *hal;
    uint64_t revision; /* when a paint was last asked for */
    int width, height; /* in pixels; 0 until the platform reports them */
    float scale;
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
   0xAARRGGBB, to be released with free(). */
uint32_t *app_draw(app *a, hud_handle window, float scale, int width, int height);

/* app_platform.c */

/* Runs the platform until the input ends or something goes wrong. */
const char *app_run_platform(app *a, FILE *in);

#endif
