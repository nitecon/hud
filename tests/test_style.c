#include "store.h"
#include "style.h"
#include "test.h"

#include <stdio.h>
#include <string.h>

static hud_style *st;
static hud_store *s;

static const hud_property button_properties[] = {
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
};
static const hud_type button = {.id = 0x200, .name = HUD_STR("button"), .has_children = true,
                                .properties = button_properties, .property_count = 4};
static const hud_property text_properties[] = {
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("size"), HUD_KEY_SIZE, HUD_PROPERTY_SIZE},
};
static const hud_type text = {.id = 0x301, .name = HUD_STR("text"), .properties = text_properties,
                              .property_count = 2};

static hud_str str(const char *t)
{
    return (hud_str){t, strlen(t)};
}

/* The value as a number, or -1 if it is not set. */
static double get(const hud_type *type, hud_handle node, hud_key key)
{
    hud_value v = style_get(st, s, type, node, (uint16_t)key);
    return v.type == HUD_VALUE_NUMBER ? v.as.number : -1;
}

static void begin(const char *name)
{
    CHECK(!style_sheet_begin(st, str(name)));
}

static void end(void)
{
    hud_str at;
    CHECK(!style_sheet_end(st, &at));
}

static void token(int theme, const char *name, uint32_t color)
{
    CHECK(!style_token(st, theme, str(name), color));
}

static void define(const char *name, const char *extends)
{
    CHECK(!style_define(st, str(name), str(extends)));
}

static void value(hud_key key, hud_value v)
{
    CHECK(!style_value(st, (uint16_t)key, v));
}

/* hud's own sheet, as a small one. */
static void load_hud(void)
{
    begin("hud");
    token(-1, "surface", 0xEEEEEEFF);
    token(-1, "text", 0x111111FF);
    token(STYLE_DARK, "surface", 0x222222FF);
    token(STYLE_DARK, "text", 0xEEEEEEFF);
    define("button", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface")));
    value(HUD_KEY_RADIUS, hud_number(6));
    define("button.primary", "button");
    value(HUD_KEY_PADDING, hud_number(12));
    define("window", "");
    value(HUD_KEY_COLOR, hud_string(HUD_STR("text")));
    end();
}

/* Starts a sheet and returns the problem with the import. */
static const char *import_problem(const char *name, const char *local, const char *sheet)
{
    begin(name);
    return style_import(st, str(local), str(sheet));
}

static void test_value_rule(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    hud_handle t = store_create(s, b, HUD_NO_HANDLE, text.id, HUD_STR(""));

    /* Without sheets, only the node has values. */
    CHECK(style_get(st, s, &button, b, HUD_KEY_RADIUS).type == HUD_VALUE_NONE);
    store_set(s, b, HUD_KEY_RADIUS, hud_number(3));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 3);
    store_set(s, b, HUD_KEY_RADIUS, hud_none());

    load_hud();
    /* 4: the style named after the type, in hud. */
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 6);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    CHECK(get(&style_window_type, window, HUD_KEY_COLOR) == 0x111111FF);
    /* 5: nothing has it, for the caller's default. */
    CHECK(get(&button, b, HUD_KEY_PADDING) == -1);

    /* 3: in the sheet in use, before hud. */
    begin("app");
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(2));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 2);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF); /* still from hud */

    /* 2: the node's style, with what it extends. */
    begin("app");
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(2));
    define("round", "");
    value(HUD_KEY_RADIUS, hud_number(20));
    define("rounder", "round");
    value(HUD_KEY_PADDING, hud_number(4));
    end();
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("rounder")));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 20 && get(&button, b, HUD_KEY_PADDING) == 4);

    /* 1: the node itself, and a token on it. */
    store_set(s, b, HUD_KEY_RADIUS, hud_number(1));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 1);
    begin("app");
    token(-1, "red", 0xFF0000FF);
    end();
    store_set(s, b, HUD_KEY_BACKGROUND, hud_string(HUD_STR("red")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xFF0000FF);
    CHECK(style_has_token(st, HUD_STR("red")) && !style_has_token(st, HUD_STR("blue")));
    /* A token or style that disappears counts as not set. */
    begin("app");
    token(-1, "blue", 0x0000FFFF);
    end();
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    CHECK(get(&button, b, HUD_KEY_PADDING) == -1 && get(&button, b, HUD_KEY_RADIUS) == 1);

    /* A key the type has no property for is never set, except color. */
    begin("app");
    define("text", "");
    value(HUD_KEY_PADDING, hud_number(9));
    value(HUD_KEY_SIZE, hud_number(30));
    define("button", "");
    value(HUD_KEY_COLOR, hud_number(0x00FF00FF));
    value(HUD_KEY_SIZE, hud_number(30));
    end();
    CHECK(get(&text, t, HUD_KEY_PADDING) == -1 && get(&text, t, HUD_KEY_SIZE) == 30);
    CHECK(get(&button, b, HUD_KEY_SIZE) == -1 && get(&button, b, HUD_KEY_COLOR) == 0x00FF00FF);
    /* Without a node, the type's styles alone. */
    CHECK(get(&text, HUD_NO_HANDLE, HUD_KEY_SIZE) == 30 && get(&button, HUD_NO_HANDLE, HUD_KEY_RADIUS) == 6);

    /* The sheet in use must exist. */
    CHECK(!style_use(st, HUD_STR("nothing")) && get(&text, t, HUD_KEY_SIZE) == 30);
    CHECK(style_use(st, HUD_STR("hud")));
    CHECK(style_has_style(st, HUD_STR("button.primary")) && !style_has_style(st, HUD_STR("rounder")));
    store_delete(s, window);
}

