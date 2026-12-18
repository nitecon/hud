#include "session_private.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "state.h"
#include "widgets.h"

/* Values only the methods check */

static bool is_positive_size(hud_value v)
{
    return session_is_size(v) && v.as.number > 0;
}

static bool is_whole(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number >= 0 && v.as.number <= 9007199254740992.0 &&
           v.as.number == (double)(uint64_t)v.as.number;
}

static bool is_version_1(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number == 1;
}

static bool is_bool(hud_value v)
{
    return v.type == HUD_VALUE_BOOL;
}

static bool is_scale(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number >= 0.5 && v.as.number <= 4;
}

/* Methods. Each writes its result after success. */

void session_write_revision(hud_session *s, hud_handle window)
{
    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("revision"));
    protocol_value(s->writer, hud_number((double)store_revision(s->store, window)));
    protocol_end_object(s->writer);
}

static const hud_str theme_names[] = {HUD_STR("light"), HUD_STR("dark")};

/* Sets the sheet in use and the theme, from the members use and theme, if
   given. "system" follows the system's theme. The path names the object. */
static bool use_and_theme(hud_session *s, const protocol_json *object)
{
    hud_value use = hud_none(), theme = hud_none();
    if (!session_scalar_member(s, object, "use", false, session_is_name, SESSION_NAME, &use) ||
        !session_scalar_member(s, object, "theme", false, session_is_string, "must be a string", &theme))
        return false;
    if (use.type != HUD_VALUE_NONE && !style_use(s->style, use.as.string)) {
        session_path_key(s, HUD_STR("use"));
        return session_fail_quoted(s, "no style sheet is loaded with the name ", use.as.string);
    }
    if (theme.type == HUD_VALUE_NONE)
        return true;
    if (hud_str_equal(theme.as.string, HUD_STR("system"))) {
        s->follow = true;
        style_set_theme(s->style, s->system_dark ? STYLE_DARK : STYLE_LIGHT);
        return true;
    }
    for (int i = STYLE_LIGHT; i <= STYLE_DARK; i++) {
        if (hud_str_equal(theme.as.string, theme_names[i])) {
            s->follow = false;
            style_set_theme(s->style, (style_theme)i);
            return true;
        }
    }
    session_path_key(s, HUD_STR("theme"));
    return session_fail(s, "must be \"light\", \"dark\" or \"system\"");
}

/* Reads the style of hud.initialize: sheets loaded in order, then the sheet
   in use and the theme. The path names it. */
static bool initial_style(hud_session *s, const protocol_json *style)
{
    static const char *const members[] = {"theme", "sheets", "use", NULL};
    static const char *const sheet_members[] = {"name", "sheet", NULL};
    size_t mark;

    if (!session_require(s, style, PROTOCOL_OBJECT) || !session_only_members(s, style, members))
        return false;
    const protocol_json *sheets = session_enter(s, style, "sheets", &mark);
    protocol_iterator items = protocol_iterate(sheets);
    hud_str key;
    const protocol_json *item;
    bool ok = !sheets || session_require(s, sheets, PROTOCOL_ARRAY);
    for (size_t i = 0; ok && protocol_next(&items, &key, &item); i++) {
        size_t item_mark = session_path_index(s, i);
        ok = session_require(s, item, PROTOCOL_OBJECT) && session_only_members(s, item, sheet_members) &&
             session_load_sheet(s, item, false);
        session_path_pop(s, item_mark);
    }
    session_path_pop(s, mark);
    return ok && use_and_theme(s, style);
}

static void write_theme(hud_session *s)
{
    protocol_key(s->writer, HUD_STR("theme"));
    protocol_value(s->writer, hud_string(theme_names[style_get_theme(s->style)]));
}

static bool initialize(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"protocol", "app", "style", NULL};
    static const char *const app_members[] = {"id", "name", NULL};
    hud_value value;
    size_t mark;

    if (!session_only_members(s, params, members) ||
        !session_scalar_member(s, params, "protocol", true, is_version_1, "only version 1 is supported", &value))
        return false;

    /* The app is checked but not kept: nothing needs it yet. */
    const protocol_json *app = session_enter(s, params, "app", &mark);
    bool ok = session_require(s, app, PROTOCOL_OBJECT) && session_only_members(s, app, app_members) &&
              session_scalar_member(s, app, "id", true, session_is_name, SESSION_NAME, &value) &&
              session_scalar_member(s, app, "name", true, session_is_name, SESSION_NAME, &value);
    session_path_pop(s, mark);
    if (!ok)
        return false;

    const protocol_json *style = session_enter(s, params, "style", &mark);
    if (style && !initial_style(s, style))
        return false;
    session_path_pop(s, mark);

    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("protocol"));
    protocol_value(s->writer, hud_number(1));
    protocol_key(s->writer, HUD_STR("version"));
    protocol_value(s->writer, hud_string(HUD_STR(HUD_VERSION)));
    write_theme(s);
    protocol_end_object(s->writer);
    return true;
}

