#include "input.h"
#include "state.h"
#include "store.h"

static bool is_widget(const hud_store *store, hud_handle node)
{
    uint16_t type = store_type(store, node);
    return type >= HUD_WIDGET_TYPES && type < HUD_PRIMITIVE_TYPES;
}

static int state_of(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value ? (int)value->as.number : WIDGET_NORMAL;
}

/* Moves the node's state, kept under key, through the widget machine.
   Returns false, changing nothing, if the event is not allowed in its state. */
static bool step(hud_store *store, hud_handle node, uint16_t key, int event)
{
    int next;
    if (!state_next(&state_widget, state_of(store, node, key), event, &next))
        return false;
    store_set(store, node, key, next == WIDGET_NORMAL ? hud_none() : hud_number(next));
    return true;
}

/* Applies a pointer event to the state kept under key, for the node the
   event goes to or another. Returns true if it was pressed and released
   over. */
static bool follow(hud_store *store, hud_handle node, uint16_t key, bool target, input_pointer event)
{
    if (target) {
        step(store, node, key, WIDGET_ENTER);
        if (event == INPUT_PRESS)
            step(store, node, key, WIDGET_PRESS);
        return event == INPUT_RELEASE && step(store, node, key, WIDGET_RELEASE);
    }
    if (event != INPUT_CANCEL)
        step(store, node, key, WIDGET_LEAVE);
    if (event == INPUT_RELEASE || event == INPUT_CANCEL)
        step(store, node, key, WIDGET_CANCEL);
    return false;
}

