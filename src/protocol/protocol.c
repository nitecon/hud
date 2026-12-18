#include "protocol.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "yyjson.h"

/* Reading and writing use yyjson, which stays private to this file. */

/* Input */

struct protocol_input {
    char *data;
    size_t size, capacity;
    size_t start;   /* the start of the next line */
    size_t scanned; /* no newline between start and here */
    bool failed;
};

protocol_input *protocol_input_new(void)
{
    protocol_input *input = hud_realloc(NULL, 1, sizeof *input);
    *input = (protocol_input){0};
    return input;
}

void protocol_input_free(protocol_input *input)
{
    if (!input)
        return;
    free(input->data);
    free(input);
}

bool protocol_feed(protocol_input *input, hud_str bytes)
{
    size_t waiting = input->size - input->start;

    if (input->failed || bytes.len > PROTOCOL_MAX_BUFFER - waiting) {
        input->failed = true;
        return false;
    }

    /* Lines already taken are dropped, which also keeps the buffer small. */
    if (input->start) {
        memmove(input->data, input->data + input->start, waiting);
        input->scanned -= input->start;
        input->size = waiting;
        input->start = 0;
    }

    if (input->size + bytes.len > input->capacity) {
        input->capacity = input->capacity ? input->capacity : 4096;
        while (input->size + bytes.len > input->capacity)
            input->capacity *= 2;
        input->data = hud_realloc(input->data, input->capacity, 1);
    }
    if (bytes.len)
        memcpy(input->data + input->size, bytes.data, bytes.len);
    input->size += bytes.len;
    return true;
}

bool protocol_next_line(protocol_input *input, hud_str *line)
{
    if (input->failed || input->scanned == input->size)
        return false;

    const char *begin = input->data + input->start;
    const char *scan = input->data + input->scanned;
    const char *end = memchr(scan, '\n', input->size - input->scanned);

    if (!end) {
        input->scanned = input->size;
        return false;
    }
    *line = (hud_str){begin, (size_t)(end - begin)};
    input->start = (size_t)(end - input->data) + 1;
    input->scanned = input->start;
    return true;
}

/* Reading */

static const yyjson_val *to_yyjson(const protocol_json *json)
{
    return (const yyjson_val *)json;
}

static const protocol_json *from_yyjson(const yyjson_val *val)
{
    return (const protocol_json *)val;
}

static hud_str str_of(const yyjson_val *val)
{
    return (hud_str){yyjson_get_str(val), yyjson_get_len(val)};
}

protocol_kind protocol_kind_of(const protocol_json *json)
{
    if (yyjson_is_arr(to_yyjson(json)))
        return PROTOCOL_ARRAY;
    return yyjson_is_obj(to_yyjson(json)) ? PROTOCOL_OBJECT : PROTOCOL_SCALAR;
}

hud_value protocol_scalar(const protocol_json *json)
{
    const yyjson_val *val = to_yyjson(json);

    if (yyjson_is_bool(val))
        return hud_bool(yyjson_get_bool(val));
    if (yyjson_is_num(val))
        return hud_number(yyjson_get_num(val));
    if (yyjson_is_str(val))
        return hud_string(str_of(val));
    return hud_none();
}

const protocol_json *protocol_member(const protocol_json *object, hud_str name)
{
    return from_yyjson(yyjson_obj_getn(to_yyjson(object), name.data, name.len));
}

protocol_iterator protocol_iterate(const protocol_json *container)
{
    const yyjson_val *val = to_yyjson(container);
    protocol_iterator iterator = {container, NULL, 0};

    if (yyjson_is_arr(val) || yyjson_is_obj(val)) {
        iterator.remaining = yyjson_get_len(val);
        iterator.next = from_yyjson(unsafe_yyjson_get_first(val));
    }
    return iterator;
}

bool protocol_next(protocol_iterator *iterator, hud_str *key, const protocol_json **value)
{
    if (iterator->remaining == 0)
        return false;

    const yyjson_val *item = to_yyjson(iterator->next);
    if (yyjson_is_obj(to_yyjson(iterator->container))) {
        *key = str_of(item);
        item++; /* the value follows its key */
    } else {
        *key = (hud_str){"", 0};
    }
    *value = from_yyjson(item);
    iterator->next = from_yyjson(unsafe_yyjson_get_next(item));
    iterator->remaining--;
    return true;
}

/* Parsing */

static bool is_string(const yyjson_val *val, hud_str text)
{
    return yyjson_is_str(val) && hud_str_equal(str_of(val), text);
}

