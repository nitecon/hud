/* layout: arranges the nodes of a window, describes its own types for
   validating what the host sends, and draws them.

   It reads the store and returns results. It changes the store only to keep
   the sizes the user gives sections with their handles (architecture 7.7),
   under HUD_KEY_USER_SIZE. */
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
   widgets_at_start names go first in a row, at their own width.

   An edge section of a dock takes the user's size in place of its own, and
   is kept within its min and max along its axis. Centre sections share the
   centre by the user's shares, 1 for those without one. The result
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

/* Section handles, in the last layout_arrange. A child of a dock with
   resizable true has one: an edge section on its inner side, and a centre
   section, if another follows it, between the two. */

/* The section whose handle is at x, y, in logical units: within 4 units of
   its line, unless the topmost node there is outside its dock or in
   something raised within it other than the section. Sets *axis to the axis
   the handle moves along, 0 for x and 1 for y, and *offset to how far x or
   y is past the line. HUD_NO_HANDLE if there is none; the last one listed
   wins. */
hud_handle layout_handle_at(const hud_layout *layout, float x, float y, int *axis, float *offset);

/* Moves the section's handle so that its line is at `at` on its axis, as
   far as the limits allow: neither section may pass its min or max, nor an
   edge section take the centre below the sum of its centre sections' mins.
   One beyond a limit may still move back towards it. Keeps the user's size
   of an edge section, or the shares of the two centre sections, whose sum
   stays the same. Returns true if anything changed. */
bool layout_drag(const hud_layout *layout, struct hud_store *store, hud_handle section, float at);

/* Removes the user's size from the section, and for a centre section the
   shares of all the centre sections of its dock. */
void layout_restore(const hud_layout *layout, struct hud_store *store, hud_handle section);

/* The index after the last node within node `index` of the last
   layout_arrange, which all follow it. `index` itself for an index beyond
   the list. */
size_t layout_end(const hud_layout *layout, size_t index);

/* Where a drop at x, y, in logical units, lands among the children of row
   or column `index` of the last layout_arrange: before the child whose
   middle the pointer has not passed along it, which this returns, or at the
   end, for HUD_NO_HANDLE. Sets *line, without thickness, across the row or
   column within its padding at that place: midway between two children, or
   half a gap before the first or after the last, and at least a unit
   inside. For any other node, returns HUD_NO_HANDLE and an empty line. */
hud_handle layout_drop_before(const hud_layout *layout, size_t index, float x, float y, hud_rect *line);

/* Draws what this module draws for node `index` of the last layout_arrange:
   for a node with an opacity below 1, the beginning of the group that fades
   it and everything in it, for a section of a dock, the divider lines where
   it meets others, and for a panel or dock, its background, cutting itself
   and what is in it at its outline. Its children are separate nodes and are
   not drawn here. Draws nothing for an index beyond the list. */
void layout_draw(const hud_layout *layout, const struct hud_store *store, struct hud_paint *paint, size_t index);

/* Draws what goes above node `index` and everything before it: the
   highlight of a handle that is hovered or pressed, after the last node
   within its dock, so above both sides, and cut as the section is. The
   handle's state is any value under HUD_KEY_HANDLE_STATE. */
void layout_draw_after(const hud_layout *layout, struct hud_paint *paint, size_t index);

#endif
