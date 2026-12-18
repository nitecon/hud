/* layout: arranges the nodes of a window, describes its own types for
   validating what the host sends, and draws them.

   It reads the store and returns results. It changes the store only to keep
   the sizes the user gives sections with their handles (architecture 7.7),
   under HUD_KEY_USER_SIZE and HUD_KEY_OPEN_USER_SIZE, and to keep how open
   a section showed when it is opened or closed (architecture 7.8), under
   HUD_KEY_OPENING, to keep a scroll's position within its range
   (architecture 7.10), under HUD_KEY_SCROLL_X and HUD_KEY_SCROLL_Y, and to
   take a window's keyboard focus, under HUD_KEY_FOCUS, from a node that is
   no longer placed or focusable (architecture 8.3), and to keep each tabs
   node's selection and its strip's position, the item an accordion's keys
   are on, and a tree's selection (architecture 7.11), under HUD_KEY_SELECTED,
   HUD_KEY_SELECTED_AT, HUD_KEY_SELECTED_MARK and HUD_KEY_SCROLL_X. */
#ifndef HUD_LAYOUT_H
#define HUD_LAYOUT_H

#include "base.h"

typedef struct hud_layout hud_layout;
struct hud_store;
struct hud_style;
struct hud_paint;
struct text_engine;
struct image_library;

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
   centre by the user's shares, 1 for those without one.

   An edge section with an open size opens (architecture 7.8). Its closed
   size is its own, or 0 without one, and min and max bound its open size,
   for which the user's open size stands in. While it opens or closes it
   shows the part of the way from closed to open under HUD_KEY_OPENING, and
   otherwise, or if final is true, its size at open. Its place in the list
   is what shows of it, and what is in it is arranged at its open size from
   the left or top of that place and cut to it, whatever its type. A
   displacing section takes what shows of it from the dock. An overlay keeps
   its closed size there and reaches over its neighbours; showing more than
   closed, it has no divider and, without an elevation of its own, has 8.
   While closed it has no handle.

   A scroll scrolls along both axes unless its axis says otherwise. It
   arranges its children as a column, or as a row along x alone, in its
   view, moved by its position, which is kept from 0 to its range: how far
   its content, with its padding, is longer than its view. That range is
   placed with it. Along an axis it scrolls it wants no length of its own,
   and across one it also scrolls, its children are at least as wide as the
   widest. It shows a bar along each axis it scrolls that its content is
   longer than its view on, unless it has bar false. Each bar takes a strip
   10 wide along its right or bottom edge, placed as its strip, and its
   view is the rest. A strip shortens the view across it, so may call for
   the other bar too. It cuts what is in it at its rectangle, and short of
   its strips.

   A tabs node keeps its selection on one of its tabs, under
   HUD_KEY_SELECTED: where it is on none, as when the selected tab was
   removed, on the one at the index the selected one last had, under
   HUD_KEY_SELECTED_AT, which was the one after it, or else the last, and
   on the first if none was kept, or HUD_NO_HANDLE without tabs. Only the
   selected tab has HUD_KEY_SELECTED_MARK. Its tabs are placed as their titles, each as wide
   as widgets_measure gives it, in a row along its top, its strip, as high
   as the highest, moved left by its position, which is kept from 0 to its
   range: how far the strip is longer than the tabs node. That range is
   placed with it, and the position moves just enough to show the selected
   tab whenever the mark moves. The selected tab's children are arranged
   as a column with the tabs node's padding and gap below the strip, and
   the other tabs' are not listed at all. It cuts what is in it at its
   rectangle, and wants the width of its strip or page, whichever is
   wider, and the height of both.

   An accordion arranges its items as a column, and keeps the item its keys
   are on as a tabs node keeps its selection, without the mark. Each item
   is placed as its title, as wide as the accordion and as high as
   widgets_measure gives it. While it is open its children are arranged
   as a column with its padding and gap below the title, in the rest of
   its place, which is as high as they want, or for one with grow, its
   share of what is left of the accordion's height. While it opens or
   closes it shows the part of the way from closed to open under
   HUD_KEY_OPENING, unless final is true, without growing, and cuts what
   is in it to its place: its title and what shows below. Its children
   are listed only while it is open or moving.

   A tree arranges its items, at any depth, as rows in the order of the
   tree, each as wide as the tree within its padding and apart by its gap,
   leaving out those in an item that is not open. A row is as high as the
   highest of what widgets_measure gives it and its children that are not
   items, with half its padding above and below, and those children follow
   what widgets_measure gives it and its gap, as a row centred across it,
   after its padding. The tree keeps its selection, under
   HUD_KEY_SELECTED, on an item that shows: one in a closed item moves to
   the outermost closed one, and one that is not its item to
   HUD_NO_HANDLE. It never selects one of its own. Only the selected item
   has HUD_KEY_SELECTED_MARK.

   Every value a style can give is asked of style, the window's by
   style_window_type. Each node is placed with its radius, and the color
   its own node or style gives it, or else its parent's, the window's, or
   PRIMITIVES_TEXT_COLOR, and whether it is focusable: as its focusable
   says, or else its type, and not disabled. The window's focus, under
   HUD_KEY_FOCUS, on a node not so placed becomes HUD_NO_HANDLE. Widgets
   are measured with widgets_measure.

   The result does not include the window itself, and is valid until the
   next call. An invalid or empty window gives a count of 0. Text is
   measured with the engine, and images with the library. */
