#include "animation.h"
#include "app_private.h"
#include "input.h"
#include "state.h"
#include "widgets.h"

#include <float.h>
#include <stdlib.h>

/* How far, in logical units, the pointer moves with the button down before
   a drag begins. */
#define DRAG_DISTANCE 4

/* In seconds: how long a section takes to open or close, and how long the
   pointer stays in or away from one that opens on hover before it does. */
#define OPEN_TIME 0.16
#define HOVER_OPEN 0.25
#define HOVER_CLOSE 0.35

/* No scroll bar, for pointer events away from any. */
static const hud_bar no_bar = {.node = {0, 0}};

static void free_window(app_window *w)
{
    free(w->resized);
    free(w->sizes);
    free(w->moves);
    free(w->hovers);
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
        free_window(&a->windows[i]);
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
                                                   !store_get(a->store, node, HUD_KEY_TITLE_BAR),
                                                   store_get(a->store, node, HUD_KEY_TRANSPARENT) != NULL);
        if (!hal)
            return "cannot open a window";
        app_window_dark(a, hal);
        /* The view keeps space for the system's buttons, which a transparent
           window does not have. */
        if (a->platform->buttons_width > 0 && store_get(a->store, node, HUD_KEY_TITLE_BAR) &&
            !store_get(a->store, node, HUD_KEY_TRANSPARENT))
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
   removes its picture and its cursor, and a drag that starts ends a double
   press. */
static void step_drag(app *a, app_window *w, int event)
{
    int next;
    if (!state_next(&state_drag, w->drag, event, &next))
        return;
    if (w->drag == DRAG_DRAGGING || next == DRAG_DRAGGING)
        a->platform->window_repaint(w->hal);
    if (w->drag == DRAG_DRAGGING)
        show_cursor(a, w, HAL_CURSOR_ARROW);
    if (next == DRAG_DRAGGING)
        w->pressed = HUD_NO_HANDLE;
    w->drag = next;
}

/* A drag whose source is gone, as the host removed it, is cancelled. */
static void check_source(app *a, app_window *w)
{
    if (!store_exists(a->store, w->source))
        step_drag(a, w, DRAG_CANCEL);
}

/* Sections that open (architecture 7.8) */

static bool is_open(const hud_store *store, hud_handle node)
{
    const hud_value *open = store_get(store, node, HUD_KEY_OPEN);
    return open && open->type == HUD_VALUE_BOOL && open->as.boolean;
}

static bool is(const hud_store *store, hud_handle node, hud_key key, double value)
{
    const hud_value *v = store_get(store, node, (uint16_t)key);
    return v && v->type == HUD_VALUE_NUMBER && v->as.number == value;
}

