#include "input.h"
#include "state.h"
#include "store.h"
#include "test.h"

#define NONE HUD_NO_HANDLE
#define SAME(a, b) CHECK(hud_handle_equal(a, b))

enum { ROW = HUD_LAYOUT_TYPES, PANEL = HUD_LAYOUT_TYPES + 2, SCROLL = HUD_LAYOUT_TYPES + 5, BUTTON = HUD_WIDGET_TYPES,
       BOX = HUD_PRIMITIVE_TYPES };

static hud_store *s;
static hud_placed placed[16];
static size_t count;

static hud_handle add(hud_handle parent, uint16_t type, float x, float y, float w, float h)
{
    hud_handle node = store_create(s, parent, NONE, type, HUD_STR(""));
    placed[count++] = (hud_placed){node, {x, y, w, h}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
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
    return input_pointer_event(s, placed, count, kind, x, y, handle, (hud_bar){.node = NONE}, &active);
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
    placed[0].radius = 10; /* the panel's, as layout places it */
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
    placed[0].radius = 0;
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
    placed[0].radius = 10;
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
    placed[0].radius = 20;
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


/* Scrolling (architecture 7.10) */

static float at(hud_handle node, int axis)
{
    const hud_value *v = store_get(s, node, (uint16_t)(HUD_KEY_SCROLL_X + axis));
    return v ? (float)v->as.number : 0;
}

static const hud_bar no_bar = {.node = {0, 0}};

static bool wheel(float x, float y, float dx, float dy, hud_bar bar)
{
    return input_scroll(s, placed, count, x, y, dx, dy, bar);
}

/* An outer scroll, 100 by 100, that can move 40 along x and 50 along y,
   holding an inner one, 100 by 50 at its top, that can move 30 along y,
   and below that a box. The inner one holds a button that reaches below
   it, where it is cut off. */
static hud_handle outer, inner, below, cut;

static void setup_scrolls(void)
{
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    outer = add(window, SCROLL, 0, 0, 100, 100);
    placed[0].range[0] = 40;
    placed[0].range[1] = 50;
    inner = add(outer, SCROLL, 0, 0, 100, 50);
    placed[1].clip = 0;
    placed[1].range[1] = 30;
    cut = add(inner, BUTTON, 0, 20, 100, 60);
    placed[2].clip = 1;
    below = add(outer, BOX, 0, 50, 100, 50);
    placed[3].clip = 0;
}

/* The wheel moves the innermost scroll under the pointer that can still
   move that way, each axis on its own, then the next one out. */
static void test_wheel(void)
{
    setup_scrolls();
    CHECK(wheel(10, 10, 0, 20, no_bar) && at(inner, 1) == 20 && at(outer, 1) == 0);
    CHECK(wheel(10, 10, 0, 20, no_bar) && at(inner, 1) == 30 && at(outer, 1) == 0); /* to its end only */
    CHECK(wheel(10, 10, 0, 20, no_bar) && at(inner, 1) == 30 && at(outer, 1) == 20);
    CHECK(wheel(10, 10, 0, -5, no_bar) && at(inner, 1) == 25 && at(outer, 1) == 20);
    /* Along x only the outer one can move, at the same time as the inner
       one along y. */
    CHECK(wheel(10, 10, 15, 5, no_bar) && at(outer, 0) == 15 && at(inner, 1) == 30 && at(outer, 1) == 20);
    /* Below the inner one, only the outer one. */
    CHECK(wheel(10, 70, 0, 100, no_bar) && at(outer, 1) == 50 && at(inner, 1) == 30);
    /* At the ends nothing moves. */
    CHECK(!wheel(10, 10, 0, 10, no_bar));
    CHECK(wheel(10, 70, 100, 10, no_bar) && at(outer, 0) == 40 && !wheel(10, 70, 100, 10, no_bar));
    CHECK(!wheel(10, 10, 0, 0, no_bar));
    CHECK(wheel(10, 70, -100, -100, no_bar) && at(outer, 0) == 0 && at(outer, 1) == 0);
    CHECK(!wheel(10, 70, -1, -1, no_bar));
    /* Nothing under the pointer. */
    CHECK(!wheel(500, 10, 0, 10, no_bar));
    /* A position beyond the range, as the host may set, counts as the end. */
    store_set(s, inner, HUD_KEY_SCROLL_Y, hud_number(1000));
    CHECK(wheel(10, 10, 0, -10, no_bar) && at(inner, 1) == 20);
    /* Moving back to 0 keeps 0, so the change can be reported. */
    CHECK(wheel(10, 10, 0, -100, no_bar) && store_get(s, inner, HUD_KEY_SCROLL_Y)->as.number == 0);
    store_free(s);
}

/* What the inner scroll cuts off is not under the pointer: the wheel goes
   to what is there, and the button cannot be pressed there. */
static void test_wheel_cut_off(void)
{
    setup_scrolls();
    placed[3].rect = (hud_rect){0, 90, 100, 10};
    CHECK(wheel(10, 60, 0, 10, no_bar) && at(outer, 1) == 10 && at(inner, 1) == 0);
    SAME(event(INPUT_PRESS, 10, 60), NONE);
    CHECK(state_of(cut) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 10, 60), NONE);
    SAME(event(INPUT_PRESS, 10, 30), NONE);
    SAME(event(INPUT_RELEASE, 10, 30), cut);
    store_free(s);
}

/* Over a bar, the wheel moves that bar's scroll only, along the bar. */
static void test_wheel_on_bar(void)
{
    setup_scrolls();
    hud_bar across = {inner, 0, 2, 96, 2, 50, true}, down = {inner, 1, 2, 46, 2, 24, true};
    placed[1].range[0] = 20;
    CHECK(wheel(50, 45, 0, 10, across) && at(inner, 0) == 10 && at(inner, 1) == 0);
    CHECK(wheel(95, 10, 0, 10, down) && at(inner, 1) == 10 && at(inner, 0) == 10);
    /* Sideways already, it is applied as it is. */
    CHECK(wheel(95, 10, 5, 5, down) && at(inner, 0) == 15 && at(inner, 1) == 15);
    CHECK(wheel(50, 45, -5, 0, across) && at(inner, 0) == 10);
    /* At the end, nothing moves, and nothing passes outward. */
    CHECK(wheel(50, 45, 0, 100, across) && at(inner, 0) == 20);
    CHECK(!wheel(50, 45, 0, 10, across) && at(outer, 0) == 0 && at(outer, 1) == 0);
    CHECK(wheel(95, 10, 0, 100, down) && at(inner, 1) == 30);
    CHECK(!wheel(95, 10, 0, 10, down) && at(outer, 1) == 0);
    /* A bar the pointer is not on counts for nothing. */
    down.over = false;
    CHECK(wheel(10, 70, 0, 10, down) && at(outer, 1) == 10);
    store_free(s);
}

static int bar_state(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_BAR_STATE_Y);
    return value ? (int)value->as.number : WIDGET_NORMAL;
}

