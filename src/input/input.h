/* input: works out which node a pointer event affects, and how.

   Each widget's state, from the state_widget machine, is kept on its node in
   the store under HUD_KEY_WIDGET_STATE; no value means normal. This module
   keeps nothing itself. */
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

/* Applies a pointer event at x, y, in logical units, to the widgets in the
   placed list of one window, from layout_arrange. The event goes to the
   topmost node under the pointer, the last in the list, then up to the
   nearest widget containing it. What a cutting ancestor cuts off, at its
   rectangle and rounded corners, is not under the pointer. Disabled
   widgets do nothing. Returns the
   widget that was clicked, pressed and released over, or HUD_NO_HANDLE. */
hud_handle input_pointer_event(struct hud_store *store, const hud_placed *placed, size_t count,
                               input_pointer event, float x, float y);

#endif
