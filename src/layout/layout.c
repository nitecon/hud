#include "layout.h"
#include "layout_types.h"

static const hud_type *const types[] = {
    &layout_row_type,
    &layout_column_type,
    &layout_panel_type,
};

const hud_type *layout_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *layout_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}
