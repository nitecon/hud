#include "store.h"
#include "test.h"

#include <string.h>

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

/* Steps through the roots, which must be exactly the given ones, in any order. */
static void check_roots(const hud_store *s, const hud_handle *want, size_t count)
{
    size_t seen = 0;
    for (hud_handle r = store_next_root(s, NONE); !hud_handle_equal(r, NONE); r = store_next_root(s, r)) {
        size_t i = 0;
        while (i < count && !hud_handle_equal(want[i], r))
            i++;
        CHECK(i < count);
        seen++;
    }
    CHECK(seen == count);
}

static void test_next_root(void)
{
    hud_store *s = store_new();
    check_roots(s, NULL, 0);

    hud_handle roots[3];
    roots[0] = store_create(s, NONE, NONE, WINDOW, HUD_STR("a"));
    check_roots(s, roots, 1);
    hud_handle child = store_create(s, roots[0], NONE, ROW, HUD_STR(""));
    roots[1] = store_create(s, NONE, NONE, WINDOW, HUD_STR("b"));
    store_create(s, roots[1], NONE, ROW, HUD_STR(""));
    roots[2] = store_create(s, NONE, NONE, WINDOW, HUD_STR("c"));
    check_roots(s, roots, 3);

    /* Not a root, or not valid. */
    SAME(store_next_root(s, child), NONE);
    SAME(store_next_root(s, (hud_handle){roots[2].index, roots[2].generation + 1}), NONE);
    SAME(store_next_root(s, (hud_handle){999, 1}), NONE);

    /* Deleted, then created again in the freed space. */
    hud_handle old = roots[0];
    CHECK(store_delete(s, old));
    roots[0] = roots[2];
    check_roots(s, roots, 2);
    SAME(store_next_root(s, old), NONE);
    roots[2] = store_create(s, NONE, NONE, WINDOW, HUD_STR("a"));
    check_roots(s, roots, 3);

    /* Deleted in a transaction, and back after rollback. */
    store_begin(s);
    CHECK(store_delete(s, roots[1]));
    check_roots(s, (hud_handle[]){roots[0], roots[2]}, 2);
    store_rollback(s);
    check_roots(s, roots, 3);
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

/* Transactions. A snapshot is everything readable through the public functions
   about a list of handles, so that a rollback can be compared with it. */

enum { MAX_HANDLES = 128, KEY_COUNT = 3, ID_COUNT = 8, TEXT_MAX = 8 };

static const hud_str ids[ID_COUNT] = {
    HUD_STR(""), HUD_STR("main"), HUD_STR("other"), HUD_STR("a"),
    HUD_STR("b"), HUD_STR("c"), HUD_STR("d"), HUD_STR("e"),
};

typedef struct {
    bool exists;
    uint16_t type;
    hud_str id; /* points into ids */
    hud_handle root, parent, first, next;
    hud_handle found[ID_COUNT]; /* store_find with the handle as the root */
    uint64_t revision;
    hud_value values[KEY_COUNT]; /* strings point into texts */
    char texts[KEY_COUNT][TEXT_MAX];
    uint64_t value_revisions[KEY_COUNT];
} view;

typedef struct {
    hud_handle handles[MAX_HANDLES];
    int count;
    view views[MAX_HANDLES];
    hud_handle roots[ID_COUNT]; /* store_find among the roots */
} snapshot;

static hud_str pooled_id(hud_str id)
{
    for (int i = 0; i < ID_COUNT; i++) {
        if (hud_str_equal(ids[i], id))
            return ids[i];
    }
    CHECK(false); /* tests only use IDs from the pool */
    return id;
}

/* Fills v in place, since its strings point into itself. */
static void look(hud_store *s, hud_handle h, view *v)
{
    *v = (view){
        .exists = store_exists(s, h),
        .type = store_type(s, h),
        .id = pooled_id(store_id(s, h)),
        .root = store_root(s, h),
        .parent = store_parent(s, h),
        .first = store_first_child(s, h),
        .next = store_next_sibling(s, h),
        .revision = store_revision(s, h),
    };
    for (int i = 0; i < ID_COUNT; i++)
        v->found[i] = store_find(s, h, ids[i]);
    for (int k = 0; k < KEY_COUNT; k++) {
        const hud_value *value = store_get(s, h, (uint16_t)(KEY_TEXT + k));
        v->values[k] = value ? *value : hud_none();
        if (value && value->type == HUD_VALUE_STRING) {
            CHECK(value->as.string.len <= TEXT_MAX);
            memcpy(v->texts[k], value->as.string.data, value->as.string.len);
            v->values[k].as.string.data = v->texts[k];
        }
        v->value_revisions[k] = store_value_revision(s, h, (uint16_t)(KEY_TEXT + k));
    }
}

static void take(hud_store *s, snapshot *snap, const hud_handle *handles, int count)
{
    CHECK(count <= MAX_HANDLES);
    snap->count = count;
    for (int i = 0; i < count; i++) {
        snap->handles[i] = handles[i];
        look(s, handles[i], &snap->views[i]);
    }
    for (int i = 0; i < ID_COUNT; i++)
        snap->roots[i] = store_find(s, NONE, ids[i]);
}

static void check_unchanged(hud_store *s, const snapshot *snap)
{
    for (int i = 0; i < snap->count; i++) {
        view now;
        look(s, snap->handles[i], &now);
        const view *was = &snap->views[i];
        CHECK(now.exists == was->exists && now.type == was->type);
        CHECK(hud_str_equal(now.id, was->id));
        SAME(now.root, was->root);
        SAME(now.parent, was->parent);
        SAME(now.first, was->first);
        SAME(now.next, was->next);
        CHECK(now.revision == was->revision);
        for (int k = 0; k < ID_COUNT; k++)
            SAME(now.found[k], was->found[k]);
        for (int k = 0; k < KEY_COUNT; k++) {
            CHECK(hud_value_equal(now.values[k], was->values[k]));
            CHECK(now.value_revisions[k] == was->value_revisions[k]);
        }
    }
    for (int i = 0; i < ID_COUNT; i++)
        SAME(store_find(s, NONE, ids[i]), snap->roots[i]);
}

/* A window with rows a and b, and c inside a. */
typedef struct {
    hud_store *s;
    hud_handle window, a, b, c;
    snapshot snap;
} fixture;

static void setup(fixture *f)
{
    f->s = store_new();
    f->window = store_create(f->s, NONE, NONE, WINDOW, HUD_STR("main"));
    f->a = store_create(f->s, f->window, NONE, ROW, HUD_STR("a"));
    f->b = store_create(f->s, f->window, NONE, ROW, HUD_STR("b"));
    f->c = store_create(f->s, f->a, NONE, TEXT, HUD_STR("c"));
    CHECK(store_set(f->s, f->c, KEY_TEXT, hud_string(HUD_STR("hi"))));
    CHECK(store_set(f->s, f->a, KEY_WIDTH, hud_number(5)));
    hud_handle handles[] = {f->window, f->a, f->b, f->c};
    take(f->s, &f->snap, handles, 4);
    store_begin(f->s);
}

static void test_rollback_values(void)
{
    fixture f;
    setup(&f);
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_string(HUD_STR("one"))));
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_string(HUD_STR("two"))));
    CHECK(store_set(f.s, f.c, KEY_WIDTH, hud_number(3)));
    CHECK(store_set(f.s, f.c, KEY_WIDTH, hud_none()));
    CHECK(store_set(f.s, f.a, KEY_WIDTH, hud_none()));
    CHECK(store_set(f.s, f.a, KEY_WIDTH, hud_number(7)));
    CHECK(store_set(f.s, f.b, KEY_CHECKED, hud_bool(true)));
    CHECK(hud_value_equal(*store_get(f.s, f.c, KEY_TEXT), hud_string(HUD_STR("two"))));
    CHECK(store_revision(f.s, f.window) == f.snap.views[0].revision + 7);
    store_rollback(f.s);
    check_unchanged(f.s, &f.snap);
    store_free(f.s);
}