static bool inside(hud_rect r, float x, float y)
{
    return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

/* Opens or closes a section for the user, and tells the host. It moves
   there, unless the user asked for less animation. */
static const char *set_open(app *a, hud_handle node, bool open)
{
    if (is_open(a->store, node) == open)
        return NULL;
    store_set(a->store, node, HUD_KEY_OPEN, hud_bool(open));
    if (a->platform->reduce_motion())
        store_set(a->store, node, HUD_KEY_OPENING, hud_none());
    else
        layout_opened(a->store, node, !open);
    return app_send(a, session_open_changed(a->session, node, open));
}

/* Opens or closes an item for the user, as set_open does, and with it
   closes the other items single closes, each telling the host. */
static const char *open_item(app *a, hud_handle item, bool open)
{
    const char *error = set_open(a, item, open);
    for (hud_handle other = widgets_single(a->store, item); !error && store_exists(a->store, other);
         other = widgets_single(a->store, item))
        error = set_open(a, other, false);
    return error;
}

static app_move *find_move(app_window *w, hud_handle node)
{
    for (size_t i = 0; i < w->move_count; i++)
        if (hud_handle_equal(w->moves[i].node, node))
            return &w->moves[i];
    return NULL;
}

/* Moves the window's moving sections on to the time, from where they were
   when their way last changed. Those that arrive, are gone or no longer
   move are left still. */
static void step_moves(app *a, app_window *w, double time)
{
    size_t kept = 0;
    for (size_t i = 0; i < w->move_count; i++) {
        app_move m = w->moves[i];
        const hud_value *opening = store_get(a->store, m.node, HUD_KEY_OPENING);
        if (!opening || opening->type != HUD_VALUE_NUMBER)
            continue;
        bool to = is_open(a->store, m.node);
        if (to != m.to) {
            m = (app_move){m.node, (float)opening->as.number, time, to};
        }
        if (time - m.start >= OPEN_TIME) {
            store_set(a->store, m.node, HUD_KEY_OPENING, hud_none());
            continue;
        }
        store_set(a->store, m.node, HUD_KEY_OPENING,
                  hud_number(animation_ease_out(m.from, to ? 1 : 0, time - m.start, OPEN_TIME)));
        w->moves[kept++] = m;
    }
    w->move_count = kept;
}

/* Starts moving, at the time, the sections of the window's last
   arrangement that have begun to open or close: at once to where they go
   if the user asked for less animation, which returns true. */
static bool start_moves(app *a, app_window *w, const hud_placed *placed, double time)
{
    size_t count;
    const size_t *openings = layout_openings(a->layout, &count);
    bool jumped = false;
    for (size_t k = 0; k < count; k++) {
        hud_handle node = placed[openings[k]].node;
        const hud_value *opening = store_get(a->store, node, HUD_KEY_OPENING);
        if (!opening || find_move(w, node))
            continue;
        if (a->platform->reduce_motion()) {
            store_set(a->store, node, HUD_KEY_OPENING, hud_none());
            jumped = true;
            continue;
        }
        if (w->move_count == w->move_capacity) {
            w->move_capacity = w->move_capacity ? w->move_capacity * 2 : 4;
            w->moves = hud_realloc(w->moves, w->move_capacity, sizeof *w->moves);
        }
        w->moves[w->move_count++] = (app_move){node, (float)opening->as.number, time, is_open(a->store, node)};
    }
    return jumped;
}

static app_hover *find_hover(app_window *w, hud_handle node)
{
    for (size_t i = 0; i < w->hover_count; i++)
        if (hud_handle_equal(w->hovers[i].node, node))
            return &w->hovers[i];
    return NULL;
}

/* Follows the pointer, or files from another program, over the sections of
   the last arrangement that open on hover. It is in one within what shows
   of it, on its handle, or holding that. handle: the section whose handle
   is at the pointer. */
static void follow_hover(app *a, app_window *w, const hal_event *event, const hud_placed *placed, hud_handle handle)
{
    size_t count;
    const size_t *openings = layout_openings(a->layout, &count);
    bool at = event->type != HAL_POINTER_LEAVE && event->type != HAL_CAPTURE_LOST && event->type != HAL_DRAG_LEAVE;
    for (size_t k = 0; k < count; k++) {
        hud_handle node = placed[openings[k]].node;
        if (!is(a->store, node, HUD_KEY_OPEN_ON, HUD_OPEN_ON_HOVER))
            continue;
        bool in = (at && inside(placed[openings[k]].rect, event->x, event->y)) || hud_handle_equal(handle, node) ||
                  hud_handle_equal(w->held, node);
        app_hover *h = find_hover(w, node);
        if (!h && !in)
            continue;
        if (!h) {
            if (w->hover_count == w->hover_capacity) {
                w->hover_capacity = w->hover_capacity ? w->hover_capacity * 2 : 4;
                w->hovers = hud_realloc(w->hovers, w->hover_capacity, sizeof *w->hovers);
            }
            h = &w->hovers[w->hover_count++];
            *h = (app_hover){.node = node, .since = event->time};
        }
        if (event->type != HAL_CAPTURE_LOST && h->inside != in) {
            h->inside = in;
            h->done = h->done && in;
            h->since = event->time;
        }
        if (event->type == HAL_POINTER_DOWN) {
            h->pressed = in;
        } else if ((event->type == HAL_POINTER_UP || event->type == HAL_CAPTURE_LOST) && h->pressed) {
            h->pressed = false;
            h->since = event->time;
        }
    }
}

/* At the time, opens a section that opens on hover once the pointer has
   been in it for HOVER_OPEN, and closes one the pointer left HOVER_CLOSE
   ago, unless a press in it holds it. Forgets those it has no more to do
   for. Lowers *wake to when it next has something to do, if earlier. */
static const char *decide_hover(app *a, app_window *w, double time, double *wake)
{
    const char *error = NULL;
    size_t kept = 0;
    for (size_t i = 0; i < w->hover_count; i++) {
        app_hover h = w->hovers[i];
        if (!store_get(a->store, h.node, HUD_KEY_OPEN_SIZE) || !is(a->store, h.node, HUD_KEY_OPEN_ON, HUD_OPEN_ON_HOVER))
            continue;
        bool open = is_open(a->store, h.node);
        h.done = h.done || (h.inside && open);
        if (h.inside && !h.done) {
            if (time - h.since < HOVER_OPEN) {
                *wake = h.since + HOVER_OPEN < *wake ? h.since + HOVER_OPEN : *wake;
            } else if (!error) {
                error = set_open(a, h.node, true);
                h.done = true;
            }
        } else if (!h.inside && !h.pressed) {
            if (!open)
                continue;
            if (time - h.since >= HOVER_CLOSE) {
                if (!error)
                    error = set_open(a, h.node, false);
                continue;
            }
            *wake = h.since + HOVER_CLOSE < *wake ? h.since + HOVER_CLOSE : *wake;
        }
        w->hovers[kept++] = h;
    }
    w->hover_count = kept;
    return error;
}

/* Closes the open overlays of the last arrangement, or with a pointer at
   x, y, those it is not in or on the handle of. */
static const char *close_overlays(app *a, const hud_placed *placed, bool all, float x, float y, hud_handle handle)
{
    size_t count;
    const size_t *openings = layout_openings(a->layout, &count);
    const char *error = NULL;
    for (size_t k = 0; k < count && !error; k++) {
        hud_placed p = placed[openings[k]];
        if (is(a->store, p.node, HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY) &&
            (all || !(inside(p.rect, x, y) || hud_handle_equal(handle, p.node))))
            error = set_open(a, p.node, false);
    }
    return error;
}

/* Asks for a paint when the window next has something to do: at the next
   frame while a section moves, or else at the time `wake`, from `now`, if
   there is one. */
static void schedule(app *a, app_window *w, double now, double wake)
{
    if (w->move_count)
        a->platform->window_wake(w->hal, 0);
    else if (wake < DBL_MAX)
        a->platform->window_wake(w->hal, wake > now ? wake - now : 0);
}

/* Tells session where the pointer is over the window, and what is
   topmost there in the placed list. */
static void tell_pointer(app *a, const app_window *w, const hud_placed *placed, size_t count)
{
    bool over = w->pointer_in && w->width > 0 && w->pointer_x >= 0 && w->pointer_y >= 0 &&
                w->pointer_x < (float)w->width / w->scale && w->pointer_y < (float)w->height / w->scale;
    hud_handle node = over ? input_topmost(placed, count, w->pointer_x, w->pointer_y) : HUD_NO_HANDLE;
    session_pointer(a->session, w->node, over, w->pointer_x, w->pointer_y, node);
}

/* Paints the window at the time: moves its sections on, and starts those
   that begin to open or close. */
static const char *paint(app *a, app_window *w, double time)
{
    check_source(a, w);
    double wake = DBL_MAX;
    const char *error = decide_hover(a, w, time, &wake);
    step_moves(a, w, time);
    if (!error && w->width > 0 && w->height > 0) {
        const hud_placed *placed;
        size_t count;
        uint32_t *pixels = app_draw(a, w->node, w->scale, w->width, w->height, false, &placed, &count);
        a->platform->window_present(w->hal, pixels, w->width, w->height);
        free(pixels);
        if (start_moves(a, w, placed, time))
            a->platform->window_repaint(w->hal);
        error = send_resized(a, w, placed, count);
        /* What is under the pointer may have moved. */
        tell_pointer(a, w, placed, count);
    }
    /* What changed while painting is shown, so it asks for no other paint. */
    w->revision = store_revision(a->store, w->node);
    schedule(a, w, time, wake);
    return error;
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
        const hud_value *open_size = store_get(a->store, node, HUD_KEY_OPEN_USER_SIZE);
        w->sizes[w->size_count++] = (app_size){node, size ? *size : hud_none(), open_size ? *open_size : hud_none()};
    }
}

