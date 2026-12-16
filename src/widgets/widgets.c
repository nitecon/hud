#include "widgets.h"
#include "widgets_types.h"
#include "primitives.h"
#include "store.h"

static const hud_type *const types[] = {
    &widgets_button_type,
};

const hud_type *widgets_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *widgets_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

void widgets_draw(const hud_store *store, struct hud_paint *paint, hud_placed placed)
{
    if (store_type(store, placed.node) == widgets_button_type.id)
        primitives_draw_box(store, paint, placed);
}
