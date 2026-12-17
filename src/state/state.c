#include "state.h"

typedef struct {
    int from, event, to;
} transition;

struct hud_machine {
    const char *const *names;
    size_t name_count;
    const transition *transitions;
    size_t transition_count;
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define MACHINE(names, transitions) \
    {names, COUNT(names), transitions, COUNT(transitions)}

static const char *const connection_names[] = {
    [CONNECTION_WAITING] = "waiting for hud.initialize",
    [CONNECTION_READY] = "ready",
    [CONNECTION_CLOSING] = "closing",
};

static const transition connection_transitions[] = {
    {CONNECTION_WAITING, CONNECTION_INITIALIZE, CONNECTION_READY},
    {CONNECTION_WAITING, CONNECTION_CLOSE, CONNECTION_CLOSING},
    {CONNECTION_READY, CONNECTION_CLOSE, CONNECTION_CLOSING},
};

static const char *const window_names[] = {
    [WINDOW_OPENING] = "opening",
    [WINDOW_OPEN] = "open",
    [WINDOW_CLOSE_REQUESTED] = "close requested",
    [WINDOW_CLOSED] = "closed",
};

static const transition window_transitions[] = {
    {WINDOW_OPENING, WINDOW_SHOWN, WINDOW_OPEN},
    {WINDOW_OPENING, WINDOW_CLOSE, WINDOW_CLOSED},
    {WINDOW_OPEN, WINDOW_REQUEST_CLOSE, WINDOW_CLOSE_REQUESTED},
    {WINDOW_OPEN, WINDOW_CLOSE, WINDOW_CLOSED},
    /* The host may ignore a request, so the user can ask again. */
    {WINDOW_CLOSE_REQUESTED, WINDOW_REQUEST_CLOSE, WINDOW_CLOSE_REQUESTED},
    {WINDOW_CLOSE_REQUESTED, WINDOW_CLOSE, WINDOW_CLOSED},
};

static const char *const widget_names[] = {
    [WIDGET_NORMAL] = "normal",
    [WIDGET_HOVERED] = "hovered",
    [WIDGET_PRESSED] = "pressed",
    [WIDGET_DISABLED] = "disabled",
};

static const transition widget_transitions[] = {
    {WIDGET_NORMAL, WIDGET_ENTER, WIDGET_HOVERED},
    {WIDGET_NORMAL, WIDGET_PRESS, WIDGET_PRESSED}, /* keyboard or touch */
    {WIDGET_NORMAL, WIDGET_DISABLE, WIDGET_DISABLED},
    {WIDGET_HOVERED, WIDGET_LEAVE, WIDGET_NORMAL},
    {WIDGET_HOVERED, WIDGET_PRESS, WIDGET_PRESSED},
    {WIDGET_HOVERED, WIDGET_DISABLE, WIDGET_DISABLED},
    {WIDGET_PRESSED, WIDGET_RELEASE, WIDGET_HOVERED},
    {WIDGET_PRESSED, WIDGET_CANCEL, WIDGET_NORMAL},
    {WIDGET_PRESSED, WIDGET_DISABLE, WIDGET_DISABLED},
    {WIDGET_DISABLED, WIDGET_ENABLE, WIDGET_NORMAL},
};

static const char *const drag_names[] = {
    [DRAG_IDLE] = "idle",
    [DRAG_PRESSED] = "pressed",
    [DRAG_DRAGGING] = "dragging",
};

static const transition drag_transitions[] = {
    {DRAG_IDLE, DRAG_PRESS, DRAG_PRESSED},
    {DRAG_PRESSED, DRAG_START, DRAG_DRAGGING},
    {DRAG_PRESSED, DRAG_RELEASE, DRAG_IDLE},
    {DRAG_PRESSED, DRAG_CANCEL, DRAG_IDLE},
    {DRAG_DRAGGING, DRAG_RELEASE, DRAG_IDLE},
    {DRAG_DRAGGING, DRAG_CANCEL, DRAG_IDLE},
};

const hud_machine state_connection = MACHINE(connection_names, connection_transitions);
const hud_machine state_window = MACHINE(window_names, window_transitions);
const hud_machine state_widget = MACHINE(widget_names, widget_transitions);
const hud_machine state_drag = MACHINE(drag_names, drag_transitions);

bool state_next(const hud_machine *machine, int current, int event, int *next)
{
    for (size_t i = 0; i < machine->transition_count; i++) {
        const transition *t = &machine->transitions[i];
        if (t->from == current && t->event == event) {
            *next = t->to;
            return true;
        }
    }
    return false;
}

const char *state_name(const hud_machine *machine, int state)
{
    if (state < 0 || (size_t)state >= machine->name_count)
        return "unknown";
    return machine->names[state];
}
