/* protocol: converts between bytes and JSON-RPC 2.0 messages.

   Messages are UTF-8 JSON, one per line. This module does not know what any
   method does, and does no I/O. */
#ifndef HUD_PROTOCOL_H
#define HUD_PROTOCOL_H

#include "base.h"

enum { PROTOCOL_MAX_BUFFER = 16 * 1024 * 1024 };

/* Incoming bytes to lines */

typedef struct protocol_input protocol_input;

protocol_input *protocol_input_new(void);
void protocol_input_free(protocol_input *input); /* NULL is allowed */

/* Adds received bytes. The caller takes every complete line before feeding
   more. Returns false if more than PROTOCOL_MAX_BUFFER bytes would be waiting;
   the input is then unusable. */
bool protocol_feed(protocol_input *input, hud_str bytes);

/* Takes the next complete line, without its newline. Valid until the next
   protocol_feed. */
bool protocol_next_line(protocol_input *input, hud_str *line);

/* Reading */

typedef struct protocol_json protocol_json; /* a JSON value, owned by its message */

typedef enum { PROTOCOL_SCALAR, PROTOCOL_ARRAY, PROTOCOL_OBJECT } protocol_kind;

protocol_kind protocol_kind_of(const protocol_json *json);

/* Null, array and object give hud_none(), and so does NULL. Numbers become
   doubles. */
hud_value protocol_scalar(const protocol_json *json);

/* Returns NULL if the member is absent or the value is not an object,
   including NULL. */
const protocol_json *protocol_member(const protocol_json *object, hud_str name);

/* Walks an array or object in order. For arrays *key is empty. Scalars and
   NULL have no items. */
typedef struct {
    const protocol_json *container;
    const protocol_json *next;
    size_t remaining;
} protocol_iterator;

protocol_iterator protocol_iterate(const protocol_json *container);
bool protocol_next(protocol_iterator *iterator, hud_str *key, const protocol_json **value);

typedef enum {
    PROTOCOL_OK = 0,
    PROTOCOL_PARSE_ERROR = -32700,
    PROTOCOL_INVALID_REQUEST = -32600,
    PROTOCOL_METHOD_NOT_FOUND = -32601, /* for callers; never returned by protocol_parse */
    PROTOCOL_INVALID_PARAMS = -32602,
    PROTOCOL_NOT_ALLOWED = -32000 /* for callers: not allowed in the current state */
} protocol_status;

typedef struct {
    void *document;              /* private */
    const protocol_json *id;     /* NULL for a notification, or if no valid ID was found */
    hud_str method;
    const protocol_json *params; /* NULL if absent, otherwise an object */
} protocol_message;

/* Always fills *message, even on failure, so an error reply can use its id.
   Always release it with protocol_message_free. */
protocol_status protocol_parse(hud_str line, protocol_message *message);
void protocol_message_free(protocol_message *message);

/* Writing: builds one message at a time */

typedef struct protocol_writer protocol_writer;

protocol_writer *protocol_writer_new(void);
void protocol_writer_free(protocol_writer *writer); /* NULL is allowed */

/* Start a message, discarding the previous one. After a result or event, write
   exactly one value: the result, or the event's params. An error is already
   complete. */
void protocol_begin_result(protocol_writer *writer, const protocol_json *id);
void protocol_begin_event(protocol_writer *writer); /* {"jsonrpc":"2.0","method":"event","params":...} */
void protocol_write_error(protocol_writer *writer, const protocol_json *id, protocol_status code,
                          hud_str message); /* a NULL id writes null */

void protocol_begin_object(protocol_writer *writer);
void protocol_end_object(protocol_writer *writer);
void protocol_key(protocol_writer *writer, hud_str key);

/* A list, whose values are written in order without keys. It is ended as
   an object is. */
void protocol_begin_array(protocol_writer *writer);

/* Whole numbers up to 2^53 in magnitude are written without a decimal point.
   Other finite numbers round-trip. Non-finite numbers, and handles, which
   are never for the host, are written as null. */
void protocol_value(protocol_writer *writer, hud_value value);

/* Writes the strings as one value, a list. */
void protocol_strings(protocol_writer *writer, const hud_str *strings, size_t count);

/* Writes the bytes as a string value in base64, padded with '='. */
void protocol_base64(protocol_writer *writer, const uint8_t *bytes, size_t len);

/* Completes the message. Returns one line including its newline, valid until
   the next message is started. The line is empty if a string was not valid
   UTF-8. */
hud_str protocol_finish(protocol_writer *writer);

#endif
