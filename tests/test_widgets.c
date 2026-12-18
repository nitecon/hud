#include "widgets.h"
#include "image.h"
#include "paint.h"
#include "primitives.h"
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

    /* tabs: its selection, the padding and gap of its page, and its strip's
       background and color, and it has the focus for its tabs. */
    type = widgets_type(HUD_STR("tabs"));
    CHECK(type && type->id == 0x202 && type->has_children && type->property_count == 5 && type->event_count == 2);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("selected")) && type->properties[0].key == HUD_KEY_SELECTED &&
          type->properties[0].kind == HUD_PROPERTY_ITEM);
    CHECK(hud_find_property(type, HUD_STR("padding")) && hud_find_property(type, HUD_STR("gap")) &&
          hud_find_property(type, HUD_STR("background"))->key == HUD_KEY_BACKGROUND &&
          hud_find_property(type, HUD_STR("color"))->key == HUD_KEY_COLOR);
    CHECK(!hud_find_property(type, HUD_STR("radius")) && !hud_find_property(type, HUD_STR("disabled")));
    CHECK(hud_str_equal(type->events[0].name, HUD_STR("selected")) && type->events[0].key == HUD_KEY_ON_SELECTED);
    CHECK(hud_str_equal(type->events[1].name, HUD_STR("close")) && type->events[1].key == HUD_KEY_ON_CLOSE);
    CHECK(type->padding == 10 && type->gap == 10 && type->focusable);
    CHECK(widgets_type_by_id(0x202) == type);

    /* tab: its title, and what a widget with content has, but not the
       focus, which its tabs has. */
    type = widgets_type(HUD_STR("tab"));
    CHECK(type && type->id == 0x203 && type->has_children && type->property_count == 10 && type->event_count == 0);
    CHECK(hud_find_property(type, HUD_STR("title"))->key == HUD_KEY_TITLE &&
          hud_find_property(type, HUD_STR("title"))->kind == HUD_PROPERTY_STRING);
    CHECK(hud_find_property(type, HUD_STR("icon"))->key == HUD_KEY_IMAGE &&
          hud_find_property(type, HUD_STR("icon"))->kind == HUD_PROPERTY_NAME);
    CHECK(hud_find_property(type, HUD_STR("closable"))->key == HUD_KEY_CLOSABLE &&
          hud_find_property(type, HUD_STR("closable"))->kind == HUD_PROPERTY_BOOL);
    CHECK(hud_find_property(type, HUD_STR("disabled"))->key == HUD_KEY_DISABLED);
    static const char *const styled[] = {"padding", "gap", "background", "color", "radius", "border"};
    for (size_t i = 0; i < sizeof styled / sizeof *styled; i++)
        CHECK(hud_find_property(type, (hud_str){styled[i], strlen(styled[i])}));
    CHECK(!hud_find_property(type, HUD_STR("selected")) && !hud_find_property(type, HUD_STR("elevation")));
    CHECK(type->padding == 10 && type->gap == 10 && !type->focusable);
    CHECK(widgets_type_by_id(0x203) == type);

    /* accordion: single, and the spacing between its items, none by
       default, and it has the focus for its items. */
    type = widgets_type(HUD_STR("accordion"));
    CHECK(type && type->id == 0x204 && type->has_children && type->property_count == 5 && type->event_count == 0);
    CHECK(hud_find_property(type, HUD_STR("single"))->key == HUD_KEY_SINGLE &&
          hud_find_property(type, HUD_STR("single"))->kind == HUD_PROPERTY_BOOL);
    static const char *const accordion_styled[] = {"padding", "gap", "background", "color"};
    for (size_t i = 0; i < sizeof accordion_styled / sizeof *accordion_styled; i++)
        CHECK(hud_find_property(type, (hud_str){accordion_styled[i], strlen(accordion_styled[i])}));
    CHECK(!hud_find_property(type, HUD_STR("selected")) && !hud_has_key(type, HUD_KEY_SELECTED));
    CHECK(type->padding == 0 && type->gap == 0 && type->focusable);
    CHECK(widgets_type_by_id(0x204) == type);

    /* accordion_item: its title, open as its own, and what a widget with
       content has, but not the focus. */
    type = widgets_type(HUD_STR("accordion_item"));
    CHECK(type && type->id == 0x205 && type->has_children && type->property_count == 8 && type->event_count == 0);
    CHECK(hud_find_property(type, HUD_STR("title"))->key == HUD_KEY_TITLE);
    CHECK(type->properties[1].key == HUD_KEY_OPEN && type->properties[1].kind == HUD_PROPERTY_BOOL);
    static const char *const item_styled[] = {"disabled", "padding", "gap", "background", "color", "border"};
    for (size_t i = 0; i < sizeof item_styled / sizeof *item_styled; i++)
        CHECK(hud_find_property(type, (hud_str){item_styled[i], strlen(item_styled[i])}));
    CHECK(!hud_find_property(type, HUD_STR("radius")) && !hud_find_property(type, HUD_STR("icon")));
    CHECK(type->padding == 10 && type->gap == 10 && !type->focusable);
    CHECK(widgets_type_by_id(0x205) == type);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"button", "window_buttons", "tabs", "tab", "accordion", "accordion_item"};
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
    CHECK(!widgets_type_by_id(0x208));
}