/* hud's defaults follow the tokens of hud that the sheet in use replaces,
   directly or through another sheet, and only while it is in use. */
static void test_defaults_follow_tokens(void)
{
    load_hud();
    begin("brand");
    CHECK(!style_import(st, HUD_STR("base"), HUD_STR("hud")));
    token(-1, "base.surface", 0xAA0000FF);
    token(STYLE_DARK, "base.surface", 0x550000FF);
    end();
    begin("app");
    CHECK(!style_import(st, HUD_STR("b"), HUD_STR("brand")));
    end();
    CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    const char *const names[] = {"brand", "app"};
    for (int i = 0; i < 2; i++) {
        CHECK(style_use(st, str(names[i])));
        CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_BACKGROUND) == 0xAA0000FF);
        CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_RADIUS) == 6);
        CHECK(get(&style_window_type, HUD_NO_HANDLE, HUD_KEY_COLOR) == 0x111111FF);
        style_set_theme(st, STYLE_DARK);
        CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_BACKGROUND) == 0x550000FF);
        CHECK(get(&style_window_type, HUD_NO_HANDLE, HUD_KEY_COLOR) == 0xEEEEEEFF);
        style_set_theme(st, STYLE_LIGHT);
    }
    CHECK(style_use(st, HUD_STR("hud")));
    CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
}

static void test_imports(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));

    begin("lib");
    token(-1, "accent", 0x0000AAFF);
    token(STYLE_DARK, "accent", 0x0000DDFF);
    define("button", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("accent")));
    value(HUD_KEY_RADIUS, hud_number(5));
    end();

    begin("app");
    CHECK(!style_import(st, HUD_STR("base"), HUD_STR("lib")));
    token(-1, "base.accent", 0xAA0000FF);
    token(STYLE_DARK, "base.accent", 0xDD0000FF);
    define("button", "base.button");
    value(HUD_KEY_PADDING, hud_number(3));
    define("plain", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("base.accent")));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    CHECK(style_has_style(st, HUD_STR("base.button")) && style_has_token(st, HUD_STR("base.accent")));
    /* The override re-themes what is imported. */
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xAA0000FF && get(&button, b, HUD_KEY_RADIUS) == 5);
    CHECK(get(&button, b, HUD_KEY_PADDING) == 3);
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("base.button")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xAA0000FF);
    style_set_theme(st, STYLE_DARK);
    CHECK(style_get_theme(st) == STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xDD0000FF);
    /* The imported sheet itself does not change. */
    CHECK(style_use(st, HUD_STR("lib")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x0000DDFF);
    style_set_theme(st, STYLE_LIGHT);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x0000AAFF);

    /* Replacing an imported sheet: those importing it see the new one. */
    CHECK(style_use(st, HUD_STR("app")));
    begin("lib");
    token(-1, "accent", 0x00AA00FF);
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(7));
    end();
    store_set(s, b, HUD_KEY_STYLE, hud_none());
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 7 && get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF); /* hud's */

    /* Nested imports, with the names prefixed at each level. */
    begin("outer");
    CHECK(!style_import(st, HUD_STR("a"), HUD_STR("app")));
    token(-1, "a.base.accent", 0x123456FF);
    define("x", "a.plain");
    end();
    CHECK(style_use(st, HUD_STR("outer")));
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("x")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x123456FF);
    CHECK(style_has_style(st, HUD_STR("a.base.button")));

    /* An imported sheet cannot be unloaded, nor one in use. */
    CHECK(style_unload(st, HUD_STR("app")) && style_unload(st, HUD_STR("outer")));
    CHECK(style_unload(st, HUD_STR("nothing")));
    CHECK(style_use(st, HUD_STR("hud")));
    CHECK(!style_unload(st, HUD_STR("outer")) && !style_unload(st, HUD_STR("app")) && !style_unload(st, HUD_STR("lib")));
    CHECK(!style_use(st, HUD_STR("lib")));
    store_delete(s, window);
}

