#include "session_private.h"

#include "layout.h"
#include "primitives.h"
#include "widgets.h"

#include <stdlib.h>
#include <string.h>

/* Types */

static const hud_type *type_by_name(hud_str name)
{
    const hud_type *type = layout_type(name);
    if (!type)
        type = widgets_type(name);
    if (!type)
        type = primitives_type(name);
    return type;
}

const hud_type *session_type_of(const hud_store *store, hud_handle node)
{
    uint16_t id = store_type(store, node);
    const hud_type *type = layout_type_by_id(id);
    if (!type)
        type = widgets_type_by_id(id);
    if (!type)
        type = primitives_type_by_id(id);
    return type;
}

bool session_parse_color(hud_str text, uint32_t *color)
{
    uint32_t value = 0;

    if ((text.len != 7 && text.len != 9) || text.data[0] != '#')
        return false;
    for (size_t i = 1; i < text.len; i++) {
        char c = text.data[i];
        uint32_t digit;
        if (c >= '0' && c <= '9')
            digit = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            digit = (uint32_t)(c - 'A' + 10);
        else
            return false;
        value = value << 4 | digit;
    }
    *color = text.len == 7 ? value << 8 | 0xFF : value;
    return true;
}

static bool is_dock(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == layout_type(HUD_STR("dock"))->id;
}

/* Keys only a child of a dock may have, besides the area. */
static const hud_key section_keys[] = {HUD_KEY_RESIZABLE, HUD_KEY_MIN,     HUD_KEY_MAX,    HUD_KEY_OPEN_SIZE,
                                       HUD_KEY_OPEN,      HUD_KEY_OPEN_AS, HUD_KEY_OPEN_ON};

static bool for_dock_child(uint16_t key)
{
    for (size_t i = 0; i < sizeof section_keys / sizeof *section_keys; i++)
        if (key == section_keys[i])
            return true;
    return key == HUD_KEY_AREA;
}

static bool is_canvas(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == layout_type(HUD_STR("canvas"))->id;
}

static bool is_position(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number >= -(double)HUD_MAX_SIZE && v.as.number <= (double)HUD_MAX_SIZE;
}

#define POSITION "must be a number from -1000000 to 1000000"
#define COLOR "must be a color, \"#RRGGBB\" or \"#RRGGBBAA\", or a token, \"$name\""
#define PATH "must be an absolute path"

/* The names of the hud_area, hud_open_as and hud_open_on values, in order. */
static const hud_str area_names[] = {
    HUD_STR("center"), HUD_STR("top"), HUD_STR("bottom"), HUD_STR("left"), HUD_STR("right"),
};
static const hud_str open_as_names[] = {HUD_STR("displace"), HUD_STR("overlay")};
static const hud_str open_on_names[] = {HUD_STR("host"), HUD_STR("hover")};
static const hud_str axis_names[] = {HUD_STR("vertical"), HUD_STR("horizontal"), HUD_STR("both")};
/* The built-in fonts, in the order of text_font. The names are permanent. */
static const hud_str font_names[] = {HUD_STR("hud.sans"), HUD_STR("hud.mono")};

/* Turns a name into its index among the names. */
static bool parse_name(hud_value value, const hud_str *names, size_t count, hud_value *index)
{
    for (size_t i = 0; value.type == HUD_VALUE_STRING && i < count; i++) {
        if (hud_str_equal(value.as.string, names[i])) {
            *index = hud_number((double)i);
            return true;
        }
    }
    return false;
}

/* What is wrong with a node of the type as a child of the parent: an item
   is only ever in its control, or for a tree item also in another, and a
   control has nothing else (architecture 7.11). NULL if nothing is. */
static const char *misplaced(const hud_store *store, hud_handle parent, const hud_type *type)
{
    static const struct {
        hud_str item, control;
        bool nests;
        const char *outside, *other;
    } controls[] = {
        {HUD_STR("tab"), HUD_STR("tabs"), false, "a tab must be a child of a tabs", "a child of a tabs must be a tab"},
        {HUD_STR("accordion_item"), HUD_STR("accordion"), false, "an accordion_item must be a child of an accordion",
         "a child of an accordion must be an accordion_item"},
        {HUD_STR("tree_item"), HUD_STR("tree"), true, "a tree_item must be a child of a tree or a tree_item",
         "a child of a tree must be a tree_item"},
    };
    uint16_t parent_type = store_type(store, parent);
    for (size_t i = 0; i < sizeof controls / sizeof *controls; i++) {
        bool item = hud_str_equal(type->name, controls[i].item);
        uint16_t item_type = widgets_type(controls[i].item)->id;
        bool in_control = parent_type == widgets_type(controls[i].control)->id;
        if (item && !in_control && !(controls[i].nests && parent_type == item_type))
            return controls[i].outside;
        if (!item && in_control)
            return controls[i].other;
    }
    return NULL;
}

