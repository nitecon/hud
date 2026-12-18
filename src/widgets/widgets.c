#include "widgets.h"
#include "widgets_types.h"
#include "primitives.h"
#include "state.h"
#include "store.h"
#include "style.h"

static const hud_type *const types[] = {
    &widgets_button_type,
    &widgets_window_buttons_type,
    &widgets_tabs_type,
    &widgets_tab_type,
};

/* window_buttons: three parts of PART_WIDTH by HEIGHT, as on Windows, each
   with a symbol SYMBOL across in its middle. The close symbol is a glyph of
   CLOSE_SIZE, which is about as wide, and sits CLOSE_RAISE too low in its
   line. */
#define PART_WIDTH 46
#define HEIGHT 32
#define SYMBOL 10
#define CLOSE_SIZE 24
#define CLOSE_RAISE 1.5f
#define CLOSE_HOVER 0xC42B1CFFu
#define CLOSE_PRESSED 0xC42B1CE6u
#define CLOSE_SYMBOL 0xFFFFFFFFu
#define HOVER_ALPHA 0x1Au
#define PRESSED_ALPHA 0x33u

/* Kept under HUD_KEY_WIDGET_PART: the part, with this flag while pressed. */
#define PRESSED_PART 4

/* A tab's icon and close mark are ICON square, and its parts are kept as
   window_buttons' are. */
#define ICON 16
#define CLOSE_MARK "hud.close"
enum { TAB_TITLE = 1, TAB_CLOSE_MARK };

const hud_type *widgets_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *widgets_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

static int number(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_NUMBER ? (int)value->as.number : 0;
}

static bool is_true(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_BOOL && value->as.boolean;
}

static hud_str string_of(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_STRING ? value->as.string : (hud_str){"", 0};
}

/* A tab's padding or gap, from its style, or its type's default. */
static float spacing(const hud_style *style, const hud_store *store, hud_handle node, uint16_t key)
{
    hud_value value = style_get(style, store, &widgets_tab_type, node, key);
    return value.type == HUD_VALUE_NUMBER ? (float)value.as.number : (float)HUD_DEFAULT_SPACING;
}

/* For window_buttons in a window whose buttons the system draws, the width
   they take. Otherwise 0. */
static float system_buttons(const hud_store *store, hud_handle node)
{
    if (store_type(store, node) != widgets_window_buttons_type.id)
        return 0;
    const hud_value *value = store_get(store, store_root(store, node), HUD_KEY_SYSTEM_BUTTONS);
    return value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : 0;
}

/* The size of a tab's title, with its padding. */
static void measure_tab(const hud_store *store, const hud_style *style, struct text_engine *engine, hud_handle node,
                        float *width, float *height)
{
    float padding = spacing(style, store, node, HUD_KEY_PADDING), gap = spacing(style, store, node, HUD_KEY_GAP);
    hud_str title = string_of(store, node, HUD_KEY_TITLE);
    float w, h, parts = 0;
    primitives_measure_text(engine, title, &w, &h);
    if (!title.len)
        w = 0;
    else
        parts++;
    if (string_of(store, node, HUD_KEY_IMAGE).len) {
        w += ICON;
        parts++;
    }
    if (is_true(store, node, HUD_KEY_CLOSABLE)) {
        w += ICON;
        parts++;
    }
    *width = w + (parts > 1 ? gap * (parts - 1) : 0) + 2 * padding;
    *height = (h > ICON ? h : ICON) + 2 * padding;
}

void widgets_measure(const hud_store *store, const hud_style *style, struct text_engine *engine, hud_handle node,
                     float *width, float *height)
{
    if (store_type(store, node) == widgets_tab_type.id) {
        measure_tab(store, style, engine, node, width, height);
        return;
    }
    bool buttons = store_type(store, node) == widgets_window_buttons_type.id;
    float system = system_buttons(store, node);
    *width = system > 0 ? system : buttons ? 3 * PART_WIDTH : 0;
    *height = buttons ? HEIGHT : 0;
}

bool widgets_at_start(const hud_store *store, hud_handle node)
{
    return system_buttons(store, node) > 0;
}

widgets_part widgets_part_at(const hud_store *store, hud_placed placed, float x, float y)
{
    hud_rect r = placed.rect;
    if (store_type(store, placed.node) != widgets_window_buttons_type.id || system_buttons(store, placed.node) > 0 ||
        !(x >= r.x && y >= r.y) || !(x < r.x + r.width && y < r.y + r.height))
        return WIDGETS_NO_PART;
    int part = (int)((x - r.x) * 3 / r.width);
    return (widgets_part)(WIDGETS_MINIMIZE + (part < 2 ? part : 2));
}

/* The part of a tab at x, y, within its place: its close mark, from the
   mark's left to its right edge, if it is closable, or else its title.
   0 outside it. */