static hud_handle bar_event(input_pointer kind, float x, float y, hud_handle handle, hud_bar bar)
{
    return input_pointer_event(s, placed, count, kind, x, y, handle, bar, &active);
}

/* Dragging the thumb, pressing the rest of the bar, and how the bar,
   widgets and handles exclude each other. */
static void test_bar(void)
{
    setup_scrolls();
    /* The outer scroll's bar: its thumb is half the track. */
    hud_bar bar = {outer, 1, 2, 96, 2, 48, true}, away = bar;
    away.over = false;
    placed[0].range[1] = 100;
    /* The bar wins over the button beneath it. */
    bar_event(INPUT_MOVE, 95, 30, NONE, bar);
    CHECK(bar_state(outer) == WIDGET_HOVERED && state_of(cut) == WIDGET_NORMAL);
    bar_event(INPUT_MOVE, 50, 30, NONE, no_bar);
    CHECK(bar_state(outer) == WIDGET_NORMAL && state_of(cut) == WIDGET_HOVERED);

    /* Dragging the thumb moves the content in proportion. */
    bar_event(INPUT_PRESS, 95, 10, NONE, bar);
    CHECK(bar_state(outer) == WIDGET_PRESSED && store_get(s, outer, HUD_KEY_BAR_GRAB)->as.number == 8);
    CHECK(at(outer, 1) == 0 && state_of(cut) == WIDGET_NORMAL);
    bar_event(INPUT_MOVE, 50, 34, NONE, away);
    CHECK(at(outer, 1) == 50 && state_of(cut) == WIDGET_NORMAL); /* the button does nothing meanwhile */
    bar_event(INPUT_MOVE, 50, 500, below, away);
    CHECK(at(outer, 1) == 100 && handle_state(below) == WIDGET_NORMAL); /* nor does a handle */
    bar_event(INPUT_MOVE, 50, -500, NONE, away);
    CHECK(at(outer, 1) == 0);
    SAME(bar_event(INPUT_RELEASE, 50, 30, NONE, away), NONE);
    CHECK(bar_state(outer) == WIDGET_NORMAL && !store_get(s, outer, HUD_KEY_BAR_GRAB));
    /* A move after the release drags nothing. */
    bar_event(INPUT_MOVE, 95, 60, NONE, bar);
    CHECK(at(outer, 1) == 0 && bar_state(outer) == WIDGET_HOVERED);

    /* A press below the thumb moves one length down, once. */
    bar_event(INPUT_PRESS, 95, 80, NONE, bar);
    CHECK(at(outer, 1) == 100 && !store_get(s, outer, HUD_KEY_BAR_GRAB));
    bar_event(INPUT_MOVE, 95, 81, NONE, bar);
    CHECK(at(outer, 1) == 100);
    bar_event(INPUT_RELEASE, 95, 81, NONE, bar);
    CHECK(bar_state(outer) == WIDGET_HOVERED);
    /* And one above it, one length up. */
    bar.thumb = 50;
    bar_event(INPUT_PRESS, 95, 10, NONE, bar);
    CHECK(at(outer, 1) == 0);
    bar_event(INPUT_CANCEL, 0, 0, NONE, no_bar);
    CHECK(bar_state(outer) == WIDGET_NORMAL);
    bar.thumb = 2;

    /* A handle wins over a bar. */
    bar_event(INPUT_MOVE, 95, 10, below, bar);
    CHECK(handle_state(below) == WIDGET_HOVERED && bar_state(outer) == WIDGET_NORMAL);
    bar_event(INPUT_PRESS, 95, 10, below, bar);
    bar_event(INPUT_MOVE, 95, 12, NONE, bar);
    CHECK(handle_state(below) == WIDGET_PRESSED && bar_state(outer) == WIDGET_NORMAL);
    bar_event(INPUT_RELEASE, 95, 12, NONE, bar);
    /* While a widget is pressed, the bar does nothing. */
    bar_event(INPUT_PRESS, 50, 30, NONE, no_bar);
    CHECK(state_of(cut) == WIDGET_PRESSED);
    bar_event(INPUT_MOVE, 95, 30, NONE, bar);
    CHECK(bar_state(outer) == WIDGET_NORMAL && state_of(cut) == WIDGET_PRESSED);
    SAME(bar_event(INPUT_RELEASE, 50, 30, NONE, no_bar), cut);
    /* Leaving the window leaves the bar. */
    bar_event(INPUT_MOVE, 95, 30, NONE, bar);
    bar_event(INPUT_LEAVE, 0, 0, NONE, no_bar);
    CHECK(bar_state(outer) == WIDGET_NORMAL);
    store_free(s);
}