static bool is_member_name(hud_str name)
{
    return hud_str_equal(name, HUD_STR("jsonrpc")) || hud_str_equal(name, HUD_STR("id")) ||
           hud_str_equal(name, HUD_STR("method")) || hud_str_equal(name, HUD_STR("params"));
}

static bool is_valid_id(const yyjson_val *val)
{
    return yyjson_is_str(val) || yyjson_is_num(val) || yyjson_is_null(val);
}

protocol_status protocol_parse(hud_str line, protocol_message *message)
{
    *message = (protocol_message){0};

    /* Depth is limited when yyjson is built. */
    yyjson_doc *doc = yyjson_read(line.data, line.len, 0);
    if (!doc)
        return PROTOCOL_PARSE_ERROR;
    message->document = doc;

    const yyjson_val *root = yyjson_doc_get_root(doc);
    if (!yyjson_is_obj(root))
        return PROTOCOL_INVALID_REQUEST;

    /* Find the ID first, so that it is known whatever else is wrong. */
    const yyjson_val *id = yyjson_obj_get(root, "id");
    bool id_is_valid = !id || is_valid_id(id);
    if (id && id_is_valid)
        message->id = from_yyjson(id);

    bool members_are_valid = true;
    protocol_iterator members = protocol_iterate(from_yyjson(root));
    hud_str name;
    const protocol_json *value;
    while (protocol_next(&members, &name, &value)) {
        if (!is_member_name(name))
            members_are_valid = false;
    }

    const yyjson_val *method = yyjson_obj_get(root, "method");
    if (!members_are_valid || !id_is_valid || !is_string(yyjson_obj_get(root, "jsonrpc"), HUD_STR("2.0")) ||
        !yyjson_is_str(method))
        return PROTOCOL_INVALID_REQUEST;
    message->method = str_of(method);

    const yyjson_val *params = yyjson_obj_get(root, "params");
    if (params && !yyjson_is_obj(params))
        return PROTOCOL_INVALID_PARAMS;
    message->params = from_yyjson(params);
    return PROTOCOL_OK;
}

void protocol_message_free(protocol_message *message)
{
    yyjson_doc_free(message->document);
    *message = (protocol_message){0};
}

/* Writing */

/* The message is built as a tree and written when finished. */
struct protocol_writer {
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    yyjson_mut_val *result_key; /* the name for the one value after a result or event */
    yyjson_mut_val *key;        /* the name for the next value in the current object */
    yyjson_mut_val **objects;   /* the objects being written, innermost last */
    size_t depth, capacity;
    char *line;
};

protocol_writer *protocol_writer_new(void)
{
    protocol_writer *writer = hud_realloc(NULL, 1, sizeof *writer);
    *writer = (protocol_writer){0};
    writer->doc = yyjson_mut_doc_new(NULL);
    return writer;
}

void protocol_writer_free(protocol_writer *writer)
{
    if (!writer)
        return;
    yyjson_mut_doc_free(writer->doc);
    free(writer->objects);
    free(writer->line);
    free(writer);
}

static void start_message(protocol_writer *writer)
{
    yyjson_mut_doc_free(writer->doc);
    free(writer->line);
    writer->doc = yyjson_mut_doc_new(NULL);
    writer->line = NULL;
    writer->root = yyjson_mut_obj(writer->doc);
    writer->result_key = NULL;
    writer->key = NULL;
    writer->depth = 0;
    yyjson_mut_doc_set_root(writer->doc, writer->root);
    yyjson_mut_obj_add_str(writer->doc, writer->root, "jsonrpc", "2.0");
}

static void add_id(protocol_writer *writer, const protocol_json *id)
{
    yyjson_mut_val *copy =
        id ? yyjson_val_mut_copy(writer->doc, to_yyjson(id)) : yyjson_mut_null(writer->doc);
    yyjson_mut_obj_add_val(writer->doc, writer->root, "id", copy);
}

void protocol_begin_result(protocol_writer *writer, const protocol_json *id)
{
    start_message(writer);
    add_id(writer, id);
    writer->result_key = yyjson_mut_str(writer->doc, "result");
}

void protocol_begin_event(protocol_writer *writer)
{
    start_message(writer);
    yyjson_mut_obj_add_str(writer->doc, writer->root, "method", "event");
    writer->result_key = yyjson_mut_str(writer->doc, "params");
}

static yyjson_mut_val *copy_string(protocol_writer *writer, hud_str s)
{
    return yyjson_mut_strncpy(writer->doc, s.len ? s.data : "", s.len);
}

