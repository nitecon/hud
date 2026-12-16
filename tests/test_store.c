#include "store.h"
#include "test.h"

#define NONE HUD_NO_HANDLE
#define SAME(a, b) CHECK(hud_handle_equal(a, b))

enum { WINDOW = 1, ROW, TEXT };
enum { KEY_TEXT = 1, KEY_WIDTH, KEY_CHECKED };

static void test_create_and_read(void)
{
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle a = store_create(s, window, NONE, ROW, HUD_STR("a"));
    hud_handle c = store_create(s, window, NONE, TEXT, HUD_STR(""));
    hud_handle b = store_create(s, window, c, TEXT, HUD_STR("b"));

    CHECK(store_exists(s, window) && store_type(s, b) == TEXT);
    CHECK(hud_str_equal(store_id(s, a), HUD_STR("a")));
    SAME(store_first_child(s, window), a);
    SAME(store_next_sibling(s, a), b);
    SAME(store_next_sibling(s, b), c);
    SAME(store_next_sibling(s, c), NONE);
    SAME(store_parent(s, c), window);
    SAME(store_parent(s, window), NONE);
    SAME(store_root(s, c), window);

    SAME(store_find(s, NONE, HUD_STR("main")), window);
    SAME(store_find(s, window, HUD_STR("b")), b);
    SAME(store_find(s, window, HUD_STR("missing")), NONE);
    SAME(store_find(s, window, HUD_STR("")), NONE);
    SAME(store_find(s, a, HUD_STR("b")), NONE); /* not a root */

    /* Taken ID, and a sibling that belongs to another parent. */
    SAME(store_create(s, a, NONE, TEXT, HUD_STR("b")), NONE);
    SAME(store_create(s, a, b, TEXT, HUD_STR("x")), NONE);

    /* Another window may reuse IDs. */
    hud_handle other = store_create(s, NONE, NONE, WINDOW, HUD_STR("other"));
    hud_handle other_b = store_create(s, other, NONE, TEXT, HUD_STR("b"));
    CHECK(store_exists(s, other_b));
    SAME(store_find(s, window, HUD_STR("b")), b);
    SAME(store_find(s, other, HUD_STR("b")), other_b);
    store_free(s);
}

static void test_values_and_revisions(void)
{
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle n = store_create(s, window, NONE, TEXT, HUD_STR("name"));
    uint64_t start = store_revision(s, window);

    CHECK(store_get(s, n, KEY_TEXT) == NULL);
    CHECK(store_value_revision(s, n, KEY_TEXT) == 0);

    char text[] = "Ann";
    CHECK(store_set(s, n, KEY_TEXT, hud_string((hud_str){text, 3})));
    text[0] = 'X'; /* the store has its own copy */
    CHECK(hud_value_equal(*store_get(s, n, KEY_TEXT), hud_string(HUD_STR("Ann"))));
    CHECK(store_revision(s, n) == start + 1);

    CHECK(store_set(s, n, KEY_WIDTH, hud_number(20)));
    CHECK(store_value_revision(s, n, KEY_TEXT) == start + 1);
    CHECK(store_value_revision(s, n, KEY_WIDTH) == start + 2);

    /* An equal value is not a change. */
    CHECK(store_set(s, n, KEY_WIDTH, hud_number(20)));
    CHECK(store_set(s, n, KEY_CHECKED, hud_none()));
    CHECK(store_revision(s, window) == start + 2);

    /* A value may be replaced with part of itself. */
    hud_str old = store_get(s, n, KEY_TEXT)->as.string;
    CHECK(store_set(s, n, KEY_TEXT, hud_string((hud_str){old.data + 1, 2})));
    CHECK(hud_value_equal(*store_get(s, n, KEY_TEXT), hud_string(HUD_STR("nn"))));

    CHECK(store_set(s, n, KEY_TEXT, hud_none()));
    CHECK(store_get(s, n, KEY_TEXT) == NULL);
    CHECK(store_get(s, n, KEY_WIDTH)->as.number == 20);

    /* Windows have separate revisions. */
    uint64_t before = store_revision(s, window);
    hud_handle other = store_create(s, NONE, NONE, WINDOW, HUD_STR("other"));
    CHECK(store_set(s, other, KEY_WIDTH, hud_number(1)));
    CHECK(store_revision(s, window) == before);
    store_free(s);
}