static hud_store *s;
static hud_style *st;
static hud_paint *p;

/* Places the node as layout would, with the radius and color it has. */
static hud_placed place(hud_handle node, hud_rect rect)
{
    const hud_value *radius = store_get(s, node, HUD_KEY_RADIUS), *color = store_get(s, node, HUD_KEY_COLOR);
    return (hud_placed){node, rect, HUD_NO_CLIP, radius ? (float)radius->as.number : 0,
                        color ? (uint32_t)color->as.number : 0x111827FF, {0, 0}, false, {0, 0}};
}

/* Draws one node at scale 2 and returns the list. */
static const hud_draw *draw(hud_handle node, size_t *count)
{
    paint_begin(p, 2);
    CHECK(widgets_draw(s, st, p, NULL, NULL, place(node, (hud_rect){1, 2, 30, 40}), 0.5f));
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
    buttons_placed = (hud_placed){buttons, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false, {0, 0}};
}

static void test_window_buttons_parts(void)
{
    float width, height;
    add_buttons();
    widgets_measure(s, st, engine, buttons, &width, &height);
    CHECK(width == 138 && height == 32);

    /* Other nodes have no content of their own. */
    hud_handle button = store_create(s, buttons_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));
    widgets_measure(s, st, engine, button, &width, &height);
    CHECK(width == 0 && height == 0);
    widgets_measure(s, st, engine, HUD_NO_HANDLE, &width, &height);
    CHECK(width == 0 && height == 0);

    /* Three equal parts, whatever the width. */
    CHECK(widgets_part_at(s, buttons_placed, 100, 0) == WIDGETS_MINIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 145.9f, 31.9f) == WIDGETS_MINIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 146, 10) == WIDGETS_MAXIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 191.9f, 10) == WIDGETS_MAXIMIZE);
    CHECK(widgets_part_at(s, buttons_placed, 192, 10) == WIDGETS_CLOSE);
    CHECK(widgets_part_at(s, buttons_placed, 237.9f, 10) == WIDGETS_CLOSE);
    hud_placed wide = {buttons, {0, 0, 300, 50}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
    CHECK(widgets_part_at(s, wide, 99, 49) == WIDGETS_MINIMIZE && widgets_part_at(s, wide, 100, 0) == WIDGETS_MAXIMIZE &&
          widgets_part_at(s, wide, 299, 0) == WIDGETS_CLOSE);

    /* Outside, and other nodes. */
    CHECK(widgets_part_at(s, buttons_placed, 99.9f, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 238, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 150, 32) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, buttons_placed, 150, -1) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, (hud_placed){button, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, 150, 10) == WIDGETS_NO_PART);
    CHECK(widgets_part_at(s, (hud_placed){HUD_NO_HANDLE, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, 150, 10) == WIDGETS_NO_PART);
    store_delete(s, buttons_window);
}

/* Gives the node the state input would, then follows the event. */
static widgets_part pointer(int state, float x, float y, bool clicked)
{
    store_set(s, buttons, HUD_KEY_WIDGET_STATE, state == WIDGET_NORMAL ? hud_none() : hud_number(state));
    return widgets_pointer(s, st, &buttons_placed, 1, x, y, clicked ? buttons : HUD_NO_HANDLE);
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
    hud_placed list[] = {{button, {100, 0, 138, 32}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}};
    store_set(s, button, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_PRESSED));
    CHECK(widgets_pointer(s, st, list, 1, 120, 10, button) == WIDGETS_NO_PART);
    CHECK(!store_get(s, button, HUD_KEY_WIDGET_PART));
    store_delete(s, buttons_window);
}

static const hud_draw *draw_buttons(size_t *count)
{
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, NULL, place(buttons, buttons_placed.rect), 1));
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
    CHECK(widgets_draw(s, st, p, engine, NULL, buttons_placed, 1));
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
    CHECK(!widgets_draw(s, st, p, engine, NULL, buttons_placed, 1));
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
    widgets_measure(s, st, engine, buttons, &width, &height);
    CHECK(width == 78 && height == 32);
    widgets_measure(s, st, engine, button, &width, &height);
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

/* A tabs node with tabs a, b, c and d, in a window. */
static hud_handle tabs_window, tabs, tab_a, tab_b, tab_c, tab_d;

static void add_tabs(void)
{
    tabs_window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("t"));
    tabs = store_create(s, tabs_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 2, HUD_STR(""));
    tab_a = store_create(s, tabs, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 3, HUD_STR("a"));
    tab_b = store_create(s, tabs, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 3, HUD_STR("b"));
    tab_c = store_create(s, tabs, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 3, HUD_STR("c"));
    tab_d = store_create(s, tabs, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 3, HUD_STR("d"));
}

static hud_handle selected(void)
{
    const hud_value *value = store_get(s, tabs, HUD_KEY_SELECTED);
    return value && value->type == HUD_VALUE_HANDLE ? value->as.handle : HUD_NO_HANDLE;
}