bool session_opens_itself(const hud_type *type)
{
    for (size_t i = 0; type && i < type->property_count; i++)
        if (type->properties[i].key == HUD_KEY_OPEN)
            return true;
    return false;
}

static bool cannot_have_children(hud_session *s, const hud_type *type)
{
    session_fail(s, "");
    session_add(s, type->name);
    session_add(s, HUD_STR(" cannot have children"));
    return false;
}

/* Properties */

/* Reads a color, or "$" and the name of a token, which is kept as its
   name. The path names it. */
static bool parse_color_value(hud_session *s, hud_value value, hud_value *out)
{
    uint32_t color;
    if (value.type == HUD_VALUE_STRING && value.as.string.len > 1 && value.as.string.data[0] == '$') {
        hud_str name = {value.as.string.data + 1, value.as.string.len - 1};
        if (!style_has_token(s->style, name))
            return session_fail_quoted(s, "unknown token ", value.as.string);
        *out = hud_string(name);
        return true;
    }
    if (value.type != HUD_VALUE_STRING || !session_parse_color(value.as.string, &color))
        return session_fail(s, COLOR);
    *out = hud_number(color);
    return true;
}

/* Reads a color member of an object. The path names the object. */
static bool color_member(hud_session *s, const protocol_json *json, const char *name, hud_value *out)
{
    size_t mark;
    const protocol_json *member = session_enter(s, json, name, &mark);
    bool ok = member ? parse_color_value(s, protocol_scalar(member), out) : session_fail(s, "required");
    session_path_pop(s, mark);
    return ok;
}

/* Reads a shadow: an object with x, y, blur and color, or false for none. */
static bool parse_shadow(hud_session *s, const protocol_json *json, session_value *values)
{
    static const char *const members[] = {"x", "y", "blur", "color", NULL};
    hud_value value = protocol_scalar(json), x = hud_none(), y = hud_none(), blur = hud_none(), color;

    if (protocol_kind_of(json) == PROTOCOL_SCALAR && value.type == HUD_VALUE_BOOL && !value.as.boolean) {
        /* false is a shadow with no color, so none shows. */
        values[0].value = hud_number(0);
        return true;
    }
    if (protocol_kind_of(json) != PROTOCOL_OBJECT)
        return session_fail(s, "must be an object with x, y, blur and color, false or null");
    if (!session_only_members(s, json, members) ||
        !session_scalar_member(s, json, "x", true, is_position, POSITION, &x) ||
        !session_scalar_member(s, json, "y", true, is_position, POSITION, &y) ||
        !session_scalar_member(s, json, "blur", true, session_is_size, SESSION_SIZE, &blur) ||
        !color_member(s, json, "color", &color))
        return false;
    values[0].value = color;
    values[1].value = x;
    values[2].value = y;
    values[3].value = blur;
    return true;
}

/* Reads a border: an object with width and color. */
static bool parse_border(hud_session *s, const protocol_json *json, session_value *values)
{
    static const char *const members[] = {"width", "color", NULL};
    hud_value width = hud_none(), color;

    if (protocol_kind_of(json) != PROTOCOL_OBJECT)
        return session_fail(s, "must be an object with width and color, or null");
    if (!session_only_members(s, json, members) ||
        !session_scalar_member(s, json, "width", true, session_is_size, SESSION_SIZE, &width) ||
        !color_member(s, json, "color", &color))
        return false;
    values[0].value = color;
    values[1].value = width;
    return true;
}

/* Reads a scroll's position: an object with x, y or both. Sets only the
   keys of those given, so the other stays as it is. */
