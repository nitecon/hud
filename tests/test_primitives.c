#include "primitives.h"
#include "image.h"
#include "paint.h"
#include "store.h"
#include "style.h"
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
    CHECK(type->property_count == 6);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[4].name, HUD_STR("drag_window")) &&
          type->properties[4].key == HUD_KEY_DRAG_WINDOW && type->properties[4].kind == HUD_PROPERTY_BOOL);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("background")) && type->properties[0].key == HUD_KEY_BACKGROUND &&
          type->properties[0].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("radius")) && type->properties[1].key == HUD_KEY_RADIUS &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("elevation")) && type->properties[2].key == HUD_KEY_ELEVATION &&
          type->properties[2].kind == HUD_PROPERTY_ELEVATION);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("shadow")) && type->properties[3].key == HUD_KEY_SHADOW &&
          type->properties[3].kind == HUD_PROPERTY_SHADOW);
    CHECK(hud_str_equal(type->properties[5].name, HUD_STR("border")) && type->properties[5].key == HUD_KEY_BORDER &&
          type->properties[5].kind == HUD_PROPERTY_BORDER);
    CHECK(hud_find_property(primitives_type(HUD_STR("heading")), HUD_STR("border")));

    type = primitives_type(HUD_STR("text"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("text")));
    CHECK(type->id == 0x301);
    CHECK(type->has_children == false);
    CHECK(type->property_count == 4);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("text")) && type->properties[0].key == HUD_KEY_TEXT &&
          type->properties[0].kind == HUD_PROPERTY_STRING);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("size")) && type->properties[1].key == HUD_KEY_SIZE &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("color")) && type->properties[2].key == HUD_KEY_COLOR &&
          type->properties[2].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("font")) && type->properties[3].key == HUD_KEY_FONT &&
          type->properties[3].kind == HUD_PROPERTY_FONT);
    CHECK(type->padding == 0 && type->gap == 0);

    type = primitives_type(HUD_STR("heading"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("heading")));
    CHECK(type->id == 0x302);
    CHECK(type->has_children == false);
    CHECK(type->property_count == 8);
    CHECK(hud_str_equal(type->properties[6].name, HUD_STR("border")) && type->properties[6].key == HUD_KEY_BORDER);
    CHECK(hud_str_equal(type->properties[7].name, HUD_STR("font")) && type->properties[7].key == HUD_KEY_FONT &&
          type->properties[7].kind == HUD_PROPERTY_FONT);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[5].name, HUD_STR("drag_window")) &&
          type->properties[5].key == HUD_KEY_DRAG_WINDOW && type->properties[5].kind == HUD_PROPERTY_BOOL);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("text")) && type->properties[0].key == HUD_KEY_TEXT &&
          type->properties[0].kind == HUD_PROPERTY_STRING);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("size")) && type->properties[1].key == HUD_KEY_SIZE &&
          type->properties[1].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("color")) && type->properties[2].key == HUD_KEY_COLOR &&
          type->properties[2].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("padding")) && type->properties[3].key == HUD_KEY_PADDING &&
          type->properties[3].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[4].name, HUD_STR("background")) && type->properties[4].key == HUD_KEY_BACKGROUND &&
          type->properties[4].kind == HUD_PROPERTY_COLOR);
    CHECK(type->padding == 10 && type->gap == 0);

    type = primitives_type(HUD_STR("divider"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("divider")));
    CHECK(type->id == 0x303);
    CHECK(type->has_children == false);
    CHECK(type->property_count == 1);
    CHECK(type->event_count == 0);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("color")) && type->properties[0].key == HUD_KEY_COLOR &&
          type->properties[0].kind == HUD_PROPERTY_COLOR);
    CHECK(type->padding == 0 && type->gap == 0);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"box", "text", "heading", "divider", "image"};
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
    CHECK(primitives_type_by_id(0x302) == primitives_type(HUD_STR("heading")));
    CHECK(primitives_type_by_id(0x303) == primitives_type(HUD_STR("divider")));
    CHECK(primitives_type_by_id(0x304) == primitives_type(HUD_STR("image")));
    CHECK(!primitives_type_by_id(0x305));
}

static hud_store *s;
static hud_style *st;
static hud_paint *p;
static text_engine *engine;
static image_library *images;

/* A surface of another module, as a panel or button is. */
static const hud_property surface_properties[] = {
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("elevation"), HUD_KEY_ELEVATION, HUD_PROPERTY_ELEVATION},
    {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
};
static const hud_type surface = {.id = HUD_LAYOUT_TYPES + 2, .name = HUD_STR("panel"), .has_children = true,
                                 .properties = surface_properties, .property_count = 5};

