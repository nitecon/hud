#include "layout.h"
#include "image.h"
#include "paint.h"
#include "primitives.h"
#include "store.h"
#include "style.h"
#include "test.h"
#include "text.h"
#include "widgets.h"

#include <string.h>

static void test_types(void)
{
    const hud_type *type;

    type = layout_type(HUD_STR("row"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("row")));
    CHECK(type->id == 0x100);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 3);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("drop_between")) &&
          type->properties[2].key == HUD_KEY_DROP_BETWEEN && type->properties[2].kind == HUD_PROPERTY_BOOL);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("gap")) && type->properties[1].key == HUD_KEY_GAP &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(type->padding == 0 && type->gap == 10);

    type = layout_type(HUD_STR("column"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("column")));
    CHECK(type->id == 0x101);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 3);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("drop_between")) &&
          type->properties[2].key == HUD_KEY_DROP_BETWEEN && type->properties[2].kind == HUD_PROPERTY_BOOL);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("gap")) && type->properties[1].key == HUD_KEY_GAP &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(type->padding == 0 && type->gap == 10);

    type = layout_type(HUD_STR("panel"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("panel")));
    CHECK(type->id == 0x102);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 7);
    CHECK(hud_str_equal(type->properties[6].name, HUD_STR("border")) && type->properties[6].key == HUD_KEY_BORDER);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[5].name, HUD_STR("drag_window")) &&
          type->properties[5].key == HUD_KEY_DRAG_WINDOW && type->properties[5].kind == HUD_PROPERTY_BOOL);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("background")) && type->properties[1].key == HUD_KEY_BACKGROUND &&
          type->properties[1].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("radius")) && type->properties[2].key == HUD_KEY_RADIUS &&
          type->properties[2].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("elevation")) && type->properties[3].key == HUD_KEY_ELEVATION &&
          type->properties[3].kind == HUD_PROPERTY_ELEVATION);
    CHECK(hud_str_equal(type->properties[4].name, HUD_STR("shadow")) && type->properties[4].key == HUD_KEY_SHADOW &&
          type->properties[4].kind == HUD_PROPERTY_SHADOW);
    CHECK(type->padding == 10 && type->gap == 0);

    type = layout_type(HUD_STR("dock"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("dock")));
    CHECK(type->id == 0x103);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 8);
    CHECK(hud_str_equal(type->properties[7].name, HUD_STR("border")) && type->properties[7].key == HUD_KEY_BORDER);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[6].name, HUD_STR("drag_window")) &&
          type->properties[6].key == HUD_KEY_DRAG_WINDOW && type->properties[6].kind == HUD_PROPERTY_BOOL);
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
    CHECK(type->padding == 0 && type->gap == 0);

    /* A canvas has only padding of its own. Its children have x and y. */
    type = layout_type(HUD_STR("canvas"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("canvas")));
    CHECK(type->id == 0x104);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 1);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(type->padding == 0 && type->gap == 0);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"row", "column", "panel", "dock", "canvas", "scroll"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        hud_str name = {names[i], strlen(names[i])};
        type = layout_type(name);
        CHECK(type && type->id >= 0x100 && type->id < 0x200);
        for (size_t j = 0; j < i; j++) {
            hud_str other = {names[j], strlen(names[j])};
            CHECK(layout_type(other)->id != type->id);
        }
    }

    CHECK(!layout_type(HUD_STR("nothing")));
    CHECK(!layout_type(HUD_STR("")));
    CHECK(!layout_type(HUD_STR("rows")));
    CHECK(!layout_type(HUD_STR("button")));
    CHECK(!layout_type(HUD_STR("box")));

    /* Lookup by ID finds the same type, and nothing outside the module. */
    CHECK(layout_type_by_id(layout_type(HUD_STR("row"))->id) == layout_type(HUD_STR("row")));
    CHECK(layout_type_by_id(layout_type(HUD_STR("column"))->id) == layout_type(HUD_STR("column")));
    CHECK(layout_type_by_id(layout_type(HUD_STR("panel"))->id) == layout_type(HUD_STR("panel")));
    CHECK(layout_type_by_id(layout_type(HUD_STR("dock"))->id) == layout_type(HUD_STR("dock")));
    CHECK(layout_type_by_id(layout_type(HUD_STR("canvas"))->id) == layout_type(HUD_STR("canvas")));
    CHECK(!layout_type_by_id(0));
    CHECK(!layout_type_by_id(1));
    CHECK(!layout_type_by_id(0x200));
    CHECK(!layout_type_by_id(0x300));
    CHECK(!layout_type_by_id(0x106));

    /* A scroll is a column by default, with no spacing of its own. */
    type = layout_type(HUD_STR("scroll"));
    CHECK(type && type->id == 0x105 && type->has_children && type->event_count == 0);
    CHECK(type->padding == 0 && type->gap == 0);
    CHECK(layout_type_by_id(0x105) == type);
    static const char *const scroll_properties[] = {"padding", "gap", "background", "color", "axis", "bar", "scroll"};
    CHECK(type->property_count == sizeof scroll_properties / sizeof *scroll_properties);
    for (size_t i = 0; i < type->property_count; i++)
        CHECK(hud_str_equal(type->properties[i].name, (hud_str){scroll_properties[i], strlen(scroll_properties[i])}));
    CHECK(hud_find_property(type, HUD_STR("axis"))->kind == HUD_PROPERTY_AXIS);
    CHECK(hud_find_property(type, HUD_STR("scroll"))->kind == HUD_PROPERTY_SCROLL);
    CHECK(hud_has_key(type, HUD_KEY_SCROLL_Y) && hud_has_key(type, HUD_KEY_COLOR));
    CHECK(!hud_has_key(layout_type(HUD_STR("column")), HUD_KEY_SCROLL_Y));
}

/* Measuring and arranging */

#define NONE HUD_NO_HANDLE

enum { ROW = HUD_LAYOUT_TYPES, COLUMN, PANEL, DOCK, CANVAS, SCROLL };
enum { BUTTON = HUD_WIDGET_TYPES, TABS = HUD_WIDGET_TYPES + 2, TAB, ACCORDION, FOLD, TREE, TREE_ITEM };
enum { BOX = HUD_PRIMITIVE_TYPES, TEXT, HEADING, DIVIDER, IMAGE };

static hud_store *s;
static hud_layout *l;
static hud_style *st;
static text_engine *engine;
static image_library *images;
static const hud_placed *placed;
static size_t count;

static hud_handle window_new(const char *name, double width, double height)
{
    hud_handle window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, (hud_str){name, strlen(name)});
    store_set(s, window, HUD_KEY_WIDTH, hud_number(width));
    store_set(s, window, HUD_KEY_HEIGHT, hud_number(height));
    return window;
}

/* A window without padding, for tests of other things. */
static hud_handle window_bare(const char *name, double width, double height)
{
    hud_handle window = window_new(name, width, height);
    store_set(s, window, HUD_KEY_PADDING, hud_number(0));
    return window;
}

static hud_handle add(hud_handle parent, uint16_t type)
{
    return store_create(s, parent, NONE, type, HUD_STR(""));
}

static hud_handle add_sized(hud_handle parent, uint16_t type, double width, double height)
{
    hud_handle node = add(parent, type);
    if (width >= 0)
        store_set(s, node, HUD_KEY_WIDTH, hud_number(width));
    if (height >= 0)
        store_set(s, node, HUD_KEY_HEIGHT, hud_number(height));
    return node;
}

static void set(hud_handle node, uint16_t key, double value)
{
    store_set(s, node, key, hud_number(value));
}

/* Arranges for drawing at the scale. */
static void arrange_at(hud_handle window, float scale)
{
    placed = layout_arrange(l, s, st, engine, images, scale, window, false, &count);
}

/* Arranges sections that open or close as they end. */
static void arrange_final(hud_handle window)
{
    placed = layout_arrange(l, s, st, engine, images, 1, window, true, &count);
}

static void arrange(hud_handle window)
{
    arrange_at(window, 1);
}

static bool is_at(size_t i, hud_handle node, float x, float y, float width, float height)
{
    if (i >= count)
        return false;
    const hud_placed *p = &placed[i];
    return hud_handle_equal(p->node, node) && p->rect.x == x && p->rect.y == y &&
           p->rect.width == width && p->rect.height == height;
}

static bool near(float a, float b)
{
    return a - b < 0.001f && b - a < 0.001f;
}

/* As is_at, for sizes from text, which may be added up in another order. */
static bool is_near(size_t i, hud_handle node, float x, float y, float width, float height)
{
    if (i >= count)
        return false;
    const hud_placed *p = &placed[i];
    return hud_handle_equal(p->node, node) && near(p->rect.x, x) && near(p->rect.y, y) &&
           near(p->rect.width, width) && near(p->rect.height, height);
}

static void begin(void)
{
    s = store_new();
}

static void end(void)
{
    store_free(s);
}

/* A bar and a growing panel are 10 from every window edge and from each
   other: the window has padding, and the column only a gap. */
static void test_default_spacing(void)
{
    begin();
    hud_handle w = window_new("w", 480, 320);
    hud_handle column = add(w, COLUMN);
    hud_handle bar = add_sized(column, PANEL, -1, 30);
    hud_handle panel = add(column, PANEL);
    set(panel, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(count == 3);
    CHECK(is_at(0, column, 10, 10, 460, 300));
    CHECK(is_at(1, bar, 10, 10, 460, 30));
    CHECK(is_at(2, panel, 10, 50, 460, 260));

    /* The same in a row, on the other axis. */
    hud_handle w2 = window_new("w2", 320, 480);
    hud_handle row = add(w2, ROW);
    bar = add_sized(row, PANEL, 30, -1);
    panel = add(row, PANEL);
    set(panel, HUD_KEY_GROW, 1);
    arrange(w2);
    CHECK(count == 3);
    CHECK(is_at(0, row, 10, 10, 300, 460));
    CHECK(is_at(1, bar, 10, 10, 30, 460));
    CHECK(is_at(2, panel, 50, 10, 260, 460));

    /* Nesting rows and columns never pushes content inwards, but a panel's
       padding does. */
    hud_handle w3 = window_new("w3", 200, 100);
    hud_handle outer = add(w3, COLUMN);
    hud_handle inner = add(outer, ROW);
    hud_handle innermost = add(inner, COLUMN);
    hud_handle box = add_sized(innermost, BOX, 20, 20);
    hud_handle framed = add(inner, PANEL);
    hud_handle framed_box = add_sized(framed, BOX, 20, 20);
    arrange(w3);
    CHECK(is_at(3, box, 10, 10, 20, 20));
    CHECK(is_at(4, framed, 40, 10, 40, 40)); /* after the row's gap, and fitted to its padding */
    CHECK(is_at(5, framed_box, 50, 20, 20, 20));
    end();
}

/* The window's padding insets the root, and may be set, including to 0. */
static void test_window_padding(void)
{
    begin();
    hud_handle w = window_new("w", 200, 100);
    hud_handle root = add(w, PANEL);
    arrange(w);
    CHECK(is_at(0, root, 10, 10, 180, 80));
    set(w, HUD_KEY_PADDING, 0);
    arrange(w);
    CHECK(is_at(0, root, 0, 0, 200, 100));
    set(w, HUD_KEY_PADDING, 25);
    arrange(w);
    CHECK(is_at(0, root, 25, 25, 150, 50));
    /* More than half the window leaves the root no space, not less than none. */
    set(w, HUD_KEY_PADDING, 60);
    arrange(w);
    CHECK(is_at(0, root, 60, 60, 80, 0));
    store_set(s, w, HUD_KEY_PADDING, hud_none());
    arrange(w);
    CHECK(is_at(0, root, 10, 10, 180, 80));

    /* Sections reach the window's edges, unless it has a padding. */
    hud_handle w2 = window_new("w2", 200, 100);
    hud_handle dock = add(w2, layout_type(HUD_STR("dock"))->id);
    arrange(w2);
    CHECK(is_at(0, dock, 0, 0, 200, 100));
    set(w2, HUD_KEY_PADDING, 10);
    arrange(w2);
    CHECK(is_at(0, dock, 10, 10, 180, 80));
    /* A dock further in changes nothing. */
    hud_handle w3 = window_new("w3", 200, 100);
    hud_handle panel = add(w3, PANEL);
    add(panel, layout_type(HUD_STR("dock"))->id);
    arrange(w3);
    CHECK(is_at(0, panel, 10, 10, 180, 80));
    end();
}

static void test_set_spacing(void)
{
    begin();
    hud_handle w = window_bare("w", 480, 320);
    hud_handle column = add(w, COLUMN);
    hud_handle bar = add_sized(column, PANEL, -1, 30);
    hud_handle panel = add(column, PANEL);
    set(panel, HUD_KEY_GROW, 1);

    set(column, HUD_KEY_PADDING, 0);
    set(column, HUD_KEY_GAP, 0);
    arrange(w);
    CHECK(count == 3);
    CHECK(is_at(1, bar, 0, 0, 480, 30));
    CHECK(is_at(2, panel, 0, 30, 480, 290)); /* its natural 20 is its own default padding */

    set(column, HUD_KEY_PADDING, 5);
    set(column, HUD_KEY_GAP, 7);
    arrange(w);
    CHECK(is_at(1, bar, 5, 5, 470, 30));
    CHECK(is_at(2, panel, 5, 42, 470, 273));

    /* A panel's padding, set to 0 and to another value. */
    hud_handle box = add(bar, BOX);
    set(bar, HUD_KEY_PADDING, 0);
    arrange(w);
    CHECK(is_at(2, box, 5, 5, 470, 30));
    set(bar, HUD_KEY_PADDING, 3);
    arrange(w);
    CHECK(is_at(2, box, 8, 8, 464, 24));

    /* A panel's gap does nothing: its children overlap. */
    set(bar, HUD_KEY_GAP, 50);
    hud_handle box2 = add(bar, BOX);
    arrange(w);
    CHECK(is_at(2, box, 8, 8, 464, 24));
    CHECK(is_at(3, box2, 8, 8, 464, 24));
    end();
}

static void test_main_axis_sizes(void)
{
    begin();
    hud_handle w = window_bare("w", 500, 100);
    hud_handle row = add(w, ROW);
    set(row, HUD_KEY_PADDING, 0);
    set(row, HUD_KEY_GAP, 0);
    hud_handle fixed = add_sized(row, BOX, 100, -1);
    hud_handle natural = add(row, PANEL);
    hud_handle one = add(row, BOX);
    hud_handle three = add(row, BOX);
    set(one, HUD_KEY_GROW, 1);
    set(three, HUD_KEY_GROW, 3);
    arrange(w);
    CHECK(count == 5);
    CHECK(is_at(1, fixed, 0, 0, 100, 100));
    CHECK(is_at(2, natural, 100, 0, 20, 100));
    CHECK(is_at(3, one, 120, 0, 95, 100));
    CHECK(is_at(4, three, 215, 0, 285, 100));

    /* Natural size from content: padding twice plus the child. */
    hud_handle box = add_sized(natural, BOX, 40, 30);
    arrange(w);
    CHECK(is_at(2, natural, 100, 0, 60, 100));
    CHECK(is_at(3, box, 110, 10, 40, 30));
    CHECK(is_at(4, one, 160, 0, 85, 100));
    CHECK(is_at(5, three, 245, 0, 255, 100));

    /* Grow on top of a set size. */
    hud_handle w2 = window_bare("w2", 300, 100);
    hud_handle row2 = add(w2, ROW);
    set(row2, HUD_KEY_PADDING, 0);
    set(row2, HUD_KEY_GAP, 0);
    hud_handle a = add_sized(row2, BOX, 50, -1);
    hud_handle b = add(row2, BOX);
    set(a, HUD_KEY_GROW, 1);
    set(b, HUD_KEY_GROW, 1);
    arrange(w2);
    CHECK(is_at(1, a, 0, 0, 175, 100));
    CHECK(is_at(2, b, 175, 0, 125, 100));

    /* No space left over: nothing grows or shrinks, and the rest overflows. */
    store_set(s, w2, HUD_KEY_WIDTH, hud_number(100));
    store_set(s, a, HUD_KEY_WIDTH, hud_number(60));
    store_set(s, b, HUD_KEY_WIDTH, hud_number(60));
    arrange(w2);
    CHECK(is_at(1, a, 0, 0, 60, 100));
    CHECK(is_at(2, b, 60, 0, 60, 100));

    /* Space exactly used up. */
    store_set(s, b, HUD_KEY_WIDTH, hud_number(40));
    arrange(w2);
    CHECK(is_at(1, a, 0, 0, 60, 100));
    CHECK(is_at(2, b, 60, 0, 40, 100));
    end();
}

static void test_cross_axis(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 200);
    hud_handle column = add(w, COLUMN);
    hud_handle fixed = add_sized(column, BOX, 50, 20);
    hud_handle filled = add_sized(column, BOX, -1, 20);
    arrange(w);
    CHECK(is_at(1, fixed, 0, 0, 50, 20));
    CHECK(is_at(2, filled, 0, 30, 200, 20));

    hud_handle w2 = window_bare("w2", 200, 200);
    hud_handle row = add(w2, ROW);
    fixed = add_sized(row, BOX, 20, 50);
    filled = add_sized(row, BOX, 20, -1);
    arrange(w2);
    CHECK(is_at(1, fixed, 0, 0, 20, 50));
    CHECK(is_at(2, filled, 30, 0, 20, 200));
    end();
}

static void test_single_area_types(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle panel = add(w, PANEL);
    arrange(w);
    CHECK(count == 1);
    CHECK(is_at(0, panel, 0, 0, 200, 100));

    /* Several children overlap, each filling the area or keeping its set size. */
    hud_handle a = add(panel, BOX);
    hud_handle b = add_sized(panel, BOX, 30, 40);
    hud_handle c = add_sized(panel, BOX, -1, 40);
    arrange(w);
    CHECK(count == 4);
    CHECK(is_at(1, a, 10, 10, 180, 80));
    CHECK(is_at(2, b, 10, 10, 30, 40));
    CHECK(is_at(3, c, 10, 10, 180, 40));
    end();
}

