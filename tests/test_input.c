#include "input.h"
#include "state.h"
#include "store.h"
#include "test.h"

#define NONE HUD_NO_HANDLE
#define SAME(a, b) CHECK(hud_handle_equal(a, b))

enum { ROW = HUD_LAYOUT_TYPES, PANEL = HUD_LAYOUT_TYPES + 2, BUTTON = HUD_WIDGET_TYPES, BOX = HUD_PRIMITIVE_TYPES };

static hud_store *s;
static hud_placed placed[16];
static size_t count;

static hud_handle add(hud_handle parent, uint16_t type, float x, float y, float w, float h)
{
    hud_handle node = store_create(s, parent, NONE, type, HUD_STR(""));
    placed[count++] = (hud_placed){node, {x, y, w, h}, HUD_NO_CLIP};
    return node;
}

static int state_of(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_WIDGET_STATE);
    return value ? (int)value->as.number : WIDGET_NORMAL;
}

static hud_handle active; /* from the last event */

static int handle_state(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_HANDLE_STATE);
    return value ? (int)value->as.number : WIDGET_NORMAL;
}

/* With the handle of a section at x, y. */
static hud_handle event_at_handle(input_pointer kind, float x, float y, hud_handle handle)
{
    return input_pointer_event(s, placed, count, kind, x, y, handle, &active);
}

static hud_handle event(input_pointer kind, float x, float y)
{
    return event_at_handle(kind, x, y, NONE);
}

/* A window with a row holding buttons a and b. a holds a box, c is a button
   drawn over a's corner, and d is a box, not in any widget, drawn over b. */
static hud_handle window, row, a, a_box, b, c, d;

static void setup(void)
{
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    row = add(window, ROW, 0, 0, 200, 100);
    a = add(row, BUTTON, 0, 0, 40, 40);
    a_box = add(a, BOX, 5, 5, 10, 10);
    b = add(row, BUTTON, 50, 0, 40, 40);
    c = add(row, BUTTON, 30, 30, 20, 20);
    d = add(row, BOX, 80, 0, 10, 10);
}

static void test_hover(void)
{
    setup();
    SAME(event(INPUT_MOVE, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_HOVERED && state_of(b) == WIDGET_NORMAL);
    SAME(event(INPUT_MOVE, 55, 5), NONE);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(b) == WIDGET_HOVERED);
    event(INPUT_LEAVE, 0, 0);
    CHECK(state_of(b) == WIDGET_NORMAL);
    /* Edges: the right and bottom ones are outside. */
    event(INPUT_MOVE, 40, 0);
    CHECK(state_of(a) == WIDGET_NORMAL);
    event(INPUT_MOVE, 39.9f, 0);
    CHECK(state_of(a) == WIDGET_HOVERED);
    /* Over the row only. */
    event(INPUT_MOVE, 150, 50);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(row) == WIDGET_NORMAL);
    CHECK(!store_get(s, a, HUD_KEY_WIDGET_STATE)); /* normal is no value */
    store_free(s);
}

static void test_click(void)
{
    setup();
    /* Without a move first. */
    SAME(event(INPUT_PRESS, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_PRESSED);
    /* Moving off and back keeps the press. */
    event(INPUT_MOVE, 150, 50);
    CHECK(state_of(a) == WIDGET_PRESSED);
    event(INPUT_MOVE, 2, 2);
    SAME(event(INPUT_RELEASE, 2, 2), a);
    CHECK(state_of(a) == WIDGET_HOVERED);

    /* A press on a child goes to the widget it is in. */
    SAME(event(INPUT_PRESS, 6, 6), NONE);
    CHECK(state_of(a) == WIDGET_PRESSED);
    SAME(event(INPUT_RELEASE, 6, 6), a);

    /* A release with nothing pressed is not a click. */
    SAME(event(INPUT_RELEASE, 6, 6), NONE);
    store_free(s);
}

static void test_release_elsewhere(void)
{
    setup();
    event(INPUT_PRESS, 1, 1);
    SAME(event(INPUT_RELEASE, 150, 50), NONE);
    CHECK(state_of(a) == WIDGET_NORMAL);

    /* Released over another widget: neither is clicked. */
    event(INPUT_PRESS, 1, 1);
    event(INPUT_MOVE, 55, 5);
    CHECK(state_of(a) == WIDGET_PRESSED && state_of(b) == WIDGET_HOVERED);
    SAME(event(INPUT_RELEASE, 55, 5), NONE);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(b) == WIDGET_HOVERED);

    /* A press outside every widget does nothing. */
    SAME(event(INPUT_PRESS, 150, 50), NONE);
    SAME(event(INPUT_RELEASE, 150, 50), NONE);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(b) == WIDGET_NORMAL);
    store_free(s);
}