static int tab_part_at(const hud_store *store, const hud_style *style, hud_placed placed, float x, float y)
{
    hud_rect r = placed.rect;
    if (!(x >= r.x && y >= r.y) || !(x < r.x + r.width && y < r.y + r.height))
        return 0;
    float mark = r.x + r.width - spacing(style, store, placed.node, HUD_KEY_PADDING) - ICON;
    return is_true(store, placed.node, HUD_KEY_CLOSABLE) && x >= mark ? TAB_CLOSE_MARK : TAB_TITLE;
}

/* Selects the item in its control. Returns false if it was selected. */
static bool select_item(hud_store *store, hud_handle control, hud_handle item)
{
    const hud_value *selected = store_get(store, control, HUD_KEY_SELECTED);
    if (selected && selected->type == HUD_VALUE_HANDLE && hud_handle_equal(selected->as.handle, item))
        return false;
    store_set(store, control, HUD_KEY_SELECTED, hud_handle_value(item));
    return true;
}

widgets_part widgets_pointer(hud_store *store, const hud_style *style, const hud_placed *placed, size_t count,
                             float x, float y, hud_handle clicked)
{
    widgets_part result = WIDGETS_NO_PART;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        bool buttons = store_type(store, node) == widgets_window_buttons_type.id && system_buttons(store, node) == 0;
        bool tab = store_type(store, node) == widgets_tab_type.id;
        if (!buttons && !tab)
            continue;
        int kept = number(store, node, HUD_KEY_WIDGET_PART), state = number(store, node, HUD_KEY_WIDGET_STATE);
        int at = buttons ? (int)widgets_part_at(store, placed[i], x, y) : tab_part_at(store, style, placed[i], x, y);
        int part = 0;
        /* A press keeps the part it began on, and is a click only if it
           ends there too. */
        if (hud_handle_equal(node, clicked) && kept == (at | PRESSED_PART)) {
            if (buttons)
                result = (widgets_part)at;
            else if (at == TAB_CLOSE_MARK)
                result = WIDGETS_CLOSE_TAB;
            else if (select_item(store, store_parent(store, node), node))
                result = WIDGETS_SELECT;
        }
        if (state == WIDGET_PRESSED)
            part = kept & PRESSED_PART ? kept : at | PRESSED_PART;
        else if (state == WIDGET_HOVERED)
            part = at;
        store_set(store, node, HUD_KEY_WIDGET_PART, part ? hud_number(part) : hud_none());
    }
    return result;
}

widgets_part widgets_middle(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == widgets_tab_type.id && is_true(store, node, HUD_KEY_CLOSABLE) &&
                   !is_true(store, node, HUD_KEY_DISABLED)
               ? WIDGETS_CLOSE_TAB
               : WIDGETS_NO_PART;
}

bool widgets_select(hud_store *store, hud_handle node, widgets_move move)
{
    if (store_type(store, node) != widgets_tabs_type.id)
        return false;
    const hud_value *selected = store_get(store, node, HUD_KEY_SELECTED);
    hud_handle current = selected && selected->type == HUD_VALUE_HANDLE ? selected->as.handle : HUD_NO_HANDLE;
    /* Whether the selected tab has been passed, in order. */
    bool passed = false;
    hud_handle found = HUD_NO_HANDLE;
    for (hud_handle c = store_first_child(store, node); store_exists(store, c); c = store_next_sibling(store, c)) {
        bool here = hud_handle_equal(c, current);
        passed = passed || here;
        if (is_true(store, c, HUD_KEY_DISABLED) || (here && (move == WIDGETS_PREVIOUS || move == WIDGETS_NEXT)))
            continue;
        if (move == WIDGETS_LAST || (move == WIDGETS_PREVIOUS && !passed))
            found = c;
        else if (!store_exists(store, found) && (move == WIDGETS_FIRST || (move == WIDGETS_NEXT && passed)))
            found = c;
    }
    /* Before or after a selection that is not among them is nowhere. */
    if (!passed && (move == WIDGETS_PREVIOUS || move == WIDGETS_NEXT))
        return false;
    return store_exists(store, found) && select_item(store, node, found);
}