const hud_placed *layout_arrange(hud_layout *layout, struct hud_store *store, const struct hud_style *style,
                                 struct text_engine *engine, struct image_library *images, float scale,
                                 hud_handle window, bool final, size_t *count);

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
   One beyond a limit may still move back towards it. An overlay may reach
   over the centre up to its far side. Keeps the user's size of an edge
   section, its open size for one that opens, or the shares of the two
   centre sections, whose sum stays the same. Returns true if anything
   changed. */
bool layout_drag(const hud_layout *layout, struct hud_store *store, hud_handle section, float at);

/* The bar of a scroll at x, y, in logical units, in the last layout_arrange
   (architecture 7.10): the last listed whose bar is there, with over set,
   where nothing outside the scroll covers it. While a bar is pressed, as
   its state under HUD_KEY_BAR_STATE_X or HUD_KEY_BAR_STATE_Y says, that one
   wherever x, y is, with over set only if it is there. A scroll shows a bar
   along each axis as layout_arrange says, in its strip, as long as its
   view. node is HUD_NO_HANDLE if there is none. */
hud_bar layout_bar_at(const hud_layout *layout, float x, float y);

/* What a wheel at x, y, in logical units, moves along, in the last
   layout_arrange: the bar there, if layout_bar_at gives one with over set,
   or else the strip of a tabs node there that can move, where nothing
   outside the tabs node covers it, as a bar along x with over set. node
   is HUD_NO_HANDLE if there is neither. */
hud_bar layout_wheel_at(const hud_layout *layout, float x, float y);

/* Removes the user's size from the section, its open size for one that
   opens, and for a centre section the shares of all the centre sections of
   its dock. */
void layout_restore(const hud_layout *layout, struct hud_store *store, hud_handle section);

/* The sections that open, and the accordion items, in the last
   layout_arrange: their indices in its list, in order. */
const size_t *layout_openings(const hud_layout *layout, size_t *count);

/* Keeps how open a section or an accordion item showed before `open` may
   have changed from `was`, so the change can be animated: if it did, sets
   HUD_KEY_OPENING to 1 or 0, unless already set, as when it was still
   moving. Removes it from any other node. */
void layout_opened(struct hud_store *store, hud_handle section, bool was);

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
   it meets others, and for a panel, dock or scroll, its background, cutting
   itself and what is in it at its outline, and a scroll what is in it also
   short of its bars' strips, as a tabs node also cuts, with the
   background of its strip, and for an accordion item that opens or closes,
   the cut of what is in it. A section that opens is cut so whatever
   its type, and an overlay of another type that is raised to 8 casts that
   shadow. Its children are separate nodes and are
   not drawn here. Draws nothing for an index beyond the list. */
void layout_draw(const hud_layout *layout, const struct hud_store *store, const struct hud_style *style,
                 struct hud_paint *paint, size_t index);

/* Draws what goes above node `index` and everything before it: the
   highlight of a handle that is hovered or pressed, after the last node
   within its dock, so above both sides, and cut as the section is. The
   handle's state is any value under HUD_KEY_HANDLE_STATE. Before that, the
   ring of the node with the keyboard focus, after the last node within it,
   while the focus was last moved by a key, under HUD_KEY_FOCUS_KEYBOARD, and
   the window is active, under HUD_KEY_ACTIVE: around the node, or around
   its selected item, under HUD_KEY_SELECTED, if it has one, cut as the node
   it is around is. Before that, the thumbs of the
   bars of the scrolls whose last node is `index`, the innermost first,
   strongly while the bar's state has any value. */
void layout_draw_after(const hud_layout *layout, struct hud_paint *paint, size_t index);

#endif
