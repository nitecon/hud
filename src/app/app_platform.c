#include "app_private.h"
#include "input.h"
#include "widgets.h"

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
                                                   store_get(a->store, node, HUD_KEY_HEIGHT)->as.number,
                                                   !store_get(a->store, node, HUD_KEY_TITLE_BAR));
        if (!hal)
            return "cannot open a window";
        /* The view keeps space for the system's buttons. */
        if (a->platform->buttons_width > 0 && store_get(a->store, node, HUD_KEY_TITLE_BAR))
            store_set(a->store, node, HUD_KEY_SYSTEM_BUTTONS, hud_number(a->platform->buttons_width));
        if (a->window_count == a->window_capacity) {
            a->window_capacity = a->window_capacity ? a->window_capacity * 2 : 4;
            a->windows = hud_realloc(a->windows, a->window_capacity, sizeof *a->windows);
        }
        a->windows[a->window_count++] =
            (app_window){.node = node, .hal = hal, .revision = store_revision(a->store, node)};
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
        store_set(a->store, w->node, HUD_KEY_MAXIMIZED, event->maximized ? hud_bool(true) : hud_none());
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
        /* Leaving and losing the capture have no position. */
        bool at = event->type != HAL_POINTER_LEAVE && event->type != HAL_CAPTURE_LOST;
        widgets_part part = widgets_pointer(a->store, placed, count, at ? event->x : -1, at ? event->y : -1, clicked);
        if (part == WIDGETS_MINIMIZE || part == WIDGETS_MAXIMIZE)
            a->platform->window_control(w->hal, part == WIDGETS_MINIMIZE ? HAL_MINIMIZE : HAL_TOGGLE_MAXIMIZE);
        if (part == WIDGETS_CLOSE)
            return app_send(a, session_close_requested(a->session, w->node));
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

/* What the window has at x, y: a part that moves it, its maximize button, or
   content. Changes nothing in the store. */
static hal_part on_hit(void *context, hud_handle window, float x, float y)
{
    app *a = context;
    app_window *w = find(a, window);
    if (a->stopping || !w)
        return HAL_PART_CONTENT;
    size_t count;
    const hud_placed *placed = layout_arrange(a->layout, a->store, a->text, w->scale, w->node, &count);
    bool drag;
    hud_handle widget = input_hit(a->store, placed, count, x, y, &drag);
    for (size_t i = 0; i < count; i++)
        if (hud_handle_equal(placed[i].node, widget) &&
            widgets_part_at(a->store, placed[i], x, y) == WIDGETS_MAXIMIZE)
            return HAL_PART_MAXIMIZE;
    return drag ? HAL_PART_DRAG : HAL_PART_CONTENT;
}

const char *app_run_platform(app *a, FILE *in)
{
    if (!a->platform->run(in, on_event, on_hit, a))
        a->error = "cannot start the platform";
    /* When the input ends, hud closes its windows and exits. */
    for (size_t i = 0; i < a->window_count; i++)
        a->platform->window_close(a->windows[i].hal);
    free(a->windows);
    return a->error;
}
