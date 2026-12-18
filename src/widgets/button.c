#include "widgets_types.h"

static const hud_property properties[] = {
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("elevation"), HUD_KEY_ELEVATION, HUD_PROPERTY_ELEVATION},
    {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
    {HUD_STR("disabled"), HUD_KEY_DISABLED, HUD_PROPERTY_BOOL},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
};

static const hud_event events[] = {
    {HUD_STR("click"), HUD_KEY_ON_CLICK},
};

const hud_type widgets_button_type = {
    .id = HUD_WIDGET_TYPES + 0,
    .name = HUD_STR("button"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .events = events,
    .event_count = sizeof events / sizeof *events,
    .padding = HUD_DEFAULT_SPACING,
    .gap = HUD_DEFAULT_SPACING,
    .focusable = true,
};
