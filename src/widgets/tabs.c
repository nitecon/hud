#include "widgets_types.h"

/* Its padding and gap are its page's (architecture 7.11). */
static const hud_property properties[] = {
    {HUD_STR("selected"), HUD_KEY_SELECTED, HUD_PROPERTY_ITEM},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

static const hud_event events[] = {
    {HUD_STR("selected"), HUD_KEY_ON_SELECTED},
    {HUD_STR("close"), HUD_KEY_ON_CLOSE},
};

const hud_type widgets_tabs_type = {
    .id = HUD_WIDGET_TYPES + 2,
    .name = HUD_STR("tabs"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .events = events,
    .event_count = sizeof events / sizeof *events,
    .padding = HUD_DEFAULT_SPACING,
    .gap = HUD_DEFAULT_SPACING,
    .focusable = true,
};