/* A scroll, 100 by 100, showing both bars, each with its strip of 10, so a
   view of 90 by 90, that can move 200 each way. It holds a button wider and
   taller than the view, which reaches under the strips, and a box at the
   view's bottom right. */
static void setup_strips(hud_handle *scroll, hud_handle *button, hud_handle *corner)
{
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    *scroll = add(window, SCROLL, 0, 0, 100, 100);
    placed[0].range[0] = placed[0].range[1] = 200;
    placed[0].strip[0] = placed[0].strip[1] = 10;
    *button = add(*scroll, BUTTON, 0, 0, 150, 150);
    placed[1].clip = 0;
    *corner = add(*scroll, BOX, 80, 80, 15, 15);
    placed[2].clip = 0;
}

/* A bar's strip is not the content's: what is under it there is not under
   the pointer. Paging, the thumb and showing a node go by the view. */
static void test_bar_strip(void)
{
    hud_handle scroll, button, corner;
    setup_strips(&scroll, &button, &corner);
    SAME(input_topmost(placed, count, 95, 50), scroll);
    SAME(input_topmost(placed, count, 50, 95), scroll);
    SAME(input_topmost(placed, count, 89, 89), corner);
    event(INPUT_PRESS, 95, 50);
    CHECK(state_of(button) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 95, 50), NONE);
    event(INPUT_PRESS, 50, 50);
    SAME(event(INPUT_RELEASE, 50, 50), button);

    /* The wheel moves it either way. */
    CHECK(wheel(50, 50, 0, 10, no_bar) && at(scroll, 1) == 10 && at(scroll, 0) == 0);
    CHECK(wheel(50, 50, 10, 0, no_bar) && at(scroll, 0) == 10 && at(scroll, 1) == 10);
    store_set(s, scroll, HUD_KEY_SCROLL_X, hud_number(0));
    store_set(s, scroll, HUD_KEY_SCROLL_Y, hud_number(0));

    /* A press on the bar beside the thumb moves one length of the view. */
    hud_bar down = {scroll, 1, 2, 86, 2, 86 * 90 / 290.0f, true}, across = down;
    across.axis = 0;
    bar_event(INPUT_PRESS, 95, 80, NONE, down);
    CHECK(at(scroll, 1) == 90);
    bar_event(INPUT_RELEASE, 95, 80, NONE, down);
    store_set(s, scroll, HUD_KEY_SCROLL_Y, hud_number(0));
    store_set(s, scroll, HUD_KEY_BAR_STATE_Y, hud_none());
    bar_event(INPUT_PRESS, 80, 95, NONE, across);
    CHECK(at(scroll, 0) == 90);
    bar_event(INPUT_RELEASE, 80, 95, NONE, across);
    store_set(s, scroll, HUD_KEY_SCROLL_X, hud_number(0));
    store_set(s, scroll, HUD_KEY_BAR_STATE_X, hud_none());
    /* Dragging the thumb half its room moves half the range. */
    bar_event(INPUT_PRESS, 95, 10, NONE, down);
    bar_event(INPUT_MOVE, 95, 10 + (86 - down.thumb_length) / 2, NONE, down);
    CHECK(at(scroll, 1) > 99.99f && at(scroll, 1) < 100.01f);
    bar_event(INPUT_RELEASE, 95, 10, NONE, down);
    store_set(s, scroll, HUD_KEY_SCROLL_Y, hud_number(0));

    /* The box is brought fully into the view, above the bottom bar and
       left of the right one. */
    input_show(s, placed, count, corner);
    CHECK(at(scroll, 0) == 5 && at(scroll, 1) == 5);
    store_free(s);
}