static bool style_set(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"theme", "use", NULL};
    if (!session_only_members(s, params, members) || !use_and_theme(s, params))
        return false;
    protocol_begin_object(s->writer);
    write_theme(s);
    protocol_end_object(s->writer);
    return true;
}

/* Reads the events a window asks for, a list of names, of which there is
   one, context_changed. */
static bool window_events(hud_session *s, const protocol_json *params, bool *context_changed)
{
    *context_changed = false;
    size_t mark;
    const protocol_json *events = session_enter(s, params, "events", &mark);
    protocol_iterator items = protocol_iterate(events);
    hud_str key;
    const protocol_json *item;
    bool ok = !events || session_require(s, events, PROTOCOL_ARRAY);
    for (size_t i = 0; ok && protocol_next(&items, &key, &item); i++) {
        size_t item_mark = session_path_index(s, i);
        hud_value name = protocol_scalar(item);
        if (!session_is_string(name) || protocol_kind_of(item) != PROTOCOL_SCALAR)
            ok = session_fail(s, "must be a string");
        else if (!hud_str_equal(name.as.string, HUD_STR("context_changed")))
            ok = session_fail_quoted(s, "unknown event ", name.as.string);
        else
            *context_changed = true;
        session_path_pop(s, item_mark);
    }
    session_path_pop(s, mark);
    return ok;
}

static bool window_open(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "title", "width", "height", "padding", "title_bar", "transparent",
                                          "events", NULL};
    static const char *const size = "must be a number above 0, up to 1000000";
    static const char *const boolean = "must be true or false";
    hud_value name, title, width, height, padding = hud_none(), title_bar = hud_none(), transparent = hud_bool(false);

    if (!session_only_members(s, params, members) ||
        !session_scalar_member(s, params, "window", true, session_is_name, SESSION_NAME, &name) ||
        !session_scalar_member(s, params, "title", true, session_is_string, "must be a string", &title) ||
        !session_scalar_member(s, params, "width", true, is_positive_size, size, &width) ||
        !session_scalar_member(s, params, "height", true, is_positive_size, size, &height) ||
        !session_scalar_member(s, params, "padding", false, session_is_size, SESSION_SIZE, &padding) ||
        !session_scalar_member(s, params, "title_bar", false, is_bool, boolean, &title_bar) ||
        !session_scalar_member(s, params, "transparent", false, is_bool, boolean, &transparent))
        return false;
    /* A transparent window has nothing of the system's around it, so it has
       no title bar unless the host asks for one, which it cannot have. */
    if (title_bar.type == HUD_VALUE_NONE)
        title_bar = hud_bool(!transparent.as.boolean);
    if (title_bar.as.boolean && transparent.as.boolean) {
        session_path_key(s, HUD_STR("title_bar"));
        return session_fail(s, "must be false for a transparent window");
    }

    if (store_exists(s->store, store_find(s->store, HUD_NO_HANDLE, name.as.string))) {
        session_path_key(s, HUD_STR("window"));
        session_fail_quoted(s, "", name.as.string);
        session_add(s, HUD_STR(" is already open"));
        return false;
    }

    bool context_changed;
    if (!window_events(s, params, &context_changed))
        return false;

    hud_handle window = store_create(s->store, HUD_NO_HANDLE, HUD_NO_HANDLE, HUD_WINDOW_TYPE, name.as.string);
    if (context_changed)
        store_set(s->store, window, HUD_KEY_ON_CONTEXT_CHANGED, hud_bool(true));
    store_set(s->store, window, HUD_KEY_TITLE, title);
    store_set(s->store, window, HUD_KEY_WIDTH, width);
    store_set(s->store, window, HUD_KEY_HEIGHT, height);
    if (padding.type != HUD_VALUE_NONE)
        store_set(s->store, window, HUD_KEY_PADDING, padding);
    if (!title_bar.as.boolean)
        store_set(s->store, window, HUD_KEY_TITLE_BAR, title_bar);
    if (transparent.as.boolean)
        store_set(s->store, window, HUD_KEY_TRANSPARENT, transparent);
    session_write_revision(s, window);
    return true;
}

