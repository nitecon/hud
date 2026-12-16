#include "widgets.h"
#include "test.h"

#include <string.h>

int main(void)
{
    const hud_type *type;

    type = widgets_type(HUD_STR("button"));
    CHECK(type);
    CHECK(hud_str_equal(type->name, HUD_STR("button")));
    CHECK(type->id == 0x200);
    CHECK(type->has_children == true);
    CHECK(type->property_count == 4);
    CHECK(type->event_count == 1);
    CHECK(hud_str_equal(type->properties[0].name, HUD_STR("padding")) && type->properties[0].key == HUD_KEY_PADDING &&
          type->properties[0].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[1].name, HUD_STR("background")) && type->properties[1].key == HUD_KEY_BACKGROUND &&
          type->properties[1].kind == HUD_PROPERTY_COLOR);
    CHECK(hud_str_equal(type->properties[2].name, HUD_STR("radius")) && type->properties[2].key == HUD_KEY_RADIUS &&
          type->properties[2].kind == HUD_PROPERTY_SIZE);
    CHECK(hud_str_equal(type->properties[3].name, HUD_STR("disabled")) && type->properties[3].key == HUD_KEY_DISABLED &&
          type->properties[3].kind == HUD_PROPERTY_BOOL);
    CHECK(hud_str_equal(type->events[0].name, HUD_STR("click")) && type->events[0].key == HUD_KEY_ON_CLICK);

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
    return 0;
}