static hud_handle focus_of(void)
{
    const hud_value *value = store_get(s, window, HUD_KEY_FOCUS);
    return value && value->type == HUD_VALUE_HANDLE ? value->as.handle : NONE;
}

static bool by_keyboard(void)
{
    return store_get(s, window, HUD_KEY_FOCUS_KEYBOARD) != NULL;
}

static void focusable(hud_handle node)
{
    for (size_t i = 0; i < count; i++)
        if (hud_handle_equal(placed[i].node, node))
            placed[i].focusable = true;
}

/* Tab goes through the focusable nodes in the order of the tree, not of
   the placed list, around the window, and Shift+Tab the other way. */
static void test_tab(void)
{
    setup();
    /* None can have the focus: nothing changes. */
    CHECK(!input_tab(s, placed, count, window, false));
    CHECK(!store_get(s, window, HUD_KEY_FOCUS));
    focusable(a);
    focusable(b);
    focusable(c);
    /* c is placed before b, but comes after it in the tree. */
    placed[3].node = c;
    placed[4].node = b;
    hud_rect rect = placed[3].rect;
    placed[3].rect = placed[4].rect;
    placed[4].rect = rect;
    CHECK(input_tab(s, placed, count, window, false));
    SAME(focus_of(), a);
    CHECK(by_keyboard());
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), b));
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), c));
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), a)); /* around */
    CHECK(input_tab(s, placed, count, window, true) && hud_handle_equal(focus_of(), c));
    CHECK(input_tab(s, placed, count, window, true) && hud_handle_equal(focus_of(), b));
    /* From none, Shift+Tab goes to the last. */
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(NONE));
    CHECK(input_tab(s, placed, count, window, true) && hud_handle_equal(focus_of(), c));
    /* A node that is not focusable, as when disabled, is passed over. */
    placed[4].focusable = false;
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), a));
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), c));
    /* The only one keeps it; then none. */
    placed[1].focusable = false;
    CHECK(input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), c));
    placed[3].focusable = false;
    CHECK(!input_tab(s, placed, count, window, false) && hud_handle_equal(focus_of(), c));
    store_free(s);
}

