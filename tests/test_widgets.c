#include "widgets.h"
#include "paint.h"
#include "state.h"
#include "store.h"
#include "style.h"
#include "test.h"
#include "text.h"

#include <string.h>

static void test_types(void)
{
    const hud_type *type;

    type = widgets_type(HUD_STR("button"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("button")));
    CHECK(type->id == 0x200);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 8);
    CHECK(type->event_count == 1);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("gap")) && type->properties[1].key == HUD_KEY_GAP &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("background")) && type->properties[2].key == HUD_KEY_BACKGROUND &&
          type->properties[2].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("radius")) && type->properties[3].key == HUD_KEY_RADIUS &&
          type->properties[3].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[4].name, HUD_STR("elevation")) && type->properties[4].key == HUD_KEY_ELEVATION &&
          type->properties[4].kind == HUD_PROPERTY_ELEVATION);
    CHECK(hud_str_equal(type->properties[5].name, HUD_STR("shadow")) && type->properties[5].key == HUD_KEY_SHADOW &&
          type->properties[5].kind == HUD_PROPERTY_SHADOW);
    CHECK(hud_str_equal(type->properties[6].name, HUD_STR("disabled")) && type->properties[6].key == HUD_KEY_DISABLED &&
          type->properties[6].kind == HUD_PROPERTY_BOOL);
    CHECK(hud_str_equal(type->properties[7].name, HUD_STR("border")) && type->properties[7].key == HUD_KEY_BORDER &&
          type->properties[7].kind == HUD_PROPERTY_BORDER);
    CHECK(hud_str_equal(type->events[0].name, HUD_STR("click")) && type->events[0].key == HUD_KEY_ON_CLICK);
    CHECK(type->padding == 10 && type->gap == 10);

    /* window_buttons has a color, and no children or events. */
    type = widgets_type(HUD_STR("window_buttons"));
    CHECK(type && type->id == 0x201 && !type->has_children && type->property_count == 1 && type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("color")) && type->properties[0].key == HUD_KEY_COLOR &&
          type->properties[0].kind == HUD_PROPERTY_COLOR);
    CHECK(type->padding == 0 && type->gap == 0);
    CHECK(widgets_type_by_id(0x201) == type);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"button", "window_buttons"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        hud_str name = {names[i], strlen(names[i])};
        type = widgets_type(name);
        CHECK(type && type->id >= 0x200 && type->id < 0x300);
        for (size_t j = 0; j < i; j++) {
            hud_str other = {names[j], strlen(names[j])};
            CHECK(widgets_type(other)->id != type->id);
        }
    }

    CHECK(!widgets_type(HUD_STR("nothing")));
    CHECK(!widgets_type(HUD_STR("")));
    CHECK(!widgets_type(HUD_STR("buttons")));
    CHECK(!widgets_type(HUD_STR("row")));
    CHECK(!widgets_type(HUD_STR("column")));
    CHECK(!widgets_type(HUD_STR("panel")));
    CHECK(!widgets_type(HUD_STR("box")));

    /* Lookup by ID finds the same type, and nothing outside the module. */
    CHECK(widgets_type_by_id(widgets_type(HUD_STR("button"))->id) == widgets_type(HUD_STR("button")));
    CHECK(!widgets_type_by_id(0));
    CHECK(!widgets_type_by_id(1));
    CHECK(!widgets_type_by_id(0x100));
    CHECK(!widgets_type_by_id(0x300));
    CHECK(!widgets_type_by_id(0x202));
}

static hud_store *s;
static hud_style *st;
static hud_paint *p;

/* Places the node as layout would, with the radius and color it has. */
static hud_placed place(hud_handle node, hud_rect rect)
{
    const hud_value *radius = store_get(s, node, HUD_KEY_RADIUS), *color = store_get(s, node, HUD_KEY_COLOR);
    return (hud_placed){node, rect, HUD_NO_CLIP, radius ? (float)radius->as.number : 0,
                        color ? (uint32_t)color->as.number : 0x111827FF, {0, 0}, false};
}

