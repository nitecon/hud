#include "widgets_types.h"

/* Its items are stacked as a column (architecture 7.11). */
static const hud_property properties[] = {
    {HUD_STR("single"), HUD_KEY_SINGLE, HUD_PROPERTY_BOOL},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

const hud_type widgets_accordion_type = {
    .id = HUD_WIDGET_TYPES + 4,
    .name = HUD_STR("accordion"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .focusable = true,
};
