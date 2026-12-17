#include "session_private.h"

#include <stdio.h>
#include <string.h>

/* Host text quoted in an error is cut to this many bytes. */
enum { QUOTE_MAX = 64 };

/* Text */

hud_str session_cstr(const char *text)
{
    return (hud_str){text, strlen(text)};
}

/* Appends at most max bytes of text, cutting only between characters. Control
   characters become '?', so the result can be logged as one line. Returns
   false if the text was cut. */
static bool append_max(session_buffer *b, hud_str text, size_t max)
{
    for (size_t i = 0; i < text.len;) {
        unsigned char c = (unsigned char)text.data[i];
        size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (n > text.len - i)
            n = 1;
        if (n > max - i || n > sizeof b->data - b->len)
            return false;
        if (n == 1 && (c < 0x20 || c >= 0x7F))
            b->data[b->len] = '?';
        else
            memcpy(b->data + b->len, text.data + i, n);
        b->len += n;
        i += n;
    }
    return true;
}

static void append(session_buffer *b, hud_str text)
{
    append_max(b, text, SIZE_MAX);
}

/* Host text, shortened if long. */
static void append_host(session_buffer *b, hud_str text)
{
    if (!append_max(b, text, QUOTE_MAX))
        append(b, HUD_STR("..."));
}

/* Path */

size_t session_path_key(hud_session *s, hud_str name)
{
    size_t mark = s->path.len;
    if (mark)
        append(&s->path, HUD_STR("."));
    append_host(&s->path, name);
    return mark;
}

size_t session_path_index(hud_session *s, size_t index)
{
    char text[32];
    size_t mark = s->path.len;
    snprintf(text, sizeof text, "[%zu]", index);
    append(&s->path, session_cstr(text));
    return mark;
}

void session_path_pop(hud_session *s, size_t mark)
{
    s->path.len = mark;
}

/* Errors */

void session_error_begin(hud_session *s, protocol_status code)
{
    s->code = code;
    s->message.len = 0;
    append(&s->message, (hud_str){s->path.data, s->path.len});
    if (s->path.len)
        append(&s->message, HUD_STR(": "));
}

void session_add(hud_session *s, hud_str text)
{
    append(&s->message, text);
}

void session_add_quoted(hud_session *s, hud_str host_text)
{
    session_add(s, HUD_STR("\""));
    append_host(&s->message, host_text);
    session_add(s, HUD_STR("\""));
}

bool session_fail(hud_session *s, const char *problem)
{
    session_error_begin(s, PROTOCOL_INVALID_PARAMS);
    session_add(s, session_cstr(problem));
    return false;
}

/* Fails with the problem, then the host's text in quotes. */
bool session_fail_quoted(hud_session *s, const char *problem, hud_str host_text)
{
    session_fail(s, problem);
    session_add_quoted(s, host_text);
    return false;
}

/* Values */

bool session_is_name(hud_value v)
{
    return v.type == HUD_VALUE_STRING && v.as.string.len > 0;
}

bool session_is_string(hud_value v)
{
    return v.type == HUD_VALUE_STRING;
}

bool session_is_size(hud_value v)
{
    return v.type == HUD_VALUE_NUMBER && v.as.number >= 0 && v.as.number <= (double)HUD_MAX_SIZE;
}

/* Members */

bool session_require(hud_session *s, const protocol_json *json, protocol_kind kind)
{
    if (!json)
        return session_fail(s, "required");
    if (protocol_kind_of(json) != kind)
        return session_fail(s, kind == PROTOCOL_ARRAY ? "must be an array" : "must be an object");
    return true;
}

/* Checks that the object has no members but those listed, which end with NULL. */
bool session_only_members(hud_session *s, const protocol_json *object, const char *const *names)
{
    protocol_iterator members = protocol_iterate(object);
    hud_str key;
    const protocol_json *value;

    while (protocol_next(&members, &key, &value)) {
        const char *const *name = names;
        while (*name && !hud_str_equal(key, session_cstr(*name)))
            name++;
        if (!*name) {
            session_path_key(s, key);
            return session_fail(s, "unknown member");
        }
    }
    return true;
}

/* Finds a member and adds its name to the path. */
const protocol_json *session_enter(hud_session *s, const protocol_json *object, const char *name,
                                   size_t *mark)
{
    *mark = session_path_key(s, session_cstr(name));
    return protocol_member(object, session_cstr(name));
}

/* Reads a scalar member that passes the check. An absent optional member leaves
   *value unchanged. */
bool session_scalar_member(hud_session *s, const protocol_json *object, const char *name, bool required,
                           bool (*check)(hud_value), const char *problem, hud_value *value)
{
    size_t mark;
    const protocol_json *json = session_enter(s, object, name, &mark);
    bool ok = true;

    if (!json)
        ok = !required || session_fail(s, "required");
    else if (check(protocol_scalar(json)))
        *value = protocol_scalar(json);
    else
        ok = session_fail(s, problem);
    session_path_pop(s, mark);
    return ok;
}

/* Reads a member naming a node in the window, or with HUD_NO_HANDLE as the
   window, naming a window. An absent optional member gives HUD_NO_HANDLE. */
bool session_node_member(hud_session *s, const protocol_json *object, const char *name,
                         hud_handle window, bool required, hud_handle *node)
{
    hud_value id = hud_none();

    *node = HUD_NO_HANDLE;
    /* An optional one may be null, as in the events that the host gets. */
    const protocol_json *given = protocol_member(object, session_cstr(name));
    if (!required && given && protocol_kind_of(given) == PROTOCOL_SCALAR && protocol_scalar(given).type == HUD_VALUE_NONE)
        return true;
    if (!session_scalar_member(s, object, name, required, session_is_name, SESSION_NAME, &id))
        return false;
    if (id.type == HUD_VALUE_NONE)
        return true;

    *node = store_find(s->store, window, id.as.string);
    if (store_exists(s->store, *node))
        return true;
    session_path_key(s, session_cstr(name));
    bool is_window = hud_handle_equal(window, HUD_NO_HANDLE);
    return session_fail_quoted(s, is_window ? "unknown window " : "unknown node ", id.as.string);
}