static bool window_close(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", NULL};
    hud_handle window;

    if (!session_only_members(s, params, members) || !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window))
        return false;
    store_delete(s->store, window);
    protocol_begin_object(s->writer);
    protocol_end_object(s->writer);
    return true;
}

static bool view_set(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "root", NULL};
    hud_handle window;
    size_t mark;

    if (!session_only_members(s, params, members) || !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window))
        return false;

    while (store_exists(s->store, store_first_child(s->store, window)))
        store_delete(s->store, store_first_child(s->store, window));
    store_set(s->store, window, HUD_KEY_RESIZED_ASKED, hud_none());

    const protocol_json *root = session_enter(s, params, "root", &mark);
    bool ok = root ? session_create_node(s, root, window, window, HUD_NO_HANDLE, true) : session_fail(s, "required");
    session_path_pop(s, mark);
    if (ok)
        session_write_revision(s, window);
    return ok;
}

static bool view_patch(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "ops", NULL};
    hud_handle window;
    size_t mark;

    if (!session_only_members(s, params, members) || !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window))
        return false;

    const protocol_json *ops = session_enter(s, params, "ops", &mark);
    protocol_iterator items = protocol_iterate(ops);
    hud_str key;
    const protocol_json *op;
    bool ok = session_require(s, ops, PROTOCOL_ARRAY);

    for (size_t i = 0; ok && protocol_next(&items, &key, &op); i++) {
        size_t op_mark = session_path_index(s, i);
        ok = session_apply_op(s, op, window);
        session_path_pop(s, op_mark);
    }
    session_path_pop(s, mark);
    if (ok)
        session_write_revision(s, window);
    return ok;
}

hud_value session_size_value(float size)
{
    return hud_number((double)(int64_t)((double)size * 1000 + 0.5) / 1000);
}

/* The value under the key if it changed after since, or NULL. */
static const hud_value *newer(const hud_session *s, hud_handle node, hud_key key, uint64_t since)
{
    const hud_value *value = store_get(s->store, node, (uint16_t)key);
    return value && store_value_revision(s->store, node, (uint16_t)key) > since ? value : NULL;
}

/* Writes the ID of the node, or null if it has none or is gone. */
static void write_id(hud_session *s, hud_handle node)
{
    hud_str id = store_id(s->store, node);
    protocol_value(s->writer, id.len ? hud_string(id) : hud_none());
}

/* The control's selected item, under HUD_KEY_SELECTED, or HUD_NO_HANDLE. */
static hud_handle selected_of(const hud_session *s, hud_handle control)
{
    const hud_value *selected = store_get(s->store, control, HUD_KEY_SELECTED);
    return selected && selected->type == HUD_VALUE_HANDLE ? selected->as.handle : HUD_NO_HANDLE;
}

/* Writes a scroll's position as "scroll", {"x", "y"}, 0 where it has none. */
static void write_scroll(hud_session *s, hud_handle node)
{
    static const hud_str names[] = {HUD_STR("x"), HUD_STR("y")};
    protocol_key(s->writer, HUD_STR("scroll"));
    protocol_begin_object(s->writer);
    for (int a = 0; a < 2; a++) {
        const hud_value *at = store_get(s->store, node, (uint16_t)(HUD_KEY_SCROLL_X + a));
        protocol_key(s->writer, names[a]);
        protocol_value(s->writer, session_size_value(at && at->type == HUD_VALUE_NUMBER ? (float)at->as.number : 0));
    }
    protocol_end_object(s->writer);
}

/* Writes "nodes" with the state of each node in the window that has an ID
   and state newer than since: for an edge section, the user's size as
   "size", which for one that opens is its open size, and whether one that
   opens is open, as "open", for a scroll, its position as "scroll",
   {"x", "y"}, for an item that opens, whether it is open, as "open", and
   for a control with a selection kept, by the host or as it was arranged,
   its selected item's ID as "selected", null for none, one gone, or one
   without an ID. Nothing if there is none. */