static bool parse_scroll(hud_session *s, const protocol_json *json, session_value *values, size_t *count)
{
    static const char *const members[] = {"x", "y", NULL};
    hud_value at[2] = {hud_none(), hud_none()};

    if (protocol_kind_of(json) != PROTOCOL_OBJECT)
        return session_fail(s, "must be an object with x, y or both, or null");
    if (!session_only_members(s, json, members) ||
        !session_scalar_member(s, json, "x", false, session_is_size, SESSION_SIZE, &at[0]) ||
        !session_scalar_member(s, json, "y", false, session_is_size, SESSION_SIZE, &at[1]))
        return false;
    *count = 0;
    for (int a = 0; a < 2; a++)
        if (at[a].type != HUD_VALUE_NONE)
            values[(*count)++] = (session_value){(uint16_t)(HUD_KEY_SCROLL_X + a), at[a]};
    return true;
}

/* Checks a kind of drag. A target may also take files from other programs.
   The path names it. */
static bool check_kind(hud_session *s, hud_value value, bool target)
{
    if (!session_is_name(value))
        return session_fail(s, SESSION_NAME);
    hud_str kind = value.as.string;
    if (memchr(kind.data, 0, kind.len))
        return session_fail(s, "must not contain a NUL character");
    if (kind.len >= 4 && memcmp(kind.data, "hud.", 4) == 0 && !(target && hud_str_equal(kind, HUD_STR(HUD_KIND_FILES))))
        return session_fail_quoted(s, "kinds starting with \"hud.\" are reserved for hud: ", kind);
    return true;
}

/* Whether the path is absolute in the system's own form: from a drive or a
   share on Windows, and from the root elsewhere. */
static bool is_absolute(hud_str path)
{
#ifdef _WIN32
    char drive = path.len >= 3 ? path.data[0] : 0;
    if (((drive >= 'A' && drive <= 'Z') || (drive >= 'a' && drive <= 'z')) && path.data[1] == ':' &&
        (path.data[2] == '\\' || path.data[2] == '/'))
        return true;
    return path.len >= 3 && path.data[0] == '\\' && path.data[1] == '\\';
#else
    return path.len && path.data[0] == '/';
#endif
}

bool session_check_path(hud_session *s, hud_value value)
{
    if (!session_is_string(value) || !is_absolute(value.as.string))
        return session_fail(s, PATH);
    if (memchr(value.as.string.data, 0, value.as.string.len))
        return session_fail(s, "must not contain a NUL character");
    return true;
}

/* Reads a list: the kinds a node accepts, or the paths of the files it
   drags. They are kept as one string, each followed by a NUL byte. */
static bool parse_list(hud_session *s, const hud_property *property, const protocol_json *json, hud_value *out)
{
    bool paths = property->kind == HUD_PROPERTY_PATHS;
    protocol_iterator items = protocol_iterate(json);
    if (protocol_kind_of(json) != PROTOCOL_ARRAY || (paths && !items.remaining))
        return session_fail(s, paths ? "must be a list of one or more absolute paths, or null"
                                     : "must be a list of kinds, or null");
    hud_str key;
    const protocol_json *item;
    size_t len = 0;
    bool ok = true;
    for (size_t i = 0; ok && protocol_next(&items, &key, &item); i++) {
        size_t mark = session_path_index(s, i);
        hud_value value = protocol_scalar(item);
        if (protocol_kind_of(item) != PROTOCOL_SCALAR)
            ok = session_fail(s, paths ? PATH : SESSION_NAME);
        else
            ok = paths ? session_check_path(s, value) : check_kind(s, value, true);
        if (ok) {
            if (len + value.as.string.len + 1 > s->list_capacity) {
                s->list_capacity = 2 * (len + value.as.string.len + 1);
                s->list = hud_realloc(s->list, s->list_capacity, 1);
            }
            memcpy(s->list + len, value.as.string.data, value.as.string.len);
            len += value.as.string.len;
            s->list[len++] = 0;
        }
        session_path_pop(s, mark);
    }
    *out = hud_string((hud_str){len ? s->list : "", len});
    return ok;
}

