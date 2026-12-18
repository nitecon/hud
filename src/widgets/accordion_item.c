#include "widgets_types.h"

/* Its padding and gap are its title's and its content's, its children,
   which are arranged as a column below the title (architecture 7.11).
   open is also one of every type's properties, which only a child of a
   dock may otherwise have. */
static const hud_property properties[] = {
    {HUD_STR("title"), HUD_KEY_TITLE, HUD_PROPERTY_STRING},
    {HUD_STR("open"), HUD_KEY_OPEN, HUD_PROPERTY_BOOL},
    {HUD_STR("disabled"), HUD_KEY_DISABLED, HUD_PROPERTY_BOOL},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
};

const hud_type widgets_accordion_item_type = {
    .id = HUD_WIDGET_TYPES + 5,
    .name = HUD_STR("accordion_item"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .padding = HUD_DEFAULT_SPACING,
    .gap = HUD_DEFAULT_SPACING,
};
