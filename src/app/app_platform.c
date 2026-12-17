#include "app_private.h"
#include "input.h"
#include "state.h"
#include "widgets.h"

#include <stdlib.h>

/* How far, in logical units, the pointer moves with the button down before
   a drag begins. */
#define DRAG_DISTANCE 4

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
        free(a->windows[i].resized);
        free(a->windows[i].sizes);
        a->windows[i] = a->windows[--a->window_count];
    }

    for (hud_handle node = store_next_root(a->store, HUD_NO_HANDLE); store_exists(a->store, node);
         node = store_next_root(a->store, node)) {
        uint64_t revision = store_revision(a->store, node);
        app_window *w = app_find(a, node);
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

/* The window's record of the node in w->resized, or NULL. The search starts
   at *at, where the last one was found, as the nodes come in much the same
   order each time. */
static app_resized *find_resized(app_window *w, hud_handle node, size_t *at)
{
    for (size_t n = 0; n < w->resized_count; n++) {
        size_t k = (*at + n) % w->resized_count;
        if (hud_handle_equal(w->resized[k].node, node)) {
            *at = k + 1;
            return &w->resized[k];
        }
    }
    return NULL;
}

/* After a paint, sends resized for each node in the placed list that asks
   for it and whose size differs from the last sent, or which had one while
   a handle was held that is no longer. A node not seen before only has its
   size kept. */
static const char *send_resized(app *a, app_window *w, const hud_placed *placed, size_t count)
{
    bool asked = store_get(a->store, w->node, HUD_KEY_RESIZED_ASKED) != NULL;
    if (!asked && !w->resized_count)
        return NULL;
    bool dragging = store_exists(a->store, w->held);
    size_t at = 0;
    for (size_t i = 0; asked && i < count; i++) {
        const hud_value *on = store_get(a->store, placed[i].node, HUD_KEY_ON_RESIZED);
        if (!on || !on->as.boolean)
            continue;
        float width = placed[i].rect.width, height = placed[i].rect.height;
        app_resized *r = find_resized(w, placed[i].node, &at);
        if (!r) {
            if (w->resized_count == w->resized_capacity) {
                w->resized_capacity = w->resized_capacity ? w->resized_capacity * 2 : 8;
                w->resized = hud_realloc(w->resized, w->resized_capacity, sizeof *w->resized);
            }
            w->resized[w->resized_count++] = (app_resized){placed[i].node, width, height, false, true};
            continue;
        }
        r->seen = true;
        if (r->width == width && r->height == height && !(r->dragged && !dragging))
            continue;
        r->width = width;
        r->height = height;
        r->dragged = dragging;
        const char *error = app_send(a, session_resized(a->session, placed[i].node, width, height, dragging));
        if (error)
            return error;
    }
    /* Nodes gone, or no longer asking, are forgotten. */
    size_t kept = 0;
    for (size_t k = 0; k < w->resized_count; k++)
        if (w->resized[k].seen) {
            w->resized[kept] = w->resized[k];
            w->resized[kept++].seen = false;
        }
    w->resized_count = kept;
    return NULL;
}

static void show_cursor(app *a, app_window *w, hal_cursor cursor)
{
    if (cursor != w->cursor) {
        w->cursor = cursor;
        a->platform->window_cursor(w->hal, cursor);
    }
}

/* Moves the window's drag through its machine. Cancelling or ending a drag
   removes its picture and its cursor. */
static void step_drag(app *a, app_window *w, int event)
{
    int next;
    if (!state_next(&state_drag, w->drag, event, &next))
        return;
    if (w->drag == DRAG_DRAGGING || next == DRAG_DRAGGING)
        a->platform->window_repaint(w->hal);
    if (w->drag == DRAG_DRAGGING)
        show_cursor(a, w, HAL_CURSOR_ARROW);
    w->drag = next;
}

/* A drag whose source is gone, as the host removed it, is cancelled. */
static void check_source(app *a, app_window *w)
{
    if (!store_exists(a->store, w->source))
        step_drag(a, w, DRAG_CANCEL);
}

static const char *paint(app *a, app_window *w)
{
    check_source(a, w);
    if (w->width <= 0 || w->height <= 0)
        return NULL;
    const hud_placed *placed;
    size_t count;
    uint32_t *pixels = app_draw(a, w->node, w->scale, w->width, w->height, &placed, &count);
    a->platform->window_present(w->hal, pixels, w->width, w->height);
    free(pixels);
    return send_resized(a, w, placed, count);
}

/* Keeps the user sizes of the children of the section's dock. */
static void keep_sizes(app *a, app_window *w, hud_handle section)
{
    w->size_count = 0;
    for (hud_handle node = store_first_child(a->store, store_parent(a->store, section)); store_exists(a->store, node);
         node = store_next_sibling(a->store, node)) {
        if (w->size_count == w->size_capacity) {
            w->size_capacity = w->size_capacity ? w->size_capacity * 2 : 8;
            w->sizes = hud_realloc(w->sizes, w->size_capacity, sizeof *w->sizes);
        }
        const hud_value *size = store_get(a->store, node, HUD_KEY_USER_SIZE);
        w->sizes[w->size_count++] = (app_size){node, size ? *size : hud_none()};
    }
}

/* Follows a drag of a node with drag through a pointer event at x, y. A
   press on a source, though not on a handle, may begin one, which starts
   once the pointer is more than DRAG_DISTANCE from the press, cancelling
   what else the press did. A release while dragging drops it where
   app_drop_at says, if anything there accepts it. */
static const char *follow_drag(app *a, app_window *w, const hal_event *event, const hud_placed *placed,
                               size_t count, hud_handle handle)
{
    w->copy = event->copy;
    if (event->type == HAL_POINTER_DOWN) {
        step_drag(a, w, DRAG_CANCEL); /* in case its end was missed */
        w->source = store_exists(a->store, handle) ? HUD_NO_HANDLE
                                                    : input_drag_source(a->store, placed, count, event->x, event->y);
        w->press_x = w->x = event->x;
        w->press_y = w->y = event->y;
        if (store_exists(a->store, w->source))
            step_drag(a, w, DRAG_PRESS);
        return NULL;
    }
    if (event->type == HAL_POINTER_MOVE && w->drag != DRAG_IDLE) {
        float dx = event->x - w->press_x, dy = event->y - w->press_y;
        w->x = event->x;
        w->y = event->y;
        if (w->drag == DRAG_DRAGGING) {
            a->platform->window_repaint(w->hal);
        } else if (dx * dx + dy * dy > DRAG_DISTANCE * DRAG_DISTANCE) {
            step_drag(a, w, DRAG_START);
            hud_handle active;
            input_pointer_event(a->store, placed, count, INPUT_CANCEL, -1, -1, HUD_NO_HANDLE, &active);
            widgets_pointer(a->store, placed, count, -1, -1, HUD_NO_HANDLE);
        }
        return NULL;
    }
    if (event->type == HAL_POINTER_UP && w->drag == DRAG_DRAGGING) {
        w->x = event->x;
        w->y = event->y;
        app_drop drop = app_drop_at(a, w, placed, count);
        step_drag(a, w, DRAG_RELEASE);
        if (store_exists(a->store, drop.target))
            return app_send(a, session_drop(a->session, drop.target, w->source, drop.between, drop.before, w->copy));
        return NULL;
    }
    step_drag(a, w, event->type == HAL_POINTER_UP ? DRAG_RELEASE : event->type == HAL_CAPTURE_LOST ? DRAG_CANCEL : -1);
    return NULL;
}

/* Applies a pointer event to the window's drag, section handles and
   widgets. While a drag is under way, it alone follows the pointer, showing
   whether it can be dropped there. A held handle is dragged. A second press
   on a handle within 0.4 seconds, without a drag after the first, restores
   its size instead. */
static const char *pointer_event(app *a, app_window *w, const hal_event *event)
{
    static const input_pointer pointer[] = {
        [HAL_POINTER_MOVE] = INPUT_MOVE,
        [HAL_POINTER_LEAVE] = INPUT_LEAVE,
        [HAL_POINTER_DOWN] = INPUT_PRESS,
        [HAL_POINTER_UP] = INPUT_RELEASE,
        [HAL_CAPTURE_LOST] = INPUT_CANCEL,
    };
    size_t count;
    const hud_placed *placed = layout_arrange(a->layout, a->store, a->text, w->scale, w->node, &count);
    /* Leaving and losing the capture have no position. */
    bool at = event->type != HAL_POINTER_LEAVE && event->type != HAL_CAPTURE_LOST;
    float x = at ? event->x : -1, y = at ? event->y : -1, offset = 0;
    int axis = 0;
    hud_handle handle = at ? layout_handle_at(a->layout, x, y, &axis, &offset) : HUD_NO_HANDLE;
    if (event->type == HAL_POINTER_MOVE && store_exists(a->store, w->held) &&
        layout_drag(a->layout, a->store, w->held, (w->axis ? y : x) - w->offset))
        w->dragged = true;

    check_source(a, w);
    const char *error = follow_drag(a, w, event, placed, count, handle);
    if (error || w->drag == DRAG_DRAGGING) {
        if (w->drag == DRAG_DRAGGING) {
            /* Also at the source's own place, where a drop would change nothing. */
            bool accepted = store_exists(a->store, input_drop_target(a->store, placed, count, w->x, w->y, w->source));
            show_cursor(a, w, !accepted ? HAL_CURSOR_NOT_ALLOWED : w->copy ? HAL_CURSOR_COPY : HAL_CURSOR_MOVE);
        }
        return error;
    }

    hud_handle active;
    hud_handle clicked =
        input_pointer_event(a->store, placed, count, pointer[event->type], x, y, handle, &active);
    if (event->type == HAL_POINTER_DOWN && store_exists(a->store, active)) {
        bool twice = hud_handle_equal(active, w->pressed) && !w->dragged && event->time - w->pressed_at <= 0.4;
        if (twice)
            layout_restore(a->layout, a->store, active);
        w->pressed = twice ? HUD_NO_HANDLE : active;
        w->pressed_at = event->time;
        w->held = twice ? HUD_NO_HANDLE : active;
        keep_sizes(a, w, active);
        w->axis = axis;
        w->offset = offset;
        w->dragged = false;
    } else if (event->type == HAL_POINTER_UP || event->type == HAL_CAPTURE_LOST) {
        w->held = HUD_NO_HANDLE;
    }

    /* The cursor stays while a handle is held. */
    hal_cursor cursor = HAL_CURSOR_ARROW;
    if (store_exists(a->store, w->held))
        cursor = w->axis ? HAL_CURSOR_RESIZE_Y : HAL_CURSOR_RESIZE_X;
    else if (store_exists(a->store, active))
        cursor = axis ? HAL_CURSOR_RESIZE_Y : HAL_CURSOR_RESIZE_X;
    show_cursor(a, w, cursor);

    widgets_part part = widgets_pointer(a->store, placed, count, x, y, clicked);
    if (part == WIDGETS_MINIMIZE || part == WIDGETS_MAXIMIZE)
        a->platform->window_control(w->hal, part == WIDGETS_MINIMIZE ? HAL_MINIMIZE : HAL_TOGGLE_MAXIMIZE);
    if (part == WIDGETS_CLOSE)
        return app_send(a, session_close_requested(a->session, w->node));
    return app_send(a, session_click(a->session, clicked));
}

/* Escape cancels a drag, and a handle's drag, putting back the sizes from
   before it. The release that follows does nothing. */
static void escape(app *a, app_window *w)
{
    step_drag(a, w, DRAG_CANCEL);
    if (!store_exists(a->store, w->held))
        return;
    for (size_t i = 0; i < w->size_count; i++)
        store_set(a->store, w->sizes[i].node, HUD_KEY_USER_SIZE, w->sizes[i].size);
    w->held = HUD_NO_HANDLE;
    size_t count;
    const hud_placed *placed = layout_arrange(a->layout, a->store, a->text, w->scale, w->node, &count);
    hud_handle active;
    input_pointer_event(a->store, placed, count, INPUT_CANCEL, -1, -1, HUD_NO_HANDLE, &active);
    show_cursor(a, w, HAL_CURSOR_ARROW);
}

static const char *window_event(app *a, const hal_event *event)
{
    app_window *w = app_find(a, event->window);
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
        return paint(a, w);
    case HAL_CLOSE_REQUESTED:
        return app_send(a, session_close_requested(a->session, w->node));
    case HAL_ESCAPE:
        escape(a, w);
        return NULL;
    case HAL_POINTER_MOVE:
    case HAL_POINTER_LEAVE:
    case HAL_POINTER_DOWN:
    case HAL_POINTER_UP:
    case HAL_CAPTURE_LOST:
        return pointer_event(a, w, event);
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
   content, which a section's handle is. Changes nothing in the store. */
static hal_part on_hit(void *context, hud_handle window, float x, float y)
{
    app *a = context;
    app_window *w = app_find(a, window);
    if (a->stopping || !w)
        return HAL_PART_CONTENT;
    size_t count;
    const hud_placed *placed = layout_arrange(a->layout, a->store, a->text, w->scale, w->node, &count);
    int axis;
    float offset;
    if (store_exists(a->store, layout_handle_at(a->layout, x, y, &axis, &offset)))
        return HAL_PART_CONTENT;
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
    for (size_t i = 0; i < a->window_count; i++) {
        a->platform->window_close(a->windows[i].hal);
        free(a->windows[i].resized);
        free(a->windows[i].sizes);
    }
    free(a->windows);
    return a->error;
}