/* Draws one node at scale 2 and returns the list. */
static const hud_draw *draw(hud_handle node, size_t *count)
{
    paint_begin(p, 2);
    CHECK(widgets_draw(s, st, p, NULL, place(node, (hud_rect){1, 2, 30, 40}), 0.5f));
    return paint_list(p, count);
}

static bool is_drawn(const hud_draw *d, size_t count, float radius, uint32_t color)
{
    return count == 1 && d->rect.x == 2 && d->rect.y == 4 && d->rect.width == 60 && d->rect.height == 80 &&
           d->radius == radius && d->color == color;
}

static void test_draw(void)
{
    size_t count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle button = store_create(s, window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));

    /* A button draws its background, and nothing without one. */
    store_set(s, button, HUD_KEY_RADIUS, hud_number(4));
    draw(button, &count);
    CHECK(count == 0);
    store_set(s, button, HUD_KEY_RADIUS, hud_none());
    store_set(s, button, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    d = draw(button, &count);
    CHECK(is_drawn(d, count, 0, 0x336699FF));
    store_set(s, button, HUD_KEY_RADIUS, hud_number(4));
    d = draw(button, &count);
    CHECK(is_drawn(d, count, 8, 0x336699FF));

    /* A raised button casts its shadow beneath its background. */
    store_set(s, button, HUD_KEY_ELEVATION, hud_number(4));
    d = draw(button, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_SHADOW && d[0].radius == 8 && is_drawn(d + 1, 1, 8, 0x336699FF));
    store_set(s, button, HUD_KEY_ELEVATION, hud_none());

    /* A border goes over the background, inside the outline. */
    store_set(s, button, HUD_KEY_BORDER, hud_number(0x00000080));
    store_set(s, button, HUD_KEY_BORDER_WIDTH, hud_number(1));
    d = draw(button, &count);
    CHECK(count == 2 && is_drawn(d, 1, 8, 0x336699FF) && d[1].kind == HUD_DRAW_OUTLINE && d[1].sigma == 2 &&
          d[1].radius == 8 && d[1].color == 0x00000080 && d[1].rect.width == 60);
    store_set(s, button, HUD_KEY_BORDER_WIDTH, hud_number(0));
    draw(button, &count);
    CHECK(count == 1);
    store_set(s, button, HUD_KEY_BORDER, hud_none());
    store_set(s, button, HUD_KEY_BORDER_WIDTH, hud_none());

    /* What the node does not set comes from its styles. */
    style_begin(st);
    CHECK(!style_sheet_begin(st, HUD_STR("hud")) && !style_define(st, HUD_STR("button"), HUD_STR("")) &&
          !style_value(st, HUD_KEY_BACKGROUND, hud_number(0x123456FF)) &&
          !style_value(st, HUD_KEY_ELEVATION, hud_number(4)));
    hud_str at;
    CHECK(!style_sheet_end(st, &at));
    d = draw(button, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_SHADOW && is_drawn(d + 1, 1, 8, 0x336699FF));
    store_set(s, button, HUD_KEY_BACKGROUND, hud_none());
    d = draw(button, &count);
    CHECK(count == 2 && is_drawn(d + 1, 1, 8, 0x123456FF));
    store_set(s, button, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    style_rollback(st);

    /* Nodes of other modules, and invalid handles, draw nothing. */
    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    store_set(s, window, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    draw(panel, &count);
    CHECK(count == 0);
    draw(box, &count);
    CHECK(count == 0);
    draw(window, &count);
    CHECK(count == 0);
    draw(HUD_NO_HANDLE, &count);
    CHECK(count == 0);
    draw((hud_handle){12345, 1}, &count);
    CHECK(count == 0);
    store_delete(s, button);
    draw(button, &count);
    CHECK(count == 0);
}

static text_engine *engine;

/* window_buttons, 138 x 32, at (100, 0) in a window. */
static hud_handle buttons_window, buttons;
static hud_placed buttons_placed;

static void add_buttons(void)
{
    buttons_window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("b"));
    buttons = store_create(s, buttons_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 1, HUD_STR(""));
    buttons_placed = (hud_placed){buttons, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false};
}

static void test_window_buttons_parts(void)
{
    float width, height;
    add_buttons();
    widgets_measure(s, buttons, &width, &height);
    CHECK(width == 138 && height == 32);

    /* Other nodes have no content of their own. */
    hud_handle button = store_create(s, buttons_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));
    widgets_measure(s, button, &width, &height);
    CHECK(width == 0 && height == 0);
    widgets_measure(s, HUD_NO_HANDLE, &width, &height);
    CHECK(width == 0 && height == 0);

    /* Three equal parts, whatever the width. */
    CHECK(widgets_part_at(s, buttons_placed, 100, 0) == WIDGETS_MINIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 145.9f, 31.9f) == WIDGETS_MINIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 146, 10) == WIDGETS_MAXIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 191.9f, 10) == WIDGETS_MAXIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 192, 10) == WIDGETS_CLOSE);
    CHECK(widgets_part_at(s, buttons_placed, 237.9f, 10) == WIDGETS_CLOSE);
    hud_placed wide = {buttons, {0, 0, 300, 50}, HUD_NO_CLIP, 0, 0, {0, 0}, false};
    CHECK(widgets_part_at(s, wide, 99, 49) == WIDGETS_MINIMIZE && widgets_part_at(s, wide, 100, 0) == WIDGETS_MAXIMIZE &&
          widgets_part_at(s, wide, 299, 0) == WIDGETS_CLOSE);

    /* Outside, and other nodes. */
    CHECK(widgets_part_at(s, buttons_placed, 99.9f, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 238, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 150, 32) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 150, -1) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, (hud_placed){button, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false}, 150, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, (hud_placed){HUD_NO_HANDLE, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false}, 150, 10) == WIDGETS_NO_PART);
    store_delete(s, buttons_window);
}

