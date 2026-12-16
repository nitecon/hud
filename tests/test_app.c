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
static int run_image(const char *input, size_t len, const char *image_path, float image_scale)
{
    FILE *in = file_with(input, len);
    FILE *out = tmpfile();
    CHECK(out);
    int code = app_run(in, out, image_path, image_scale);
    rewind(out);
    size_t got = fread(output, 1, MAX_TEXT - 1, out);
    output[got] = 0;
    fclose(in);
    fclose(out);
    return code;
}

static int run_bytes(const char *input, size_t len)
{
    return run_image(input, len, NULL, 1);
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

/* Runs app_run over more than the protocol buffer holds, with no newline. */
static int run_too_long(const char *image_path)
{
    static char block[1 << 16];
    memset(block, 'x', sizeof block);
    FILE *in = tmpfile();
    FILE *out = tmpfile();
    CHECK(in && out);
    for (size_t i = 0; i <= PROTOCOL_MAX_BUFFER / sizeof block; i++)
        CHECK(fwrite(block, 1, sizeof block, in) == sizeof block);
    rewind(in);
    int code = app_run(in, out, image_path, 1);
    fclose(in);
    fclose(out);
    return code;
}

static void test_too_long(void)
{
    CHECK(run_too_long(NULL) == 1);
}

/* Images */

#define IMAGE "test_app.bmp"

/* Runs the input, written with ', with an image, and returns the exit code. */
static int run_to(const char *input, const char *path, float scale)
{
    char sent[MAX_TEXT];
    snprintf(sent, sizeof sent, "%s", input);
    unquote(sent);
    remove(IMAGE);
    return run_image(sent, strlen(sent), path, scale);
}

static int run_quoted(const char *input, float scale)
{
    return run_to(input, IMAGE, scale);
}

static bool image_exists(void)
{
    FILE *file = fopen(IMAGE, "rb");
    if (file)
        fclose(file);
    return file != NULL;
}

/* Reads a little-endian number. */
static uint32_t number_at(const unsigned char *at, int bytes)
{
    uint32_t value = 0;
    for (int i = bytes; i-- > 0;)
        value = value << 8 | at[i];
    return value;
}

#define WINDOW(w, h) "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':" #w ",'height':" #h "}}\n"

static void test_image_errors(void)
{
    /* No window, or one opened and closed. */
    CHECK(run_quoted(INIT, 1) == 1);
    CHECK(run_quoted(INIT WINDOW(5, 3) "{'jsonrpc':'2.0','id':3,'method':'window.close','params':{'window':'main'}}\n", 1) == 1);
    CHECK(!image_exists());

    /* Two windows. */
    CHECK(run_quoted(INIT WINDOW(5, 3)
                     "{'jsonrpc':'2.0','id':3,'method':'window.open','params':{'window':'b','title':'B','width':5,'height':3}}\n", 1) == 1);
    CHECK(!image_exists());

    /* Too big, by scale or by size, and the largest allowed. */
    CHECK(run_quoted(INIT WINDOW(8193, 1), 2) == 1);
    CHECK(run_quoted(INIT WINDOW(1, 16385), 1) == 1);
    CHECK(run_quoted(INIT WINDOW(1000000, 1000000), 4) == 1);
    CHECK(!image_exists());
    CHECK(run_quoted(INIT WINDOW(16384, 1), 1) == 0 && image_exists());
    CHECK(run_quoted(INIT WINDOW(8192, 1), 2) == 0 && image_exists());

    /* The file cannot be written. */
    CHECK(run_to(INIT WINDOW(5, 3), "no such folder/" IMAGE, 1) == 1);

    /* An error while serving writes no image. */
    remove(IMAGE);
    CHECK(run_too_long(IMAGE) == 1);
    CHECK(!image_exists());
}

static void test_image(void)
{
    /* A red panel with a box of half-transparent blue inside its padding. */
    CHECK(run_quoted(INIT WINDOW(5, 3)
                     "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':"
                     "{'type':'panel','padding':1,'background':'#FF0000','children':[{'type':'box','background':'#0000FF80'}]}}}\n",
                     1) == 0);

    /* 5 pixels of 3 bytes, padded to 16, in 3 rows from the bottom. */
    unsigned char file[200];
    FILE *in = fopen(IMAGE, "rb");
    CHECK(in);
    size_t size = fread(file, 1, sizeof file, in);
    fclose(in);
    CHECK(size == 54 + 16 * 3);
    CHECK(file[0] == 'B' && file[1] == 'M' && number_at(file + 2, 4) == size);
    CHECK(number_at(file + 10, 4) == 54 && number_at(file + 14, 4) == 40);
    CHECK(number_at(file + 18, 4) == 5 && number_at(file + 22, 4) == 3);
    CHECK(number_at(file + 26, 2) == 1 && number_at(file + 28, 2) == 24 && number_at(file + 30, 4) == 0);
    for (int y = 0; y < 3; y++) {
        const unsigned char *row = file + 54 + 16 * (2 - y);
        for (int x = 0; x < 5; x++) {
            bool inside = y == 1 && x >= 1 && x <= 3;
            uint32_t want = inside ? 0x7F0080 : 0xFF0000;
            CHECK(number_at(row + 3 * x, 3) == want);
        }
        CHECK(row[15] == 0);
    }

    /* Scaled sizes are rounded: 7.5 and 4.5 pixels. With nothing in the
       window, it stays white. */
    CHECK(run_quoted(INIT WINDOW(5, 3), 1.5f) == 0);
    in = fopen(IMAGE, "rb");
    CHECK(in);
    size = fread(file, 1, sizeof file, in);
    fclose(in);
    CHECK(size == 54 + 24 * 5);
    CHECK(number_at(file + 18, 4) == 8 && number_at(file + 22, 4) == 5);
    for (size_t i = 0; i < 5; i++)
        CHECK(number_at(file + 54 + 24 * i, 3) == 0xFFFFFF && number_at(file + 54 + 24 * i + 21, 3) == 0xFFFFFF);
    remove(IMAGE);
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
    test_image_errors();
    test_image();
    return 0;
}