/* The paths of the files the source drags to other programs, from the list
   under HUD_KEY_DRAG_FILES, valid until the store changes. Release with
   free(). */
static hud_str *drag_files(app *a, hud_handle source, size_t *count)
{
    const hud_value *list = store_get(a->store, source, HUD_KEY_DRAG_FILES);
    hud_str text = list && list->type == HUD_VALUE_STRING ? list->as.string : (hud_str){"", 0};
    hud_str *paths = hud_realloc(NULL, text.len + 1, sizeof *paths);
    *count = 0;
    for (size_t at = 0, end = 0; end < text.len; at = ++end) {
        while (text.data[end])
            end++;
        paths[(*count)++] = (hud_str){text.data + at, end - at};
    }
    return paths;
}

/* Hands the window's drag to the system, which runs it from now on, with
   its picture and the files it offers other programs. The window's own drag
   ends, but its source stays faded until the system's ends. */
static void hand_over(app *a, app_window *w)
{
    int width, height, x, y;
    uint32_t *pixels = app_drag_picture(a, w, &width, &height, &x, &y);
    size_t count;
    hud_str *paths = drag_files(a, w->source, &count);
    a->handed = true;
    a->handed_source = w->source;
    step_drag(a, w, DRAG_CANCEL);
    a->platform->drag_start(w->hal, paths, count, pixels, width, height, x, y);
    free(paths);
    free(pixels);
}