static void test_overlap(void)
{
    setup();
    /* c is after a in the list, so it is on top. */
    event(INPUT_PRESS, 35, 35);
    CHECK(state_of(c) == WIDGET_PRESSED && state_of(a) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 35, 35), c);

    /* d is on top of b and is in no widget, so b gets nothing. */
    SAME(event(INPUT_PRESS, 85, 5), NONE);
    SAME(event(INPUT_RELEASE, 85, 5), NONE);
    CHECK(state_of(b) == WIDGET_NORMAL && state_of(c) == WIDGET_NORMAL);
    store_free(s);
}

static void test_disabled(void)
{
    setup();
    store_set(s, a, HUD_KEY_DISABLED, hud_bool(true));
    event(INPUT_MOVE, 1, 1);
    CHECK(state_of(a) == WIDGET_DISABLED);
    event(INPUT_PRESS, 1, 1);
    CHECK(state_of(a) == WIDGET_DISABLED);
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_DISABLED);

    /* Enabled again, it works on the next event. */
    store_set(s, a, HUD_KEY_DISABLED, hud_bool(false));
    event(INPUT_MOVE, 1, 1);
    CHECK(state_of(a) == WIDGET_HOVERED);

    /* Disabled while pressed. */
    event(INPUT_PRESS, 1, 1);
    store_set(s, a, HUD_KEY_DISABLED, hud_bool(true));
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_DISABLED);
    store_set(s, a, HUD_KEY_DISABLED, hud_none());
    event(INPUT_LEAVE, 0, 0);
    CHECK(state_of(a) == WIDGET_NORMAL);
    store_free(s);
}

static void test_cancel(void)
{
    setup();
    event(INPUT_PRESS, 1, 1);
    SAME(event(INPUT_CANCEL, 0, 0), NONE);
    CHECK(state_of(a) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_HOVERED);

    /* Cancelling leaves hover alone. */
    event(INPUT_MOVE, 55, 5);
    event(INPUT_CANCEL, 0, 0);
    CHECK(state_of(b) == WIDGET_HOVERED);
    store_free(s);
}

static void test_deleted_while_pressed(void)
{
    setup();
    event(INPUT_PRESS, 1, 1);
    hud_handle old = a;
    CHECK(store_delete(s, a));

    /* A stale list does no harm. */
    SAME(event(INPUT_RELEASE, 1, 1), NONE);

    /* Replaced by a new button in the same place, which was never pressed. */
    event(INPUT_PRESS, 1, 1);
    count = 0;
    row = add(window, ROW, 0, 0, 200, 100);
    a = add(row, BUTTON, 0, 0, 40, 40);
    CHECK(!hud_handle_equal(a, old));
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    CHECK(state_of(a) == WIDGET_HOVERED);

    /* The pressed node's parent is deleted. */
    event(INPUT_PRESS, 1, 1);
    CHECK(store_delete(s, row));
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    SAME(event(INPUT_MOVE, 1, 1), NONE);
    store_free(s);
}

/* A panel at (0, 0), 40 x 40 with radius 10, cuts what is in it: a button
   filling it and more, and a button in a nested panel at (20, 0), 40 x 20,
   whose right half is outside the outer panel. */
static void test_cut_off(void)
{
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle panel = add(window, PANEL, 0, 0, 40, 40);
    store_set(s, panel, HUD_KEY_RADIUS, hud_number(10));
    hud_handle big = add(panel, BUTTON, -10, -10, 60, 60);
    placed[count - 1].clip = 0;
    hud_handle inner = add(panel, PANEL, 20, 0, 40, 20);
    placed[count - 1].clip = 0;
    hud_handle small = add(inner, BUTTON, 20, 0, 40, 20);
    placed[count - 1].clip = 2;

    /* Inside both outlines. */
    SAME(event(INPUT_PRESS, 10, 10), NONE);
    SAME(event(INPUT_RELEASE, 10, 10), big);
    SAME(event(INPUT_PRESS, 25, 10), NONE);
    SAME(event(INPUT_RELEASE, 25, 10), small);

    /* Beyond the outer panel's rectangle, and in its rounded corners. */
    SAME(event(INPUT_PRESS, 45, 10), NONE);
    SAME(event(INPUT_RELEASE, 45, 10), NONE);
    SAME(event(INPUT_PRESS, 1, 1), NONE);
    SAME(event(INPUT_RELEASE, 1, 1), NONE);
    SAME(event(INPUT_PRESS, 38, 38), NONE);
    SAME(event(INPUT_RELEASE, 38, 38), NONE);
    CHECK(state_of(big) == WIDGET_NORMAL);
    SAME(event(INPUT_PRESS, 3, 3), NONE); /* just within the curve */
    SAME(event(INPUT_RELEASE, 3, 3), big);

    /* In the outer panel's top right corner, the small button is cut off
       by it, though not by its own panel, so the big one is under the
       pointer there, and it too is cut off. */
    SAME(event(INPUT_PRESS, 39, 1), NONE);
    SAME(event(INPUT_RELEASE, 39, 1), NONE);
    SAME(event(INPUT_PRESS, 35, 5), NONE);
    SAME(event(INPUT_RELEASE, 35, 5), small);

    /* Without a radius, the corners count. */
    store_set(s, panel, HUD_KEY_RADIUS, hud_none());
    SAME(event(INPUT_PRESS, 1, 1), NONE);
    SAME(event(INPUT_RELEASE, 1, 1), big);
    SAME(event(INPUT_PRESS, 39, 1), NONE);
    SAME(event(INPUT_RELEASE, 39, 1), small);
    store_free(s);
}