/* Places the node as layout would, with the radius and color it has. */
static hud_placed place(hud_handle node, hud_rect rect)
{
    const hud_value *radius = store_get(s, node, HUD_KEY_RADIUS), *color = store_get(s, node, HUD_KEY_COLOR);
    return (hud_placed){node, rect, HUD_NO_CLIP, radius ? (float)radius->as.number : 0,
                        color ? (uint32_t)color->as.number : PRIMITIVES_TEXT_COLOR, {0, 0}, false, {0, 0}};
}

/* Draws one node at scale 2, with primitives_draw if own is true and
   primitives_draw_box otherwise, and returns the list. */
static const hud_draw *draw(bool own, hud_handle node, size_t *count)
{
    hud_placed placed = place(node, (hud_rect){1, 2, 30, 40});
    paint_begin(p, 2);
    if (own)
        CHECK(primitives_draw(s, st, p, engine, images, placed));
    else
        primitives_draw_box(s, st, &surface, p, placed);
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
    primitives_measure(s, st, engine, images, node, 1, &w, &h);
    return w == width && h == height;
}

/* Text nodes measure their text, with a size of 14 if none is set. */
static void test_measure(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("m"));
    hud_handle text = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 1, HUD_STR(""));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));

    /* Empty text is as wide as nothing and as tall as a line. */
    text_metrics m = text_measure(engine, HUD_STR(""), TEXT_SANS, 14);
    CHECK(m.width == 0 && m.line_height > 14 && measures(text, 0, m.line_height));

    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Save")));
    m = text_measure(engine, HUD_STR("Save"), TEXT_SANS, 14);
    CHECK(m.width > 0 && measures(text, m.width, m.line_height));
    store_set(s, text, HUD_KEY_SIZE, hud_number(30));
    m = text_measure(engine, HUD_STR("Save"), TEXT_SANS, 30);
    CHECK(measures(text, m.width, m.line_height));

    /* In the font set, and the default for a value that is no font. */
    store_set(s, text, HUD_KEY_FONT, hud_number(TEXT_MONO));
    m = text_measure(engine, HUD_STR("Save"), TEXT_MONO, 30);
    CHECK(m.width != text_measure(engine, HUD_STR("Save"), TEXT_SANS, 30).width);
    CHECK(measures(text, m.width, m.line_height));
    store_set(s, text, HUD_KEY_FONT, hud_number(7));
    m = text_measure(engine, HUD_STR("Save"), TEXT_SANS, 30);
    CHECK(measures(text, m.width, m.line_height));
    store_set(s, text, HUD_KEY_FONT, hud_none());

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

    /* A heading measures its text, at 20 unless set, without its padding,
       which layout adds. */
    hud_handle heading = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 2, HUD_STR(""));
    store_set(s, heading, HUD_KEY_TEXT, hud_string(HUD_STR("Save")));
    m = text_measure(engine, HUD_STR("Save"), TEXT_SANS, 20);
    CHECK(measures(heading, m.width, m.line_height));
    store_set(s, heading, HUD_KEY_SIZE, hud_number(12));
    m = text_measure(engine, HUD_STR("Save"), TEXT_SANS, 12);
    CHECK(measures(heading, m.width, m.line_height));
    store_set(s, heading, HUD_KEY_FONT, hud_number(TEXT_MONO));
    m = text_measure(engine, HUD_STR("Save"), TEXT_MONO, 12);
    CHECK(measures(heading, m.width, m.line_height));

    /* A divider is a line thick each way, which rows and columns stretch. */
    hud_handle divider = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 3, HUD_STR(""));
    CHECK(measures(divider, 1, 1));
    float w = -1, h = -1;
    primitives_measure(s, st, engine, images, divider, 4.0f / 3, &w, &h);
    CHECK(w == 4.0f / 3 && h == 4.0f / 3);
}

