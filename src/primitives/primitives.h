/* primitives: the public description of its types, for validating what the
   host sends, and the drawing that layouts and widgets do through it. */
#ifndef HUD_PRIMITIVES_H
#define HUD_PRIMITIVES_H

#include "base.h"

struct hud_store;
struct hud_paint;

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *primitives_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *primitives_type_by_id(uint16_t id);

/* Draws one node of this module at its place. Its children are separate nodes
   and are not drawn here. A node the module does not own draws nothing. */
void primitives_draw(const struct hud_store *store, struct hud_paint *paint, hud_placed placed);

/* Draws the background every box-like type shares: the node's background and
   radius. Nothing is drawn without a background. An unset radius is 0. */
void primitives_draw_box(const struct hud_store *store, struct hud_paint *paint, hud_placed placed);

#endif
