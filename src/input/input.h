/* input: works out which node a pointer or key event affects, and how.

   Each widget's state, from the state_widget machine, is kept on its node in
   the store under HUD_KEY_WIDGET_STATE, and each section handle's under
   HUD_KEY_HANDLE_STATE, and each scroll bar's under HUD_KEY_BAR_STATE_X or
   HUD_KEY_BAR_STATE_Y; no value means normal. A window's keyboard focus
   (architecture 8.3) is kept on it under HUD_KEY_FOCUS, as a handle, and
   whether a key last moved it under HUD_KEY_FOCUS_KEYBOARD. Which nodes can
   have it is in the placed list. This module keeps nothing itself. */
#ifndef HUD_INPUT_H
#define HUD_INPUT_H

#include "base.h"

struct hud_store;

typedef enum {
    INPUT_MOVE,    /* the pointer moved to x, y */
    INPUT_LEAVE,   /* the pointer left the window */
    INPUT_PRESS,   /* the primary button went down at x, y */
    INPUT_RELEASE, /* the primary button went up at x, y */
    INPUT_CANCEL   /* the press was interrupted, as when the pointer capture is lost */
} input_pointer;

/* Applies a pointer event at x, y, in logical units, to the widgets and
   section handles in the placed list of one window, from layout_arrange.
   handle is the section whose handle is at x, y, from layout_handle_at, or
   HUD_NO_HANDLE; it wins over the widgets beneath it. Otherwise the event
   goes to the topmost node under the pointer, the last in the list, then up
   to the nearest widget containing it, going up only while the pointer is
   within the parent's own rectangle: so a press on a tab's page, which is
   outside its title, is not on the tab, nor on anything above it. What a
   cutting ancestor cuts off, at its rectangle and the radius it was placed
   with, and a scroll also at its view, short of its bars' strips, is not
   under the pointer. Disabled widgets do nothing. While a handle is pressed widgets do
   nothing, and while a widget is pressed handles do nothing.

   bar is the scroll bar from layout_bar_at (architecture 7.10). Where the
   pointer is on it, it wins over the widgets beneath it, and a handle wins
   over it. A bar's state, from the same machine, is kept on its scroll.
   While a bar is pressed, widgets and handles do nothing, and the reverse.
   A press on its thumb grabs it, keeping where under HUD_KEY_BAR_GRAB, and
   moving the pointer then moves the scroll's position, under
   HUD_KEY_SCROLL_X or HUD_KEY_SCROLL_Y, in proportion. A press elsewhere on
   the bar moves the position once by the length of the scroll's view
   towards the pointer. Positions stay within the placed range.

   A handle's state, from the same machine, is kept on its section under
   HUD_KEY_HANDLE_STATE. Sets *active to the section whose handle is hovered
   or pressed after the event, or HUD_NO_HANDLE. Returns the widget that was
   clicked, pressed and released over, or HUD_NO_HANDLE.

   A press that goes to neither a handle nor a bar, while nothing is
   pressed, gives the focus to the nearest focusable node at or above the
   topmost node at x, y, as not moved by a key. A press with none there
   leaves the focus alone. */
hud_handle input_pointer_event(struct hud_store *store, const hud_placed *placed, size_t count,
                               input_pointer event, float x, float y, hud_handle handle, hud_bar bar,
                               hud_handle *active);

/* The topmost node at x, y, by the rule input_pointer_event uses, or
   HUD_NO_HANDLE. */
hud_handle input_topmost(const hud_placed *placed, size_t count, float x, float y);

/* Moves the window's focus as Tab does, or Shift+Tab if back: to the next
   focusable node of the placed list, or the one before, in the order of the
   tree after or before the focus, around the window, or from none to the
   first or the last. It counts as moved by a key. The scrolls it is in then
   move, the innermost first, just enough that it shows. Returns false,
   changing nothing, if no node can have the focus. */
bool input_tab(struct hud_store *store, const hud_placed *placed, size_t count, hud_handle window, bool back);

/* Moves the scrolls the node is in, the innermost first, just enough that
   it shows in the view of each, short of its bars, as input_tab does. Nothing for a node not in the
   placed list. */
void input_show(struct hud_store *store, const hud_placed *placed, size_t count, hud_handle node);

/* What Enter or Space does, or a key that moves a selection: the widget with
   the window's focus, which is then clicked, or has its selection moved,
   unless something is pressed. Otherwise HUD_NO_HANDLE. Changes nothing. */
hud_handle input_activate(const struct hud_store *store, const hud_placed *placed, size_t count,
                          hud_handle window);

/* Applies a wheel or trackpad movement at x, y by dx, dy, in logical units,
   positive towards later content (architecture 7.10). Along each axis on
   its own, it moves the innermost scroll at x, y, from the topmost node
   there upwards, whose position can still move that way, and only that
   one, within its placed range, passing over widgets. Over a bar, from
   layout_wheel_at with over set, which may be a tabs node's strip, it moves
   that bar's node only, and a vertical movement moves it along a bar along
   x. Returns true if anything moved. */
bool input_scroll(struct hud_store *store, const hud_placed *placed, size_t count, float x, float y, float dx,
                  float dy, hud_bar bar);

/* What is at x, y, by the rule input_pointer_event uses: from the topmost
   node there upwards, the first that is a widget, can be dragged, or has
   drag_window true. Returns that widget, or HUD_NO_HANDLE, and sets *drag if
   it is a node that moves the window. Changes nothing. */
hud_handle input_hit(const struct hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                     bool *drag);

/* Drag and drop (architecture 7.9), by the same rule for what is at x, y.
   Neither changes anything. */

/* What a press at x, y would drag: from the topmost node there upwards, the
   first with drag. HUD_NO_HANDLE if there is none. */
hud_handle input_drag_source(const struct hud_store *store, const hud_placed *placed, size_t count, float x,
                             float y);

/* Where something of the kind, dragged to x, y, would be dropped: from the
   topmost node there upwards, the first whose drop lists the kind, leaving
   out the source and everything in it. The source is HUD_NO_HANDLE for
   files from another program. HUD_NO_HANDLE if there is none. */
hud_handle input_drop_target(const struct hud_store *store, const hud_placed *placed, size_t count, float x,
                             float y, hud_str kind, hud_handle source);

#endif