/* A press gives the focus to the focusable node at or above the topmost
   node there, not by keyboard; a press on nothing focusable keeps it. */
static void test_press_focus(void)
{
    setup();
    focusable(a);
    focusable(b);
    CHECK(input_tab(s, placed, count, window, false) && by_keyboard());
    event(INPUT_PRESS, 55, 5);
    event(INPUT_RELEASE, 55, 5);
    SAME(focus_of(), b);
    CHECK(!by_keyboard());
    event(INPUT_PRESS, 6, 6); /* on a's box */
    event(INPUT_RELEASE, 6, 6);
    SAME(focus_of(), a);
    event(INPUT_PRESS, 150, 50); /* the row */
    event(INPUT_RELEASE, 150, 50);
    SAME(focus_of(), a);
    event(INPUT_PRESS, 35, 35); /* c, which cannot have the focus */
    event(INPUT_RELEASE, 35, 35);
    SAME(focus_of(), a);
    store_free(s);
}

/* Enter and Space click the focused widget, unless something is pressed. */
static void test_activate(void)
{
    setup();
    focusable(a);
    SAME(input_activate(s, placed, count, window), NONE);
    CHECK(input_tab(s, placed, count, window, false));
    SAME(input_activate(s, placed, count, window), a);
    event(INPUT_PRESS, 55, 5);
    SAME(input_activate(s, placed, count, window), NONE);
    event(INPUT_RELEASE, 55, 5);
    SAME(input_activate(s, placed, count, window), a);
    placed[1].focusable = false;
    SAME(input_activate(s, placed, count, window), NONE);
    /* A focusable node that is not a widget is not clicked. */
    placed[2].focusable = true;
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(a_box));
    SAME(input_activate(s, placed, count, window), NONE);
    store_free(s);
}