static void test_commit_values(void)
{
    fixture f;
    setup(&f);
    uint64_t start = f.snap.views[0].revision;
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_string(HUD_STR("one"))));
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_string(HUD_STR("two"))));
    CHECK(store_set(f.s, f.a, KEY_WIDTH, hud_none()));
    CHECK(store_set(f.s, f.b, KEY_CHECKED, hud_bool(true)));
    store_commit(f.s);
    CHECK(hud_value_equal(*store_get(f.s, f.c, KEY_TEXT), hud_string(HUD_STR("two"))));
    CHECK(store_value_revision(f.s, f.c, KEY_TEXT) == start + 2);
    CHECK(store_get(f.s, f.a, KEY_WIDTH) == NULL);
    CHECK(store_value_revision(f.s, f.b, KEY_CHECKED) == start + 4);
    CHECK(store_revision(f.s, f.window) == start + 4);

    /* A transaction after a commit. */
    store_begin(f.s);
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_none()));
    store_rollback(f.s);
    CHECK(hud_value_equal(*store_get(f.s, f.c, KEY_TEXT), hud_string(HUD_STR("two"))));
    CHECK(store_revision(f.s, f.window) == start + 4);
    store_free(f.s);
}

/* Create a node, fill it, move it and delete it. */
static hud_handle create_fill_move_delete(fixture *f)
{
    hud_handle n = store_create(f->s, f->a, f->c, ROW, HUD_STR("d"));
    hud_handle inner = store_create(f->s, n, NONE, TEXT, HUD_STR("e"));
    CHECK(store_set(f->s, inner, KEY_TEXT, hud_string(HUD_STR("x"))));
    CHECK(store_move(f->s, n, f->window, f->a));
    SAME(store_first_child(f->s, f->window), n);
    CHECK(store_move(f->s, f->c, n, NONE));
    CHECK(store_move(f->s, f->c, f->a, NONE));
    CHECK(store_delete(f->s, n));
    CHECK(!store_exists(f->s, n) && !store_exists(f->s, inner));
    SAME(store_find(f->s, f->window, HUD_STR("e")), NONE);
    return inner;
}

