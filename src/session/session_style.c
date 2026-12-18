#include "session_private.h"

#include <string.h>

/* What a style may set (architecture 7.3), checked as a node's are. */
static const hud_property style_properties[] = {
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
    {HUD_STR("radius"), HUD_KEY_RADIUS, HUD_PROPERTY_SIZE},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    {HUD_STR("gap"), HUD_KEY_GAP, HUD_PROPERTY_SIZE},
    {HUD_STR("margin"), HUD_KEY_MARGIN, HUD_PROPERTY_SIZE},
    {HUD_STR("elevation"), HUD_KEY_ELEVATION, HUD_PROPERTY_ELEVATION},
    {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
    {HUD_STR("opacity"), HUD_KEY_OPACITY, HUD_PROPERTY_OPACITY},
    {HUD_STR("size"), HUD_KEY_SIZE, HUD_PROPERTY_SIZE},
    {HUD_STR("font"), HUD_KEY_FONT, HUD_PROPERTY_FONT},
};

/* The states a style may give values for. */
static const char *const states[] = {"hover", "pressed", "disabled", "focused", "selected", NULL};

/* Parts of a style that are designed but not built yet. */
static const char *const not_yet[] = {"transition", NULL};

static bool listed(hud_str key, const char *const *names)
{
    for (const char *const *name = names; *name; name++)
        if (hud_str_equal(key, session_cstr(*name)))
            return true;
    return false;
}

/* Fails with what style returned, if anything. */
static bool check(hud_session *s, const char *problem)
{
    return !problem || session_fail(s, problem);
}

/* Enters an optional member that must be an object, setting *json to it or
   NULL. Returns false if it is there but not an object. */
static bool optional_object(hud_session *s, const protocol_json *parent, const char *name,
                            const protocol_json **json, size_t *mark)
{
    *json = session_enter(s, parent, name, mark);
    return !*json || session_require(s, *json, PROTOCOL_OBJECT);
}

static bool read_imports(hud_session *s, const protocol_json *imports)
{
    protocol_iterator members = protocol_iterate(imports);
    hud_str local;
    const protocol_json *json;
    bool ok = true;
    while (ok && protocol_next(&members, &local, &json)) {
        size_t mark = session_path_key(s, local);
        hud_value sheet = protocol_scalar(json);
        ok = session_is_name(sheet) ? check(s, style_import(s->style, local, sheet.as.string))
                                    : session_fail(s, "must be the name of a style sheet");
        session_path_pop(s, mark);
    }
    return ok;
}

/* Reads the tokens of the theme, or for -1 those every theme starts from. */
static bool read_tokens(hud_session *s, const protocol_json *tokens, int theme)
{
    protocol_iterator members = protocol_iterate(tokens);
    hud_str name;
    const protocol_json *json;
    bool ok = true;
    while (ok && protocol_next(&members, &name, &json)) {
        size_t mark = session_path_key(s, name);
        hud_value value = protocol_scalar(json);
        uint32_t color;
        ok = value.type == HUD_VALUE_STRING && session_parse_color(value.as.string, &color)
                 ? check(s, style_token(s->style, theme, name, color))
                 : session_fail(s, "must be a color, \"#RRGGBB\" or \"#RRGGBBAA\"");
        session_path_pop(s, mark);
    }
    return ok;
}

static bool read_themes(hud_session *s, const protocol_json *themes)
{
    static const char *const members[] = {"light", "dark", NULL};
    if (!session_only_members(s, themes, members))
        return false;
    for (int theme = STYLE_LIGHT; theme <= STYLE_DARK; theme++) {
        const protocol_json *tokens;
        size_t mark;
        bool ok = optional_object(s, themes, members[theme], &tokens, &mark) &&
                  (!tokens || read_tokens(s, tokens, theme));
        session_path_pop(s, mark);
        if (!ok)
            return false;
    }
    return true;
}

/* Reads one style's plain properties, after its extends, or those of one of
   its states. A state cannot move the layout. */
static bool read_style(hud_session *s, const protocol_json *json, bool in_state)
{
    protocol_iterator members = protocol_iterate(json);
    hud_str key;
    const protocol_json *value;
    bool ok = true;
    while (ok && protocol_next(&members, &key, &value)) {
        bool extends = hud_str_equal(key, HUD_STR("extends")), state = listed(key, states);
        if (!in_state && (extends || state))
            continue;
        size_t mark = session_path_key(s, key);
        const hud_property *property = NULL;
        for (size_t i = 0; i < sizeof style_properties / sizeof *style_properties; i++)
            if (hud_str_equal(style_properties[i].name, key))
                property = &style_properties[i];
        bool moves = property && (property->key == HUD_KEY_PADDING || property->key == HUD_KEY_GAP ||
                                  property->key == HUD_KEY_MARGIN || property->key == HUD_KEY_SIZE ||
                                  property->key == HUD_KEY_FONT);
        session_value values[SESSION_MAX_KEYS];
        size_t count = 0;
        if (listed(key, not_yet))
            ok = session_fail(s, "not supported yet");
        else if (in_state && (extends || state || moves))
            ok = session_fail(s, "cannot be set in a state");
        else if (!property)
            ok = session_fail(s, "not a property a style can set");
        else if (protocol_kind_of(value) == PROTOCOL_SCALAR && protocol_scalar(value).type == HUD_VALUE_NONE)
            ok = session_fail(s, "must not be null in a style");
        else
            ok = session_parse_property(s, property, value, values, &count);
        for (size_t i = 0; ok && i < count; i++)
            if (values[i].value.type != HUD_VALUE_NONE)
                ok = check(s, style_value(s->style, values[i].key, values[i].value));
        session_path_pop(s, mark);
    }
    return ok;
}

/* Reads the style's states, after its plain properties. */
static bool read_states(hud_session *s, const protocol_json *json)
{
    static const int state_of[] = {WIDGET_HOVERED, WIDGET_PRESSED, WIDGET_DISABLED, STYLE_FOCUSED, STYLE_SELECTED};
    for (size_t i = 0; states[i]; i++) {
        const protocol_json *state;
        size_t mark;
        bool ok = optional_object(s, json, states[i], &state, &mark) &&
                  (!state || (check(s, style_state(s->style, state_of[i])) && read_style(s, state, true)));
        session_path_pop(s, mark);
        if (!ok)
            return false;
    }
    return true;
}

static bool read_styles(hud_session *s, const protocol_json *styles)
{
    protocol_iterator members = protocol_iterate(styles);
    hud_str name;
    const protocol_json *json;
    bool ok = true;
    while (ok && protocol_next(&members, &name, &json)) {
        size_t mark = session_path_key(s, name);
        hud_value extends = hud_string(HUD_STR(""));
        ok = session_require(s, json, PROTOCOL_OBJECT) &&
             session_scalar_member(s, json, "extends", false, session_is_name, SESSION_NAME, &extends) &&
             check(s, style_define(s->style, name, extends.as.string)) && read_style(s, json, false) &&
             read_states(s, json);
        session_path_pop(s, mark);
    }
    return ok;
}

/* Fails if the name is one only hud may give a sheet. */
static bool reserved(hud_session *s, hud_str name)
{
    return name.len >= 3 && memcmp(name.data, "hud", 3) == 0 &&
           !session_fail(s, "names starting with \"hud\" are reserved for hud");
}

bool session_load_sheet(hud_session *s, const protocol_json *object, bool builtin)
{
    static const char *const members[] = {"imports", "tokens", "themes", "styles", NULL};
    hud_value name = hud_none();
    size_t mark;

    if (!session_scalar_member(s, object, "name", true, session_is_name, SESSION_NAME, &name))
        return false;
    mark = session_path_key(s, HUD_STR("name"));
    if (!builtin && reserved(s, name.as.string))
        return false;
    if (!check(s, style_sheet_begin(s->style, name.as.string)))
        return false;
    session_path_pop(s, mark);

    const protocol_json *sheet = session_enter(s, object, "sheet", &mark);
    if (!session_require(s, sheet, PROTOCOL_OBJECT) || !session_only_members(s, sheet, members))
        return false;
    const protocol_json *part;
    size_t part_mark;
    /* Imports first, as the rest use them, then tokens before the themes
       that replace them, and the styles that use both. */
    bool ok = optional_object(s, sheet, "imports", &part, &part_mark) && (!part || read_imports(s, part));
    session_path_pop(s, part_mark);
    ok = ok && optional_object(s, sheet, "tokens", &part, &part_mark) && (!part || read_tokens(s, part, -1));
    session_path_pop(s, part_mark);
    ok = ok && optional_object(s, sheet, "themes", &part, &part_mark) && (!part || read_themes(s, part));
    session_path_pop(s, part_mark);
    ok = ok && optional_object(s, sheet, "styles", &part, &part_mark) && (!part || read_styles(s, part));
    session_path_pop(s, part_mark);
    if (!ok)
        return false;

    hud_str at;
    const char *problem = style_sheet_end(s->style, &at);
    if (problem && at.len) {
        session_path_key(s, HUD_STR("styles"));
        session_path_key(s, at);
        session_path_key(s, HUD_STR("extends"));
    }
    if (!check(s, problem))
        return false;
    session_path_pop(s, mark);
    return true;
}

bool session_unload_sheet(hud_session *s, const protocol_json *params)
{
    hud_value name;
    if (!session_scalar_member(s, params, "name", true, session_is_name, SESSION_NAME, &name))
        return false;
    session_path_key(s, HUD_STR("name"));
    return !reserved(s, name.as.string) && check(s, style_unload(s->style, name.as.string));
}
