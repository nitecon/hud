#include "protocol.h"
#include "test.h"

#include <math.h>
#include <string.h>

#define S HUD_STR
#define IS_LINE(line, literal) CHECK(hud_str_equal((line), S(literal)))

/* Input */

static void feed(protocol_input *input, const char *text)
{
    CHECK(protocol_feed(input, (hud_str){text, strlen(text)}));
}

static void test_input_lines(void)
{
    protocol_input *input = protocol_input_new();
    hud_str line;

    CHECK(!protocol_next_line(input, &line));

    /* A line split across feeds. */
    feed(input, "{\"a\"");
    CHECK(!protocol_next_line(input, &line));
    feed(input, ":1}");
    CHECK(!protocol_next_line(input, &line));
    feed(input, "\n");
    CHECK(protocol_next_line(input, &line));
    IS_LINE(line, "{\"a\":1}");
    CHECK(!protocol_next_line(input, &line));

    /* Several lines in one feed, an empty line, and a partial one left over. */
    feed(input, "one\n\ntwo\nthr");
    CHECK(protocol_next_line(input, &line));
    IS_LINE(line, "one");
    CHECK(protocol_next_line(input, &line));
    CHECK(line.len == 0);
    CHECK(protocol_next_line(input, &line));
    IS_LINE(line, "two");
    CHECK(!protocol_next_line(input, &line));
    feed(input, "ee\n");
    CHECK(protocol_next_line(input, &line));
    IS_LINE(line, "three");
    CHECK(!protocol_next_line(input, &line));

    /* Feeding nothing is fine. */
    CHECK(protocol_feed(input, (hud_str){NULL, 0}));
    protocol_input_free(input);
}

static void test_input_large_line(void)
{
    enum { PIECE = 7, PIECES = 300000 };
    protocol_input *input = protocol_input_new();
    hud_str line;

    for (int i = 0; i < PIECES; i++) {
        CHECK(protocol_feed(input, S("abcdefg")));
        CHECK(!protocol_next_line(input, &line));
    }
    feed(input, "\nnext");
    CHECK(protocol_next_line(input, &line));
    CHECK(line.len == (size_t)PIECE * PIECES && line.data[0] == 'a' && line.data[line.len - 1] == 'g');
    CHECK(!protocol_next_line(input, &line));
    feed(input, "\n");
    CHECK(protocol_next_line(input, &line));
    IS_LINE(line, "next");
    protocol_input_free(input);
}

static void test_input_limit(void)
{
    enum { PIECE = 1024 * 1024 };
    char *piece = malloc(PIECE);
    CHECK(piece);
    memset(piece, 'a', PIECE);
    hud_str bytes = {piece, PIECE};
    hud_str line;

    /* Exactly the limit may wait. A line that was taken no longer counts. */
    protocol_input *input = protocol_input_new();
    for (int i = 0; i < PROTOCOL_MAX_BUFFER / PIECE - 1; i++)
        CHECK(protocol_feed(input, bytes));
    piece[PIECE - 1] = '\n';
    CHECK(protocol_feed(input, bytes));
    CHECK(protocol_next_line(input, &line));
    CHECK(line.len == PROTOCOL_MAX_BUFFER - 1);
    CHECK(protocol_feed(input, bytes));
    protocol_input_free(input);

    /* One byte over fails, and the input stays unusable. */
    piece[PIECE - 1] = 'a';
    input = protocol_input_new();
    for (int i = 0; i < PROTOCOL_MAX_BUFFER / PIECE; i++)
        CHECK(protocol_feed(input, bytes));
    CHECK(!protocol_feed(input, S("a")));
    CHECK(!protocol_feed(input, S("")));
    CHECK(!protocol_next_line(input, &line));
    protocol_input_free(input);
    free(piece);
}

/* Parsing */

static protocol_status parse(const char *text, protocol_message *message)
{
    return protocol_parse((hud_str){text, strlen(text)}, message);
}

/* Parses a line that must give this status, then releases it. */
static void expect(const char *text, protocol_status status)
{
    protocol_message message;
    CHECK(parse(text, &message) == status);
    protocol_message_free(&message);
}

