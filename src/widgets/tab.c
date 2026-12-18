#include "widgets_types.h"

/* Its padding and gap are its title's, and its children are its page
   (architecture 7.11). */
static const hud_property properties[] = {
    {HUD_STR("title"), HUD_KEY_TITLE, HUD_PROPERTY_STRING},
    {HUD_STR("icon"), HUD_KEY_IMAGE, HUD_PROPERTY_NAME},
    {HUD_STR("closable"), HUD_KEY_CLOSABLE, HUD_PROPERTY_BOOL},
    {HUD_STR("disabled"), HUD_KEY_DISABLED, HUD_PROPERTY_BOOL},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
};

const hud_type widgets_tab_type = {
    .id = HUD_WIDGET_TYPES + 3,
    .name = HUD_STR("tab"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .padding = HUD_DEFAULT_SPACING,
    .gap = HUD_DEFAULT_SPACING,
};