static bool inside(hud_rect r, float x, float y)
{
    return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

/* True if x, y is within the node's rounded outline. */
static bool inside_outline(const hud_store *store, hud_placed p, float x, float y)
{
    if (!inside(p.rect, x, y))
        return false;
    const hud_value *value = store_get(store, p.node, HUD_KEY_RADIUS);
    float half = (p.rect.width < p.rect.height ? p.rect.width : p.rect.height) / 2;
    float radius = value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : 0;
    if (radius > half)
        radius = half;
    float left = p.rect.x + radius, right = p.rect.x + p.rect.width - radius;
    float top = p.rect.y + radius, bottom = p.rect.y + p.rect.height - radius;
    float dx = x < left ? left - x : x > right ? x - right : 0;
    float dy = y < top ? top - y : y > bottom ? y - bottom : 0;
    return dx * dx + dy * dy <= radius * radius;
}

/* The index of the topmost node at x, y, or count if there is none. A node
   counts only where its cutting ancestors leave it visible. */
static size_t topmost(const hud_store *store, const hud_placed *placed, size_t count, float x, float y)
{
    for (size_t i = count; i-- > 0;) {
        if (!inside(placed[i].rect, x, y))
            continue;
        size_t clip = placed[i].clip;
        while (clip != HUD_NO_CLIP && inside_outline(store, placed[clip], x, y))
            clip = placed[clip].clip;
        if (clip == HUD_NO_CLIP)
            return i;
    }
    return count;
}

static bool drags(const hud_store *store, hud_handle node)
{
    const hud_value *value = store_get(store, node, HUD_KEY_DRAG_WINDOW);
    return value && value->type == HUD_VALUE_BOOL && value->as.boolean;
}

static bool is_source(const hud_store *store, hud_handle node)
{
    return store_get(store, node, HUD_KEY_DRAG) != NULL;
}

/* From the topmost node at x, y upwards, the first that is a widget, or with
   drag_window also one that can be dragged or moves the window. HUD_NO_HANDLE
   if there is none. */
static hud_handle find(const hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                       bool drag_window)
{
    size_t i = topmost(store, placed, count, x, y);
    if (i == count)
        return HUD_NO_HANDLE;
    for (hud_handle node = placed[i].node; store_exists(store, node); node = store_parent(store, node))
        if (is_widget(store, node) || (drag_window && (is_source(store, node) || drags(store, node))))
            return node;
    return HUD_NO_HANDLE;
}

hud_handle input_hit(const hud_store *store, const hud_placed *placed, size_t count, float x, float y, bool *drag)
{
    hud_handle node = find(store, placed, count, x, y, true);
    *drag = store_exists(store, node) && !is_widget(store, node) && !is_source(store, node);
    return is_widget(store, node) ? node : HUD_NO_HANDLE;
}

hud_handle input_drag_source(const hud_store *store, const hud_placed *placed, size_t count, float x, float y)
{
    size_t i = topmost(store, placed, count, x, y);
    for (hud_handle node = i < count ? placed[i].node : HUD_NO_HANDLE; store_exists(store, node);
         node = store_parent(store, node))
        if (is_source(store, node))
            return node;
    return HUD_NO_HANDLE;
}

/* Whether the list of kinds under HUD_KEY_DROP has the kind. */
static bool accepts(const hud_value *kinds, hud_str kind)
{
    if (!kinds || kinds->type != HUD_VALUE_STRING)
        return false;
    hud_str list = kinds->as.string;
    for (size_t at = 0, end = 0; end < list.len; at = ++end) {
        while (end < list.len && list.data[end])
            end++;
        if (hud_str_equal((hud_str){list.data + at, end - at}, kind))
            return true;
    }
    return false;
}

hud_handle input_drop_target(const hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                             hud_handle source)
{
    const hud_value *kind = store_get(store, source, HUD_KEY_DRAG);
    size_t i = topmost(store, placed, count, x, y);
    if (!kind || kind->type != HUD_VALUE_STRING || i == count)
        return HUD_NO_HANDLE;
    /* Up to the source, if the pointer is within it, and on from there. */
    hud_handle node = placed[i].node;
    for (hud_handle up = node; store_exists(store, up); up = store_parent(store, up))
        if (hud_handle_equal(up, source))
            node = store_parent(store, source);
    for (; store_exists(store, node); node = store_parent(store, node))
        if (accepts(store_get(store, node, HUD_KEY_DROP), kind->as.string))
            return node;
    return HUD_NO_HANDLE;
}

hud_handle input_pointer_event(hud_store *store, const hud_placed *placed, size_t count, input_pointer event,
                               float x, float y, hud_handle handle, hud_handle *active)
{
    /* What is pressed decides where the event may go. */
    hud_handle held = HUD_NO_HANDLE;
    bool widget_held = false;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        if (state_of(store, node, HUD_KEY_HANDLE_STATE) == WIDGET_PRESSED)
            held = node;
        if (is_widget(store, node) && state_of(store, node, HUD_KEY_WIDGET_STATE) == WIDGET_PRESSED)
            widget_held = true;
    }
    bool has_position = event == INPUT_MOVE || event == INPUT_PRESS || event == INPUT_RELEASE;
    if (!has_position || widget_held || (store_exists(store, held) && !hud_handle_equal(handle, held)))
        handle = HUD_NO_HANDLE;
    hud_handle target = has_position && !store_exists(store, held) && !store_exists(store, handle)
                            ? find(store, placed, count, x, y, false)
                            : HUD_NO_HANDLE;
    hud_handle clicked = HUD_NO_HANDLE;

    *active = HUD_NO_HANDLE;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        bool on_handle = hud_handle_equal(node, handle);
        if (on_handle || store_get(store, node, HUD_KEY_HANDLE_STATE))
            follow(store, node, HUD_KEY_HANDLE_STATE, on_handle, event);
        if (store_get(store, node, HUD_KEY_HANDLE_STATE))
            *active = node;
        if (!is_widget(store, node))
            continue;
        const hud_value *disabled = store_get(store, node, HUD_KEY_DISABLED);
        step(store, node, HUD_KEY_WIDGET_STATE, disabled && disabled->as.boolean ? WIDGET_DISABLE : WIDGET_ENABLE);
        if (follow(store, node, HUD_KEY_WIDGET_STATE, hud_handle_equal(node, target), event))
            clicked = node;
    }
    return clicked;
}