/* Draws the symbol of a part, centred at x, y, with lines line thick. */
static bool draw_symbol(const hud_store *store, struct hud_paint *paint, struct text_engine *engine,
                        hud_handle node, int part, float x, float y, float line, uint32_t color)
{
    float left = x - SYMBOL / 2.0f, top = y - SYMBOL / 2.0f, s = SYMBOL, t = line;
    if (part == WIDGETS_MINIMIZE) {
        primitives_draw_rect(paint, (hud_rect){left, y - t / 2, s, t}, color);
        return true;
    }
    if (part == WIDGETS_CLOSE)
        /* Twice as large as the symbol, as text is cut to its rectangle. */
        return primitives_draw_centred_text(paint, engine, (hud_rect){x - s, y - s - CLOSE_RAISE, 2 * s, 2 * s},
                                            HUD_STR("\xC3\x97"), CLOSE_SIZE, color);
    const hud_value *maximized = store_get(store, store_root(store, node), HUD_KEY_MAXIMIZED);
    if (maximized && maximized->type == HUD_VALUE_BOOL && maximized->as.boolean) {
        /* Restore: the back square shows above and to the right of the front one. */
        float back = 2;
        primitives_draw_rect(paint, (hud_rect){left + back, top, s - back, t}, color);
        primitives_draw_rect(paint, (hud_rect){left + s - t, top + t, t, s - back - t}, color);
        primitives_draw_rect(paint, (hud_rect){left + back, top + t, t, back - t}, color);
        primitives_draw_rect(paint, (hud_rect){left + s - back, top + s - back - t, back - t, t}, color);
        top += back;
        s -= back;
    }
    /* A square outline, its sides between the top and bottom. */
    primitives_draw_rect(paint, (hud_rect){left, top, s, t}, color);
    primitives_draw_rect(paint, (hud_rect){left, top + s - t, s, t}, color);
    primitives_draw_rect(paint, (hud_rect){left, top + t, t, s - 2 * t}, color);
    primitives_draw_rect(paint, (hud_rect){left + s - t, top + t, t, s - 2 * t}, color);
    return true;
}

static bool draw_window_buttons(const hud_store *store, struct hud_paint *paint, struct text_engine *engine,
                                hud_placed placed, float line)
{
    uint32_t color = placed.color;
    int kept = number(store, placed.node, HUD_KEY_WIDGET_PART);
    hud_rect r = placed.rect;
    float width = r.width / 3;
    bool complete = true;

    for (int part = WIDGETS_MINIMIZE; part <= WIDGETS_CLOSE; part++) {
        hud_rect area = {r.x + width * (float)(part - WIDGETS_MINIMIZE), r.y, width, r.height};
        uint32_t symbol = color;
        if ((kept & ~PRESSED_PART) == part) {
            bool pressed = kept & PRESSED_PART;
            uint32_t shade = (color & 0xFFFFFF00u) | (pressed ? PRESSED_ALPHA : HOVER_ALPHA);
            if (part == WIDGETS_CLOSE) {
                shade = pressed ? CLOSE_PRESSED : CLOSE_HOVER;
                symbol = CLOSE_SYMBOL;
            }
            primitives_draw_rect(paint, area, shade);
        }
        if (!draw_symbol(store, paint, engine, placed.node, part, area.x + width / 2, area.y + area.height / 2, line,
                         symbol))
            complete = false;
    }
    return complete;
}

/* Draws a tab: its box, and its title in the placed color, its close mark
   only while it is selected, hovered or pressed. */
static bool draw_tab(const hud_store *store, const hud_style *style, struct hud_paint *paint,
                     struct text_engine *engine, struct image_library *images, hud_placed placed)
{
    hud_handle node = placed.node;
    hud_rect r = placed.rect;
    float padding = spacing(style, store, node, HUD_KEY_PADDING), gap = spacing(style, store, node, HUD_KEY_GAP);
    float x = r.x + padding, middle = r.y + r.height / 2;
    bool closable = is_true(store, node, HUD_KEY_CLOSABLE);
    primitives_draw_box(store, style, &widgets_tab_type, paint, placed);
    hud_str icon = string_of(store, node, HUD_KEY_IMAGE), title = string_of(store, node, HUD_KEY_TITLE);
    if (icon.len) {
        primitives_draw_icon(paint, images, (hud_rect){x, middle - ICON / 2.0f, ICON, ICON}, icon, placed.color);
        x += ICON + gap;
    }
    bool complete = true;
    if (title.len) {
        float width, height, end = r.x + r.width - padding - (closable ? ICON + gap : 0);
        primitives_measure_text(engine, title, &width, &height);
        if (width > end - x)
            width = end - x > 0 ? end - x : 0;
        complete = primitives_draw_text(paint, engine, (hud_rect){x, r.y, width, r.height}, title, placed.color);
    }
    int state = number(store, node, HUD_KEY_WIDGET_STATE);
    if (closable && (is_true(store, node, HUD_KEY_SELECTED_MARK) || state == WIDGET_HOVERED || state == WIDGET_PRESSED))
        primitives_draw_icon(paint, images,
                             (hud_rect){r.x + r.width - padding - ICON, middle - ICON / 2.0f, ICON, ICON},
                             HUD_STR(CLOSE_MARK), placed.color);
    return complete;
}

bool widgets_draw(const hud_store *store, const struct hud_style *style, struct hud_paint *paint,
                  struct text_engine *engine, struct image_library *images, hud_placed placed, float line)
{
    uint16_t type = store_type(store, placed.node);
    if (type == widgets_button_type.id)
        primitives_draw_box(store, style, &widgets_button_type, paint, placed);
    if (type == widgets_tab_type.id)
        return draw_tab(store, style, paint, engine, images, placed);
    if (type == widgets_window_buttons_type.id && system_buttons(store, placed.node) == 0)
        return draw_window_buttons(store, paint, engine, placed, line);
    return true;
}
