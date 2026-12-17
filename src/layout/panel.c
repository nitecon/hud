#include "layout_types.h"

static const hud_property properties[] = {
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("elevation"), HUD_KEY_ELEVATION, HUD_PROPERTY_ELEVATION},
    {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
    {HUD_STR("drag_window"), HUD_KEY_DRAG_WINDOW, HUD_PROPERTY_BOOL},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
};

const hud_type layout_panel_type = {
    .id = HUD_LAYOUT_TYPES + 2,
    .name = HUD_STR("panel"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .padding = HUD_DEFAULT_SPACING,
};
