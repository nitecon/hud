#include "widgets_types.h"

/* Its items are rows, to any depth, each level set in by indent
   (architecture 7.11). */
static const hud_property properties[] = {
    {HUD_STR("selected"), HUD_KEY_SELECTED, HUD_PROPERTY_ITEM},
    {HUD_STR("indent"), HUD_KEY_INDENT, HUD_PROPERTY_SIZE},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
};

static const hud_event events[] = {
    {HUD_STR("selected"), HUD_KEY_ON_SELECTED},
    {HUD_STR("activated"), HUD_KEY_ON_ACTIVATED},
};

const hud_type widgets_tree_type = {
    .id = HUD_WIDGET_TYPES + 6,
    .name = HUD_STR("tree"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .events = events,
    .event_count = sizeof events / sizeof *events,
    .focusable = true,
};
