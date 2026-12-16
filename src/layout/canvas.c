#include "layout_types.h"

/* Its children have x and y, properties every type has. */
static const hud_property properties[] = {
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
};

const hud_type layout_canvas_type = {
    .id = HUD_LAYOUT_TYPES + 4,
    .name = HUD_STR("canvas"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