/* Gives the node the state input would, then follows the event. */
static widgets_part pointer(int state, float x, float y, bool clicked)
{
    store_set(s, buttons, HUD_KEY_WIDGET_STATE, state == WIDGET_NORMAL ? hud_none() : hud_number(state));
    return widgets_pointer(s, &buttons_placed, 1, x, y, clicked ? buttons : HUD_NO_HANDLE);
}

static int kept(void)
{
    const hud_value *value = store_get(s, buttons, HUD_KEY_WIDGET_PART);
    return value ? (int)value->as.number : 0;
}

static void test_window_buttons_pointer(void)
{
    add_buttons();
    /* Hovering follows the part under the pointer. */
    CHECK(pointer(WIDGET_HOVERED, 120, 10, false) == WIDGETS_NO_PART && kept() == WIDGETS_MINIMIZE);
    CHECK(pointer(WIDGET_HOVERED, 200, 10, false) == WIDGETS_NO_PART && kept() == WIDGETS_CLOSE);
    CHECK(pointer(WIDGET_NORMAL, 300, 10, false) == WIDGETS_NO_PART && kept() == 0);
    CHECK(!store_get(s, buttons, HUD_KEY_WIDGET_PART));

    /* A press keeps its part, though the pointer moves, and clicks it if
       released there. */
    for (int part = WIDGETS_MINIMIZE; part <= WIDGETS_CLOSE; part++) {
        float x = 100 + 46 * (float)part - 23;
        CHECK(pointer(WIDGET_PRESSED, x, 10, false) == WIDGETS_NO_PART);
        int pressed = kept();
        CHECK(pressed != 0 && pressed != part);
        CHECK(pointer(WIDGET_PRESSED, 300, 10, false) == WIDGETS_NO_PART && kept() == pressed);
        CHECK(pointer(WIDGET_PRESSED, 101, 10, false) == WIDGETS_NO_PART && kept() == pressed);
        CHECK(pointer(WIDGET_HOVERED, x, 10, true) == (widgets_part)part && kept() == part);
    }

    /* Pressed on one part and released on another: nothing. */
    pointer(WIDGET_PRESSED, 120, 10, false);
    CHECK(pointer(WIDGET_HOVERED, 200, 10, true) == WIDGETS_NO_PART && kept() == WIDGETS_CLOSE);
    pointer(WIDGET_PRESSED, 200, 10, false);
    CHECK(pointer(WIDGET_HOVERED, 120, 10, true) == WIDGETS_NO_PART && kept() == WIDGETS_MINIMIZE);

    /* A click that input did not report, and a cancelled press. */
    pointer(WIDGET_PRESSED, 120, 10, false);
    CHECK(pointer(WIDGET_HOVERED, 120, 10, false) == WIDGETS_NO_PART);
    pointer(WIDGET_PRESSED, 120, 10, false);
    CHECK(pointer(WIDGET_NORMAL, -1, -1, false) == WIDGETS_NO_PART && kept() == 0);
    CHECK(pointer(WIDGET_HOVERED, 120, 10, true) == WIDGETS_NO_PART);

    /* Other nodes in the list are left alone. */
    hud_handle button = store_create(s, buttons_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));
    hud_placed list[] = {{button, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false}};
    store_set(s, button, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_PRESSED));
    CHECK(widgets_pointer(s, list, 1, 120, 10, button) == WIDGETS_NO_PART);
    CHECK(!store_get(s, button, HUD_KEY_WIDGET_PART));
    store_delete(s, buttons_window);
}