static hud_handle add_text(hud_handle parent, const char *string)
{
    hud_handle node = add(parent, TEXT);
    store_set(s, node, HUD_KEY_TEXT, hud_string((hud_str){string, strlen(string)}));
    return node;
}

static text_metrics measure_text(const char *string, float size)
{
    return text_measure(engine, (hud_str){string, strlen(string)}, TEXT_SANS, size);
}

static void test_button(void)
{
    begin();
    /* With no children, just its padding, and filling across a column. */
    hud_handle w = window_bare("w", 300, 200);
    hud_handle column = add(w, COLUMN);
    hud_handle empty = add(column, BUTTON);
    arrange(w);
    CHECK(is_at(1, empty, 0, 0, 300, 20));

    /* One child is centred both ways in a button of a set size. */
    hud_handle sized = add_sized(column, BUTTON, 200, 60);
    hud_handle label = add_text(sized, "OK");
    text_metrics m = measure_text("OK", 14);
    arrange(w);
    CHECK(is_at(2, sized, 0, 30, 200, 60));
    CHECK(is_near(3, label, 10 + (180 - m.width) / 2, 40 + (40 - m.line_height) / 2, m.width, m.line_height));

    /* Without a size, it fits the child and its padding. */
    hud_handle fitted = add(column, BUTTON);
    hud_handle fitted_label = add_text(fitted, "Save");
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle row = add(w2, ROW);
    hud_handle in_row = add(row, BUTTON);
    hud_handle row_label = add_text(in_row, "Save");
    m = measure_text("Save", 14);
    arrange(w);
    CHECK(is_near(4, fitted, 0, 100, 300, 20 + m.line_height));
    CHECK(is_near(5, fitted_label, 10 + (280 - m.width) / 2, 110, m.width, m.line_height));
    arrange(w2);
    CHECK(is_near(1, in_row, 0, 0, 20 + m.width, 200));
    CHECK(is_near(2, row_label, 10, 10 + (180 - m.line_height) / 2, m.width, m.line_height));

    /* Several children sit in a row with the default gap between them,
       centred as one group along it, and each centred across it. */
    store_delete(s, label);
    hud_handle a = add(sized, BOX);
    hud_handle b = add_sized(sized, BOX, 30, 40);
    hud_handle c = add_sized(sized, BOX, 20, 10);
    arrange(w);
    CHECK(is_at(3, a, 10 + 55, 40 + 20, 0, 0));
    CHECK(is_at(4, b, 10 + 65, 40, 30, 40));
    CHECK(is_at(5, c, 10 + 105, 40 + 15, 20, 10));

    /* Their natural size, plus gaps and padding, without a set size. */
    store_set(s, sized, HUD_KEY_WIDTH, hud_none());
    store_set(s, sized, HUD_KEY_HEIGHT, hud_none());
    arrange(w);
    CHECK(is_at(2, sized, 0, 30, 300, 60));
    CHECK(is_at(4, b, 10 + 115, 40, 30, 40));

    /* Its own padding, and a child that grows takes the space instead. */
    set(sized, HUD_KEY_PADDING, 0);
    set(a, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(is_at(2, sized, 0, 30, 300, 40));
    CHECK(is_at(3, a, 0, 50, 230, 0));
    CHECK(is_at(4, b, 240, 30, 30, 40));
    CHECK(is_at(5, c, 280, 45, 20, 10));

    /* Content larger than a set size stays centred and overflows evenly. */
    store_set(s, a, HUD_KEY_GROW, hud_none());
    store_set(s, sized, HUD_KEY_PADDING, hud_none());
    set(sized, HUD_KEY_WIDTH, 40);
    set(sized, HUD_KEY_HEIGHT, 30);
    arrange(w);
    CHECK(is_at(2, sized, 0, 30, 40, 30));
    CHECK(is_at(3, a, -15, 45, 0, 0));
    CHECK(is_at(4, b, -5, 25, 30, 40));
    CHECK(is_at(5, c, 35, 40, 20, 10));
    end();
}

static void test_text(void)
{
    begin();
    hud_handle w = window_new("w", 300, 200);
    hud_handle column = add(w, COLUMN);
    hud_handle across = add_text(column, "Across a column");
    hud_handle row = add(column, ROW);
    hud_handle along = add_text(row, "Along a row");
    hud_handle big = add_text(row, "Big");
    set(big, HUD_KEY_SIZE, 30);
    hud_handle empty = add(row, TEXT);
    hud_handle zero = add_text(row, "Zero");
    set(zero, HUD_KEY_SIZE, 0);
    hud_handle fixed = add_text(column, "Fixed");
    set(fixed, HUD_KEY_WIDTH, 25);
    hud_handle both = add_sized(column, TEXT, 7, 9);

    text_metrics m1 = measure_text("Across a column", 14), m2 = measure_text("Along a row", 14);
    text_metrics m3 = measure_text("Big", 30), m4 = measure_text("", 14), m5 = measure_text("Fixed", 14);
    arrange(w);
    CHECK(count == 9);
    /* Across a column it fills the width; along a row it is as wide as its
       text, and the row is as tall as the tallest line. */
    CHECK(is_near(1, across, 10, 10, 280, m1.line_height));
    float y = 20 + m1.line_height;
    CHECK(is_near(2, row, 10, y, 280, m3.line_height));
    CHECK(is_near(3, along, 10, y, m2.width, m3.line_height));
    CHECK(is_near(4, big, 20 + m2.width, y, m3.width, m3.line_height));
    /* Empty text is a line tall, and size 0 is nothing. */
    CHECK(m4.width == 0 && is_near(5, empty, 30 + m2.width + m3.width, y, 0, m3.line_height));
    CHECK(is_near(6, zero, 40 + m2.width + m3.width, y, 0, m3.line_height));
    /* Set sizes win over the text's. */
    y += 10 + m3.line_height;
    CHECK(is_near(7, fixed, 10, y, 25, m5.line_height));
    CHECK(is_near(8, both, 10, y + m5.line_height + 10, 7, 9));

    /* Changed text changes the size. */
    store_set(s, along, HUD_KEY_TEXT, hud_string(HUD_STR("Along a much longer row")));
    text_metrics longer = measure_text("Along a much longer row", 14);
    arrange(w);
    CHECK(longer.width > m2.width && is_near(3, along, 10, placed[3].rect.y, longer.width, m3.line_height));
    end();
}

static hud_handle add_image(hud_handle parent, const char *name, double width, double height)
{
    hud_handle node = add_sized(parent, IMAGE, width, height);
    store_set(s, node, HUD_KEY_IMAGE, hud_string((hud_str){name, strlen(name)}));
    return node;
}

/* An image has its own size, and with one side set, the other follows it,
   but not a side that is stretched or grows. One not loaded has no size. */
static void test_image(void)
{
    begin();
    hud_handle w = window_new("w", 300, 200);
    hud_handle column = add(w, COLUMN);
    hud_handle own = add_image(column, "hud.folder", -1, -1);
    hud_handle wide = add_image(column, "hud.folder", 48, -1);
    hud_handle row = add(column, ROW);
    hud_handle high = add_image(row, "hud.folder", -1, 16);
    hud_handle grows = add_image(row, "hud.folder", -1, -1);
    set(grows, HUD_KEY_GROW, 1);
    hud_handle missing = add_image(column, "missing", -1, -1);
    hud_handle missing_wide = add_image(column, "missing", 30, -1);
    arrange(w);
    CHECK(count == 8);
    CHECK(is_at(1, own, 10, 10, 280, 24));
    CHECK(is_at(2, wide, 10, 44, 48, 48));
    CHECK(is_at(3, row, 10, 102, 280, 24));
    CHECK(is_at(4, high, 10, 102, 16, 16));
    CHECK(is_at(5, grows, 36, 102, 254, 24));
    CHECK(is_at(6, missing, 10, 136, 280, 0));
    CHECK(is_at(7, missing_wide, 10, 146, 30, 0));
    end();
}

static void test_nested(void)
{
    begin();
    hud_handle w = window_new("w", 400, 300);
    hud_handle column = add(w, COLUMN);
    hud_handle menu = add(column, ROW);
    hud_handle file = add_sized(menu, BUTTON, 80, -1);
    hud_handle edit = add_sized(menu, BUTTON, 80, -1);
    hud_handle body = add(column, ROW);
    set(body, HUD_KEY_GROW, 1);
    hud_handle left = add(body, PANEL);
    hud_handle right = add(body, PANEL);
    set(left, HUD_KEY_GROW, 1);
    set(right, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(count == 7);
    CHECK(is_at(0, column, 10, 10, 380, 280));
    CHECK(is_at(1, menu, 10, 10, 380, 20));
    CHECK(is_at(2, file, 10, 10, 80, 20));
    CHECK(is_at(3, edit, 100, 10, 80, 20));
    CHECK(is_at(4, body, 10, 40, 380, 250));
    CHECK(is_at(5, left, 10, 40, 185, 250));
    CHECK(is_at(6, right, 205, 40, 185, 250));
    end();
}

static void test_edges(void)
{
    begin();
    /* Padding larger than the node: the inner space is empty, not negative. */
    hud_handle w = window_bare("w", 30, 20);
    hud_handle panel = add(w, PANEL);
    set(panel, HUD_KEY_PADDING, 20);
    hud_handle box = add(panel, BOX);
    arrange(w);
    CHECK(is_at(1, box, 20, 20, 0, 0));

    hud_handle w2 = window_bare("w2", 30, 20);
    hud_handle column = add(w2, COLUMN);
    set(column, HUD_KEY_PADDING, 20);
    hud_handle grows = add(column, BOX);
    set(grows, HUD_KEY_GROW, 1);
    arrange(w2);
    CHECK(is_at(1, grows, 20, 20, 0, 0));

    /* The root fills the window whatever its own size properties say. */
    set(column, HUD_KEY_WIDTH, 100);
    set(column, HUD_KEY_HEIGHT, 5);
    set(column, HUD_KEY_GROW, 2);
    arrange(w2);
    CHECK(is_at(0, column, 0, 0, 30, 20));
    /* but its margin insets it. */
    set(column, HUD_KEY_MARGIN, 4);
    arrange(w2);
    CHECK(is_at(0, column, 4, 4, 22, 12));
    end();
}

static void test_order_and_windows(void)
{
    begin();
    hud_handle w = window_new("w", 100, 100);
    hud_handle a = add(w, PANEL);
    hud_handle b = add(a, COLUMN);
    hud_handle c = add(b, BOX);
    hud_handle d = add(b, BOX);
    hud_handle e = add(a, ROW);
    hud_handle f = add(e, BOX);
    hud_handle g = add(a, BOX);
    hud_handle order[] = {a, b, c, d, e, f, g};
    arrange(w);
    CHECK(count == 7);
    for (size_t i = 0; i < count; i++)
        CHECK(hud_handle_equal(placed[i].node, order[i]));

    /* A second window is arranged on its own, at its own size. */
    hud_handle w2 = window_new("w2", 50, 60);
    hud_handle root = add(w2, PANEL);
    arrange(w2);
    CHECK(count == 1);
    CHECK(is_at(0, root, 10, 10, 30, 40));
    arrange(w);
    CHECK(count == 7 && is_at(0, a, 10, 10, 80, 80));

    /* Empty and invalid windows. */
    hud_handle empty = window_new("empty", 100, 100);
    arrange(empty);
    CHECK(count == 0);
    arrange(NONE);
    CHECK(count == 0);
    arrange((hud_handle){12345, 1});
    CHECK(count == 0);
    arrange(a); /* not a window */
    CHECK(count == 0);
    store_delete(s, w2);
    arrange(w2);
    CHECK(count == 0);
    end();
}

static void test_deep_tree_and_reuse(void)
{
    enum { DEPTH = 100000 };
    begin();
    hud_handle w = window_new("deep", 480, 320);
    hud_handle node = w;
    for (int i = 0; i < DEPTH; i++)
        node = add(node, PANEL);
    arrange(w);
    CHECK(count == DEPTH);
    CHECK(is_at(0, store_first_child(s, w), 10, 10, 460, 300));
    CHECK(is_at(1, store_first_child(s, placed[0].node), 20, 20, 440, 280));
    CHECK(is_at(DEPTH - 1, node, 10.0f * (float)DEPTH, 10.0f * (float)DEPTH, 0, 0));
    /* Each panel is cut by the one it is in. */
    CHECK(placed[0].clip == HUD_NO_CLIP && placed[DEPTH - 1].clip == DEPTH - 2);

    /* Arranging again reuses the same memory. */
    const hud_placed *first = placed;
    arrange(w);
    CHECK(placed == first && count == DEPTH);

    /* The same layout then arranges a small window. */
    hud_handle small = window_new("small", 40, 30);
    hud_handle panel = add(small, PANEL);
    hud_handle box = add(panel, BOX);
    arrange(small);
    CHECK(count == 2);
    CHECK(is_at(0, panel, 10, 10, 20, 10));
    CHECK(is_at(1, box, 20, 20, 0, 0));
    end();
}

static void test_margin(void)
{
    begin();
    /* Along and across a column, in the space the column gives. */
    hud_handle w = window_bare("w", 200, 100);
    hud_handle column = add(w, COLUMN);
    hud_handle a = add_sized(column, BOX, -1, 20);
    hud_handle b = add_sized(column, BOX, 50, 20);
    hud_handle c = add(column, BOX);
    set(a, HUD_KEY_MARGIN, 5);
    set(b, HUD_KEY_MARGIN, 3);
    set(c, HUD_KEY_GROW, 1);
    set(c, HUD_KEY_MARGIN, 1);
    arrange(w);
    CHECK(is_at(1, a, 5, 5, 190, 20));
    CHECK(is_at(2, b, 3, 43, 50, 20));     /* 30 + 10 gap + 3 */
    CHECK(is_at(3, c, 1, 77, 198, 22));    /* grows into 66 + 10 + 24, less 1 each side */

    /* In a row, a panel and a button. */
    hud_handle w2 = window_bare("w2", 200, 100);
    hud_handle row = add(w2, ROW);
    hud_handle panel = add_sized(row, PANEL, 60, -1);
    hud_handle in_panel = add(panel, BOX);
    set(in_panel, HUD_KEY_MARGIN, 4);
    hud_handle button = add(row, BUTTON);
    hud_handle in_button = add_sized(button, BOX, 10, 10);
    set(in_button, HUD_KEY_MARGIN, 2);
    set(panel, HUD_KEY_MARGIN, 6);
    arrange(w2);
    CHECK(is_at(1, panel, 6, 6, 60, 88));
    CHECK(is_at(2, in_panel, 20, 20, 32, 60));
    CHECK(is_at(3, button, 82, 0, 34, 100));
    CHECK(is_at(4, in_button, 94, 45, 10, 10)); /* centred with its margin, 14 wide */

    /* A margin larger than the space leaves nothing, not less. */
    set(in_panel, HUD_KEY_MARGIN, 40);
    arrange(w2);
    CHECK(is_at(2, in_panel, 56, 56, 0, 0));
    end();
}

static void test_heading_and_divider(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle column = add(w, COLUMN);
    hud_handle heading = add(column, HEADING);
    store_set(s, heading, HUD_KEY_TEXT, hud_string(HUD_STR("Title")));
    hud_handle line = add(column, DIVIDER);
    hud_handle row = add(column, ROW);
    hud_handle box = add_sized(row, BOX, 10, 30);
    hud_handle upright = add(row, DIVIDER);
    hud_handle sized = add_sized(column, DIVIDER, -1, 3);
    text_metrics m = measure_text("Title", 20);
    arrange(w);
    /* A heading has padding 10 around text of size 20. */
    CHECK(is_near(1, heading, 0, 0, 200, 20 + m.line_height));
    float y = 30 + m.line_height;
    /* A divider is one unit across the direction it is in, stretching over
       the other, or what is set. */
    CHECK(is_near(2, line, 0, y, 200, 1));
    CHECK(is_near(3, row, 0, y + 11, 200, 30));
    CHECK(is_near(4, box, 0, y + 11, 10, 30));
    CHECK(is_near(5, upright, 20, y + 11, 1, 30));
    CHECK(is_near(6, sized, 0, y + 51, 200, 3));

    /* A heading's padding may be set. */
    set(heading, HUD_KEY_PADDING, 0);
    arrange(w);
    CHECK(is_near(1, heading, 0, 0, 200, m.line_height));
    end();
}

static hud_handle add_area(hud_handle dock, uint16_t type, hud_area area, double width, double height)
{
    hud_handle node = add_sized(dock, type, width, height);
    if (area != HUD_AREA_CENTER)
        set(node, HUD_KEY_AREA, area);
    return node;
}

static void test_dock(void)
{
    begin();
    /* Sections take space from the edges in order, and the centre takes
       what is left. One along an edge has a line one unit thick down its
       whole inner side, outside its own size, unless it has a margin. */
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle header = add_area(dock, BOX, HUD_AREA_TOP, -1, 20);
    hud_handle footer = add_area(dock, BOX, HUD_AREA_BOTTOM, -1, 10);
    hud_handle left = add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    hud_handle right = add_area(dock, BOX, HUD_AREA_RIGHT, 40, -1);
    set(right, HUD_KEY_MARGIN, 5);
    hud_handle body = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    arrange(w);
    CHECK(count == 6);
    CHECK(is_at(0, dock, 0, 0, 300, 200));
    CHECK(is_at(1, header, 0, 0, 300, 20));
    CHECK(is_at(2, footer, 0, 190, 300, 10));
    CHECK(is_at(3, left, 0, 21, 30, 168));
    CHECK(is_at(4, right, 255, 26, 40, 158));
    CHECK(is_at(5, body, 31, 21, 219, 168));

    /* The order decides which section spans the other. */
    hud_handle w2 = window_bare("w2", 100, 100);
    hud_handle dock2 = add(w2, DOCK);
    hud_handle side = add_area(dock2, BOX, HUD_AREA_LEFT, 20, -1);
    hud_handle top = add_area(dock2, BOX, HUD_AREA_TOP, -1, 10);
    hud_handle bottom = add_area(dock2, BOX, HUD_AREA_BOTTOM, -1, 10);
    arrange(w2);
    CHECK(is_at(1, side, 0, 0, 20, 100));
    CHECK(is_at(2, top, 21, 0, 79, 10));
    CHECK(is_at(3, bottom, 21, 90, 79, 10));

    /* Centre sections share what is left evenly, side by side, with a line
       between them. A centre section may come first. */
    hud_handle w3 = window_bare("w3", 101, 50);
    hud_handle dock3 = add(w3, DOCK);
    hud_handle one = add_area(dock3, BOX, HUD_AREA_CENTER, 10, 10);
    hud_handle bar = add_area(dock3, BOX, HUD_AREA_TOP, -1, 9);
    hud_handle two = add_area(dock3, BOX, HUD_AREA_CENTER, -1, -1);
    arrange(w3);
    CHECK(is_at(1, one, 0, 10, 50.5f, 40));
    CHECK(is_at(2, bar, 0, 0, 101, 9));
    CHECK(is_at(3, two, 51.5f, 10, 49.5f, 40));

    /* With a gap there are no lines; padding insets them all. */
    set(dock3, HUD_KEY_GAP, 4);
    set(dock3, HUD_KEY_PADDING, 2);
    arrange(w3);
    CHECK(is_at(1, one, 2, 15, 46.5f, 33));
    CHECK(is_at(2, bar, 2, 2, 97, 9));
    CHECK(is_at(3, two, 52.5f, 15, 46.5f, 33));

    /* Every area is optional and may be used more than once. */
    hud_handle w4 = window_bare("w4", 100, 100);
    hud_handle dock4 = add(w4, DOCK);
    hud_handle r1 = add_area(dock4, BOX, HUD_AREA_RIGHT, 10, -1);
    hud_handle r2 = add_area(dock4, BOX, HUD_AREA_RIGHT, 10, -1);
    arrange(w4);
    CHECK(is_at(1, r1, 90, 0, 10, 100));
    CHECK(is_at(2, r2, 79, 0, 10, 100));
    end();
}

/* A dock's natural size holds its sections and their lines. */
static void test_dock_natural(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle column = add(w, COLUMN);
    hud_handle row = add(column, ROW);
    hud_handle dock = add(row, DOCK);
    add_area(dock, BOX, HUD_AREA_TOP, 50, 20);
    add_area(dock, BOX, HUD_AREA_LEFT, 30, 15);
    hud_handle body = add_area(dock, BOX, HUD_AREA_CENTER, 40, 25);
    arrange(w);
    /* 30 + line + 40 wide; 20 + line + 25 tall, or the header's 50. */
    CHECK(is_at(2, dock, 0, 0, 71, 46));
    CHECK(is_at(5, body, 31, 21, 40, 25));

    /* A dock inside a dock, on the right, listed after the centre. The line
       between them is its own. */
    hud_handle inner = add_area(dock, DOCK, HUD_AREA_RIGHT, -1, -1);
    hud_handle inner_box = add_area(inner, BOX, HUD_AREA_BOTTOM, 12, 8);
    arrange(w);
    CHECK(is_at(2, dock, 0, 0, 84, 46));
    CHECK(is_at(5, body, 31, 21, 40, 25));
    CHECK(is_at(6, inner, 72, 21, 12, 25));
    CHECK(is_at(7, inner_box, 72, 38, 12, 8));
    end();
}

/* Only a dock's children have areas. */
static void test_area_elsewhere(void)
{
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle column = add(w, COLUMN);
    hud_handle a = add_sized(column, BOX, -1, 10);
    set(a, HUD_KEY_AREA, HUD_AREA_RIGHT);
    hud_handle b = add_sized(column, BOX, -1, 10);
    set(column, HUD_KEY_AREA, HUD_AREA_TOP);
    arrange(w);
    CHECK(is_at(0, column, 0, 0, 100, 100));
    CHECK(is_at(1, a, 0, 0, 100, 10));
    CHECK(is_at(2, b, 0, 20, 100, 10));
    end();
}

static void test_clips(void)
{
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle panel = add(w, PANEL);
    hud_handle column = add(panel, COLUMN);
    hud_handle dock = add(column, DOCK);
    add(dock, BOX);
    hud_handle inner = add(dock, PANEL);
    add(inner, BOX);
    add(column, ROW);
    hud_handle button = add(panel, BUTTON);
    add(button, BOX);
    arrange(w);
    /* Panels and docks cut; rows, columns and buttons do not. */
    static const size_t clips[] = {HUD_NO_CLIP, 0, 0, 2, 2, 4, 0, 0, 0};
    CHECK(count == sizeof clips / sizeof *clips);
    for (size_t i = 0; i < count; i++)
        CHECK(placed[i].clip == clips[i]);
    CHECK(hud_handle_equal(placed[0].node, panel));
    end();
}

/* A canvas places its children where they say, at their own size. */
static void test_canvas(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle column = add(w, COLUMN);
    hud_handle canvas = add(column, CANVAS);
    hud_handle a = add_sized(canvas, BOX, 50, 40);
    set(a, HUD_KEY_X, 10);
    set(a, HUD_KEY_Y, 20);
    hud_handle b = add_sized(canvas, BOX, 30, 30); /* at 0, 0 */
    hud_handle c = add(canvas, PANEL);             /* its natural size: padding round a box */
    set(c, HUD_KEY_X, -5);
    set(c, HUD_KEY_Y, 100);
    hud_handle in_c = add_sized(c, BOX, 6, 4);
    hud_handle d = add_sized(canvas, BOX, 20, 10);
    set(d, HUD_KEY_X, 200);
    set(d, HUD_KEY_MARGIN, 3);
    hud_handle after = add_sized(column, BOX, 10, 10);
    set(after, HUD_KEY_X, 50); /* means nothing outside a canvas */
    arrange(w);
    /* Its natural height reaches the lowest child, 100 + 24. */
    CHECK(is_at(1, canvas, 0, 0, 300, 124));
    CHECK(is_at(2, a, 10, 20, 50, 40));
    CHECK(is_at(3, b, 0, 0, 30, 30));
    CHECK(is_at(4, c, -5, 100, 26, 24));
    CHECK(is_at(5, in_c, 5, 110, 6, 4));
    CHECK(is_at(6, d, 203, 3, 20, 10));
    CHECK(is_at(7, after, 0, 134, 10, 10));
    /* It does not cut, and grow does nothing in it. */
    CHECK(placed[2].clip == HUD_NO_CLIP && placed[5].clip == 4);
    set(a, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(is_at(2, a, 10, 20, 50, 40));

    /* Padding moves its children in. */
    set(canvas, HUD_KEY_PADDING, 4);
    arrange(w);
    CHECK(is_at(1, canvas, 0, 0, 300, 132));
    CHECK(is_at(2, a, 14, 24, 50, 40));
    CHECK(is_at(4, c, -1, 104, 26, 24));

    /* Its natural width reaches the rightmost child, and what is left of
       its top left adds nothing. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle row = add(w2, ROW);
    hud_handle canvas2 = add(row, CANVAS);
    hud_handle left = add_sized(canvas2, BOX, 20, 5);
    set(left, HUD_KEY_X, -30);
    set(left, HUD_KEY_Y, -1000000);
    hud_handle right = add_sized(canvas2, BOX, 25, 5);
    set(right, HUD_KEY_X, 15);
    arrange(w2);
    CHECK(is_at(1, canvas2, 0, 0, 40, 200));
    CHECK(is_at(2, left, -30, -1000000, 20, 5));
    set(right, HUD_KEY_X, -100);
    arrange(w2);
    CHECK(is_at(1, canvas2, 0, 0, 0, 200));
    end();
}

static bool in_order(const hud_handle *order, size_t n)
{
    if (count != n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!hud_handle_equal(placed[i].node, order[i]))
            return false;
    return true;
}

/* Where the node is in the list, or count. */
static size_t index_of(hud_handle node)
{
    size_t i = 0;
    while (i < count && !hud_handle_equal(placed[i].node, node))
        i++;
    return i;
}

/* Children are listed by elevation, those below 0 as 0 and equal ones in
   order, each with what is in it straight after it, and are still arranged
   in order. */
static void test_elevation_order(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle row = add(w, ROW);
    hud_handle a = add_sized(row, PANEL, 20, 20);
    hud_handle a1 = add(a, BOX);
    hud_handle a2 = add(a, BOX);
    hud_handle b = add_sized(row, BOX, 20, 20);
    hud_handle c = add_sized(row, BOX, 20, 20);
    hud_handle d = add_sized(row, BOX, 20, 20);
    hud_handle e = add_sized(row, BOX, 20, 20);
    hud_handle f = add_sized(row, PANEL, 20, 20);
    hud_handle f1 = add(f, BOX);
    set(a, HUD_KEY_ELEVATION, 8);
    set(a2, HUD_KEY_ELEVATION, 24); /* above a1, but within a */
    set(b, HUD_KEY_ELEVATION, 2);
    set(d, HUD_KEY_ELEVATION, -4);
    set(e, HUD_KEY_ELEVATION, 2);
    set(f1, HUD_KEY_ELEVATION, 24); /* cannot rise above anything outside f */
    arrange(w);
    hud_handle order[] = {row, c, d, f, f1, b, e, a, a1, a2};
    CHECK(in_order(order, 10));
    /* Arranged in the host's order, 30 apart along the row. */
    hud_handle by_place[] = {a, b, c, d, e, f};
    for (size_t i = 0; i < 6; i++)
        CHECK(placed[index_of(by_place[i])].rect.x == 30.0f * (float)i);
    /* Clips name the new places. */
    CHECK(placed[index_of(f1)].clip == index_of(f) && placed[index_of(a1)].clip == index_of(a));
    CHECK(placed[index_of(a2)].clip == index_of(a) && placed[index_of(a)].clip == HUD_NO_CLIP);

    /* Patches: a is no longer raised, a fraction above 2 counts, and b and
       e are removed. */
    store_set(s, a, HUD_KEY_ELEVATION, hud_none());
    set(c, HUD_KEY_ELEVATION, 2.5);
    arrange(w);
    hud_handle patched[] = {row, a, a1, a2, d, f, f1, b, e, c};
    CHECK(in_order(patched, 10));
    store_delete(s, b);
    store_delete(s, e);
    store_delete(s, c);
    arrange(w);
    hud_handle removed[] = {row, a, a1, a2, d, f, f1};
    CHECK(in_order(removed, 7));
    CHECK(placed[index_of(f1)].clip == 5 && placed[index_of(a2)].clip == 1);

    /* Without anything raised, nothing moves, and the same memory is used. */
    store_set(s, a2, HUD_KEY_ELEVATION, hud_none());
    store_set(s, f1, HUD_KEY_ELEVATION, hud_none());
    arrange(w);
    const hud_placed *first = placed;
    CHECK(in_order(removed, 7));
    arrange(w);
    CHECK(placed == first && in_order(removed, 7));

    /* The window's own children too. */
    hud_handle w2 = window_bare("w2", 100, 100);
    hud_handle low = add(w2, PANEL);
    hud_handle high = add(w2, PANEL);
    hud_handle inside = add(high, BOX);
    set(low, HUD_KEY_ELEVATION, 1);
    arrange(w2);
    hud_handle roots[] = {high, inside, low};
    CHECK(in_order(roots, 3) && placed[1].clip == 0);
    end();
}

/* Many nodes, deep and wide, with raised ones among them. */
static void test_elevation_many(void)
{
    enum { DEPTH = 100000, WIDE = 5000 };
    begin();
    hud_handle w = window_bare("deep", 480, 320);
    hud_handle node = w;
    for (int i = 0; i < DEPTH; i++)
        node = add(node, PANEL);
    hud_handle low = add(store_parent(s, node), BOX);
    set(node, HUD_KEY_ELEVATION, 3); /* above low, its sibling */
    arrange(w);
    CHECK(count == DEPTH + 1 && hud_handle_equal(placed[DEPTH - 1].node, low));
    CHECK(hud_handle_equal(placed[DEPTH].node, node) && placed[DEPTH].clip == DEPTH - 2);

    /* Siblings with many elevations, in reverse: each rises above those
       before it, and ties keep their order. */
    hud_handle w2 = window_bare("wide", 480, 320);
    hud_handle canvas = add(w2, CANVAS);
    for (int i = 0; i < WIDE; i++)
        set(add(canvas, BOX), HUD_KEY_ELEVATION, 24 - i % 49);
    arrange(w2);
    CHECK(count == WIDE + 1);
    float last = -1;
    for (size_t i = 1; i < count; i++) {
        float e = (float)store_get(s, placed[i].node, HUD_KEY_ELEVATION)->as.number;
        e = e > 0 ? e : 0;
        CHECK(e >= last);
        if (e == last)
            CHECK(placed[i - 1].node.index < placed[i].node.index);
        last = e;
    }
    end();
}

/* Section handles */

static void set_bool(hud_handle node, uint16_t key)
{
    store_set(s, node, key, hud_bool(true));
}

/* The section whose handle is at x, y, checking the axis and offset if found. */
static bool handle_is(float x, float y, hud_handle want, int axis, float offset)
{
    int a = -1;
    float o = -100;
    hud_handle got = layout_handle_at(l, x, y, &a, &o);
    if (!hud_handle_equal(got, want))
        return false;
    return hud_handle_equal(got, NONE) || (a == axis && near(o, offset));
}

static double user_size(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_USER_SIZE);
    return value ? value->as.number : -1;
}

/* Handles lie on the divider, or on the edge without one, and between two
   centre sections. Only resizable sections have one, and a centre section
   only if another follows it. */
static void test_handle_positions(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle header = add_area(dock, BOX, HUD_AREA_TOP, -1, 20);
    hud_handle left = add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    hud_handle right = add_area(dock, BOX, HUD_AREA_RIGHT, 40, -1);
    set(right, HUD_KEY_MARGIN, 5);
    hud_handle a = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    hud_handle b = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    arrange(w);
    CHECK(handle_is(100, 20.5f, NONE, 0, 0) && handle_is(30.5f, 100, NONE, 0, 0));
    hud_handle all[] = {header, left, right, a, b};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        set_bool(all[i], HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(is_at(4, a, 31, 21, 109.5f, 179) && is_at(5, b, 141.5f, 21, 108.5f, 179));
    CHECK(handle_is(100, 20.5f, header, 1, 0));
    CHECK(handle_is(100, 16.5f, header, 1, -4) && handle_is(100, 24.5f, header, 1, 4));
    CHECK(handle_is(100, 25, NONE, 0, 0) && handle_is(100, 16, NONE, 0, 0));
    CHECK(handle_is(33.5f, 100, left, 0, 3) && handle_is(30.5f, 199, left, 0, 0));
    CHECK(handle_is(30.5f, 10, NONE, 0, 0)); /* beyond the left section's side */
    CHECK(handle_is(30.5f, 20.5f, header, 1, 0) && handle_is(30.5f, 22, left, 0, 0)); /* the last listed wins */
    CHECK(handle_is(255, 100, right, 0, 0) && handle_is(259, 100, right, 0, 4));
    CHECK(handle_is(141, 100, a, 0, 0) && handle_is(137, 100, a, 0, -4));
    CHECK(handle_is(290, 100, NONE, 0, 0));
    end();
}

/* Something raised in the dock, other than the section, or anything outside
   the dock over it, covers a handle. */
static void test_handle_covered(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle header = add_area(dock, BOX, HUD_AREA_TOP, -1, 20);
    set_bool(header, HUD_KEY_RESIZABLE);
    hud_handle canvas = add(dock, CANVAS);
    hud_handle card = add_sized(canvas, BOX, 50, 10);
    set(card, HUD_KEY_Y, -3);
    arrange(w);
    CHECK(handle_is(25, 20.5f, header, 1, 0)); /* content beneath it */
    set(card, HUD_KEY_ELEVATION, 4);
    arrange(w);
    CHECK(handle_is(25, 20.5f, NONE, 0, 0) && handle_is(200, 20.5f, header, 1, 0));
    /* A raised section has its own handle. */
    set(header, HUD_KEY_ELEVATION, 2);
    set(header, HUD_KEY_MARGIN, 4);
    arrange(w);
    CHECK(handle_is(200, 24, header, 1, 0) && handle_is(200, 21, header, 1, -3));

    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle outer = add(w2, CANVAS);
    hud_handle dock2 = add_sized(outer, DOCK, 100, 100);
    hud_handle side = add_area(dock2, BOX, HUD_AREA_LEFT, 30, -1);
    set_bool(side, HUD_KEY_RESIZABLE);
    hud_handle over = add_sized(outer, BOX, 40, 20);
    set(over, HUD_KEY_X, 20);
    arrange(w2);
    CHECK(handle_is(30.5f, 10, NONE, 0, 0) && handle_is(30.5f, 50, side, 0, 0));
    CHECK(handle_is(34, 99, side, 0, 3.5f) && handle_is(30.5f, 101, NONE, 0, 0));
    end();
}

/* Dragging an edge section's handle keeps its size within its limits, and
   the centre above its min, but a section beyond a limit can move back. */
static void test_handle_drag(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle left = add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    set_bool(left, HUD_KEY_RESIZABLE);
    set(left, HUD_KEY_MIN, 20);
    set(left, HUD_KEY_MAX, 100);
    hud_handle body = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    set(body, HUD_KEY_MIN, 150);
    arrange(w);
    CHECK(!layout_drag(l, s, NONE, 50) && !layout_drag(l, s, body, 50) && user_size(left) < 0);
    CHECK(layout_drag(l, s, left, 50.5f) && user_size(left) == 50);
    arrange(w);
    CHECK(is_at(1, left, 0, 0, 50, 200) && is_at(2, body, 51, 0, 249, 200));
    CHECK(!layout_drag(l, s, left, 50.5f));
    CHECK(layout_drag(l, s, left, 250) && user_size(left) == 100); /* its max */
    store_set(s, left, HUD_KEY_MAX, hud_none());
    arrange(w);
    CHECK(layout_drag(l, s, left, 250) && user_size(left) == 149); /* the centre's min */
    arrange(w);
    CHECK(is_at(2, body, 150, 0, 150, 200));
    CHECK(layout_drag(l, s, left, 0) && user_size(left) == 20); /* its min */
    arrange(w);

    /* A max below the min is the min. Set in place of the user's, then. */
    set(left, HUD_KEY_MAX, 10);
    arrange(w);
    CHECK(is_at(1, left, 0, 0, 20, 200));
    store_set(s, left, HUD_KEY_MAX, hud_none());
    store_set(s, left, HUD_KEY_USER_SIZE, hud_none());
    set(left, HUD_KEY_MIN, 40);
    arrange(w);
    CHECK(is_at(1, left, 0, 0, 40, 200));

    /* Smaller than everything needs, the centre gives way first. The
       section cannot grow, but can still shrink. */
    store_set(s, left, HUD_KEY_MIN, hud_none());
    set(w, HUD_KEY_WIDTH, 100);
    arrange(w);
    CHECK(is_at(1, left, 0, 0, 30, 200) && is_at(2, body, 31, 0, 69, 200));
    CHECK(!layout_drag(l, s, left, 40));
    CHECK(layout_drag(l, s, left, 20.5f) && user_size(left) == 20);
    set(w, HUD_KEY_WIDTH, 20);
    arrange(w);
    CHECK(is_at(1, left, 0, 0, 20, 200) && is_at(2, body, 21, 0, 0, 200));

    /* On the right and at the bottom, the size grows the other way. A drag
       restored by layout_restore goes back to the host's. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle dock2 = add(w2, DOCK);
    hud_handle right = add_area(dock2, BOX, HUD_AREA_RIGHT, 40, -1);
    hud_handle bottom = add_area(dock2, BOX, HUD_AREA_BOTTOM, -1, 30);
    set_bool(right, HUD_KEY_RESIZABLE);
    set_bool(bottom, HUD_KEY_RESIZABLE);
    arrange(w2);
    CHECK(layout_drag(l, s, right, 249.5f) && user_size(right) == 50);
    CHECK(layout_drag(l, s, bottom, 159.5f) && user_size(bottom) == 40);
    arrange(w2);
    CHECK(is_at(1, right, 250, 0, 50, 200) && is_at(2, bottom, 0, 160, 249, 40));
    /* Setting the width does not replace the user's size here: the session
       removes it. */
    set(right, HUD_KEY_WIDTH, 70);
    arrange(w2);
    CHECK(is_at(1, right, 250, 0, 50, 200));
    layout_restore(l, s, right);
    layout_restore(l, s, NONE);
    arrange(w2);
    CHECK(user_size(right) < 0 && user_size(bottom) == 40 && is_at(1, right, 230, 0, 70, 200));
    end();
}

/* The line between two centre sections moves, their shares keep their sum,
   and the others keep theirs, also when the window is resized. */
static void test_handle_centre(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 100);
    hud_handle dock = add(w, DOCK);
    hud_handle a = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    hud_handle b = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    hud_handle c = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    set_bool(a, HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(is_at(1, a, 0, 0, 100, 100) && is_at(2, b, 101, 0, 99, 100) && is_at(3, c, 201, 0, 99, 100));
    CHECK(handle_is(100.5f, 50, a, 0, 0));
    CHECK(layout_drag(l, s, a, 120.5f));
    CHECK(near((float)user_size(a), 1.2f) && near((float)user_size(b), 0.8f) && user_size(c) < 0);
    arrange(w);
    CHECK(is_near(1, a, 0, 0, 120, 100) && is_near(2, b, 121, 0, 79, 100) && is_at(3, c, 201, 0, 99, 100));
    set(w, HUD_KEY_WIDTH, 600);
    arrange(w);
    CHECK(is_near(1, a, 0, 0, 240, 100) && is_near(2, b, 241, 0, 159, 100) && is_near(3, c, 401, 0, 199, 100));

    /* Limits on both sides. */
    set(a, HUD_KEY_MAX, 300);
    set(b, HUD_KEY_MIN, 100);
    arrange(w);
    CHECK(layout_drag(l, s, a, 500));
    arrange(w);
    CHECK(is_near(1, a, 0, 0, 299, 100) && is_near(2, b, 300, 0, 100, 100));
    set(b, HUD_KEY_MIN, 120);
    arrange(w);
    CHECK(!layout_drag(l, s, a, 400)); /* b is already below its min */
    CHECK(layout_drag(l, s, a, 280.5f));
    arrange(w);
    CHECK(is_near(1, a, 0, 0, 280, 100));
    CHECK(layout_drag(l, s, a, 0));
    arrange(w);
    CHECK(is_near(1, a, 0, 0, 0, 100) && is_near(2, b, 1, 0, 399, 100) && is_near(3, c, 401, 0, 199, 100));

    /* Restoring makes every centre section share evenly again. */
    layout_restore(l, s, a);
    arrange(w);
    CHECK(user_size(a) < 0 && user_size(b) < 0 && is_at(1, a, 0, 0, 200, 100));

    /* The last centre section has no handle, nor one with nothing after it. */
    set_bool(c, HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(handle_is(400.5f, 50, NONE, 0, 0) && !layout_drag(l, s, c, 300));
    end();
}

/* A dock within a section has handles of its own. */
static void test_handle_nested(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle inner = add_area(dock, DOCK, HUD_AREA_LEFT, 100, -1);
    hud_handle top = add_area(inner, BOX, HUD_AREA_TOP, -1, 50);
    add_area(inner, BOX, HUD_AREA_CENTER, -1, -1);
    add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    set_bool(inner, HUD_KEY_RESIZABLE);
    set_bool(top, HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(handle_is(50, 50.5f, top, 1, 0) && handle_is(100.5f, 50.5f, inner, 0, 0));
    CHECK(layout_drag(l, s, top, 80.5f) && layout_drag(l, s, inner, 150.5f));
    CHECK(user_size(top) == 80 && user_size(inner) == 150);
    arrange(w);
    CHECK(is_at(1, inner, 0, 0, 150, 200) && is_at(2, top, 0, 0, 150, 80));
    CHECK(layout_drag(l, s, top, 300) && user_size(top) == 199);
    end();
}

static double open_user_size(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_OPEN_USER_SIZE);
    return value ? value->as.number : -1;
}

/* The indices layout_openings gives, as a number in base 10, one digit each. */
static size_t openings(void)
{
    size_t n, digits = 0;
    const size_t *list = layout_openings(l, &n);
    for (size_t i = 0; i < n; i++)
        digits = digits * 10 + list[i];
    return n ? digits : 0;
}

/* A section that opens shows its closed size, its open size or part of the
   way between, takes that from the dock, and arranges what is in it at its
   open size from the left or top of that, cut to what shows. */
static void test_open_displace(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle rail = add_area(dock, COLUMN, HUD_AREA_LEFT, 40, -1);
    set(rail, HUD_KEY_GAP, 0);
    hud_handle sized = add_sized(rail, BOX, 150, 30);
    hud_handle filling = add_sized(rail, BOX, -1, 30);
    hud_handle body = add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    /* Without an open size, open does nothing, and a column does not cut. */
    set_bool(rail, HUD_KEY_OPEN);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 40, 200) && is_at(3, filling, 0, 30, 40, 30) && is_at(4, body, 41, 0, 259, 200));
    CHECK(placed[2].clip == 0 && openings() == 0);

    set(rail, HUD_KEY_OPEN_SIZE, 160);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 160, 200) && is_at(2, sized, 0, 0, 150, 30) && is_at(3, filling, 0, 30, 160, 30));
    CHECK(is_at(4, body, 161, 0, 139, 200) && placed[2].clip == 1 && placed[3].clip == 1 && openings() == 1);
    /* Closed, the content keeps its place. */
    store_set(s, rail, HUD_KEY_OPEN, hud_bool(false));
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 40, 200) && is_at(3, filling, 0, 30, 160, 30) && is_at(4, body, 41, 0, 259, 200));
    /* Part of the way, unless final. */
    set(rail, HUD_KEY_OPENING, 0.25);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 70, 200) && is_at(4, body, 71, 0, 229, 200));
    arrange_final(w);
    CHECK(is_at(1, rail, 0, 0, 40, 200));
    set_bool(rail, HUD_KEY_OPEN);
    arrange_final(w);
    CHECK(is_at(1, rail, 0, 0, 160, 200));
    set(rail, HUD_KEY_OPENING, 2); /* kept within the way */
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 160, 200));
    store_set(s, rail, HUD_KEY_OPENING, hud_none());

    /* min and max bound the open size only, which the user's replaces. */
    set(rail, HUD_KEY_MAX, 120);
    set(rail, HUD_KEY_MIN, 50);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 120, 200) && is_at(3, filling, 0, 30, 120, 30));
    store_set(s, rail, HUD_KEY_OPEN, hud_bool(false));
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 40, 200));
    store_set(s, rail, HUD_KEY_MAX, hud_none());
    store_set(s, rail, HUD_KEY_MIN, hud_none());
    set_bool(rail, HUD_KEY_OPEN);
    set(rail, HUD_KEY_OPEN_USER_SIZE, 100);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 100, 200));
    store_set(s, rail, HUD_KEY_OPEN_USER_SIZE, hud_none());
    /* Without a size of its own, it is 0 when closed, but for its line. */
    store_set(s, rail, HUD_KEY_WIDTH, hud_none());
    store_set(s, rail, HUD_KEY_OPEN, hud_bool(false));
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 0, 200) && is_at(4, body, 1, 0, 299, 200));

    /* At the right, the content is arranged from the left of what shows, and
       at the top along y. In the centre, it does not open. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle dock2 = add(w2, DOCK);
    hud_handle right = add_area(dock2, COLUMN, HUD_AREA_RIGHT, 40, -1);
    hud_handle inner = add_sized(right, BOX, -1, 30);
    hud_handle top = add_area(dock2, ROW, HUD_AREA_TOP, -1, 20);
    hud_handle cell = add_sized(top, BOX, 30, -1);
    hud_handle centre = add_area(dock2, PANEL, HUD_AREA_CENTER, -1, -1);
    hud_handle all[] = {right, top, centre};
    for (size_t i = 0; i < 3; i++) {
        set(all[i], HUD_KEY_OPEN_SIZE, 160);
        set_bool(all[i], HUD_KEY_OPEN);
    }
    set(right, HUD_KEY_OPENING, 0.5);
    set(top, HUD_KEY_OPEN_SIZE, 60);
    arrange(w2);
    CHECK(is_at(1, right, 200, 0, 100, 200) && is_at(2, inner, 200, 0, 160, 30) && placed[2].clip == 1);
    CHECK(is_at(3, top, 0, 0, 199, 60) && is_at(4, cell, 0, 0, 30, 60) && placed[4].clip == 3);
    CHECK(is_at(5, centre, 0, 61, 199, 139) && openings() == 13);
    end();
}

/* An overlay keeps its closed size in the dock and reaches over its
   neighbours, raised to 8 unless it has an elevation of its own. */