/* Parses a line that fails, and checks the ID found in it. */
static void expect_id(const char *text, protocol_status status, hud_value id)
{
    protocol_message message;
    CHECK(parse(text, &message) == status);
    CHECK(message.id && hud_value_equal(protocol_scalar(message.id), id));
    protocol_message_free(&message);
}

static void expect_no_id(const char *text, protocol_status status)
{
    protocol_message message;
    CHECK(parse(text, &message) == status);
    CHECK(message.id == NULL);
    protocol_message_free(&message);
}

static void test_parse_valid(void)
{
    protocol_message message;

    CHECK(parse("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"view.set\",\"params\":{\"window\":\"main\"}}",
                &message) == PROTOCOL_OK);
    CHECK(hud_str_equal(message.method, S("view.set")));
    CHECK(message.id && protocol_scalar(message.id).as.number == 7);
    CHECK(message.params && protocol_kind_of(message.params) == PROTOCOL_OBJECT);
    CHECK(hud_value_equal(protocol_scalar(protocol_member(message.params, S("window"))),
                          hud_string(S("main"))));
    protocol_message_free(&message);

    /* A notification has no ID and may have no params; members may come in any order. */
    CHECK(parse(" {\"method\":\"x\",\"jsonrpc\":\"2.0\"} \r", &message) == PROTOCOL_OK);
    CHECK(message.id == NULL && message.params == NULL && hud_str_equal(message.method, S("x")));
    protocol_message_free(&message);

    /* A null ID is an ID. Empty params are allowed. */
    CHECK(parse("{\"jsonrpc\":\"2.0\",\"id\":null,\"method\":\"x\",\"params\":{}}", &message) == PROTOCOL_OK);
    CHECK(message.id && hud_value_equal(protocol_scalar(message.id), hud_none()));
    CHECK(message.params && protocol_iterate(message.params).remaining == 0);
    protocol_message_free(&message);

    /* Strings may contain escapes, including NUL. */
    CHECK(parse("{\"jsonrpc\":\"2.0\",\"method\":\"a\\u0000b\\n\"}", &message) == PROTOCOL_OK);
    CHECK(hud_str_equal(message.method, (hud_str){"a\0b\n", 4}));
    protocol_message_free(&message);
}

static void test_parse_not_json(void)
{
    expect("", PROTOCOL_PARSE_ERROR);
    expect("   ", PROTOCOL_PARSE_ERROR);
    expect("{", PROTOCOL_PARSE_ERROR);
    expect("not json", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\"} {}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\"}x", PROTOCOL_PARSE_ERROR);

    /* Only standard JSON. */
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",/*c*/\"method\":\"x\"}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",//c\n\"method\":\"x\"}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":NaN}}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":Infinity}}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":-Infinity}}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":01}}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":1e999}}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{\"a\":-1e999}}", PROTOCOL_PARSE_ERROR);
    expect("{'jsonrpc':'2.0'}", PROTOCOL_PARSE_ERROR);
    expect("\xEF\xBB\xBF{\"jsonrpc\":\"2.0\",\"method\":\"x\"}", PROTOCOL_PARSE_ERROR);

    /* Invalid UTF-8, and a raw control character in a string. */
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"\xFF\"}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"\xC3\"}", PROTOCOL_PARSE_ERROR);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"a\tb\"}", PROTOCOL_PARSE_ERROR);

    /* A NUL byte in the line. */
    protocol_message message;
    CHECK(protocol_parse((hud_str){"{\"jsonrpc\":\"2.0\",\"method\":\"x\"}\0{}", 33}, &message) ==
          PROTOCOL_PARSE_ERROR);
    protocol_message_free(&message);
    CHECK(protocol_parse((hud_str){NULL, 0}, &message) == PROTOCOL_PARSE_ERROR);
    CHECK(message.id == NULL && message.params == NULL && message.method.len == 0);
    protocol_message_free(&message);
}

