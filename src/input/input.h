/* input: works out which node a pointer event affects, and how.

   Each widget's state, from the state_widget machine, is kept on its node in
   the store under HUD_KEY_WIDGET_STATE, and each section handle's under
   HUD_KEY_HANDLE_STATE; no value means normal. This module keeps nothing
   itself. */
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
   to the nearest widget containing it. What a cutting ancestor cuts off, at
   its rectangle and rounded corners, is not under the pointer. Disabled
   widgets do nothing. While a handle is pressed widgets do nothing, and
   while a widget is pressed handles do nothing.

   A handle's state, from the same machine, is kept on its section under
   HUD_KEY_HANDLE_STATE. Sets *active to the section whose handle is hovered
   or pressed after the event, or HUD_NO_HANDLE. Returns the widget that was
   clicked, pressed and released over, or HUD_NO_HANDLE. */
hud_handle input_pointer_event(struct hud_store *store, const hud_placed *placed, size_t count,
                               input_pointer event, float x, float y, hud_handle handle, hud_handle *active);

/* What is at x, y, by the rule input_pointer_event uses: from the topmost
   node there upwards, the first that is a widget or has drag_window true.
   Returns that widget, or HUD_NO_HANDLE, and sets *drag if it is a node that
   moves the window. Changes nothing. */
hud_handle input_hit(const struct hud_store *store, const hud_placed *placed, size_t count, float x, float y,
                     bool *drag);

#endif