/* Checks that ending the sheet fails with the problem, at the style. */
static void end_fails(const char *at_style)
{
    hud_str at;
    CHECK(style_sheet_end(st, &at) != NULL);
    CHECK(hud_str_equal(at, str(at_style)));
}

static void test_errors(void)
{
    char name[80];
    load_hud();
    uint64_t revision = style_revision(st);

    /* Names. */
    CHECK(style_sheet_begin(st, HUD_STR("")));
    CHECK(style_sheet_begin(st, str("12345678901234567890123456789012345678901234567890123456789012345")));
    begin("1234567890123456789012345678901234567890123456789012345678901234");
    CHECK(style_define(st, str("12345678901234567890123456789012345678901234567890123456789012345"), HUD_STR("")));

    /* Imports. */
    CHECK(import_problem("a", "x", "missing"));
    CHECK(import_problem("a", "x.y", "hud"));
    CHECK(import_problem("a", "a", "a"));
    CHECK(import_problem("hud", "self", "hud"));
    begin("a");
    CHECK(!style_import(st, HUD_STR("x"), HUD_STR("hud")));
    CHECK(style_import(st, HUD_STR("x"), HUD_STR("hud")));
    begin("a");
    CHECK(!style_import(st, HUD_STR("h"), HUD_STR("hud")));
    end();
    begin("b");
    CHECK(!style_import(st, HUD_STR("a"), HUD_STR("a")));
    end();
    /* a, replaced to import b, which imports a, is circular. */
    CHECK(import_problem("a", "b", "b"));
    begin("a");
    for (int i = 0; i < 16; i++) {
        snprintf(name, sizeof name, "i%d", i);
        CHECK(!style_import(st, str(name), HUD_STR("hud")));
    }
    CHECK(style_import(st, HUD_STR("i16"), HUD_STR("hud")));

    /* Tokens. */
    begin("a");
    CHECK(!style_import(st, HUD_STR("h"), HUD_STR("hud")));
    CHECK(style_token(st, -1, HUD_STR("h.nothing"), 0));
    begin("a");
    CHECK(style_token(st, STYLE_DARK, HUD_STR("nothing"), 0));
    begin("a");
    token(-1, "t", 1);
    CHECK(style_token(st, -1, HUD_STR("t"), 2));
    begin("a");
    for (int i = 0; i < 256; i++) {
        snprintf(name, sizeof name, "t%d", i);
        token(-1, name, 1);
    }
    CHECK(style_token(st, -1, HUD_STR("t256"), 1));

    /* Styles. */
    begin("a");
    CHECK(!style_import(st, HUD_STR("h"), HUD_STR("hud")));
    CHECK(style_define(st, HUD_STR("h.button"), HUD_STR("")));
    begin("a");
    define("s", "");
    CHECK(style_define(st, HUD_STR("s"), HUD_STR("")));
    begin("a");
    define("s", "");
    CHECK(style_value(st, HUD_KEY_BACKGROUND, hud_string(HUD_STR("missing"))));
    begin("a");
    for (int i = 0; i < 256; i++) {
        snprintf(name, sizeof name, "s%d", i);
        define(name, "");
    }
    CHECK(style_define(st, HUD_STR("s256"), HUD_STR("")));

    /* Extends: missing, circular, and too deep. */
    begin("a");
    define("ok", "");
    define("bad", "missing");
    end_fails("bad");
    begin("a");
    define("one", "two");
    define("two", "one");
    end_fails("one");
    begin("a");
    define("s0", "");
    for (int i = 1; i <= 16; i++) {
        char parent[16];
        snprintf(name, sizeof name, "s%d", i);
        snprintf(parent, sizeof parent, "s%d", i - 1);
        define(name, parent);
    }
    end();
    begin("a");
    define("s0", "");
    for (int i = 1; i <= 17; i++) {
        char parent[16];
        snprintf(name, sizeof name, "s%d", i);
        snprintf(parent, sizeof parent, "s%d", i - 1);
        define(name, parent);
    }
    end_fails("s17");

    /* Import depth: d0 imports hud, d1 imports d0, ... */
    begin("d0");
    CHECK(!style_import(st, HUD_STR("x"), HUD_STR("hud")));
    end();
    for (int i = 1; i < 8; i++) {
        char inner[16];
        snprintf(name, sizeof name, "d%d", i);
        snprintf(inner, sizeof inner, "d%d", i - 1);
        begin(name);
        CHECK(!style_import(st, HUD_STR("x"), str(inner)));
        end();
    }
    begin("d8");
    CHECK(!style_import(st, HUD_STR("x"), HUD_STR("d7")));
    end_fails("");
    /* Replacing a sheet must not make those importing it too deep either. */
    begin("hud.base");
    end();
    begin("hud");
    CHECK(!style_import(st, HUD_STR("x"), HUD_STR("hud.base")));
    end_fails("");
    CHECK(style_has_style(st, HUD_STR("button.primary")));

    /* Too many styles with imports. */
    begin("big");
    for (int i = 0; i < 256; i++) {
        snprintf(name, sizeof name, "s%d", i);
        define(name, "");
    }
    end();
    begin("bigger");
    for (int i = 0; i < 16; i++) {
        snprintf(name, sizeof name, "i%d", i);
        CHECK(!style_import(st, str(name), HUD_STR("big")));
    }
    end();
    begin("biggest");
    CHECK(!style_import(st, HUD_STR("x"), HUD_STR("bigger")));
    define("one", "");
    end_fails("");

    /* Too many sheets through imports, even with nothing in them. */
    begin("e0");
    end();
    for (int level = 1; level <= 2; level++) {
        begin(level == 1 ? "e1" : "e2");
        for (int i = 0; i < 16; i++) {
            snprintf(name, sizeof name, "i%d", i);
            CHECK(!style_import(st, str(name), level == 1 ? HUD_STR("e0") : HUD_STR("e1")));
        }
        if (level == 1)
            end();
    }
    end_fails("");

    /* Too many sheets. */
    size_t loaded = 3 + 8 + 3 + 2; /* hud, a, b, d0 to d7, hud.base, big, bigger, e0 and e1 */
    for (size_t i = loaded; i < 64; i++) {
        snprintf(name, sizeof name, "n%zu", i);
        begin(name);
        end();
    }
    CHECK(style_sheet_begin(st, HUD_STR("one more")));
    begin("n63"); /* replacing one is allowed */
    end();
    CHECK(style_revision(st) > revision);
}