static const hud_draw *draw_buttons(size_t *count)
{
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, place(buttons, buttons_placed.rect), 1));
    return paint_list(p, count);
}

static bool is_rect(const hud_draw *d, float x, float y, float width, float height, uint32_t color)
{
    return d->kind == HUD_DRAW_BOX && d->rect.x == x && d->rect.y == y && d->rect.width == width &&
           d->rect.height == height && d->radius == 0 && d->color == color;
}

static void test_window_buttons_draw(void)
{
    size_t count;
    const hud_draw *d;
    add_buttons();

    /* A line, a square and a glyph, in the color placed, centred in their parts. */
    d = draw_buttons(&count);
    CHECK(count >= 6);
    CHECK(is_rect(d, 118, 16, 10, 1, 0x111827FF));
    CHECK(is_rect(d + 1, 164, 11, 10, 1, 0x111827FF) && is_rect(d + 2, 164, 20, 10, 1, 0x111827FF));
    CHECK(is_rect(d + 3, 164, 12, 1, 8, 0x111827FF) && is_rect(d + 4, 173, 12, 1, 8, 0x111827FF));
    /* The glyph is about 10 across, with a pixel at each side that is only partly covered. */
    CHECK(count == 6 && d[5].kind == HUD_DRAW_GLYPH && d[5].color == 0x111827FF);
    CHECK(d[5].rect.x >= 208 && d[5].rect.x + d[5].rect.width <= 222 && d[5].rect.width >= 10);
    CHECK(d[5].rect.y >= 10 && d[5].rect.y + d[5].rect.height <= 22 && d[5].rect.height >= 9);
    size_t plain = count;

    /* Lines as thick as given. */
    paint_begin(p, 2);
    CHECK(widgets_draw(s, st, p, engine, buttons_placed, 1));
    d = paint_list(p, &count);
    CHECK(is_rect(d, 236, 31, 20, 2, 0x111827FF));

    /* Hovered, the part has a light shade of the color behind it. */
    store_set(s, buttons, HUD_KEY_COLOR, hud_number(0xFFFFFFFF));
    store_set(s, buttons, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_HOVERED));
    store_set(s, buttons, HUD_KEY_WIDGET_PART, hud_number(WIDGETS_MAXIMIZE));
    d = draw_buttons(&count);
    CHECK(count == plain + 1 && is_rect(d, 118, 16, 10, 1, 0xFFFFFFFF) && is_rect(d + 1, 146, 0, 46, 32, 0xFFFFFF1A) &&
          is_rect(d + 2, 164, 11, 10, 1, 0xFFFFFFFF));

    /* Pressed, a stronger one. */
    pointer(WIDGET_PRESSED, 150, 10, false);
    d = draw_buttons(&count);
    CHECK(count == plain + 1 && is_rect(d + 1, 146, 0, 46, 32, 0xFFFFFF33));

    /* Close is red, with a white symbol, and a little lighter when pressed. */
    store_set(s, buttons, HUD_KEY_COLOR, hud_number(0x000000FF));
    pointer(WIDGET_HOVERED, 200, 10, false);
    d = draw_buttons(&count);
    CHECK(count == plain + 1 && is_rect(d + 5, 192, 0, 46, 32, 0xC42B1CFF) && d[6].kind == HUD_DRAW_GLYPH &&
          d[6].color == 0xFFFFFFFF && d[0].color == 0x000000FF);
    pointer(WIDGET_PRESSED, 200, 10, false);
    d = draw_buttons(&count);
    CHECK(count == plain + 1 && is_rect(d + 5, 192, 0, 46, 32, 0xC42B1CE6) && d[6].color == 0xFFFFFFFF);
    pointer(WIDGET_NORMAL, -1, -1, false);

    /* In a maximized window, maximize shows restore: the front square and
       what shows of the one behind it. */
    store_set(s, buttons_window, HUD_KEY_MAXIMIZED, hud_bool(true));
    d = draw_buttons(&count);
    CHECK(count == plain + 4);
    CHECK(is_rect(d + 1, 166, 11, 8, 1, 0x000000FF) && is_rect(d + 2, 173, 12, 1, 7, 0x000000FF));
    CHECK(is_rect(d + 3, 166, 12, 1, 1, 0x000000FF) && is_rect(d + 4, 172, 18, 1, 1, 0x000000FF));
    CHECK(is_rect(d + 5, 164, 13, 8, 1, 0x000000FF) && is_rect(d + 6, 164, 20, 8, 1, 0x000000FF));
    CHECK(is_rect(d + 7, 164, 14, 1, 6, 0x000000FF) && is_rect(d + 8, 171, 14, 1, 6, 0x000000FF));
    store_set(s, buttons_window, HUD_KEY_MAXIMIZED, hud_none());

    /* With the atlas full, it says so. Distinct glyphs of every size fill it. */
    const text_glyph *glyphs;
    size_t placed_count;
    text_clear_atlas(engine);
    for (int size = 200; size >= 8; size--)
        text_place(engine, HUD_STR("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"), TEXT_SANS,
                   (float)size, 1, &glyphs, &placed_count);
    paint_begin(p, 1);
    CHECK(!widgets_draw(s, st, p, engine, buttons_placed, 1));
    text_clear_atlas(engine);
    store_delete(s, buttons_window);
}

