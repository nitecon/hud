#include "primitives.h"
#include "paint.h"
#include "store.h"
#include "test.h"
#include "text.h"

#include <string.h>

static void test_types(void)
{
    const hud_type *type;

    type = primitives_type(HUD_STR("box"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("box")));
    CHECK(type->id == 0x300);
    CHECK(type->has_children == false);
    CHECK(type->property_count == 2);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("background")) && type->properties[0].key == HUD_KEY_BACKGROUND &&
          type->properties[0].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("radius")) && type->properties[1].key == HUD_KEY_RADIUS &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);

    type = primitives_type(HUD_STR("text"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("text")));
    CHECK(type->id == 0x301);
    CHECK(type->has_children == false);
    CHECK(type->property_count == 3);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("text")) && type->properties[0].key == HUD_KEY_TEXT &&
          type->properties[0].kind == HUD_PROPERTY_STRING);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("size")) && type->properties[1].key == HUD_KEY_SIZE &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("color")) && type->properties[2].key == HUD_KEY_COLOR &&
          type->properties[2].kind == HUD_PROPERTY_COLOR);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"box", "text"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        hud_str name = {names[i], strlen(names[i])};
        type = primitives_type(name);
        CHECK(type && type->id >= 0x300 && type->id < 0x400);
        for (size_t j = 0; j < i; j++) {
            hud_str other = {names[j], strlen(names[j])};
            CHECK(primitives_type(other)->id != type->id);
        }
    }

    CHECK(!primitives_type(HUD_STR("nothing")));
    CHECK(!primitives_type(HUD_STR("")));
    CHECK(!primitives_type(HUD_STR("boxs")));
    CHECK(!primitives_type(HUD_STR("row")));
    CHECK(!primitives_type(HUD_STR("column")));
    CHECK(!primitives_type(HUD_STR("panel")));
    CHECK(!primitives_type(HUD_STR("button")));

    /* Lookup by ID finds the same type, and nothing outside the module. */
    CHECK(primitives_type_by_id(primitives_type(HUD_STR("box"))->id) == primitives_type(HUD_STR("box")));
    CHECK(!primitives_type_by_id(0));
    CHECK(!primitives_type_by_id(1));
    CHECK(!primitives_type_by_id(0x100));
    CHECK(!primitives_type_by_id(0x200));
    CHECK(primitives_type_by_id(0x301) == primitives_type(HUD_STR("text")));
    CHECK(!primitives_type_by_id(0x302));
}

static hud_store *s;
static hud_paint *p;
static text_engine *engine;

/* Draws one node at scale 2, with primitives_draw if own is true and
   primitives_draw_box otherwise, and returns the list. */
