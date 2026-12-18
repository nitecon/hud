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

/* Where a node's content shows: its rectangle, less a scroll's bars. */
static hud_rect view_of(hud_placed p)
{
    float width = p.rect.width - p.strip[0], height = p.rect.height - p.strip[1];
    return (hud_rect){p.rect.x, p.rect.y, width > 0 ? width : 0, height > 0 ? height : 0};
}

/* True if x, y is within the node's rounded outline. */
static bool inside_outline(hud_placed p, float x, float y)
{
    if (!inside(p.rect, x, y))
        return false;
    float half = (p.rect.width < p.rect.height ? p.rect.width : p.rect.height) / 2;
    float radius = p.radius;
    if (radius > half)
        radius = half;
    float left = p.rect.x + radius, right = p.rect.x + p.rect.width - radius;
    float top = p.rect.y + radius, bottom = p.rect.y + p.rect.height - radius;
    float dx = x < left ? left - x : x > right ? x - right : 0;
    float dy = y < top ? top - y : y > bottom ? y - bottom : 0;
    return dx * dx + dy * dy <= radius * radius;
}

/* The index of the topmost node at x, y, or count if there is none. A node
   counts only where its cutting ancestors leave it visible, within their
   outlines and, for a scroll, its view. */
static size_t topmost(const hud_placed *placed, size_t count, float x, float y)
{
    for (size_t i = count; i-- > 0;) {
        if (!inside(placed[i].rect, x, y))
            continue;
        size_t clip = placed[i].clip;
        while (clip != HUD_NO_CLIP && inside_outline(placed[clip], x, y) && inside(view_of(placed[clip]), x, y))
            clip = placed[clip].clip;
        if (clip == HUD_NO_CLIP)
            return i;
    }
    return count;
}

/* The index of the parent of node k in the list, by the rule for what is at
   x, y: only where x, y is within the parent's own rectangle, so a tab's
   page is not in its title, for example. A parent of the node's own type
   that x, y is not in, as a tree item is to the items in it, which are
   placed below it, is passed over to its parent, by the same rule. count
   if there is none. Parents come before what is in them in the list. */
static size_t parent_at(const hud_store *store, const hud_placed *placed, size_t count, size_t k, float x, float y)
{
    uint16_t type = store_type(store, placed[k].node);
    hud_handle parent = store_parent(store, placed[k].node);
    for (;;) {
        while (k > 0 && !hud_handle_equal(placed[k].node, parent))
            k--;
        if (!hud_handle_equal(placed[k].node, parent))
            return count;
        if (inside(placed[k].rect, x, y))
            return k;
        if (store_type(store, parent) != type)
            return count;
        parent = store_parent(store, parent);
    }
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
    for (size_t i = topmost(placed, count, x, y); i < count; i = parent_at(store, placed, count, i, x, y)) {
        hud_handle node = placed[i].node;
        if (is_widget(store, node) || (drag_window && (is_source(store, node) || drags(store, node))))
            return node;
    }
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
    for (size_t i = topmost(placed, count, x, y); i < count; i = parent_at(store, placed, count, i, x, y))
        if (is_source(store, placed[i].node))
            return placed[i].node;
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
                             hud_str kind, hud_handle source)
{
    size_t i = topmost(placed, count, x, y);
    if (!kind.len || i == count)
        return HUD_NO_HANDLE;
    /* Past the source, if the pointer is within it. */
    bool past = true;
    for (hud_handle node = placed[i].node; store_exists(store, node); node = store_parent(store, node))
        if (hud_handle_equal(node, source))
            past = false;
    for (; i < count; i = parent_at(store, placed, count, i, x, y)) {
        if (hud_handle_equal(placed[i].node, source))
            past = true;
        else if (past && accepts(store_get(store, placed[i].node, HUD_KEY_DROP), kind))
            return placed[i].node;
    }
    return HUD_NO_HANDLE;
}

