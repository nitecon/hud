#include "input.h"
#include "state.h"
#include "store.h"

static bool is_widget(const hud_store *store, hud_handle node)
{
    uint16_t type = store_type(store, node);
    return type >= HUD_WIDGET_TYPES && type < HUD_PRIMITIVE_TYPES;
}

/* Moves the widget through its machine. Returns false, changing nothing, if
   the event is not allowed in its state. */
static bool step(hud_store *store, hud_handle widget, int event)
{
    const hud_value *value = store_get(store, widget, HUD_KEY_WIDGET_STATE);
    int next;
    if (!state_next(&state_widget, value ? (int)value->as.number : WIDGET_NORMAL, event, &next))
        return false;
    store_set(store, widget, HUD_KEY_WIDGET_STATE, next == WIDGET_NORMAL ? hud_none() : hud_number(next));
    return true;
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

/* From the topmost node at x, y upwards, the first that is a widget, or with
   drag_window also one that moves the window. HUD_NO_HANDLE if there is none. */
static hud_handle find(const hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                       bool drag_window)
{
    size_t i = topmost(store, placed, count, x, y);
    if (i == count)
        return HUD_NO_HANDLE;
    for (hud_handle node = placed[i].node; store_exists(store, node); node = store_parent(store, node))
        if (is_widget(store, node) || (drag_window && drags(store, node)))
            return node;
    return HUD_NO_HANDLE;
}

hud_handle input_hit(const hud_store *store, const hud_placed *placed, size_t count, float x, float y, bool *drag)
{
    hud_handle node = find(store, placed, count, x, y, true);
    *drag = store_exists(store, node) && !is_widget(store, node);
    return *drag ? HUD_NO_HANDLE : node;
}

hud_handle input_pointer_event(hud_store *store, const hud_placed *placed, size_t count, input_pointer event,
                               float x, float y)
{
    bool has_position = event == INPUT_MOVE || event == INPUT_PRESS || event == INPUT_RELEASE;
    hud_handle target = has_position ? find(store, placed, count, x, y, false) : HUD_NO_HANDLE;
    hud_handle clicked = HUD_NO_HANDLE;

    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        if (!is_widget(store, node))
            continue;
        const hud_value *disabled = store_get(store, node, HUD_KEY_DISABLED);
        step(store, node, disabled && disabled->as.boolean ? WIDGET_DISABLE : WIDGET_ENABLE);

        if (hud_handle_equal(node, target)) {
            step(store, node, WIDGET_ENTER);
            if (event == INPUT_PRESS)
                step(store, node, WIDGET_PRESS);
            if (event == INPUT_RELEASE && step(store, node, WIDGET_RELEASE))
                clicked = node;
        } else {
            if (event != INPUT_CANCEL)
                step(store, node, WIDGET_LEAVE);
            if (event == INPUT_RELEASE || event == INPUT_CANCEL)
                step(store, node, WIDGET_CANCEL);
        }
    }
    return clicked;
}