static void test_parse_invalid_request(void)
{
    expect("[]", PROTOCOL_INVALID_REQUEST);
    expect("[{\"jsonrpc\":\"2.0\",\"method\":\"x\"}]", PROTOCOL_INVALID_REQUEST); /* a batch */
    expect("1", PROTOCOL_INVALID_REQUEST);
    expect("\"x\"", PROTOCOL_INVALID_REQUEST);
    expect("null", PROTOCOL_INVALID_REQUEST);
    expect("{}", PROTOCOL_INVALID_REQUEST);

    expect("{\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"1.0\",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":2.0,\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0 \",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.00\",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);

    expect("{\"jsonrpc\":\"2.0\"}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":1}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":null}", PROTOCOL_INVALID_REQUEST);

    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":true}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":{}}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":[1]}", PROTOCOL_INVALID_REQUEST);

    /* Result and error are for replies, which hud does not accept. */
    expect("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":1}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"extra\":1}", PROTOCOL_INVALID_REQUEST);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"\":1}", PROTOCOL_INVALID_REQUEST);
}

static void test_parse_invalid_params(void)
{
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":[]}", PROTOCOL_INVALID_PARAMS);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":[1,2]}", PROTOCOL_INVALID_PARAMS);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":1}", PROTOCOL_INVALID_PARAMS);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":null}", PROTOCOL_INVALID_PARAMS);
    expect("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":\"s\"}", PROTOCOL_INVALID_PARAMS);

    /* Invalid request wins over invalid params. */
    expect("{\"jsonrpc\":\"1.0\",\"method\":\"x\",\"params\":[]}", PROTOCOL_INVALID_REQUEST);
}

static void test_parse_id_recovery(void)
{
    /* Whatever else is wrong, and in any member order. */
    expect_id("{\"jsonrpc\":\"2.0\",\"id\":5}", PROTOCOL_INVALID_REQUEST, hud_number(5));
    expect_id("{\"id\":5,\"jsonrpc\":\"1.0\",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST, hud_number(5));
    expect_id("{\"method\":1,\"jsonrpc\":\"2.0\",\"id\":\"a\"}", PROTOCOL_INVALID_REQUEST, hud_string(S("a")));
    expect_id("{\"extra\":1,\"id\":\"a\",\"jsonrpc\":\"2.0\",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST,
              hud_string(S("a")));
    expect_id("{\"params\":[],\"method\":\"x\",\"jsonrpc\":\"2.0\",\"id\":9}", PROTOCOL_INVALID_PARAMS,
              hud_number(9));
    expect_id("{\"id\":9,\"params\":3,\"method\":\"x\",\"jsonrpc\":\"2.0\"}", PROTOCOL_INVALID_PARAMS,
              hud_number(9));
    expect_id("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":null,\"extra\":0}", PROTOCOL_INVALID_REQUEST,
              hud_none());

    /* No ID, or one that is not valid. */
    expect_no_id("{\"jsonrpc\":\"1.0\",\"method\":\"x\"}", PROTOCOL_INVALID_REQUEST);
    expect_no_id("{\"jsonrpc\":\"2.0\",\"id\":true}", PROTOCOL_INVALID_REQUEST);
    expect_no_id("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":[1]}", PROTOCOL_INVALID_REQUEST);
    expect_no_id("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"id\":{\"a\":1},\"params\":[]}", PROTOCOL_INVALID_REQUEST);
    expect_no_id("[1]", PROTOCOL_INVALID_REQUEST);
    expect_no_id("{bad", PROTOCOL_PARSE_ERROR);
}

static char *nested_params(size_t depth, size_t *len)
{
    const char *head = "{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":";
    size_t head_len = strlen(head);
    char *line = malloc(head_len + depth * 6 + 2 + 1 + 1);
    CHECK(line);
    char *p = line;

    memcpy(p, head, head_len);
    p += head_len;
    for (size_t i = 1; i < depth; i++) {
        memcpy(p, "{\"a\":", 5);
        p += 5;
    }
    *p++ = '{';
    *p++ = '}';
    for (size_t i = 1; i < depth; i++)
        *p++ = '}';
    *p++ = '}'; /* the message itself */
    *len = (size_t)(p - line);
    return line;
}

static protocol_status parse_nested_params(size_t depth)
{
    size_t len;
    char *line = nested_params(depth, &len);
    protocol_message message;
    protocol_status status = protocol_parse((hud_str){line, len}, &message);
    protocol_message_free(&message);
    free(line);
    return status;
}

static protocol_status parse_nested_arrays(size_t depth)
{
    char *line = malloc(depth * 2);
    CHECK(line);
    memset(line, '[', depth);
    memset(line + depth, ']', depth);
    protocol_message message;
    protocol_status status = protocol_parse((hud_str){line, depth * 2}, &message);
    protocol_message_free(&message);
    free(line);
    return status;
}

static void test_parse_depth(void)
{
    /* The message object is level 1. Level 256 is allowed, 257 is not. */
    CHECK(parse_nested_params(255) == PROTOCOL_OK);
    CHECK(parse_nested_params(256) == PROTOCOL_PARSE_ERROR);
    CHECK(parse_nested_params(1000) == PROTOCOL_PARSE_ERROR);

    CHECK(parse_nested_arrays(256) == PROTOCOL_INVALID_REQUEST); /* valid JSON, not an object */
    CHECK(parse_nested_arrays(257) == PROTOCOL_PARSE_ERROR);

    /* Deep enough to overflow the stack if anything recursed. */
    CHECK(parse_nested_arrays(5000000) == PROTOCOL_PARSE_ERROR);
    CHECK(parse_nested_params(1000000) == PROTOCOL_PARSE_ERROR);
}

/* Reading values */

static void test_read_scalars(void)
{
    protocol_message message;
    CHECK(parse("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{"
                "\"s\":\"hi\\u0000there\",\"e\":\"\",\"t\":true,\"f\":false,\"n\":null,"
                "\"i\":-42,\"d\":1.5,\"x\":1e3,"
                "\"a\":[1],\"o\":{}}}",
                &message) == PROTOCOL_OK);
    const protocol_json *p = message.params;

    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("s"))),
                          hud_string((hud_str){"hi\0there", 8})));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("e"))), hud_string(S(""))));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("t"))), hud_bool(true)));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("f"))), hud_bool(false)));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("n"))), hud_none()));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("i"))), hud_number(-42)));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("d"))), hud_number(1.5)));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("x"))), hud_number(1000)));

    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("a"))), hud_none()));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(p, S("o"))), hud_none()));
    CHECK(protocol_kind_of(protocol_member(p, S("a"))) == PROTOCOL_ARRAY);
    CHECK(protocol_kind_of(protocol_member(p, S("o"))) == PROTOCOL_OBJECT);
    CHECK(protocol_kind_of(protocol_member(p, S("i"))) == PROTOCOL_SCALAR);
    CHECK(protocol_kind_of(protocol_member(p, S("n"))) == PROTOCOL_SCALAR);

    /* Absent, or not an object. */
    CHECK(protocol_member(p, S("missing")) == NULL);
    CHECK(protocol_member(p, S("")) == NULL);
    CHECK(protocol_member(protocol_member(p, S("a")), S("s")) == NULL);
    CHECK(protocol_member(protocol_member(p, S("i")), S("s")) == NULL);

    /* NULL, as for an absent member. */
    CHECK(hud_value_equal(protocol_scalar(NULL), hud_none()));
    CHECK(protocol_member(NULL, S("s")) == NULL);
    protocol_message_free(&message);
}