static const hud_draw *draw(bool own, hud_handle node, size_t *count)
{
    paint_begin(p, 2);
    if (own)
        CHECK(primitives_draw(s, p, engine, (hud_placed){node, {1, 2, 30, 40}}));
    else
        primitives_draw_box(s, p, (hud_placed){node, {1, 2, 30, 40}});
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
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));
    hud_handle button = store_create(s, window, HUD_NO_HANDLE, HUD_WIDGET_TYPES + 0, HUD_STR(""));

    /* Without a background, nothing is drawn, even with a radius. */
    draw(true, box, &count);
    CHECK(count == 0);
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));
    draw(true, box, &count);
    CHECK(count == 0);

    /* With a background, at the node's place in pixels. An unset radius is 0. */
    store_set(s, box, HUD_KEY_RADIUS, hud_none());
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    d = draw(true, box, &count);
    CHECK(is_drawn(d, count, 0, 0x112233FF));
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));
    d = draw(true, box, &count);
    CHECK(is_drawn(d, count, 10, 0x112233FF));
    d = draw(false, box, &count);
    CHECK(is_drawn(d, count, 10, 0x112233FF));

    /* A transparent background draws nothing. */
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x11223300));
    draw(true, box, &count);
    CHECK(count == 0);

    /* The shared background draws for any node, but primitives_draw only for its own types. */
    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    store_set(s, button, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    d = draw(false, panel, &count);
    CHECK(is_drawn(d, count, 0, 0xAABBCCDD));
    draw(true, panel, &count);
    CHECK(count == 0);
    draw(true, button, &count);
    CHECK(count == 0);
    store_set(s, window, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    draw(true, window, &count);
    CHECK(count == 0);

    /* Invalid handles draw nothing. */
    draw(true, HUD_NO_HANDLE, &count);
    CHECK(count == 0);
    draw(false, HUD_NO_HANDLE, &count);
    CHECK(count == 0);
    draw(true, (hud_handle){12345, 1}, &count);
    CHECK(count == 0);
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    store_delete(s, box);
    draw(true, box, &count);
    CHECK(count == 0);
    draw(false, box, &count);
    CHECK(count == 0);
}

static bool measures(hud_handle node, float width, float height)
{
    float w = -1, h = -1;
    primitives_measure(s, engine, node, &w, &h);
    return w == width && h == height;
}

/* Text nodes measure their text, with a size of 14 if none is set. */
static void test_measure(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("m"));
    hud_handle text = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 1, HUD_STR(""));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));

    /* Empty text is as wide as nothing and as tall as a line. */
    text_metrics m = text_measure(engine, HUD_STR(""), 14);
    CHECK(m.width == 0 && m.line_height > 14 && measures(text, 0, m.line_height));

    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Save")));
    m = text_measure(engine, HUD_STR("Save"), 14);
    CHECK(m.width > 0 && measures(text, m.width, m.line_height));
    store_set(s, text, HUD_KEY_SIZE, hud_number(30));
    m = text_measure(engine, HUD_STR("Save"), 30);
    CHECK(measures(text, m.width, m.line_height));

    /* Size 0 has nothing to measure. */
    store_set(s, text, HUD_KEY_SIZE, hud_number(0));
    CHECK(measures(text, 0, 0));

    /* Other nodes, and invalid handles, have no content of their own. */
    store_set(s, box, HUD_KEY_TEXT, hud_string(HUD_STR("Save")));
    CHECK(measures(box, 0, 0));
    CHECK(measures(window, 0, 0));
    CHECK(measures(HUD_NO_HANDLE, 0, 0));
    store_delete(s, text);
    CHECK(measures(text, 0, 0));
}

/* Checks that the list is the glyphs of the text drawn as paint_text draws it. */
static bool is_text(const hud_draw *d, size_t count, hud_rect rect, const char *string, float size, uint32_t color)
{
    hud_paint *expected = paint_new();
    size_t want;
    paint_begin(expected, 2);
    CHECK(paint_text(expected, engine, rect, (hud_str){string, strlen(string)}, size, color));
    const hud_draw *e = paint_list(expected, &want);
    bool same = count == want && count > 0 && memcmp(d, e, count * sizeof *d) == 0;
    paint_free(expected);
    return same;
}

static void test_draw_text(void)
{
    size_t count;
    const hud_draw *d;
    hud_rect rect = {1, 2, 30, 40};
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("t"));
    hud_handle text = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 1, HUD_STR(""));

    /* Empty text draws nothing. */
    draw(true, text, &count);
    CHECK(count == 0);

    /* The defaults, then each property. */
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", 14, 0x111827FF));
    CHECK(d[0].kind == HUD_DRAW_GLYPH);
    store_set(s, text, HUD_KEY_SIZE, hud_number(20));
    store_set(s, text, HUD_KEY_COLOR, hud_number(0x2563EB80));
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", 20, 0x2563EB80));

    /* Size 0 and a transparent color draw nothing. */
    store_set(s, text, HUD_KEY_COLOR, hud_number(0x2563EB00));
    draw(true, text, &count);
    CHECK(count == 0);
    store_set(s, text, HUD_KEY_COLOR, hud_none());
    store_set(s, text, HUD_KEY_SIZE, hud_number(0));
    draw(true, text, &count);
    CHECK(count == 0);

    /* Text has no background, and a box draws no text. */
    store_set(s, text, HUD_KEY_SIZE, hud_none());
    store_set(s, text, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", 14, 0x111827FF));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));
    store_set(s, box, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    draw(true, box, &count);
    CHECK(count == 0);

    /* A full atlas is reported. Large distinct glyphs fill it. */
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")));
    store_set(s, text, HUD_KEY_SIZE, hud_number(100));
    paint_begin(p, 2);
    CHECK(!primitives_draw(s, p, engine, (hud_placed){text, rect}));
    text_clear_atlas(engine);
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    store_set(s, text, HUD_KEY_SIZE, hud_none());
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", 14, 0x111827FF));
}

int main(void)
{
    test_types();

    s = store_new();
    p = paint_new();
    engine = text_new();
    test_draw();
    test_measure();
    test_draw_text();
    text_free(engine);
    paint_free(p);
    store_free(s);
    return 0;
}