static void test_tab_measure(void)
{
    float width, height, text_width, text_height, w, h;
    add_tabs();
    primitives_measure_text(engine, HUD_STR("Notes"), &text_width, &text_height);
    CHECK(text_width > 0 && text_height > 0);

    /* Its title's text, with the padding around it, and at least an icon high. */
    store_set(s, tab_a, HUD_KEY_TITLE, hud_string(HUD_STR("Notes")));
    widgets_measure(s, st, engine, tab_a, &width, &height);
    float line = text_height > 16 ? text_height : 16;
    CHECK(width == text_width + 20 && height == line + 20);

    /* An icon and a close mark each add their width and a gap. */
    store_set(s, tab_a, HUD_KEY_IMAGE, hud_string(HUD_STR("hud.close")));
    widgets_measure(s, st, engine, tab_a, &w, &h);
    CHECK(w == width + 26 && h == height);
    store_set(s, tab_a, HUD_KEY_CLOSABLE, hud_bool(true));
    widgets_measure(s, st, engine, tab_a, &w, &h);
    CHECK(w == width + 52 && h == height);

    /* The tab's own padding and gap. */
    store_set(s, tab_a, HUD_KEY_PADDING, hud_number(4));
    store_set(s, tab_a, HUD_KEY_GAP, hud_number(2));
    widgets_measure(s, st, engine, tab_a, &w, &h);
    CHECK(w == text_width + 32 + 4 + 8 && h == line + 8);

    /* Without a title, only what it has: nothing but its padding, or its
       close mark. */
    widgets_measure(s, st, engine, tab_b, &w, &h);
    CHECK(w == 20 && h == line + 20);
    store_set(s, tab_b, HUD_KEY_CLOSABLE, hud_bool(true));
    widgets_measure(s, st, engine, tab_b, &w, &h);
    CHECK(w == 36 && h == line + 20);

    /* tabs has no content of its own. */
    widgets_measure(s, st, engine, tabs, &w, &h);
    CHECK(w == 0 && h == 0);
    store_delete(s, tabs_window);
}

/* Gives the tab the state input would, then follows the event over a and
   b, side by side, 100 x 40 each. */
static widgets_part tab_pointer(hud_handle tab, int state, float x, bool clicked)
{
    hud_placed list[] = {{tab_a, {0, 0, 100, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
                         {tab_b, {100, 0, 100, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}};
    store_set(s, tab, HUD_KEY_WIDGET_STATE, state == WIDGET_NORMAL ? hud_none() : hud_number(state));
    return widgets_pointer(s, st, list, 2, x, 10, clicked ? tab : HUD_NO_HANDLE);
}

static int tab_part(hud_handle tab)
{
    const hud_value *value = store_get(s, tab, HUD_KEY_WIDGET_PART);
    return value ? (int)value->as.number : 0;
}

static void test_tab_pointer(void)
{
    add_tabs();
    store_set(s, tab_b, HUD_KEY_CLOSABLE, hud_bool(true));

    /* Hovered, a tab keeps whether the pointer is on its title or its close
       mark, which runs from the mark's left to the tab's right. */
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 110, false) == WIDGETS_NO_PART && tab_part(tab_b) == 1);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 173.9f, false) == WIDGETS_NO_PART && tab_part(tab_b) == 1);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 174, false) == WIDGETS_NO_PART && tab_part(tab_b) == 2);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 199.9f, false) == WIDGETS_NO_PART && tab_part(tab_b) == 2);
    CHECK(tab_pointer(tab_b, WIDGET_NORMAL, 300, false) == WIDGETS_NO_PART && tab_part(tab_b) == 0);
    /* A tab that is not closable is all title. */
    CHECK(tab_pointer(tab_a, WIDGET_HOVERED, 95, false) == WIDGETS_NO_PART && tab_part(tab_a) == 1);

    /* A click on its title selects it, once. */
    tab_pointer(tab_b, WIDGET_PRESSED, 110, false);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 110, true) == WIDGETS_SELECT && hud_handle_equal(selected(), tab_b));
    tab_pointer(tab_b, WIDGET_PRESSED, 110, false);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 110, true) == WIDGETS_NO_PART && hud_handle_equal(selected(), tab_b));
    tab_pointer(tab_a, WIDGET_PRESSED, 50, false);
    CHECK(tab_pointer(tab_a, WIDGET_HOVERED, 95, true) == WIDGETS_SELECT && hud_handle_equal(selected(), tab_a));

    /* A click on its close mark asks to close it, and changes nothing. */
    tab_pointer(tab_b, WIDGET_PRESSED, 180, false);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 180, true) == WIDGETS_CLOSE_TAB && hud_handle_equal(selected(), tab_a));
    CHECK(store_exists(s, tab_b));

    /* Pressed on one part and released on the other: nothing. */
    tab_pointer(tab_b, WIDGET_PRESSED, 180, false);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 110, true) == WIDGETS_NO_PART && hud_handle_equal(selected(), tab_a));
    tab_pointer(tab_b, WIDGET_PRESSED, 110, false);
    CHECK(tab_pointer(tab_b, WIDGET_HOVERED, 180, true) == WIDGETS_NO_PART && hud_handle_equal(selected(), tab_a));
    store_delete(s, tabs_window);
}

