/* Context (architecture 8.3): the keyboard focus, the pointer, focus.set,
   context.near, and the context in state.get and context_changed. */
#include "session_private.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* At most this many nodes in a reply to context.near. */
enum { MAX_NEAR = 32 };

#define NO_ID ((size_t)-1)

/* The record of the window, made if it has none. Records of windows that
   are gone are dropped. */
static session_window *record(hud_session *s, hud_handle window)
{
    for (size_t i = 0; i < s->window_count;) {
        session_window *w = &s->windows[i];
        if (hud_handle_equal(w->window, window))
            return w;
        if (store_exists(s->store, w->window)) {
            i++;
            continue;
        }
        free(w->reported[0]);
        free(w->reported[1]);
        *w = s->windows[--s->window_count];
    }
    if (s->window_count == s->window_capacity) {
        s->window_capacity = s->window_capacity ? s->window_capacity * 2 : 4;
        s->windows = hud_realloc(s->windows, s->window_capacity, sizeof *s->windows);
    }
    session_window *w = &s->windows[s->window_count++];
    *w = (session_window){.window = window, .lengths = {NO_ID, NO_ID}};
    return w;
}

void session_free_context(hud_session *s)
{
    for (size_t i = 0; i < s->window_count; i++) {
        free(s->windows[i].reported[0]);
        free(s->windows[i].reported[1]);
    }
    free(s->windows);
}

static bool is_true(const hud_store *store, hud_handle node, hud_key key)
{
    const hud_value *value = store_get(store, node, (uint16_t)key);
    return value && value->type == HUD_VALUE_BOOL && value->as.boolean;
}

/* The node with the window's focus, or HUD_NO_HANDLE. */
static hud_handle focus_of(const hud_session *s, hud_handle window)
{
    const hud_value *focus = store_get(s->store, window, HUD_KEY_FOCUS);
    if (!focus || focus->type != HUD_VALUE_HANDLE || !store_exists(s->store, focus->as.handle) ||
        !hud_handle_equal(store_root(s->store, focus->as.handle), window))
        return HUD_NO_HANDLE;
    return focus->as.handle;
}

/* The node under the pointer, or HUD_NO_HANDLE, and whether the pointer is
   over the window at all. */
static hud_handle pointer_of(hud_session *s, hud_handle window, bool *over)
{
    session_window *w = record(s, window);
    *over = w->over;
    return w->over && store_exists(s->store, w->node) ? w->node : HUD_NO_HANDLE;
}

/* The nearest node with an ID at or above the node, short of the window,
   or HUD_NO_HANDLE. */
static hud_handle named(const hud_store *store, hud_handle node)
{
    for (; store_exists(store, node) && store_exists(store, store_parent(store, node));
         node = store_parent(store, node))
        if (store_id(store, node).len)
            return node;
    return HUD_NO_HANDLE;
}

/* Writes {"node", "path"}, and x and y if given, for the node at or above
   which the nearest named one is found. */
static void write_part(hud_session *s, hud_handle node, const float *at)
{
    hud_handle name = named(s->store, node);
    size_t count = 0;
    for (hud_handle up = name; store_exists(s->store, up) && store_exists(s->store, store_parent(s->store, up));
         up = store_parent(s->store, up))
        count += store_id(s->store, up).len > 0;
    hud_str *path = hud_realloc(NULL, count ? count : 1, sizeof *path);
    count = 0;
    for (hud_handle up = name; store_exists(s->store, up) && store_exists(s->store, store_parent(s->store, up));
         up = store_parent(s->store, up))
        if (store_id(s->store, up).len)
            path[count++] = store_id(s->store, up);
    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, count ? hud_string(path[0]) : hud_none());
    protocol_key(s->writer, HUD_STR("path"));
    protocol_strings(s->writer, path, count);
    if (at) {
        protocol_key(s->writer, HUD_STR("x"));
        protocol_value(s->writer, session_size_value(at[0]));
        protocol_key(s->writer, HUD_STR("y"));
        protocol_value(s->writer, session_size_value(at[1]));
    }
    protocol_end_object(s->writer);
    free(path);
}

/* Writes the members of the window's context, with the pointer's position
   if position. */