static void test_iterate(void)
{
    protocol_message message;
    CHECK(parse("{\"jsonrpc\":\"2.0\",\"method\":\"x\",\"params\":{"
                "\"list\":[1,\"two\",[3,4],{\"k\":5},6],\"none\":[],\"empty\":{},\"num\":9,"
                "\"obj\":{\"a\":{\"b\":1},\"c\":[true]},\"last\":false}}",
                &message) == PROTOCOL_OK);
    hud_str key;
    const protocol_json *value;

    /* An array, with nested containers skipped over. */
    protocol_iterator it = protocol_iterate(protocol_member(message.params, S("list")));
    CHECK(it.remaining == 5);
    CHECK(protocol_next(&it, &key, &value) && key.len == 0);
    CHECK(protocol_scalar(value).as.number == 1);
    CHECK(protocol_next(&it, &key, &value));
    CHECK(hud_value_equal(protocol_scalar(value), hud_string(S("two"))));
    CHECK(protocol_next(&it, &key, &value) && protocol_kind_of(value) == PROTOCOL_ARRAY);
    protocol_iterator inner = protocol_iterate(value);
    CHECK(protocol_next(&inner, &key, &value) && protocol_scalar(value).as.number == 3);
    CHECK(protocol_next(&inner, &key, &value) && protocol_scalar(value).as.number == 4);
    CHECK(!protocol_next(&inner, &key, &value));
    CHECK(protocol_next(&it, &key, &value) && protocol_kind_of(value) == PROTOCOL_OBJECT);
    CHECK(protocol_scalar(protocol_member(value, S("k"))).as.number == 5);
    CHECK(protocol_next(&it, &key, &value) && protocol_scalar(value).as.number == 6);
    CHECK(!protocol_next(&it, &key, &value));
    CHECK(!protocol_next(&it, &key, &value));

    /* An object, in order, with nested containers skipped over. */
    it = protocol_iterate(message.params);
    CHECK(it.remaining == 6);
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("list")));
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("none")));
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("empty")));
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("num")));
    CHECK(protocol_scalar(value).as.number == 9);
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("obj")));
    inner = protocol_iterate(value);
    CHECK(protocol_next(&inner, &key, &value) && hud_str_equal(key, S("a")));
    CHECK(protocol_next(&inner, &key, &value) && hud_str_equal(key, S("c")));
    CHECK(!protocol_next(&inner, &key, &value));
    CHECK(protocol_next(&it, &key, &value) && hud_str_equal(key, S("last")));
    CHECK(hud_value_equal(protocol_scalar(value), hud_bool(false)));
    CHECK(!protocol_next(&it, &key, &value));

    /* Empty containers, and scalars, have no items. */
    it = protocol_iterate(protocol_member(message.params, S("none")));
    CHECK(it.remaining == 0 && !protocol_next(&it, &key, &value));
    it = protocol_iterate(protocol_member(message.params, S("empty")));
    CHECK(it.remaining == 0 && !protocol_next(&it, &key, &value));
    it = protocol_iterate(protocol_member(message.params, S("num")));
    CHECK(it.remaining == 0 && !protocol_next(&it, &key, &value));
    it = protocol_iterate(NULL);
    CHECK(it.remaining == 0 && !protocol_next(&it, &key, &value));
    protocol_message_free(&message);
}

