#include "layout.h"
#include "paint.h"
#include "store.h"
#include "test.h"
#include "text.h"

#include <string.h>

static void test_types(void)
{
    const hud_type *type;

    type = layout_type(HUD_STR("row"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("row")));
    CHECK(type->id == 0x100);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 2);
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
    CHECK(type->property_count == 2);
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
    CHECK(type->property_count == 3);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("background")) && type->properties[1].key == HUD_KEY_BACKGROUND &&
          type->properties[1].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("radius")) && type->properties[2].key == HUD_KEY_RADIUS &&
          type->properties[2].kind == HUD_PROPERTY_SIZE);
    CHECK(type->padding == 10 && type->gap == 0);

    type = layout_type(HUD_STR("dock"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("dock")));
    CHECK(type->id == 0x103);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 4);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("gap")) && type->properties[1].key == HUD_KEY_GAP &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("background")) && type->properties[2].key == HUD_KEY_BACKGROUND &&
          type->properties[2].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("radius")) && type->properties[3].key == HUD_KEY_RADIUS &&
          type->properties[3].kind == HUD_PROPERTY_SIZE);
    CHECK(type->padding == 0 && type->gap == 0);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"row", "column", "panel", "dock"};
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
    CHECK(!layout_type_by_id(0));
    CHECK(!layout_type_by_id(1));
    CHECK(!layout_type_by_id(0x200));
    CHECK(!layout_type_by_id(0x300));
    CHECK(!layout_type_by_id(0x104));
}

/* Measuring and arranging */

#define NONE HUD_NO_HANDLE

enum { ROW = HUD_LAYOUT_TYPES, COLUMN, PANEL, DOCK };
enum { BUTTON = HUD_WIDGET_TYPES, BOX = HUD_PRIMITIVE_TYPES, TEXT, HEADING, DIVIDER };

static hud_store *s;
static hud_layout *l;
static text_engine *engine;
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

static void arrange(hud_handle window)
{
    placed = layout_arrange(l, s, engine, window, &count);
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
    return text_measure(engine, (hud_str){string, strlen(string)}, size);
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
    arrange(window);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++) {
        paint_node(p, placed, i);
        layout_draw(l, s, p, i);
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
    layout_draw(l, s, p, count);
    layout_draw(l, s, p, 1000);
    store_delete(s, panel);
    paint_node(p, placed, 0);
    layout_draw(l, s, p, 0);
    paint_list(p, &n);
    c = paint_clips(p, &clip_count);
    CHECK(n == 0 && clip_count == 1 && c->radius == 0);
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
        layout_draw(l, s, p, i);
    }
    d = paint_list(p, &n);
    CHECK(n == 3 && d[0].rect.height == 1 && d[1].rect.height == 1); /* 94.5 to 95 would be none */
    end();
}

int main(void)
{
    test_types();

    layout_free(NULL);
    l = layout_new();
    engine = text_new();
    test_default_spacing();
    test_window_padding();
    test_set_spacing();
    test_main_axis_sizes();
    test_cross_axis();
    test_single_area_types();
    test_button();
    test_text();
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

    p = paint_new();
    test_draw();
    test_draw_window();
    test_draw_dock();
    paint_free(p);
    text_free(engine);
    layout_free(l);
    return 0;
}
