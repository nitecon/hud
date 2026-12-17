#include "layout_types.h"

static const hud_property properties[] = {
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("drop_between"), HUD_KEY_DROP_BETWEEN, HUD_PROPERTY_BOOL},
};

const hud_type layout_column_type = {
    .id = HUD_LAYOUT_TYPES + 1,
    .name = HUD_STR("column"),
    .has_children = true,
    .properties = properties,
    .property_count = sizeof properties / sizeof *properties,
    .gap = HUD_DEFAULT_SPACING,
};