static void test_tab_middle(void)
{
    add_tabs();
    store_set(s, tab_b, HUD_KEY_CLOSABLE, hud_bool(true));
    CHECK(widgets_middle(s, tab_b) == WIDGETS_CLOSE_TAB && store_exists(s, tab_b));
    CHECK(widgets_middle(s, tab_a) == WIDGETS_NO_PART);
    store_set(s, tab_b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(widgets_middle(s, tab_b) == WIDGETS_NO_PART);
    CHECK(widgets_middle(s, tabs) == WIDGETS_NO_PART && widgets_middle(s, HUD_NO_HANDLE) == WIDGETS_NO_PART);
    store_delete(s, tabs_window);
}

/* What the key does to the node: true if it moved the selection, to the
   item it sets. */
static bool key(hud_handle node, widgets_key_code code)
{
    hud_handle item;
    widgets_part part = widgets_key(s, node, code, &item);
    const hud_value *value = store_get(s, node, HUD_KEY_SELECTED);
    CHECK(part != WIDGETS_SELECT || (value && hud_handle_equal(value->as.handle, item)));
    CHECK(part == WIDGETS_SELECT || !store_exists(s, item));
    return part == WIDGETS_SELECT;
}

static void test_tab_select(void)
{
    add_tabs();
    store_set(s, tab_b, HUD_KEY_DISABLED, hud_bool(true));

    /* With nothing selected, only the first or the last. */
    CHECK(!key(tabs, WIDGETS_KEY_RIGHT) && !key(tabs, WIDGETS_KEY_LEFT));
    CHECK(key(tabs, WIDGETS_KEY_HOME) && hud_handle_equal(selected(), tab_a));
    CHECK(!key(tabs, WIDGETS_KEY_HOME));

    /* Along the tabs, leaving out disabled ones, without wrapping. */
    CHECK(key(tabs, WIDGETS_KEY_RIGHT) && hud_handle_equal(selected(), tab_c));
    CHECK(key(tabs, WIDGETS_KEY_RIGHT) && hud_handle_equal(selected(), tab_d));
    CHECK(!key(tabs, WIDGETS_KEY_RIGHT) && hud_handle_equal(selected(), tab_d));
    CHECK(key(tabs, WIDGETS_KEY_LEFT) && hud_handle_equal(selected(), tab_c));
    CHECK(key(tabs, WIDGETS_KEY_LEFT) && hud_handle_equal(selected(), tab_a));
    CHECK(!key(tabs, WIDGETS_KEY_LEFT) && hud_handle_equal(selected(), tab_a));
    CHECK(key(tabs, WIDGETS_KEY_END) && hud_handle_equal(selected(), tab_d));
    CHECK(!key(tabs, WIDGETS_KEY_END));

    /* A disabled first or last is passed over too. */
    store_set(s, tab_d, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(key(tabs, WIDGETS_KEY_END) && hud_handle_equal(selected(), tab_c));
    store_set(s, tab_a, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(!key(tabs, WIDGETS_KEY_HOME) && hud_handle_equal(selected(), tab_c));

    /* All disabled: nowhere to go. */
    store_set(s, tab_c, HUD_KEY_DISABLED, hud_bool(true));
    store_set(s, tabs, HUD_KEY_SELECTED, hud_none());
    CHECK(!key(tabs, WIDGETS_KEY_HOME) && !key(tabs, WIDGETS_KEY_END) &&
          !store_exists(s, selected()));

    /* A selection that is not one of its tabs has nothing before or after. */
    store_set(s, tab_c, HUD_KEY_DISABLED, hud_none());
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(tabs_window));
    CHECK(!key(tabs, WIDGETS_KEY_RIGHT) && !key(tabs, WIDGETS_KEY_LEFT));
    CHECK(key(tabs, WIDGETS_KEY_HOME) && hud_handle_equal(selected(), tab_c));

    /* Keys that tabs do not follow. */
    CHECK(!key(tabs, WIDGETS_KEY_UP) && !key(tabs, WIDGETS_KEY_DOWN) && !key(tabs, WIDGETS_KEY_ENTER) &&
          !key(tabs, WIDGETS_KEY_SPACE) && hud_handle_equal(selected(), tab_c));

    /* Other nodes. */
    CHECK(!key(tab_c, WIDGETS_KEY_HOME) && !key(HUD_NO_HANDLE, WIDGETS_KEY_HOME));
    store_delete(s, tabs_window);
}

static void test_tab_draw(void)
{
    size_t count;
    const hud_draw *d;
    image_library *images = image_library_new();
    add_tabs();
    store_set(s, tab_a, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    store_set(s, tab_a, HUD_KEY_TITLE, hud_string(HUD_STR("Notes")));
    store_set(s, tab_a, HUD_KEY_IMAGE, hud_string(HUD_STR("hud.close")));
    store_set(s, tab_a, HUD_KEY_CLOSABLE, hud_bool(true));
    hud_placed placed = {tab_a, {0, 0, 200, 40}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false, {0, 0}};

    /* Its box, its icon in its color, and its title after it. */
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
    d = paint_list(p, &count);
    CHECK(count > 2 && d[0].kind == HUD_DRAW_BOX && d[0].color == 0x336699FF);
    CHECK(d[1].kind == HUD_DRAW_TINTED_IMAGE && d[1].color == 0x111827FF && d[1].rect.x == 10 && d[1].rect.y == 12 &&
          d[1].rect.width == 16);
    for (size_t i = 2; i < count; i++)
        CHECK(d[i].kind == HUD_DRAW_GLYPH && d[i].color == 0x111827FF && d[i].rect.x >= 36);
    size_t plain = count;

    /* Its close mark, at its right, only while it is selected, hovered or
       pressed. */
    store_set(s, tab_a, HUD_KEY_SELECTED_MARK, hud_bool(true));
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
    d = paint_list(p, &count);
    CHECK(count == plain + 1 && d[count - 1].kind == HUD_DRAW_TINTED_IMAGE && d[count - 1].rect.x == 174 &&
          d[count - 1].color == 0x111827FF);
    store_set(s, tab_a, HUD_KEY_SELECTED_MARK, hud_none());
    for (int state = WIDGET_HOVERED; state <= WIDGET_PRESSED; state++) {
        store_set(s, tab_a, HUD_KEY_WIDGET_STATE, hud_number(state));
        paint_begin(p, 1);
        CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
        paint_list(p, &count);
        CHECK(count == plain + 1);
    }
    store_set(s, tab_a, HUD_KEY_WIDGET_STATE, hud_none());

    /* A title too long for its tab is cut before the close mark. */
    placed.rect.width = 80;
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
    d = paint_list(p, &count);
    for (size_t i = 2; i < count; i++)
        CHECK(d[i].rect.x < 80 - 10 - 26);

    /* tabs draws nothing itself. */
    store_set(s, tabs, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, (hud_placed){tabs, {0, 0, 200, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, 1));
    paint_list(p, &count);
    CHECK(count == 0);
    store_delete(s, tabs_window);
    image_library_free(images);
}

/* An accordion with items a, b and c, in a window. */
static hud_handle accordion_window, accordion, item_a, item_b, item_c;

static void add_accordion(void)
{
    accordion_window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("a"));
    accordion = store_create(s, accordion_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 4, HUD_STR(""));
    item_a = store_create(s, accordion, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 5, HUD_STR("a"));
    item_b = store_create(s, accordion, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 5, HUD_STR("b"));
    item_c = store_create(s, accordion, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 5, HUD_STR("c"));
}

static hud_handle current(void)
{
    const hud_value *value = store_get(s, accordion, HUD_KEY_SELECTED);
    return value && value->type == HUD_VALUE_HANDLE ? value->as.handle : HUD_NO_HANDLE;
}

/* An item's title is its arrow and its text, with its padding, at least an
   icon high. The accordion has no content of its own. */
static void test_accordion_measure(void)
{
    float width, height, text_width, text_height;
    add_accordion();
    primitives_measure_text(engine, HUD_STR("Outline"), &text_width, &text_height);
    float line = text_height > 16 ? text_height : 16;
    widgets_measure(s, st, engine, item_a, &width, &height);
    CHECK(width == 36 && height == line + 20);
    store_set(s, item_a, HUD_KEY_TITLE, hud_string(HUD_STR("Outline")));
    widgets_measure(s, st, engine, item_a, &width, &height);
    CHECK(width == 16 + 10 + text_width + 20 && height == line + 20);
    store_set(s, item_a, HUD_KEY_PADDING, hud_number(4));
    store_set(s, item_a, HUD_KEY_GAP, hud_number(2));
    widgets_measure(s, st, engine, item_a, &width, &height);
    CHECK(width == 16 + 2 + text_width + 8 && height == line + 8);
    widgets_measure(s, st, engine, accordion, &width, &height);
    CHECK(width == 0 && height == 0);
    store_delete(s, accordion_window);
}

/* A click on an item makes it the one the keys are on, and asks to open or
   close it, which is left to the caller. It keeps no parts. */
static void test_accordion_pointer(void)
{
    add_accordion();
    hud_placed list[] = {{item_a, {0, 0, 100, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
                         {item_b, {0, 40, 100, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}};
    store_set(s, item_b, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_HOVERED));
    CHECK(widgets_pointer(s, st, list, 2, 50, 50, HUD_NO_HANDLE) == WIDGETS_NO_PART && !store_exists(s, current()));
    CHECK(!store_get(s, item_b, HUD_KEY_WIDGET_PART));
    CHECK(widgets_pointer(s, st, list, 2, 50, 50, item_b) == WIDGETS_OPEN && hud_handle_equal(current(), item_b));
    CHECK(!store_get(s, item_b, HUD_KEY_OPEN));
    /* Again, open or not: it asks each time. */
    store_set(s, item_b, HUD_KEY_OPEN, hud_bool(true));
    CHECK(widgets_pointer(s, st, list, 2, 50, 50, item_b) == WIDGETS_OPEN && hud_handle_equal(current(), item_b));
    CHECK(widgets_pointer(s, st, list, 2, 50, 10, item_a) == WIDGETS_OPEN && hud_handle_equal(current(), item_a));
    /* Not a middle press. */
    CHECK(widgets_middle(s, item_a) == WIDGETS_NO_PART);
    store_delete(s, accordion_window);
}

/* Up and Down move between the items past disabled ones without wrapping,
   Home and End to the ends, and Enter and Space ask to open or close the
   one the keys are on, unless it is disabled. Left and Right do nothing. */
static void test_accordion_keys(void)
{
    hud_handle item;
    add_accordion();
    store_set(s, item_b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_ENTER, &item) == WIDGETS_NO_PART && !store_exists(s, item));
    store_set(s, accordion, HUD_KEY_SELECTED, hud_handle_value(item_a));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, item_c) &&
          hud_handle_equal(current(), item_c));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_DOWN, &item) == WIDGETS_NO_PART && !store_exists(s, item));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_UP, &item) == WIDGETS_SELECT && hud_handle_equal(item, item_a));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_UP, &item) == WIDGETS_NO_PART);
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_END, &item) == WIDGETS_SELECT && hud_handle_equal(item, item_c));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_HOME, &item) == WIDGETS_SELECT && hud_handle_equal(item, item_a));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_LEFT, &item) == WIDGETS_NO_PART &&
          widgets_key(s, accordion, WIDGETS_KEY_RIGHT, &item) == WIDGETS_NO_PART && hud_handle_equal(current(), item_a));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_ENTER, &item) == WIDGETS_OPEN && hud_handle_equal(item, item_a));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_SPACE, &item) == WIDGETS_OPEN && hud_handle_equal(item, item_a));
    CHECK(!store_get(s, item_a, HUD_KEY_OPEN));
    /* Disabled, or not one of its items: nothing to open. */
    store_set(s, accordion, HUD_KEY_SELECTED, hud_handle_value(item_b));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_ENTER, &item) == WIDGETS_NO_PART && !store_exists(s, item));
    store_set(s, accordion, HUD_KEY_SELECTED, hud_handle_value(accordion_window));
    CHECK(widgets_key(s, accordion, WIDGETS_KEY_SPACE, &item) == WIDGETS_NO_PART);
    /* An item is no control. */
    CHECK(widgets_key(s, item_a, WIDGETS_KEY_DOWN, &item) == WIDGETS_NO_PART);
    store_delete(s, accordion_window);
}

