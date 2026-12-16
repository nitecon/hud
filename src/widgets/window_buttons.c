#include "widgets_types.h"

static const hud_property properties[] = {
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

const hud_type widgets_window_buttons_type = {
    .id = HUD_WIDGET_TYPES + 1,
    .name = HUD_STR("window_buttons"),
    .has_children = false,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