/* Checks that the list is the glyphs of the text drawn as paint_text draws it. */
static bool is_text(const hud_draw *d, size_t count, hud_rect rect, const char *string, text_font font, float size,
                    uint32_t color)
{
    hud_paint *expected = paint_new();
    size_t want;
    paint_begin(expected, 2);
    CHECK(paint_text(expected, engine, rect, (hud_str){string, strlen(string)}, font, size, color));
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
    CHECK(is_text(d, count, rect, "Hi", TEXT_SANS, 14, 0x111827FF));
    CHECK(d[0].kind == HUD_DRAW_GLYPH);
    store_set(s, text, HUD_KEY_SIZE, hud_number(20));
    store_set(s, text, HUD_KEY_COLOR, hud_number(0x2563EB80));
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", TEXT_SANS, 20, 0x2563EB80));
    store_set(s, text, HUD_KEY_FONT, hud_number(TEXT_MONO));
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", TEXT_MONO, 20, 0x2563EB80));
    CHECK(!is_text(d, count, rect, "Hi", TEXT_SANS, 20, 0x2563EB80));
    store_set(s, text, HUD_KEY_FONT, hud_none());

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
    CHECK(is_text(d, count, rect, "Hi", TEXT_SANS, 14, 0x111827FF));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));
    store_set(s, box, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    draw(true, box, &count);
    CHECK(count == 0);

    /* A full atlas is reported. Large distinct glyphs fill it. */
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")));
    store_set(s, text, HUD_KEY_SIZE, hud_number(100));
    paint_begin(p, 2);
    CHECK(!primitives_draw(s, st, p, engine, images, place(text, rect)));
    text_clear_atlas(engine);
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    store_set(s, text, HUD_KEY_SIZE, hud_none());
    d = draw(true, text, &count);
    CHECK(is_text(d, count, rect, "Hi", TEXT_SANS, 14, 0x111827FF));
}

static void test_draw_heading(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    hud_rect rect = {1, 2, 30, 40};
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("h"));
    hud_handle heading = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 2, HUD_STR(""));

    /* Empty, it draws nothing. Its text is drawn as a text node's, at size
       20, within its padding. */
    draw(true, heading, &count);
    CHECK(count == 0);
    store_set(s, heading, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    d = draw(true, heading, &count);
    CHECK(is_text(d, count, (hud_rect){11, 12, 10, 20}, "Hi", TEXT_SANS, 20, 0x111827FF));
    store_set(s, heading, HUD_KEY_PADDING, hud_number(0));
    store_set(s, heading, HUD_KEY_SIZE, hud_number(14));
    store_set(s, heading, HUD_KEY_COLOR, hud_number(0xFFFFFFFF));
    d = draw(true, heading, &count);
    CHECK(is_text(d, count, rect, "Hi", TEXT_SANS, 14, 0xFFFFFFFF));

    /* With a background, first, square. */
    store_set(s, heading, HUD_KEY_BACKGROUND, hud_number(0x1E3A8AFF));
    d = draw(true, heading, &count);
    CHECK(count > 1 && d[0].kind == HUD_DRAW_BOX && is_drawn(d, 1, 0, 0x1E3A8AFF));
    CHECK(is_text(d + 1, count - 1, rect, "Hi", TEXT_SANS, 14, 0xFFFFFFFF));
    paint_clips(p, &clip_count);
    CHECK(clip_count == 0);
}

static void test_draw_divider(void)
{
    size_t count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("d"));
    hud_handle divider = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 3, HUD_STR(""));

    /* It fills its place, in a translucent default color or its own. */
    d = draw(true, divider, &count);
    uint32_t line = d->color;
    CHECK(count == 1 && is_drawn(d, count, 0, line) && (line & 0xFF) > 0 && (line & 0xFF) < 0xFF);
    store_set(s, divider, HUD_KEY_COLOR, hud_number(0x12345678));
    d = draw(true, divider, &count);
    CHECK(is_drawn(d, count, 0, 0x12345678));

    /* At least a pixel thick. */
    paint_begin(p, 1);
    CHECK(primitives_draw(s, st, p, engine, images, (hud_placed){divider, {0, 0.2f, 30, 0.2f}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}));
    d = paint_list(p, &count);
    CHECK(count == 1 && d->rect.height == 1 && d->rect.width == 30);

    /* The dock's lines are the default color. */
    paint_begin(p, 2);
    primitives_draw_line(st, p, (hud_rect){1, 2, 30, 40});
    d = paint_list(p, &count);
    CHECK(is_drawn(d, count, 0, line));
}

/* A cutting box adds a clip of its outline and draws its background square
   within it. */