static void test_move(void)
{
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle a = store_create(s, window, NONE, ROW, HUD_STR("a"));
    hud_handle b = store_create(s, window, NONE, ROW, HUD_STR("b"));
    hud_handle child = store_create(s, a, NONE, TEXT, HUD_STR("child"));
    hud_handle other = store_create(s, NONE, NONE, WINDOW, HUD_STR("other"));

    CHECK(store_move(s, b, window, a));
    SAME(store_first_child(s, window), b);
    SAME(store_next_sibling(s, b), a);
    SAME(store_next_sibling(s, a), NONE);

    CHECK(store_move(s, b, a, NONE));
    SAME(store_first_child(s, window), a);
    SAME(store_next_sibling(s, child), b);
    SAME(store_find(s, window, HUD_STR("b")), b);

    uint64_t revision = store_revision(s, window);
    CHECK(!store_move(s, a, a, NONE));
    CHECK(!store_move(s, a, child, NONE));
    CHECK(!store_move(s, b, a, b));
    CHECK(!store_move(s, b, other, NONE));
    CHECK(!store_move(s, window, a, NONE));
    CHECK(store_revision(s, window) == revision);
    store_free(s);
}

static void test_delete(void)
{
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle row = store_create(s, window, NONE, ROW, HUD_STR("row"));
    hud_handle child = store_create(s, row, NONE, TEXT, HUD_STR("child"));
    hud_handle last = store_create(s, window, NONE, TEXT, HUD_STR("last"));
    CHECK(store_set(s, child, KEY_TEXT, hud_string(HUD_STR("hello"))));

    CHECK(store_delete(s, row));
    CHECK(!store_exists(s, row) && !store_exists(s, child));
    SAME(store_first_child(s, window), last);
    SAME(store_find(s, window, HUD_STR("child")), NONE);

    /* The space is reused, but old handles stay invalid. */
    hud_handle reused = store_create(s, window, NONE, TEXT, HUD_STR("child"));
    CHECK(reused.index == row.index || reused.index == child.index);
    CHECK(store_get(s, reused, KEY_TEXT) == NULL);
    CHECK(!store_exists(s, row) && !store_exists(s, child));
    CHECK(!store_set(s, child, KEY_TEXT, hud_bool(true)));
    CHECK(store_get(s, child, KEY_TEXT) == NULL && store_type(s, child) == 0);
    SAME(store_create(s, child, NONE, TEXT, HUD_STR("x")), NONE);
    CHECK(!store_delete(s, child) && !store_delete(s, NONE));

    CHECK(store_delete(s, window));
    CHECK(!store_exists(s, last));
    SAME(store_find(s, NONE, HUD_STR("main")), NONE);
    store_free(s);
}

static void test_deep_tree(void)
{
    enum { DEPTH = 100000 };
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle parent = window;

    for (int i = 0; i < DEPTH; i++) {
        char id[16];
        int len = snprintf(id, sizeof id, "n%d", i);
        parent = store_create(s, parent, NONE, ROW, (hud_str){id, (size_t)len});
        CHECK(store_exists(s, parent));
    }
    SAME(store_find(s, window, HUD_STR("n99999")), parent);
    CHECK(store_delete(s, store_first_child(s, window)));
    CHECK(!store_exists(s, parent));
    SAME(store_first_child(s, window), NONE);
    store_free(s);
}

int main(void)
{
    test_create_and_read();
    test_values_and_revisions();
    test_move();
    test_delete();
    test_deep_tree();
    store_free(NULL);
    return 0;
}