static void write_nodes(hud_session *s, hud_handle window, uint64_t since)
{
    bool any = false;
    hud_handle node = store_first_child(s->store, window);
    while (store_exists(s->store, node)) {
        const hud_value *area = store_get(s->store, node, HUD_KEY_AREA);
        bool section = area && area->as.number != (double)HUD_AREA_CENTER;
        bool opens = store_get(s->store, node, HUD_KEY_OPEN_SIZE) != NULL;
        const hud_value *size =
            section ? newer(s, node, opens ? HUD_KEY_OPEN_USER_SIZE : HUD_KEY_USER_SIZE, since) : NULL;
        const hud_type *type = session_type_of(s->store, node);
        const hud_value *open =
            (section && opens) || session_opens_itself(type) ? newer(s, node, HUD_KEY_OPEN, since) : NULL;
        bool scrolled = hud_has_key(type, HUD_KEY_SCROLL_X) &&
                        (newer(s, node, HUD_KEY_SCROLL_X, since) || newer(s, node, HUD_KEY_SCROLL_Y, since));
        const hud_value *selected = hud_has_key(type, HUD_KEY_SELECTED) ? newer(s, node, HUD_KEY_SELECTED, since) : NULL;
        if ((size || open || scrolled || selected) && store_id(s->store, node).len) {
            if (!any) {
                protocol_key(s->writer, HUD_STR("nodes"));
                protocol_begin_object(s->writer);
                any = true;
            }
            protocol_key(s->writer, store_id(s->store, node));
            protocol_begin_object(s->writer);
            if (size) {
                protocol_key(s->writer, HUD_STR("size"));
                protocol_value(s->writer, session_size_value((float)size->as.number));
            }
            if (open) {
                protocol_key(s->writer, HUD_STR("open"));
                protocol_value(s->writer, *open);
            }
            if (scrolled)
                write_scroll(s, node);
            if (selected) {
                hud_handle item = selected_of(s, node);
                protocol_key(s->writer, HUD_STR("selected"));
                write_id(s, hud_handle_equal(widgets_control(s->store, item), node) ? item : HUD_NO_HANDLE);
            }
            protocol_end_object(s->writer);
        }
        /* The next node in the tree, depth first. */
        hud_handle next = store_first_child(s->store, node);
        while (!store_exists(s->store, next) && !hud_handle_equal(node, window)) {
            next = store_next_sibling(s->store, node);
            node = store_parent(s->store, node);
        }
        node = next;
    }
    if (any)
        protocol_end_object(s->writer);
}

static bool state_get(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "since", NULL};
    static const struct {
        hud_str name;
        hud_key key;
    } values[] = {{HUD_STR("width"), HUD_KEY_WIDTH}, {HUD_STR("height"), HUD_KEY_HEIGHT}};
    hud_handle window;
    hud_value since = hud_none();

    if (!session_only_members(s, params, members) ||
        !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window) ||
        !session_scalar_member(s, params, "since", false, is_whole, "must be a whole number, zero or more", &since))
        return false;
    /* Without since, the context is always given. */
    bool given = since.type != HUD_VALUE_NONE;
    if (!given)
        since = hud_number(0);

    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("revision"));
    protocol_value(s->writer, hud_number((double)store_revision(s->store, window)));
    protocol_key(s->writer, HUD_STR("window"));
    protocol_begin_object(s->writer);
    for (size_t i = 0; i < sizeof values / sizeof *values; i++) {
        uint16_t key = (uint16_t)values[i].key;
        const hud_value *value = store_get(s->store, window, key);
        if (value && store_value_revision(s->store, window, key) > (uint64_t)since.as.number) {
            protocol_key(s->writer, values[i].name);
            protocol_value(s->writer, *value);
        }
    }
    protocol_end_object(s->writer);
    write_nodes(s, window, (uint64_t)since.as.number);
    session_write_context(s, window, !given, (uint64_t)since.as.number);
    protocol_end_object(s->writer);
    return true;
}

/* The most pixels on a side of a snapshot. */
enum { MAX_SNAPSHOT_SIDE = 8192 };

/* The window's size along one side in pixels, rounded, at least 1. Above
   MAX_SNAPSHOT_SIDE if it is too big. */
static int snapshot_side(const hud_session *s, hud_handle window, hud_key key, float scale)
{
    double side = store_get(s->store, window, (uint16_t)key)->as.number * scale + 0.5;
    if (!(side < MAX_SNAPSHOT_SIDE + 1))
        return MAX_SNAPSHOT_SIDE + 1;
    return side < 1 ? 1 : (int)side;
}