static void test_draw_cutting_box(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    const hud_clip *c;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("c"));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));

    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, (hud_rect){1, 2, 30, 40}), 0);
    paint_list(p, &count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 0 && clip_count == 1 && c->rect.x == 2 && c->rect.width == 60 && c->radius == 0 && c->parent == 0);

    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0x445566FF));
    store_set(s, panel, HUD_KEY_RADIUS, hud_number(5));
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, (hud_rect){1, 2, 30, 40}), 0);
    d = paint_list(p, &count);
    c = paint_clips(p, &clip_count);
    CHECK(is_drawn(d, count, 0, 0x445566FF) && d->clip == 1);
    CHECK(clip_count == 1 && c->rect.y == 4 && c->rect.height == 80 && c->radius == 10);
}

/* A handle's highlight is a band 3 units thick, centred on its line. */
static void test_draw_highlight(void)
{
    size_t count;
    const hud_draw *d;
    hud_placed placed = {HUD_NO_HANDLE, {0, 0, 100, 100}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};

    paint_begin(p, 2);
    primitives_draw_highlight(p, &placed, 0, (hud_rect){10, 0, 0, 20});
    primitives_draw_highlight(p, &placed, 0, (hud_rect){0, 10, 20, 0});
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].color == 0x2563EBCC && d[1].color == 0x2563EBCC);
    CHECK(d[0].rect.x == 17 && d[0].rect.y == 0 && d[0].rect.width == 6 && d[0].rect.height == 40);
    CHECK(d[1].rect.x == 0 && d[1].rect.y == 17 && d[1].rect.width == 40 && d[1].rect.height == 6);
}

/* A drop's line is 2 units thick in the accent color, its target an outline
   2 units wide with the node's radius, and its label a raised white box
   holding the text, below and right of the pointer. */
static void test_draw_drop(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("drop"));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));
    hud_placed placed = {panel, {1, 2, 30, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};

    paint_begin(p, 2);
    primitives_draw_drop_line(p, &placed, 0, (hud_rect){10, 0, 0, 20});
    primitives_draw_drop_line(p, &placed, 0, (hud_rect){0, 10, 20, 0});
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].color == 0x2563EBCC && d[1].color == 0x2563EBCC);
    CHECK(d[0].rect.x == 18 && d[0].rect.y == 0 && d[0].rect.width == 4 && d[0].rect.height == 40);
    CHECK(d[1].rect.x == 0 && d[1].rect.y == 18 && d[1].rect.width == 40 && d[1].rect.height == 4);

    paint_begin(p, 2);
    primitives_draw_drop_target(p, &placed, 0);
    placed.radius = 5;
    primitives_draw_drop_target(p, &placed, 0);
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_OUTLINE && d[0].color == 0x2563EBCC && d[0].sigma == 4);
    CHECK(d[0].radius == 0 && d[0].rect.x == 2 && d[0].rect.y == 4 && d[0].rect.width == 60 && d[0].rect.height == 80);
    CHECK(d[1].radius == 10);

    paint_begin(p, 2);
    CHECK(primitives_draw_drag_label(p, engine, 100, 50, HUD_STR("Move me")));
    d = paint_list(p, &count);
    text_metrics m = text_measure(engine, HUD_STR("Move me"), TEXT_SANS, 14);
    CHECK(count > 2 && d[0].kind == HUD_DRAW_SHADOW && d[1].kind == HUD_DRAW_BOX && d[1].color == 0xFFFFFFFF);
    CHECK(d[1].rect.x == 224 && d[1].rect.y == 140 && d[1].radius == 12);
    CHECK(d[1].rect.width >= 2 * (m.width + 20) - 1 && d[1].rect.width <= 2 * (m.width + 20) + 1);
    for (size_t i = 2; i < count; i++)
        CHECK(d[i].kind == HUD_DRAW_GLYPH && d[i].rect.x >= 244 && d[i].rect.y >= 140);

    /* A fade of the node being painted, and none at 1. */
    paint_begin(p, 1);
    paint_node(p, &placed, 0);
    primitives_draw_fade(p, 1, 1);
    paint_clips(p, &clip_count);
    CHECK(clip_count == 0);
    primitives_draw_fade(p, 0.4f, 1);
    primitives_draw_rect(p, (hud_rect){0, 0, 4, 4}, 0x000000FF);
    d = paint_list(p, &count);
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(clip_count == 1 && c->opacity == 0.4f && count == 1 && d->clip == 1);
}

/* Draws the node with primitives_draw_box at scale 2 and returns the list. */
static const hud_draw *draw_box(hud_handle node, size_t *count)
{
    return draw(false, node, count);
}