/* A failed sheet, or a transaction undone, leaves everything as it was. */
static void test_unchanged(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    load_hud();

    begin("hud");
    define("button", "missing");
    end_fails("button");
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 6);

    uint64_t revision = style_revision(st);
    style_begin(st);
    begin("app");
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(1));
    end();
    begin("app"); /* replaced within the transaction */
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(2));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    begin("hud");
    define("button", "");
    end();
    style_set_theme(st, STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 2);
    begin("hud");
    CHECK(style_import(st, HUD_STR("x"), HUD_STR("missing"))); /* a sheet left unfinished */
    CHECK(style_revision(st) != revision);
    style_rollback(st);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 6 && style_get_theme(st) == STYLE_LIGHT);
    /* Nothing in use changed, so nothing needs drawing again. */
    CHECK(style_revision(st) == revision);
    style_begin(st);
    CHECK(style_unload(st, HUD_STR("nope")));
    style_rollback(st);
    CHECK(style_revision(st) == revision);
    CHECK(!style_use(st, HUD_STR("app")) && style_has_style(st, HUD_STR("button.primary")));

    /* And kept, after a commit. */
    style_begin(st);
    begin("app");
    end();
    CHECK(!style_unload(st, HUD_STR("app")));
    begin("app");
    define("button", "");
    value(HUD_KEY_RADIUS, hud_number(3));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    style_commit(st);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 3);
    style_begin(st);
    CHECK(style_use(st, HUD_STR("hud")));
    CHECK(!style_unload(st, HUD_STR("app")));
    style_rollback(st);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 3);
    store_delete(s, window);
}

