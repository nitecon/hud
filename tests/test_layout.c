#include "layout.h"
#include "paint.h"
#include "store.h"
#include "test.h"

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

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"row", "column", "panel"};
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
    CHECK(!layout_type_by_id(0));
    CHECK(!layout_type_by_id(1));
    CHECK(!layout_type_by_id(0x200));
    CHECK(!layout_type_by_id(0x300));
    CHECK(!layout_type_by_id(0x103));
}

/* Measuring and arranging */

#define NONE HUD_NO_HANDLE

enum { ROW = HUD_LAYOUT_TYPES, COLUMN, PANEL };
enum { BUTTON = HUD_WIDGET_TYPES, BOX = HUD_PRIMITIVE_TYPES };

static hud_store *s;
static hud_layout *l;
static const hud_placed *placed;
static size_t count;

static hud_handle window_new(const char *name, double width, double height)
{
    hud_handle window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, (hud_str){name, strlen(name)});
    store_set(s, window, HUD_KEY_WIDTH, hud_number(width));
    store_set(s, window, HUD_KEY_HEIGHT, hud_number(height));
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
    placed = layout_arrange(l, s, window, &count);
}

static bool is_at(size_t i, hud_handle node, float x, float y, float width, float height)
{
    if (i >= count)
        return false;
    const hud_placed *p = &placed[i];
    return hud_handle_equal(p->node, node) && p->rect.x == x && p->rect.y == y &&
           p->rect.width == width && p->rect.height == height;
}

static void begin(void)
{
    s = store_new();
}

static void end(void)
{
    store_free(s);
}

/* A bar and a growing panel are 10 from every window edge and from each other. */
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
    CHECK(is_at(0, column, 0, 0, 480, 320));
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
    CHECK(is_at(0, row, 0, 0, 320, 480));
    CHECK(is_at(1, bar, 10, 10, 30, 460));
    CHECK(is_at(2, panel, 50, 10, 260, 460));
    end();
}

static void test_set_spacing(void)
{
    begin();
    hud_handle w = window_new("w", 480, 320);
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

    /* Primitives have no padding, even when one is set, and gap only matters to rows and columns. */
    set(box, HUD_KEY_PADDING, 50);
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
    hud_handle w = window_new("w", 500, 100);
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
    hud_handle w2 = window_new("w2", 300, 100);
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
    hud_handle w = window_new("w", 200, 200);
    hud_handle column = add(w, COLUMN);
    set(column, HUD_KEY_PADDING, 0);
    hud_handle fixed = add_sized(column, BOX, 50, 20);
    hud_handle filled = add_sized(column, BOX, -1, 20);
    arrange(w);
    CHECK(is_at(1, fixed, 0, 0, 50, 20));
    CHECK(is_at(2, filled, 0, 30, 200, 20));

    hud_handle w2 = window_new("w2", 200, 200);
    hud_handle row = add(w2, ROW);
    set(row, HUD_KEY_PADDING, 0);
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
    hud_handle w = window_new("w", 200, 100);
    hud_handle panel = add(w, PANEL);
    arrange(w);
    CHECK(count == 1);
    CHECK(is_at(0, panel, 0, 0, 200, 100));

    hud_handle button = add(panel, BUTTON);
    arrange(w);
    CHECK(count == 2);
    CHECK(is_at(1, button, 10, 10, 180, 80));

    /* Several children overlap, each filling the area or keeping its set size. */
    hud_handle a = add(button, BOX);
    hud_handle b = add_sized(button, BOX, 30, 40);
    hud_handle c = add_sized(button, BOX, -1, 40);
    arrange(w);
    CHECK(count == 5);
    CHECK(is_at(2, a, 20, 20, 160, 60));
    CHECK(is_at(3, b, 20, 20, 30, 40));
    CHECK(is_at(4, c, 20, 20, 160, 40));

    /* A button's natural size comes from its content, in a row. */
    hud_handle w2 = window_new("w2", 300, 100);
    hud_handle row = add(w2, ROW);
    button = add(row, BUTTON);
    hud_handle label = add_sized(button, BOX, 50, 15);
    add_sized(button, BOX, 30, 25);
    arrange(w2);
    CHECK(is_at(1, button, 10, 10, 70, 80));
    CHECK(is_at(2, label, 20, 20, 50, 15));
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
    CHECK(is_at(0, column, 0, 0, 400, 300));
    CHECK(is_at(1, menu, 10, 10, 380, 40));
    CHECK(is_at(2, file, 20, 20, 80, 20));
    CHECK(is_at(3, edit, 110, 20, 80, 20));
    CHECK(is_at(4, body, 10, 60, 380, 230));
    CHECK(is_at(5, left, 20, 70, 175, 210));
    CHECK(is_at(6, right, 205, 70, 175, 210));
    end();
}