static void test_open_overlay(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle rail = add_area(dock, PANEL, HUD_AREA_LEFT, 40, -1);
    hud_handle body = add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    set(rail, HUD_KEY_OPEN_SIZE, 160);
    set(rail, HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 40, 200) && is_at(2, body, 41, 0, 259, 200));
    set_bool(rail, HUD_KEY_OPEN);
    arrange(w);
    CHECK(is_at(1, body, 41, 0, 259, 200) && is_at(2, rail, 0, 0, 160, 200) && openings() == 2);
    set(rail, HUD_KEY_OPENING, 0.5);
    arrange(w);
    CHECK(is_at(2, rail, 0, 0, 100, 200));
    store_set(s, rail, HUD_KEY_OPENING, hud_none());
    /* Its own elevation, which leaves no line, or a sunken one. */
    set(rail, HUD_KEY_ELEVATION, 2);
    arrange(w);
    CHECK(is_at(1, body, 40, 0, 260, 200) && is_at(2, rail, 0, 0, 160, 200));
    set(rail, HUD_KEY_ELEVATION, -2);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 160, 200) && is_at(2, body, 40, 0, 260, 200));
    store_set(s, rail, HUD_KEY_ELEVATION, hud_none());

    /* Its handle is at its open edge while open, and it has none closed. */
    set_bool(rail, HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(handle_is(160.5f, 100, rail, 0, 0) && handle_is(40.5f, 100, NONE, 0, 0));
    set(rail, HUD_KEY_HANDLE_STATE, 1);
    store_set(s, rail, HUD_KEY_OPEN, hud_bool(false));
    arrange(w);
    CHECK(handle_is(40.5f, 100, NONE, 0, 0) && handle_is(160.5f, 100, NONE, 0, 0));
    store_set(s, rail, HUD_KEY_HANDLE_STATE, hud_none());

    /* At the right, it reaches left. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle dock2 = add(w2, DOCK);
    hud_handle right = add_area(dock2, PANEL, HUD_AREA_RIGHT, 40, -1);
    hud_handle centre = add_area(dock2, PANEL, HUD_AREA_CENTER, -1, -1);
    set(right, HUD_KEY_OPEN_SIZE, 160);
    set(right, HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY);
    set_bool(right, HUD_KEY_OPEN);
    arrange(w2);
    CHECK(is_at(1, centre, 0, 0, 259, 200) && is_at(2, right, 140, 0, 160, 200));
    end();
}

/* While open, the handle changes the open size, apart from the user's
   size, and a double click's restore removes it. An overlay may reach
   over the centre up to its far side. */
static void test_open_drag(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle rail = add_area(dock, PANEL, HUD_AREA_LEFT, 40, -1);
    add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    set(rail, HUD_KEY_OPEN_SIZE, 160);
    set_bool(rail, HUD_KEY_RESIZABLE);
    arrange(w);
    CHECK(!layout_drag(l, s, rail, 120.5f));
    set_bool(rail, HUD_KEY_OPEN);
    arrange(w);
    CHECK(layout_drag(l, s, rail, 120.5f) && open_user_size(rail) == 120 && user_size(rail) < 0);
    arrange(w);
    CHECK(is_at(1, rail, 0, 0, 120, 200));
    layout_restore(l, s, rail);
    arrange(w);
    CHECK(open_user_size(rail) < 0 && is_at(1, rail, 0, 0, 160, 200));

    set(rail, HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY);
    arrange(w);
    CHECK(layout_drag(l, s, rail, 400) && open_user_size(rail) == 299);
    end();
}

/* layout_opened keeps where a section was when it is opened or closed. */
static void test_opened(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle rail = add_area(dock, PANEL, HUD_AREA_LEFT, 40, -1);
    set_bool(rail, HUD_KEY_OPEN);
    layout_opened(s, rail, false); /* no open size */
    CHECK(!store_get(s, rail, HUD_KEY_OPENING));
    set(rail, HUD_KEY_OPEN_SIZE, 160);
    layout_opened(s, rail, true); /* no change */
    CHECK(!store_get(s, rail, HUD_KEY_OPENING));
    layout_opened(s, rail, false);
    CHECK(store_get(s, rail, HUD_KEY_OPENING)->as.number == 0);
    set(rail, HUD_KEY_OPENING, 0.3); /* still moving */
    store_set(s, rail, HUD_KEY_OPEN, hud_bool(false));
    layout_opened(s, rail, true);
    CHECK(store_get(s, rail, HUD_KEY_OPENING)->as.number == 0.3);
    store_set(s, rail, HUD_KEY_OPEN_SIZE, hud_none());
    layout_opened(s, rail, true);
    CHECK(!store_get(s, rail, HUD_KEY_OPENING));
    layout_opened(s, NONE, true);
    end();
}


/* A raised or sunken section of a dock has no divider line. */
static void test_dock_elevation(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle header = add_area(dock, BOX, HUD_AREA_TOP, -1, 20);
    hud_handle tree = add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    hud_handle one = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    hud_handle two = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    hud_handle three = add_area(dock, BOX, HUD_AREA_CENTER, -1, -1);
    set(header, HUD_KEY_ELEVATION, 4);
    set(tree, HUD_KEY_ELEVATION, -4);
    set(two, HUD_KEY_ELEVATION, 1);
    arrange(w);
    /* No line below the header, right of the tree, or either side of two. */
    CHECK(is_at(index_of(header), header, 0, 0, 300, 20));
    CHECK(is_at(index_of(tree), tree, 0, 20, 30, 180));
    CHECK(is_at(index_of(one), one, 30, 20, 90, 180));
    CHECK(is_at(index_of(two), two, 120, 20, 90, 180));
    CHECK(is_at(index_of(three), three, 210, 20, 90, 180));
    /* Flush again, they have their lines. */
    store_set(s, header, HUD_KEY_ELEVATION, hud_number(0));
    store_set(s, tree, HUD_KEY_ELEVATION, hud_none());
    store_set(s, two, HUD_KEY_ELEVATION, hud_none());
    arrange(w);
    CHECK(is_at(2, tree, 0, 21, 30, 179));
    CHECK(is_near(5, three, 31 + 2 * 269 / 3.0f + 1, 21, 269 / 3.0f - 1, 179));
    end();
}

/* Lines are a whole number of pixels thick, at least one, so at any scale
   every line is as thick, and none covers a section. */
/* window_buttons measures itself: 138 x 32, stretched across a row or
   column like any other child. */
static void test_window_buttons(void)
{
    enum { WINDOW_BUTTONS = HUD_WIDGET_TYPES + 1 };
    begin();
    hud_handle w = window_bare("w", 400, 100);
    hud_handle row = add(w, ROW);
    hud_handle grow = add(row, BOX);
    set(grow, HUD_KEY_GROW, 1);
    hud_handle buttons = add(row, WINDOW_BUTTONS);
    arrange(w);
    CHECK(is_at(1, grow, 0, 0, 252, 100) && is_at(2, buttons, 262, 0, 138, 100));

    /* In a column, the row is as tall as the buttons, or as it is set. */
    hud_handle column = add(w, COLUMN);
    store_move(s, row, column, NONE);
    arrange(w);
    CHECK(is_at(1, row, 0, 0, 400, 32) && is_at(3, buttons, 262, 0, 138, 32));
    set(row, HUD_KEY_HEIGHT, 40);
    arrange(w);
    CHECK(is_at(3, buttons, 262, 0, 138, 40));

    /* Across a column, and at a size of its own. */
    store_move(s, buttons, column, NONE);
    arrange(w);
    CHECK(is_at(3, buttons, 0, 50, 400, 32));
    set(buttons, HUD_KEY_WIDTH, 90);
    set(buttons, HUD_KEY_HEIGHT, 20);
    arrange(w);
    CHECK(is_at(3, buttons, 0, 50, 90, 20));
    end();
}

/* Where the system draws the buttons, window_buttons keeps their width at the
   start of its row, whatever the host's order. Elsewhere it stays put. */
static void test_system_buttons(void)
{
    enum { WINDOW_BUTTONS = HUD_WIDGET_TYPES + 1 };
    begin();
    hud_handle w = window_bare("w", 400, 100);
    set(w, HUD_KEY_SYSTEM_BUTTONS, 78);
    hud_handle row = add(w, ROW);
    set(row, HUD_KEY_PADDING, 5);
    hud_handle before = add_sized(row, BOX, 20, 10);
    hud_handle grow = add(row, BOX);
    set(grow, HUD_KEY_GROW, 1);
    hud_handle buttons = add(row, WINDOW_BUTTONS);
    arrange(w);
    /* Listed in the host's order, placed with the buttons first. */
    CHECK(is_at(1, before, 93, 5, 20, 10) && is_at(2, grow, 123, 5, 272, 90) && is_at(3, buttons, 5, 5, 78, 90));

    /* With a grow of its own, it keeps its width. */
    set(buttons, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(is_at(1, before, 93, 5, 20, 10) && is_at(2, grow, 123, 5, 272, 90) && is_at(3, buttons, 5, 5, 78, 90));

    /* Two of them, in their order, then the rest. */
    hud_handle second = add(row, WINDOW_BUTTONS);
    arrange(w);
    CHECK(is_at(3, buttons, 5, 5, 78, 90) && is_at(4, second, 93, 5, 78, 90));
    CHECK(is_at(1, before, 181, 5, 20, 10) && is_at(2, grow, 211, 5, 184, 90));
    store_delete(s, second);

    /* In a column, it keeps its place. */
    store_set(s, row, HUD_KEY_PADDING, hud_none());
    store_set(s, buttons, HUD_KEY_GROW, hud_none());
    hud_handle column = add(w, COLUMN);
    hud_handle top = add_sized(column, BOX, -1, 10);
    store_move(s, buttons, column, NONE);
    arrange(w);
    CHECK(is_at(4, top, 0, 0, 400, 10) && is_at(5, buttons, 0, 20, 400, 32));

    /* Without the key, the host's order. */
    store_move(s, buttons, row, NONE);
    store_set(s, w, HUD_KEY_SYSTEM_BUTTONS, hud_none());
    arrange(w);
    CHECK(is_at(1, before, 0, 0, 20, 10) && is_at(2, grow, 30, 0, 222, 100) && is_at(3, buttons, 262, 0, 138, 100));
    end();
}

static void test_line(void)
{
    begin();
    hud_handle w = window_new("w", 10, 10);
    static const float scales[] = {1, 1.25f, 1.5f, 2, 3};
    static const float pixels[] = {1, 1, 2, 2, 3};
    for (size_t i = 0; i < sizeof scales / sizeof *scales; i++) {
        arrange_at(w, scales[i]);
        CHECK(near(layout_line(l), pixels[i] / scales[i]));
    }
    end();
}

static void test_line_thickness(void)
{
    begin();
    hud_handle w = window_new("w", 800, 800);
    set(w, HUD_KEY_PADDING, 7);
    hud_handle dock = add(w, DOCK);
    for (int i = 0; i < 60; i++) {
        hud_handle section = add_area(dock, BOX, (hud_area)(1 + i % 4), -1, -1);
        set(section, i % 4 < 2 ? HUD_KEY_HEIGHT : HUD_KEY_WIDTH, 1 + (i * 7) % 5 + (i % 3) * 0.5);
        set(section, HUD_KEY_BACKGROUND, 0x123456FF);
    }
    hud_handle column = add_area(dock, COLUMN, HUD_AREA_CENTER, -1, -1);
    add(column, BOX);
    hud_handle divider = add(column, DIVIDER);
    static const float scales[] = {0.5f, 1, 1.25f, 1.5f, 1.75f, 2, 2.5f, 3};
    hud_paint *paint = paint_new();
    for (size_t k = 0; k < sizeof scales / sizeof *scales; k++) {
        float scale = scales[k], pixels = scale < 1 ? 1 : (float)(int)(scale + 0.5f);
        size_t n, lines = 0;
        arrange_at(w, scale);
        CHECK(near(placed[index_of(divider)].rect.height, pixels / scale));
        paint_begin(paint, scale);
        for (size_t i = 0; i < count; i++) {
            paint_node(paint, placed, i);
            layout_draw(l, s, st, paint, i);
            CHECK(primitives_draw(s, st, paint, engine, images, placed[i]));
            if (store_type(s, placed[i].node) == BOX)
                paint_box(paint, placed[i].rect, 0, 0x123456FF);
        }
        const hud_draw *d = paint_list(paint, &n);
        for (size_t i = 0; i < n; i++) {
            if (d[i].color == 0x123456FF)
                continue;
            lines++;
            CHECK((d[i].rect.width < d[i].rect.height ? d[i].rect.width : d[i].rect.height) == pixels);
            for (size_t j = 0; j < n; j++) {
                hud_rect a = d[i].rect, b = d[j].rect;
                CHECK(d[j].color != 0x123456FF || !(a.x < b.x + b.width && b.x < a.x + a.width &&
                                                    a.y < b.y + b.height && b.y < a.y + a.height));
            }
        }
        CHECK(lines == 61);
    }
    paint_free(paint);
    end();
}

static bool is_line(hud_rect r, float x, float y, float width, float height)
{
    return r.x == x && r.y == y && r.width == width && r.height == height;
}

/* layout_end is past everything in a node, and a drop between children
   lands before the first whose middle the pointer has not passed, with a
   line midway between, or half a gap outside, kept a unit inside. */
static void test_drop_before(void)
{
    hud_rect line;
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle row = add(w, ROW);
    set(row, HUD_KEY_PADDING, 5);
    set(row, HUD_KEY_GAP, 10);
    hud_handle a = add_sized(row, BOX, 20, 20), b = add_sized(row, BOX, 20, 20);
    hud_handle panel = add_sized(row, PANEL, 20, 20);
    hud_handle inner = add_sized(panel, BOX, 10, 10);
    arrange(w);
    size_t r = index_of(row);
    hud_rect rr = placed[r].rect;
    CHECK(layout_end(l, r) == r + 5 && layout_end(l, index_of(a)) == index_of(a) + 1);
    CHECK(layout_end(l, index_of(panel)) == index_of(inner) + 1 && layout_end(l, 0) == count);
    CHECK(layout_end(l, count) == count && layout_end(l, 1000) == 1000);
    float x0 = placed[index_of(a)].rect.x, y = rr.y + 5, h = rr.height - 10;
    CHECK(x0 == rr.x + 5);
    /* Before the first: half a gap before it is the row's edge, so a unit in. */
    CHECK(hud_handle_equal(layout_drop_before(l, r, rr.x, y, &line), a) && is_line(line, rr.x + 1, y, 0, h));
    CHECK(hud_handle_equal(layout_drop_before(l, r, x0 + 9, y, &line), a));
    /* On a middle, it has passed it. */
    CHECK(hud_handle_equal(layout_drop_before(l, r, x0 + 10, y, &line), b) && is_line(line, x0 + 25, y, 0, h));
    CHECK(hud_handle_equal(layout_drop_before(l, r, x0 + 49, y, &line), panel) && is_line(line, x0 + 55, y, 0, h));
    /* After the last, its child not counted. */
    CHECK(hud_handle_equal(layout_drop_before(l, r, x0 + 70, y + 5, &line), NONE) &&
          is_line(line, x0 + 85, y, 0, h));
    CHECK(hud_handle_equal(layout_drop_before(l, r, 1000, -50, &line), NONE) && is_line(line, x0 + 85, y, 0, h));

    /* A column, the same down it. */
    store_delete(s, row);
    hud_handle column = add(w, COLUMN);
    set(column, HUD_KEY_PADDING, 0);
    set(column, HUD_KEY_GAP, 4);
    a = add_sized(column, BOX, 20, 20);
    b = add_sized(column, BOX, 20, 30);
    arrange(w);
    size_t c = index_of(column);
    hud_rect cr = placed[c].rect;
    CHECK(hud_handle_equal(layout_drop_before(l, c, 0, cr.y + 9, &line), a) && is_line(line, cr.x, cr.y + 1, cr.width, 0));
    CHECK(hud_handle_equal(layout_drop_before(l, c, 0, cr.y + 30, &line), b) &&
          is_line(line, cr.x, cr.y + 22, cr.width, 0));
    CHECK(hud_handle_equal(layout_drop_before(l, c, 0, cr.y + 40, &line), NONE) &&
          is_line(line, cr.x, cr.y + 56, cr.width, 0));

    /* An empty column: at its padding. Not for other nodes, nor beyond. */
    store_delete(s, a);
    store_delete(s, b);
    set(column, HUD_KEY_PADDING, 6);
    arrange(w);
    c = index_of(column);
    cr = placed[c].rect;
    CHECK(hud_handle_equal(layout_drop_before(l, c, 3, 3, &line), NONE) &&
          is_line(line, cr.x + 6, cr.y + 6, cr.width - 12, 0));
    hud_handle box = add_sized(column, BOX, 10, 10), button = add(column, BUTTON);
    add_sized(button, BOX, 5, 5);
    arrange(w);
    size_t not_rows[] = {index_of(box), index_of(button), count, 1000};
    for (size_t i = 0; i < sizeof not_rows / sizeof *not_rows; i++) {
        line = (hud_rect){1, 1, 1, 1};
        CHECK(hud_handle_equal(layout_drop_before(l, not_rows[i], 5, 5, &line), NONE) && is_line(line, 0, 0, 0, 0));
    }
    end();
}

/* Drawing */

static hud_paint *p;

static bool is_drawn(const hud_draw *d, float x, float y, float width, float height, float radius, uint32_t color)
{
    return d->rect.x == x && d->rect.y == y && d->rect.width == width && d->rect.height == height &&
           d->radius == radius && d->color == color;
}

static bool is_clip(const hud_clip *c, float x, float y, float width, float height, float radius, uint32_t parent)
{
    return c->rect.x == x && c->rect.y == y && c->rect.width == width && c->rect.height == height &&
           c->radius == radius && c->parent == parent;
}

/* Arranges the window and paints every node with layout_draw at scale 2. */
static const hud_draw *draw_window(hud_handle window, size_t *n)
{
    arrange_at(window, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
    }
    return paint_list(p, n);
}

static void test_draw(void)
{
    size_t n, clip_count;
    const hud_draw *d;
    const hud_clip *c;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle panel = add_sized(w, PANEL, 30, 40);
    hud_handle row = add(panel, ROW);
    hud_handle column = add(panel, COLUMN);
    hud_handle button = add(panel, BUTTON);
    hud_handle box = add(panel, BOX);

    /* A panel cuts at its outline even without a background, and draws
       nothing else. */
    set(panel, HUD_KEY_RADIUS, 3);
    draw_window(w, &n);
    c = paint_clips(p, &clip_count);
    CHECK(n == 0 && clip_count == 1 && is_clip(c, 0, 0, 200, 200, 6, 0));

    /* Its background is square, within its own clip, which rounds it. */
    set(panel, HUD_KEY_BACKGROUND, 0x445566FF);
    d = draw_window(w, &n);
    CHECK(n == 1 && is_drawn(d, 0, 0, 200, 200, 0, 0x445566FF) && d->clip == 1);
    store_set(s, panel, HUD_KEY_RADIUS, hud_none());
    draw_window(w, &n);
    c = paint_clips(p, &clip_count);
    CHECK(clip_count == 1 && c->radius == 0);

    /* Rows, columns, buttons and boxes draw nothing here, even with a
       background value. */
    hud_handle others[] = {row, column, button, box};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++)
        set(others[i], HUD_KEY_BACKGROUND, 0x445566FF);
    d = draw_window(w, &n);
    CHECK(n == 1 && d->color == 0x445566FF);
    paint_clips(p, &clip_count);
    CHECK(clip_count == 1);

    /* An index beyond the list draws nothing, and a node deleted since it was
       arranged draws nothing but still cuts. */
    paint_begin(p, 2);
    layout_draw(l, s, st, p, count);
    layout_draw(l, s, st, p, 1000);
    store_delete(s, panel);
    paint_node(p, placed, 0);
    layout_draw(l, s, st, p, 0);
    paint_list(p, &n);
    c = paint_clips(p, &clip_count);
    CHECK(n == 0 && clip_count == 1 && c->radius == 0);
    end();
}

/* An open overlay draws no line and casts the shadow of 8. A section that
   opens is cut whatever its type, at what shows of it. */
static void test_draw_open(void)
{
    size_t n, clip_count;
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    hud_handle rail = add_area(dock, PANEL, HUD_AREA_LEFT, 40, -1);
    add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    set(rail, HUD_KEY_BACKGROUND, 0x445566FF);
    set(rail, HUD_KEY_OPEN_SIZE, 160);
    set(rail, HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY);
    const hud_draw *d = draw_window(w, &n);
    CHECK(n == 2 && is_drawn(&d[0], 80, 0, 2, 400, 0, d[0].color) && is_drawn(&d[1], 0, 0, 80, 400, 0, 0x445566FF));
    set_bool(rail, HUD_KEY_OPEN);
    d = draw_window(w, &n);
    CHECK(n == 2 && d[0].kind == HUD_DRAW_SHADOW && d[0].shadow_y == 8 && is_drawn(&d[1], 0, 0, 320, 400, 0, 0x445566FF));

    /* A column is cut, and a box casts the shadow of 8 before its own
       background, unless it has its own elevation. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle dock2 = add(w2, DOCK);
    hud_handle column = add_area(dock2, COLUMN, HUD_AREA_LEFT, 40, -1);
    hud_handle box = add_area(dock2, BOX, HUD_AREA_RIGHT, 40, -1);
    hud_handle both[] = {column, box};
    for (size_t i = 0; i < 2; i++) {
        set(both[i], HUD_KEY_OPEN_SIZE, 100);
        set(both[i], HUD_KEY_OPEN_AS, HUD_OPEN_AS_OVERLAY);
        set_bool(both[i], HUD_KEY_OPEN);
    }
    d = draw_window(w2, &n);
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(n == 2 && d[0].kind == HUD_DRAW_SHADOW && d[1].kind == HUD_DRAW_SHADOW);
    CHECK(clip_count == 3 && is_clip(&c[1], 0, 0, 200, 400, 0, 1) && is_clip(&c[2], 400, 0, 200, 400, 0, 1));
    set(box, HUD_KEY_ELEVATION, 2);
    d = draw_window(w2, &n);
    CHECK(n == 1);
    end();
}

/* A window arranged and its nodes drawn in order, at scale 2. */
static void test_draw_window(void)
{
    size_t n, clip_count;
    begin();
    hud_handle w = window_new("w", 480, 320);
    hud_handle column = add(w, COLUMN);
    hud_handle bar = add_sized(column, PANEL, -1, 30);
    hud_handle panel = add(column, PANEL);
    set(panel, HUD_KEY_GROW, 1);
    hud_handle inner = add_sized(panel, PANEL, -1, 15.25);
    set(bar, HUD_KEY_BACKGROUND, 0x202020FF);
    set(panel, HUD_KEY_BACKGROUND, 0x303030FF);
    set(panel, HUD_KEY_RADIUS, 8);
    set(inner, HUD_KEY_BACKGROUND, 0x404040FF);
    set(column, HUD_KEY_BACKGROUND, 0x101010FF);

    const hud_draw *d = draw_window(w, &n);
    CHECK(count == 4 && n == 3);
    CHECK(is_drawn(&d[0], 20, 20, 920, 60, 0, 0x202020FF) && d[0].clip == 1);
    CHECK(is_drawn(&d[1], 20, 100, 920, 520, 0, 0x303030FF) && d[1].clip == 2);
    CHECK(is_drawn(&d[2], 40, 120, 880, 31, 0, 0x404040FF) && d[2].clip == 3); /* 30.5 rounds up */
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(clip_count == 3);
    CHECK(is_clip(&c[0], 20, 20, 920, 60, 0, 0));
    CHECK(is_clip(&c[1], 20, 100, 920, 520, 16, 0));
    CHECK(is_clip(&c[2], 40, 120, 880, 31, 0, 2));
    end();
}

/* A dock draws the lines between its sections, in the space they take, and
   cuts them at its outline. */
static void test_draw_dock(void)
{
    size_t n, clip_count;
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle dock = add(w, DOCK);
    set(dock, HUD_KEY_RADIUS, 4);
    add_area(dock, BOX, HUD_AREA_TOP, -1, 20);
    add_area(dock, BOX, HUD_AREA_BOTTOM, -1, 10);
    add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    hud_handle right = add_area(dock, BOX, HUD_AREA_RIGHT, 40, -1);
    set(right, HUD_KEY_MARGIN, 5);
    add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    const hud_draw *d = draw_window(w, &n);
    CHECK(n == 3);
    uint32_t line = d[0].color;
    CHECK((line & 0xFF) > 0 && (line & 0xFF) < 0xFF); /* translucent, for any background */
    for (size_t i = 0; i < n; i++)
        CHECK(d[i].color == line && d[i].radius == 0 && d[i].clip == 1 && d[i].kind == HUD_DRAW_BOX);
    /* The header's and footer's lines run their full length, also past the
       section with a margin, which has none. */
    CHECK(is_drawn(&d[0], 0, 40, 600, 2, 0, line));
    CHECK(is_drawn(&d[1], 0, 378, 600, 2, 0, line));
    CHECK(is_drawn(&d[2], 60, 42, 2, 336, 0, line)); /* the left section's */
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(clip_count == 2 && is_clip(&c[0], 0, 0, 600, 400, 8, 0) && is_clip(&c[1], 62, 42, 438, 336, 0, 1));

    /* Lines stay at least one pixel at any scale. */
    arrange(w);
    paint_begin(p, 0.5f);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
    }
    d = paint_list(p, &n);
    CHECK(n == 3 && d[0].rect.height == 1 && d[1].rect.height == 1); /* 94.5 to 95 would be none */
    end();
}

/* A raised panel's shadow is drawn before it cuts, so only what it is in
   cuts the shadow. A sunken one's is within its own clip, over its
   background. */
static void test_draw_shadow(void)
{
    size_t n;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle outer = add(w, PANEL);
    hud_handle panel = add_sized(outer, PANEL, 30, 40);
    set(panel, HUD_KEY_BACKGROUND, 0x445566FF);
    set(panel, HUD_KEY_ELEVATION, 8);
    const hud_draw *d = draw_window(w, &n);
    CHECK(n == 2 && d[0].kind == HUD_DRAW_SHADOW && d[0].clip == 1 && is_drawn(&d[0], 20, 20, 60, 80, 0, d[0].color));
    CHECK(d[1].kind == HUD_DRAW_BOX && d[1].clip == 2);
    set(panel, HUD_KEY_ELEVATION, -8);
    d = draw_window(w, &n);
    CHECK(n == 2 && d[0].kind == HUD_DRAW_BOX && d[1].kind == HUD_DRAW_INNER_SHADOW && d[1].clip == 2);
    end();
}

/* A hovered or pressed handle is highlighted after the last node in its
   dock, cut as the section is. */
static void test_draw_highlight(void)
{
    size_t n;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle column = add(w, COLUMN);
    set(column, HUD_KEY_GAP, 0);
    hud_handle dock = add_sized(column, DOCK, -1, 50);
    hud_handle left = add_area(dock, BOX, HUD_AREA_LEFT, 30, -1);
    hud_handle body = add_area(dock, PANEL, HUD_AREA_CENTER, -1, -1);
    add(body, BOX);
    hud_handle after = add(column, PANEL);
    set(after, HUD_KEY_BACKGROUND, 0x445566FF);
    set(left, HUD_KEY_HANDLE_STATE, 1);

    /* Not resizable: no highlight. */
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
        layout_draw_after(l, p, i);
    }
    paint_list(p, &n);
    CHECK(n == 2);

    set_bool(left, HUD_KEY_RESIZABLE);
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
        layout_draw_after(l, p, i);
    }
    const hud_draw *d = paint_list(p, &n);
    CHECK(n == 3);
    CHECK(is_drawn(&d[1], 58, 0, 6, 100, 0, 0x2563EBCC) && d[1].clip == 1); /* the dock's clip */
    CHECK(d[2].color == 0x445566FF);
    layout_draw_after(l, p, count);
    layout_draw_after(l, p, 1000);
    paint_list(p, &n);
    CHECK(n == 3);

    /* Without a divider, it is on the edge. */
    set(left, HUD_KEY_MARGIN, 2);
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw_after(l, p, i);
    }
    d = paint_list(p, &n);
    CHECK(n == 1 && is_drawn(&d[0], 61, 4, 6, 92, 0, 0x2563EBCC));
    store_set(s, left, HUD_KEY_HANDLE_STATE, hud_none());
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++)
        layout_draw_after(l, p, i);
    paint_list(p, &n);
    CHECK(n == 0);
    end();
}