/* A scroll's position along the axis, within its range. */
static float position(const hud_store *store, hud_placed p, int axis)
{
    const hud_value *value = store_get(store, p.node, (uint16_t)(HUD_KEY_SCROLL_X + axis));
    float at = value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : 0;
    return at < 0 ? 0 : at > p.range[axis] ? p.range[axis] : at;
}

/* Moves a scroll along the axis to `to`, kept within its range. Returns
   false, changing nothing, if it is already there. Positions are always
   kept as numbers, also 0, so state.get can report a change back to 0. */
static bool move_to(hud_store *store, hud_placed p, int axis, float to)
{
    to = to < 0 ? 0 : to > p.range[axis] ? p.range[axis] : to;
    if (to == position(store, p, axis))
        return false;
    store_set(store, p.node, (uint16_t)(HUD_KEY_SCROLL_X + axis), hud_number(to));
    return true;
}

/* What a press or a move does on the bar of scroll p, whose state under key
   it has just followed: a press on the thumb grabs it, and one elsewhere on
   the bar moves the content one length of the scroll's view towards the
   pointer.
   A move while the thumb is held moves the content as far as the thumb
   goes. Releasing it lets go. */
static void use_bar(hud_store *store, hud_placed p, hud_bar bar, uint16_t key, input_pointer event, float x,
                    float y)
{
    float along = bar.axis ? y : x;
    bool held = state_of(store, p.node, key) == WIDGET_PRESSED;
    if (!held) {
        store_set(store, p.node, HUD_KEY_BAR_GRAB, hud_none());
        return;
    }
    if (event == INPUT_PRESS && bar.over) {
        if (along >= bar.thumb && along < bar.thumb + bar.thumb_length) {
            store_set(store, p.node, HUD_KEY_BAR_GRAB, hud_number(along - bar.thumb));
            return;
        }
        hud_rect view = view_of(p);
        float page = bar.axis ? view.height : view.width;
        move_to(store, p, bar.axis, position(store, p, bar.axis) + (along < bar.thumb ? -page : page));
        return;
    }
    const hud_value *grab = store_get(store, p.node, HUD_KEY_BAR_GRAB);
    float room = bar.length - bar.thumb_length;
    if (event == INPUT_MOVE && grab && grab->type == HUD_VALUE_NUMBER && room > 0)
        move_to(store, p, bar.axis,
                (along - (float)grab->as.number - bar.start) / room * p.range[bar.axis]);
}

/* The node's index in the list, or count. */
static size_t index_of(const hud_placed *placed, size_t count, hud_handle node)
{
    size_t i = 0;
    while (i < count && !hud_handle_equal(placed[i].node, node))
        i++;
    return i;
}

static void set_focus(hud_store *store, hud_handle window, hud_handle node, bool keyboard)
{
    store_set(store, window, HUD_KEY_FOCUS, hud_handle_value(node));
    store_set(store, window, HUD_KEY_FOCUS_KEYBOARD, keyboard ? hud_bool(true) : hud_none());
}

/* A press at x, y gives the focus to the nearest focusable node at or
   above the topmost node there, if there is one. */
static void press_focus(hud_store *store, const hud_placed *placed, size_t count, float x, float y)
{
    for (size_t i = topmost(placed, count, x, y); i < count; i = parent_at(store, placed, count, i, x, y)) {
        if (placed[i].focusable) {
            set_focus(store, store_root(store, placed[i].node), placed[i].node, false);
            return;
        }
    }
}