static void test_edges(void)
{
    begin();
    /* Padding larger than the node: the inner space is empty, not negative. */
    hud_handle w = window_new("w", 30, 20);
    hud_handle panel = add(w, PANEL);
    set(panel, HUD_KEY_PADDING, 20);
    hud_handle box = add(panel, BOX);
    arrange(w);
    CHECK(is_at(1, box, 20, 20, 0, 0));

    hud_handle w2 = window_new("w2", 30, 20);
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
    CHECK(is_at(0, root, 0, 0, 50, 60));
    arrange(w);
    CHECK(count == 7 && is_at(0, a, 0, 0, 100, 100));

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
    CHECK(is_at(0, store_first_child(s, w), 0, 0, 480, 320));
    CHECK(is_at(1, store_first_child(s, placed[0].node), 10, 10, 460, 300));
    CHECK(is_at(DEPTH - 1, node, 10.0f * (DEPTH - 1), 10.0f * (DEPTH - 1), 0, 0));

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
    CHECK(is_at(0, panel, 0, 0, 40, 30));
    CHECK(is_at(1, box, 10, 10, 20, 10));
    end();
}

/* Drawing */

static hud_paint *p;

static bool is_drawn(const hud_draw *d, float x, float y, float width, float height, float radius, uint32_t color)
{
    return d->rect.x == x && d->rect.y == y && d->rect.width == width && d->rect.height == height &&
           d->radius == radius && d->color == color;
}

/* Draws one node at scale 2 and returns the list. */
static const hud_draw *draw(hud_handle node, size_t *n)
{
    paint_begin(p, 2);
    layout_draw(s, p, (hud_placed){node, {1, 2, 30, 40}});
    return paint_list(p, n);
}

static void test_draw(void)
{
    size_t n;
    const hud_draw *d;
    begin();
    hud_handle w = window_new("w", 100, 100);
    hud_handle panel = add(w, PANEL);
    hud_handle row = add(panel, ROW);
    hud_handle column = add(panel, COLUMN);
    hud_handle button = add(panel, BUTTON);
    hud_handle box = add(panel, BOX);

    /* A panel draws its background, and nothing without one. */
    set(panel, HUD_KEY_RADIUS, 3);
    draw(panel, &n);
    CHECK(n == 0);
    store_set(s, panel, HUD_KEY_RADIUS, hud_none());
    set(panel, HUD_KEY_BACKGROUND, 0x445566FF);
    d = draw(panel, &n);
    CHECK(n == 1 && is_drawn(d, 2, 4, 60, 80, 0, 0x445566FF));
    set(panel, HUD_KEY_RADIUS, 3);
    d = draw(panel, &n);
    CHECK(n == 1 && is_drawn(d, 2, 4, 60, 80, 6, 0x445566FF));

    /* Rows and columns draw nothing, even with a background value. */
    hud_handle others[] = {row, column, button, box, w, NONE, {12345, 1}};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++) {
        if (store_exists(s, others[i]))
            set(others[i], HUD_KEY_BACKGROUND, 0x445566FF);
        draw(others[i], &n);
        CHECK(n == 0);
    }
    store_delete(s, panel);
    draw(panel, &n);
    CHECK(n == 0);
    end();
}

/* A window arranged and its nodes drawn in order, at scale 2. */
static void test_draw_window(void)
{
    size_t n;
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

    arrange(w);
    CHECK(count == 4);
    paint_begin(p, 2);
    for (size_t i = 0; i < count; i++)
        layout_draw(s, p, placed[i]);
    const hud_draw *d = paint_list(p, &n);
    CHECK(n == 3);
    CHECK(is_drawn(&d[0], 20, 20, 920, 60, 0, 0x202020FF));
    CHECK(is_drawn(&d[1], 20, 100, 920, 520, 16, 0x303030FF));
    CHECK(is_drawn(&d[2], 40, 120, 880, 31, 0, 0x404040FF)); /* 30.5 rounds up */
    end();
}

int main(void)
{
    test_types();

    layout_free(NULL);
    l = layout_new();
    test_default_spacing();
    test_set_spacing();
    test_main_axis_sizes();
    test_cross_axis();
    test_single_area_types();
    test_nested();
    test_edges();
    test_order_and_windows();
    test_deep_tree_and_reuse();

    p = paint_new();
    test_draw();
    test_draw_window();
    paint_free(p);
    layout_free(l);
    return 0;
}