/* A node with an opacity below 1 fades itself and everything in it as one
   group, which its own cut is within. */
static void test_draw_opacity(void)
{
    size_t n, clip_count;
    const hud_draw *d;
    const hud_clip *c;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle panel = add_sized(w, PANEL, 30, 40);
    hud_handle inner = add_sized(panel, PANEL, 10, 10);
    set(panel, HUD_KEY_BACKGROUND, 0x445566FF);
    set(inner, HUD_KEY_BACKGROUND, 0x778899FF);
    set(panel, HUD_KEY_OPACITY, 1);
    draw_window(w, &n);
    paint_clips(p, &clip_count);
    CHECK(n == 2 && clip_count == 2);

    set(panel, HUD_KEY_OPACITY, 0.5);
    set(inner, HUD_KEY_OPACITY, 0.25);
    d = draw_window(w, &n);
    c = paint_clips(p, &clip_count);
    CHECK(n == 2 && clip_count == 4);
    CHECK(c[0].opacity == 0.5f && c[0].parent == 0 && is_clip(&c[0], 0, 0, 200, 200, 0, 0));
    CHECK(c[1].opacity == 1 && c[1].parent == 1 && d[0].clip == 2);
    CHECK(c[2].opacity == 0.25f && c[2].parent == 2 && c[3].parent == 3 && d[1].clip == 4);

    /* At 0, it keeps its place but nothing in it is drawn. */
    set(panel, HUD_KEY_OPACITY, 0);
    draw_window(w, &n);
    CHECK(n == 0 && is_at(index_of(panel), panel, 0, 0, 100, 100));
    end();
}