/* Writing */

/* The line must end with one newline, and have no other. */
static void check_one_line(hud_str line)
{
    CHECK(line.len > 0 && line.data[line.len - 1] == '\n');
    CHECK(memchr(line.data, '\n', line.len) == line.data + line.len - 1);
}

static void test_write_results(void)
{
    protocol_writer *w = protocol_writer_new();
    hud_str line;

    protocol_begin_result(w, NULL);
    protocol_value(w, hud_bool(true));
    line = protocol_finish(w);
    check_one_line(line);
    IS_LINE(line, "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":true}\n");

    /* Each kind of value as the result. */
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_none());
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":null}\n");
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_string(S("ok")));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":\"ok\"}\n");
    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_end_object(w);
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":{}}\n");

    /* Nested objects. */
    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_key(w, S("a"));
    protocol_begin_object(w);
    protocol_key(w, S("b"));
    protocol_value(w, hud_bool(true));
    protocol_key(w, S("c"));
    protocol_begin_object(w);
    protocol_end_object(w);
    protocol_key(w, S("e"));
    protocol_value(w, hud_number(1));
    protocol_end_object(w);
    protocol_key(w, S("d"));
    protocol_value(w, hud_string(S("x")));
    protocol_end_object(w);
    IS_LINE(protocol_finish(w),
            "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":{\"a\":{\"b\":true,\"c\":{},\"e\":1},\"d\":\"x\"}}\n");

    /* Lists of strings, in an object and empty. */
    static const hud_str strings[] = {{"a b", 3}, {"\"\xC3\xA9", 3}, {"", 0}};
    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_key(w, S("a"));
    protocol_strings(w, strings, 3);
    protocol_key(w, S("b"));
    protocol_strings(w, strings, 0);
    protocol_end_object(w);
    IS_LINE(protocol_finish(w),
            "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":{\"a\":[\"a b\",\"\\\"\xC3\xA9\",\"\"],\"b\":[]}}\n");
    /* A list of any values, holding an object, and a handle written as
       null. */
    protocol_begin_result(w, NULL);
    protocol_begin_array(w);
    protocol_value(w, hud_number(1));
    protocol_begin_object(w);
    protocol_key(w, S("a"));
    protocol_begin_array(w);
    protocol_end_object(w);
    protocol_end_object(w);
    protocol_value(w, hud_handle_value((hud_handle){3, 1}));
    protocol_end_object(w);
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":[1,{\"a\":[]},null]}\n");
    /* As with any string, one that is not UTF-8 spoils the message. */
    protocol_begin_result(w, NULL);
    protocol_strings(w, (hud_str[]){{"\xFF", 1}}, 1);
    CHECK(protocol_finish(w).len == 0);

    /* Deeply nested, with no limit of its own. */
    protocol_begin_result(w, NULL);
    for (int i = 0; i < 1000; i++) {
        protocol_begin_object(w);
        protocol_key(w, S("a"));
    }
    protocol_value(w, hud_number(0));
    for (int i = 0; i < 1000; i++)
        protocol_end_object(w);
    line = protocol_finish(w);
    /* The start of the message, 1000 of {"a": and one 0, 1000 closing braces, the message's brace and a newline. */
    CHECK(line.len == strlen("{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":") + 1000 * 5 + 1 + 1000 + 1 + 1);

    protocol_writer_free(w);
}

static void test_write_ids(void)
{
    /* IDs go back exactly as received. */
    static const char *ids[] = {"1", "0", "-5", "\"abc\"", "\"\"", "null", "9007199254740993",
                                "-9007199254740993", "18446744073709551615", "9223372036854775808",
                                "\"a\\nb\\u0000\""};
    protocol_writer *w = protocol_writer_new();

    for (size_t i = 0; i < sizeof ids / sizeof *ids; i++) {
        char text[128];
        snprintf(text, sizeof text, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"method\":\"x\"}", ids[i]);
        protocol_message message;
        CHECK(parse(text, &message) == PROTOCOL_OK);

        protocol_begin_result(w, message.id);
        protocol_value(w, hud_bool(true));
        hud_str line = protocol_finish(w);
        snprintf(text, sizeof text, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":true}\n", ids[i]);
        CHECK(hud_str_equal(line, (hud_str){text, strlen(text)}));

        /* The same for errors, even after the message is released. */
        protocol_write_error(w, message.id, PROTOCOL_INVALID_REQUEST, S("x"));
        protocol_message_free(&message);
        line = protocol_finish(w);
        snprintf(text, sizeof text,
                 "{\"jsonrpc\":\"2.0\",\"id\":%s,\"error\":{\"code\":-32600,\"message\":\"x\"}}\n", ids[i]);
        CHECK(hud_str_equal(line, (hud_str){text, strlen(text)}));
    }
    protocol_writer_free(w);
}

static void test_write_errors_and_events(void)
{
    protocol_writer *w = protocol_writer_new();
    hud_str line;

    protocol_write_error(w, NULL, PROTOCOL_PARSE_ERROR, S("Parse error"));
    line = protocol_finish(w);
    check_one_line(line);
    IS_LINE(line, "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"Parse error\"}}\n");

    protocol_write_error(w, NULL, PROTOCOL_METHOD_NOT_FOUND, S("a \"b\"\n\\ \xC3\xA9"));
    IS_LINE(protocol_finish(w),
            "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32601,\"message\":\"a \\\"b\\\"\\n\\\\ \xC3\xA9\"}}\n");

    protocol_write_error(w, NULL, PROTOCOL_INVALID_PARAMS, S(""));
    IS_LINE(protocol_finish(w),
            "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32602,\"message\":\"\"}}\n");

    protocol_begin_event(w);
    protocol_begin_object(w);
    protocol_key(w, S("window"));
    protocol_value(w, hud_string(S("main")));
    protocol_key(w, S("revision"));
    protocol_value(w, hud_number(12));
    protocol_end_object(w);
    line = protocol_finish(w);
    check_one_line(line);
    IS_LINE(line, "{\"jsonrpc\":\"2.0\",\"method\":\"event\",\"params\":{\"window\":\"main\",\"revision\":12}}\n");
    protocol_writer_free(w);
}

static hud_str write_number(protocol_writer *w, double number)
{
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_number(number));
    return protocol_finish(w);
}

static void test_write_numbers(void)
{
    protocol_writer *w = protocol_writer_new();

#define RESULT(text) "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":" text "}\n"
    IS_LINE(write_number(w, 15), RESULT("15"));
    IS_LINE(write_number(w, 0), RESULT("0"));
    IS_LINE(write_number(w, -0.0), RESULT("0"));
    IS_LINE(write_number(w, -7), RESULT("-7"));
    IS_LINE(write_number(w, 1e15), RESULT("1000000000000000"));
    IS_LINE(write_number(w, 9007199254740992.0), RESULT("9007199254740992"));
    IS_LINE(write_number(w, -9007199254740992.0), RESULT("-9007199254740992"));
    IS_LINE(write_number(w, 0.5), RESULT("0.5"));
    IS_LINE(write_number(w, -2.25), RESULT("-2.25"));
    IS_LINE(write_number(w, 0.1), RESULT("0.1"));

    /* Non-finite numbers are null. */
    IS_LINE(write_number(w, NAN), RESULT("null"));
    IS_LINE(write_number(w, INFINITY), RESULT("null"));
    IS_LINE(write_number(w, -INFINITY), RESULT("null"));

    /* Anything else must read back as the same number. */
    static const double others[] = {9007199254740994.0, 1e300, -1e300, 1e-7, 123456.789, 1.0 / 3,
                                    4.9e-324, 1.7976931348623157e308, 1e22, 1e21 + 1e6, -0.1, 0.30000000000000004};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++) {
        protocol_begin_event(w);
        protocol_begin_object(w);
        protocol_key(w, S("n"));
        protocol_value(w, hud_number(others[i]));
        protocol_end_object(w);

        protocol_message message;
        CHECK(protocol_parse(protocol_finish(w), &message) == PROTOCOL_OK);
        CHECK(protocol_scalar(protocol_member(message.params, S("n"))).as.number == others[i]);
        protocol_message_free(&message);
    }
    protocol_writer_free(w);
}