static hud_handle hit(float x, float y, bool *drag)
{
    return input_hit(s, placed, count, x, y, drag);
}

/* A header that moves the window: a panel with drag_window, holding a heading
   with text, a row with a text node and a button, and a raised box from
   elsewhere drawn over part of it. */
static void test_hit(void)
{
    enum { TEXT = HUD_PRIMITIVE_TYPES + 1, HEADING = HUD_PRIMITIVE_TYPES + 2 };
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle header = add(window, PANEL, 0, 0, 200, 40);
    store_set(s, header, HUD_KEY_DRAG_WINDOW, hud_bool(true));
    hud_handle heading = add(header, HEADING, 0, 0, 60, 40);
    row = add(header, ROW, 60, 0, 140, 40);
    add(row, TEXT, 60, 10, 30, 20);
    b = add(row, BUTTON, 150, 0, 40, 40);
    add(b, TEXT, 160, 10, 20, 20);
    d = add(window, BOX, 100, 0, 30, 30);
    hud_handle body = add(window, PANEL, 0, 40, 200, 60);

    /* Through the heading's text, the row and its text, to the header. */
    drag = false;
    SAME(hit(10, 10, &drag), NONE);
    CHECK(drag);
    drag = false;
    SAME(hit(70, 20, &drag), NONE);
    CHECK(drag);
    drag = false;
    SAME(hit(95, 35, &drag), NONE);
    CHECK(drag);

    /* A heading can move the window on its own, in a header that does not. */
    store_set(s, header, HUD_KEY_DRAG_WINDOW, hud_bool(false));
    SAME(hit(10, 10, &drag), NONE);
    CHECK(!drag);
    store_set(s, heading, HUD_KEY_DRAG_WINDOW, hud_bool(true));
    SAME(hit(10, 10, &drag), NONE);
    CHECK(drag);
    SAME(hit(70, 20, &drag), NONE);
    CHECK(!drag);
    store_set(s, header, HUD_KEY_DRAG_WINDOW, hud_bool(true));

    /* A widget on it keeps its clicks, through its own children. */
    SAME(hit(155, 5, &drag), b);
    CHECK(!drag);
    SAME(hit(165, 15, &drag), b);
    CHECK(!drag);

    /* The box drawn over the header does not move the window, below it it does. */
    SAME(hit(110, 10, &drag), NONE);
    CHECK(!drag);
    SAME(hit(110, 35, &drag), NONE);
    CHECK(drag);

    /* The body, and nothing at all. */
    SAME(hit(50, 50, &drag), NONE);
    CHECK(!drag);
    store_set(s, body, HUD_KEY_DRAG_WINDOW, hud_bool(true));
    SAME(hit(50, 50, &drag), NONE);
    CHECK(drag);
    SAME(hit(250, 50, &drag), NONE);
    CHECK(!drag);

    /* Asking changes nothing. */
    CHECK(state_of(b) == WIDGET_NORMAL);
    store_free(s);
}

/* A panel with radius 10 that does not move the window cuts a child filling
   it that does. */
static void test_hit_cut_off(void)
{
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle outer = add(window, PANEL, 0, 0, 40, 40);
    store_set(s, outer, HUD_KEY_RADIUS, hud_number(10));
    hud_handle inner = add(outer, PANEL, 0, 0, 40, 40);
    placed[count - 1].clip = 0;
    store_set(s, inner, HUD_KEY_DRAG_WINDOW, hud_bool(true));

    SAME(hit(20, 20, &drag), NONE);
    CHECK(drag);
    SAME(hit(1, 1, &drag), NONE);
    CHECK(!drag);
    SAME(hit(39, 39, &drag), NONE);
    CHECK(!drag);
    SAME(hit(3, 3, &drag), NONE); /* just within the curve */
    CHECK(drag);
    store_free(s);
}