/* Scrolling (architecture 7.10) */

static float scroll_at(hud_handle node, int axis)
{
    const hud_value *v = store_get(s, node, (uint16_t)(HUD_KEY_SCROLL_X + axis));
    return v ? (float)v->as.number : -1;
}

static bool range_is(hud_handle node, float x, float y)
{
    size_t i = index_of(node);
    return i < count && placed[i].range[0] == x && placed[i].range[1] == y;
}

/* Along the axis it scrolls, a scroll wants no length of its own, and its
   content gets the length it wants. Across, it fits its content, and the
   content gets its width. */
static void test_scroll_size(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle column = add(w, COLUMN);
    set(column, HUD_KEY_GAP, 0);
    hud_handle scroll = add(column, SCROLL);
    hud_handle a = add_sized(scroll, BOX, -1, 30);
    hud_handle b = add_sized(scroll, BOX, 50, 30);
    arrange(w);
    CHECK(is_at(1, scroll, 0, 0, 200, 0) && range_is(scroll, 0, 60));
    set(scroll, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(is_at(1, scroll, 0, 0, 200, 100) && range_is(scroll, 0, 0));
    CHECK(is_at(2, a, 0, 0, 200, 30) && is_at(3, b, 0, 30, 50, 30));
    CHECK(placed[2].clip == 1 && placed[3].clip == 1 && placed[1].clip == HUD_NO_CLIP); /* it cuts */
    for (int i = 0; i < 3; i++)
        add_sized(scroll, BOX, -1, 30);
    arrange(w);
    CHECK(range_is(scroll, 0, 50) && range_is(column, 0, 0) && range_is(a, 0, 0));
    /* The content, with its padding, is narrowed by the bar's strip. */
    set(scroll, HUD_KEY_PADDING, 10);
    arrange(w);
    CHECK(range_is(scroll, 0, 70) && is_at(2, a, 10, 10, 170, 30));

    /* In a canvas, scrolling both ways by default, it wants nothing either
       way. Vertical, it fits its content across, and a height of its own. */
    hud_handle w2 = window_bare("w2", 200, 100);
    hud_handle canvas = add(w2, CANVAS);
    hud_handle s2 = add(canvas, SCROLL);
    add_sized(s2, BOX, 50, 30);
    arrange(w2);
    CHECK(is_at(1, s2, 0, 0, 0, 0) && range_is(s2, 50, 30));
    set(s2, HUD_KEY_AXIS, HUD_AXIS_VERTICAL);
    arrange(w2);
    CHECK(is_at(1, s2, 0, 0, 50, 0) && range_is(s2, 0, 30));
    set(s2, HUD_KEY_HEIGHT, 20);
    arrange(w2);
    CHECK(is_at(1, s2, 0, 0, 50, 20) && range_is(s2, 0, 10));
    end();
}

/* Children are moved by the position, which is kept within the range as
   the content or the scroll changes size. */
static void test_scroll_position(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle scroll = add_sized(w, SCROLL, -1, 100);
    hud_handle a = add_sized(scroll, BOX, -1, 30);
    hud_handle row = add(scroll, ROW);
    hud_handle in_row = add_sized(row, BOX, 20, 30);
    hud_handle c = add_sized(scroll, BOX, -1, 90);
    arrange(w);
    CHECK(range_is(scroll, 0, 50) && scroll_at(scroll, 1) == -1); /* none is kept as none */
    set(scroll, HUD_KEY_SCROLL_Y, 20);
    arrange(w);
    /* Short of the bar's strip. */
    CHECK(is_at(1, a, 0, -20, 190, 30) && is_at(3, in_row, 0, 10, 20, 30) && is_at(4, c, 0, 40, 190, 90));
    CHECK(scroll_at(scroll, 1) == 20);
    /* Past the end means the end. */
    set(scroll, HUD_KEY_SCROLL_Y, 1000);
    arrange(w);
    CHECK(scroll_at(scroll, 1) == 50 && is_at(1, a, 0, -50, 190, 30));
    /* Content no wider than the view has no x to move along. */
    set(scroll, HUD_KEY_SCROLL_X, 30);
    arrange(w);
    CHECK(scroll_at(scroll, 0) == 0 && is_at(1, a, 0, -50, 190, 30));
    /* The content shrinks, then the scroll grows with the window. */
    set(c, HUD_KEY_HEIGHT, 80);
    arrange(w);
    CHECK(scroll_at(scroll, 1) == 40 && range_is(scroll, 0, 40));
    set(w, HUD_KEY_HEIGHT, 160);
    arrange(w);
    CHECK(scroll_at(scroll, 1) == 0 && range_is(scroll, 0, 0) && is_at(1, a, 0, 0, 200, 30));
    set(w, HUD_KEY_HEIGHT, 100);
    set(scroll, HUD_KEY_SCROLL_Y, 40);
    set(c, HUD_KEY_HEIGHT, 20);
    arrange(w);
    CHECK(scroll_at(scroll, 1) == 0 && range_is(scroll, 0, 0) && is_at(1, a, 0, 0, 200, 30));
    end();
}

static void test_scroll_axes(void)
{
    begin();
    /* Horizontal: a row, which the scroll's height goes across, short of
       the bar's strip. */
    hud_handle w = window_bare("w", 300, 100);
    hud_handle column = add(w, COLUMN);
    hud_handle scroll = add_sized(column, SCROLL, 100, 50);
    set(scroll, HUD_KEY_AXIS, HUD_AXIS_HORIZONTAL);
    hud_handle a = add_sized(scroll, BOX, 60, -1);
    hud_handle b = add_sized(scroll, BOX, 60, 20);
    arrange(w);
    CHECK(range_is(scroll, 20, 0) && is_at(2, a, 0, 0, 60, 40) && is_at(3, b, 60, 0, 60, 20));
    set(scroll, HUD_KEY_SCROLL_X, 15);
    set(scroll, HUD_KEY_SCROLL_Y, 15);
    arrange(w);
    CHECK(is_at(2, a, -15, 0, 60, 40) && scroll_at(scroll, 1) == 0);
    /* Unset, it wants no width: here the column gives it the window's. */
    store_set(s, scroll, HUD_KEY_WIDTH, hud_none());
    arrange(w);
    CHECK(is_at(1, scroll, 0, 0, 300, 50) && range_is(scroll, 0, 0) && scroll_at(scroll, 0) == 0);

    /* Both: a column whose children are as wide as the widest, and at
       least as the view. Both bars show, so the view is 90 by 40. */
    hud_handle w2 = window_bare("w2", 300, 100);
    hud_handle canvas = add(w2, CANVAS);
    hud_handle both = add_sized(canvas, SCROLL, 100, 50);
    set(both, HUD_KEY_AXIS, HUD_AXIS_BOTH);
    hud_handle wide = add_sized(both, BOX, 150, 30);
    hud_handle any = add_sized(both, BOX, -1, 30);
    arrange(w2);
    CHECK(range_is(both, 60, 20) && is_at(2, wide, 0, 0, 150, 30) && is_at(3, any, 0, 30, 150, 30));
    set(both, HUD_KEY_SCROLL_X, 10);
    set(both, HUD_KEY_SCROLL_Y, 5);
    arrange(w2);
    CHECK(is_at(2, wide, -10, -5, 150, 30) && is_at(3, any, -10, 25, 150, 30));
    set(wide, HUD_KEY_WIDTH, 50);
    arrange(w2);
    CHECK(range_is(both, 0, 10) && is_at(3, any, 0, 25, 90, 30) && scroll_at(both, 0) == 0);
    end();
}

/* A scroll in a scroll: each has its own range, and what is in the inner
   one moves by both. */
static void test_scroll_nested(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle outer = add_sized(w, SCROLL, -1, 100);
    set(outer, HUD_KEY_GAP, 0);
    hud_handle inner = add_sized(outer, SCROLL, -1, 60);
    hud_handle deep = add_sized(inner, BOX, -1, 100);
    add_sized(outer, BOX, -1, 80);
    set(outer, HUD_KEY_SCROLL_Y, 10);
    set(inner, HUD_KEY_SCROLL_Y, 30);
    arrange(w);
    CHECK(range_is(outer, 0, 40) && range_is(inner, 0, 40));
    /* Each is short of the strip of the bar of the scroll it is in. */
    CHECK(is_at(1, inner, 0, -10, 190, 60) && is_at(2, deep, 0, -40, 180, 100));
    CHECK(placed[2].clip == 1 && placed[1].clip == 0);
    end();
}

static bool bar_is(hud_bar bar, hud_handle node, int axis, float start, float length, float thumb, float thumb_length,
                   bool over)
{
    return hud_handle_equal(bar.node, node) && bar.axis == axis && near(bar.start, start) && near(bar.length, length) &&
           near(bar.thumb, thumb) && near(bar.thumb_length, thumb_length) && bar.over == over;
}

/* A bar along the right or bottom edge, only where the content is longer,
   unless bar is false; the thumb shows how much is in view. */
static void test_scroll_bar(void)
{
    begin();
    hud_handle w = window_bare("w", 200, 100);
    hud_handle canvas = add(w, CANVAS);
    hud_handle scroll = add_sized(canvas, SCROLL, 200, 100);
    hud_handle box = add_sized(scroll, BOX, -1, 80);
    arrange(w);
    CHECK(store_exists(s, box) && !store_exists(s, layout_bar_at(l, 195, 50).node)); /* it fits */
    set(box, HUD_KEY_HEIGHT, 150);
    arrange(w);
    CHECK(bar_is(layout_bar_at(l, 195, 50), scroll, 1, 2, 96, 2, 64, true));
    CHECK(bar_is(layout_bar_at(l, 190, 0), scroll, 1, 2, 96, 2, 64, true));
    CHECK(!store_exists(s, layout_bar_at(l, 189.9f, 50).node) && !store_exists(s, layout_bar_at(l, 195, 100).node));
    set(scroll, HUD_KEY_SCROLL_Y, 50);
    arrange(w);
    CHECK(bar_is(layout_bar_at(l, 195, 50), scroll, 1, 2, 96, 34, 64, true));
    /* The thumb is never shorter than 24. */
    set(box, HUD_KEY_HEIGHT, 10000);
    arrange(w);
    CHECK(bar_is(layout_bar_at(l, 195, 50), scroll, 1, 2, 96, 2 + 72 * 50 / 9900.0f, 24, true));
    /* A pressed bar is found wherever the pointer is. */
    set(scroll, HUD_KEY_BAR_STATE_Y, WIDGET_PRESSED);
    arrange(w);
    CHECK(bar_is(layout_bar_at(l, 10, 10), scroll, 1, 2, 96, 2 + 72 * 50 / 9900.0f, 24, false));
    store_set(s, scroll, HUD_KEY_BAR_STATE_Y, hud_none());
    /* No bar. */
    store_set(s, scroll, HUD_KEY_BAR, hud_bool(false));
    arrange(w);
    CHECK(!store_exists(s, layout_bar_at(l, 195, 50).node) && range_is(scroll, 0, 9900));
    store_set(s, scroll, HUD_KEY_BAR, hud_bool(true));

    /* Both: each stops short of the corner, and its thumb shows how much
       of the content is in the view, 190 by 90. */
    set(scroll, HUD_KEY_AXIS, HUD_AXIS_BOTH);
    set(box, HUD_KEY_WIDTH, 400);
    set(box, HUD_KEY_HEIGHT, 200);
    store_set(s, scroll, HUD_KEY_SCROLL_Y, hud_none());
    arrange(w);
    CHECK(range_is(scroll, 210, 110));
    CHECK(bar_is(layout_bar_at(l, 195, 50), scroll, 1, 2, 86, 2, 86 * 90 / 200.0f, true));
    CHECK(bar_is(layout_bar_at(l, 50, 95), scroll, 0, 2, 186, 2, 186 * 190 / 400.0f, true));
    CHECK(!store_exists(s, layout_bar_at(l, 195, 95).node)); /* the corner */

    /* Something outside the scroll over the bar covers it. */
    hud_handle over = add_sized(canvas, BOX, 10, 10);
    set(over, HUD_KEY_X, 190);
    arrange(w);
    CHECK(!store_exists(s, layout_bar_at(l, 195, 5).node) && layout_bar_at(l, 195, 50).over);
    /* But not what is within it. */
    store_set(s, over, HUD_KEY_X, hud_none());
    hud_handle inside = add_sized(scroll, BOX, 10, 10);
    store_delete(s, over);
    arrange(w);
    CHECK(store_exists(s, inside) && layout_bar_at(l, 195, 50).over);

    /* Nested bars sit side by side, as the inner scroll is short of the
       outer one's strip. One as wide as the outer scroll has its bar cut
       off under the outer one's, which wins there. */
    hud_handle w2 = window_bare("w2", 100, 100);
    hud_handle outer = add_sized(w2, SCROLL, -1, 100);
    hud_handle inner = add_sized(outer, SCROLL, -1, 100);
    add_sized(inner, BOX, -1, 200);
    add_sized(outer, BOX, -1, 50);
    arrange(w2);
    CHECK(bar_is(layout_bar_at(l, 85, 50), inner, 1, 2, 96, 2, 48, true));
    CHECK(bar_is(layout_bar_at(l, 95, 50), outer, 1, 2, 96, 2, 64, true));
    set(outer, HUD_KEY_AXIS, HUD_AXIS_VERTICAL);
    set(inner, HUD_KEY_WIDTH, 100);
    arrange(w2);
    CHECK(bar_is(layout_bar_at(l, 95, 50), outer, 1, 2, 96, 2, 64, true));
    end();
}

static bool strip_is(hud_handle node, float x, float y)
{
    size_t i = index_of(node);
    return i < count && placed[i].strip[0] == x && placed[i].strip[1] == y;
}

/* A scroll scrolls both ways by default. A bar takes a strip of its own,
   10 wide, along the right or bottom edge, and the content is arranged in
   the rest, the view: ranges and thumbs are against the view. Each strip
   shortens the view across it, so may call for the other bar too. */
static void test_scroll_view(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle canvas = add(w, CANVAS);
    hud_handle scroll = add_sized(canvas, SCROLL, 100, 100);
    hud_handle box = add_sized(scroll, BOX, 95, 95);
    hud_handle any = add_sized(scroll, BOX, -1, 0);
    arrange(w);
    CHECK(strip_is(scroll, 0, 0) && range_is(scroll, 0, 0) && is_at(3, any, 0, 95, 100, 0));
    CHECK(!store_exists(s, layout_bar_at(l, 95, 50).node) && !store_exists(s, layout_bar_at(l, 50, 95).node));

    /* Taller: the vertical bar's strip leaves 90 across, too little for 95. */
    set(box, HUD_KEY_HEIGHT, 150);
    arrange(w);
    CHECK(strip_is(scroll, 10, 10) && range_is(scroll, 5, 60) && is_at(3, any, 0, 150, 95, 0));
    CHECK(bar_is(layout_bar_at(l, 95, 50), scroll, 1, 2, 86, 2, 86 * 90 / 150.0f, true));
    CHECK(bar_is(layout_bar_at(l, 50, 95), scroll, 0, 2, 86, 2, 86 * 90 / 95.0f, true));
    CHECK(!store_exists(s, layout_bar_at(l, 95, 95).node)); /* the corner */
    /* And the reverse. */
    set(box, HUD_KEY_WIDTH, 150);
    set(box, HUD_KEY_HEIGHT, 95);
    arrange(w);
    CHECK(strip_is(scroll, 10, 10) && range_is(scroll, 60, 5));

    /* One bar: the horizontal one, along the whole bottom, and content
       narrower than the view reaches the strip and no further. */
    set(box, HUD_KEY_HEIGHT, 50);
    arrange(w);
    CHECK(strip_is(scroll, 0, 10) && range_is(scroll, 50, 0) && is_at(3, any, 0, 50, 150, 0));
    CHECK(bar_is(layout_bar_at(l, 50, 95), scroll, 0, 2, 96, 2, 64, true));
    CHECK(!store_exists(s, layout_bar_at(l, 95, 50).node));
    set(box, HUD_KEY_WIDTH, 50);
    set(box, HUD_KEY_HEIGHT, 150);
    arrange(w);
    CHECK(strip_is(scroll, 10, 0) && range_is(scroll, 0, 50) && is_at(3, any, 0, 150, 90, 0));
    CHECK(bar_is(layout_bar_at(l, 95, 50), scroll, 1, 2, 96, 2, 64, true));

    /* With bar false, no strip: the view is the whole scroll. */
    store_set(s, scroll, HUD_KEY_BAR, hud_bool(false));
    set(box, HUD_KEY_WIDTH, 150);
    arrange(w);
    CHECK(strip_is(scroll, 0, 0) && range_is(scroll, 50, 50) && is_at(3, any, 0, 150, 150, 0));
    CHECK(!store_exists(s, layout_bar_at(l, 95, 50).node) && !store_exists(s, layout_bar_at(l, 50, 95).node));
    store_set(s, scroll, HUD_KEY_BAR, hud_none());

    /* Vertical, it does not scroll across, so shows no bar there. */
    set(scroll, HUD_KEY_AXIS, HUD_AXIS_VERTICAL);
    arrange(w);
    CHECK(strip_is(scroll, 10, 0) && range_is(scroll, 0, 50) && is_at(3, any, 0, 150, 90, 0));
    end();
}

/* A tree in a scroll of the default axis is as wide as its longest row, and
   each row as wide as that, so the scroll can move across to it. */
static void test_scroll_tree(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle canvas = add(w, CANVAS);
    hud_handle scroll = add_sized(canvas, SCROLL, 100, 60);
    hud_handle tree = add(scroll, TREE);
    hud_handle a = add(tree, TREE_ITEM);
    add_sized(a, BOX, 40, 10);
    hud_handle b = add(tree, TREE_ITEM);
    add_sized(b, BOX, 200, 10);
    arrange(w);
    /* 8 padding each side, the arrow's 16 and the gap of 6 before the box. */
    float row = 16 + 16 + 6 + 200;
    CHECK(strip_is(scroll, 0, 10) && range_is(scroll, row - 100, 0));
    CHECK(is_at(2, tree, 0, 0, row, 48) && is_at(3, a, 0, 0, row, 24) && is_at(5, b, 0, 24, row, 24));
    /* A third row is too many for the view above the bar. */
    hud_handle c = add(tree, TREE_ITEM);
    arrange(w);
    CHECK(strip_is(scroll, 10, 10) && range_is(scroll, row - 90, 72 - 50) && is_at(7, c, 0, 48, row, 24));
    end();
}

/* The thumbs are drawn after the last node in each scroll, innermost first,
   in its color, faint, or stronger while the bar is hovered or pressed. */
static void test_draw_bar(void)
{
    size_t n;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle outer = add_sized(w, SCROLL, -1, 100);
    hud_handle inner = add_sized(outer, SCROLL, -1, 150);
    add_sized(inner, BOX, -1, 200);
    set(outer, HUD_KEY_COLOR, 0x336699C8);
    set(inner, HUD_KEY_BAR_STATE_Y, WIDGET_HOVERED);
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
        CHECK(paint_list(p, &n) && n == 0);
        layout_draw_after(l, p, i);
        paint_list(p, &n);
        CHECK(n == (i < 2 ? 0 : 2));
    }
    const hud_draw *d = paint_list(p, &n);
    /* The inner one's, strong, with its color passed down: 200 * 0.7 = 140,
       and a thumb 146 * 150 / 200 long, left of the outer one's strip and
       cut to the outer one's view, its second clip. The outer's takes
       96 * 100 / 150 of its track. */
    CHECK(is_drawn(&d[0], 164, 4, 12, 219, 6, 0x3366998C) && d[0].clip == 2);
    CHECK(is_drawn(&d[1], 184, 4, 12, 128, 6, 0x33669950) && d[1].clip == 0);
    end();
}