static void write_members(hud_session *s, hud_handle window, bool position)
{
    protocol_key(s->writer, HUD_STR("active"));
    protocol_value(s->writer, hud_bool(is_true(s->store, window, HUD_KEY_ACTIVE)));
    hud_handle focus = focus_of(s, window);
    protocol_key(s->writer, HUD_STR("focus"));
    if (store_exists(s->store, focus))
        write_part(s, focus, NULL);
    else
        protocol_value(s->writer, hud_none());
    bool over;
    hud_handle pointer = pointer_of(s, window, &over);
    session_window *w = record(s, window);
    float at[2] = {w->x, w->y};
    protocol_key(s->writer, HUD_STR("pointer"));
    if (over)
        write_part(s, pointer, position ? at : NULL);
    else
        protocol_value(s->writer, hud_none());
}

void session_write_context(hud_session *s, hud_handle window, bool all, uint64_t since)
{
    if (!all && store_value_revision(s->store, window, HUD_KEY_FOCUS) <= since &&
        store_value_revision(s->store, window, HUD_KEY_ACTIVE) <= since)
        return;
    protocol_key(s->writer, HUD_STR("context"));
    protocol_begin_object(s->writer);
    write_members(s, window, true);
    protocol_end_object(s->writer);
}

void session_pointer(hud_session *s, hud_handle window, bool over, float x, float y, hud_handle node)
{
    if (!store_exists(s->store, window))
        return;
    session_window *w = record(s, window);
    w->over = over;
    w->x = over ? x : 0;
    w->y = over ? y : 0;
    w->node = over ? node : HUD_NO_HANDLE;
}

/* Whether the ID differs from the one kept, which it then replaces. NO_ID
   is the length kept for none. */
static bool change(char **kept, size_t *kept_len, hud_handle node, const hud_store *store, bool present)
{
    hud_str id = present ? store_id(store, named(store, node)) : (hud_str){"", 0};
    size_t len = present && id.len ? id.len : NO_ID;
    if (len == *kept_len && (len == NO_ID || memcmp(*kept, id.data, len) == 0))
        return false;
    free(*kept);
    *kept = NULL;
    *kept_len = len;
    if (len != NO_ID) {
        *kept = hud_realloc(NULL, len, 1);
        memcpy(*kept, id.data, len);
    }
    return true;
}

hud_str session_context(hud_session *s, hud_handle window)
{
    if (!store_exists(s->store, window) || !is_true(s->store, window, HUD_KEY_ON_CONTEXT_CHANGED))
        return (hud_str){"", 0};
    session_window *w = record(s, window);
    bool active = is_true(s->store, window, HUD_KEY_ACTIVE);
    hud_handle focus = focus_of(s, window);
    bool over;
    hud_handle pointer = pointer_of(s, window, &over);
    bool changed = active != w->active;
    w->active = active;
    /* Both are kept, whichever changed. */
    changed |= change(&w->reported[0], &w->lengths[0], focus, s->store, store_exists(s->store, focus));
    changed |= change(&w->reported[1], &w->lengths[1], pointer, s->store, over);
    if (!changed)
        return (hud_str){"", 0};
    session_begin_event(s, window);
    protocol_key(s->writer, HUD_STR("type"));
    protocol_value(s->writer, hud_string(HUD_STR("context_changed")));
    write_members(s, window, false);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

/* Methods */

bool session_focus_set(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "node", NULL};
    hud_handle window, node;
    if (!session_only_members(s, params, members) ||
        !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window))
        return false;
    if (!protocol_member(params, HUD_STR("node"))) {
        session_path_key(s, HUD_STR("node"));
        return session_fail(s, "required");
    }
    if (!session_node_member(s, params, "node", window, false, &node))
        return false;
    if (store_exists(s->store, node)) {
        const hud_type *type = session_type_of(s->store, node);
        const hud_value *focusable = store_get(s->store, node, HUD_KEY_FOCUSABLE);
        bool can = focusable && focusable->type == HUD_VALUE_BOOL ? focusable->as.boolean : type && type->focusable;
        size_t mark = session_path_key(s, HUD_STR("node"));
        if (!can)
            return session_fail(s, "cannot have the focus");
        if (is_true(s->store, node, HUD_KEY_DISABLED))
            return session_fail(s, "is disabled");
        session_path_pop(s, mark);
    }
    store_set(s->store, window, HUD_KEY_FOCUS, hud_handle_value(node));
    store_set(s->store, window, HUD_KEY_FOCUS_KEYBOARD, hud_none());
    session_write_revision(s, window);
    return true;
}