hud_handle input_pointer_event(hud_store *store, const hud_placed *placed, size_t count, input_pointer event,
                               float x, float y, hud_handle handle, hud_bar bar, hud_handle *active)
{
    /* What is pressed decides where the event may go. */
    hud_handle held = HUD_NO_HANDLE;
    bool widget_held = false, bar_held = false;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        if (state_of(store, node, HUD_KEY_HANDLE_STATE) == WIDGET_PRESSED)
            held = node;
        if (is_widget(store, node) && state_of(store, node, HUD_KEY_WIDGET_STATE) == WIDGET_PRESSED)
            widget_held = true;
        if (state_of(store, node, HUD_KEY_BAR_STATE_X) == WIDGET_PRESSED ||
            state_of(store, node, HUD_KEY_BAR_STATE_Y) == WIDGET_PRESSED)
            bar_held = true;
    }
    bool has_position = event == INPUT_MOVE || event == INPUT_PRESS || event == INPUT_RELEASE;
    if (!has_position || widget_held || bar_held || (store_exists(store, held) && !hud_handle_equal(handle, held)))
        handle = HUD_NO_HANDLE;
    /* A handle wins over a bar, and a bar over the content beneath it. */
    bool on_bar = has_position && bar.over && !widget_held && !store_exists(store, held) &&
                  !store_exists(store, handle);
    hud_handle target = has_position && !store_exists(store, held) && !store_exists(store, handle) && !on_bar &&
                                !bar_held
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
        for (int a = 0; a < 2; a++) {
            uint16_t key = (uint16_t)(HUD_KEY_BAR_STATE_X + a);
            bool mine = hud_handle_equal(node, bar.node) && bar.axis == a;
            if (!(mine && on_bar) && !store_get(store, node, key))
                continue;
            follow(store, node, key, mine && on_bar, event);
            if (mine)
                use_bar(store, placed[i], bar, key, event, x, y);
            else if (!store_get(store, node, key))
                store_set(store, node, HUD_KEY_BAR_GRAB, hud_none());
        }
        if (!is_widget(store, node))
            continue;
        const hud_value *disabled = store_get(store, node, HUD_KEY_DISABLED);
        step(store, node, HUD_KEY_WIDGET_STATE, disabled && disabled->as.boolean ? WIDGET_DISABLE : WIDGET_ENABLE);
        if (follow(store, node, HUD_KEY_WIDGET_STATE, hud_handle_equal(node, target), event))
            clicked = node;
    }
    if (event == INPUT_PRESS && !widget_held && !bar_held && !store_exists(store, held) && !on_bar &&
        !store_exists(store, handle))
        press_focus(store, placed, count, x, y);
    return clicked;
}

hud_handle input_topmost(const hud_placed *placed, size_t count, float x, float y)
{
    size_t i = topmost(placed, count, x, y);
    return i < count ? placed[i].node : HUD_NO_HANDLE;
}

/* The next node in the window's tree, depth first, or HUD_NO_HANDLE after
   the last. */
static hud_handle next_in_tree(const hud_store *store, hud_handle window, hud_handle node)
{
    hud_handle next = store_first_child(store, node);
    while (!store_exists(store, next) && !hud_handle_equal(node, window)) {
        next = store_next_sibling(store, node);
        node = store_parent(store, node);
    }
    return next;
}

/* Moves scroll p's position along the axis just enough that the stretch
   from start to end shows in its view, the start if both cannot. Returns
   how far it moved. */
static float bring_into_view(hud_store *store, hud_placed p, int axis, float start, float end)
{
    hud_rect view = view_of(p);
    float from = axis ? view.y : view.x, length = axis ? view.height : view.width;
    float by = 0;
    if (end > from + length)
        by = end - (from + length);
    if (start - by < from)
        by = start - from;
    float was = position(store, p, axis);
    move_to(store, p, axis, was + by);
    return position(store, p, axis) - was;
}

void input_show(hud_store *store, const hud_placed *placed, size_t count, hud_handle node)
{
    size_t index = index_of(placed, count, node);
    if (index == count)
        return;
    hud_rect r = placed[index].rect;
    for (hud_handle up = store_parent(store, placed[index].node); store_exists(store, up);
         up = store_parent(store, up)) {
        size_t k = index_of(placed, count, up);
        if (k == count)
            continue;
        for (int a = 0; a < 2; a++) {
            if (placed[k].range[a] <= 0)
                continue;
            float moved = bring_into_view(store, placed[k], a, a ? r.y : r.x, a ? r.y + r.height : r.x + r.width);
            if (a)
                r.y -= moved;
            else
                r.x -= moved;
        }
    }
}