/* Follows a drag of a node with drag through a pointer event at x, y. A
   press on a source, though not on a handle, may begin one, which starts
   once the pointer is more than DRAG_DISTANCE from the press, cancelling
   what else the press did. A release while dragging drops it where
   app_drop_at says, if anything there accepts it. A press on a handle or a
   scroll bar, `claimed`, begins none. A drag with files is
   handed to the system as it starts, as GNOME on Wayland only carries one
   to other programs that begins over its own window. Any other is handed
   over once the pointer leaves the window's content. Neither is while the
   system already has one. */
static const char *follow_drag(app *a, app_window *w, const hal_event *event, const hud_placed *placed,
                               size_t count, bool claimed)
{
    w->copy = event->copy;
    if (event->type == HAL_POINTER_DOWN) {
        step_drag(a, w, DRAG_CANCEL); /* in case its end was missed */
        w->source = claimed ? HUD_NO_HANDLE : input_drag_source(a->store, placed, count, event->x, event->y);
        w->press_x = w->x = event->x;
        w->press_y = w->y = event->y;
        if (store_exists(a->store, w->source))
            step_drag(a, w, DRAG_PRESS);
        return NULL;
    }
    bool left = event->type == HAL_POINTER_LEAVE ||
                (event->type == HAL_POINTER_MOVE && w->width > 0 &&
                 !(event->x >= 0 && event->y >= 0 && event->x < (float)w->width / w->scale &&
                   event->y < (float)w->height / w->scale));
    if (w->drag == DRAG_DRAGGING && left && !a->handed) {
        hand_over(a, w);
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
            input_pointer_event(a->store, placed, count, INPUT_CANCEL, -1, -1, HUD_NO_HANDLE, no_bar, &active);
            widgets_pointer(a->store, a->style, placed, count, -1, -1, HUD_NO_HANDLE);
            if (store_get(a->store, w->source, HUD_KEY_DRAG_FILES) && !a->handed)
                hand_over(a, w);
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

/* Applies a pointer event to the window's sections that open on hover, drag,
   section handles and widgets. While a drag is under way, it alone follows
   the pointer, showing whether it can be dropped there. A held handle is
   dragged. A second press on the same handle or widget within 0.4 seconds,
   without a drag after the first, is a double press: on a handle it
   restores the size instead, and on a widget it does what widgets_double
   says, after what the press itself does. A press, after what else it does,
   closes the open overlays it is not in. */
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
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    /* The pointer is back, so a drag from the system whose end was missed
       has gone. */
    if (w->over != OVER_NOTHING) {
        w->over = OVER_NOTHING;
        a->platform->window_repaint(w->hal);
    }
    /* Leaving and losing the capture have no position. */
    bool at = event->type != HAL_POINTER_LEAVE && event->type != HAL_CAPTURE_LOST;
    float x = at ? event->x : -1, y = at ? event->y : -1, offset = 0;
    int axis = 0;
    hud_handle handle = at ? layout_handle_at(a->layout, x, y, &axis, &offset) : HUD_NO_HANDLE;
    hud_bar bar = at ? layout_bar_at(a->layout, x, y) : no_bar;
    if (event->type == HAL_POINTER_MOVE && store_exists(a->store, w->held) &&
        layout_drag(a->layout, a->store, w->held, (w->axis ? y : x) - w->offset))
        w->dragged = true;

    follow_hover(a, w, event, placed, handle);
    check_source(a, w);
    bool handed = a->handed;
    const char *error = follow_drag(a, w, event, placed, count, store_exists(a->store, handle) || bar.over);
    if (error || a->handed != handed)
        return error;
    if (w->drag == DRAG_DRAGGING) {
        /* Also at the source's own place, where a drop would change nothing. */
        bool accepted = store_exists(
            a->store, input_drop_target(a->store, placed, count, w->x, w->y, app_drag_kind(a, w), w->source));
        show_cursor(a, w, !accepted ? HAL_CURSOR_NOT_ALLOWED : w->copy ? HAL_CURSOR_COPY : HAL_CURSOR_MOVE);
        return NULL;
    }

    hud_handle active;
    hud_handle clicked =
        input_pointer_event(a->store, placed, count, pointer[event->type], x, y, handle, bar, &active);
    bool twice = false;
    hud_handle hit = HUD_NO_HANDLE;
    if (event->type == HAL_POINTER_DOWN) {
        bool drag;
        hit = store_exists(a->store, active) ? active
              : bar.over                     ? HUD_NO_HANDLE
                                             : input_hit(a->store, placed, count, x, y, &drag);
        twice = store_exists(a->store, hit) && hud_handle_equal(hit, w->pressed) && !w->dragged &&
                event->time - w->pressed_at <= 0.4;
        w->pressed = twice ? HUD_NO_HANDLE : hit;
        w->pressed_at = event->time;
        w->dragged = false;
    }
    if (event->type == HAL_POINTER_DOWN && store_exists(a->store, active)) {
        if (twice)
            layout_restore(a->layout, a->store, active);
        w->held = twice ? HUD_NO_HANDLE : active;
        keep_sizes(a, w, active);
        w->axis = axis;
        w->offset = offset;
    } else if (event->type == HAL_POINTER_UP || event->type == HAL_CAPTURE_LOST) {
        w->held = HUD_NO_HANDLE;
    }
    if (event->type == HAL_POINTER_DOWN && (error = close_overlays(a, placed, false, x, y, handle)) != NULL)
        return error;

    /* The cursor stays while a handle is held. */
    hal_cursor cursor = HAL_CURSOR_ARROW;
    if (store_exists(a->store, w->held))
        cursor = w->axis ? HAL_CURSOR_RESIZE_Y : HAL_CURSOR_RESIZE_X;
    else if (store_exists(a->store, active))
        cursor = axis ? HAL_CURSOR_RESIZE_Y : HAL_CURSOR_RESIZE_X;
    show_cursor(a, w, cursor);

    widgets_part part = widgets_pointer(a->store, a->style, placed, count, x, y, clicked);
    hud_handle target = clicked;
    if (twice && !store_exists(a->store, active)) {
        part = widgets_double(a->store, hit);
        target = hit;
    }
    if (part == WIDGETS_ACTIVATE)
        return app_send(a, session_activated(a->session, widgets_control(a->store, target), target));
    if (part == WIDGETS_MINIMIZE || part == WIDGETS_MAXIMIZE)
        a->platform->window_control(w->hal, part == WIDGETS_MINIMIZE ? HAL_MINIMIZE : HAL_TOGGLE_MAXIMIZE);
    if (part == WIDGETS_CLOSE)
        return app_send(a, session_close_requested(a->session, w->node));
    if (part == WIDGETS_SELECT)
        return app_send(a, session_selected(a->session, widgets_control(a->store, clicked)));
    if (part == WIDGETS_CLOSE_TAB)
        return app_send(a, session_close(a->session, clicked));
    if (part == WIDGETS_OPEN)
        return open_item(a, target, !is_open(a->store, target));
    return app_send(a, session_click(a->session, clicked));
}

/* Moves the scroll a wheel or trackpad is over (architecture 7.10). What is
   under the pointer then moved, so hover follows as if the pointer had
   moved there. The change to the store asks for the paint. */
static const char *scroll_event(app *a, app_window *w, const hal_event *event)
{
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    if (!input_scroll(a->store, placed, count, event->x, event->y, event->dx, event->dy,
                      layout_wheel_at(a->layout, event->x, event->y)))
        return NULL;
    hal_event move = *event;
    move.type = HAL_POINTER_MOVE;
    move.copy = w->copy;
    return pointer_event(a, w, &move);
}

/* Follows a drag from the system over the window (architecture 7.9):
   files from another program, or the drag handed over from one of these
   windows, which counts by its source's kind. Where it is, the target is
   marked as for a drag, sections that open on hover follow it, and the
   cursor tells the platform whether it can be dropped. When it comes in,
   the window's own drag and press end, and nothing stays hovered. A drop
   on a target is sent to the host: files are copied, and the handed over
   drag is moved or copied as the copy key says. */
static const char *drag_event(app *a, app_window *w, const hal_event *event)
{
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    bool over = event->type != HAL_DRAG_LEAVE;
    if (over && w->over == OVER_NOTHING) {
        step_drag(a, w, DRAG_CANCEL);
        w->held = HUD_NO_HANDLE;
        hud_handle active;
        input_pointer_event(a->store, placed, count, INPUT_CANCEL, -1, -1, HUD_NO_HANDLE, no_bar, &active);
        input_pointer_event(a->store, placed, count, INPUT_LEAVE, -1, -1, HUD_NO_HANDLE, no_bar, &active);
        widgets_pointer(a->store, a->style, placed, count, -1, -1, HUD_NO_HANDLE);
    }
    follow_hover(a, w, event, placed, HUD_NO_HANDLE);
    a->platform->window_repaint(w->hal);
    w->over = !over ? OVER_NOTHING : event->own ? OVER_OWN : OVER_FILES;
    w->x = event->x;
    w->y = event->y;
    app_drop drop = {.target = HUD_NO_HANDLE};
    if (over)
        drop = app_drop_at(a, w, placed, count);
    bool accepted = store_exists(a->store, drop.target);
    if (event->type == HAL_DRAG_MOVE) {
        bool move = event->own && !event->copy;
        show_cursor(a, w, !accepted ? HAL_CURSOR_NOT_ALLOWED : move ? HAL_CURSOR_MOVE : HAL_CURSOR_COPY);
        return NULL;
    }
    bool own = w->over == OVER_OWN;
    w->over = OVER_NOTHING;
    show_cursor(a, w, HAL_CURSOR_ARROW);
    if (!accepted)
        return NULL;
    if (own)
        return app_send(a, session_drop(a->session, drop.target, a->handed_source, drop.between, drop.before,
                                        event->copy));
    return app_send(a, session_drop_files(a->session, drop.target, drop.between, drop.before, event->paths,
                                          event->path_count));
}

/* The drag handed to the system ended, so the windows it was over, and the
   one it came from, return to rest. */
static void drag_ended(app *a, hud_handle window)
{
    a->handed = false;
    a->handed_source = HUD_NO_HANDLE;
    for (size_t i = 0; i < a->window_count; i++) {
        app_window *w = &a->windows[i];
        if (w->over != OVER_OWN && !hud_handle_equal(w->node, window))
            continue;
        if (w->over == OVER_OWN) {
            w->over = OVER_NOTHING;
            show_cursor(a, w, HAL_CURSOR_ARROW);
        }
        a->platform->window_repaint(w->hal);
    }
}

/* Escape cancels a drag, and a handle's drag, putting back the sizes from
   before it. The release that follows does nothing. Without either, it
   closes the open overlays. */
static const char *escape(app *a, app_window *w)
{
    bool cancels = w->drag == DRAG_DRAGGING || store_exists(a->store, w->held);
    step_drag(a, w, DRAG_CANCEL);
    size_t count;
    if (!cancels) {
        const hud_placed *placed =
            layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
        return close_overlays(a, placed, true, 0, 0, HUD_NO_HANDLE);
    }
    if (!store_exists(a->store, w->held))
        return NULL;
    for (size_t i = 0; i < w->size_count; i++) {
        store_set(a->store, w->sizes[i].node, HUD_KEY_USER_SIZE, w->sizes[i].size);
        store_set(a->store, w->sizes[i].node, HUD_KEY_OPEN_USER_SIZE, w->sizes[i].open_size);
    }
    w->held = HUD_NO_HANDLE;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    hud_handle active;
    input_pointer_event(a->store, placed, count, INPUT_CANCEL, -1, -1, HUD_NO_HANDLE, no_bar, &active);
    show_cursor(a, w, HAL_CURSOR_ARROW);
    return NULL;
}

/* Tab moves the window's keyboard focus, Enter or Space clicks the button
   that has it (architecture 8.3), and the other keys do what widgets_key
   says to the control that has it (architecture 7.11). A selection moved
   by a key is scrolled into view. */
static const char *key_event(app *a, app_window *w, const hal_event *event)
{
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    if (event->key == HAL_KEY_TAB) {
        input_tab(a->store, placed, count, w->node, event->shift);
        return NULL;
    }
    hud_handle focus = input_activate(a->store, placed, count, w->node);
    static const struct {
        hal_key key;
        widgets_key_code code;
    } keys[] = {{HAL_KEY_LEFT, WIDGETS_KEY_LEFT}, {HAL_KEY_RIGHT, WIDGETS_KEY_RIGHT}, {HAL_KEY_UP, WIDGETS_KEY_UP},
                {HAL_KEY_DOWN, WIDGETS_KEY_DOWN}, {HAL_KEY_HOME, WIDGETS_KEY_HOME},   {HAL_KEY_END, WIDGETS_KEY_END},
                {HAL_KEY_ENTER, WIDGETS_KEY_ENTER}, {HAL_KEY_SPACE, WIDGETS_KEY_SPACE}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (event->key != keys[i].key)
            continue;
        hud_handle item;
        widgets_part part = widgets_key(a->store, focus, keys[i].code, &item);
        if (part == WIDGETS_SELECT) {
            input_show(a->store, placed, count, item);
            return app_send(a, session_selected(a->session, focus));
        }
        if (part == WIDGETS_OPEN)
            return open_item(a, item, !is_open(a->store, item));
        if (part == WIDGETS_ACTIVATE)
            return app_send(a, session_activated(a->session, focus, item));
        if (event->key == HAL_KEY_ENTER || event->key == HAL_KEY_SPACE)
            return app_send(a, session_click(a->session, focus));
    }
    return NULL;
}

/* A middle press closes the tab there, if it may be closed (architecture
   7.11). */
static const char *middle_event(app *a, app_window *w, const hal_event *event)
{
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    bool drag;
    hud_handle node = input_hit(a->store, placed, count, event->x, event->y, &drag);
    if (widgets_middle(a->store, node) == WIDGETS_CLOSE_TAB)
        return app_send(a, session_close(a->session, node));
    return NULL;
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
        return paint(a, w, event->time);
    case HAL_CLOSE_REQUESTED:
        return app_send(a, session_close_requested(a->session, w->node));
    case HAL_ESCAPE:
        return escape(a, w);
    case HAL_KEY:
        return key_event(a, w, event);
    case HAL_POINTER_MIDDLE:
        return middle_event(a, w, event);
    case HAL_ACTIVE:
        store_set(a->store, w->node, HUD_KEY_ACTIVE, hud_bool(event->active));
        return NULL;
    case HAL_POINTER_MOVE:
    case HAL_POINTER_LEAVE:
    case HAL_POINTER_DOWN:
    case HAL_POINTER_UP:
    case HAL_CAPTURE_LOST:
    case HAL_SCROLL:
    case HAL_DRAG_MOVE:
    case HAL_DRAG_LEAVE:
    case HAL_DRAG_DROP: {
        bool drag = event->type == HAL_DRAG_MOVE || event->type == HAL_DRAG_LEAVE || event->type == HAL_DRAG_DROP;
        double wake = DBL_MAX;
        const char *error = drag                          ? drag_event(a, w, event)
                            : event->type == HAL_SCROLL ? scroll_event(a, w, event)
                                                        : pointer_event(a, w, event);
        if (!drag && event->type != HAL_CAPTURE_LOST) {
            w->pointer_in = event->type != HAL_POINTER_LEAVE;
            w->pointer_x = event->x;
            w->pointer_y = event->y;
            size_t count;
            const hud_placed *placed =
                layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
            tell_pointer(a, w, placed, count);
        }
        if (!error)
            error = decide_hover(a, w, event->time, &wake);
        schedule(a, w, event->time, wake);
        return error;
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

    /* The system's theme comes first, before any message is handled, and
       before there are windows or a host to tell. */
    if (!a->theme_asked) {
        a->theme_asked = true;
        session_system_theme(a->session, a->platform->dark());
    }
    if (event->type == HAL_INPUT)
        a->error = app_receive(a, event->bytes);
    else if (event->type == HAL_INPUT_ENDED)
        a->error = event->failed ? "cannot read from the host" : NULL;
    else if (event->type == HAL_DRAG_ENDED)
        drag_ended(a, event->window);
    else if (event->type == HAL_THEME_CHANGED) {
        a->error = app_send(a, session_system_theme(a->session, a->platform->dark()));
        app_restyle(a);
    } else
        a->error = window_event(a, event);
    if (!a->error)
        a->error = app_send_contexts(a);

    if (!a->error && event->type != HAL_INPUT_ENDED)
        a->error = update_windows(a);
    if (a->error || event->type == HAL_INPUT_ENDED) {
        a->stopping = true;
        a->platform->stop();
    }
}

/* What the window has at x, y: a part that moves it, its maximize button, or
   content, which a section's handle and a scroll's bar are. Changes nothing
   in the store, but arranging keeps scroll positions in range. */
static hal_part on_hit(void *context, hud_handle window, float x, float y)
{
    app *a = context;
    app_window *w = app_find(a, window);
    if (a->stopping || !w)
        return HAL_PART_CONTENT;
    size_t count;
    const hud_placed *placed =
        layout_arrange(a->layout, a->store, a->style, a->text, a->images, w->scale, w->node, false, &count);
    int axis;
    float offset;
    if (store_exists(a->store, layout_handle_at(a->layout, x, y, &axis, &offset)) || layout_bar_at(a->layout, x, y).over)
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
        free_window(&a->windows[i]);
    }
    free(a->windows);
    return a->error;
}