static void test_create_and_delete_in_transaction(void)
{
    fixture f;
    setup(&f);
    hud_handle inner = create_fill_move_delete(&f);
    store_rollback(f.s);
    check_unchanged(f.s, &f.snap);
    CHECK(!store_exists(f.s, inner));

    store_begin(f.s);
    inner = create_fill_move_delete(&f);
    store_commit(f.s);
    CHECK(!store_exists(f.s, inner));
    SAME(store_first_child(f.s, f.window), f.a);
    SAME(store_first_child(f.s, f.a), f.c);
    CHECK(store_revision(f.s, f.window) == f.snap.views[0].revision + 7);
    store_free(f.s);
}

static void test_rollback_delete_and_reuse_id(void)
{
    fixture f;
    setup(&f);
    CHECK(store_delete(f.s, f.a));
    CHECK(!store_exists(f.s, f.a) && !store_exists(f.s, f.c));
    SAME(store_first_child(f.s, f.window), f.b);
    hud_handle c2 = store_create(f.s, f.b, NONE, TEXT, HUD_STR("c"));
    hud_handle a2 = store_create(f.s, f.window, f.b, ROW, HUD_STR("a"));
    SAME(store_find(f.s, f.window, HUD_STR("c")), c2);
    CHECK(store_set(f.s, c2, KEY_TEXT, hud_string(HUD_STR("new"))));
    store_rollback(f.s);
    check_unchanged(f.s, &f.snap);
    CHECK(!store_exists(f.s, c2) && !store_exists(f.s, a2));

    /* The same with commit. */
    store_begin(f.s);
    CHECK(store_delete(f.s, f.a));
    c2 = store_create(f.s, f.b, NONE, TEXT, HUD_STR("c"));
    store_commit(f.s);
    CHECK(!store_exists(f.s, f.a) && !store_exists(f.s, f.c));
    SAME(store_find(f.s, f.window, HUD_STR("c")), c2);
    SAME(store_first_child(f.s, f.window), f.b);
    store_free(f.s);
}