bool session_parse_property(hud_session *s, const hud_property *property, const protocol_json *json,
                            session_value *values, size_t *count)
{
    hud_value value = protocol_scalar(json);

    /* The keys it sets, each none until read. */
    *count = property->kind == HUD_PROPERTY_SHADOW                                           ? 4
             : property->kind == HUD_PROPERTY_BORDER || property->kind == HUD_PROPERTY_SCROLL ? 2
                                                                                              : 1;
    for (size_t i = 0; i < *count; i++)
        values[i] = (session_value){(uint16_t)((size_t)property->key + i), hud_none()};
    if (protocol_kind_of(json) == PROTOCOL_SCALAR && value.type == HUD_VALUE_NONE)
        return true; /* null restores the default */

    switch (property->kind) {
    case HUD_PROPERTY_BOOL:
        if (value.type != HUD_VALUE_BOOL)
            return session_fail(s, "must be true or false");
        break;
    case HUD_PROPERTY_SIZE:
        if (!session_is_size(value))
            return session_fail(s, SESSION_SIZE);
        break;
    case HUD_PROPERTY_POSITION:
        if (!is_position(value))
            return session_fail(s, POSITION);
        break;
    case HUD_PROPERTY_ELEVATION:
        if (value.type != HUD_VALUE_NUMBER || !(value.as.number >= -(double)HUD_MAX_ELEVATION) ||
            !(value.as.number <= (double)HUD_MAX_ELEVATION))
            return session_fail(s, "must be a number from -24 to 24");
        break;
    case HUD_PROPERTY_COLOR:
        if (!parse_color_value(s, value, &value))
            return false;
        break;
    case HUD_PROPERTY_STRING:
        if (value.type != HUD_VALUE_STRING)
            return session_fail(s, "must be a string");
        break;
    case HUD_PROPERTY_NAME:
        if (!session_is_name(value))
            return session_fail(s, SESSION_NAME);
        break;
    case HUD_PROPERTY_OPACITY:
        if (value.type != HUD_VALUE_NUMBER || !(value.as.number >= 0) || !(value.as.number <= 1))
            return session_fail(s, "must be a number from 0 to 1");
        break;
    case HUD_PROPERTY_KIND:
        if (!check_kind(s, value, false))
            return false;
        break;
    case HUD_PROPERTY_KINDS:
    case HUD_PROPERTY_PATHS:
        if (!parse_list(s, property, json, &value))
            return false;
        break;
    case HUD_PROPERTY_AREA:
        if (!parse_name(value, area_names, sizeof area_names / sizeof *area_names, &value))
            return session_fail(s, "must be \"top\", \"bottom\", \"left\", \"right\" or \"center\"");
        break;
    case HUD_PROPERTY_OPEN_AS:
        if (!parse_name(value, open_as_names, sizeof open_as_names / sizeof *open_as_names, &value))
            return session_fail(s, "must be \"displace\" or \"overlay\"");
        break;
    case HUD_PROPERTY_OPEN_ON:
        if (!parse_name(value, open_on_names, sizeof open_on_names / sizeof *open_on_names, &value))
            return session_fail(s, "must be \"host\" or \"hover\"");
        break;
    case HUD_PROPERTY_AXIS:
        if (!parse_name(value, axis_names, sizeof axis_names / sizeof *axis_names, &value))
            return session_fail(s, "must be \"vertical\", \"horizontal\" or \"both\"");
        break;
    case HUD_PROPERTY_SCROLL:
        return parse_scroll(s, json, values, count);
    case HUD_PROPERTY_FONT:
        if (!parse_name(value, font_names, sizeof font_names / sizeof *font_names, &value))
            return session_fail(s, "must be \"hud.sans\" or \"hud.mono\"");
        break;
    case HUD_PROPERTY_ITEM:
        if (!session_is_name(value))
            return session_fail(s, "must be an id, or null");
        break;
    case HUD_PROPERTY_STYLE:
        if (!session_is_name(value))
            return session_fail(s, SESSION_NAME);
        if (!style_has_style(s->style, value.as.string))
            return session_fail_quoted(s, "unknown style ", value.as.string);
        break;
    case HUD_PROPERTY_SHADOW:
        return parse_shadow(s, json, values);
    case HUD_PROPERTY_BORDER:
        return parse_border(s, json, values);
    }
    values[0].value = value;
    return true;
}

/* Nodes */