static void state(int which)
{
    CHECK(!style_state(st, which));
}

static void set_state(hud_handle node, int which)
{
    store_set(s, node, HUD_KEY_WIDGET_STATE, which == WIDGET_NORMAL ? hud_none() : hud_number(which));
}

/* hud's own sheet, as a small one with states. */
static void load_hud_with_states(void)
{
    begin("hud");
    token(-1, "surface", 0xEEEEEEFF);
    token(-1, "surface-hover", 0xDDDDDDFF);
    token(STYLE_DARK, "surface-hover", 0x333333FF);
    define("button", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface")));
    state(WIDGET_HOVERED);
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface-hover")));
    state(WIDGET_DISABLED);
    value(HUD_KEY_OPACITY, hud_number(0.5));
    end();
}

static void test_states(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    load_hud_with_states();

    /* hud's defaults: plain, each state, pressed taking hover's value, and
       disabled before the widget state. */
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF && get(&button, b, HUD_KEY_OPACITY) == -1);
    set_state(b, WIDGET_HOVERED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xDDDDDDFF);
    CHECK(get(&button, HUD_NO_HANDLE, HUD_KEY_BACKGROUND) == 0xEEEEEEFF); /* no node, no state */
    style_set_theme(st, STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x333333FF);
    style_set_theme(st, STYLE_LIGHT);
    set_state(b, WIDGET_PRESSED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xDDDDDDFF);
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF && get(&button, b, HUD_KEY_OPACITY) == 0.5);
    set_state(b, WIDGET_DISABLED); /* as input keeps it */
    CHECK(get(&button, b, HUD_KEY_OPACITY) == 0.5);
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(false));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF && get(&button, b, HUD_KEY_OPACITY) == -1);

    /* An importing sheet's token replaces hud's in its defaults' states. */
    begin("app");
    CHECK(!style_import(st, HUD_STR("base"), HUD_STR("hud")));
    token(-1, "base.surface-hover", 0xAA0000FF);
    token(-1, "t", 0x000001FF);
    token(STYLE_DARK, "t", 0x000002FF);
    define("parent", "");
    value(HUD_KEY_BACKGROUND, hud_number(1));
    state(WIDGET_HOVERED);
    value(HUD_KEY_BACKGROUND, hud_number(2));
    value(HUD_KEY_COLOR, hud_string(HUD_STR("t")));
    state(WIDGET_PRESSED);
    value(HUD_KEY_BACKGROUND, hud_number(3));
    define("child", "parent"); /* a plain background, no hover */
    value(HUD_KEY_BACKGROUND, hud_number(10));
    define("kid", "parent"); /* sets neither */
    value(HUD_KEY_RADIUS, hud_number(4));
    define("own", "parent"); /* its own hover, and no pressed */
    state(WIDGET_HOVERED);
    value(HUD_KEY_BACKGROUND, hud_number(20));
    define("plain", ""); /* back to plain values after define */
    value(HUD_KEY_RADIUS, hud_number(5));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    set_state(b, WIDGET_HOVERED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xAA0000FF);
    set_state(b, WIDGET_NORMAL);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);

    /* The node's style: at each style in the chain, the state's value
       before the plain one. */
    struct {
        const char *style;
        int state;
        double background;
    } cases[] = {
        {"parent", WIDGET_NORMAL, 1}, {"parent", WIDGET_HOVERED, 2}, {"parent", WIDGET_PRESSED, 3},
        {"child", WIDGET_NORMAL, 10}, {"child", WIDGET_HOVERED, 10}, {"child", WIDGET_PRESSED, 10},
        {"kid", WIDGET_NORMAL, 1},    {"kid", WIDGET_HOVERED, 2},    {"kid", WIDGET_PRESSED, 3},
        {"own", WIDGET_HOVERED, 20},  {"own", WIDGET_PRESSED, 20},   {"own", WIDGET_NORMAL, 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        store_set(s, b, HUD_KEY_STYLE, hud_string(str(cases[i].style)));
        set_state(b, cases[i].state);
        CHECK(get(&button, b, HUD_KEY_BACKGROUND) == cases[i].background);
    }
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("child")));
    set_state(b, WIDGET_HOVERED);
    CHECK(get(&button, b, HUD_KEY_COLOR) == 0x000001FF && get(&button, b, HUD_KEY_RADIUS) == -1);
    style_set_theme(st, STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_COLOR) == 0x000002FF);
    style_set_theme(st, STYLE_LIGHT);
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("plain")));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 5);
    /* The node's own value comes before every state. */
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("parent")));
    store_set(s, b, HUD_KEY_BACKGROUND, hud_number(99));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 99);
    store_set(s, b, HUD_KEY_BACKGROUND, hud_none());

    /* A rollback restores the states as they were. */
    style_begin(st);
    begin("app");
    define("parent", "");
    state(WIDGET_HOVERED);
    value(HUD_KEY_BACKGROUND, hud_number(50));
    end();
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 50);
    style_rollback(st);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 2);

    /* A state needs a style started, and must be one a style has. */
    begin("a");
    CHECK(style_state(st, WIDGET_HOVERED));
    begin("a");
    define("s", "");
    CHECK(style_state(st, WIDGET_NORMAL));
    begin("a");
    define("s", "");
    CHECK(style_state(st, 9));
    CHECK(style_state(st, WIDGET_HOVERED)); /* the sheet was dropped */
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 2);
    store_delete(s, window);
}