static void test_draw_shadow(void)
{
    size_t count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("s"));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));

    /* Flush: no shadow. */
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(0));
    d = draw_box(box, &count);
    CHECK(is_drawn(d, count, 10, 0x112233FF));

    /* Raised: the shadow first, on the outline, falling straight down. */
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(8));
    d = draw_box(box, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_SHADOW && is_drawn(d, 1, 10, d[0].color));
    CHECK(d[0].shadow_x == 0 && d[0].shadow_y > 0 && d[0].sigma > 0 && (d[0].color >> 8) == 0);
    CHECK(d[1].kind == HUD_DRAW_BOX && is_drawn(d + 1, 1, 10, 0x112233FF));

    /* Higher is further, softer and stronger, from barely there at 1 to a
       strong lift at 24. */
    hud_draw previous = {{0, 0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    for (int e = 1; e <= 24; e++) {
        store_set(s, box, HUD_KEY_ELEVATION, hud_number(e));
        d = draw_box(box, &count);
        CHECK(count == 2 && d[0].shadow_y > previous.shadow_y && d[0].sigma >= previous.sigma);
        CHECK((d[0].color & 0xFF) >= (previous.color & 0xFF) && (d[0].color & 0xFF) < 0x80);
        previous = d[0];
    }

    /* Sunken: an inner shadow over the background. A fraction is fine. */
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(-4.5));
    d = draw_box(box, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_BOX && d[1].kind == HUD_DRAW_INNER_SHADOW);
    CHECK(is_drawn(d + 1, 1, 10, d[1].color) && d[1].shadow_x == 0 && d[1].shadow_y > 0);

    /* Without a background, only the shadow. */
    store_set(s, box, HUD_KEY_BACKGROUND, hud_none());
    d = draw_box(box, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_INNER_SHADOW);

    /* The node's shadow replaces the standard one, in logical units with
       blur twice the standard deviation, on the side the elevation says. */
    store_set(s, box, HUD_KEY_SHADOW, hud_number(0xFF000080));
    store_set(s, box, HUD_KEY_SHADOW_X, hud_number(-3));
    store_set(s, box, HUD_KEY_SHADOW_Y, hud_number(1.5));
    store_set(s, box, HUD_KEY_SHADOW_BLUR, hud_number(6));
    d = draw_box(box, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_INNER_SHADOW && d[0].color == 0xFF000080);
    CHECK(d[0].shadow_x == -6 && d[0].shadow_y == 3 && d[0].sigma == 6);
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(2));
    d = draw_box(box, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_SHADOW && d[0].color == 0xFF000080 && d[0].sigma == 6);
    /* Also for a flush surface. */
    store_set(s, box, HUD_KEY_ELEVATION, hud_none());
    d = draw_box(box, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_SHADOW && d[0].color == 0xFF000080);
    /* No color is no shadow, and its other values may be missing. */
    store_set(s, box, HUD_KEY_SHADOW, hud_number(0));
    store_set(s, box, HUD_KEY_SHADOW_X, hud_none());
    store_set(s, box, HUD_KEY_SHADOW_Y, hud_none());
    store_set(s, box, HUD_KEY_SHADOW_BLUR, hud_none());
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(24));
    draw_box(box, &count);
    CHECK(count == 0);

    /* primitives_draw draws a box's shadow too. */
    store_set(s, box, HUD_KEY_SHADOW, hud_none());
    d = draw(true, box, &count);
    CHECK(count == 1 && d[0].kind == HUD_DRAW_SHADOW);
}

/* A cutting box casts its shadow outside before it cuts, and inside after
   its background, within its clip. */
static void test_draw_cutting_shadow(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("cs"));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));
    hud_placed placed = {panel, {1, 2, 30, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0x445566FF));
    store_set(s, panel, HUD_KEY_RADIUS, hud_number(5));
    store_set(s, panel, HUD_KEY_ELEVATION, hud_number(3));
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, placed.rect), 3);
    d = paint_list(p, &count);
    paint_clips(p, &clip_count);
    CHECK(count == 2 && clip_count == 1);
    CHECK(d[0].kind == HUD_DRAW_SHADOW && d[0].clip == 0 && d[0].radius == 10);
    CHECK(d[1].kind == HUD_DRAW_BOX && d[1].clip == 1);

    store_set(s, panel, HUD_KEY_ELEVATION, hud_number(-3));
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, placed.rect), -3);
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_BOX && d[1].kind == HUD_DRAW_INNER_SHADOW && d[1].clip == 1);
    CHECK(d[1].radius == 10);

    /* The elevation given wins over its own: raised as an overlay is. */
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, placed.rect), 8);
    d = paint_list(p, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_SHADOW && d[0].shadow_y == 8 && d[1].kind == HUD_DRAW_BOX);
}

