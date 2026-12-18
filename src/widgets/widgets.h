/* widgets: the public description of its types, for validating what the host
   sends, what they do when input reports something, and how they draw. */
#ifndef HUD_WIDGETS_H
#define HUD_WIDGETS_H

#include "base.h"

struct hud_store;
struct hud_style;
struct hud_paint;
struct text_engine;
struct image_library;

/* The parts of window_buttons, from the left, and what a click or a key
   did to a control (architecture 7.11): changed its selection, asked to
   close a tab, asked to open or close an item, or activated an item. */
typedef enum {
    WIDGETS_NO_PART, WIDGETS_MINIMIZE, WIDGETS_MAXIMIZE, WIDGETS_CLOSE, WIDGETS_SELECT, WIDGETS_CLOSE_TAB,
    WIDGETS_OPEN, WIDGETS_ACTIVATE
} widgets_part;

/* The keys a control follows (architecture 7.11). */
typedef enum {
    WIDGETS_KEY_LEFT, WIDGETS_KEY_RIGHT, WIDGETS_KEY_UP, WIDGETS_KEY_DOWN, WIDGETS_KEY_HOME, WIDGETS_KEY_END,
    WIDGETS_KEY_ENTER, WIDGETS_KEY_SPACE
} widgets_key_code;

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *widgets_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *widgets_type_by_id(uint16_t id);

/* The size of the node's own content, in logical units, such as the buttons
   of window_buttons, or the space it keeps for the system's buttons, or a
   tab's title with its padding: its icon, text and close mark, the space
   for which a closable tab always keeps, apart by its gap, or an accordion
   item's: its arrow and text, or what a tree item's row has before its
   children: its depth, the number of items it is in, by its tree's indent,
   16 by default, and the room for its arrow, without padding. 0 by 0 for
   nodes without any. Text is measured with the engine. */
void widgets_measure(const struct hud_store *store, const struct hud_style *style, struct text_engine *engine,
                     hud_handle node, float *width, float *height);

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
   pressed, from the state input gave it, where hud draws the buttons, and
   the same of each tab: its close mark, or the rest of its title.
   Returns the part clicked: pressed and released over, or WIDGETS_NO_PART.
   For a tab clicked on its title, that selects it in its tabs, under
   HUD_KEY_SELECTED, and gives WIDGETS_SELECT, or nothing if it was
   selected already, and on its close mark gives WIDGETS_CLOSE_TAB and
   changes nothing. An accordion item clicked becomes the item the keys
   are on, and gives WIDGETS_OPEN, leaving the opening or closing to the
   caller. A tree item keeps its arrow, if it can open, from the top to the
   bottom of its row, or the rest of its row, as a tab does its parts:
   clicked on the arrow it gives WIDGETS_OPEN, as an accordion item does,
   and on the rest it is selected in its tree, as a tab is. A tree item can
   open if it holds tree items or has expandable true. */
widgets_part widgets_pointer(struct hud_store *store, const struct hud_style *style, const hud_placed *placed,
                             size_t count, float x, float y, hud_handle clicked);

/* What a middle press on the node does, the widget there by input_hit's
   rule: WIDGETS_CLOSE_TAB for a closable tab that is not disabled, which
   changes nothing, and otherwise WIDGETS_NO_PART. */
widgets_part widgets_middle(const struct hud_store *store, hud_handle node);

/* The second press of a double press on the node, the widget there by
   input_hit's rule, after widgets_pointer followed it: for a tree item that
   is not disabled, pressed on its row and not its arrow, WIDGETS_OPEN if it
   can open, which is left to the caller, and otherwise WIDGETS_ACTIVATE.
   WIDGETS_NO_PART for anything else. Changes nothing. */
widgets_part widgets_double(const struct hud_store *store, hud_handle node);

/* What a key does to the control with the focus, under HUD_KEY_SELECTED,
   leaving out disabled items and without wrapping. A tabs node: Left and
   Right select the tab before or after, Home and End the first and last.
   An accordion: Up, Down, Home and End move the item the keys are on in
   the same way, and Enter or Space ask to open or close that item. A tree:
   Up, Down, Home and End move the selection in the same way through the
   rows that show, those whose items are all open, and from none Down to
   the first and Up to the last. Right asks to open the selected item if
   it can open, or goes to the first item it holds if open, and Left asks
   to close it if it is open and can open, or goes to the item that holds
   it. Enter asks to open or close it if it can open, and otherwise to
   activate it. A disabled item is not selected, opened or activated. Returns
   WIDGETS_SELECT if the selection moved, setting *item to it, or
   WIDGETS_OPEN or WIDGETS_ACTIVATE, setting *item to the item to open or
   close, or activate, which this leaves to the caller. Otherwise
   WIDGETS_NO_PART, changing nothing, also for any other node. */
widgets_part widgets_key(struct hud_store *store, hud_handle node, widgets_key_code key, hud_handle *item);

/* The control an item belongs to: the tabs node of a tab, the accordion of
   an accordion item, the tree of a tree item, at any depth. HUD_NO_HANDLE
   for any other node. */
hud_handle widgets_control(const struct hud_store *store, hud_handle item);

/* For an open accordion item in an accordion with single true, another of
   its items that is open, which opening this one closes. HUD_NO_HANDLE
   otherwise. */
hud_handle widgets_single(const struct hud_store *store, hud_handle item);

/* Draws one node of this module at its place, with lines line thick, in
   logical units, as layout makes them, and the values a style can give
   from style. window_buttons draws in the placed color, and so does a tab
   its title: its icon, from images, its text, and its close mark, while it
   is selected, under HUD_KEY_SELECTED_MARK, hovered or pressed. An
   accordion item draws its title as a tab without icon or close mark,
   after an arrow that points right while it is closed and down while it
   is open. A tree item draws its box, and its arrow, if it can open, set
   in by what widgets_measure gives it besides the arrow, after its
   padding, in the placed color. A button, accordion or tree draws its box.
   A tabs node draws nothing here. Its children are separate nodes and are not drawn
   here. A node the module does not own draws nothing. Returns false if the
   text atlas is full, as paint_text does. */
bool widgets_draw(const struct hud_store *store, const struct hud_style *style, struct hud_paint *paint,
                  struct text_engine *engine, struct image_library *images, hud_placed placed, float line);

#endif
