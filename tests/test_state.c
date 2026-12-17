#include "state.h"
#include "test.h"

#include <string.h>

#define ALLOWED(machine, from, event, to) \
    CHECK(state_next(&machine, from, event, &next) && next == (to))

#define REFUSED(machine, from, event)                     \
    do {                                                  \
        next = -1;                                        \
        CHECK(!state_next(&machine, from, event, &next)); \
        CHECK(next == -1);                                \
    } while (0)

int main(void)
{
    int next;

    ALLOWED(state_connection, CONNECTION_WAITING, CONNECTION_INITIALIZE, CONNECTION_READY);
    ALLOWED(state_connection, CONNECTION_READY, CONNECTION_CLOSE, CONNECTION_CLOSING);
    REFUSED(state_connection, CONNECTION_READY, CONNECTION_INITIALIZE);
    REFUSED(state_connection, CONNECTION_CLOSING, CONNECTION_INITIALIZE);

    ALLOWED(state_window, WINDOW_OPENING, WINDOW_SHOWN, WINDOW_OPEN);
    ALLOWED(state_window, WINDOW_OPEN, WINDOW_REQUEST_CLOSE, WINDOW_CLOSE_REQUESTED);
    ALLOWED(state_window, WINDOW_CLOSE_REQUESTED, WINDOW_REQUEST_CLOSE, WINDOW_CLOSE_REQUESTED);
    ALLOWED(state_window, WINDOW_CLOSE_REQUESTED, WINDOW_CLOSE, WINDOW_CLOSED);
    REFUSED(state_window, WINDOW_OPENING, WINDOW_REQUEST_CLOSE);
    REFUSED(state_window, WINDOW_CLOSED, WINDOW_CLOSE);

    ALLOWED(state_widget, WIDGET_NORMAL, WIDGET_ENTER, WIDGET_HOVERED);
    ALLOWED(state_widget, WIDGET_HOVERED, WIDGET_PRESS, WIDGET_PRESSED);
    ALLOWED(state_widget, WIDGET_PRESSED, WIDGET_RELEASE, WIDGET_HOVERED);
    ALLOWED(state_widget, WIDGET_PRESSED, WIDGET_CANCEL, WIDGET_NORMAL);
    ALLOWED(state_widget, WIDGET_PRESSED, WIDGET_DISABLE, WIDGET_DISABLED);
    ALLOWED(state_widget, WIDGET_DISABLED, WIDGET_ENABLE, WIDGET_NORMAL);
    REFUSED(state_widget, WIDGET_DISABLED, WIDGET_PRESS);
    REFUSED(state_widget, WIDGET_DISABLED, WIDGET_ENTER);
    REFUSED(state_widget, WIDGET_NORMAL, WIDGET_RELEASE);

    ALLOWED(state_drag, DRAG_IDLE, DRAG_PRESS, DRAG_PRESSED);
    ALLOWED(state_drag, DRAG_PRESSED, DRAG_START, DRAG_DRAGGING);
    ALLOWED(state_drag, DRAG_PRESSED, DRAG_RELEASE, DRAG_IDLE);
    ALLOWED(state_drag, DRAG_PRESSED, DRAG_CANCEL, DRAG_IDLE);
    ALLOWED(state_drag, DRAG_DRAGGING, DRAG_RELEASE, DRAG_IDLE);
    ALLOWED(state_drag, DRAG_DRAGGING, DRAG_CANCEL, DRAG_IDLE);
    REFUSED(state_drag, DRAG_IDLE, DRAG_START);
    REFUSED(state_drag, DRAG_IDLE, DRAG_RELEASE);
    REFUSED(state_drag, DRAG_IDLE, DRAG_CANCEL);
    REFUSED(state_drag, DRAG_DRAGGING, DRAG_PRESS);
    REFUSED(state_drag, DRAG_DRAGGING, DRAG_START);
    CHECK(strcmp(state_name(&state_drag, DRAG_DRAGGING), "dragging") == 0);

    CHECK(strcmp(state_name(&state_window, WINDOW_CLOSE_REQUESTED), "close requested") == 0);
    CHECK(strcmp(state_name(&state_window, 99), "unknown") == 0);
    CHECK(strcmp(state_name(&state_window, -1), "unknown") == 0);
    return 0;
}
