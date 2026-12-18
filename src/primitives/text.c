#include "primitives_types.h"

static const hud_property properties[] = {
    {HUD_STR("text"), HUD_KEY_TEXT, HUD_PROPERTY_STRING},
    {HUD_STR("size"), HUD_KEY_SIZE, HUD_PROPERTY_SIZE},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("font"), HUD_KEY_FONT, HUD_PROPERTY_FONT},
};

const hud_type primitives_text_type = {
    .id = HUD_PRIMITIVE_TYPES + 1,
    .name = HUD_STR("text"),
    .has_children = false,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
};