static void set_string(hud_handle node, uint16_t key, const char *data, size_t len)
{
    store_set(s, node, key, hud_string((hud_str){data, len}));
}

/* A list that takes cards, holding a card with a button and a box, a
   second card, and a box from elsewhere raised over part of the list. A
   panel cut off at the list's rounded corner takes cards too. */
static void test_drag_and_drop(void)
{
#define CARD HUD_STR("card")
#define FILES HUD_STR(HUD_KIND_FILES)
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle list = add(window, PANEL, 0, 0, 200, 100);
    hud_handle card = add(list, PANEL, 0, 0, 100, 50);
    hud_handle button = add(card, BUTTON, 10, 10, 30, 20);
    hud_handle inside = add(card, PANEL, 50, 10, 40, 30);
    hud_handle other = add(list, PANEL, 0, 50, 100, 50);
    hud_handle corner = add(list, PANEL, 150, 0, 50, 50);
    placed[count - 1].clip = 0;
    add(window, BOX, 120, 60, 40, 40);
    store_set(s, list, HUD_KEY_RADIUS, hud_number(20));
    set_string(card, HUD_KEY_DRAG, "card", 4);
    set_string(other, HUD_KEY_DRAG, "card", 4);
    set_string(list, HUD_KEY_DROP, "note\0card\0", 10);

    /* The source is the first with drag from the topmost node up, through a
       button, and none where there is none. */
    SAME(input_drag_source(s, placed, count, 20, 20), card);
    SAME(input_drag_source(s, placed, count, 60, 20), card);
    SAME(input_drag_source(s, placed, count, 50, 70), other);
    SAME(input_drag_source(s, placed, count, 150, 70), NONE);
    SAME(input_drag_source(s, placed, count, 300, 20), NONE);

    /* A button in a source still clicks, and a source is content in an
       area that moves the window. */
    SAME(hit(20, 20, &drag), button);
    CHECK(!drag);
    store_set(s, list, HUD_KEY_DRAG_WINDOW, hud_bool(true));
    SAME(hit(60, 20, &drag), NONE);
    CHECK(!drag);
    SAME(hit(150, 30, &drag), NONE);
    CHECK(drag);
    store_set(s, list, HUD_KEY_DRAG_WINDOW, hud_none());

    /* The target is the first from the topmost node up whose drop lists the
       kind, leaving out the source and what is in it. */
    SAME(input_drop_target(s, placed, count, 50, 70, CARD, card), list);
    SAME(input_drop_target(s, placed, count, 20, 20, CARD, card), list);
    SAME(input_drop_target(s, placed, count, 60, 20, CARD, card), list);
    set_string(inside, HUD_KEY_DROP, "card\0", 5);
    SAME(input_drop_target(s, placed, count, 60, 20, CARD, card), list);
    SAME(input_drop_target(s, placed, count, 60, 20, CARD, other), inside);
    set_string(card, HUD_KEY_DROP, "card\0", 5);
    SAME(input_drop_target(s, placed, count, 20, 20, CARD, card), list);
    SAME(input_drop_target(s, placed, count, 20, 20, CARD, other), card);

    /* A raised node over the list hides it, and where its rounded corner
       cuts off a node, the node is not there. */
    SAME(input_drop_target(s, placed, count, 130, 70, CARD, card), NONE);
    SAME(input_drop_target(s, placed, count, 110, 70, CARD, card), list);
    set_string(corner, HUD_KEY_DROP, "card\0", 5);
    SAME(input_drop_target(s, placed, count, 170, 20, CARD, card), corner);
    SAME(input_drop_target(s, placed, count, 198, 2, CARD, card), list); /* the panel is not there */;

    /* Another kind, no kind, an empty list, no list, and no pointer accept
       nothing. */
    SAME(input_drop_target(s, placed, count, 110, 20, HUD_STR("car"), other), NONE);
    SAME(input_drop_target(s, placed, count, 110, 20, HUD_STR("cards"), other), NONE);
    SAME(input_drop_target(s, placed, count, 110, 20, HUD_STR("ard"), other), NONE);
    SAME(input_drop_target(s, placed, count, 110, 20, (hud_str){"", 0}, other), NONE);
    SAME(input_drop_target(s, placed, count, 110, 20, CARD, other), list);
    set_string(list, HUD_KEY_DROP, "", 0);
    SAME(input_drop_target(s, placed, count, 110, 20, CARD, other), NONE);
    store_set(s, list, HUD_KEY_DROP, hud_none());
    SAME(input_drop_target(s, placed, count, 110, 20, CARD, other), NONE);
    SAME(input_drop_target(s, placed, count, 300, 20, CARD, other), NONE);

    /* Files from another program have no source, so nothing is left out,
       and only nodes that list their kind take them. */
    set_string(list, HUD_KEY_DROP, "card\0" HUD_KIND_FILES "\0", 15);
    SAME(input_drop_target(s, placed, count, 20, 20, FILES, NONE), list);
    SAME(input_drop_target(s, placed, count, 20, 20, CARD, NONE), card);
    set_string(card, HUD_KEY_DROP, HUD_KIND_FILES "\0", 10);
    SAME(input_drop_target(s, placed, count, 20, 20, FILES, NONE), card);
    SAME(input_drop_target(s, placed, count, 110, 20, FILES, NONE), list);
    SAME(input_drop_target(s, placed, count, 130, 70, FILES, NONE), NONE);
    store_free(s);
}

