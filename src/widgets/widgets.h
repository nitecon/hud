/* widgets: the public description of its types, for validating what the host
   sends, what they do when input reports something, and how they draw. */
#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base.h"

struct hud_store;
struct hud_style;
struct hud_paint;
struct text_engine;

/* The parts of window_buttons, from the left. */
typedef enum { WIDGETS_NO_PART, WIDGETS_MINIMIZE, WIDGETS_MAXIMIZE, WIDGETS_CLOSE } widgets_part;

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *widgets_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *widgets_type_by_id(uint16_t id);

/* The size of the node's own content, in logical units, such as the buttons
   of window_buttons, or the space it keeps for the system's buttons. 0 by 0
   for nodes without any. */
void widgets_measure(const struct hud_store *store, hud_handle node, float *width, float *height);

/* Whether the node belongs at the start of the row it is in, whatever the
   host's order: window_buttons in a window whose buttons the system draws. */
bool widgets_at_start(const struct hud_store *store, hud_handle node);

/* The part of a window_buttons node at x, y, in logical units, within its
   place. WIDGETS_NO_PART outside it, where the system draws the buttons, and
   for any other node. */
widgets_part widgets_part_at(const struct hud_store *store, hud_placed placed, float x, float y);

/* Follows a pointer event in the window whose placed list is given, after
   input_pointer_event has applied it and returned clicked. x, y is where the
   pointer is, in logical units, or anywhere outside the window if that is
   not known. Keeps the part of each window_buttons node that is hovered or
   pressed, from the state input gave it, where hud draws the buttons.
   Returns the part clicked: pressed and released over, or WIDGETS_NO_PART. */
widgets_part widgets_pointer(struct hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                             hud_handle clicked);

/* Draws one node of this module at its place, with lines line thick, in
   logical units, as layout makes them, and the values a style can give
   from style. window_buttons draws in the placed color. Its children are
   separate nodes and are not drawn here. A node the module does not own
   draws nothing. Returns false if the text atlas is full, as paint_text
   does. */
bool widgets_draw(const struct hud_store *store, const struct hud_style *style, struct hud_paint *paint,
                  struct text_engine *engine, hud_placed placed, float line);

#endif