/* Sets a property from the host. The path names it. */
static bool set_property(hud_session *s, const hud_type *type, hud_handle node, hud_str name,
                         const protocol_json *json)
{
    const hud_property *property = hud_find_property(type, name);
    session_value values[SESSION_MAX_KEYS];
    size_t count;

    if (!property) {
        session_fail(s, "not a property of ");
        session_add(s, type->name);
        return false;
    }
    if (for_dock_child((uint16_t)property->key) && !(property->key == HUD_KEY_OPEN && session_opens_itself(type)) &&
        !is_dock(s->store, store_parent(s->store, node)))
        return session_fail(s, "needs the parent to be a dock");
    if ((property->key == HUD_KEY_X || property->key == HUD_KEY_Y) && !is_canvas(s->store, store_parent(s->store, node)))
        return session_fail(s, "needs the parent to be a canvas");
    /* A drop event names its source and target by ID. */
    bool is_null = protocol_kind_of(json) == PROTOCOL_SCALAR && protocol_scalar(json).type == HUD_VALUE_NONE;
    if ((property->key == HUD_KEY_DRAG || property->key == HUD_KEY_DROP) && !is_null && !store_id(s->store, node).len)
        return session_fail(s, "needs the node to have an id");
    if (!session_parse_property(s, property, json, values, &count))
        return false;
    /* An item is one of the node's own, and the one it had before is
       forgotten (architecture 7.11). null is kept as none, so state.get
       reports the change. */
    if (property->kind == HUD_PROPERTY_ITEM && values[0].value.type == HUD_VALUE_STRING) {
        hud_str id = values[0].value.as.string;
        hud_handle item = store_find(s->store, store_root(s->store, node), id);
        if (!hud_handle_equal(widgets_control(s->store, item), node))
            return session_fail_quoted(s, "no item of it has the id ", id);
        values[0].value = hud_handle_value(item);
    }
    if (property->kind == HUD_PROPERTY_ITEM) {
        if (values[0].value.type == HUD_VALUE_NONE)
            values[0].value = hud_handle_value(HUD_NO_HANDLE);
        store_set(s->store, node, HUD_KEY_SELECTED_AT, hud_none());
    }
    for (size_t i = 0; i < count; i++)
        store_set(s->store, node, values[i].key, values[i].value);

    /* Setting the size a section is resized along replaces the user's. */
    const hud_value *area = store_get(s->store, node, HUD_KEY_AREA);
    bool vertical = area && (area->as.number == (double)HUD_AREA_TOP || area->as.number == (double)HUD_AREA_BOTTOM);
    if (property->key == (vertical ? HUD_KEY_HEIGHT : HUD_KEY_WIDTH))
        store_set(s->store, node, HUD_KEY_USER_SIZE, hud_none());
    /* And setting the open size replaces the user's open size. */
    if (property->key == HUD_KEY_OPEN_SIZE)
        store_set(s->store, node, HUD_KEY_OPEN_USER_SIZE, hud_none());
    return true;
}

static bool set_events(hud_session *s, const hud_type *type, hud_handle node, const protocol_json *json)
{
    protocol_iterator items = protocol_iterate(json);
    hud_str key;
    const protocol_json *item;
    bool ok = session_require(s, json, PROTOCOL_ARRAY);

    /* An event names its node by ID, so the host must be able to tell which. */
    if (ok && items.remaining && !store_id(s->store, node).len)
        return session_fail(s, "needs the node to have an id");
    for (size_t i = 0; ok && protocol_next(&items, &key, &item); i++) {
        size_t mark = session_path_index(s, i);
        hud_value name = protocol_scalar(item);
        const hud_event *event = session_is_string(name) ? hud_find_event(type, name.as.string) : NULL;

        if (event) {
            store_set(s->store, node, (uint16_t)event->key, hud_bool(true));
            if (event->key == HUD_KEY_ON_RESIZED)
                store_set(s->store, store_root(s->store, node), HUD_KEY_RESIZED_ASKED, hud_bool(true));
        } else if (!session_is_string(name)) {
            ok = session_fail(s, "must be a string");
        } else {
            ok = session_fail(s, "");
            session_add(s, type->name);
            session_add(s, HUD_STR(" has no event "));
            session_add_quoted(s, name.as.string);
        }
        session_path_pop(s, mark);
    }
    return ok;
}

