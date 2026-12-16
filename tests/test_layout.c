#include "layout.h"
#include "test.h"

#include <string.h>

int main(void)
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
    return 0;
}