static hud_handle focus_of(hud_handle window)
{
    const hud_value *v = store_get(s, window, HUD_KEY_FOCUS);
    return v && v->type == HUD_VALUE_HANDLE ? v->as.handle : NONE;
}

/* A button is focusable unless disabled or its focusable is false, and a
   panel only if its focusable is true. Arranging drops the focus from a
   node that is no longer placed or can no longer have it. */
static void test_focus(void)
{
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle b = add(w, BUTTON);
    hud_handle panel = add(w, PANEL);
    arrange(w);
    CHECK(count == 2 && placed[0].focusable && !placed[1].focusable);
    store_set(s, panel, HUD_KEY_FOCUSABLE, hud_bool(true));
    store_set(s, b, HUD_KEY_FOCUSABLE, hud_bool(false));
    arrange(w);
    CHECK(!placed[0].focusable && placed[1].focusable);
    store_set(s, panel, HUD_KEY_DISABLED, hud_bool(true));
    store_set(s, b, HUD_KEY_FOCUSABLE, hud_none());
    arrange(w);
    CHECK(placed[0].focusable && !placed[1].focusable);
    store_set(s, panel, HUD_KEY_DISABLED, hud_none());

    /* Kept while it can have it; dropped, as no node, once it cannot. */
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(b));
    arrange(w);
    CHECK(hud_handle_equal(focus_of(w), b));
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));
    arrange(w);
    const hud_value *v = store_get(s, w, HUD_KEY_FOCUS);
    CHECK(v && v->type == HUD_VALUE_HANDLE && hud_handle_equal(v->as.handle, NONE));
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(panel));
    store_delete(s, panel);
    arrange(w);
    CHECK(hud_handle_equal(focus_of(w), NONE));
    /* Not placed in this window. */
    hud_handle other = window_bare("other", 100, 100);
    hud_handle elsewhere = add(other, BUTTON);
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(elsewhere));
    arrange(w);
    CHECK(hud_handle_equal(focus_of(w), NONE));
    end();
}