static void test_write_strings(void)
{
    protocol_writer *w = protocol_writer_new();
    hud_str line;

    protocol_begin_result(w, NULL);
    protocol_value(w, hud_string(S("a\nb\r\t\"\\/\x01\x1f")));
    line = protocol_finish(w);
    check_one_line(line);
    IS_LINE(line, "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":\"a\\nb\\r\\t\\\"\\\\/\\u0001\\u001F\"}\n");

    /* An embedded NUL, and UTF-8 that is passed through. */
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_string((hud_str){"a\0b", 3}));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":\"a\\u0000b\"}\n");
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_string(S("\xC3\xA9\xF0\x9F\x98\x80")));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":\"\xC3\xA9\xF0\x9F\x98\x80\"}\n");

    /* Empty strings, with and without data. */
    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_key(w, S(""));
    protocol_value(w, hud_string((hud_str){NULL, 0}));
    protocol_key(w, S("k\n\"\0"));
    protocol_value(w, hud_string(S("")));
    protocol_end_object(w);
    line = protocol_finish(w);
    check_one_line(line);
    IS_LINE(line, "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":{\"\":\"\",\"k\\n\\\"\\u0000\":\"\"}}\n");

    /* A string that is not valid UTF-8 gives an empty line, and the writer still works. */
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_string(S("\xFF")));
    CHECK(protocol_finish(w).len == 0);
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_bool(false));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":false}\n");
    protocol_writer_free(w);
}