/* A cut alone draws no background, and a shadow only above 0 and without
   one of the node's own. */
static void test_draw_cut(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    const hud_clip *c;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("cut"));
    hud_handle node = store_create(s, window, HUD_NO_HANDLE, primitives_type(HUD_STR("box"))->id, HUD_STR(""));
    hud_placed placed = {node, {1, 2, 30, 40}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
    store_set(s, node, HUD_KEY_BACKGROUND, hud_number(0x445566FF));
    store_set(s, node, HUD_KEY_RADIUS, hud_number(5));
    paint_begin(p, 2);
    primitives_draw_cut(s, st, &surface, p, place(node, placed.rect), 0);
    paint_list(p, &count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 0 && clip_count == 1 && c->rect.x == 2 && c->rect.height == 80 && c->radius == 10);

    paint_begin(p, 2);
    primitives_draw_cut(s, st, &surface, p, place(node, placed.rect), 8);
    d = paint_list(p, &count);
    CHECK(count == 1 && d->kind == HUD_DRAW_SHADOW && d->clip == 0 && d->shadow_y == 8 && d->radius == 10);
    primitives_draw(s, st, p, engine, images, place(node, placed.rect));
    d = paint_list(p, &count);
    CHECK(count == 2 && d[1].kind == HUD_DRAW_BOX && d[1].clip == 1);

    store_set(s, node, HUD_KEY_SHADOW, hud_number(0x00000080));
    paint_begin(p, 2);
    primitives_draw_cut(s, st, &surface, p, place(node, placed.rect), 8);
    paint_list(p, &count);
    CHECK(count == 0);
    primitives_draw_cut(s, st, &surface, p, place(node, placed.rect), -8);
    paint_list(p, &count);
    CHECK(count == 0);
}

/* An image measures its own size, or the side not set from its proportions,
   and draws itself as paint_image does, tinted with a color. */
static void test_image(void)
{
    static const char svg[] = "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'/>";
    const hud_type *type = primitives_type(HUD_STR("image"));
    CHECK(type && !type->has_children && type->padding == 0 && type->gap == 0);
    const hud_property *image = hud_find_property(type, HUD_STR("image"));
    const hud_property *color = hud_find_property(type, HUD_STR("color"));
    CHECK(image && image->key == HUD_KEY_IMAGE && image->kind == HUD_PROPERTY_NAME);
    CHECK(color && color->key == HUD_KEY_COLOR && color->kind == HUD_PROPERTY_COLOR);
    CHECK(!hud_find_property(type, HUD_STR("text")) && !hud_find_property(type, HUD_STR("padding")));

    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("i"));
    hud_handle node = store_create(s, window, HUD_NO_HANDLE, type->id, HUD_STR(""));

    /* Without a name, or with one not loaded, it has no size and draws nothing. */
    size_t count;
    CHECK(measures(node, 0, 0));
    draw(true, node, &count);
    CHECK(count == 0);
    store_set(s, node, HUD_KEY_IMAGE, hud_string(HUD_STR("wide")));
    store_set(s, node, HUD_KEY_WIDTH, hud_number(40));
    CHECK(measures(node, 0, 0));
    draw(true, node, &count);
    CHECK(count == 0);

    CHECK(!image_load(images, HUD_STR("wide"), (const uint8_t *)svg, sizeof svg - 1));
    CHECK(measures(node, 40, 20));
    store_set(s, node, HUD_KEY_WIDTH, hud_none());
    CHECK(measures(node, 20, 10));
    store_set(s, node, HUD_KEY_HEIGHT, hud_number(5));
    CHECK(measures(node, 10, 5));
    store_set(s, node, HUD_KEY_HEIGHT, hud_number(0));
    CHECK(measures(node, 0, 0));
    store_set(s, node, HUD_KEY_HEIGHT, hud_none());

    /* In the rectangle 1, 2, 30 by 40 at scale 2: 60 by 30 pixels, in the middle. */
    const hud_draw *d = draw(true, node, &count);
    CHECK(count == 1 && d->kind == HUD_DRAW_IMAGE && d->rect.x == 2 && d->rect.y == 29 && d->rect.width == 60 &&
          d->rect.height == 30);
    store_set(s, node, HUD_KEY_COLOR, hud_number(0x11223344));
    d = draw(true, node, &count);
    CHECK(count == 1 && d->kind == HUD_DRAW_TINTED_IMAGE && d->color == 0x11223344);

    /* A built-in icon is found by name, and drawn in the color passed to
       it, as text is. Another image only in its own. */
    store_set(s, node, HUD_KEY_COLOR, hud_none());
    hud_placed placed = place(node, (hud_rect){1, 2, 30, 40});
    placed.color = 0xAABBCCFF;
    paint_begin(p, 2);
    CHECK(primitives_draw(s, st, p, engine, images, placed));
    d = paint_list(p, &count);
    CHECK(count == 1 && d->kind == HUD_DRAW_IMAGE);
    store_set(s, node, HUD_KEY_IMAGE, hud_string(HUD_STR("hud.folder")));
    CHECK(measures(node, 24, 24));
    paint_begin(p, 2);
    CHECK(primitives_draw(s, st, p, engine, images, placed));
    d = paint_list(p, &count);
    CHECK(count == 1 && d->kind == HUD_DRAW_TINTED_IMAGE && d->color == 0xAABBCCFF);
    store_delete(s, window);
}