static void test_rollback_move_out_then_delete(void)
{
    fixture f;
    setup(&f);
    CHECK(store_move(f.s, f.c, f.b, NONE));
    CHECK(store_delete(f.s, f.a));
    CHECK(store_exists(f.s, f.c));
    SAME(store_find(f.s, f.window, HUD_STR("c")), f.c);
    store_rollback(f.s);
    check_unchanged(f.s, &f.snap);

    store_begin(f.s);
    CHECK(store_move(f.s, f.c, f.b, NONE));
    CHECK(store_delete(f.s, f.a));
    store_commit(f.s);
    CHECK(!store_exists(f.s, f.a));
    SAME(store_parent(f.s, f.c), f.b);
    SAME(store_first_child(f.s, f.window), f.b);
    store_free(f.s);
}

static void test_rollback_roots(void)
{
    fixture f;
    setup(&f);
    hud_handle other = store_create(f.s, NONE, NONE, WINDOW, HUD_STR("other"));
    CHECK(store_delete(f.s, f.window));
    SAME(store_find(f.s, NONE, HUD_STR("main")), NONE);
    hud_handle main2 = store_create(f.s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle a2 = store_create(f.s, main2, NONE, ROW, HUD_STR("a"));
    CHECK(store_revision(f.s, a2) == 2);
    store_rollback(f.s);
    check_unchanged(f.s, &f.snap);
    CHECK(!store_exists(f.s, other) && !store_exists(f.s, main2) && !store_exists(f.s, a2));

    /* Old and new handles after their space is reused. */
    hud_handle reused[8];
    for (int i = 0; i < 8; i++)
        reused[i] = store_create(f.s, f.b, NONE, TEXT, HUD_STR(""));
    CHECK(!store_exists(f.s, other) && !store_exists(f.s, main2) && !store_exists(f.s, a2));
    bool reuses_space = false;
    for (int i = 0; i < 8; i++) {
        CHECK(store_exists(f.s, reused[i]));
        reuses_space |= reused[i].index == other.index || reused[i].index == a2.index;
    }
    CHECK(reuses_space);
    CHECK(store_exists(f.s, f.window) && store_exists(f.s, f.c));

    /* The same with commit. */
    store_begin(f.s);
    CHECK(store_delete(f.s, f.window));
    main2 = store_create(f.s, NONE, NONE, WINDOW, HUD_STR("main"));
    store_commit(f.s);
    CHECK(!store_exists(f.s, f.window) && !store_exists(f.s, reused[0]));
    SAME(store_find(f.s, NONE, HUD_STR("main")), main2);
    store_free(f.s);
}

static void test_open_transaction_at_free(void)
{
    fixture f;
    setup(&f);
    CHECK(store_set(f.s, f.c, KEY_TEXT, hud_string(HUD_STR("new"))));
    CHECK(store_delete(f.s, f.a));
    CHECK(store_create(f.s, f.b, NONE, TEXT, HUD_STR("c")).index != 0);
    store_free(f.s);
}

static void test_deep_tree_rollback(void)
{
    enum { DEPTH = 100000 };
    hud_store *s = store_new();
    hud_handle window = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    hud_handle parent = window;

    for (int i = 0; i < DEPTH; i++) {
        char id[16];
        int len = snprintf(id, sizeof id, "n%d", i);
        parent = store_create(s, parent, NONE, ROW, (hud_str){id, (size_t)len});
    }
    hud_handle top = store_first_child(s, window);
    uint64_t revision = store_revision(s, window);

    store_begin(s);
    CHECK(store_delete(s, top));
    CHECK(!store_exists(s, parent));
    SAME(store_find(s, window, HUD_STR("n99999")), NONE);
    store_rollback(s);
    CHECK(store_exists(s, parent) && store_revision(s, window) == revision);
    SAME(store_find(s, window, HUD_STR("n99999")), parent);
    SAME(store_first_child(s, window), top);

    store_begin(s);
    CHECK(store_delete(s, top));
    store_commit(s);
    CHECK(!store_exists(s, parent));
    SAME(store_first_child(s, window), NONE);
    store_free(s);
}

/* Random changes to a small store, each transaction rolled back and compared
   with a snapshot, or committed so that the starting point changes. */

static uint32_t random_state = 12345;

static uint32_t random_below(uint32_t n)
{
    random_state ^= random_state << 13; /* xorshift32 */
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state % n;
}

static hud_value random_value(void)
{
    static const hud_str texts[] = {HUD_STR(""), HUD_STR("x"), HUD_STR("yz")};
    switch (random_below(5)) {
    case 0: return hud_none();
    case 1: return hud_bool(random_below(2));
    case 2: return hud_number(random_below(3));
    default: return hud_string(texts[random_below(3)]);
    }
}

static void random_change(hud_store *s, hud_handle *handles, int *count, int live)
{
    hud_handle node = handles[random_below((uint32_t)*count)];
    hud_handle other = random_below(4) ? handles[random_below((uint32_t)*count)] : NONE;
    hud_handle before = random_below(2) ? handles[random_below((uint32_t)*count)] : NONE;
    hud_str id = ids[random_below(ID_COUNT)];
    uint16_t key = (uint16_t)(KEY_TEXT + random_below(KEY_COUNT));

    switch (random_below(live > 30 ? 6 : 5)) {
    case 0: {
        hud_handle created = random_below(8) ? store_create(s, node, before, TEXT, id)
                                              : store_create(s, NONE, NONE, WINDOW, id);
        if (created.index && *count < MAX_HANDLES)
            handles[(*count)++] = created;
        break;
    }
    case 1:
    case 2:
        store_set(s, node, key, random_value());
        break;
    case 3:
        store_move(s, node, other, before);
        break;
    default:
        store_delete(s, node);
        break;
    }
}

static void test_random_transactions(void)
{
    hud_store *s = store_new();
    hud_handle handles[MAX_HANDLES];
    int count = 0;
    handles[count++] = store_create(s, NONE, NONE, WINDOW, HUD_STR("main"));
    static snapshot snap;

    for (int round = 0; round < 5000; round++) {
        /* Keep the live handles, and a few dead ones to check they stay dead. */
        int kept = 0, live = 0;
        for (int i = 0; i < count; i++) {
            if (store_exists(s, handles[i]) || kept < 8 || random_below(4) == 0)
                handles[kept++] = handles[i];
        }
        count = kept > MAX_HANDLES - 16 ? MAX_HANDLES - 16 : kept;
        for (int i = 0; i < count; i++)
            live += store_exists(s, handles[i]);
        if (live == 0)
            handles[count++] = store_create(s, NONE, NONE, WINDOW, ids[random_below(ID_COUNT)]);

        int start = count;
        take(s, &snap, handles, count);
        store_begin(s);
        int changes = 1 + (int)random_below(10);
        for (int i = 0; i < changes; i++)
            random_change(s, handles, &count, live);

        if (random_below(3) == 0) {
            store_commit(s);
        } else {
            store_rollback(s);
            check_unchanged(s, &snap);
            for (int i = start; i < count; i++)
                CHECK(!store_exists(s, handles[i]));
        }
    }
    store_free(s);
}

int main(void)
{
    test_create_and_read();
    test_values_and_revisions();
    test_move();
    test_delete();
    test_next_root();
    test_deep_tree();
    test_rollback_values();
    test_commit_values();
    test_create_and_delete_in_transaction();
    test_rollback_delete_and_reuse_id();
    test_rollback_move_out_then_delete();
    test_rollback_roots();
    test_open_transaction_at_free();
    test_deep_tree_rollback();
    test_random_transactions();
    store_free(NULL);
    return 0;
}