/* Tab moves the scrolls the node is in just enough that it shows. */
static void test_tab_shows(void)
{
    setup_scrolls();
    placed[2].focusable = true;
    /* cut, at 20 to 80, is taller than inner, 0 to 50: its start shows. */
    CHECK(input_tab(s, placed, count, window, false));
    CHECK(at(inner, 1) == 20 && at(outer, 1) == 0 && at(inner, 0) == 0);
    /* Far below: inner moves to its end, 30, then outer the rest. */
    store_set(s, inner, HUD_KEY_SCROLL_Y, hud_number(0));
    placed[2].rect = (hud_rect){0, 140, 100, 10};
    CHECK(input_tab(s, placed, count, window, false));
    CHECK(at(inner, 1) == 30 && at(outer, 1) == 20);
    /* Above, as when scrolled past: inner moves back; outer already shows it. */
    placed[2].rect = (hud_rect){0, -30, 100, 10};
    CHECK(input_tab(s, placed, count, window, true));
    CHECK(at(inner, 1) == 0 && at(outer, 1) == 20);
    /* Already showing: nothing moves. */
    placed[2].rect = (hud_rect){0, 10, 100, 10};
    CHECK(input_tab(s, placed, count, window, false));
    CHECK(at(inner, 1) == 0 && at(outer, 1) == 20);
    store_free(s);
}

/* tabs, as layout places them: the tabs node t, 200 by 100, whose strip can
   move 40, tab a's title at its left, 50 by 20, with a's page below it
   holding a button and a box, and tab b's title beside a's. */
static void test_tabs(void)
{
    enum { TABS = HUD_WIDGET_TYPES + 2, TAB };
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle t = add(window, TABS, 0, 0, 200, 100);
    placed[0].range[0] = 40;
    placed[0].focusable = true;
    a = add(t, TAB, 0, 0, 50, 20);
    hud_handle button = add(a, BUTTON, 10, 30, 50, 20);
    add(a, BOX, 10, 60, 50, 20);
    b = add(t, TAB, 50, 0, 50, 20);

    /* The page is not in the tab's title: a press there is on what is
       there, and only that. */
    SAME(hit(15, 35, &drag), button);
    SAME(hit(15, 65, &drag), NONE);
    event(INPUT_PRESS, 15, 65);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(t) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 15, 65), NONE);
    CHECK(hud_handle_equal(focus_of(), NONE));
    event(INPUT_PRESS, 15, 35);
    CHECK(state_of(button) == WIDGET_PRESSED && state_of(a) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 15, 35), button);

    /* A title is the tab; the rest of the strip, and of the page, is the
       tabs node, which then has the focus. */
    SAME(hit(10, 10, &drag), a);
    SAME(hit(60, 10, &drag), b);
    event(INPUT_PRESS, 60, 10);
    CHECK(state_of(b) == WIDGET_PRESSED);
    SAME(event(INPUT_RELEASE, 60, 10), b);
    CHECK(hud_handle_equal(focus_of(), t));
    SAME(hit(150, 10, &drag), t);
    SAME(hit(150, 60, &drag), t);
    /* A disabled tab does nothing. */
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));
    event(INPUT_PRESS, 60, 10);
    CHECK(state_of(b) == WIDGET_DISABLED);
    SAME(event(INPUT_RELEASE, 60, 10), NONE);

    /* The wheel moves the strip only over it, as layout_wheel_at says, and
       a vertical movement moves it along. */
    CHECK(!wheel(150, 10, 0, 10, no_bar) && !wheel(15, 65, 0, 10, no_bar) && at(t, 0) == 0);
    hud_bar strip = {.node = t, .axis = 0, .over = true};
    CHECK(wheel(150, 10, 0, 10, strip) && at(t, 0) == 10);
    CHECK(wheel(150, 10, 100, 0, strip) && at(t, 0) == 40 && !wheel(150, 10, 0, 10, strip));

    /* Keys go to the tabs node with the focus. */
    SAME(input_activate(s, placed, count, window), t);
    store_free(s);
}

/* input_show moves the scrolls a node is in just enough that it shows, as
   Tab does, without moving the focus, and nothing for a node not listed. */
static void test_show(void)
{
    setup_scrolls();
    input_show(s, placed, count, cut);
    CHECK(at(inner, 1) == 20 && at(outer, 1) == 0 && !store_get(s, window, HUD_KEY_FOCUS));
    input_show(s, placed, count, window);
    input_show(s, placed, count, NONE);
    CHECK(at(inner, 1) == 20 && at(outer, 1) == 0);
    store_free(s);
}

