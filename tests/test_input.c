#include "input.h"
#include "state.h"
#include "store.h"
#include "test.h"

#define NONE HUD_NO_HANDLE
#define SAME(a, b) CHECK(hud_handle_equal(a, b))

enum { ROW = HUD_LAYOUT_TYPES, BUTTON = HUD_WIDGET_TYPES, BOX = HUD_PRIMITIVE_TYPES };

static hud_store *s;
static hud_placed placed[8];
static size_t count;

static hud_handle add(hud_handle parent, uint16_t type, float x, float y, float w, float h)
{
    hud_handle node = store_create(s, parent, NONE, type, HUD_STR(""));
    placed[count++] = (hud_placed){node, {x, y, w, h}};
    return node;
}

static int state_of(hud_handle node)
{
    const hud_value *value = store_get(s, node, HUD_KEY_WIDGET_STATE);
    return value ? (int)value->as.number : WIDGET_NORMAL;
}

static hud_handle event(input_pointer kind, float x, float y)
{
    return input_pointer_event(s, placed, count, kind, x, y);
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

int main(void)
{
    test_hover();
    test_click();
    test_release_elsewhere();
    test_overlap();
    test_disabled();
    test_cancel();
    test_deleted_while_pressed();
    return 0;
}