static hud_str write_base64(protocol_writer *w, const char *bytes, size_t len)
{
    protocol_begin_result(w, NULL);
    protocol_base64(w, (const uint8_t *)bytes, len);
    return protocol_finish(w);
}

static void test_write_base64(void)
{
    protocol_writer *w = protocol_writer_new();

    /* 0 to 3 bytes, so each amount of padding, and more than one group. */
    IS_LINE(write_base64(w, NULL, 0), RESULT("\"\""));
    IS_LINE(write_base64(w, "M", 1), RESULT("\"TQ==\""));
    IS_LINE(write_base64(w, "Ma", 2), RESULT("\"TWE=\""));
    IS_LINE(write_base64(w, "Man", 3), RESULT("\"TWFu\""));
    IS_LINE(write_base64(w, "Many", 4), RESULT("\"TWFueQ==\""));

    /* Every digit, including + and /, which JSON leaves as they are. */
    IS_LINE(write_base64(w, "\x00\x10\x83\x10\x51\x87\x20\x92\x8B\x30\xD3\x8F\x41\x14\x93\x51\x55\x97"
                            "\x61\x96\x9B\x71\xD7\x9F\x82\x18\xA3\x92\x59\xA7\xA2\x9A\xAB\xB2\xDB\xAF"
                            "\xC3\x1C\xB3\xD3\x5D\xB7\xE3\x9E\xBB\xF3\xDF\xBF", 48),
            RESULT("\"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/\""));

    /* As a member, followed by another. */
    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_key(w, S("png"));
    protocol_base64(w, (const uint8_t *)"\xFF\xFE", 2);
    protocol_key(w, S("n"));
    protocol_value(w, hud_number(1));
    protocol_end_object(w);
    IS_LINE(protocol_finish(w), RESULT("{\"png\":\"//4=\",\"n\":1}"));
    protocol_writer_free(w);
}