/* Writes the result up to the PNG, which session_snapshot_reply adds. */
static bool window_snapshot(hud_session *s, const protocol_json *params)
{
    static const char *const members[] = {"window", "scale", NULL};
    hud_handle window;
    hud_value scale = hud_number(1);

    if (!session_only_members(s, params, members) ||
        !session_node_member(s, params, "window", HUD_NO_HANDLE, true, &window) ||
        !session_scalar_member(s, params, "scale", false, is_scale, "must be a number from 0.5 to 4", &scale))
        return false;

    session_snapshot snapshot = {.window = window, .scale = (float)scale.as.number};
    snapshot.width = snapshot_side(s, window, HUD_KEY_WIDTH, snapshot.scale);
    snapshot.height = snapshot_side(s, window, HUD_KEY_HEIGHT, snapshot.scale);
    if (snapshot.width > MAX_SNAPSHOT_SIDE || snapshot.height > MAX_SNAPSHOT_SIDE) {
        session_path_key(s, HUD_STR("window"));
        return session_fail(s, "would be over 8192 pixels on a side at this scale");
    }

    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("revision"));
    protocol_value(s->writer, hud_number((double)store_revision(s->store, window)));
    protocol_key(s->writer, HUD_STR("width"));
    protocol_value(s->writer, hud_number(snapshot.width));
    protocol_key(s->writer, HUD_STR("height"));
    protocol_value(s->writer, hud_number(snapshot.height));
    protocol_key(s->writer, HUD_STR("png"));
    s->snapshot = snapshot;
    s->snapshot_pending = true;
    return true;
}

/* Loads or unloads a style sheet. */
static bool style_asset(hud_session *s, const protocol_json *params, bool load)
{
    static const char *const load_members[] = {"type", "name", "sheet", NULL};
    static const char *const unload_members[] = {"type", "name", NULL};

    if (!session_only_members(s, params, load ? load_members : unload_members) ||
        !(load ? session_load_sheet(s, params, false) : session_unload_sheet(s, params)))
        return false;
    protocol_begin_object(s->writer);
    protocol_end_object(s->writer);
    return true;
}

/* Checks an asset request: a style sheet, which is done here, or an image,
   which app then does. */
static bool asset(hud_session *s, const protocol_json *params, bool load)
{
    static const char *const load_members[] = {"type", "name", "path", NULL};
    static const char *const unload_members[] = {"type", "name", NULL};
    hud_value type, name, path = hud_none();

    if (!session_scalar_member(s, params, "type", true, session_is_string, "must be a string", &type))
        return false;
    if (hud_str_equal(type.as.string, HUD_STR("style")))
        return style_asset(s, params, load);
    if (!hud_str_equal(type.as.string, HUD_STR("image"))) {
        session_path_key(s, HUD_STR("type"));
        return session_fail(s, "must be \"image\" or \"style\"");
    }
    if (!session_only_members(s, params, load ? load_members : unload_members))
        return false;
    if (!session_scalar_member(s, params, "name", true, session_is_name, SESSION_NAME, &name))
        return false;
    if (name.as.string.len >= 4 && memcmp(name.as.string.data, "hud.", 4) == 0) {
        session_path_key(s, HUD_STR("name"));
        return session_fail(s, "names starting with \"hud.\" are reserved for the built-in icons");
    }
    if (load) {
        if (!session_scalar_member(s, params, "path", true, session_is_string, "must be an absolute path", &path))
            return false;
        size_t mark = session_path_key(s, HUD_STR("path"));
        if (!session_check_path(s, path))
            return false;
        session_path_pop(s, mark);
    }
    s->asset = (session_asset){load, name.as.string, path.as.string};
    s->asset_pending = true;
    return true;
}

static bool asset_load(hud_session *s, const protocol_json *params)
{
    return asset(s, params, true);
}

static bool asset_unload(hud_session *s, const protocol_json *params)
{
    return asset(s, params, false);
}

typedef struct {
    const char *name;
    bool (*run)(hud_session *s, const protocol_json *params);
} method;

static const method methods[] = {
    {"hud.initialize", initialize},
    {"window.open", window_open},
    {"window.close", window_close},
    {"view.set", view_set},
    {"view.patch", view_patch},
    {"state.get", state_get},
    {"window.snapshot", window_snapshot},
    {"asset.load", asset_load},
    {"asset.unload", asset_unload},
    {"style.set", style_set},
    {"focus.set", session_focus_set},
    {"context.near", session_context_near},
};

/* Messages */

