#include "app_private.h"
#include "input.h"

#include <stdlib.h>

static app_window *find(app *a, hud_handle node)
{
    for (size_t i = 0; i < a->window_count; i++)
        if (hud_handle_equal(a->windows[i].node, node))
            return &a->windows[i];
    return NULL;
}

/* Makes the screen match the store: closes windows that are gone, opens new
   ones, and asks for a paint where anything changed. */
static const char *update_windows(app *a)
{
    for (size_t i = 0; i < a->window_count;) {
        if (store_exists(a->store, a->windows[i].node)) {
            i++;
            continue;
        }
        a->platform->window_close(a->windows[i].hal);
        a->windows[i] = a->windows[--a->window_count];
    }

    for (hud_handle node = store_next_root(a->store, HUD_NO_HANDLE); store_exists(a->store, node);
         node = store_next_root(a->store, node)) {
        uint64_t revision = store_revision(a->store, node);
        app_window *w = find(a, node);
        if (w && w->revision != revision) {
            w->revision = revision;
            a->platform->window_repaint(w->hal);
        }
        if (w)
            continue;

        hal_window *hal = a->platform->window_open(node, store_get(a->store, node, HUD_KEY_TITLE)->as.string,
                                                   store_get(a->store, node, HUD_KEY_WIDTH)->as.number,
                                                   store_get(a->store, node, HUD_KEY_HEIGHT)->as.number);
        if (!hal)
            return "cannot open a window";
        if (a->window_count == a->window_capacity) {
            a->window_capacity = a->window_capacity ? a->window_capacity * 2 : 4;
            a->windows = hud_realloc(a->windows, a->window_capacity, sizeof *a->windows);
        }
        a->windows[a->window_count++] = (app_window){.node = node, .hal = hal, .revision = revision};
    }
    return NULL;
}

static void paint(app *a, const app_window *w)
{
    if (w->width <= 0 || w->height <= 0)
        return;
    uint32_t *pixels = app_draw(a, w->node, w->scale, w->width, w->height);
    a->platform->window_present(w->hal, pixels, w->width, w->height);
    free(pixels);
}

static const char *window_event(app *a, const hal_event *event)
{
    static const input_pointer pointer[] = {
        [HAL_POINTER_MOVE] = INPUT_MOVE,
        [HAL_POINTER_LEAVE] = INPUT_LEAVE,
        [HAL_POINTER_DOWN] = INPUT_PRESS,
        [HAL_POINTER_UP] = INPUT_RELEASE,
        [HAL_CAPTURE_LOST] = INPUT_CANCEL,
    };
    app_window *w = find(a, event->window);
    if (!w)
        return NULL;

    switch (event->type) {
    case HAL_RESIZED:
        /* The store holds the logical size, so layout, state.get and
           snapshots agree with the screen. */
        w->width = event->width;
        w->height = event->height;
        w->scale = event->scale;
        store_set(a->store, w->node, HUD_KEY_WIDTH, hud_number(event->width / (double)event->scale));
        store_set(a->store, w->node, HUD_KEY_HEIGHT, hud_number(event->height / (double)event->scale));
        a->platform->window_repaint(w->hal);
        return NULL;
    case HAL_PAINT:
        paint(a, w);
        return NULL;
    case HAL_CLOSE_REQUESTED:
        return app_send(a, session_close_requested(a->session, w->node));
    case HAL_POINTER_MOVE:
    case HAL_POINTER_LEAVE:
    case HAL_POINTER_DOWN:
    case HAL_POINTER_UP:
    case HAL_CAPTURE_LOST: {
        size_t count;
        const hud_placed *placed = layout_arrange(a->layout, a->store, a->text, w->scale, w->node, &count);
        hud_handle clicked = input_pointer_event(a->store, placed, count, pointer[event->type], event->x, event->y);
        return app_send(a, session_click(a->session, clicked));
    }
    default:
        return NULL;
    }
}

static void on_event(void *context, const hal_event *event)
{
    app *a = context;
    if (a->stopping)
        return;

    if (event->type == HAL_INPUT)
        a->error = app_receive(a, event->bytes);
    else if (event->type == HAL_INPUT_ENDED)
        a->error = event->failed ? "cannot read from the host" : NULL;
    else
        a->error = window_event(a, event);

    if (!a->error && event->type != HAL_INPUT_ENDED)
        a->error = update_windows(a);
    if (a->error || event->type == HAL_INPUT_ENDED) {
        a->stopping = true;
        a->platform->stop();
    }
}

const char *app_run_platform(app *a, FILE *in)
{
    if (!a->platform->run(in, on_event, a))
        a->error = "cannot start the platform";
    /* When the input ends, hud closes its windows and exits. */
    for (size_t i = 0; i < a->window_count; i++)
        a->platform->window_close(a->windows[i].hal);
    free(a->windows);
    return a->error;
}