/* Focused: the node is its window's focus. It comes after disabled,
   pressed and hovered, and takes no other state's value, nor gives one. */
static void test_focused(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    hud_handle other = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    begin("hud");
    token(-1, "surface", 0xEEEEEEFF);
    token(-1, "surface-focus", 0xCCCCCCFF);
    token(STYLE_DARK, "surface-focus", 0x444444FF);
    define("button", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface")));
    state(WIDGET_HOVERED);
    value(HUD_KEY_RADIUS, hud_number(3));
    state(STYLE_FOCUSED);
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface-focus")));
    value(HUD_KEY_OPACITY, hud_number(0.75));
    end();

    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(b));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF && get(&button, b, HUD_KEY_OPACITY) == 0.75);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == -1); /* not hover's */
    CHECK(get(&button, other, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    style_set_theme(st, STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x444444FF);
    style_set_theme(st, STYLE_LIGHT);
    /* Hovered and pressed come first, and do not take focused's value. */
    set_state(b, WIDGET_HOVERED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF && get(&button, b, HUD_KEY_RADIUS) == 3);
    set_state(b, WIDGET_PRESSED);
    CHECK(get(&button, b, HUD_KEY_OPACITY) == -1 && get(&button, b, HUD_KEY_RADIUS) == 3);
    set_state(b, WIDGET_NORMAL);
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(get(&button, b, HUD_KEY_OPACITY) == -1);
    store_set(s, b, HUD_KEY_DISABLED, hud_none());
    /* No focus, kept as no node. */
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(HUD_NO_HANDLE));
    CHECK(get(&button, b, HUD_KEY_OPACITY) == -1);
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(b));

    /* An importing sheet's token replaces hud's in the focused default, and
       its own style's focused value comes first. */
    begin("app");
    CHECK(!style_import(st, HUD_STR("base"), HUD_STR("hud")));
    token(-1, "base.surface-focus", 0xAA0000FF);
    define("mine", "");
    state(STYLE_FOCUSED);
    value(HUD_KEY_RADIUS, hud_number(9));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xAA0000FF);
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("mine")));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 9 && get(&button, other, HUD_KEY_RADIUS) == -1);

    /* Like the other states, it needs a style started. */
    begin("a");
    CHECK(style_state(st, STYLE_FOCUSED));
    CHECK(style_state(st, STYLE_SELECTED + 1));
    store_delete(s, window);
}

/* Selected: the node is marked as its control's selected item. It comes
   after disabled and before pressed, hovered and focused, and takes no
   other state's value, nor gives one. */
