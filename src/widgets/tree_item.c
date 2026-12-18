#include "widgets_types.h"

/* Its children that are items are what it holds, and the others are its
   row (architecture 7.11). Its padding is the row's at the left and right,
   and half of it above and below. open is also one of every type's
   properties, which only a child of a dock may otherwise have. */
static const hud_property properties[] = {
    {HUD_STR("open"), HUD_KEY_OPEN, HUD_PROPERTY_BOOL},
    {HUD_STR("expandable"), HUD_KEY_EXPANDABLE, HUD_PROPERTY_BOOL},
    {HUD_STR("disabled"), HUD_KEY_DISABLED, HUD_PROPERTY_BOOL},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
};

const hud_type widgets_tree_item_type = {
    .id = HUD_WIDGET_TYPES + 7,
    .name = HUD_STR("tree_item"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .padding = 8,
    .gap = 6,
};