/* Where the system draws the buttons, window_buttons only keeps their width,
   at the start of its row. */
static void test_system_buttons(void)
{
    float width, height;
    size_t count;
    add_buttons();
    hud_handle button = store_create(s, buttons_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));
    CHECK(!widgets_at_start(s, buttons) && !widgets_at_start(s, button));
    store_set(s, buttons_window, HUD_KEY_SYSTEM_BUTTONS, hud_number(78));
    CHECK(widgets_at_start(s, buttons) && !widgets_at_start(s, button) && !widgets_at_start(s, HUD_NO_HANDLE));
    widgets_measure(s, buttons, &width, &height);
    CHECK(width == 78 && height == 32);
    widgets_measure(s, button, &width, &height);
    CHECK(width == 0 && height == 0);

    /* No parts, nothing kept and nothing drawn. */
    CHECK(widgets_part_at(s, buttons_placed, 120, 10) == WIDGETS_NO_PART);
    CHECK(pointer(WIDGET_PRESSED, 120, 10, false) == WIDGETS_NO_PART && kept() == 0);
    CHECK(pointer(WIDGET_HOVERED, 120, 10, true) == WIDGETS_NO_PART && kept() == 0);
    draw_buttons(&count);
    CHECK(count == 0);

    /* Without the key, as elsewhere. */
    store_set(s, buttons_window, HUD_KEY_SYSTEM_BUTTONS, hud_none());
    CHECK(!widgets_at_start(s, buttons) && widgets_part_at(s, buttons_placed, 120, 10) == WIDGETS_MINIMIZE);
    draw_buttons(&count);
    CHECK(count == 6);
    store_delete(s, buttons_window);
}

int main(void)
{
    test_types();

    s = store_new();
    st = style_new();
    p = paint_new();
    test_draw();
    engine = text_new();
    test_window_buttons_parts();
    test_window_buttons_pointer();
    test_window_buttons_draw();
    test_system_buttons();
    text_free(engine);
    paint_free(p);
    style_free(st);
    store_free(s);
    return 0;
}
