#include "primitives.h"
#include "test.h"

#include <string.h>

int main(void)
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
    return 0;
}
