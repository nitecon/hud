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

/* Places everything in the window, within its padding, which is by default 0
   when the root is a dock and 10 otherwise, for drawing at the scale, in device pixels per logical unit, above zero. Lines are a whole
   number of pixels thick at that scale, at least one.

   The list is in the order the nodes are drawn and clicked in: each node is
   followed by everything in it, and the children of a node by elevation,
   lowest first, with elevations below 0 counting as 0 and equal ones in the
   host's order. They are arranged in the host's order, except that those
   widgets_at_start names go first in a row, at their own width. The result
   does not include the window itself, and is valid until the next call. An
   invalid or empty window gives a count of 0. Text is measured with the
   engine. */
const hud_placed *layout_arrange(hud_layout *layout, const struct hud_store *store, struct text_engine *engine,
                                 float scale, hud_handle window, size_t *count);

/* How thick lines are in the last layout_arrange, in logical units: a whole
   number of pixels at its scale, at least one. */
float layout_line(const hud_layout *layout);

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *layout_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *layout_type_by_id(uint16_t id);

/* Draws what this module draws for node `index` of the last layout_arrange:
   for a section of a dock, the divider lines where it meets others, and for
   a panel or dock, its background, cutting itself and what is in it at its
   outline. Its children are separate nodes and are not drawn here. Draws
   nothing for an index beyond the list. */
void layout_draw(const hud_layout *layout, const struct hud_store *store, struct hud_paint *paint, size_t index);

#endif