/* The ring is drawn around the focus, after the last node within it, only
   while the focus was moved by a key and the window is active. */
static void test_draw_focus(void)
{
    size_t n;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle b = add(w, BUTTON);
    add(b, BOX);
    add(w, BOX);
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(b));
    for (int keyboard = 0; keyboard < 2; keyboard++)
        for (int active = 0; active < 2; active++) {
            store_set(s, w, HUD_KEY_FOCUS_KEYBOARD, keyboard ? hud_bool(true) : hud_none());
            store_set(s, w, HUD_KEY_ACTIVE, hud_bool(active));
            arrange_at(w, 2);
            paint_begin(p, 2);
            for (size_t i = 0; i < count; i++) {
                paint_node(p, placed, i);
                layout_draw_after(l, p, i);
                paint_list(p, &n);
                CHECK(n == (keyboard && active && i >= 1 ? 1u : 0u));
            }
        }
    const hud_draw *d = paint_list(p, &n);
    CHECK(d[0].kind == HUD_DRAW_OUTLINE && d[0].color == 0x2563EBCC);
    /* The button fills the window, 100 by 100, at scale 2. */
    CHECK(d[0].rect.x == -6 && d[0].rect.y == -6 && d[0].rect.width == 212 && d[0].rect.height == 212);
    CHECK(d[0].radius == 6);
    end();
}

static hud_handle selected_of(hud_handle tabs)
{
    const hud_value *v = store_get(s, tabs, HUD_KEY_SELECTED);
    return v && v->type == HUD_VALUE_HANDLE ? v->as.handle : NONE;
}

static bool marked(hud_handle tab)
{
    const hud_value *v = store_get(s, tab, HUD_KEY_SELECTED_MARK);
    return v && v->type == HUD_VALUE_BOOL && v->as.boolean;
}

/* A closable tab without a title: its title is its close mark, with padding. */
static hud_handle add_tab(hud_handle tabs)
{
    hud_handle tab = add(tabs, TAB);
    store_set(s, tab, HUD_KEY_CLOSABLE, hud_bool(true));
    return tab;
}

/* The tabs' titles in a row along the strip, as high as the highest, and
   the selected tab's page below it, a column with the tabs node's padding
   and gap. Other tabs' pages are not placed. */
static void test_tabs_place(void)
{
    float width, height;
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle tabs = add(w, TABS);
    hud_handle a = add_tab(tabs), b = add_tab(tabs), c = add_tab(tabs);
    hud_handle in_a = add_sized(a, BOX, -1, 30), in_b = add_sized(b, BOX, 40, 20), in_b2 = add_sized(b, BOX, -1, 10);
    widgets_measure(s, st, engine, a, &width, &height);
    CHECK(width == 36 && height > 16);
    float h = height;

    /* With none selected, the first is. */
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), a) && marked(a) && !marked(b) && !marked(c));
    CHECK(count == 5 && is_at(0, tabs, 0, 0, 300, 200));
    CHECK(is_at(1, a, 0, 0, 36, h) && is_at(2, in_a, 10, h + 10, 280, 30));
    CHECK(is_at(3, b, 36, 0, 36, h) && is_at(4, c, 72, 0, 36, h));
    CHECK(placed[0].range[0] == 0 && placed[0].focusable && !placed[1].focusable);

    /* Another selection: its page, with the tabs node's padding and gap,
       and the one before gone. */
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(b));
    set(tabs, HUD_KEY_PADDING, 5);
    set(tabs, HUD_KEY_GAP, 2);
    arrange(w);
    CHECK(marked(b) && !marked(a) && count == 6 && index_of(in_a) == count);
    CHECK(is_at(2, b, 36, 0, 36, h));
    CHECK(is_at(3, in_b, 5, h + 5, 40, 20) && is_at(4, in_b2, 5, h + 27, 290, 10));
    /* Of its own, as wide as its titles or its page, the wider, and as high
       as both. */
    hud_handle w2 = window_bare("w2", 300, 200);
    hud_handle canvas = add(w2, CANVAS);
    hud_handle narrow = add(canvas, TABS);
    hud_handle first = add_tab(narrow);
    add_tab(narrow);
    arrange(w2);
    CHECK(is_at(1, narrow, 0, 0, 72, h + 20));
    add_sized(first, BOX, 100, 30);
    arrange(w2);
    CHECK(is_at(1, narrow, 0, 0, 120, h + 50));
    end();
}

/* The selection stays on one of the tabs: the host's, or after one that
   goes the one now where it was, else the last, and none without tabs. */
static void test_tabs_selection(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 200);
    hud_handle tabs = add(w, TABS);
    hud_handle a = add_tab(tabs), b = add_tab(tabs), c = add_tab(tabs), d = add_tab(tabs);
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(b));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), b) && marked(b));

    /* Removed: the one after it. */
    store_delete(s, b);
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), c) && marked(c) && !marked(a) && !marked(d));
    /* Moved away: the same. */
    hud_handle other = add(w, TABS);
    store_move(s, c, other, NONE);
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), d) && marked(d) && hud_handle_equal(selected_of(other), c));
    /* The last removed: the one before it. */
    store_delete(s, d);
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), a) && marked(a));
    /* A selection that is not one of its tabs is treated the same. */
    hud_handle e = add_tab(tabs);
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(w));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), a));
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(e));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), e) && marked(e) && !marked(a));
    /* None at all: none. */
    store_delete(s, a);
    store_delete(s, e);
    arrange(w);
    CHECK(store_get(s, tabs, HUD_KEY_SELECTED)->type == HUD_VALUE_HANDLE && !store_exists(s, selected_of(tabs)) &&
          !store_get(s, tabs, HUD_KEY_SELECTED_AT));
    /* Then a new one is. */
    hud_handle f = add_tab(tabs);
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tabs), f) && marked(f));
    end();
}

/* A strip longer than the tabs node moves along x, kept within its range,
   and shows the selected tab when the selection changes. */
static void test_tabs_strip(void)
{
    begin();
    hud_handle w = window_bare("w", 100, 200);
    hud_handle tabs = add(w, TABS);
    hud_handle t[5];
    for (int i = 0; i < 5; i++)
        t[i] = add_tab(tabs);
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(t[4]));
    arrange(w);
    float h = placed[1].rect.height;
    CHECK(placed[0].range[0] == 80 && placed[0].range[1] == 0 && scroll_at(tabs, 0) == 80);
    CHECK(is_at(1, t[0], -80, 0, 36, h) && is_at(5, t[4], 64, 0, 36, h));
    /* The wheel moves the strip, over it, not over the page. */
    CHECK(bar_is(layout_wheel_at(l, 50, 1), tabs, 0, 0, 0, 0, 0, true));
    CHECK(!store_exists(s, layout_wheel_at(l, 50, h + 1).node) && !store_exists(s, layout_wheel_at(l, 50, 199).node));

    /* Selecting one before the view moves it just enough. */
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(t[1]));
    arrange(w);
    CHECK(scroll_at(tabs, 0) == 36 && is_at(2, t[1], 0, 0, 36, h));
    /* One in view: it stays. */
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(t[2]));
    arrange(w);
    CHECK(scroll_at(tabs, 0) == 36);
    /* Moved by the user, it stays, within its range, while the selection
       does not change. */
    set(tabs, HUD_KEY_SCROLL_X, 10);
    arrange(w);
    CHECK(scroll_at(tabs, 0) == 10 && is_at(1, t[0], -10, 0, 36, h));
    set(tabs, HUD_KEY_SCROLL_X, 1000);
    arrange(w);
    CHECK(scroll_at(tabs, 0) == 80);
    /* Room for all: no range, at the start, and no wheel. */
    set(w, HUD_KEY_WIDTH, 300);
    arrange(w);
    CHECK(placed[0].range[0] == 0 && scroll_at(tabs, 0) == 0 && is_at(1, t[0], 0, 0, 36, h));
    CHECK(!store_exists(s, layout_wheel_at(l, 50, 1).node));
    end();
}

