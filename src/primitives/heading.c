#include "primitives_types.h"

static const hud_property properties[] = {
    {HUD_STR("text"), HUD_KEY_TEXT, HUD_PROPERTY_STRING},
    {HUD_STR("size"), HUD_KEY_SIZE, HUD_PROPERTY_SIZE},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("drag_window"), HUD_KEY_DRAG_WINDOW, HUD_PROPERTY_BOOL},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
    {HUD_STR("font"), HUD_KEY_FONT, HUD_PROPERTY_FONT},
};

const hud_type primitives_heading_type = {
    .id = HUD_PRIMITIVE_TYPES + 2,
    .name = HUD_STR("heading"),
    .has_children = false,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .padding = HUD_DEFAULT_SPACING,
};