/* An accordion, as layout places it: 200 by 200, item a's title at its
   top, 200 by 30, with a's content below it, a button and a box, and item
   b's title below that. While a slides open or closed, its content is cut
   to a, so is not under the pointer outside a's title. */
static void test_accordion(void)
{
    enum { ACCORDION = HUD_WIDGET_TYPES + 4, FOLD };
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle accordion = add(window, ACCORDION, 0, 0, 200, 200);
    placed[0].focusable = true;
    a = add(accordion, FOLD, 0, 0, 200, 30);
    hud_handle button = add(a, BUTTON, 10, 40, 50, 20);
    add(a, BOX, 10, 70, 50, 20);
    b = add(accordion, FOLD, 0, 100, 200, 30);

    /* The content is not in the title, as a tab's page is not. */
    SAME(hit(15, 45, &drag), button);
    SAME(hit(15, 75, &drag), NONE);
    event(INPUT_PRESS, 15, 75);
    CHECK(state_of(a) == WIDGET_NORMAL && state_of(accordion) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 15, 75), NONE);
    SAME(hit(15, 10, &drag), a);
    SAME(hit(150, 110, &drag), b);
    event(INPUT_PRESS, 150, 110);
    SAME(event(INPUT_RELEASE, 150, 110), b);
    CHECK(hud_handle_equal(focus_of(), accordion));
    /* Below the items, the accordion. */
    SAME(hit(150, 150, &drag), accordion);
    /* Sliding: the content is cut to the item. */
    placed[2].clip = 1;
    placed[3].clip = 1;
    SAME(hit(15, 45, &drag), accordion);
    SAME(hit(15, 10, &drag), a);
    store_free(s);
}

/* A tree's rows: a row in another is not in its rect, so what is in it
   goes to it, not the outer row, and a button in a row is a widget of its
   own. A press on a row gives the focus to the tree, and a disabled row is
   not clicked. */
static void test_tree(void)
{
    enum { TREE = HUD_WIDGET_TYPES + 6, TREE_ITEM };
    bool drag;
    s = store_new();
    count = 0;
    window = store_create(s, NONE, NONE, HUD_WINDOW_TYPE, HUD_STR("main"));
    hud_handle tree = add(window, TREE, 0, 0, 200, 200);
    placed[0].focusable = true;
    a = add(tree, TREE_ITEM, 0, 0, 200, 24);
    hud_handle text = add(a, BOX, 30, 4, 40, 16);
    hud_handle nested = add(a, TREE_ITEM, 0, 24, 200, 24);
    hud_handle button = add(nested, BUTTON, 140, 26, 50, 20);
    b = add(tree, TREE_ITEM, 0, 48, 200, 24);
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));

    SAME(hit(35, 10, &drag), a);
    SAME(input_topmost(placed, count, 35, 10), text);
    SAME(hit(35, 30, &drag), nested);
    SAME(hit(150, 30, &drag), button);
    SAME(hit(150, 60, &drag), b);
    SAME(hit(150, 100, &drag), tree);
    event(INPUT_PRESS, 35, 30);
    CHECK(state_of(nested) == WIDGET_PRESSED && state_of(a) == WIDGET_NORMAL);
    SAME(event(INPUT_RELEASE, 35, 30), nested);
    CHECK(hud_handle_equal(focus_of(), tree));
    event(INPUT_PRESS, 150, 30);
    SAME(event(INPUT_RELEASE, 150, 30), button);
    event(INPUT_PRESS, 150, 60);
    SAME(event(INPUT_RELEASE, 150, 60), NONE);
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
    test_wheel();
    test_wheel_cut_off();
    test_wheel_on_bar();
    test_bar();
    test_bar_strip();
    test_tab();
    test_press_focus();
    test_activate();
    test_tab_shows();
    test_tabs();
    test_show();
    test_accordion();
    test_tree();
    return 0;
}