static bool handle(hud_session *s, const protocol_message *message, protocol_status status)
{
    const method *m = NULL;
    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++)
        if (hud_str_equal(message->method, session_cstr(methods[i].name)))
            m = &methods[i];

    if (!m) {
        session_error_begin(s, PROTOCOL_METHOD_NOT_FOUND);
        session_add(s, HUD_STR("unknown method "));
        session_add_quoted(s, message->method);
        return false;
    }

    int next = CONNECTION_READY;
    bool allowed = m->run == initialize
                       ? state_next(&state_connection, s->connection, CONNECTION_INITIALIZE, &next)
                       : s->connection == CONNECTION_READY;
    if (!allowed) {
        session_error_begin(s, PROTOCOL_NOT_ALLOWED);
        session_add(s, session_cstr(m->name));
        session_add(s, HUD_STR(" is not allowed while "));
        session_add(s, session_cstr(state_name(&state_connection, s->connection)));
        return false;
    }
    if (status == PROTOCOL_INVALID_PARAMS) {
        session_path_key(s, HUD_STR("params"));
        return session_fail(s, "must be an object");
    }

    protocol_begin_result(s->writer, message->id);
    store_begin(s->store);
    style_begin(s->style);
    bool follow = s->follow;
    bool ok = m->run(s, message->params);
    if (ok) {
        store_commit(s->store);
        style_commit(s->style);
        s->connection = next;
    } else {
        store_rollback(s->store);
        style_rollback(s->style);
        s->follow = follow;
    }
    return ok;
}

/* hud's own style sheet, assets/hud.json, from session_hud_sheet up to
   session_hud_sheet_end, in session_sheet.c. */
extern const char session_hud_sheet[], session_hud_sheet_end[];

/* Loads hud's own sheet as any other is loaded, from a message that gives it. */
static void load_hud_sheet(hud_session *s)
{
    static const char before[] = "{\"jsonrpc\":\"2.0\",\"method\":\"asset.load\",\"params\":{\"name\":\"hud\",\"sheet\":";
    static const char after[] = "}}";
    size_t len = (size_t)(session_hud_sheet_end - session_hud_sheet);
    char *line = hud_realloc(NULL, sizeof before + len + sizeof after, 1);
    memcpy(line, before, sizeof before - 1);
    memcpy(line + sizeof before - 1, session_hud_sheet, len);
    memcpy(line + sizeof before - 1 + len, after, sizeof after);
    protocol_message message;
    protocol_status status = protocol_parse((hud_str){line, sizeof before - 1 + len + sizeof after - 1}, &message);
    if (status != PROTOCOL_OK || !session_load_sheet(s, message.params, true))
        fprintf(stderr, "hud: hud's own style sheet: %.*s\n", (int)s->message.len, s->message.data);
    protocol_message_free(&message);
    free(line);
}

hud_session *session_new(hud_store *store, hud_style *style)
{
    hud_session *s = hud_realloc(NULL, 1, sizeof *s);
    *s = (hud_session){.store = store, .style = style, .writer = protocol_writer_new(),
                       .connection = CONNECTION_WAITING, .follow = true};
    load_hud_sheet(s);
    return s;
}

void session_free(hud_session *s)
{
    if (!s)
        return;
    protocol_writer_free(s->writer);
    session_free_context(s);
    if (s->asset_pending)
        protocol_message_free(&s->asset_message);
    free(s->list);
    free(s);
}

hud_str session_receive(hud_session *s, hud_str line)
{
    protocol_message message;
    protocol_status status = protocol_parse(line, &message);
    /* JSON-RPC answers these even without an id. */
    bool always_reply = status == PROTOCOL_PARSE_ERROR || status == PROTOCOL_INVALID_REQUEST;
    hud_str reply = {"", 0};
    bool ok = false;

    s->path.len = 0;
    s->snapshot_pending = false;
    s->near_pending = false;
    if (s->asset_pending)
        protocol_message_free(&s->asset_message);
    s->asset_pending = false;
    if (always_reply) {
        session_error_begin(s, status);
        session_add(s, status == PROTOCOL_PARSE_ERROR ? HUD_STR("not valid JSON")
                                              : HUD_STR("not a valid JSON-RPC 2.0 request"));
    } else {
        ok = handle(s, &message, status);
    }

    /* Without an id, a snapshot is checked but not drawn. With one, its reply
       waits for session_snapshot_reply. */
    if (!message.id)
        s->snapshot_pending = s->near_pending = false;
    if (ok && message.id) {
        if (!s->snapshot_pending && !s->asset_pending && !s->near_pending)
            reply = protocol_finish(s->writer);
    } else if (!ok && (message.id || always_reply)) {
        protocol_write_error(s->writer, message.id, s->code, (hud_str){s->message.data, s->message.len});
        reply = protocol_finish(s->writer);
    } else if (!ok) {
        fprintf(stderr, "hud: %.*s\n", (int)s->message.len, s->message.data);
    }
    /* A waiting asset request keeps its message, for its id and strings. */
    if (s->asset_pending)
        s->asset_message = message;
    else
        protocol_message_free(&message);
    return reply;
}