static void test_write_reuse(void)
{
    protocol_writer *w = protocol_writer_new();

    protocol_begin_result(w, NULL);
    protocol_begin_object(w);
    protocol_key(w, S("old"));
    protocol_value(w, hud_number(1));

    /* Starting a message discards one that is not finished, even inside an object. */
    protocol_begin_event(w);
    protocol_value(w, hud_string(S("p")));
    hud_str first = protocol_finish(w);
    IS_LINE(first, "{\"jsonrpc\":\"2.0\",\"method\":\"event\",\"params\":\"p\"}\n");

    protocol_begin_result(w, NULL);
    protocol_value(w, hud_number(2));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":2}\n");

    /* Finishing twice gives the same line. */
    protocol_write_error(w, NULL, PROTOCOL_PARSE_ERROR, S("e"));
    hud_str once = protocol_finish(w);
    IS_LINE(once, "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"e\"}}\n");
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"e\"}}\n");

    for (int i = 0; i < 100; i++) {
        protocol_begin_result(w, NULL);
        protocol_value(w, hud_number(i));
        char expected[64];
        snprintf(expected, sizeof expected, "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":%d}\n", i);
        CHECK(hud_str_equal(protocol_finish(w), (hud_str){expected, strlen(expected)}));
    }

    /* Only one value follows a result. */
    protocol_begin_result(w, NULL);
    protocol_value(w, hud_number(1));
    protocol_value(w, hud_number(2));
    IS_LINE(protocol_finish(w), "{\"jsonrpc\":\"2.0\",\"id\":null,\"result\":1}\n");
    protocol_writer_free(w);
}

/* An event is also a valid request, so it can be read back. */
static void test_round_trip(void)
{
    static const char text[] = "line1\nline2\0\"end\\ \xC3\xA9";
    protocol_writer *w = protocol_writer_new();

    protocol_begin_event(w);
    protocol_begin_object(w);
    protocol_key(w, S("text"));
    protocol_value(w, hud_string((hud_str){text, sizeof text - 1}));
    protocol_key(w, S("nested"));
    protocol_begin_object(w);
    protocol_key(w, S("flag"));
    protocol_value(w, hud_bool(true));
    protocol_end_object(w);
    protocol_end_object(w);
    hud_str line = protocol_finish(w);
    check_one_line(line);

    protocol_message message;
    CHECK(protocol_parse((hud_str){line.data, line.len - 1}, &message) == PROTOCOL_OK);
    CHECK(hud_str_equal(message.method, S("event")));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(message.params, S("text"))),
                          hud_string((hud_str){text, sizeof text - 1})));
    const protocol_json *nested = protocol_member(message.params, S("nested"));
    CHECK(hud_value_equal(protocol_scalar(protocol_member(nested, S("flag"))), hud_bool(true)));
    protocol_message_free(&message);
    protocol_writer_free(w);
}

int main(void)
{
    test_input_lines();
    test_input_large_line();
    test_input_limit();
    test_parse_valid();
    test_parse_not_json();
    test_parse_invalid_request();
    test_parse_invalid_params();
    test_parse_id_recovery();
    test_parse_depth();
    test_read_scalars();
    test_iterate();
    test_write_results();
    test_write_ids();
    test_write_errors_and_events();
    test_write_numbers();
    test_write_strings();
    test_write_base64();
    test_write_reuse();
    test_round_trip();
    protocol_input_free(NULL);
    protocol_writer_free(NULL);
    return 0;
}
