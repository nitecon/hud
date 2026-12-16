/* The Windows C runtime marks the standard tmpfile as unsafe. */
#define _CRT_SECURE_NO_WARNINGS

#include "app.h"
#include "image.h"
#include "protocol.h"
#include "test.h"

#include <string.h>

/* Test text uses ' for ", to keep it readable. tmpfile() files are binary, so
   nothing is translated on Windows. */

enum { MAX_TEXT = 1 << 16 };

static char output[MAX_TEXT];

static void unquote(char *text)
{
    for (; *text; text++)
        if (*text == '\'')
            *text = '"';
}

static FILE *file_with(const char *text, size_t len)
{
    FILE *file = tmpfile();
    CHECK(file);
    CHECK(fwrite(text, 1, len, file) == len);
    rewind(file);
    return file;
}

/* Runs app_run over the input and leaves what it wrote in output. */
static int run_bytes(const char *input, size_t len)
{
    FILE *in = file_with(input, len);
    FILE *out = tmpfile();
    CHECK(out);
    int code = app_run(in, out);
    rewind(out);
    size_t got = fread(output, 1, MAX_TEXT - 1, out);
    output[got] = 0;
    fclose(in);
    fclose(out);
    return code;
}

/* Runs the input, written with ', and checks the output, also with '. */
static void check(int at, const char *input, const char *want)
{
    char sent[MAX_TEXT], expected[MAX_TEXT];
    snprintf(sent, sizeof sent, "%s", input);
    snprintf(expected, sizeof expected, "%s", want);
    unquote(sent);
    unquote(expected);
    int code = run_bytes(sent, strlen(sent));
    if (code != 0 || strcmp(output, expected) != 0) {
        fprintf(stderr, "test_app.c:%d: code %d\n  want: %s\n  got:  %s\n", at, code, expected, output);
        exit(1);
    }
}

#define CHECK_RUN(input, want) check(__LINE__, input, want)

#define INIT "{'jsonrpc':'2.0','id':1,'method':'hud.initialize','params':{'protocol':1,'app':{'id':'a','name':'A'}}}\n"
#define INIT_REPLY "{'jsonrpc':'2.0','id':1,'result':{'protocol':1,'version':'" HUD_VERSION "'}}\n"
#define OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,'height':320}}\n"
#define OPEN_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"

static void test_conversation(void)
{
    CHECK_RUN(INIT OPEN
              "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row'}}}\n"
              "{'jsonrpc':'2.0','id':4,'method':'state.get','params':{'window':'main'}}\n",
              INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':5}}\n"
              "{'jsonrpc':'2.0','id':4,'result':{'revision':5,'window':{'width':480,'height':320}}}\n");
}

static void test_lines_are_answered_in_order(void)
{
    /* Several lines in one chunk, and one error between valid lines. */
    CHECK_RUN(INIT "{'jsonrpc':'2.0','method'\n" OPEN,
              INIT_REPLY "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}\n" OPEN_REPLY);
}

static void test_long_line(void)
{
    /* Longer than the chunk the loop reads, so it arrives in pieces. */
    static char input[20000], want[MAX_TEXT];
    size_t len = (size_t)snprintf(input, sizeof input, "%s", INIT);
    len += (size_t)snprintf(input + len, sizeof input - len,
                            "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"window.open\",\"params\":{\"window\":\"main\","
                            "\"title\":\"");
    memset(input + len, 'x', 10000);
    len += 10000;
    len += (size_t)snprintf(input + len, sizeof input - len, "\",\"width\":1,\"height\":1}}\n");
    snprintf(want, sizeof want, "%s%s", INIT_REPLY, OPEN_REPLY);
    unquote(want);
    unquote(input);
    CHECK(run_bytes(input, len) == 0);
    CHECK(strcmp(output, want) == 0);
}