bool session_snapshot_pending(const hud_session *s, session_snapshot *snapshot)
{
    if (s->snapshot_pending)
        *snapshot = s->snapshot;
    return s->snapshot_pending;
}

hud_str session_snapshot_reply(hud_session *s, const uint8_t *png, size_t len)
{
    if (!s->snapshot_pending)
        return (hud_str){"", 0};
    s->snapshot_pending = false;
    protocol_base64(s->writer, png, len);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

bool session_asset_pending(const hud_session *s, session_asset *asset)
{
    if (s->asset_pending)
        *asset = s->asset;
    return s->asset_pending;
}

hud_str session_asset_reply(hud_session *s, const char *error, float width, float height)
{
    hud_str reply = {"", 0};
    if (!s->asset_pending)
        return reply;
    s->asset_pending = false;
    const protocol_json *id = s->asset_message.id;
    if (error) {
        s->path.len = 0;
        session_path_key(s, s->asset.load ? HUD_STR("path") : HUD_STR("name"));
        session_fail(s, error);
        if (id) {
            protocol_write_error(s->writer, id, s->code, (hud_str){s->message.data, s->message.len});
            reply = protocol_finish(s->writer);
        } else {
            fprintf(stderr, "hud: %.*s\n", (int)s->message.len, s->message.data);
        }
    } else if (id) {
        protocol_begin_result(s->writer, id);
        protocol_begin_object(s->writer);
        if (s->asset.load) {
            protocol_key(s->writer, HUD_STR("width"));
            protocol_value(s->writer, session_size_value(width));
            protocol_key(s->writer, HUD_STR("height"));
            protocol_value(s->writer, session_size_value(height));
        }
        protocol_end_object(s->writer);
        reply = protocol_finish(s->writer);
    }
    protocol_message_free(&s->asset_message);
    return reply;
}

/* Events */

void session_begin_event(hud_session *s, hud_handle window)
{
    protocol_begin_event(s->writer);
    protocol_begin_object(s->writer);
    protocol_key(s->writer, HUD_STR("window"));
    protocol_value(s->writer, hud_string(store_id(s->store, window)));
    protocol_key(s->writer, HUD_STR("revision"));
    protocol_value(s->writer, hud_number((double)store_revision(s->store, window)));
}

static void write_type(hud_session *s, hud_str type)
{
    protocol_key(s->writer, HUD_STR("type"));
    protocol_value(s->writer, hud_string(type));
}

static hud_str finish_event(hud_session *s, hud_str type)
{
    write_type(s, type);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_click(hud_session *s, hud_handle node)
{
    const hud_value *on = store_get(s->store, node, HUD_KEY_ON_CLICK);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, node));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, node)));
    return finish_event(s, HUD_STR("click"));
}

hud_str session_resized(hud_session *s, hud_handle node, float width, float height, bool dragging)
{
    const hud_value *on = store_get(s->store, node, HUD_KEY_ON_RESIZED);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, node));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, node)));
    write_type(s, HUD_STR("resized"));
    protocol_key(s->writer, HUD_STR("width"));
    protocol_value(s->writer, session_size_value(width));
    protocol_key(s->writer, HUD_STR("height"));
    protocol_value(s->writer, session_size_value(height));
    protocol_key(s->writer, HUD_STR("dragging"));
    protocol_value(s->writer, hud_bool(dragging));
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_open_changed(hud_session *s, hud_handle node, bool open)
{
    const hud_value *on = store_get(s->store, node, HUD_KEY_ON_OPEN_CHANGED);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, node));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, node)));
    write_type(s, HUD_STR("open_changed"));
    protocol_key(s->writer, HUD_STR("open"));
    protocol_value(s->writer, hud_bool(open));
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_selected(hud_session *s, hud_handle control)
{
    const hud_value *on = store_get(s->store, control, HUD_KEY_ON_SELECTED);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, control));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, control)));
    write_type(s, HUD_STR("selected"));
    protocol_key(s->writer, HUD_STR("selected"));
    write_id(s, selected_of(s, control));
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_activated(hud_session *s, hud_handle tree, hud_handle item)
{
    const hud_value *on = store_get(s->store, tree, HUD_KEY_ON_ACTIVATED);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, tree));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, tree)));
    write_type(s, HUD_STR("activated"));
    protocol_key(s->writer, HUD_STR("item"));
    write_id(s, item);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_close(hud_session *s, hud_handle tab)
{
    hud_handle tabs = store_parent(s->store, tab);
    const hud_value *on = store_get(s->store, tabs, HUD_KEY_ON_CLOSE);
    if (!on || !on->as.boolean)
        return (hud_str){"", 0};
    session_begin_event(s, store_root(s->store, tabs));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, tabs)));
    write_type(s, HUD_STR("close"));
    protocol_key(s->writer, HUD_STR("tab"));
    write_id(s, tab);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