void protocol_write_error(protocol_writer *writer, const protocol_json *id, protocol_status code,
                          hud_str message)
{
    start_message(writer);
    add_id(writer, id);

    yyjson_mut_val *error = yyjson_mut_obj_add_obj(writer->doc, writer->root, "error");
    yyjson_mut_obj_add_int(writer->doc, error, "code", code);
    yyjson_mut_obj_add_val(writer->doc, error, "message", copy_string(writer, message));
}

/* Adds a value as the message's one value, or to the current object or
   list. */
static void add_value(protocol_writer *writer, yyjson_mut_val *value)
{
    yyjson_mut_val **key = writer->depth ? &writer->key : &writer->result_key;
    yyjson_mut_val *object = writer->depth ? writer->objects[writer->depth - 1] : writer->root;

    if (writer->depth && yyjson_mut_is_arr(object))
        yyjson_mut_arr_append(object, value);
    else
        yyjson_mut_obj_add(object, *key, value); /* does nothing without both */
    *key = NULL;
}

/* Begins an object, or a list, as a value. */
static void begin(protocol_writer *writer, yyjson_mut_val *object)
{
    add_value(writer, object);
    if (writer->depth == writer->capacity) {
        writer->capacity = writer->capacity ? writer->capacity * 2 : 8;
        writer->objects = hud_realloc(writer->objects, writer->capacity, sizeof *writer->objects);
    }
    writer->objects[writer->depth++] = object;
}

void protocol_begin_object(protocol_writer *writer)
{
    begin(writer, yyjson_mut_obj(writer->doc));
}

void protocol_begin_array(protocol_writer *writer)
{
    begin(writer, yyjson_mut_arr(writer->doc));
}

void protocol_end_object(protocol_writer *writer)
{
    if (writer->depth)
        writer->depth--;
    writer->key = NULL;
}

void protocol_key(protocol_writer *writer, hud_str key)
{
    writer->key = copy_string(writer, key);
}

void protocol_value(protocol_writer *writer, hud_value value)
{
    yyjson_mut_doc *doc = writer->doc;
    yyjson_mut_val *json = yyjson_mut_null(doc);

    if (value.type == HUD_VALUE_BOOL) {
        json = yyjson_mut_bool(doc, value.as.boolean);
    } else if (value.type == HUD_VALUE_STRING) {
        json = copy_string(writer, value.as.string);
    } else if (value.type == HUD_VALUE_NUMBER && isfinite(value.as.number)) {
        double number = value.as.number;
        bool is_whole = fabs(number) <= 9007199254740992.0 && number == (double)(int64_t)number;
        json = is_whole ? yyjson_mut_sint(doc, (int64_t)number) : yyjson_mut_real(doc, number);
    }
    add_value(writer, json);
}

void protocol_strings(protocol_writer *writer, const hud_str *strings, size_t count)
{
    yyjson_mut_val *list = yyjson_mut_arr(writer->doc);
    for (size_t i = 0; i < count; i++)
        yyjson_mut_arr_append(list, copy_string(writer, strings[i]));
    add_value(writer, list);
}

void protocol_base64(protocol_writer *writer, const uint8_t *bytes, size_t len)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t groups = (len + 2) / 3;
    char *text = hud_realloc(NULL, groups, 4);

    /* Each 3 bytes become 4 digits. A short last group is padded. */
    for (size_t i = 0; i < groups; i++) {
        size_t left = len - 3 * i;
        uint32_t bits = (uint32_t)bytes[3 * i] << 16;
        if (left > 1)
            bits |= (uint32_t)bytes[3 * i + 1] << 8;
        if (left > 2)
            bits |= bytes[3 * i + 2];
        char *out = text + 4 * i;
        out[0] = digits[bits >> 18];
        out[1] = digits[bits >> 12 & 63];
        out[2] = left > 1 ? digits[bits >> 6 & 63] : '=';
        out[3] = left > 2 ? digits[bits & 63] : '=';
    }
    add_value(writer, copy_string(writer, (hud_str){text, 4 * groups}));
    free(text);
}

hud_str protocol_finish(protocol_writer *writer)
{
    size_t len = 0;

    free(writer->line);
    writer->line = yyjson_mut_write_opts(writer->doc, YYJSON_WRITE_NEWLINE_AT_END, NULL, &len, NULL);
    return writer->line ? (hud_str){writer->line, len} : (hud_str){"", 0};
}
