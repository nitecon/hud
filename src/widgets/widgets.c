#include "widgets.h"
#include "widgets_types.h"
#include "primitives.h"
#include "state.h"
#include "store.h"

static const hud_type *const types[] = {
    &widgets_button_type,
    &widgets_window_buttons_type,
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

/* For window_buttons in a window whose buttons the system draws, the width
   they take. Otherwise 0. */
static float system_buttons(const hud_store *store, hud_handle node)
{
    if (store_type(store, node) != widgets_window_buttons_type.id)
        return 0;
    const hud_value *value = store_get(store, store_root(store, node), HUD_KEY_SYSTEM_BUTTONS);
    return value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : 0;
}

void widgets_measure(const hud_store *store, hud_handle node, float *width, float *height)
{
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

widgets_part widgets_pointer(hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                             hud_handle clicked)
{
    widgets_part result = WIDGETS_NO_PART;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        if (store_type(store, node) != widgets_window_buttons_type.id || system_buttons(store, node) > 0)
            continue;
        int kept = number(store, node, HUD_KEY_WIDGET_PART), state = number(store, node, HUD_KEY_WIDGET_STATE);
        int at = (int)widgets_part_at(store, placed[i], x, y), part = 0;
        /* A press keeps the part it began on, and is a click only if it
           ends there too. */
        if (hud_handle_equal(node, clicked) && kept == (at | PRESSED_PART))
            result = (widgets_part)at;
        if (state == WIDGET_PRESSED)
            part = kept & PRESSED_PART ? kept : at | PRESSED_PART;
        else if (state == WIDGET_HOVERED)
            part = at;
        store_set(store, node, HUD_KEY_WIDGET_PART, part ? hud_number(part) : hud_none());
    }
    return result;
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
    const hud_value *value = store_get(store, placed.node, HUD_KEY_COLOR);
    uint32_t color = value && value->type == HUD_VALUE_NUMBER ? (uint32_t)value->as.number : PRIMITIVES_TEXT_COLOR;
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

bool widgets_draw(const hud_store *store, struct hud_paint *paint, struct text_engine *engine, hud_placed placed,
                  float line)
{
    uint16_t type = store_type(store, placed.node);
    if (type == widgets_button_type.id)
        primitives_draw_box(store, paint, placed);
    if (type == widgets_window_buttons_type.id && system_buttons(store, placed.node) == 0)
        return draw_window_buttons(store, paint, engine, placed, line);
    return true;
}
