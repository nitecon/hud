/* layout: arranges the nodes of a window, describes its own types for
   validating what the host sends, and draws them.

   It reads the store and returns results, and never changes the store. */
#ifndef HUD_LAYOUT_H
#define HUD_LAYOUT_H

#include "base.h"

typedef struct hud_layout hud_layout;
struct hud_store;
struct hud_paint;
struct text_engine;

hud_layout *layout_new(void);
void layout_free(hud_layout *layout); /* NULL is allowed */

/* Places everything in the window, parents before their children and siblings
   in order. The result does not include the window itself, and is valid until
   the next call. An invalid or empty window gives a count of 0. Text is
   measured with the engine. */
const hud_placed *layout_arrange(hud_layout *layout, const struct hud_store *store, struct text_engine *engine,
                                 hud_handle window, size_t *count);

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *layout_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *layout_type_by_id(uint16_t id);

/* Draws one node of this module at its place. Its children are separate nodes
   and are not drawn here. A node the module does not own draws nothing. */
void layout_draw(const struct hud_store *store, struct hud_paint *paint, hud_placed placed);

#endif