static bool is_radius(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number >= 0 && v.as.number <= 1000;
}

bool session_context_near(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "radius", NULL};
    hud_handle window;
    hud_value radius = hud_number(50);
    if (!session_only_members(s, params, members) ||
        !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window) ||
        !session_scalar_member(s, params, "radius", false, is_radius, "must be a number from 0 to 1000", &radius))
        return false;
    s->near_request = (session_near){window, (float)radius.as.number};
    s->near_pending = true;
    return true;
}

bool session_near_pending(const hud_session *s, hud_handle *window)
{
    if (s->near_pending)
        *window = s->near_request.window;
    return s->near_pending;
}

/* A node near the pointer: its index in the placed list, its distance and
   its place in the tree. */
typedef struct {
    size_t index;
    float distance;
    size_t order;
} near_node;

static int nearest_first(const void *a, const void *b)
{
    const near_node *x = a, *y = b;
    if (x->distance != y->distance)
        return x->distance < y->distance ? -1 : 1;
    return x->order < y->order ? -1 : x->order > y->order;
}

/* The part of the node's rectangle that its cutting ancestors leave, which
   may be empty: a scroll leaves its view, short of its bars. */
static hud_rect visible(const hud_placed *placed, size_t index)
{
    hud_rect r = placed[index].rect;
    float right = r.x + r.width, bottom = r.y + r.height;
    for (size_t c = placed[index].clip; c != HUD_NO_CLIP; c = placed[c].clip) {
        hud_rect k = placed[c].rect;
        k.width -= placed[c].strip[0];
        k.height -= placed[c].strip[1];
        r.x = r.x > k.x ? r.x : k.x;
        r.y = r.y > k.y ? r.y : k.y;
        right = right < k.x + k.width ? right : k.x + k.width;
        bottom = bottom < k.y + k.height ? bottom : k.y + k.height;
    }
    r.width = right - r.x;
    r.height = bottom - r.y;
    return r;
}

hud_str session_near_reply(hud_session *s, const hud_placed *placed, size_t count)
{
    if (!s->near_pending)
        return (hud_str){"", 0};
    s->near_pending = false;
    hud_handle window = s->near_request.window;
    bool over = store_exists(s->store, window) && record(s, window)->over;
    session_window *w = over ? record(s, window) : NULL;
    near_node *found = hud_realloc(NULL, count ? count : 1, sizeof *found);
    size_t n = 0;
    for (size_t i = 0; over && i < count; i++) {
        if (!store_id(s->store, placed[i].node).len)
            continue;
        hud_rect r = visible(placed, i);
        if (!(r.width > 0 && r.height > 0))
            continue;
        float dx = w->x < r.x ? r.x - w->x : w->x > r.x + r.width ? w->x - (r.x + r.width) : 0;
        float dy = w->y < r.y ? r.y - w->y : w->y > r.y + r.height ? w->y - (r.y + r.height) : 0;
        float distance = sqrtf(dx * dx + dy * dy);
        if (distance <= s->near_request.radius)
            found[n++] = (near_node){i, distance, 0};
    }
    /* Each one's place in the tree, for ties. */
    size_t order = 0;
    for (hud_handle node = store_first_child(s->store, window); n && store_exists(s->store, node); order++) {
        for (size_t k = 0; k < n; k++)
            if (hud_handle_equal(placed[found[k].index].node, node))
                found[k].order = order;
        hud_handle next = store_first_child(s->store, node);
        while (!store_exists(s->store, next) && !hud_handle_equal(node, window)) {
            next = store_next_sibling(s->store, node);
            node = store_parent(s->store, node);
        }
        node = next;
    }
    if (n)
        qsort(found, n, sizeof *found, nearest_first);
    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("nodes"));
    protocol_begin_array(s->writer);
    for (size_t k = 0; k < n && k < MAX_NEAR; k++) {
        protocol_begin_object(s->writer);
        protocol_key(s->writer, HUD_STR("node"));
        protocol_value(s->writer, hud_string(store_id(s->store, placed[found[k].index].node)));
        protocol_key(s->writer, HUD_STR("distance"));
        protocol_value(s->writer, hud_number(round((double)found[k].distance * 100) / 100));
        protocol_end_object(s->writer);
    }
    protocol_end_object(s->writer);
    protocol_end_object(s->writer);
    free(found);
    return protocol_finish(s->writer);
}