/* Writes a drop event on the target up to its kind. */
static void begin_drop(hud_session *s, hud_handle target, hud_value kind)
{
    session_begin_event(s, store_root(s->store, target));
    protocol_key(s->writer, HUD_STR("node"));
    protocol_value(s->writer, hud_string(store_id(s->store, target)));
    write_type(s, HUD_STR("drop"));
    protocol_key(s->writer, HUD_STR("kind"));
    protocol_value(s->writer, kind);
}

/* Ends a drop event with where it lands and its action. */
static hud_str end_drop(hud_session *s, bool between, hud_handle before, bool copy)
{
    if (between) {
        /* A child without an ID is named by the next one with one. */
        while (store_exists(s->store, before) && !store_id(s->store, before).len)
            before = store_next_sibling(s->store, before);
        protocol_key(s->writer, HUD_STR("before"));
        protocol_value(s->writer, store_exists(s->store, before) ? hud_string(store_id(s->store, before)) : hud_none());
    }
    protocol_key(s->writer, HUD_STR("action"));
    protocol_value(s->writer, hud_string(copy ? HUD_STR("copy") : HUD_STR("move")));
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

hud_str session_drop(hud_session *s, hud_handle target, hud_handle source, bool between, hud_handle before,
                     bool copy)
{
    const hud_value *kind = store_get(s->store, source, HUD_KEY_DRAG);
    if (!store_exists(s->store, target) || !kind || kind->type != HUD_VALUE_STRING)
        return (hud_str){"", 0};
    begin_drop(s, target, *kind);
    protocol_key(s->writer, HUD_STR("source"));
    protocol_value(s->writer, hud_string(store_id(s->store, source)));
    /* IDs are per window, so a source from another window needs its window too. */
    hud_handle window = store_root(s->store, source);
    if (!hud_handle_equal(window, store_root(s->store, target))) {
        protocol_key(s->writer, HUD_STR("source_window"));
        protocol_value(s->writer, hud_string(store_id(s->store, window)));
    }
    return end_drop(s, between, before, copy);
}

hud_str session_drop_files(hud_session *s, hud_handle target, bool between, hud_handle before, const hud_str *paths,
                           size_t count)
{
    if (!store_exists(s->store, target) || !count)
        return (hud_str){"", 0};
    begin_drop(s, target, hud_string(HUD_STR(HUD_KIND_FILES)));
    protocol_key(s->writer, HUD_STR("paths"));
    protocol_strings(s->writer, paths, count);
    /* The files stay where they are: a program told they moved may delete them. */
    return end_drop(s, between, before, true);
}

hud_str session_system_theme(hud_session *s, bool dark)
{
    s->system_dark = dark;
    style_theme theme = dark ? STYLE_DARK : STYLE_LIGHT;
    if (!s->follow || style_get_theme(s->style) == theme)
        return (hud_str){"", 0};
    style_set_theme(s->style, theme);
    /* The host learns the theme from hud.initialize first. */
    if (s->connection != CONNECTION_READY)
        return (hud_str){"", 0};
    protocol_begin_event(s->writer);
    protocol_begin_object(s->writer);
    write_type(s, HUD_STR("theme_changed"));
    write_theme(s);
    protocol_end_object(s->writer);
    return protocol_finish(s->writer);
}

bool session_follows_system(const hud_session *s)
{
    return s->follow;
}

hud_str session_close_requested(hud_session *s, hud_handle window)
{
    if (!store_exists(s->store, window))
        return (hud_str){"", 0};
    session_begin_event(s, window);
    return finish_event(s, HUD_STR("close_requested"));
}
