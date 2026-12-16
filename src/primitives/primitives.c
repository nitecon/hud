#include "primitives.h"
#include "primitives_types.h"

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
