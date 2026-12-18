/* Private to session: what its files share. */
#ifndef HUD_SESSION_PRIVATE_H
#define HUD_SESSION_PRIVATE_H

#include "protocol.h"
#include "session.h"
#include "store.h"
#include "style.h"

enum { SESSION_BUFFER_SIZE = 512 };

/* Text that is cut, between characters, when full. */
typedef struct {
    char data[SESSION_BUFFER_SIZE];
    size_t len;
} session_buffer;

/* What session keeps of a window's context (architecture 8.3): where the
   pointer is, as app last told, and the IDs context_changed last reported
   for the focus and the pointer, NULL with a length of -1 for none. */
typedef struct {
    hud_handle window;
    bool over;
    float x, y;
    hud_handle node;
    bool active;
    char *reported[2];
    size_t lengths[2];
} session_window;

/* A context.near request waiting for the window's placed list. */
typedef struct {
    hud_handle window;
    float radius;
} session_near;

struct hud_session {
    hud_store *store;
    hud_style *style;
    protocol_writer *writer;
    int connection;
    session_buffer path; /* where the value being read is, such as root.children[1] */
    protocol_status code;
    session_buffer message; /* the error, when there is one */
    bool snapshot_pending;  /* the reply is begun in the writer, up to the PNG */
    session_snapshot snapshot;
    bool asset_pending;     /* asset_message is kept for the reply, and asset's strings are in it */
    session_asset asset;
    protocol_message asset_message;
    char *list;             /* a list parse_property read, kept as one string */
    size_t list_capacity;
    bool follow;            /* the theme is "system" */
    bool system_dark;       /* the system's theme, as app last reported it */
    session_window *windows;
    size_t window_count, window_capacity;
    bool near_pending;      /* the reply is begun in the writer, up to its result */
    session_near near_request;
};

#define SESSION_NAME "must be a non-empty string"
#define SESSION_SIZE "must be a number from 0 to 1000000"

/* session.c */

/* Writes the result {"revision"} for the window. */
void session_write_revision(hud_session *s, hud_handle window);
/* A size, to a thousandth, so a float shows as it was meant. */
hud_value session_size_value(float size);
/* Writes an event about the window up to its type. */
void session_begin_event(hud_session *s, hud_handle window);

/* session_context.c */

/* Writes "context" for the window, unless all is false and neither its
   focus nor whether it is active changed after since. */
void session_write_context(hud_session *s, hud_handle window, bool all, uint64_t since);
bool session_focus_set(hud_session *s, const protocol_json *params);
bool session_context_near(hud_session *s, const protocol_json *params);
void session_free_context(hud_session *s);

/* session_read.c */

hud_str session_cstr(const char *text);

/* The path. Each push returns a mark to restore it with session_path_pop. */
size_t session_path_key(hud_session *s, hud_str name);
size_t session_path_index(hud_session *s, size_t index);
void session_path_pop(hud_session *s, size_t mark);

/* Errors. A message starts with the path, and is added to in pieces. Host
   text is quoted, and cut if long. */
void session_error_begin(hud_session *s, protocol_status code);
void session_add(hud_session *s, hud_str text);
void session_add_quoted(hud_session *s, hud_str host_text);
bool session_fail(hud_session *s, const char *problem); /* INVALID_PARAMS; returns false */
bool session_fail_quoted(hud_session *s, const char *problem, hud_str host_text);

bool session_is_name(hud_value v);
bool session_is_string(hud_value v);
bool session_is_size(hud_value v);

/* Members. The path names the object they are in. */
bool session_require(hud_session *s, const protocol_json *json, protocol_kind kind);
bool session_only_members(hud_session *s, const protocol_json *object, const char *const *names);
const protocol_json *session_enter(hud_session *s, const protocol_json *object, const char *name,
                                   size_t *mark);
bool session_scalar_member(hud_session *s, const protocol_json *object, const char *name, bool required,
                           bool (*check)(hud_value), const char *problem, hud_value *value);
bool session_node_member(hud_session *s, const protocol_json *object, const char *name,
                         hud_handle window, bool required, hud_handle *node);

/* session_view.c */

/* "#RRGGBB" or "#RRGGBBAA" to 0xRRGGBBAA. */
bool session_parse_color(hud_str text, uint32_t *color);

/* Checks a path of a file: absolute in the system's own form, without NUL.
   The path names it. */
bool session_check_path(hud_session *s, hud_value value);

/* The most keys one property sets: a shadow's four. */
enum { SESSION_MAX_KEYS = 4 };

typedef struct {
    uint16_t key;
    hud_value value;
} session_value;

/* Reads a property's value from the host into the values of the keys it
   sets, setting *count, as the store keeps them. null gives none for each.
   The path names it. A string value is valid until the next call. */
bool session_parse_property(hud_session *s, const hud_property *property, const protocol_json *json,
                            session_value *values, size_t *count);

bool session_create_node(hud_session *s, const protocol_json *json, hud_handle window,
                         hud_handle parent, hud_handle before, bool must_be_layout);
bool session_apply_op(hud_session *s, const protocol_json *op, hud_handle window);

/* The description of the node's type, or NULL for a window. */
const hud_type *session_type_of(const hud_store *store, hud_handle node);

/* Whether the type has open as its own property, as an item that opens
   does, besides the one only a child of a dock may have. */
bool session_opens_itself(const hud_type *type);

/* session_style.c */

/* Loads the sheet that the object names and gives, {"name", "sheet"} with
   any other members already checked, replacing one of the same name. Names
   starting with "hud" are reserved unless builtin. The path names the
   object. */
bool session_load_sheet(hud_session *s, const protocol_json *object, bool builtin);
/* Unloads the sheet that the params {"name"} name; hud's own cannot be. */
bool session_unload_sheet(hud_session *s, const protocol_json *params);

#endif
