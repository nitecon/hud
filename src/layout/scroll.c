#include "layout_types.h"

static const hud_property properties[] = {
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("axis"), HUD_KEY_AXIS, HUD_PROPERTY_AXIS},
    {HUD_STR("bar"), HUD_KEY_BAR, HUD_PROPERTY_BOOL},
    {HUD_STR("scroll"), HUD_KEY_SCROLL_X, HUD_PROPERTY_SCROLL},
};

const hud_type layout_scroll_type = {
    .id = HUD_LAYOUT_TYPES + 5,
    .name = HUD_STR("scroll"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