static bool add_children(hud_session *s, const hud_type *type, hud_handle node, hud_handle window,
                         const protocol_json *json)
{
    protocol_iterator items = protocol_iterate(json);
    hud_str key;
    const protocol_json *item;

    if (!type->has_children)
        return cannot_have_children(s, type);
    bool ok = session_require(s, json, PROTOCOL_ARRAY);
    for (size_t i = 0; ok && protocol_next(&items, &key, &item); i++) {
        size_t mark = session_path_index(s, i);
        ok = session_create_node(s, item, window, node, HUD_NO_HANDLE, false);
        session_path_pop(s, mark);
    }
    return ok;
}

/* Creates the node that json describes, and everything in it, at the given
   place. The path names json. */
bool session_create_node(hud_session *s, const protocol_json *json, hud_handle window,
                         hud_handle parent, hud_handle before, bool must_be_layout)
{
    hud_value type_name = hud_none(), id = hud_string(HUD_STR(""));
    size_t mark;

    if (!session_require(s, json, PROTOCOL_OBJECT) ||
        !session_scalar_member(s, json, "type", true, session_is_string, "must be a string", &type_name))
        return false;

    const hud_type *type = type_by_name(type_name.as.string);
    if (!type || (must_be_layout && !layout_type(type_name.as.string))) {
        session_path_key(s, HUD_STR("type"));
        return session_fail_quoted(s, type ? "must be a layout, not " : "unknown type ", type_name.as.string);
    }
    const char *problem = misplaced(s->store, parent, type);
    if (problem) {
        session_path_key(s, HUD_STR("type"));
        return session_fail(s, problem);
    }

    if (!session_scalar_member(s, json, "id", false, session_is_name, SESSION_NAME, &id))
        return false;
    if (store_exists(s->store, store_find(s->store, window, id.as.string))) {
        session_path_key(s, HUD_STR("id"));
        session_fail_quoted(s, "", id.as.string);
        session_add(s, HUD_STR(" is already used in this window"));
        return false;
    }

    hud_handle node = store_create(s->store, parent, before, type->id, id.as.string);
    hud_str key;
    const protocol_json *value;
    bool ok = true;

    /* An item names a child, so it is set after them. */
    for (int pass = 0; pass < 2; pass++) {
        protocol_iterator members = protocol_iterate(json);
        while (ok && protocol_next(&members, &key, &value)) {
            const hud_property *property = hud_find_property(type, key);
            if (hud_str_equal(key, HUD_STR("type")) || hud_str_equal(key, HUD_STR("id")) ||
                (property && property->kind == HUD_PROPERTY_ITEM) != (pass == 1))
                continue;
            mark = session_path_key(s, key);
            if (hud_str_equal(key, HUD_STR("on")))
                ok = set_events(s, type, node, value);
            else if (hud_str_equal(key, HUD_STR("children")))
                ok = add_children(s, type, node, window, value);
            else
                ok = set_property(s, type, node, key, value);
            session_path_pop(s, mark);
        }
    }
    return ok;
}

/* Patch operations. The path names the operation. */

/* Reads where a node goes: a parent that can have children, and optionally a
   child of it to go before. moving is the node being moved, if any. */
static bool place_members(hud_session *s, const protocol_json *op, hud_handle window,
                          hud_handle moving, hud_handle *parent, hud_handle *before)
{
    if (!session_node_member(s, op, "parent", window, true, parent) ||
        !session_node_member(s, op, "before", window, false, before))
        return false;

    const hud_type *type = session_type_of(s->store, *parent);
    if (!type->has_children) {
        session_path_key(s, HUD_STR("parent"));
        return cannot_have_children(s, type);
    }
    for (hud_handle h = *parent; store_exists(s->store, h); h = store_parent(s->store, h)) {
        if (hud_handle_equal(h, moving)) {
            session_path_key(s, HUD_STR("parent"));
            return session_fail(s, "cannot move a node inside itself");
        }
    }
    if (!hud_handle_equal(*before, HUD_NO_HANDLE)) {
        if (hud_handle_equal(*before, moving)) {
            session_path_key(s, HUD_STR("before"));
            return session_fail(s, "cannot be the node being moved");
        }
        if (!hud_handle_equal(store_parent(s->store, *before), *parent)) {
            session_path_key(s, HUD_STR("before"));
            return session_fail(s, "not a child of the parent");
        }
    }
    return true;
}