/* Gives the style a sheet "hud" with one style, of a key and number. */
static void style_with(const char *name, hud_key key, double value)
{
    hud_str at;
    CHECK(!style_sheet_begin(st, HUD_STR("hud")));
    CHECK(!style_define(st, (hud_str){name, strlen(name)}, HUD_STR("")));
    CHECK(!style_value(st, (uint16_t)key, hud_number(value)));
    CHECK(!style_sheet_end(st, &at));
}

/* Borders go inside the outline over the background, and styles give what
   nodes do not. */
static void test_borders_and_styles(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("b"));
    hud_handle box = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 0, HUD_STR(""));
    hud_handle panel = store_create(s, window, HUD_NO_HANDLE, HUD_LAYOUT_TYPES + 2, HUD_STR(""));
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));
    store_set(s, box, HUD_KEY_BORDER, hud_number(0x44556680));
    store_set(s, box, HUD_KEY_BORDER_WIDTH, hud_number(1.5));
    d = draw(true, box, &count);
    CHECK(count == 2 && is_drawn(d, 1, 10, 0x112233FF) && d[1].kind == HUD_DRAW_OUTLINE && d[1].sigma == 3 &&
          d[1].radius == 10 && d[1].color == 0x44556680 && d[1].rect.x == 2 && d[1].rect.width == 60);
    /* At a fractional scale, a whole number of pixels, and none at width 0. */
    paint_begin(p, 1.25f);
    primitives_draw_box(s, st, &surface, p, place(box, (hud_rect){1, 2, 30, 40}));
    d = paint_list(p, &count);
    CHECK(count == 2 && d[1].sigma == 2);
    store_set(s, box, HUD_KEY_BORDER_WIDTH, hud_number(0));
    draw(true, box, &count);
    CHECK(count == 1);
    /* Without a background, only the border; a sunken box's shadow goes under it. */
    store_set(s, box, HUD_KEY_BORDER_WIDTH, hud_number(1));
    store_set(s, box, HUD_KEY_BACKGROUND, hud_none());
    store_set(s, box, HUD_KEY_ELEVATION, hud_number(-4));
    d = draw(true, box, &count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_INNER_SHADOW && d[1].kind == HUD_DRAW_OUTLINE);

    /* A cutting box draws it within its clip, after its background. */
    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0x445566FF));
    store_set(s, panel, HUD_KEY_BORDER, hud_number(0x000000FF));
    store_set(s, panel, HUD_KEY_BORDER_WIDTH, hud_number(1));
    store_set(s, panel, HUD_KEY_RADIUS, hud_number(5));
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, (hud_rect){1, 2, 30, 40}), 0);
    d = paint_list(p, &count);
    paint_clips(p, &clip_count);
    CHECK(count == 2 && clip_count == 1 && d[0].kind == HUD_DRAW_BOX && d[1].kind == HUD_DRAW_OUTLINE &&
          d[1].clip == 1 && d[1].radius == 10);

    /* From the styles: a border of a type that has none is never drawn. */
    store_set(s, panel, HUD_KEY_BORDER, hud_none());
    style_begin(st);
    CHECK(!style_sheet_begin(st, HUD_STR("hud")));
    CHECK(!style_define(st, HUD_STR("panel"), HUD_STR("")));
    CHECK(!style_value(st, HUD_KEY_BORDER, hud_number(0x00FF00FF)));
    CHECK(!style_define(st, HUD_STR("text"), HUD_STR("")));
    CHECK(!style_value(st, HUD_KEY_BORDER, hud_number(0x00FF00FF)));
    CHECK(!style_value(st, HUD_KEY_BORDER_WIDTH, hud_number(1)));
    hud_str at;
    CHECK(!style_sheet_end(st, &at));
    paint_begin(p, 2);
    primitives_draw_cutting_box(s, st, &surface, p, place(panel, (hud_rect){1, 2, 30, 40}), 0);
    d = paint_list(p, &count);
    CHECK(count == 2 && d[1].color == 0x00FF00FF);
    hud_handle text = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 1, HUD_STR(""));
    store_set(s, text, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    d = draw(true, text, &count);
    CHECK(count > 0 && d[0].kind == HUD_DRAW_GLYPH);
    style_rollback(st);

    /* A text size, a heading's padding, and a divider's color, for the
       divider lines of docks too. */
    style_begin(st);
    style_with("text", HUD_KEY_SIZE, 30);
    float w, h;
    primitives_measure(s, st, engine, images, text, 1, &w, &h);
    CHECK(h == text_measure(engine, HUD_STR("Hi"), TEXT_SANS, 30).line_height);
    style_with("text", HUD_KEY_FONT, TEXT_MONO);
    primitives_measure(s, st, engine, images, text, 1, &w, &h);
    CHECK(w == text_measure(engine, HUD_STR("Hi"), TEXT_MONO, 14).width);
    style_with("heading", HUD_KEY_PADDING, 2);
    hud_handle heading = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 2, HUD_STR(""));
    store_set(s, heading, HUD_KEY_TEXT, hud_string(HUD_STR("Hi")));
    d = draw(true, heading, &count);
    CHECK(is_text(d, count, (hud_rect){3, 4, 26, 36}, "Hi", TEXT_SANS, 20, PRIMITIVES_TEXT_COLOR));
    style_with("divider", HUD_KEY_COLOR, 0x0000FF40);
    hud_handle divider = store_create(s, window, HUD_NO_HANDLE, HUD_PRIMITIVE_TYPES + 3, HUD_STR(""));
    d = draw(true, divider, &count);
    CHECK(count == 1 && d->color == 0x0000FF40);
    paint_begin(p, 2);
    primitives_draw_line(st, p, (hud_rect){1, 2, 30, 40});
    d = paint_list(p, &count);
    CHECK(count == 1 && d->color == 0x0000FF40);
    style_rollback(st);
    store_delete(s, window);
}

