/* The Windows C runtime marks the standard tmpfile as unsafe. */
#define _CRT_SECURE_NO_WARNINGS

#include "app.h"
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

int main(void)
{
    test_conversation();
    test_lines_are_answered_in_order();
    test_long_line();
    test_no_reply();
    test_unfinished_line();
    test_nul_bytes();
    test_too_long();
    return 0;
}