static void test_no_reply(void)
{
    /* A notification gets nothing. */
    CHECK_RUN(INIT "{'jsonrpc':'2.0','method':'window.close','params':{'window':'nope'}}\n", INIT_REPLY);
    CHECK_RUN("", "");
    CHECK_RUN("\n\n", "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}\n"
                      "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}\n");
}

static void test_unfinished_line(void)
{
    /* The last line has no newline, so it is not a message. */
    CHECK_RUN(INIT "{'jsonrpc':'2.0','id':2,'method':'hud.initialize'}", INIT_REPLY);
    CHECK_RUN("{'jsonrpc':'2.0'", "");
}

static void test_nul_bytes(void)
{
    /* A NUL inside a line is invalid JSON, not the end of the line: the line
       after it is still answered. */
    char input[] = "{\"jsonrpc\":\"2.0\",\"a\0b\"}\n" INIT;
    for (size_t i = 0; i < sizeof input; i++) /* unquote stops at the NUL */
        if (input[i] == '\'')
            input[i] = '"';
    CHECK(run_bytes(input, sizeof input - 1) == 0);
    char want[MAX_TEXT];
    snprintf(want, sizeof want, "%s%s",
             "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}\n", INIT_REPLY);
    unquote(want);
    CHECK(strcmp(output, want) == 0);
}

static void test_too_long(void)
{
    /* More than the protocol buffer holds, with no newline. */
    static char block[1 << 16];
    memset(block, 'x', sizeof block);
    FILE *in = tmpfile();
    FILE *out = tmpfile();
    CHECK(in && out);
    for (size_t i = 0; i <= PROTOCOL_MAX_BUFFER / sizeof block; i++)
        CHECK(fwrite(block, 1, sizeof block, in) == sizeof block);
    rewind(in);
    CHECK(app_run(in, out) == 1);
    fclose(in);
    fclose(out);
}

/* Snapshots */

#define WINDOW(name, w, h) \
    "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'" name "','title':'M','width':" #w ",'height':" #h "}}\n"
#define SNAPSHOT(id, params) "{'jsonrpc':'2.0','id':" #id ",'method':'window.snapshot','params':" params "}\n"

/* The value of a base64 digit, or -1. */
static int digit_value(char c)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const char *at = c ? strchr(digits, c) : NULL;
    return at ? (int)(at - digits) : -1;
}

/* Checks that the text, up to the closing quote, is the PNG of these pixels in
   base64. Returns what follows the quote. */
static const char *check_png(const char *text, const uint32_t *pixels, int width, int height)
{
    size_t size;
    uint8_t *png = image_png(pixels, width, height, &size);
    CHECK(png);
    size_t len = 0;
    while (text[len] && text[len] != '"')
        len++;
    CHECK(text[len] == '"' && len == (size + 2) / 3 * 4);

    for (size_t i = 0, at = 0; i < len; i += 4) {
        uint32_t bits = 0;
        int pad = 0;
        for (size_t j = 0; j < 4; j++) {
            int value = digit_value(text[i + j]);
            pad += text[i + j] == '=';
            CHECK(value >= 0 || (text[i + j] == '=' && i + 4 == len && j >= 2));
            bits = bits << 6 | (uint32_t)(value < 0 ? 0 : value);
        }
        for (int j = 0; j < 3 - pad; j++, at++)
            CHECK(at < size && (uint8_t)(bits >> (16 - 8 * j)) == png[at]);
    }
    free(png);
    return text + len + 1;
}

/* Checks a snapshot reply line at the start of the text, written with '.
   Returns the next line. */
static const char *check_snapshot(const char *text, const char *start, const uint32_t *pixels, int width,
                                  int height)
{
    char want[256];
    snprintf(want, sizeof want, "%s", start);
    unquote(want);
    size_t len = strlen(want);
    CHECK(strncmp(text, want, len) == 0);
    text = check_png(text + len, pixels, width, height);
    CHECK(strncmp(text, "}}\n", 3) == 0);
    return text + 3;
}