static void test_selected(void)
{
    hud_handle window = store_create(s, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, HUD_STR("w"));
    hud_handle b = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    hud_handle other = store_create(s, window, HUD_NO_HANDLE, button.id, HUD_STR(""));
    begin("hud");
    token(-1, "surface", 0xEEEEEEFF);
    token(-1, "chosen", 0xCCCCCCFF);
    token(STYLE_DARK, "chosen", 0x444444FF);
    define("button", "");
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("surface")));
    state(WIDGET_HOVERED);
    value(HUD_KEY_RADIUS, hud_number(3));
    state(WIDGET_DISABLED);
    value(HUD_KEY_RADIUS, hud_number(7));
    state(STYLE_FOCUSED);
    value(HUD_KEY_RADIUS, hud_number(5));
    state(STYLE_SELECTED);
    value(HUD_KEY_BACKGROUND, hud_string(HUD_STR("chosen")));
    value(HUD_KEY_OPACITY, hud_number(0.75));
    end();

    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    store_set(s, b, HUD_KEY_SELECTED_MARK, hud_bool(true));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF && get(&button, b, HUD_KEY_OPACITY) == 0.75);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == -1); /* no other state's */
    CHECK(get(&button, other, HUD_KEY_BACKGROUND) == 0xEEEEEEFF);
    style_set_theme(st, STYLE_DARK);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x444444FF);
    style_set_theme(st, STYLE_LIGHT);
    /* Before pressed, hovered and focused. */
    set_state(b, WIDGET_HOVERED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF && get(&button, b, HUD_KEY_RADIUS) == -1);
    set_state(b, WIDGET_PRESSED);
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF && get(&button, b, HUD_KEY_RADIUS) == -1);
    store_set(s, window, HUD_KEY_FOCUS, hud_handle_value(b));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF && get(&button, b, HUD_KEY_RADIUS) == -1);
    /* After disabled, whose value it does not take. */
    store_set(s, b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0xEEEEEEFF && get(&button, b, HUD_KEY_RADIUS) == 7 &&
          get(&button, b, HUD_KEY_OPACITY) == -1);
    store_set(s, b, HUD_KEY_DISABLED, hud_none());
    /* Without the mark, or with it false, the others apply again. */
    store_set(s, b, HUD_KEY_SELECTED_MARK, hud_bool(false));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 3); /* pressed takes hovered's */
    store_set(s, b, HUD_KEY_SELECTED_MARK, hud_none());
    set_state(b, WIDGET_NORMAL);
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 5 && get(&button, b, HUD_KEY_OPACITY) == -1);

    /* An extending style's selected value comes first, and a plain value
       of its own before the parent's selected one. */
    begin("app");
    CHECK(!style_import(st, HUD_STR("base"), HUD_STR("hud")));
    define("mine", "base.button");
    state(STYLE_SELECTED);
    value(HUD_KEY_RADIUS, hud_number(9));
    define("plain", "base.button");
    value(HUD_KEY_BACKGROUND, hud_number(0x123456FF));
    end();
    CHECK(style_use(st, HUD_STR("app")));
    store_set(s, b, HUD_KEY_SELECTED_MARK, hud_bool(true));
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("mine")));
    CHECK(get(&button, b, HUD_KEY_RADIUS) == 9 && get(&button, b, HUD_KEY_BACKGROUND) == 0xCCCCCCFF);
    store_set(s, b, HUD_KEY_STYLE, hud_string(HUD_STR("plain")));
    CHECK(get(&button, b, HUD_KEY_BACKGROUND) == 0x123456FF);

    /* Like the other states, it needs a style started. */
    begin("a");
    CHECK(style_state(st, STYLE_SELECTED));
    store_delete(s, window);
}

int main(void)
{
    s = store_new();

    st = style_new();
    test_value_rule();
    style_free(st);

    st = style_new();
    load_hud();
    test_imports();
    style_free(st);

    st = style_new();
    test_defaults_follow_tokens();
    style_free(st);

    st = style_new();
    test_states();
    style_free(st);

    st = style_new();
    test_focused();
    style_free(st);

    st = style_new();
    test_selected();
    style_free(st);

    st = style_new();
    test_errors();
    style_free(st);

    st = style_new();
    test_unchanged();
    /* Freed in a transaction. */
    style_begin(st);
    begin("hud");
    end();
    style_free(st);
    style_free(NULL);

    store_free(s);
    puts("style: all tests passed");
    return 0;
}
