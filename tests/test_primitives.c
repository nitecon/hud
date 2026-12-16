#include "primitives.h"
#include "paint.h"
#include "store.h"
#include "test.h"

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

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"box"};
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
    CHECK(!primitives_type_by_id(0x301));
}

static hud_store *s;
static hud_paint *p;

/* Draws one node at scale 2 and returns the list. */
static const hud_draw *draw(void (*fn)(const hud_store *, hud_paint *, hud_placed), hud_handle node, size_t *count)
{
    paint_begin(p, 2);
    fn(s, p, (hud_placed){node, {1, 2, 30, 40}});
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
    draw(primitives_draw, box, &count);
    CHECK(count == 0);
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));
    draw(primitives_draw, box, &count);
    CHECK(count == 0);

    /* With a background, at the node's place in pixels. An unset radius is 0. */
    store_set(s, box, HUD_KEY_RADIUS, hud_none());
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    d = draw(primitives_draw, box, &count);
    CHECK(is_drawn(d, count, 0, 0x112233FF));
    store_set(s, box, HUD_KEY_RADIUS, hud_number(5));
    d = draw(primitives_draw, box, &count);
    CHECK(is_drawn(d, count, 10, 0x112233FF));
    d = draw(primitives_draw_box, box, &count);
    CHECK(is_drawn(d, count, 10, 0x112233FF));

    /* A transparent background draws nothing. */
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x11223300));
    draw(primitives_draw, box, &count);
    CHECK(count == 0);

    /* The shared background draws for any node, but primitives_draw only for its own types. */
    store_set(s, panel, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    store_set(s, button, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    d = draw(primitives_draw_box, panel, &count);
    CHECK(is_drawn(d, count, 0, 0xAABBCCDD));
    draw(primitives_draw, panel, &count);
    CHECK(count == 0);
    draw(primitives_draw, button, &count);
    CHECK(count == 0);
    store_set(s, window, HUD_KEY_BACKGROUND, hud_number(0xAABBCCDD));
    draw(primitives_draw, window, &count);
    CHECK(count == 0);

    /* Invalid handles draw nothing. */
    draw(primitives_draw, HUD_NO_HANDLE, &count);
    CHECK(count == 0);
    draw(primitives_draw_box, HUD_NO_HANDLE, &count);
    CHECK(count == 0);
    draw(primitives_draw, (hud_handle){12345, 1}, &count);
    CHECK(count == 0);
    store_set(s, box, HUD_KEY_BACKGROUND, hud_number(0x112233FF));
    store_delete(s, box);
    draw(primitives_draw, box, &count);
    CHECK(count == 0);
    draw(primitives_draw_box, box, &count);
    CHECK(count == 0);
}

int main(void)
{
    test_types();

    s = store_new();
    p = paint_new();
    test_draw();
    paint_free(p);
    store_free(s);
    return 0;
}