/* The control of an item, and the other open item an item opened in a
   single accordion closes. */
static void test_accordion_single(void)
{
    add_accordion();
    CHECK(hud_handle_equal(widgets_control(s, item_b), accordion));
    CHECK(!store_exists(s, widgets_control(s, accordion)) && !store_exists(s, widgets_control(s, HUD_NO_HANDLE)));
    store_set(s, item_a, HUD_KEY_OPEN, hud_bool(true));
    store_set(s, item_c, HUD_KEY_OPEN, hud_bool(true));
    /* Not single. */
    CHECK(!store_exists(s, widgets_single(s, item_a)));
    store_set(s, accordion, HUD_KEY_SINGLE, hud_bool(true));
    CHECK(hud_handle_equal(widgets_single(s, item_a), item_c) && hud_handle_equal(widgets_single(s, item_c), item_a));
    /* A closed one closes nothing. */
    CHECK(!store_exists(s, widgets_single(s, item_b)));
    store_set(s, item_c, HUD_KEY_OPEN, hud_bool(false));
    CHECK(!store_exists(s, widgets_single(s, item_a)));
    CHECK(!store_exists(s, widgets_single(s, accordion)));
    store_delete(s, accordion_window);
}

/* An item's box, its arrow, right while closed and down while open, in its
   color, and its title after it. The accordion draws its box. */
