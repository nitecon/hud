/* primitives: the public description of its types, for validating what the host sends. */
#ifndef HUD_PRIMITIVES_H
#define HUD_PRIMITIVES_H

#include "base.h"

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *primitives_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *primitives_type_by_id(uint16_t id);

#endif