/* The focus ring: an outline 2 units wide, 1 unit outside the node, with
   its radius grown to match, cut as the node is. */
static void test_draw_focus_ring(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    hud_placed placed[3] = {{HUD_NO_HANDLE, {0, 0, 100, 100}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
                            {HUD_NO_HANDLE, {10, 20, 30, 40}, 0, 5, 0, {0, 0}, true, {0, 0}},
                            {HUD_NO_HANDLE, {0, 0, 10, 10}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}};
    paint_begin(p, 2);
    paint_node(p, placed, 0);
    paint_cut(p, placed[0].rect, 0);
    paint_node(p, placed, 1);
    paint_box(p, placed[1].rect, 0, 0x000000FF);
    paint_node(p, placed, 2);
    paint_box(p, placed[2].rect, 0, 0x000000FF);
    primitives_draw_focus_ring(p, placed, 1, 1); /* drawn later, cut as node 1 */
    d = paint_list(p, &count);
    paint_clips(p, &clip_count);
    CHECK(count == 3 && clip_count == 1 && d[0].clip == 1 && d[1].clip == 0);
    CHECK(d[2].kind == HUD_DRAW_OUTLINE && d[2].color == 0x2563EBCC && d[2].sigma == 4 && d[2].radius == 16);
    CHECK(d[2].rect.x == 14 && d[2].rect.y == 34 && d[2].rect.width == 72 && d[2].rect.height == 92);
    CHECK(d[2].clip == 1);
}

int main(void)
{
    test_types();

    s = store_new();
    st = style_new();
    p = paint_new();
    engine = text_new();
    images = image_library_new();
    test_draw();
    test_measure();
    test_draw_text();
    test_draw_heading();
    test_draw_divider();
    test_draw_cutting_box();
    test_draw_highlight();
    test_draw_drop();
    test_draw_focus_ring();
    test_draw_shadow();
    test_draw_cutting_shadow();
    test_draw_cut();
    test_image();
    test_borders_and_styles();
    image_library_free(images);
    text_free(engine);
    paint_free(p);
    style_free(st);
    store_free(s);
    return 0;
}