/* A tabs node's background is its strip's, and it cuts what is in it. With
   the focus, its ring is around the selected tab's title, cut as the title
   is, by the tabs node, so it does not spill past the strip. */
static void test_draw_tabs(void)
{
    size_t n, clip_count;
    const hud_draw *d;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle tabs = add(w, TABS);
    add_tab(tabs);
    hud_handle b = add_tab(tabs);
    add_sized(b, BOX, -1, 10);
    set(tabs, HUD_KEY_BACKGROUND, 0x445566FF);
    store_set(s, tabs, HUD_KEY_SELECTED, hud_handle_value(b));
    d = draw_window(w, &n);
    float h = placed[1].rect.height;
    /* Drawn to whole pixels. */
    CHECK(n == 1 && d->rect.x == 0 && d->rect.y == 0 && d->rect.width == 200 && d->rect.height == 74 &&
          2 * h > 73 && d->color == 0x445566FF && d->clip == 1);
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(clip_count == 1 && is_clip(c, 0, 0, 200, 200, 0, 0));

    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(tabs));
    store_set(s, w, HUD_KEY_FOCUS_KEYBOARD, hud_bool(true));
    store_set(s, w, HUD_KEY_ACTIVE, hud_bool(true));
    arrange_at(w, 2);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, st, p, i);
        layout_draw_after(l, p, i);
    }
    d = paint_list(p, &n);
    CHECK(n == 2 && d[1].kind == HUD_DRAW_OUTLINE && d[1].clip == 1);
    d++;
    CHECK(d[0].rect.x == 2 * 36 - 6 && d[0].rect.y == -6 && d[0].rect.width == 2 * 36 + 12 &&
          d[0].rect.height >= 2 * h + 11 && d[0].rect.height <= 2 * h + 13);
    end();
}

/* An accordion's items stacked as a column, each placed as its title, as
   wide as the accordion, with its content, a column with its padding and
   gap, below the title while it is open. One with grow takes what is left
   of the accordion's height while open, and nothing more while closed. The
   accordion keeps the item its keys are on, unmarked. */
static void test_accordion_place(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle accordion = add(w, ACCORDION);
    hud_handle a = add(accordion, FOLD), b = add(accordion, FOLD), c = add(accordion, FOLD);
    hud_handle in_a = add_sized(a, BOX, -1, 40), in_b = add_sized(b, BOX, -1, 30), in_c = add_sized(c, BOX, -1, 10);
    set_bool(a, HUD_KEY_OPEN);
    set_bool(c, HUD_KEY_OPEN);
    set(c, HUD_KEY_GROW, 1);
    float width, h;
    widgets_measure(s, st, engine, a, &width, &h);
    CHECK(width == 36 && h > 16);
    arrange(w);
    CHECK(count == 6 && is_at(0, accordion, 0, 0, 300, 300));
    CHECK(is_at(1, a, 0, 0, 300, h) && is_at(2, in_a, 10, h + 10, 280, 40));
    CHECK(is_at(3, b, 0, h + 60, 300, h) && index_of(in_b) == count);
    /* c's place is the rest: its title, and below it its content. */
    float rest = 300 - (2 * h + 60) - h;
    CHECK(is_at(4, c, 0, 2 * h + 60, 300, h) && is_at(5, in_c, 10, 3 * h + 70, 280, 10));
    CHECK(rest > 30 && placed[5].clip == HUD_NO_CLIP && placed[0].focusable && !placed[1].focusable);
    CHECK(hud_handle_equal(selected_of(accordion), a) && !marked(a) && !marked(b));
    size_t n;
    const size_t *openings = layout_openings(l, &n);
    CHECK(n == 3 && openings[0] == 1 && openings[1] == 3 && openings[2] == 4);
    /* Content with grow takes what is left of the item's place. */
    hud_handle grows = add(c, BOX);
    set(grows, HUD_KEY_GROW, 1);
    arrange(w);
    CHECK(is_at(6, grows, 10, 3 * h + 90, 280, 300 - (3 * h + 90) - 10));

    /* Closed, an item with grow is its title only, and the accordion has
       room left over. Opened, the other's content shows. */
    store_set(s, c, HUD_KEY_OPEN, hud_bool(false));
    set_bool(b, HUD_KEY_OPEN);
    arrange(w);
    CHECK(count == 6 && is_at(3, b, 0, h + 60, 300, h) && is_at(4, in_b, 10, 2 * h + 70, 280, 30));
    CHECK(is_at(5, c, 0, 2 * h + 110, 300, h) && index_of(in_c) == count);

    /* Of its own, as high as its items, and as wide as the widest. */
    hud_handle w2 = window_bare("w2", 300, 300);
    hud_handle canvas = add(w2, CANVAS);
    hud_handle fits = add(canvas, ACCORDION);
    hud_handle only = add(fits, FOLD);
    add_sized(only, BOX, 100, 30);
    set(fits, HUD_KEY_GAP, 4);
    add(fits, FOLD);
    arrange(w2);
    CHECK(is_at(1, fits, 0, 0, 36, 2 * h + 4));
    set_bool(only, HUD_KEY_OPEN);
    arrange(w2);
    CHECK(is_at(1, fits, 0, 0, 120, 2 * h + 54) && is_at(2, only, 0, 0, 120, h));
    end();
}

/* While an item opens or closes, its place shows as much of its content as
   it has come, without growing, and what is in it is cut to that. It moves
   as layout_opened says, and arranged as it ends, it is there at once. */
static void test_accordion_opening(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle accordion = add(w, ACCORDION);
    hud_handle a = add(accordion, FOLD), b = add(accordion, FOLD);
    hud_handle in_a = add_sized(a, BOX, -1, 40);
    add_sized(b, BOX, -1, 10);
    set(a, HUD_KEY_GROW, 1);
    set_bool(a, HUD_KEY_OPEN);
    layout_opened(s, a, false);
    CHECK(store_get(s, a, HUD_KEY_OPENING)->as.number == 0);
    set(a, HUD_KEY_OPENING, 0.5);
    arrange(w);
    float h = placed[1].rect.height;
    /* Half of its content, 60, shows. */
    CHECK(is_at(1, a, 0, 0, 300, h) && is_at(2, in_a, 10, h + 10, 280, 40) && is_at(3, b, 0, h + 30, 300, h));
    CHECK(placed[2].clip == 1 && placed[1].clip == HUD_NO_CLIP);
    /* Closing, as far as it has come, its content still listed. */
    store_set(s, a, HUD_KEY_OPEN, hud_bool(false));
    set(a, HUD_KEY_OPENING, 0.25);
    arrange(w);
    CHECK(count == 4 && is_at(3, b, 0, h + 15, 300, h));
    arrange_final(w);
    CHECK(count == 3 && is_at(2, b, 0, h, 300, h));
    /* At rest, open, with grow, and nothing cut. */
    set_bool(a, HUD_KEY_OPEN);
    store_set(s, a, HUD_KEY_OPENING, hud_none());
    arrange(w);
    CHECK(is_at(3, b, 0, 300 - h, 300, h) && placed[2].clip == HUD_NO_CLIP);
    /* layout_opened leaves other items of other types alone. */
    layout_opened(s, b, true);
    CHECK(store_get(s, b, HUD_KEY_OPENING)->as.number == 1);
    layout_opened(s, accordion, true);
    CHECK(!store_get(s, accordion, HUD_KEY_OPENING));
    end();
}

/* An item that opens or closes cuts what is in it to its place, its title
   and what shows below. */
static void test_draw_accordion(void)
{
    size_t n, clip_count;
    begin();
    hud_handle w = window_bare("w", 100, 100);
    hud_handle accordion = add(w, ACCORDION);
    hud_handle a = add(accordion, FOLD);
    add_sized(a, BOX, -1, 40);
    set_bool(a, HUD_KEY_OPEN);
    set(a, HUD_KEY_OPENING, 0.5);
    draw_window(w, &n);
    float h = placed[1].rect.height;
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(clip_count == 1 && c[0].rect.x == 0 && c[0].rect.y == 0 && c[0].rect.width == 200);
    CHECK(c[0].rect.height > 2 * (h + 30) - 1 && c[0].rect.height < 2 * (h + 30) + 1);
    /* At rest, nothing is cut. */
    store_set(s, a, HUD_KEY_OPENING, hud_none());
    draw_window(w, &n);
    paint_clips(p, &clip_count);
    CHECK(clip_count == 0);
    end();
}

/* The item the keys are on stays on one of the items as a tabs node's
   selection does, without the mark, and the focus ring is around its
   title. A removed one gives the one after it. */
static void test_accordion_current(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle accordion = add(w, ACCORDION);
    hud_handle a = add(accordion, FOLD), b = add(accordion, FOLD), c = add(accordion, FOLD);
    store_set(s, accordion, HUD_KEY_SELECTED, hud_handle_value(b));
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(accordion));
    store_set(s, w, HUD_KEY_FOCUS_KEYBOARD, hud_bool(true));
    store_set(s, w, HUD_KEY_ACTIVE, hud_bool(true));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(accordion), b) && !marked(b));
    store_delete(s, b);
    arrange(w);
    CHECK(hud_handle_equal(selected_of(accordion), c) && !marked(c) && !marked(a));
    paint_begin(p, 1);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw_after(l, p, i);
    }
    size_t n;
    const hud_draw *d = paint_list(p, &n);
    float h = placed[2].rect.height;
    /* Drawn to whole pixels. */
    CHECK(n == 1 && d[0].kind == HUD_DRAW_OUTLINE && d[0].rect.x == -3 && d[0].rect.width == 306);
    CHECK(d[0].rect.y > h - 4 && d[0].rect.y < h - 2 && d[0].rect.height > h + 5 && d[0].rect.height < h + 7);
    store_delete(s, a);
    store_delete(s, c);
    arrange(w);
    CHECK(!store_exists(s, selected_of(accordion)) && store_get(s, accordion, HUD_KEY_SELECTED));
    end();
}

/* A tree's items are rows, in the order of the tree, those in closed items
   left out, each as wide as the tree and as high as its padding and the
   higher of an icon and what else is in it, which follows its indent and
   arrow after its gap, centred across it. */
static void test_tree_place(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle tree = add(w, TREE);
    hud_handle a = add(tree, TREE_ITEM);
    hud_handle box = add_sized(a, BOX, 40, 10);
    hud_handle a1 = add(a, TREE_ITEM), a2 = add(a, TREE_ITEM);
    hud_handle a2x = add(a2, TREE_ITEM);
    hud_handle in_a1 = add_sized(a1, BOX, 20, 30);
    hud_handle b = add(tree, TREE_ITEM);
    set_bool(a, HUD_KEY_OPEN);
    arrange(w);
    CHECK(count == 7 && is_at(0, tree, 0, 0, 300, 300) && placed[0].focusable && !placed[1].focusable);
    CHECK(is_at(1, a, 0, 0, 300, 24) && is_at(2, box, 30, 7, 40, 10));
    /* a1 is set in by one level, and as high as what is in it, with its padding. */
    CHECK(is_at(3, a1, 0, 24, 300, 38) && is_at(4, in_a1, 46, 28, 20, 30));
    CHECK(is_at(5, a2, 0, 62, 300, 24) && index_of(a2x) == count && is_at(6, b, 0, 86, 300, 24));
    /* Nothing is selected until something is. */
    CHECK(!store_get(s, tree, HUD_KEY_SELECTED) && !marked(a));
    set_bool(a2, HUD_KEY_OPEN);
    set(tree, HUD_KEY_GAP, 2);
    set(tree, HUD_KEY_PADDING, 5);
    set(tree, HUD_KEY_INDENT, 10);
    arrange(w);
    CHECK(count == 8 && is_at(1, a, 5, 5, 290, 24) && is_at(6, a2x, 5, 5 + 24 + 38 + 24 + 6, 290, 24));
    CHECK(is_at(4, in_a1, 5 + 8 + 10 + 16 + 6, 5 + 24 + 2 + 4, 20, 30) && is_at(7, b, 5, 5 + 24 * 3 + 38 + 8, 290, 24));
    /* Closed, a holds none of them. */
    store_set(s, a, HUD_KEY_OPEN, hud_bool(false));
    arrange(w);
    CHECK(count == 4 && is_at(3, b, 5, 5 + 24 + 2, 290, 24));

    /* Of its own, as wide as its widest row, and as high as its rows. */
    hud_handle w2 = window_bare("w2", 300, 300);
    hud_handle canvas = add(w2, CANVAS);
    hud_handle fits = add(canvas, TREE);
    hud_handle c = add(fits, TREE_ITEM);
    add_sized(c, BOX, 40, 10);
    add(c, TREE_ITEM);
    add(fits, TREE_ITEM);
    arrange(w2);
    CHECK(is_at(1, fits, 0, 0, 16 + 16 + 6 + 40, 48));
    set_bool(c, HUD_KEY_OPEN);
    arrange(w2);
    CHECK(is_at(1, fits, 0, 0, 16 + 16 + 6 + 40, 72) && is_at(2, c, 0, 0, 78, 24) && is_at(4, placed[4].node, 0, 24, 78, 24));
    end();
}

/* The selection stays on an item that shows: one in a closed item moves to
   the outermost closed one, and one removed or not an item of the tree
   goes to none. The selected row is marked. The focus ring is around it,
   or around the tree when none is selected. */
static void test_tree_selection(void)
{
    begin();
    hud_handle w = window_bare("w", 300, 300);
    hud_handle tree = add(w, TREE);
    hud_handle a = add(tree, TREE_ITEM), b = add(tree, TREE_ITEM);
    hud_handle a1 = add(a, TREE_ITEM);
    hud_handle a1x = add(a1, TREE_ITEM);
    hud_handle other = add(w, TREE);
    hud_handle elsewhere = add(other, TREE_ITEM);
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(a1x));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tree), a) && marked(a) && !marked(a1x));
    set_bool(a, HUD_KEY_OPEN);
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(a1x));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tree), a1) && marked(a1) && !marked(a));
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(b));
    arrange(w);
    CHECK(hud_handle_equal(selected_of(tree), b) && marked(b) && !marked(a1));
    store_set(s, w, HUD_KEY_FOCUS, hud_handle_value(tree));
    store_set(s, w, HUD_KEY_FOCUS_KEYBOARD, hud_bool(true));
    store_set(s, w, HUD_KEY_ACTIVE, hud_bool(true));
    arrange(w);
    paint_begin(p, 1);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw_after(l, p, i);
    }
    size_t n;
    const hud_draw *d = paint_list(p, &n);
    CHECK(n == 1 && d[0].kind == HUD_DRAW_OUTLINE && d[0].rect.x == -3 && d[0].rect.width == 306);
    CHECK(d[0].rect.y > 48 - 4 && d[0].rect.y < 48 - 2 && d[0].rect.height > 29 && d[0].rect.height < 31);
    store_delete(s, b);
    arrange(w);
    CHECK(!store_exists(s, selected_of(tree)) && store_get(s, tree, HUD_KEY_SELECTED) && !marked(a));
    paint_begin(p, 1);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw_after(l, p, i);
    }
    d = paint_list(p, &n);
    CHECK(n == 1 && d[0].kind == HUD_DRAW_OUTLINE && d[0].rect.height > placed[0].rect.height + 5);
    /* Not one of its items: none. */
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(elsewhere));
    arrange(w);
    CHECK(!store_exists(s, selected_of(tree)) && !marked(elsewhere));
    store_set(s, tree, HUD_KEY_SELECTED, hud_handle_value(tree));
    arrange(w);
    CHECK(!store_exists(s, selected_of(tree)));
    end();
}

int main(void)
{
    test_types();

    layout_free(NULL);
    l = layout_new();
    st = style_new();
    engine = text_new();
    images = image_library_new();
    test_default_spacing();
    test_window_padding();
    test_set_spacing();
    test_main_axis_sizes();
    test_cross_axis();
    test_single_area_types();
    test_button();
    test_text();
    test_image();
    test_nested();
    test_edges();
    test_order_and_windows();
    test_deep_tree_and_reuse();
    test_margin();
    test_heading_and_divider();
    test_dock();
    test_dock_natural();
    test_area_elsewhere();
    test_clips();
    test_canvas();
    test_elevation_order();
    test_elevation_many();
    test_dock_elevation();
    test_window_buttons();
    test_system_buttons();
    test_line();
    test_handle_positions();
    test_handle_covered();
    test_handle_drag();
    test_handle_centre();
    test_handle_nested();
    test_drop_before();
    test_open_displace();
    test_open_overlay();
    test_open_drag();
    test_opened();
    test_scroll_size();
    test_scroll_position();
    test_scroll_axes();
    test_scroll_nested();
    test_scroll_bar();
    test_scroll_view();
    test_scroll_tree();
    test_focus();
    test_tabs_place();
    test_tabs_selection();
    test_tabs_strip();
    test_accordion_place();
    test_accordion_opening();

    p = paint_new();
    test_draw();
    test_draw_window();
    test_draw_dock();
    test_line_thickness();
    test_draw_shadow();
    test_draw_highlight();
    test_draw_opacity();
    test_draw_open();
    test_draw_bar();
    test_draw_focus();
    test_draw_tabs();
    test_accordion_current();
    test_tree_place();
    test_tree_selection();
    test_draw_accordion();
    paint_free(p);
    image_library_free(images);
    text_free(engine);
    style_free(st);
    layout_free(l);
    return 0;
}
