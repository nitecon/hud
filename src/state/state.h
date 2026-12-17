/* state: defines states and the transitions between them.

   This module remembers nothing. The caller keeps the current state, asks what
   an event leads to, and stores the answer itself. */
#ifndef HUD_STATE_H
#define HUD_STATE_H

#include "base.h"

typedef struct hud_machine hud_machine;

extern const hud_machine state_connection;
extern const hud_machine state_window;
extern const hud_machine state_widget;
extern const hud_machine state_drag;

/* For each machine: its states, then its events. State 0 is where it starts. */

enum { CONNECTION_WAITING, CONNECTION_READY, CONNECTION_CLOSING };
enum { CONNECTION_INITIALIZE, CONNECTION_CLOSE };

enum { WINDOW_OPENING, WINDOW_OPEN, WINDOW_CLOSE_REQUESTED, WINDOW_CLOSED };
enum { WINDOW_SHOWN, WINDOW_REQUEST_CLOSE, WINDOW_CLOSE };

enum { WIDGET_NORMAL, WIDGET_HOVERED, WIDGET_PRESSED, WIDGET_DISABLED };
enum {
    WIDGET_ENTER,
    WIDGET_LEAVE,
    WIDGET_PRESS,
    WIDGET_RELEASE, /* released over the widget */
    WIDGET_CANCEL,  /* released elsewhere, or the press was interrupted */
    WIDGET_DISABLE,
    WIDGET_ENABLE
};

/* A drag of a node with drag (architecture 7.9). */
enum { DRAG_IDLE, DRAG_PRESSED, DRAG_DRAGGING };
enum {
    DRAG_PRESS,   /* pressed on a node that can be dragged */
    DRAG_START,   /* moved far enough from the press */
    DRAG_RELEASE, /* the button went up: a click while pressed, a drop while dragging */
    DRAG_CANCEL   /* Escape, the press was interrupted, or the source is gone */
};

/* Returns true and sets *next if the event is allowed in this state. Otherwise
   returns false and leaves *next unchanged. */
bool state_next(const hud_machine *machine, int current, int event, int *next);

/* The name used in error messages, or "unknown". */
const char *state_name(const hud_machine *machine, int state);

#endif