static void test_accordion_draw(void)
{
    size_t count;
    const hud_draw *d;
    image_library *images = image_library_new();
    add_accordion();
    store_set(s, item_a, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    store_set(s, item_a, HUD_KEY_TITLE, hud_string(HUD_STR("Notes")));
    hud_placed placed = {item_a, {0, 0, 200, 40}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false, {0, 0}};
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
    d = paint_list(p, &count);
    CHECK(count > 2 && d[0].kind == HUD_DRAW_BOX && d[0].color == 0x336699FF);
    CHECK(d[1].kind == HUD_DRAW_TINTED_IMAGE && d[1].color == 0x111827FF && d[1].rect.x == 10 && d[1].rect.y == 12 &&
          d[1].rect.width == 16);
    for (size_t i = 2; i < count; i++)
        CHECK(d[i].kind == HUD_DRAW_GLYPH && d[i].color == 0x111827FF && d[i].rect.x >= 36);
    /* The arrow turns: another picture. */
    size_t image_count;
    const hud_image *picture = paint_images(p, &image_count);
    CHECK(image_count == 1 && picture->width == 16 && picture->height == 16);
    uint32_t right[16 * 16];
    memcpy(right, picture->pixels, sizeof right);
    store_set(s, item_a, HUD_KEY_OPEN, hud_bool(true));
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images, placed, 1));
    picture = paint_images(p, &image_count);
    CHECK(image_count == 1 && picture->width == 16 && memcmp(right, picture->pixels, sizeof right) != 0);
    store_set(s, accordion, HUD_KEY_BACKGROUND, hud_number(0x445566FF));
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images,
                       (hud_placed){accordion, {0, 0, 200, 90}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, 1));
    d = paint_list(p, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_BOX && d[0].color == 0x445566FF && d[0].rect.height == 90);
    store_delete(s, accordion_window);
    image_library_free(images);
}

