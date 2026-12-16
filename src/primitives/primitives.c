#include "primitives.h"
#include "primitives_types.h"
#include "paint.h"
#include "store.h"

static const hud_type *const types[] = {
    &primitives_box_type,
};

const hud_type *primitives_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *primitives_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

void primitives_draw(const hud_store *store, hud_paint *paint, hud_placed placed)
{
    if (store_type(store, placed.node) == primitives_box_type.id)
        primitives_draw_box(store, paint, placed);
}

void primitives_draw_box(const hud_store *store, hud_paint *paint, hud_placed placed)
{
    const hud_value *background = store_get(store, placed.node, HUD_KEY_BACKGROUND);
    const hud_value *radius = store_get(store, placed.node, HUD_KEY_RADIUS);

    if (!background || background->type != HUD_VALUE_NUMBER)
        return;
    paint_box(paint, placed.rect, radius && radius->type == HUD_VALUE_NUMBER ? (float)radius->as.number : 0,
              (uint32_t)background->as.number);
}