/* The row stands for a section whose handle lies over button a, and d for
   another. */
static void test_handle(void)
{
    setup();
    event(INPUT_MOVE, 1, 1);
    CHECK(state_of(a) == WIDGET_HOVERED);
    SAME(active, NONE);
    /* A handle wins over the widget beneath it. */
    event_at_handle(INPUT_MOVE, 1, 1, row);
    CHECK(handle_state(row) == WIDGET_HOVERED && state_of(a) == WIDGET_NORMAL);
    SAME(active, row);
    CHECK(handle_state(a) == WIDGET_NORMAL && state_of(row) == WIDGET_NORMAL);
    event_at_handle(INPUT_PRESS, 1, 1, row);
    CHECK(handle_state(row) == WIDGET_PRESSED && state_of(a) == WIDGET_NORMAL);
    SAME(active, row);
    /* While it is pressed, widgets and other handles do nothing. */
    event(INPUT_MOVE, 55, 5);
    CHECK(handle_state(row) == WIDGET_PRESSED && state_of(b) == WIDGET_NORMAL);
    event_at_handle(INPUT_MOVE, 55, 5, d);
    CHECK(handle_state(d) == WIDGET_NORMAL && handle_state(row) == WIDGET_PRESSED);
    SAME(active, row);
    /* Released over a button: no click, and the press ends. */
    SAME(event(INPUT_RELEASE, 55, 5), NONE);
    CHECK(handle_state(row) == WIDGET_NORMAL && state_of(b) == WIDGET_NORMAL);
    SAME(active, NONE);
    event(INPUT_MOVE, 55, 5);
    CHECK(state_of(b) == WIDGET_HOVERED);

    /* Released over the handle, it stays hovered, and the button beneath is
       not clicked. */
    event_at_handle(INPUT_PRESS, 1, 1, row);
    CHECK(state_of(b) == WIDGET_NORMAL);
    SAME(event_at_handle(INPUT_RELEASE, 1, 1, row), NONE);
    CHECK(handle_state(row) == WIDGET_HOVERED && state_of(a) == WIDGET_NORMAL);
    SAME(active, row);
    /* Losing the capture ends a press too. */
    event_at_handle(INPUT_PRESS, 1, 1, row);
    event(INPUT_CANCEL, 0, 0);
    CHECK(handle_state(row) == WIDGET_NORMAL);
    SAME(active, NONE);

    /* While a widget is pressed, a handle does nothing, and the widget is
       still clicked. */
    event(INPUT_PRESS, 1, 1);
    CHECK(state_of(a) == WIDGET_PRESSED);
    event_at_handle(INPUT_MOVE, 1, 1, row);
    CHECK(handle_state(row) == WIDGET_NORMAL && state_of(a) == WIDGET_PRESSED);
    SAME(active, NONE);
    SAME(event_at_handle(INPUT_RELEASE, 1, 1, row), a);
    /* Leaving the window leaves the handle. */
    event_at_handle(INPUT_MOVE, 1, 1, row);
    event(INPUT_LEAVE, 0, 0);
    CHECK(handle_state(row) == WIDGET_NORMAL);
    SAME(active, NONE);
    store_free(s);
}

int main(void)
{
    test_handle();
    test_hover();
    test_click();
    test_release_elsewhere();
    test_overlap();
    test_disabled();
    test_cancel();
    test_deleted_while_pressed();
    test_cut_off();
    test_hit();
    test_hit_cut_off();
    test_drag_and_drop();
    return 0;
}