/* A tree with items a, which holds a1 and a2, which holds a2x, then b,
   which may open, and c, in a window. */
static hud_handle tree_window, tree, row_a, row_a1, row_a2, row_a2x, row_b, row_c;

static void add_tree(void)
{
    tree_window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("t"));
    tree = store_create(s, tree_window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 6, HUD_STR(""));
    row_a = store_create(s, tree, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("a"));
    store_create(s, row_a, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES, HUD_STR(""));
    row_a1 = store_create(s, row_a, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("a1"));
    row_a2 = store_create(s, row_a, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("a2"));
    row_a2x = store_create(s, row_a2, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("a2x"));
    row_b = store_create(s, tree, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("b"));
    store_set(s, row_b, HUD_KEY_EXPANDABLE, hud_bool(true));
    row_c = store_create(s, tree, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 7, HUD_STR("c"));
}

static hud_handle tree_selected(void)
{
    const hud_value *value = store_get(s, tree, HUD_KEY_SELECTED);
    return value && value->type == HUD_VALUE_HANDLE ? value->as.handle : HUD_NO_HANDLE;
}

/* An item's title is its indent, its depth by the tree's indent, and its
   arrow's place, an icon high. Its control is its tree, at any depth. */
static void test_tree_measure(void)
{
    float width, height;
    add_tree();
    widgets_measure(s, st, engine, row_a, &width, &height);
    CHECK(width == 16 && height == 16);
    widgets_measure(s, st, engine, row_a2x, &width, &height);
    CHECK(width == 2 * 16 + 16 && height == 16);
    store_set(s, tree, HUD_KEY_INDENT, hud_number(10));
    widgets_measure(s, st, engine, row_a2x, &width, &height);
    CHECK(width == 2 * 10 + 16);
    widgets_measure(s, st, engine, tree, &width, &height);
    CHECK(width == 0 && height == 0);
    CHECK(hud_handle_equal(widgets_control(s, row_a2x), tree) && hud_handle_equal(widgets_control(s, row_c), tree));
    CHECK(!store_exists(s, widgets_control(s, tree)));
    store_delete(s, tree_window);
}

