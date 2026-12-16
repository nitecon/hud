#include "primitives_types.h"

static const hud_property properties[] = {
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

const hud_type primitives_divider_type = {
    .id = HUD_PRIMITIVE_TYPES + 3,
    .name = HUD_STR("divider"),
    .has_children = false,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