/* Runs the input, written with ', expecting success. */
static void run_quoted(const char *input)
{
    char sent[MAX_TEXT];
    snprintf(sent, sizeof sent, "%s", input);
    unquote(sent);
    CHECK(run_bytes(sent, strlen(sent)) == 0);
}

static void test_snapshot(void)
{
    /* A red panel with a box of half-transparent blue inside its padding. */
    uint32_t pixels[8 * 5];
    for (int i = 0; i < 15; i++)
        pixels[i] = i / 5 == 1 && i % 5 >= 1 && i % 5 <= 3 ? 0xFF7F0080 : 0xFFFF0000;
    run_quoted(INIT WINDOW("main", 5, 3)
               "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':"
               "{'type':'panel','padding':1,'background':'#FF0000','children':[{'type':'box','background':'#0000FF80'}]}}}\n"
               SNAPSHOT(4, "{'window':'main'}"));
    const char *next = output + strlen(INIT_REPLY) + strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n") +
                       strlen("{'jsonrpc':'2.0','id':3,'result':{'revision':9}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':9,'width':5,'height':3,'png':'", pixels, 5, 3);
    CHECK(*next == 0);

    /* Scaled sizes are rounded: 7.5 and 4.5 pixels. With nothing in the
       window, it stays white. The snapshot is followed by an ordinary request,
       and one without an id, which gets nothing. */
    for (int i = 0; i < 8 * 5; i++)
        pixels[i] = 0xFFFFFFFF;
    run_quoted(INIT WINDOW("main", 5, 3) SNAPSHOT(3, "{'window':'main','scale':1.5}")
               "{'jsonrpc':'2.0','method':'window.snapshot','params':{'window':'main'}}\n"
               "{'jsonrpc':'2.0','id':4,'method':'state.get','params':{'window':'main'}}\n");
    next = output + strlen(INIT_REPLY) + strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':3,'result':{'revision':4,'width':8,'height':5,'png':'", pixels, 8, 5);
    char want[MAX_TEXT] = "{'jsonrpc':'2.0','id':4,'result':{'revision':4,'window':{'width':5,'height':3}}}\n";
    unquote(want);
    CHECK(strcmp(next, want) == 0);

    /* Two windows, each drawn at its own size. */
    run_quoted(INIT WINDOW("a", 2, 1) WINDOW("b", 1, 2) SNAPSHOT(3, "{'window':'b'}") SNAPSHOT(4, "{'window':'a'}"));
    next = output + strlen(INIT_REPLY) + 2 * strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':3,'result':{'revision':4,'width':1,'height':2,'png':'", pixels, 1, 2);
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':4,'width':2,'height':1,'png':'", pixels, 2, 1);
    CHECK(*next == 0);
}

static void test_snapshot_errors(void)
{
    CHECK_RUN(INIT SNAPSHOT(2, "{'window':'main'}") WINDOW("main", 5, 3) SNAPSHOT(3, "{'window':'main','scale':5}")
              WINDOW("big", 8193, 1) SNAPSHOT(4, "{'window':'big'}")
              "{'jsonrpc':'2.0','method':'window.snapshot','params':{'window':'main','scale':5}}\n",
              INIT_REPLY "{'jsonrpc':'2.0','id':2,'error':{'code':-32602,'message':'window: unknown window \\'main\\''}}\n"
              "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"
              "{'jsonrpc':'2.0','id':3,'error':{'code':-32602,'message':'scale: must be a number from 0.5 to 4'}}\n"
              "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"
              "{'jsonrpc':'2.0','id':4,'error':{'code':-32602,'message':'window: would be over 8192 pixels on a side at this scale'}}\n");
}

int main(void)
{
    test_conversation();
    test_lines_are_answered_in_order();
    test_long_line();
    test_no_reply();
    test_unfinished_line();
    test_nul_bytes();
    test_too_long();
    test_snapshot();
    test_snapshot_errors();
    return 0;
}
