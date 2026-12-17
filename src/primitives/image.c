#include "primitives_types.h"

static const hud_property properties[] = {
    {HUD_STR("image"), HUD_KEY_IMAGE, HUD_PROPERTY_NAME},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

const hud_type primitives_image_type = {
    .id = HUD_PRIMITIVE_TYPES + 4,
    .name = HUD_STR("image"),
    .has_children = false,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