bool session_apply_op(hud_session *s, const protocol_json *op, hud_handle window)
{
    static const char *const set_members[] = {"op", "node", "props", NULL};
    static const char *const insert_members[] = {"op", "parent", "before", "node", NULL};
    static const char *const remove_members[] = {"op", "node", NULL};
    static const char *const move_members[] = {"op", "node", "parent", "before", NULL};
    hud_value kind = hud_none();
    hud_handle node, parent, before;
    size_t mark;
    bool ok;

    if (!session_require(s, op, PROTOCOL_OBJECT) ||
        !session_scalar_member(s, op, "op", true, session_is_name, SESSION_NAME, &kind))
        return false;

    if (hud_str_equal(kind.as.string, HUD_STR("set"))) {
        if (!session_only_members(s, op, set_members) ||
            !session_node_member(s, op, "node", window, true, &node))
            return false;
        const protocol_json *props = session_enter(s, op, "props", &mark);
        const hud_type *type = session_type_of(s->store, node);
        /* A section opened or closed by the host moves there from where it was. */
        const hud_value *open = store_get(s->store, node, HUD_KEY_OPEN);
        bool was_open = open && open->type == HUD_VALUE_BOOL && open->as.boolean;
        protocol_iterator members = protocol_iterate(props);
        hud_str key;
        const protocol_json *value;
        ok = session_require(s, props, PROTOCOL_OBJECT);
        while (ok && protocol_next(&members, &key, &value)) {
            size_t key_mark = session_path_key(s, key);
            ok = set_property(s, type, node, key, value);
            session_path_pop(s, key_mark);
        }
        layout_opened(s->store, node, was_open);
        /* Opening an item of an accordion with single closes the others. */
        for (hud_handle other = was_open ? HUD_NO_HANDLE : widgets_single(s->store, node);
             ok && store_exists(s->store, other);
             other = widgets_single(s->store, node)) {
            store_set(s->store, other, HUD_KEY_OPEN, hud_bool(false));
            layout_opened(s->store, other, true);
        }
    } else if (hud_str_equal(kind.as.string, HUD_STR("insert"))) {
        if (!session_only_members(s, op, insert_members) ||
            !place_members(s, op, window, HUD_NO_HANDLE, &parent, &before))
            return false;
        const protocol_json *json = session_enter(s, op, "node", &mark);
        ok = json ? session_create_node(s, json, window, parent, before, false) : session_fail(s, "required");
    } else if (hud_str_equal(kind.as.string, HUD_STR("remove"))) {
        if (!session_only_members(s, op, remove_members) ||
            !session_node_member(s, op, "node", window, true, &node))
            return false;
        store_delete(s->store, node);
        return true;
    } else if (hud_str_equal(kind.as.string, HUD_STR("move"))) {
        if (!session_only_members(s, op, move_members) ||
            !session_node_member(s, op, "node", window, true, &node) ||
            !place_members(s, op, window, node, &parent, &before))
            return false;
        if (store_get(s->store, node, HUD_KEY_AREA) && !is_dock(s->store, parent)) {
            session_path_key(s, HUD_STR("parent"));
            return session_fail(s, "must be a dock, as the node has an area");
        }
        for (size_t i = 0; i < sizeof section_keys / sizeof *section_keys; i++) {
            if (section_keys[i] == HUD_KEY_OPEN && session_opens_itself(session_type_of(s->store, node)))
                continue;
            if (store_get(s->store, node, (uint16_t)section_keys[i]) && !is_dock(s->store, parent)) {
                session_path_key(s, HUD_STR("parent"));
                return session_fail(s, "must be a dock, as the node has resizable, min, max, open_size, open, "
                                       "open_as or open_on");
            }
        }
        if ((store_get(s->store, node, HUD_KEY_X) || store_get(s->store, node, HUD_KEY_Y)) &&
            !is_canvas(s->store, parent)) {
            session_path_key(s, HUD_STR("parent"));
            return session_fail(s, "must be a canvas, as the node has x or y");
        }
        const char *problem = misplaced(s->store, parent, session_type_of(s->store, node));
        if (problem) {
            session_path_key(s, HUD_STR("parent"));
            return session_fail(s, problem);
        }
        store_move(s->store, node, parent, before);
        return true;
    } else {
        session_path_key(s, HUD_STR("op"));
        return session_fail_quoted(s, "unknown operation ", kind.as.string);
    }
    session_path_pop(s, mark);
    return ok;
}
