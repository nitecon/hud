/* widgets: the public description of its types, for validating what the host sends. */
#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base.h"

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *widgets_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *widgets_type_by_id(uint16_t id);

#endif
