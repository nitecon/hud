#include "widgets.h"
#include "paint.h"
#include "store.h"
#include "test.h"

#include <string.h>

static void test_types(void)
{
    const hud_type *type;

    type = widgets_type(HUD_STR("button"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("button")));
    CHECK(type->id == 0x200);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 7);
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
    CHECK(hud_str_equal(type->events[0].name, HUD_STR("click")) && type->events[0].key == HUD_KEY_ON_CLICK);
    CHECK(type->padding == 10 && type->gap == 10);

    /* IDs are in this module's range and unique. */
    static const char *const names[] = {"button"};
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
    CHECK(!widgets_type_by_id(0x201));
}

static hud_store *s;
static hud_paint *p;

/* Draws one node at scale 2 and returns the list. */
static const hud_draw *draw(hud_handle node, size_t *count)
{
    paint_begin(p, 2);
    widgets_draw(s, p, (hud_placed){node, {1, 2, 30, 40}, HUD_NO_CLIP});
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