static widgets_part row_pointer(hud_handle row, int state, float x, bool clicked)
{
    hud_placed placed = {row, {0, 0, 200, 24}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
    store_set(s, row, HUD_KEY_WIDGET_STATE, hud_number(state));
    return widgets_pointer(s, st, &placed, 1, x, 12, clicked ? row : HUD_NO_HANDLE);
}

/* A click on a row selects it, and one on its arrow, from its padding and
   indent and as wide as an icon, asks to open or close it. A double press
   on a row that can open asks the same, and on one that cannot activates
   it, but not on its arrow, nor on a row not pressed or disabled. */
static void test_tree_pointer(void)
{
    add_tree();
    /* a's arrow is at 8 to 24. */
    CHECK(row_pointer(row_a, WIDGET_PRESSED, 30, false) == WIDGETS_NO_PART);
    CHECK(widgets_double(s, row_a) == WIDGETS_OPEN);
    CHECK(row_pointer(row_a, WIDGET_HOVERED, 30, true) == WIDGETS_SELECT && hud_handle_equal(tree_selected(), row_a));
    CHECK(row_pointer(row_a, WIDGET_PRESSED, 30, false) == WIDGETS_NO_PART);
    CHECK(row_pointer(row_a, WIDGET_HOVERED, 30, true) == WIDGETS_NO_PART);
    CHECK(row_pointer(row_a, WIDGET_PRESSED, 10, false) == WIDGETS_NO_PART && widgets_double(s, row_a) == WIDGETS_NO_PART);
    CHECK(row_pointer(row_a, WIDGET_HOVERED, 10, true) == WIDGETS_OPEN && !store_get(s, row_a, HUD_KEY_OPEN));
    /* Pressed on the arrow, released on the row: no click. */
    CHECK(row_pointer(row_a, WIDGET_PRESSED, 10, false) == WIDGETS_NO_PART);
    CHECK(row_pointer(row_a, WIDGET_HOVERED, 30, true) == WIDGETS_NO_PART);
    /* c has no arrow, and is activated. a2x is set in, so its arrow is not at 10. */
    CHECK(row_pointer(row_c, WIDGET_PRESSED, 10, false) == WIDGETS_NO_PART && widgets_double(s, row_c) == WIDGETS_ACTIVATE);
    CHECK(row_pointer(row_c, WIDGET_HOVERED, 10, true) == WIDGETS_SELECT && hud_handle_equal(tree_selected(), row_c));
    CHECK(row_pointer(row_b, WIDGET_PRESSED, 30, false) == WIDGETS_NO_PART && widgets_double(s, row_b) == WIDGETS_OPEN);
    store_set(s, row_b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(widgets_double(s, row_b) == WIDGETS_NO_PART);
    store_set(s, row_c, HUD_KEY_WIDGET_PART, hud_none());
    CHECK(widgets_double(s, row_c) == WIDGETS_NO_PART && widgets_double(s, tree) == WIDGETS_NO_PART);
    store_delete(s, tree_window);
}

/* Up and Down move through the rows that show, past disabled ones, without
   wrapping, from none to the first or the last; Home and End to the ends.
   Right opens a row, or goes to its first item, and Left closes it, or
   goes to the item that holds it. Enter opens or closes a row that can
   open, and activates one that cannot. Space does nothing. */
static void test_tree_keys(void)
{
    hud_handle item;
    add_tree();
    CHECK(widgets_key(s, tree, WIDGETS_KEY_ENTER, &item) == WIDGETS_NO_PART && !store_exists(s, item));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_UP, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_c));
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(HUD_NO_HANDLE));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a));
    /* a is closed: its items do not show. */
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_b));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_UP, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_UP, &item) == WIDGETS_NO_PART && hud_handle_equal(tree_selected(), row_a));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_RIGHT, &item) == WIDGETS_OPEN && hud_handle_equal(item, row_a));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_LEFT, &item) == WIDGETS_NO_PART);
    store_set(s, row_a, HUD_KEY_OPEN, hud_bool(true));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_LEFT, &item) == WIDGETS_OPEN && hud_handle_equal(item, row_a));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_RIGHT, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a1));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_RIGHT, &item) == WIDGETS_NO_PART);
    CHECK(widgets_key(s, tree, WIDGETS_KEY_ENTER, &item) == WIDGETS_ACTIVATE && hud_handle_equal(item, row_a1));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_SPACE, &item) == WIDGETS_NO_PART);
    CHECK(widgets_key(s, tree, WIDGETS_KEY_LEFT, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a));
    store_set(s, row_a2, HUD_KEY_OPEN, hud_bool(true));
    store_set(s, row_b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a1));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a2));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_ENTER, &item) == WIDGETS_OPEN && hud_handle_equal(item, row_a2));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a2x));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_DOWN, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_c));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_HOME, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_END, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_c));
    /* Disabled: neither opened nor activated, nor gone to. */
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(row_b));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_ENTER, &item) == WIDGETS_NO_PART &&
          widgets_key(s, tree, WIDGETS_KEY_RIGHT, &item) == WIDGETS_NO_PART);
    store_set(s, row_a2x, HUD_KEY_DISABLED, hud_bool(true));
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(row_c));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_UP, &item) == WIDGETS_SELECT && hud_handle_equal(item, row_a2));
    /* Not one of its items. */
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(tree_window));
    CHECK(widgets_key(s, tree, WIDGETS_KEY_ENTER, &item) == WIDGETS_NO_PART);
    CHECK(widgets_key(s, row_a, WIDGETS_KEY_DOWN, &item) == WIDGETS_NO_PART);
    store_delete(s, tree_window);
}

/* A row's box, and its arrow only if it can open, right while closed and
   down while open, set in by its padding and indent and centred across it. */
static void test_tree_draw(void)
{
    size_t count;
    const hud_draw *d;
    image_library *images = image_library_new();
    add_tree();
    store_set(s, row_a2, HUD_KEY_BACKGROUND, hud_number(0x336699FF));
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images,
                       (hud_placed){row_a2, {0, 0, 200, 30}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false, {0, 0}}, 1));
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_BOX && d[0].color == 0x336699FF);
    CHECK(d[1].kind == HUD_DRAW_TINTED_IMAGE && d[1].color == 0x111827FF && d[1].rect.x == 8 + 16 &&
          d[1].rect.y == 7 && d[1].rect.width == 16);
    paint_begin(p, 1);
    CHECK(widgets_draw(s, st, p, engine, images,
                       (hud_placed){row_c, {0, 0, 200, 30}, HUD_NO_CLIP, 0, 0x111827FF, {0, 0}, false, {0, 0}}, 1));
    d = paint_list(p, &count);
    for (size_t i = 0; i < count; i++)
        CHECK(d[i].kind != HUD_DRAW_TINTED_IMAGE);
    store_delete(s, tree_window);
    image_library_free(images);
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
    test_tab_measure();
    test_tab_pointer();
    test_tab_middle();
    test_tab_select();
    test_tab_draw();
    test_accordion_measure();
    test_accordion_pointer();
    test_accordion_keys();
    test_accordion_single();
    test_accordion_draw();
    test_tree_measure();
    test_tree_pointer();
    test_tree_keys();
    test_tree_draw();
    text_free(engine);
    paint_free(p);
    style_free(st);
    store_free(s);
    return 0;
}