bool input_tab(hud_store *store, const hud_placed *placed, size_t count, hud_handle window, bool back)
{
    const hud_value *focus = store_get(store, window, HUD_KEY_FOCUS);
    hud_handle current = focus && focus->type == HUD_VALUE_HANDLE ? focus->as.handle : HUD_NO_HANDLE;
    /* In the order of the tree: the first and last focusable nodes, and
       those just before and after the focus. */
    size_t first = count, last = count, before = count, after = count;
    bool passed = false;
    for (hud_handle node = store_first_child(store, window); store_exists(store, node);
         node = next_in_tree(store, window, node)) {
        if (hud_handle_equal(node, current)) {
            passed = true;
            continue;
        }
        size_t k = index_of(placed, count, node);
        if (k == count || !placed[k].focusable)
            continue;
        if (first == count)
            first = k;
        last = k;
        if (!passed)
            before = k;
        else if (after == count)
            after = k;
    }
    size_t to = back ? (passed && before < count ? before : last) : (passed && after < count ? after : first);
    if (to == count) {
        /* Only the focus itself, if it can still have it. */
        to = index_of(placed, count, current);
        if (to == count || !placed[to].focusable)
            return false;
    }
    set_focus(store, window, placed[to].node, true);
    input_show(store, placed, count, placed[to].node);
    return true;
}

hud_handle input_activate(const hud_store *store, const hud_placed *placed, size_t count, hud_handle window)
{
    const hud_value *focus = store_get(store, window, HUD_KEY_FOCUS);
    hud_handle node = focus && focus->type == HUD_VALUE_HANDLE ? focus->as.handle : HUD_NO_HANDLE;
    size_t k = index_of(placed, count, node);
    if (k == count || !placed[k].focusable || !is_widget(store, node))
        return HUD_NO_HANDLE;
    for (size_t i = 0; i < count; i++)
        if (state_of(store, placed[i].node, HUD_KEY_WIDGET_STATE) == WIDGET_PRESSED ||
            state_of(store, placed[i].node, HUD_KEY_HANDLE_STATE) == WIDGET_PRESSED ||
            state_of(store, placed[i].node, HUD_KEY_BAR_STATE_X) == WIDGET_PRESSED ||
            state_of(store, placed[i].node, HUD_KEY_BAR_STATE_Y) == WIDGET_PRESSED)
            return HUD_NO_HANDLE;
    return node;
}

bool input_scroll(hud_store *store, const hud_placed *placed, size_t count, float x, float y, float dx, float dy,
                  hud_bar bar)
{
    float delta[2] = {dx, dy};
    size_t i = topmost(placed, count, x, y);
    /* Over a bar, the wheel moves its own scroll, along the bar. */
    if (bar.over && store_exists(store, bar.node)) {
        if (bar.axis == 0 && dx == 0) {
            delta[0] = dy;
            delta[1] = 0;
        }
        i = count;
        for (size_t k = 0; k < count && i == count; k++)
            if (hud_handle_equal(placed[k].node, bar.node))
                i = k;
    }
    bool moved = false;
    for (int a = 0; a < 2 && i < count; a++) {
        if (delta[a] == 0)
            continue;
        /* From the node upwards, the first scroll that can move that way. */
        size_t k = i;
        for (hud_handle node = placed[i].node; store_exists(store, node); node = store_parent(store, node)) {
            while (k > 0 && !hud_handle_equal(placed[k].node, node))
                k--;
            if (!hud_handle_equal(placed[k].node, node))
                break;
            /* A widget's range moves only over its bar, as a tabs node's
               strip. */
            if (!bar.over && is_widget(store, node))
                continue;
            if (move_to(store, placed[k], a, position(store, placed[k], a) + delta[a])) {
                moved = true;
                break;
            }
            if (bar.over)
                break;
        }
    }
    return moved;
}
