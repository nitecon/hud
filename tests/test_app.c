/* The Windows C runtime marks the standard tmpfile as unsafe. */
#define _CRT_SECURE_NO_WARNINGS

#include "app.h"
#include "hal.h"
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

/* Runs app_run and leaves what it wrote in output. */
static int run_app(FILE *in, const struct hal_platform *platform)
{
    FILE *out = tmpfile();
    CHECK(out);
    int code = app_run(in, out, platform);
    rewind(out);
    size_t got = fread(output, 1, MAX_TEXT - 1, out);
    output[got] = 0;
    fclose(out);
    return code;
}

/* Runs app_run, headless, over the input. */
static int run_bytes(const char *input, size_t len)
{
    FILE *in = file_with(input, len);
    int code = run_app(in, NULL);
    fclose(in);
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
#define INIT_REPLY "{'jsonrpc':'2.0','id':1,'result':{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}}\n"
#define OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,'height':320}}\n"
#define OPEN_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"

static void test_conversation(void)
{
    CHECK_RUN(INIT OPEN
              "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row'}}}\n"
              "{'jsonrpc':'2.0','id':4,'method':'state.get','params':{'window':'main'}}\n",
              INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':5}}\n"
              "{'jsonrpc':'2.0','id':4,'result':{'revision':5,'window':{'width':480,'height':320},"
              "'context':{'active':false,'focus':null,'pointer':null}}}\n");
}

static void test_headless_resized(void)
{
    /* Without painting, nothing is sent. */
    CHECK_RUN(INIT OPEN
              "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row','id':'r','on':['resized']}}}\n"
              "{'jsonrpc':'2.0','id':4,'method':'window.snapshot','params':{'window':'nope'}}\n",
              INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':7}}\n"
              "{'jsonrpc':'2.0','id':4,'error':{'code':-32602,'message':'window: unknown window \\'nope\\''}}\n");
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
    CHECK(app_run(in, out, NULL) == 1);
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
   base64, with alpha or without. Returns what follows the quote. */
static const char *check_png(const char *text, const uint32_t *pixels, int width, int height, bool alpha)
{
    size_t size;
    uint8_t *png = image_png(pixels, width, height, alpha, &size);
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
                                  int height, bool alpha)
{
    char want[256];
    snprintf(want, sizeof want, "%s", start);
    unquote(want);
    size_t len = strlen(want);
    CHECK(strncmp(text, want, len) == 0);
    text = check_png(text + len, pixels, width, height, alpha);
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
    /* A red panel with a box of half-transparent blue inside its padding, in
       a window without padding. */
    uint32_t pixels[8 * 5];
    for (int i = 0; i < 15; i++)
        pixels[i] = i / 5 == 1 && i % 5 >= 1 && i % 5 <= 3 ? 0xFF7F0080 : 0xFFFF0000;
    run_quoted(INIT "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M',"
               "'width':5,'height':3,'padding':0}}\n"
               "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':"
               "{'type':'panel','padding':1,'background':'#FF0000','children':[{'type':'box','background':'#0000FF80'}]}}}\n"
               SNAPSHOT(4, "{'window':'main'}"));
    const char *next = output + strlen(INIT_REPLY) + strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n") +
                       strlen("{'jsonrpc':'2.0','id':3,'result':{'revision':10}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':10,'width':5,'height':3,'png':'", pixels,
                          5, 3, false);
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
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':3,'result':{'revision':4,'width':8,'height':5,'png':'", pixels,
                          8, 5, false);
    char want[MAX_TEXT] = "{'jsonrpc':'2.0','id':4,'result':{'revision':4,'window':{'width':5,'height':3},"
                          "'context':{'active':false,'focus':null,'pointer':null}}}\n";
    unquote(want);
    CHECK(strcmp(next, want) == 0);

    /* Two windows, each drawn at its own size. */
    run_quoted(INIT WINDOW("a", 2, 1) WINDOW("b", 1, 2) SNAPSHOT(3, "{'window':'b'}") SNAPSHOT(4, "{'window':'a'}"));
    next = output + strlen(INIT_REPLY) + 2 * strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':3,'result':{'revision':4,'width':1,'height':2,'png':'", pixels,
                          1, 2, false);
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':4,'width':2,'height':1,'png':'", pixels,
                          2, 1, false);
    CHECK(*next == 0);
}

/* A copy of the PNG in the last snapshot reply of the output, to be released
   with free(). */
static char *last_png(void)
{
    const char *at = NULL;
    for (const char *p = strstr(output, "\"png\":\""); p; p = strstr(p + 1, "\"png\":\""))
        at = p + 7;
    CHECK(at);
    size_t len = strcspn(at, "\"");
    char *png = malloc(len + 1);
    CHECK(png);
    memcpy(png, at, len);
    png[len] = 0;
    return png;
}

#define BIG_TEXT(id, text) "{'jsonrpc':'2.0','id':" #id ",'method':'view.set','params':{'window':'main','root':" \
    "{'type':'column','children':[{'type':'text','size':190,'text':'" text "'}]}}}\n"

/* Architecture 7.5: a transparent window's snapshot keeps its alpha. A
   half-transparent red panel in its padding, where nothing is drawn. */
#define CLEAR_OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M'," \
                   "'width':5,'height':3,'padding':1,'transparent':true}}\n"
#define CLEAR_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':" \
                   "{'type':'panel','background':'#FF000080'}}}\n"

static void test_snapshot_transparent(void)
{
    uint32_t pixels[5 * 3];
    for (int i = 0; i < 15; i++)
        pixels[i] = i / 5 == 1 && i % 5 >= 1 && i % 5 <= 3 ? 0x80800000 : 0;
    run_quoted(INIT CLEAR_OPEN CLEAR_VIEW SNAPSHOT(4, "{'window':'main'}"));
    const char *next = output + strlen(INIT_REPLY) + strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':7}}\n") +
                       strlen("{'jsonrpc':'2.0','id':3,'result':{'revision':9}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':9,'width':5,'height':3,'png':'",
                          pixels, 5, 3, true);
    CHECK(*next == 0);
}

static void test_snapshot_atlas_full(void)
{
    /* The first view fills the atlas with large glyphs. The second needs
       glyphs that are not in it, so its first paint finds the atlas full, and
       it is painted again into an empty one. It then looks just as it does
       when painted first. */
    run_quoted(INIT WINDOW("main", 480, 320)
               BIG_TEXT(3, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") SNAPSHOT(4, "{'window':'main'}")
               BIG_TEXT(5, "Save") SNAPSHOT(6, "{'window':'main'}"));
    char *after_full = last_png();
    run_quoted(INIT WINDOW("main", 480, 320) BIG_TEXT(5, "Save") SNAPSHOT(6, "{'window':'main'}"));
    char *alone = last_png();
    CHECK(strcmp(after_full, alone) == 0);
    free(after_full);
    free(alone);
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


/* A fake platform. run delivers a script of events, in which input is written
   with ' for ", and records what app asks of it. A step can instead ask what
   is at a point of a window, between events, and check the answer. */

typedef struct {
    hal_event_type type;
    const char *input; /* HAL_INPUT */
    int window;        /* index in fake_windows, for window events */
    int width, height; /* HAL_RESIZED, with scale and maximized */
    float scale;
    bool maximized;
    float x, y;        /* pointer events, and hit */
    float dx, dy;      /* HAL_SCROLL */
    double time;       /* pointer events */
    bool copy;         /* pointer and drag events */
    bool own;          /* drag events */
    bool failed;       /* HAL_INPUT_ENDED */
    bool dark;         /* HAL_THEME_CHANGED: what dark answers from then on */
    hal_key key;       /* HAL_KEY, with shift */
    bool shift;
    bool active;       /* HAL_ACTIVE */
    bool hit;          /* instead of an event, asks hit at x, y and checks it gives part */
    hal_part part;
    const char *paths[4]; /* HAL_DRAG_DROP of files, up to the first NULL */
} step;

struct hal_window {
    hud_handle node;
    char title[16];
    double width, height;
    bool open, title_bar, transparent;
    int closed_at; /* the step it was closed in */
    int minimized, maximize_toggles; /* window_control calls */
    int repaints, presents;
    hal_cursor cursor;
    int cursors; /* window_cursor calls */
    int image_width, image_height;
    uint32_t *image; /* a copy of the last one presented */
    int wakes;       /* window_wake calls */
    double wake;     /* the seconds of the last */
    int darks;       /* window_dark calls, and the last one's arguments */
    bool dark, follow;
};

static bool reduce; /* what reduce_motion answers */
static bool system_dark; /* what dark answers */

static const step *script;
static size_t script_len;
static bool stopped;
static int current_step;
static hal_window fake_windows[4];
static int fake_window_count;

static bool fake_run(FILE *in, hal_handler handler, hal_hit hit, void *context)
{
    (void)in;
    for (size_t i = 0; i < script_len && !stopped; i++) {
        const step *s = &script[i];
        static char text[MAX_TEXT];
        current_step = (int)i;
        if (s->hit) {
            CHECK(s->window < fake_window_count);
            if (hit(context, fake_windows[s->window].node, s->x, s->y) != s->part) {
                fprintf(stderr, "test_app.c: step %zu: hit at %g, %g is not %d\n", i, s->x, s->y, (int)s->part);
                exit(1);
            }
            continue;
        }
        hud_str paths[4];
        size_t path_count = 0;
        while (path_count < 4 && s->paths[path_count]) {
            paths[path_count] = (hud_str){s->paths[path_count], strlen(s->paths[path_count])};
            path_count++;
        }
        hal_event e = {.type = s->type, .failed = s->failed, .width = s->width, .height = s->height,
                       .scale = s->scale, .maximized = s->maximized, .x = s->x, .y = s->y, .dx = s->dx, .dy = s->dy, .time = s->time,
                       .copy = s->copy, .own = s->own, .paths = paths, .path_count = path_count,
                       .key = s->key, .shift = s->shift, .active = s->active};
        if (s->type == HAL_INPUT) {
            snprintf(text, sizeof text, "%s", s->input);
            unquote(text);
            e.bytes = (hud_str){text, strlen(text)};
        } else if (s->type == HAL_THEME_CHANGED) {
            system_dark = s->dark;
        } else if (s->type != HAL_INPUT_ENDED) {
            CHECK(s->window < fake_window_count);
            e.window = fake_windows[s->window].node;
        }
        handler(context, &e);
    }
    return true;
}

static void fake_stop(void)
{
    CHECK(!stopped);
    stopped = true;
}

static hal_window *fake_open(hud_handle node, hud_str title, double width, double height, bool title_bar,
                             bool transparent)
{
    if (hud_str_equal(title, HUD_STR("fail")))
        return NULL;
    CHECK(fake_window_count < 4 && title.len < 16);
    hal_window *w = &fake_windows[fake_window_count++];
    *w = (hal_window){.node = node, .width = width, .height = height, .open = true, .title_bar = title_bar,
                       .transparent = transparent};
    memcpy(w->title, title.data, title.len);
    return w;
}

static void fake_close(hal_window *w)
{
    CHECK(w->open);
    w->open = false;
    w->closed_at = current_step;
}

static void fake_repaint(hal_window *w)
{
    CHECK(w->open);
    w->repaints++;
}

static void fake_present(hal_window *w, const uint32_t *pixels, int width, int height)
{
    CHECK(w->open);
    w->presents++;
    w->image_width = width;
    w->image_height = height;
    size_t size = (size_t)width * (size_t)height * sizeof *pixels;
    w->image = realloc(w->image, size);
    CHECK(w->image);
    memcpy(w->image, pixels, size);
}

static void fake_control(hal_window *w, hal_control control)
{
    CHECK(w->open);
    if (control == HAL_MINIMIZE)
        w->minimized++;
    else
        w->maximize_toggles++;
}

static void fake_cursor(hal_window *w, hal_cursor cursor)
{
    CHECK(w->open);
    w->cursor = cursor;
    w->cursors++;
}

static void fake_wake(hal_window *w, double seconds)
{
    CHECK(w->open && seconds >= 0);
    w->wakes++;
    w->wake = seconds;
}

/* The last drag_start: from which window, the paths each followed by |,
   and the picture. */
static struct {
    int count;
    hal_window *window;
    char paths[256];
    int width, height, x, y;
    uint32_t *pixels;
} handed;

static void fake_drag_start(hal_window *w, const hud_str *paths, size_t path_count, const uint32_t *pixels, int width,
                            int height, int x, int y)
{
    CHECK(w->open && width >= 0 && height >= 0);
    handed.count++;
    handed.window = w;
    handed.paths[0] = 0;
    for (size_t i = 0; i < path_count; i++) {
        size_t len = strlen(handed.paths);
        snprintf(handed.paths + len, sizeof handed.paths - len, "%.*s|", (int)paths[i].len, paths[i].data);
    }
    handed.width = width;
    handed.height = height;
    handed.x = x;
    handed.y = y;
    size_t size = (size_t)width * (size_t)height * sizeof *pixels;
    handed.pixels = realloc(handed.pixels, size ? size : 1);
    CHECK(handed.pixels);
    if (size)
        memcpy(handed.pixels, pixels, size);
}

static bool fake_reduce(void)
{
    return reduce;
}

static bool fake_dark(void)
{
    return system_dark;
}

static void fake_window_dark(hal_window *w, bool dark, bool follow)
{
    CHECK(w->open);
    w->darks++;
    w->dark = dark;
    w->follow = follow;
}

static const hal_platform fake = {fake_run,     fake_stop,    fake_open,   fake_close,      fake_repaint,
                                  fake_present, fake_control, fake_cursor, fake_wake, fake_drag_start,
                                  fake_reduce,  fake_dark,    fake_window_dark, 0};

/* Runs the script with the platform and leaves what app wrote in output. */
static int run_fake_on(const hal_platform *platform, const step *steps, size_t count)
{
    for (int i = 0; i < fake_window_count; i++)
        free(fake_windows[i].image);
    script = steps;
    script_len = count;
    stopped = false;
    fake_window_count = 0;
    handed.count = 0;
    return run_app(NULL, platform);
}

static int run_fake(const step *steps, size_t count)
{
    return run_fake_on(&fake, steps, count);
}

/* Runs the script and checks the output, written with '. */
static int run_script(int at, const step *steps, size_t count, const char *want)
{
    int code = run_fake(steps, count);
    char expected[MAX_TEXT];
    snprintf(expected, sizeof expected, "%s", want);
    unquote(expected);
    if (strcmp(output, expected) != 0) {
        fprintf(stderr, "test_app.c:%d:\n  want: %s\n  got:  %s\n", at, expected, output);
        exit(1);
    }
    return code;
}

#define RUN_SCRIPT(steps, want) run_script(__LINE__, steps, sizeof steps / sizeof *steps, want)
#define INPUT(text) {.type = HAL_INPUT, .input = text}
#define ENDED {.type = HAL_INPUT_ENDED}
#define AT(kind, w, px, py) {.type = kind, .window = w, .x = px, .y = py}
#define ON(kind, w) {.type = kind, .window = w}

/* A 100 x 50 button "ok" at the top left of a window "main" of 480 x 320,
   within its padding of 10. */
#define BUTTON_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row','padding':0," \
                    "'children':[{'type':'button','id':'ok','on':['click'],'width':100,'height':50,'background':'#FF0000'}]}}}\n"
#define BUTTON_VIEW_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':11}}\n"
#define STATE(id) "{'jsonrpc':'2.0','id':" #id ",'method':'state.get','params':{'window':'main'}}\n"
/* The context in a state.get reply when nothing has the focus, the window is
   not active and the pointer is not over it. */
#define NO_CONTEXT "'context':{'active':false,'focus':null,'pointer':null}"


/* A scroll filling the window, holding five buttons 100 high, so its
   content can move 200. */
#define SCROLL_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'scroll','id':'s'," \
                    "'children':[{'type':'button','height':100},{'type':'button','height':100}," \
                    "{'type':'button','height':100},{'type':'button','height':100},{'type':'button','height':100}]}}}\n"

/* The wheel moves the content, which asks for one paint, and what is under
   the still pointer is then hovered. A movement that moves nothing asks for
   none. */
static void test_platform_scroll(void)
{
    step steps[] = {
        INPUT(INIT OPEN SCROLL_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_MOVE, 0, 50, 50),
        {.type = HAL_SCROLL, .window = 0, .x = 50, .y = 50, .dx = 30}, /* no x to move along */
        {.type = HAL_SCROLL, .window = 0, .x = 50, .y = 50, .dy = 120},
        ON(HAL_PAINT, 0),
        INPUT(STATE(4)),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':15}}\n"
                     "{'jsonrpc':'2.0','id':4,'result':{'revision':19,'window':{'width':480,'height':320},"
                     "'nodes':{'s':{'scroll':{'x':0,'y':120}}},"
                     "'context':{'active':false,'focus':null,'pointer':{'node':'s','path':['s'],'x':50,'y':50}}}}\n") == 0);
    hal_window *w = &fake_windows[0];
    int repaints = w->repaints;
    /* The second button has come under the pointer, and is hovered:
       surface-hover in hud's light theme. */
    CHECK(w->image[50 * 480 + 50] == 0xFFE5E7EB);
    uint32_t thumb = w->image[220 * 480 + 465]; /* moved down the bar with the content */

    steps[5] = (step)ON(HAL_PAINT, 0);
    run_fake(steps, sizeof steps / sizeof *steps);
    CHECK(fake_windows[0].repaints == repaints - 1);
    CHECK(fake_windows[0].image[220 * 480 + 465] != thumb);
}

static void test_platform_window(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN BUTTON_VIEW),
        /* At 125%, and then made larger by the user. */
        {.type = HAL_RESIZED, .window = 0, .width = 600, .height = 400, .scale = 1.25f},
        INPUT(STATE(4)),
        {.type = HAL_RESIZED, .window = 0, .width = 1000, .height = 500, .scale = 1.25f},
        INPUT(STATE(5)),
        ON(HAL_PAINT, 0),
        INPUT(SNAPSHOT(6, "{'window':'main','scale':1.25}")),
        ENDED,
        INPUT(STATE(7)), /* after the end, ignored */
    };
    const char *want = INIT_REPLY OPEN_REPLY BUTTON_VIEW_REPLY
        "{'jsonrpc':'2.0','id':4,'result':{'revision':11,'window':{'width':480,'height':320}," NO_CONTEXT "}}\n"
        "{'jsonrpc':'2.0','id':5,'result':{'revision':13,'window':{'width':800,'height':400}," NO_CONTEXT "}}\n";
    CHECK(run_fake(steps, sizeof steps / sizeof *steps) == 0);
    char expected[MAX_TEXT];
    snprintf(expected, sizeof expected, "%s", want);
    unquote(expected);
    CHECK(strncmp(output, expected, strlen(expected)) == 0);

    /* The window was opened as asked, drawn at its size in pixels, and closed
       when the input ended. */
    hal_window *w = &fake_windows[0];
    CHECK(fake_window_count == 1 && strcmp(w->title, "M") == 0 && w->width == 480 && w->height == 320);
    CHECK(stopped && !w->open);
    CHECK(w->presents == 1 && w->image_width == 1000 && w->image_height == 500);
    CHECK(w->image[0] == 0xFFFFFFFF && w->image[20 * 1000 + 20] == 0xFFFF0000 && w->image[1000 * 500 - 1] == 0xFFFFFFFF);

    /* The snapshot at the same scale is the same picture. */
    const char *next = check_snapshot(output + strlen(expected),
                                      "{'jsonrpc':'2.0','id':6,'result':{'revision':13,'width':1000,'height':500,'png':'",
                                      w->image, 1000, 500, false);
    CHECK(*next == 0);
}

static void test_platform_click(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN BUTTON_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        /* A click. */
        AT(HAL_POINTER_MOVE, 0, 10, 10),
        AT(HAL_POINTER_DOWN, 0, 10, 10),
        AT(HAL_POINTER_UP, 0, 20, 20),
        /* Released elsewhere. */
        AT(HAL_POINTER_DOWN, 0, 10, 10),
        AT(HAL_POINTER_UP, 0, 200, 20),
        /* Interrupted. */
        AT(HAL_POINTER_DOWN, 0, 10, 10),
        ON(HAL_CAPTURE_LOST, 0),
        AT(HAL_POINTER_UP, 0, 10, 10),
        ON(HAL_POINTER_LEAVE, 0),
        /* The host removes the button between press and release. */
        AT(HAL_POINTER_DOWN, 0, 10, 10),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'remove','node':'ok'}]}}\n"),
        AT(HAL_POINTER_UP, 0, 10, 10),
        ON(HAL_CLOSE_REQUESTED, 0),
        ENDED,
    };
    int code = RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY BUTTON_VIEW_REPLY
                          /* The press also gave the button the focus, which goes
                             when the button does. */
                          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':15,'node':'ok','type':'click'}}\n"
                          "{'jsonrpc':'2.0','id':4,'result':{'revision':25}}\n"
                          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':26,'type':'close_requested'}}\n");
    CHECK(code == 0 && stopped);
    /* hud did not close the window when asked, only when the input ended. */
    CHECK(!fake_windows[0].open && fake_windows[0].closed_at == (int)(sizeof steps / sizeof *steps) - 1);
}

/* Two 100 x 50 buttons, "a" and "b" 20 apart, in a window that asks for
   context_changed. */
#define KEY_OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,'height':320," \
                 "'events':['context_changed']}}\n"
#define KEY_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row','padding':0," \
                 "'gap':20,'children':[{'type':'button','id':'a','on':['click'],'width':100,'height':50}," \
                 "{'type':'button','id':'b','on':['click'],'width':100,'height':50}]}}}\n"
#define KEY(k, back) {.type = HAL_KEY, .window = 0, .key = k, .shift = back}
#define ACTIVE(is) {.type = HAL_ACTIVE, .window = 0, .active = is}
#define CONTEXT(rev, active, focus, pointer) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
    ",'type':'context_changed','active':" active ",'focus':" focus ",'pointer':" pointer "}}\n"
#define FOCUS_A "{'node':'a','path':['a']}"
#define FOCUS_B "{'node':'b','path':['b']}"

/* Tab, Shift+Tab, Enter and Space, the window becoming active, and the
   pointer, as the host sees them. */
static void test_platform_keys(void)
{
    static const step steps[] = {
        INPUT(INIT KEY_OPEN KEY_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        ACTIVE(true),
        KEY(HAL_KEY_TAB, false),
        KEY(HAL_KEY_TAB, false),
        KEY(HAL_KEY_TAB, true),
        KEY(HAL_KEY_ENTER, false),
        KEY(HAL_KEY_SPACE, false),
        /* Across two named nodes, and within one. */
        AT(HAL_POINTER_MOVE, 0, 10, 10),
        AT(HAL_POINTER_MOVE, 0, 20, 20),
        AT(HAL_POINTER_MOVE, 0, 150, 10),
        /* Enter while a press is held does nothing. */
        AT(HAL_POINTER_DOWN, 0, 150, 10),
        KEY(HAL_KEY_ENTER, false),
        AT(HAL_POINTER_UP, 0, 150, 10),
        ACTIVE(false),
        INPUT(STATE(4)),
        ENDED,
    };
#define CLICKED(rev, id) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev ",'node':'" id "','type':'click'}}\n"
    CHECK(RUN_SCRIPT(steps, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n"
                     "{'jsonrpc':'2.0','id':3,'result':{'revision':16}}\n"
                     CONTEXT(17, "true", "null", "null")
                     CONTEXT(19, "true", FOCUS_A, "null")
                     CONTEXT(20, "true", FOCUS_B, "null")
                     CONTEXT(21, "true", FOCUS_A, "null")
                     CLICKED(21, "a") CLICKED(21, "a")
                     CONTEXT(22, "true", FOCUS_A, FOCUS_A)
                     CONTEXT(24, "true", FOCUS_A, FOCUS_B)
                     /* The press gives b the focus; the click is its release. */
                     CONTEXT(27, "true", FOCUS_B, FOCUS_B)
                     CLICKED(28, "b")
                     CONTEXT(29, "false", FOCUS_B, FOCUS_B)
                     "{'jsonrpc':'2.0','id':4,'result':{'revision':29,'window':{'width':480,'height':320},"
                     "'context':{'active':false,'focus':" FOCUS_B ",'pointer':{'node':'b','path':['b'],'x':150,'y':10}}}}\n") == 0);
#undef CLICKED
}

/* Tab draws the window once more, with the ring around the focus only
   while the window is active. */
static void test_platform_ring(void)
{
    step steps[] = {
        INPUT(INIT KEY_OPEN KEY_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        ACTIVE(true),
        ON(HAL_PAINT, 0),
        KEY(HAL_KEY_TAB, false),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    enum { STEPS = sizeof steps / sizeof *steps };
    /* Without the Tab, and the paint after it. */
    steps[5] = (step)ENDED;
    CHECK(run_fake(steps, 6) == 0);
    int repaints = fake_windows[0].repaints;
    CHECK(fake_windows[0].image[35 * 480 + 112] == 0xFFFFFFFF);
    steps[5] = (step)KEY(HAL_KEY_TAB, false);
    CHECK(run_fake(steps, STEPS) == 0);
    CHECK(fake_windows[0].repaints == repaints + 1);
    /* a reaches x 110, inside the window's padding of 10: the ring is 1
       unit outside it, 2 wide, at x 111 and 112. */
    CHECK(fake_windows[0].image[35 * 480 + 112] != 0xFFFFFFFF);
    CHECK(fake_windows[0].image[35 * 480 + 115] == 0xFFFFFFFF);
    /* Not while inactive. */
    steps[3] = (step)ACTIVE(false);
    CHECK(run_fake(steps, STEPS) == 0);
    CHECK(fake_windows[0].image[35 * 480 + 112] == 0xFFFFFFFF);
}

/* A button "ok" whose label is a text node, at the left of a row. */
#define LABEL_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row','padding':0," \
                   "'children':[{'type':'button','id':'ok','on':['click'],'background':'#2563EB'," \
                   "'children':[{'type':'text','id':'label','text':'OK','color':'#FFFFFF'}]}]}}}\n"
#define LABEL_PATCH "{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':" \
                    "[{'op':'set','node':'label','props':{'text':'A much longer label'}}]}}\n"
#define CLICK(px, py) AT(HAL_POINTER_DOWN, 0, px, py), AT(HAL_POINTER_UP, 0, px, py)

static void test_platform_label(void)
{
    /* The button fits "OK", about 20 wide, and its padding, so x 60 is beyond
       it until the longer label makes it wider. y 160 is the middle of the
       window, where the label is. */
    static const step steps[] = {
        INPUT(INIT OPEN LABEL_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        CLICK(15, 160), /* on the label: the button is clicked */
        CLICK(60, 160), /* beyond the button: nothing */
        INPUT(LABEL_PATCH),
        CLICK(60, 160), /* now on the label of the wider button */
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':12}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':16,'node':'ok','type':'click'}}\n"
                            "{'jsonrpc':'2.0','id':4,'result':{'revision':18}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':21,'node':'ok','type':'click'}}\n") == 0);

    /* The label is drawn in the window, in white on the blue button: the
       middle row has pixels of both, and some between them. */
    hal_window *w = &fake_windows[0];
    CHECK(w->image_width == 480 && w->image_height == 320);
    bool white = false, blue = false, between = false;
    for (int x = 0; x < 40; x++) {
        uint32_t pixel = w->image[160 * 480 + x];
        white = white || pixel == 0xFFFFFFFF;
        blue = blue || pixel == 0xFF2563EB;
        between = between || (pixel != 0xFFFFFFFF && pixel != 0xFF2563EB);
    }
    CHECK(white && blue && between);
}

/* A 100 x 50 button "ok" at the top left, with hud's own look. */
#define PLAIN_BUTTON_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row'," \
                          "'padding':0,'children':[{'type':'button','id':'ok','width':100,'height':50}]}}}\n"

/* hud's button shows its state, and each change of state draws the window
   again. The window is drawn after the first count of the events. */
static void test_platform_button_states(void)
{
    static const step events[] = {
        AT(HAL_POINTER_MOVE, 0, 10, 10), /* hovered */
        AT(HAL_POINTER_DOWN, 0, 10, 10), /* pressed */
        AT(HAL_POINTER_UP, 0, 10, 10),   /* hovered */
        ON(HAL_POINTER_LEAVE, 0),        /* normal */
    };
    /* surface, surface-hover and surface-pressed in hud's light theme. */
    static const uint32_t colors[] = {0xFFF3F4F6, 0xFFE5E7EB, 0xFFD1D5DB, 0xFFE5E7EB, 0xFFF3F4F6};
    enum { EVENTS = sizeof events / sizeof *events };
    system_dark = false;
    int repaints = 0;
    for (size_t count = 0; count <= EVENTS; count++) {
        step steps[EVENTS + 4] = {
            INPUT(INIT OPEN PLAIN_BUTTON_VIEW),
            {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        };
        memcpy(steps + 2, events, count * sizeof *events);
        steps[2 + count] = (step)ON(HAL_PAINT, 0);
        steps[3 + count] = (step)ENDED;
        CHECK(run_fake(steps, count + 4) == 0);
        hal_window *w = &fake_windows[0];
        CHECK(w->image[20 * 480 + 20] == colors[count]);
        CHECK(count == 0 || w->repaints == repaints + 1);
        repaints = w->repaints;
    }
}

/* Two buttons on a canvas that overlap at x 60 to 110: "a" is listed first
   but raised, so it is on top, until it is not. */
#define DEPTH_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'canvas'," \
                   "'children':[{'type':'button','id':'a','on':['click'],'width':100,'height':50,'elevation':4}," \
                   "{'type':'button','id':'b','on':['click'],'x':50,'width':100,'height':50}]}}}\n"
#define DEPTH_PATCH "{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':" \
                    "[{'op':'set','node':'a','props':{'elevation':null}}]}}\n"

static void test_platform_depth(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN DEPTH_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1.5f},
        CLICK(80, 30),  /* a, on top */
        CLICK(20, 30),  /* a */
        CLICK(130, 30), /* b */
        CLICK(80, 62),  /* in a's shadow, beneath it: nothing */
        INPUT(DEPTH_PATCH),
        CLICK(80, 30),  /* b, now listed later at the same elevation */
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':15}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':21,'node':'a','type':'click'}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':23,'node':'a','type':'click'}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':28,'node':'b','type':'click'}}\n"
                            "{'jsonrpc':'2.0','id':4,'result':{'revision':30}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':33,'node':'b','type':'click'}}\n") == 0);
}

/* A window without a title bar: a header that moves it, with a heading that
   grows and window_buttons at its right, 342 to 480 by 32, in black, over a
   body that does not. */
#define BAR_OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,'height':320,'title_bar':false}}\n"
#define BAR_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'dock','children':[" \
                 "{'type':'panel','area':'top','padding':0,'drag_window':true,'children':[{'type':'row','children':[" \
                 "{'type':'heading','text':'Notes','size':13,'padding':6,'grow':1},{'type':'window_buttons','color':'#000000'}]}]}," \
                 "{'type':'panel','children':[{'type':'button','id':'ok','on':['click'],'width':50,'height':20}]}]}}}\n"
#define HIT(px, py, want) {.hit = true, .window = 0, .x = px, .y = py, .part = want}

static void test_platform_title_bar(void)
{
    static const step steps[] = {
        INPUT(INIT BAR_OPEN BAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        /* The header and its heading move the window, its buttons and the body do not. */
        HIT(10, 10, HAL_PART_DRAG),
        HIT(300, 30, HAL_PART_DRAG),
        HIT(360, 16, HAL_PART_CONTENT),
        HIT(400, 5, HAL_PART_MAXIMIZE),
        HIT(433, 31, HAL_PART_MAXIMIZE),
        HIT(460, 16, HAL_PART_CONTENT),
        HIT(200, 100, HAL_PART_CONTENT),
        HIT(20, 45, HAL_PART_CONTENT), /* the button in the body */
        /* Minimize, then maximize. */
        CLICK(360, 16),
        CLICK(411, 16),
        /* Pressed on minimize and released on close, or the other way: nothing. */
        AT(HAL_POINTER_DOWN, 0, 360, 16),
        AT(HAL_POINTER_UP, 0, 460, 16),
        AT(HAL_POINTER_DOWN, 0, 460, 16),
        AT(HAL_POINTER_MOVE, 0, 360, 16),
        AT(HAL_POINTER_UP, 0, 360, 16),
        /* Pressed and the capture lost. */
        AT(HAL_POINTER_DOWN, 0, 411, 16),
        ON(HAL_CAPTURE_LOST, 0),
        AT(HAL_POINTER_UP, 0, 411, 16),
        AT(HAL_POINTER_MOVE, 0, 200, 200),
        /* Maximized at the same size, the button shows restore. */
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1, .maximized = true},
        ON(HAL_PAINT, 0),
        /* Close asks the host. */
        CLICK(460, 16),
        ENDED,
    };
    int code = RUN_SCRIPT(steps, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n"
                                            "{'jsonrpc':'2.0','id':3,'result':{'revision':23}}\n"
                                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':54,'type':'close_requested'}}\n");
    CHECK(code == 0);
    hal_window *w = &fake_windows[0];
    CHECK(!w->title_bar && w->minimized == 1 && w->maximize_toggles == 1);
    /* Restore: the back square starts 2 to the right of the front one, which
       is 2 lower. The square of maximize would have its corner at 406, 11. */
    CHECK(w->presents == 1 && w->image[11 * 480 + 406] == 0xFFFFFFFF && w->image[11 * 480 + 408] == 0xFF000000 &&
          w->image[13 * 480 + 406] == 0xFF000000);

    /* Hit is not asked for a window with a title bar, but answers alike. */
    static const step plain[] = {
        INPUT(INIT OPEN BAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        HIT(10, 10, HAL_PART_DRAG),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(plain, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':22}}\n") == 0);
    w = &fake_windows[0];
    CHECK(w->title_bar && w->image[11 * 480 + 406] == 0xFF000000);
}

/* A transparent window has no title bar, and is presented clear where
   nothing is drawn, as its snapshot is. */
static void test_platform_transparent(void)
{
    static const step steps[] = {
        INPUT(INIT CLEAR_OPEN CLEAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 5, .height = 3, .scale = 1},
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':7}}\n"
                                       "{'jsonrpc':'2.0','id':3,'result':{'revision':9}}\n") == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->transparent && !w->title_bar && w->presents == 1);
    CHECK(w->image[0] == 0 && w->image[5 + 2] == 0x80800000 && w->image[14] == 0);

    /* Others are not. */
    static const step plain[] = {INPUT(INIT OPEN), ENDED};
    CHECK(RUN_SCRIPT(plain, INIT_REPLY OPEN_REPLY) == 0);
    CHECK(!fake_windows[0].transparent && fake_windows[0].title_bar);
}

/* Where the system draws the buttons, as on macOS, window_buttons only keeps
   their space, first in its row: 0 to 78, and the heading follows. */
static void test_platform_system_buttons(void)
{
    hal_platform system = fake;
    system.buttons_width = 78;
    static const step steps[] = {
        INPUT(INIT BAR_OPEN BAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        HIT(40, 16, HAL_PART_CONTENT),
        HIT(100, 10, HAL_PART_DRAG),
        HIT(460, 16, HAL_PART_DRAG),
        CLICK(40, 16),
        CLICK(411, 16),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(run_fake_on(&system, steps, sizeof steps / sizeof *steps) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(!w->title_bar && w->minimized == 0 && w->maximize_toggles == 0 && !strstr(output, "close_requested"));
    /* Nothing is drawn there, and the heading starts after it. */
    CHECK(w->presents == 1);
    bool blank = true, text = false;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 480; x++) {
            uint32_t pixel = w->image[y * 480 + x];
            if (x < 88 + 6)
                blank = blank && pixel == 0xFFFFFFFF;
            else
                text = text || pixel != 0xFFFFFFFF;
        }
    CHECK(blank && text);

    /* With the system's title bar, hud draws the buttons as elsewhere. */
    static const step plain[] = {
        INPUT(INIT OPEN BAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(run_fake_on(&system, plain, sizeof plain / sizeof *plain) == 0);
    w = &fake_windows[0];
    CHECK(w->title_bar && w->image[11 * 480 + 406] == 0xFF000000);

    /* So it does in a transparent window, which has no buttons of the system. */
    static const step clear[] = {
        INPUT(INIT "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,"
                   "'height':320,'transparent':true}}\n" BAR_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(run_fake_on(&system, clear, sizeof clear / sizeof *clear) == 0);
    w = &fake_windows[0];
    CHECK(w->transparent && !w->title_bar && w->image[11 * 480 + 406] == 0xFF000000);
}

/* A side section "side", 100 wide and at most 200, whose handle is at x
   100.5, beside a panel with a button "ok" 50 by 20 in its padding. Both
   sections ask for resized. */
#define SIDE_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'dock','children':[" \
                  "{'type':'box','id':'side','area':'left','width':100,'max':200,'resizable':true,'on':['resized']}," \
                  "{'type':'panel','id':'body','on':['resized'],'children':[" \
                  "{'type':'button','id':'ok','on':['click'],'width':50,'height':20}]}]}}}\n"
#define TIMED(kind, px, py, t) {.type = kind, .window = 0, .x = px, .y = py, .time = t}

static void test_platform_handle(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN SIDE_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0), /* the first sizes are only kept */
        AT(HAL_POINTER_MOVE, 0, 50, 50),
        AT(HAL_POINTER_MOVE, 0, 101.5f, 100), /* over the handle */
        TIMED(HAL_POINTER_DOWN, 101.5f, 100, 1),
        AT(HAL_POINTER_MOVE, 0, 151.5f, 100),
        AT(HAL_POINTER_MOVE, 0, 161.5f, 100),
        ON(HAL_PAINT, 0), /* one event each, with the latest size */
        /* Beyond its max, onto the button, and released there: no click. */
        AT(HAL_POINTER_MOVE, 0, 230, 20),
        ON(HAL_PAINT, 0),
        ON(HAL_PAINT, 0), /* nothing changed */
        AT(HAL_POINTER_UP, 0, 230, 20),
        ON(HAL_PAINT, 0), /* the last, though the size is the same */
        ON(HAL_PAINT, 0),
        INPUT(STATE(4)),
        CLICK(230, 20), /* the button still works */
        ENDED,
    };
    #define RESIZED(rev, id, w, h, dragging) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
        ",'node':'" id "','type':'resized','width':" #w ",'height':" #h ",'dragging':" #dragging "}}\n"
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':18}}\n"
                            RESIZED(22, "side", 160, 320, true) RESIZED(22, "body", 319, 320, true)
                            RESIZED(23, "side", 200, 320, true) RESIZED(23, "body", 279, 320, true)
                            RESIZED(24, "side", 200, 320, false) RESIZED(24, "body", 279, 320, false)
                            "{'jsonrpc':'2.0','id':4,'result':{'revision':24,'window':{'width':480,'height':320},"
                            "'nodes':{'side':{'size':200}},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'ok','path':['ok','body'],'x':230,'y':20}}}}\n"
                            "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':28,'node':'ok','type':'click'}}\n") == 0);
    /* The cursor showed the handle from hovering it until the release. */
    hal_window *w = &fake_windows[0];
    CHECK(w->cursors == 2 && w->cursor == HAL_CURSOR_ARROW && w->presents == 6 && w->wakes == 0);

    /* Losing the capture ends a drag, keeping the size. Two presses within
       0.4 seconds, without a drag after the first, restore the host's size,
       and the second does not drag. */
    static const step twice[] = {
        INPUT(INIT OPEN SIDE_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        AT(HAL_POINTER_MOVE, 0, 101.5f, 100),
        TIMED(HAL_POINTER_DOWN, 101.5f, 100, 1),
        AT(HAL_POINTER_MOVE, 0, 121.5f, 100),
        ON(HAL_CAPTURE_LOST, 0),
        AT(HAL_POINTER_MOVE, 0, 140, 100),
        INPUT(STATE(4)),
        TIMED(HAL_POINTER_DOWN, 121.5f, 100, 2),
        TIMED(HAL_POINTER_UP, 121.5f, 100, 2.1),
        TIMED(HAL_POINTER_DOWN, 121.5f, 100, 2.3),
        AT(HAL_POINTER_MOVE, 0, 150, 100),
        TIMED(HAL_POINTER_UP, 150, 100, 2.35),
        INPUT(STATE(5)),
        /* With a drag after the first, the second press drags again. */
        TIMED(HAL_POINTER_DOWN, 101, 100, 3),
        AT(HAL_POINTER_MOVE, 0, 111, 100),
        TIMED(HAL_POINTER_UP, 111, 100, 3.1),
        TIMED(HAL_POINTER_DOWN, 111, 100, 3.2),
        AT(HAL_POINTER_MOVE, 0, 116, 100),
        TIMED(HAL_POINTER_UP, 116, 100, 3.3),
        INPUT(STATE(6)),
        /* Too slow. */
        TIMED(HAL_POINTER_DOWN, 115.5f, 100, 5),
        TIMED(HAL_POINTER_UP, 115.5f, 100, 5.1),
        TIMED(HAL_POINTER_DOWN, 115.5f, 100, 5.6),
        TIMED(HAL_POINTER_UP, 115.5f, 100, 5.7),
        INPUT(STATE(7)),
        ENDED,
    };
    CHECK(RUN_SCRIPT(twice, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':18}}\n"
                            "{'jsonrpc':'2.0','id':4,'result':{'revision':22,'window':{'width':480,'height':320},"
                            "'nodes':{'side':{'size':120}},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':140,'y':100}}}}\n"
                            "{'jsonrpc':'2.0','id':5,'result':{'revision':28,'window':{'width':480,'height':320},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':150,'y':100}}}}\n"
                            "{'jsonrpc':'2.0','id':6,'result':{'revision':35,'window':{'width':480,'height':320},"
                            "'nodes':{'side':{'size':115}},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':116,'y':100}}}}\n"
                            "{'jsonrpc':'2.0','id':7,'result':{'revision':39,'window':{'width':480,'height':320},"
                            "'nodes':{'side':{'size':115}},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':null,'path':[],'x':115.5,'y':100}}}}\n") == 0);
    CHECK(fake_windows[0].cursor == HAL_CURSOR_RESIZE_X);
}

/* A header that moves the window and has a handle at its bottom, 32.5. */
#define HEAD_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'dock','children':[" \
                  "{'type':'panel','id':'head','area':'top','height':32,'resizable':true,'drag_window':true,'on':['resized']}," \
                  "{'type':'panel','id':'body','on':['resized']}]}}}\n"

static void test_platform_handle_header(void)
{
    static const step steps[] = {
        INPUT(INIT BAR_OPEN HEAD_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        /* The handle is content, though the header moves the window. */
        HIT(10, 10, HAL_PART_DRAG),
        HIT(10, 29, HAL_PART_CONTENT),
        HIT(10, 36, HAL_PART_CONTENT),
        AT(HAL_POINTER_MOVE, 0, 10, 33),
        AT(HAL_POINTER_DOWN, 0, 10, 33),
        AT(HAL_POINTER_MOVE, 0, 10, 53),
        AT(HAL_POINTER_UP, 0, 10, 53),
        /* The window is resized after the drag: events without dragging. */
        {.type = HAL_RESIZED, .window = 0, .width = 600, .height = 400, .scale = 1},
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n"
                            "{'jsonrpc':'2.0','id':3,'result':{'revision':15}}\n"
                            RESIZED(21, "head", 600, 52, false) RESIZED(21, "body", 600, 347, false)) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->cursors == 1 && w->cursor == HAL_CURSOR_RESIZE_Y);
}

/* Drag and drop on a canvas: a list of 40-high rows a, b, one without an
   ID, d and e, at 0 to 200 by 0 to 200, that takes items between its rows;
   a blue bin at 220 to 340 by 0 to 150 that takes them, holding a panel at
   its top, 0 to 50, that does too; a green box raised over the bin's
   bottom, 100 to 200; a button that can be dragged at 360 to 440 by 0 to
   40; and a round panel at 220 to 320 by 210 to 310 filled by one that
   takes items. A row of two 50-wide items f and g at 0 to 200 by 240 to
   280 takes them between its items. The window has no padding. */
#define DND_OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':480,'height':320,'padding':0}}\n"
#define DND_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'canvas','padding':0,'children':[" \
    "{'type':'column','id':'list','width':200,'height':200,'padding':0,'gap':0,'drop':['item'],'drop_between':true,'children':[" \
    "{'type':'panel','id':'a','height':40,'drag':'item','background':'#FF0000'}," \
    "{'type':'panel','id':'b','height':40,'drag':'item'},{'type':'panel','height':40}," \
    "{'type':'panel','id':'d','height':40,'drag':'item'},{'type':'panel','id':'e','height':40,'drag':'item'}]}," \
    "{'type':'panel','id':'bin','x':220,'width':120,'height':150,'padding':0,'drop':['item'],'background':'#0000FF','children':[" \
    "{'type':'panel','id':'inner','height':50,'drop':['item']}]}," \
    "{'type':'box','x':220,'y':100,'width':120,'height':100,'elevation':4,'background':'#00FF00'}," \
    "{'type':'button','id':'btn','x':360,'width':80,'height':40,'drag':'item','on':['click']}," \
    "{'type':'panel','x':220,'y':210,'width':100,'height':100,'radius':50,'padding':0,'children':[" \
    "{'type':'panel','id':'deep','width':100,'height':100,'drop':['item']}]}," \
    "{'type':'row','id':'strip','y':240,'width':200,'height':40,'padding':0,'gap':0,'drop':['item'],'drop_between':true," \
    "'children':[{'type':'panel','id':'f','width':50,'drag':'item'},{'type':'panel','id':'g','width':50,'drag':'item'}]}]}}}\n"
#define DND_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n{'jsonrpc':'2.0','id':3,'result':{'revision':77}}\n"
#define DRAG(x0, y0, x1, y1) AT(HAL_POINTER_DOWN, 0, x0, y0), AT(HAL_POINTER_MOVE, 0, x1, y1), AT(HAL_POINTER_UP, 0, x1, y1)
#define DROP(rev, target, source, rest) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
    ",'node':'" target "','type':'drop','kind':'item','source':'" source "'" rest "}}\n"
#define MOVED ",'action':'move'"
#define BEFORE(id) ",'before':'" id "','action':'move'"

static void test_platform_drop(void)
{
    /* Onto targets: the innermost, not one hidden by a raised node or cut
       off at a round corner, and nothing at all. */
    static const step targets[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 102, 22), /* not yet */
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_UP, 0, 230, 80),
        DRAG(100, 20, 230, 20),
        DRAG(100, 20, 230, 120),
        DRAG(100, 20, 222, 212),
        DRAG(100, 20, 270, 260),
        DRAG(100, 20, 400, 300),
        ENDED,
    };
    CHECK(RUN_SCRIPT(targets, INIT_REPLY DND_REPLY DROP(77, "bin", "a", MOVED) DROP(77, "inner", "a", MOVED)
                                 DROP(77, "deep", "a", MOVED)) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->cursor == HAL_CURSOR_ARROW);

    /* Between rows: before the first whose middle the pointer has not
       passed, a row without an ID named by the next, at the end, and
       nothing at the source's own places. Held copy key at the release
       copies. */
    static const step between[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        DRAG(100, 20, 100, 150),
        DRAG(100, 20, 100, 90),
        DRAG(100, 20, 100, 5),
        DRAG(100, 20, 100, 50),
        DRAG(100, 60, 100, 5),
        DRAG(100, 20, 100, 195),
        DRAG(100, 180, 100, 195),
        DRAG(100, 180, 100, 150),
        /* Along a row. */
        DRAG(60, 260, 10, 260),
        DRAG(10, 260, 90, 260),
        DRAG(10, 260, 150, 260),
        DRAG(60, 260, 40, 260),
        DRAG(100, 20, 60, 260),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 100, 150),
        {.type = HAL_POINTER_UP, .window = 0, .x = 100, .y = 150, .copy = true},
        ENDED,
    };
    CHECK(RUN_SCRIPT(between, INIT_REPLY DND_REPLY DROP(77, "list", "a", BEFORE("e")) DROP(77, "list", "a", BEFORE("d"))
                                  DROP(77, "list", "b", BEFORE("a")) DROP(77, "list", "a", ",'before':null,'action':'move'")
                                  DROP(77, "strip", "g", BEFORE("f")) DROP(77, "strip", "f", ",'before':null,'action':'move'")
                                  DROP(77, "strip", "f", ",'before':null,'action':'move'") DROP(77, "strip", "a", BEFORE("g"))
                                  DROP(77, "list", "a", ",'before':'e','action':'copy'")) == 0);

    /* A button that can be dragged still clicks, also moved a little, but
       not once a drag begins. Escape, losing the capture, and the source or
       target going away cancel a drag, and the release does nothing. */
    static const step cancels[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        CLICK(400, 20),
        DRAG(400, 20, 402, 23),
        DRAG(400, 20, 230, 80),
        CLICK(400, 20), /* not left pressed */
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        ON(HAL_ESCAPE, 0),
        AT(HAL_POINTER_MOVE, 0, 231, 80),
        AT(HAL_POINTER_UP, 0, 231, 80),
        ON(HAL_ESCAPE, 0), /* with no drag */
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        ON(HAL_CAPTURE_LOST, 0),
        AT(HAL_POINTER_UP, 0, 230, 80),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'remove','node':'a'}]}}\n"),
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_UP, 0, 230, 80),
        AT(HAL_POINTER_DOWN, 0, 100, 60),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        INPUT("{'jsonrpc':'2.0','id':5,'method':'view.patch','params':{'window':'main','ops':[{'op':'remove','node':'bin'}]}}\n"),
        AT(HAL_POINTER_MOVE, 0, 230, 81),
        AT(HAL_POINTER_UP, 0, 230, 81),
        /* The view replaced, and the source gone before any paint. */
        AT(HAL_POINTER_DOWN, 0, 100, 60),
        AT(HAL_POINTER_MOVE, 0, 100, 150),
        INPUT(DND_VIEW),
        AT(HAL_POINTER_UP, 0, 100, 150),
        DRAG(100, 20, 230, 80), /* a new drag still works */
        /* The window closed during a drag. */
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        INPUT("{'jsonrpc':'2.0','id':6,'method':'window.close','params':{'window':'main'}}\n"),
        AT(HAL_POINTER_UP, 0, 230, 80),
        ENDED,
    };
    CHECK(RUN_SCRIPT(cancels, INIT_REPLY DND_REPLY
                     "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':81,'node':'btn','type':'click'}}\n"
                     "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':83,'node':'btn','type':'click'}}\n"
                     DROP(85, "bin", "btn", MOVED)
                     "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':88,'node':'btn','type':'click'}}\n"
                     "{'jsonrpc':'2.0','id':4,'result':{'revision':90}}\n{'jsonrpc':'2.0','id':5,'result':{'revision':91}}\n"
                     "{'jsonrpc':'2.0','id':3,'result':{'revision':164}}\n" DROP(165, "bin", "a", MOVED)
                     "{'jsonrpc':'2.0','id':6,'result':{}}\n") == 0);
}

/* Runs the drop view, presses a at 100, 20 and drags it to x, y, with the
   copy key held or not, painting there, and ends with the drag under way.
   A drag label is given first if label is not NULL. */
static hal_window *drag_to(float x, float y, bool copy, const char *label)
{
    static char patch[256];
    snprintf(patch, sizeof patch,
             "{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'set','node':'a',"
             "'props':{'drag_label':%s%s%s}}]}}\n", label ? "'" : "", label ? label : "null", label ? "'" : "");
    const step steps[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        INPUT(patch),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        {.type = HAL_POINTER_MOVE, .window = 0, .x = x, .y = y, .copy = copy},
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(run_fake(steps, sizeof steps / sizeof *steps) == 0);
    return &fake_windows[0];
}

static bool pixel_near(const hal_window *w, int x, int y, int r, int g, int b)
{
    uint32_t p = w->image[y * w->image_width + x];
    int pr = (int)(p >> 16 & 0xFF), pg = (int)(p >> 8 & 0xFF), pb = (int)(p & 0xFF);
    return abs(pr - r) <= 2 && abs(pg - g) <= 2 && abs(pb - b) <= 2;
}

/* The cursor while dragging, and the picture: the source faded in its
   place, the target outlined above the raised box over it, and the copy
   of the source at the pointer, or the label below and right of it. */
static void test_platform_drag_picture(void)
{
    hal_window *w = drag_to(400, 300, false, NULL);
    CHECK(w->cursor == HAL_CURSOR_NOT_ALLOWED);
    w = drag_to(280, 80, true, NULL);
    CHECK(w->cursor == HAL_CURSOR_COPY);
    w = drag_to(280, 80, false, NULL);
    CHECK(w->cursor == HAL_CURSOR_MOVE);
    CHECK(pixel_near(w, 100, 20, 255, 153, 153));  /* red at 0.4 over white */
    CHECK(pixel_near(w, 280, 80, 179, 0, 77));     /* red at 0.7 over the blue bin */
    CHECK(pixel_near(w, 221, 120, 30, 130, 188));   /* the accent at 0.8 over the green box */
    CHECK(pixel_near(w, 223, 120, 0, 255, 0));
    CHECK(pixel_near(w, 100, 160, 255, 255, 255)); /* no line: the bin is the target */

    w = drag_to(280, 80, false, "Moving");
    CHECK(pixel_near(w, 280, 80, 0, 0, 255) && pixel_near(w, 296, 104, 255, 255, 255));
    CHECK(pixel_near(w, 100, 20, 255, 153, 153));

    /* Between rows: a line 2 thick across the list where it would land. */
    w = drag_to(100, 150, false, "Moving");
    CHECK(pixel_near(w, 100, 158, 255, 255, 255) && pixel_near(w, 100, 159, 81, 130, 239));
    CHECK(pixel_near(w, 100, 160, 81, 130, 239) && pixel_near(w, 100, 161, 255, 255, 255));
    CHECK(pixel_near(w, 300, 120, 0, 255, 0)); /* no outline */
}

/* Files from another program, over the drop view where the list and the
   bin take them as well, but not the inner panel. */
#define FILES_PATCH "{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[" \
    "{'op':'set','node':'list','props':{'drop':['item','hud.files']}},{'op':'set','node':'bin','props':{'drop':['hud.files']}}]}}\n"
#define FILES_START INPUT(INIT DND_OPEN DND_VIEW FILES_PATCH), \
    {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}
#define FILES_DROP(px, py, ...) {.type = HAL_DRAG_DROP, .window = 0, .x = px, .y = py, .paths = {__VA_ARGS__}}
#define FILES(rev, target, paths, rest) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
    ",'node':'" target "','type':'drop','kind':'hud.files','paths':[" paths "]" rest ",'action':'copy'}}\n"
#define FILES_REPLY INIT_REPLY DND_REPLY "{'jsonrpc':'2.0','id':4,'result':{'revision':79}}\n"

/* Each run ends with files over x, y after a paint, and returns the window. */
static hal_window *files_at(float x, float y)
{
    const step steps[] = {
        FILES_START,
        AT(HAL_DRAG_MOVE, 0, x, y),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(run_fake(steps, sizeof steps / sizeof *steps) == 0);
    return &fake_windows[0];
}

/* The platform is told by the cursor whether files can be dropped, and the
   target is marked as for a drag, without a picture of what is dragged. */
static void test_platform_files_over(void)
{
    hal_window *w = files_at(400, 300);
    CHECK(w->cursor == HAL_CURSOR_NOT_ALLOWED);
    CHECK(pixel_near(w, 100, 20, 255, 0, 0)); /* nothing faded */
    w = files_at(230, 20);
    CHECK(w->cursor == HAL_CURSOR_COPY); /* the bin, through the inner panel */
    CHECK(pixel_near(w, 221, 120, 30, 130, 188) && pixel_near(w, 223, 120, 0, 255, 0));
    CHECK(pixel_near(w, 100, 20, 255, 0, 0) && pixel_near(w, 400, 300, 255, 255, 255));
    w = files_at(100, 150);
    CHECK(w->cursor == HAL_CURSOR_COPY);
    CHECK(pixel_near(w, 100, 159, 81, 130, 239) && pixel_near(w, 100, 161, 255, 255, 255));
    w = files_at(300, 250); /* deep takes items only */
    CHECK(w->cursor == HAL_CURSOR_NOT_ALLOWED);

    /* Leaving removes the mark, and the cursor is the content's again. */
    static const step leave[] = {
        FILES_START,
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        ON(HAL_PAINT, 0),
        ON(HAL_DRAG_LEAVE, 0),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(leave, FILES_REPLY) == 0);
    w = &fake_windows[0];
    CHECK(w->cursor == HAL_CURSOR_ARROW && w->presents == 2);
    CHECK(pixel_near(w, 221, 120, 0, 255, 0));
}

/* A drop on a target sends the paths, always as a copy, also where a drag
   of the window's own would change nothing. Elsewhere, or without paths,
   nothing is sent. */
static void test_platform_files_drop(void)
{
    static const step steps[] = {
        FILES_START,
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        FILES_DROP(230, 20, "/tmp/a b", "C:\\caf\xC3\xA9 100%"),
        AT(HAL_DRAG_MOVE, 0, 100, 150),
        FILES_DROP(100, 195, "/x/"),
        FILES_DROP(400, 300, "/y"),
        FILES_DROP(100, 150),
        FILES_DROP(300, 250, "/z"),
        /* After a drag of a, before b lands where a was. */
        DRAG(100, 20, 100, 150),
        FILES_DROP(100, 30, "/w"),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, FILES_REPLY FILES(79, "bin", "'/tmp/a b','C:\\\\caf\xC3\xA9 100%'", "")
                                FILES(79, "list", "'/x/'", ",'before':null")
                                DROP(79, "list", "a", BEFORE("e")) FILES(79, "list", "'/w'", ",'before':'b'")) == 0);
    CHECK(fake_windows[0].cursor == HAL_CURSOR_ARROW);

    /* The view changing under them, and the window closing, with a second
       window that sees none of it. */
    static const step changes[] = {
        FILES_START,
        INPUT("{'jsonrpc':'2.0','id':5,'method':'window.open','params':{'window':'other','title':'O','width':100,'height':100}}\n"),
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        INPUT("{'jsonrpc':'2.0','id':6,'method':'view.patch','params':{'window':'main','ops':[{'op':'remove','node':'bin'}]}}\n"),
        ON(HAL_PAINT, 0),
        FILES_DROP(230, 20, "/a"),
        AT(HAL_DRAG_MOVE, 0, 100, 150),
        INPUT(DND_VIEW),
        FILES_DROP(100, 150, "/b"),
        AT(HAL_DRAG_MOVE, 0, 100, 150),
        INPUT("{'jsonrpc':'2.0','id':7,'method':'window.close','params':{'window':'main'}}\n"),
        FILES_DROP(100, 150, "/c"),
        ENDED,
    };
    CHECK(RUN_SCRIPT(changes, FILES_REPLY "{'jsonrpc':'2.0','id':5,'result':{'revision':4}}\n"
                                  "{'jsonrpc':'2.0','id':6,'result':{'revision':80}}\n"
                                  "{'jsonrpc':'2.0','id':3,'result':{'revision':153}}\n"
                                  "{'jsonrpc':'2.0','id':7,'result':{}}\n") == 0);
    CHECK(fake_windows[1].cursors == 0 && fake_windows[1].repaints == 0);
}

/* Files coming in end the window's own press and drag, so the release
   after them clicks nothing and drops nothing, and leave nothing hovered.
   The pointer coming back ends files whose end was missed. */
static void test_platform_files_press(void)
{
    static const step pressed[] = {
        FILES_START,
        AT(HAL_POINTER_MOVE, 0, 400, 20),
        AT(HAL_POINTER_DOWN, 0, 400, 20),
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        ON(HAL_DRAG_LEAVE, 0),
        AT(HAL_POINTER_UP, 0, 230, 20),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        AT(HAL_POINTER_UP, 0, 230, 80),
        ENDED,
    };
    CHECK(RUN_SCRIPT(pressed, FILES_REPLY) == 0);

    /* Hover shows on window_buttons. */
#define BUTTONS_START INPUT(INIT OPEN BAR_VIEW), {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}
    static const step plain[] = {BUTTONS_START, ON(HAL_PAINT, 0), ENDED};
    run_fake(plain, sizeof plain / sizeof *plain);
    size_t size = 480 * 320 * sizeof(uint32_t);
    uint32_t *normal = malloc(size);
    CHECK(normal);
    memcpy(normal, fake_windows[0].image, size);
    static const step hovered[] = {BUTTONS_START, AT(HAL_POINTER_MOVE, 0, 360, 16), ON(HAL_PAINT, 0), ENDED};
    run_fake(hovered, sizeof hovered / sizeof *hovered);
    CHECK(memcmp(fake_windows[0].image, normal, size) != 0);
    static const step left[] = {
        BUTTONS_START,
        AT(HAL_POINTER_MOVE, 0, 360, 16),
        AT(HAL_DRAG_MOVE, 0, 360, 16),
        ON(HAL_DRAG_LEAVE, 0),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    run_fake(left, sizeof left / sizeof *left);
    CHECK(memcmp(fake_windows[0].image, normal, size) == 0);
    free(normal);

    static const step missed[] = {
        FILES_START,
        AT(HAL_DRAG_MOVE, 0, 230, 20),
        AT(HAL_POINTER_MOVE, 0, 10, 300),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    run_fake(missed, sizeof missed / sizeof *missed);
    CHECK(pixel_near(&fake_windows[0], 221, 120, 0, 255, 0) && fake_windows[0].cursor == HAL_CURSOR_ARROW);
}

/* Drags handed to the system. A second window "other" of 200 x 200 holds
   a column of rows x and y, at 0 to 80, that takes items between them, a
   panel at 100 to 150 that takes only files, and one at 150 to 200 that
   takes only notes. */
#define OTHER_OPEN "{'jsonrpc':'2.0','id':5,'method':'window.open','params':{'window':'other','title':'O','width':200,'height':200,'padding':0}}\n"
#define OTHER_VIEW "{'jsonrpc':'2.0','id':6,'method':'view.set','params':{'window':'other','root':{'type':'canvas','padding':0,'children':[" \
    "{'type':'column','id':'col','width':200,'height':80,'padding':0,'gap':0,'drop':['item'],'drop_between':true," \
    "'children':[{'type':'panel','id':'x','height':40},{'type':'panel','id':'y','height':40}]}," \
    "{'type':'panel','id':'files','y':100,'width':200,'height':50,'drop':['hud.files']}," \
    "{'type':'panel','id':'notes','y':150,'width':200,'height':50,'drop':['note']}]}}}\n"
#define TWO_START INPUT(INIT DND_OPEN DND_VIEW), INPUT(OTHER_OPEN OTHER_VIEW), \
    {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}, \
    {.type = HAL_RESIZED, .window = 1, .width = 200, .height = 200, .scale = 1}
#define TWO_REPLY INIT_REPLY DND_REPLY "{'jsonrpc':'2.0','id':5,'result':{'revision':5}}\n{'jsonrpc':'2.0','id':6,'result':{'revision':28}}\n"
/* Presses a in main and drags it out at the right. */
#define HAND_OVER AT(HAL_POINTER_DOWN, 0, 100, 20), AT(HAL_POINTER_MOVE, 0, 230, 80), AT(HAL_POINTER_MOVE, 0, 480, 80)
#define OWN(kind, w, px, py) {.type = kind, .window = w, .x = px, .y = py, .own = true}
#ifdef _WIN32
#define SOME_PATH "C:\\\\a b\\\\caf\xC3\xA9 100%"
#define SOME_PATH_VALUE "C:\\a b\\caf\xC3\xA9 100%"
#define OTHER_PATH "\\\\\\\\server\\\\x"
#define OTHER_PATH_VALUE "\\\\server\\x"
#else
#define SOME_PATH "/a b/caf\xC3\xA9 100%"
#define SOME_PATH_VALUE SOME_PATH
#define OTHER_PATH "/x"
#define OTHER_PATH_VALUE OTHER_PATH
#endif
#define FROM_MAIN(rev, target, rest) "{'jsonrpc':'2.0','method':'event','params':{'window':'other','revision':" #rev \
    ",'node':'" target "','type':'drop','kind':'item','source':'a','source_window':'main'" rest "}}\n"

/* Leaving the window's content hands the drag to the system, once, with
   its picture and files, and the window's own drag ends there. */
static void test_platform_hand_over(void)
{
    static const step steps[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        AT(HAL_POINTER_MOVE, 0, 479.5f, 319.5f), /* still in */
        AT(HAL_POINTER_MOVE, 0, 100, 320),
        AT(HAL_POINTER_MOVE, 0, 101, 330), /* what a late event would do */
        AT(HAL_POINTER_UP, 0, 101, 330),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY DND_REPLY) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(handed.count == 1 && handed.window == w && handed.paths[0] == 0);
    /* The copy of a, red at 0.7, with the pointer where it was pressed. */
    CHECK(handed.width == 200 && handed.height == 40 && handed.x == 100 && handed.y == 20);
    CHECK(handed.pixels[0] == 0xB3B30000 && handed.pixels[200 * 40 - 1] == 0xB3B30000);
    /* The source faded in its place, no copy at the pointer, and the arrow. */
    CHECK(pixel_near(w, 100, 20, 255, 153, 153) && pixel_near(w, 100, 315, 255, 255, 255));
    CHECK(w->cursor == HAL_CURSOR_ARROW);

    /* At 2, from leaving, with files and a label. While handed over, a drag
       in the window that leaves stays the window's. */
    static const step label[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'set','node':'a',"
              "'props':{'drag_label':'Moving','drag_files':['" SOME_PATH "','" OTHER_PATH "']}}]}}\n"),
        {.type = HAL_RESIZED, .window = 0, .width = 960, .height = 640, .scale = 2},
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        ON(HAL_POINTER_LEAVE, 0),
        DRAG(100, 60, 100, 400),
        AT(HAL_POINTER_DOWN, 0, 100, 60),
        AT(HAL_POINTER_MOVE, 0, 100, 150),
        AT(HAL_POINTER_MOVE, 0, 100, 400),
        AT(HAL_POINTER_UP, 0, 100, 400),
        ENDED,
    };
    CHECK(RUN_SCRIPT(label, INIT_REPLY DND_REPLY "{'jsonrpc':'2.0','id':4,'result':{'revision':79}}\n") == 0);
    CHECK(handed.count == 1 && strcmp(handed.paths, SOME_PATH_VALUE "|" OTHER_PATH_VALUE "|") == 0);
    /* The label is below and right of the pointer, 12 and 20 away, with its
       shadow, and the pointer outside it. */
    CHECK(handed.width > 120 && handed.height > 60 && handed.x < 0 && handed.x > -24 && handed.y < 0 && handed.y > -40);
    CHECK(handed.pixels[(handed.y + 40 + 10) * handed.width + handed.x + 24 + 20] == 0xFFFFFFFF);
}

/* A drag with files is handed over as it starts, still in the window, with
   the pointer where it was pressed, and not before. */
static void test_platform_hand_over_files(void)
{
    static const step steps[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'set','node':'a',"
              "'props':{'drag_files':['" SOME_PATH "']}}]}}\n"),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 103, 20), /* still a click */
        AT(HAL_POINTER_UP, 0, 103, 20),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 110, 20),
        OWN(HAL_DRAG_MOVE, 0, 100, 150),
        OWN(HAL_DRAG_DROP, 0, 100, 150),
        ON(HAL_DRAG_ENDED, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY DND_REPLY "{'jsonrpc':'2.0','id':4,'result':{'revision':78}}\n"
                                DROP(78, "list", "a", BEFORE("e"))) == 0);
    CHECK(handed.count == 1 && strcmp(handed.paths, SOME_PATH_VALUE "|") == 0);
    CHECK(handed.width == 200 && handed.height == 40 && handed.x == 100 && handed.y == 20);
}

/* The drag handed over, over the other window and back over its own: the
   targets are marked as for a drag in the window, it counts only by its
   own kind, and the event names the source's window when it is another. */
static void test_platform_own_drag(void)
{
    static const step steps[] = {
        TWO_START,
        INPUT("{'jsonrpc':'2.0','id':7,'method':'view.patch','params':{'window':'main','ops':[{'op':'set','node':'a',"
              "'props':{'drag_files':['" SOME_PATH "']}}]}}\n"),
        HAND_OVER,
        OWN(HAL_DRAG_MOVE, 1, 50, 50),
        ON(HAL_PAINT, 1),
        OWN(HAL_DRAG_DROP, 1, 50, 50),
        OWN(HAL_DRAG_MOVE, 1, 50, 120), /* files only */
        OWN(HAL_DRAG_DROP, 1, 50, 120),
        OWN(HAL_DRAG_MOVE, 1, 50, 160), /* notes only */
        OWN(HAL_DRAG_LEAVE, 1, 0, 0),
        {.type = HAL_DRAG_DROP, .window = 1, .x = 50, .y = 10, .own = true, .copy = true},
        /* Back over its own window: between rows, and at its own place. */
        OWN(HAL_DRAG_MOVE, 0, 100, 150),
        OWN(HAL_DRAG_DROP, 0, 100, 150),
        OWN(HAL_DRAG_MOVE, 0, 100, 30),
        OWN(HAL_DRAG_DROP, 0, 100, 30),
        ON(HAL_DRAG_ENDED, 0),
        ON(HAL_PAINT, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, TWO_REPLY "{'jsonrpc':'2.0','id':7,'result':{'revision':78}}\n"
                                      FROM_MAIN(28, "col", ",'before':'y','action':'move'")
                                      FROM_MAIN(28, "col", ",'before':'x','action':'copy'")
                                      DROP(78, "list", "a", BEFORE("e"))) == 0);
    hal_window *main = &fake_windows[0], *other = &fake_windows[1];
    CHECK(handed.count == 1 && strcmp(handed.paths, SOME_PATH_VALUE "|") == 0);
    /* The line in the other window where it would land, and back at rest. */
    CHECK(other->presents == 1 && pixel_near(other, 100, 39, 81, 130, 239));
    CHECK(other->cursor == HAL_CURSOR_ARROW && main->cursor == HAL_CURSOR_ARROW);
    CHECK(pixel_near(main, 100, 20, 255, 0, 0));
}

/* The cursor tells the system whether it can be dropped, moved or copied. */
static hal_cursor own_cursor_at(float x, float y, bool copy)
{
    const step steps[] = {
        TWO_START,
        HAND_OVER,
        {.type = HAL_DRAG_MOVE, .window = 1, .x = x, .y = y, .own = true, .copy = copy},
        ENDED,
    };
    CHECK(run_fake(steps, sizeof steps / sizeof *steps) == 0);
    return fake_windows[1].cursor;
}

/* Refusal, the end of the drag without a drop, and the source, its window
   or the target's window going away in the middle. */
static void test_platform_own_drag_ends(void)
{
    CHECK(own_cursor_at(50, 50, false) == HAL_CURSOR_MOVE);
    CHECK(own_cursor_at(50, 50, true) == HAL_CURSOR_COPY);
    CHECK(own_cursor_at(50, 120, false) == HAL_CURSOR_NOT_ALLOWED);
    CHECK(own_cursor_at(50, 190, false) == HAL_CURSOR_NOT_ALLOWED);

    /* Ended while over the other window, as by Escape: its mark goes, and
       a new drag is handed over again. */
    static const step ended[] = {
        TWO_START,
        HAND_OVER,
        OWN(HAL_DRAG_MOVE, 1, 50, 50),
        ON(HAL_DRAG_ENDED, 0),
        ON(HAL_PAINT, 1),
        OWN(HAL_DRAG_DROP, 1, 50, 50), /* too late */
        HAND_OVER,
        ENDED,
    };
    CHECK(RUN_SCRIPT(ended, TWO_REPLY) == 0);
    CHECK(handed.count == 2 && fake_windows[1].cursor == HAL_CURSOR_ARROW);
    CHECK(pixel_near(&fake_windows[1], 100, 39, 255, 255, 255));

    /* The source removed, then its window closed, and the target window
       closed, all in the middle. */
    static const step gone[] = {
        TWO_START,
        HAND_OVER,
        INPUT("{'jsonrpc':'2.0','id':7,'method':'view.patch','params':{'window':'main','ops':[{'op':'remove','node':'a'}]}}\n"),
        ON(HAL_PAINT, 0),
        OWN(HAL_DRAG_MOVE, 1, 50, 50),
        OWN(HAL_DRAG_DROP, 1, 50, 50),
        ON(HAL_DRAG_ENDED, 0),
        HAND_OVER, /* b, which is first now */
        DRAG(100, 60, 100, 400),
        OWN(HAL_DRAG_MOVE, 1, 50, 50),
        INPUT("{'jsonrpc':'2.0','id':8,'method':'window.close','params':{'window':'main'}}\n"),
        OWN(HAL_DRAG_MOVE, 1, 50, 50),
        INPUT("{'jsonrpc':'2.0','id':9,'method':'window.close','params':{'window':'other'}}\n"),
        OWN(HAL_DRAG_DROP, 1, 50, 50),
        ON(HAL_DRAG_ENDED, 0),
        ENDED,
    };
    CHECK(RUN_SCRIPT(gone, TWO_REPLY "{'jsonrpc':'2.0','id':7,'result':{'revision':78}}\n"
                                     "{'jsonrpc':'2.0','id':8,'result':{}}\n{'jsonrpc':'2.0','id':9,'result':{}}\n") == 0);
    /* b draws nothing, so its picture is empty. */
    CHECK(handed.count == 2 && handed.width == 0 && handed.height == 0 && fake_windows[1].cursor == HAL_CURSOR_NOT_ALLOWED);
    CHECK(!fake_windows[0].open && !fake_windows[1].open);
}

/* Escape during a handle's drag puts back the size from before it. The
   handle wins over the section it is on, which can be dragged and dropped
   on the body. */
static void test_platform_handle_escape(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN SIDE_VIEW),
        INPUT("{'jsonrpc':'2.0','id':9,'method':'view.patch','params':{'window':'main','ops':["
              "{'op':'set','node':'side','props':{'drag':'item'}},{'op':'set','node':'body','props':{'drop':['item']}}]}}\n"),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_MOVE, 0, 101.5f, 100),
        AT(HAL_POINTER_DOWN, 0, 101.5f, 100),
        AT(HAL_POINTER_MOVE, 0, 151.5f, 100),
        ON(HAL_PAINT, 0),
        ON(HAL_ESCAPE, 0),
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_MOVE, 0, 171.5f, 100),
        AT(HAL_POINTER_UP, 0, 171.5f, 100),
        ON(HAL_PAINT, 0),
        INPUT(STATE(4)),
        /* With a size already, that size. */
        AT(HAL_POINTER_MOVE, 0, 101.5f, 100),
        TIMED(HAL_POINTER_DOWN, 101.5f, 100, 1),
        AT(HAL_POINTER_MOVE, 0, 121.5f, 100),
        TIMED(HAL_POINTER_UP, 121.5f, 100, 1.1),
        TIMED(HAL_POINTER_DOWN, 121.5f, 100, 3),
        AT(HAL_POINTER_MOVE, 0, 171.5f, 100),
        ON(HAL_ESCAPE, 0),
        AT(HAL_POINTER_UP, 0, 171.5f, 100),
        ON(HAL_PAINT, 0),
        INPUT(STATE(5)),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':18}}\n"
                            "{'jsonrpc':'2.0','id':9,'result':{'revision':20}}\n"
                            RESIZED(23, "side", 150, 320, true) RESIZED(23, "body", 329, 320, true)
                            RESIZED(25, "side", 100, 320, false) RESIZED(25, "body", 379, 320, false)
                            "{'jsonrpc':'2.0','id':4,'result':{'revision':25,'window':{'width':480,'height':320},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':171.5,'y':100}}}}\n"
                            RESIZED(33, "side", 120, 320, false) RESIZED(33, "body", 359, 320, false)
                            "{'jsonrpc':'2.0','id':5,'result':{'revision':33,'window':{'width':480,'height':320},"
                            "'nodes':{'side':{'size':120}},"
                            "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':171.5,'y':100}}}}\n") == 0);
    CHECK(fake_windows[0].cursor == HAL_CURSOR_ARROW);
}

/* Sections that open (architecture 7.8). Revisions are left out of what
   these compare, as other tests check them. */

/* Replaces the number of each revision in the text with X. */
static void hide_revisions(char *text)
{
    for (char *at = strstr(text, "\"revision\":"); at; at = strstr(at + 1, "\"revision\":")) {
        char *digits = at + strlen("\"revision\":"), *end = digits;
        while (*end >= '0' && *end <= '9')
            end++;
        if (end > digits) {
            *digits = 'X';
            memmove(digits + 1, end, strlen(end) + 1);
        }
    }
}

/* As run_script, without revisions. */
static int run_open_script(int at, const step *steps, size_t count, const char *want)
{
    int code = run_fake(steps, count);
    char expected[MAX_TEXT];
    snprintf(expected, sizeof expected, "%s", want);
    unquote(expected);
    hide_revisions(output);
    if (strcmp(output, expected) != 0) {
        fprintf(stderr, "test_app.c:%d:\n  want: %s\n  got:  %s\n", at, expected, output);
        exit(1);
    }
    return code;
}

#define RUN_OPEN(steps, want) run_open_script(__LINE__, steps, sizeof steps / sizeof *steps, want)

/* A rail at the left, 40 wide and 160 open, that opens on hover and
   displaces the body, and an overlay at the right, 40 wide and 200 open,
   from 440, or 280 when open, with its handle then at 279.5. The body has
   a button "ok" 50 by 20 at its top left, at 41 or 161 with the rail open,
   and below it a box "src" 30 by 30 that can be dragged. */
#define OPEN_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'dock','children':[" \
    "{'type':'panel','id':'rail','area':'left','width':40,'open_size':160,'open_on':'hover','padding':0," \
    "'resizable':true,'on':['open_changed','resized']}," \
    "{'type':'panel','id':'over','area':'right','width':40,'open_size':200,'open_as':'overlay','resizable':true," \
    "'on':['open_changed','resized']}," \
    "{'type':'column','id':'body','gap':0,'padding':0,'children':[" \
    "{'type':'button','id':'ok','on':['click'],'width':50,'height':20}," \
    "{'type':'box','id':'src','drag':'item','width':30,'height':30}]}]}}}\n"
#define SET_OPEN(id, node, value) "{'jsonrpc':'2.0','id':" #id ",'method':'view.patch','params':{'window':'main','ops':[" \
    "{'op':'set','node':'" node "','props':{'open':" value "}}]}}\n"
#define OPEN_START INPUT(INIT OPEN OPEN_VIEW), {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}, \
    TIMED(HAL_PAINT, 0, 0, 0.5)
#define OPEN_REPLIES INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':X}}\n" \
    "{'jsonrpc':'2.0','id':3,'result':{'revision':X}}\n"
#define PATCHED(id) "{'jsonrpc':'2.0','id':" #id ",'result':{'revision':X}}\n"
#define OPENED(id, value) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':X,'node':'" id \
    "','type':'open_changed','open':" value "}}\n"
#define SIZED(id, w, dragging) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':X,'node':'" id \
    "','type':'resized','width':" #w ",'height':320,'dragging':" dragging "}}\n"
#define MOVING "false"
#define HELD "true"

/* The host opens and closes a section: it moves there over 0.16 seconds,
   eased out, waking each frame until it arrives, from where it is if
   reversed, and at once if the user asked for less animation. No event
   says it opened. */
static void test_platform_open_host(void)
{
    static const step opening[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.08),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        TIMED(HAL_PAINT, 0, 0, 1.3),
        ENDED,
    };
    CHECK(RUN_OPEN(opening, OPEN_REPLIES PATCHED(4) SIZED("over", 180, MOVING) SIZED("over", 200, MOVING)) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->wakes == 2 && w->wake == 0);

    static const step reversed[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.08),
        INPUT(SET_OPEN(5, "over", "false")),
        TIMED(HAL_PAINT, 0, 0, 1.12),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        TIMED(HAL_PAINT, 0, 0, 1.3),
        ENDED,
    };
    CHECK(RUN_OPEN(reversed, OPEN_REPLIES PATCHED(4) SIZED("over", 180, MOVING) PATCHED(5) SIZED("over", 57.5, MOVING)
                                 SIZED("over", 40, MOVING)) == 0);
    CHECK(w->wakes == 4);

    reduce = true;
    static const step reduced[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.01),
        /* Opened by the user, too. */
        TIMED(HAL_POINTER_MOVE, 20, 100, 2),
        TIMED(HAL_PAINT, 0, 0, 2.3),
        ENDED,
    };
    CHECK(RUN_OPEN(reduced, OPEN_REPLIES PATCHED(4) SIZED("over", 200, MOVING) OPENED("rail", "true")
                                SIZED("rail", 160, MOVING)) == 0);
    CHECK(w->wakes == 1 && w->wake == 0.25 && w->repaints == 3);
    reduce = false;
}

/* Changed or removed by the host while it moves, nothing is left behind. */
static void test_platform_open_changes(void)
{
    static const step steps[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true") SET_OPEN(5, "rail", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.08),
        INPUT("{'jsonrpc':'2.0','id':6,'method':'view.patch','params':{'window':'main','ops':["
              "{'op':'remove','node':'over'},{'op':'set','node':'rail','props':{'open_size':null}}]}}\n"),
        TIMED(HAL_PAINT, 0, 0, 1.1),
        TIMED(HAL_PAINT, 0, 0, 1.3),
        INPUT("{'jsonrpc':'2.0','id':7,'method':'view.patch','params':{'window':'main','ops':["
              "{'op':'set','node':'rail','props':{'open_size':100}}]}}\n"),
        TIMED(HAL_PAINT, 0, 0, 1.4),
        TIMED(HAL_PAINT, 0, 0, 1.5),
        /* A new view while one moves and the pointer is on another. The
           pointer is in the new one once it moves. */
        INPUT(SET_OPEN(8, "rail", "false")),
        TIMED(HAL_PAINT, 0, 0, 2),
        TIMED(HAL_POINTER_MOVE, 20, 100, 2),
        INPUT(OPEN_VIEW),
        TIMED(HAL_PAINT, 0, 0, 2.5),
        TIMED(HAL_POINTER_MOVE, 21, 100, 2.6),
        TIMED(HAL_PAINT, 0, 0, 3),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES PATCHED(4) PATCHED(5) SIZED("rail", 145, MOVING) SIZED("over", 180, MOVING)
                              PATCHED(6) SIZED("rail", 40, MOVING) PATCHED(7) SIZED("rail", 100, MOVING) PATCHED(8)
                              "{'jsonrpc':'2.0','id':3,'result':{'revision':X}}\n" OPENED("rail", "true")) == 0);
    /* After the last wake for the new view's rail, nothing more. */
    hal_window *w = &fake_windows[0];
    CHECK(w->wake == 0);
}

/* On hover: open after 0.25 seconds in it, closed 0.35 seconds after the
   pointer left, unless it comes back in time, and not at all if it leaves
   in time. The user's changes are events. */
static void test_platform_open_hover(void)
{
    static const step steps[] = {
        OPEN_START,
        TIMED(HAL_POINTER_MOVE, 20, 100, 1),
        TIMED(HAL_PAINT, 0, 0, 1.1),
        TIMED(HAL_PAINT, 0, 0, 1.25),
        TIMED(HAL_PAINT, 0, 0, 1.33),
        TIMED(HAL_PAINT, 0, 0, 1.5),
        TIMED(HAL_POINTER_MOVE, 300, 100, 2),
        TIMED(HAL_POINTER_MOVE, 100, 100, 2.2),
        TIMED(HAL_PAINT, 0, 0, 2.6),
        TIMED(HAL_POINTER_MOVE, 300, 100, 3),
        TIMED(HAL_PAINT, 0, 0, 3.3),
        TIMED(HAL_PAINT, 0, 0, 3.36),
        TIMED(HAL_PAINT, 0, 0, 3.44),
        TIMED(HAL_PAINT, 0, 0, 3.6),
        TIMED(HAL_POINTER_MOVE, 20, 100, 4),
        TIMED(HAL_POINTER_MOVE, 300, 100, 4.2),
        TIMED(HAL_PAINT, 0, 0, 4.5),
        INPUT(STATE(4)),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("rail", "true") SIZED("rail", 145, MOVING) SIZED("rail", 160, MOVING)
                              OPENED("rail", "false") SIZED("rail", 55, MOVING) SIZED("rail", 40, MOVING)
                              "{'jsonrpc':'2.0','id':4,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'rail':{'open':false}},"
                              "'context':{'active':false,'focus':null,'pointer':{'node':'body','path':['body'],'x':300,'y':100}}}}\n") == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->wakes == 10 && w->wake == 0.25);

    /* Leaving the window counts as leaving it. A press in it, and a drag
       of its handle, hold it open until released, and then 0.35 seconds
       more. The host closing it while the pointer is in it keeps it closed
       until the pointer comes back, and it turns back before it moved. */
    static const step held[] = {
        OPEN_START,
        TIMED(HAL_POINTER_MOVE, 20, 100, 1),
        TIMED(HAL_PAINT, 0, 0, 1.3),
        TIMED(HAL_PAINT, 0, 0, 1.5),
        TIMED(HAL_POINTER_DOWN, 100, 100, 2),
        TIMED(HAL_POINTER_MOVE, 300, 100, 2.1),
        TIMED(HAL_POINTER_LEAVE, 0, 0, 2.2),
        TIMED(HAL_PAINT, 0, 0, 3),
        TIMED(HAL_POINTER_UP, 300, 100, 3.1),
        TIMED(HAL_PAINT, 0, 0, 3.3),
        TIMED(HAL_PAINT, 0, 0, 3.5),
        TIMED(HAL_PAINT, 0, 0, 3.7),
        TIMED(HAL_POINTER_MOVE, 20, 100, 4),
        TIMED(HAL_PAINT, 0, 0, 4.3),
        TIMED(HAL_PAINT, 0, 0, 4.5),
        TIMED(HAL_POINTER_MOVE, 160.5f, 100, 4.6),
        TIMED(HAL_POINTER_DOWN, 160.5f, 100, 4.7),
        TIMED(HAL_POINTER_MOVE, 300.5f, 100, 4.8),
        TIMED(HAL_PAINT, 0, 0, 6),
        TIMED(HAL_POINTER_UP, 300.5f, 100, 6.1),
        TIMED(HAL_PAINT, 0, 0, 6.2),
        INPUT(SET_OPEN(5, "rail", "false")),
        TIMED(HAL_POINTER_MOVE, 100, 100, 6.3),
        TIMED(HAL_PAINT, 0, 0, 7),
        TIMED(HAL_POINTER_LEAVE, 0, 0, 7.1),
        TIMED(HAL_POINTER_MOVE, 20, 100, 7.2),
        TIMED(HAL_PAINT, 0, 0, 7.5),
        ENDED,
    };
    CHECK(RUN_OPEN(held, OPEN_REPLIES OPENED("rail", "true") SIZED("rail", 160, MOVING) OPENED("rail", "false")
                             SIZED("rail", 40, MOVING) OPENED("rail", "true") SIZED("rail", 160, MOVING)
                             SIZED("rail", 300, HELD) SIZED("rail", 300, MOVING) PATCHED(5) OPENED("rail", "true")) == 0);
}

/* A drag that rests on a section that opens on hover opens it. */
static void test_platform_open_drag(void)
{
    static const step steps[] = {
        OPEN_START,
        TIMED(HAL_POINTER_DOWN, 50, 30, 1),
        TIMED(HAL_POINTER_MOVE, 200, 100, 1.05),
        TIMED(HAL_POINTER_MOVE, 20, 100, 1.1),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        TIMED(HAL_PAINT, 0, 0, 1.36),
        TIMED(HAL_POINTER_UP, 20, 100, 1.5),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("rail", "true")) == 0);
}

/* Files resting on a section that opens on hover open it, and it closes
   after they leave. */
static void test_platform_files_open(void)
{
    static const step steps[] = {
        OPEN_START,
        TIMED(HAL_DRAG_MOVE, 20, 100, 1.1),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        TIMED(HAL_PAINT, 0, 0, 1.36),
        TIMED(HAL_PAINT, 0, 0, 1.6),
        TIMED(HAL_DRAG_LEAVE, 0, 0, 2),
        TIMED(HAL_PAINT, 0, 0, 2.3),
        TIMED(HAL_PAINT, 0, 0, 2.4),
        TIMED(HAL_PAINT, 0, 0, 2.6),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("rail", "true") SIZED("rail", 160, MOVING) OPENED("rail", "false")
                              SIZED("rail", 40, MOVING)) == 0);
}

/* A press outside an open overlay closes it, and still does what it does.
   One inside it, or on its handle, does not, nor does one outside a
   displacing section. Escape closes it, after cancelling a drag of its
   handle first. The handle is at its open edge and changes its open size,
   and has none while closed. Opened again before it moved, it does not
   move. */
static void test_platform_open_overlay(void)
{
    static const step steps[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true") SET_OPEN(5, "rail", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        CLICK(400, 100),
        CLICK(170, 10),
        INPUT(SET_OPEN(6, "over", "true")),
        TIMED(HAL_PAINT, 0, 0, 2),
        TIMED(HAL_PAINT, 0, 0, 2.2),
        TIMED(HAL_POINTER_MOVE, 279.5f, 100, 2.3),
        TIMED(HAL_POINTER_DOWN, 279.5f, 100, 2.3),
        TIMED(HAL_POINTER_MOVE, 259.5f, 100, 2.4),
        TIMED(HAL_PAINT, 0, 0, 2.5),
        ON(HAL_ESCAPE, 0),
        TIMED(HAL_PAINT, 0, 0, 2.6),
        TIMED(HAL_POINTER_UP, 259.5f, 100, 2.7),
        INPUT(STATE(7)),
        TIMED(HAL_POINTER_MOVE, 279.5f, 100, 3),
        TIMED(HAL_POINTER_DOWN, 279.5f, 100, 3),
        TIMED(HAL_POINTER_MOVE, 239.5f, 100, 3.1),
        TIMED(HAL_POINTER_UP, 239.5f, 100, 3.1),
        TIMED(HAL_PAINT, 0, 0, 3.2),
        INPUT(STATE(8)),
        /* A double click on the handle restores the host's open size. */
        TIMED(HAL_POINTER_DOWN, 239.5f, 100, 4),
        TIMED(HAL_POINTER_UP, 239.5f, 100, 4.1),
        TIMED(HAL_POINTER_DOWN, 239.5f, 100, 4.2),
        TIMED(HAL_POINTER_UP, 239.5f, 100, 4.3),
        TIMED(HAL_PAINT, 0, 0, 4.4),
        ON(HAL_ESCAPE, 0),
        TIMED(HAL_PAINT, 0, 0, 5),
        TIMED(HAL_PAINT, 0, 0, 5.2),
        TIMED(HAL_POINTER_MOVE, 439.5f, 100, 6),
        TIMED(HAL_POINTER_DOWN, 439.5f, 100, 6),
        TIMED(HAL_POINTER_MOVE, 400, 100, 6.1),
        TIMED(HAL_POINTER_UP, 400, 100, 6.1),
        TIMED(HAL_PAINT, 0, 0, 6.2),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES PATCHED(4) PATCHED(5) SIZED("rail", 160, MOVING) SIZED("over", 200, MOVING)
                              OPENED("over", "false")
                              "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':X,'node':'ok','type':'click'}}\n"
                              PATCHED(6)
                              SIZED("over", 220, HELD) SIZED("over", 200, MOVING)
                              "{'jsonrpc':'2.0','id':7,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'rail':{'open':true},'over':{'open':true}},"
                              "'context':{'active':false,'focus':{'node':'ok','path':['ok','body']},'pointer':{'node':'body','path':['body'],'x':259.5,'y':100}}}}\n"
                              SIZED("over", 240, MOVING)
                              "{'jsonrpc':'2.0','id':8,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'rail':{'open':true},'over':{'size':240,'open':true}},"
                              "'context':{'active':false,'focus':{'node':'ok','path':['ok','body']},'pointer':{'node':'body','path':['body'],'x':239.5,'y':100}}}}\n"
                              SIZED("over", 200, MOVING) OPENED("over", "false") SIZED("over", 40, MOVING)) == 0);
    CHECK(fake_windows[0].cursor == HAL_CURSOR_ARROW);
}

/* A snapshot shows a section as it ends, not part of the way. */
static void test_platform_open_snapshot(void)
{
    static const step moving[] = {
        OPEN_START,
        INPUT(SET_OPEN(4, "over", "true")),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.05),
        INPUT(SNAPSHOT(5, "{'window':'main'}")),
        ENDED,
    };
    run_fake(moving, sizeof moving / sizeof *moving);
    char *during = last_png();
    run_quoted(INIT OPEN OPEN_VIEW SET_OPEN(4, "over", "true") SNAPSHOT(5, "{'window':'main'}"));
    char *headless = last_png();
    CHECK(strcmp(during, headless) == 0);
    free(during);
    free(headless);
}

static void test_platform_windows(void)
{
    static const step steps[] = {
        INPUT(INIT WINDOW("a", 10, 10)),
        INPUT(WINDOW("b", 20, 10)),
        ON(HAL_CLOSE_REQUESTED, 1),
        /* Many changes in one chunk ask for one paint. */
        INPUT("{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'b','root':{'type':'row'}}}\n"
              "{'jsonrpc':'2.0','id':4,'method':'view.set','params':{'window':'b','root':{'type':'column'}}}\n"),
        INPUT("{'jsonrpc':'2.0','id':5,'method':'window.close','params':{'window':'a'}}\n"),
        /* Events for a closed window are ignored. */
        ON(HAL_CLOSE_REQUESTED, 0),
        INPUT(WINDOW("a", 30, 10)),
        ENDED,
    };
    int code = RUN_SCRIPT(steps, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"
                                            "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n"
                                            "{'jsonrpc':'2.0','method':'event','params':{'window':'b','revision':4,'type':'close_requested'}}\n"
                                            "{'jsonrpc':'2.0','id':3,'result':{'revision':5}}\n"
                                            "{'jsonrpc':'2.0','id':4,'result':{'revision':7}}\n"
                                            "{'jsonrpc':'2.0','id':5,'result':{}}\n"
                                            "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n");
    CHECK(code == 0 && stopped && fake_window_count == 3);
    CHECK(fake_windows[0].width == 10 && fake_windows[1].width == 20 && fake_windows[2].width == 30);
    CHECK(fake_windows[1].repaints == 1 && fake_windows[0].repaints == 0);
    /* All closed: a by the host, the others when the input ended. */
    CHECK(!fake_windows[0].open && !fake_windows[1].open && !fake_windows[2].open);
}

/* Images, loaded from files in the build folder. */

#define IMAGE_FILE HUD_TEST_DIR "/test_app image.svg"
#define OTHER_FILE HUD_TEST_DIR "/test_app other.svg"
#define BAD_FILE HUD_TEST_DIR "/test_app bad.svg"
#define BIG_FILE HUD_TEST_DIR "/test_app big.svg"
#define LOAD(id, name, path) "{'jsonrpc':'2.0','id':" #id ",'method':'asset.load','params':{'type':'image','name':'" \
    name "','path':'" path "'}}\n"
#define UNLOAD(id, name) "{'jsonrpc':'2.0','id':" #id ",'method':'asset.unload','params':{'type':'image','name':'" \
    name "'}}\n"
#define RESULT(id, result) "{'jsonrpc':'2.0','id':" #id ",'result':" result "}\n"
#define PARAMS_ERROR(id, message) "{'jsonrpc':'2.0','id':" #id ",'error':{'code':-32602,'message':'" message "'}}\n"
/* An image "logo" in a window of 6 x 4 without padding. */
#define IMAGE_OPEN "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'main','title':'M','width':6," \
    "'height':4,'padding':0}}\n"
#define IMAGE_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'row'," \
    "'children':[{'type':'image','image':'logo'}]}}}\n"

static void write_file(const char *path, const char *bytes, size_t len)
{
    FILE *file = fopen(path, "wb");
    CHECK(file);
    CHECK(fwrite(bytes, 1, len, file) == len);
    CHECK(fclose(file) == 0);
}

static void write_files(void)
{
    static const char green[] = "<svg xmlns='http://www.w3.org/2000/svg' width='4' height='2'>"
                                "<rect width='4' height='2' fill='#00FF00'/></svg>";
    static const char blue[] = "<svg xmlns='http://www.w3.org/2000/svg' width='2' height='4'>"
                               "<rect width='2' height='4' fill='#0000FF'/></svg>";
    write_file(IMAGE_FILE, green, sizeof green - 1);
    write_file(OTHER_FILE, blue, sizeof blue - 1);
    write_file(BAD_FILE, "not an SVG", 10);
    /* One byte over 4 MB. */
    size_t big = 4 * 1024 * 1024 + 1;
    char *bytes = calloc(big, 1);
    CHECK(bytes);
    write_file(BIG_FILE, bytes, big);
    free(bytes);
}

/* Loading and unloading, with or without a window, and what goes wrong. */
static void test_assets(void)
{
    CHECK_RUN(INIT LOAD(2, "logo", IMAGE_FILE) LOAD(3, "logo", OTHER_FILE) UNLOAD(4, "logo") UNLOAD(5, "logo")
              LOAD(6, "hud.x", IMAGE_FILE) LOAD(7, "x", HUD_TEST_DIR) LOAD(8, "x", HUD_TEST_DIR "/no such file.svg")
              LOAD(9, "x", BAD_FILE) LOAD(10, "x", BIG_FILE) LOAD(11, "x", "relative.svg")
              "{'jsonrpc':'2.0','id':12,'method':'asset.load','params':{'type':'font','name':'x','path':'" IMAGE_FILE
              "'}}\n"
              UNLOAD(13, "x"),
              INIT_REPLY RESULT(2, "{'width':4,'height':2}") RESULT(3, "{'width':2,'height':4}") RESULT(4, "{}")
              PARAMS_ERROR(5, "name: no image of this name is loaded")
              PARAMS_ERROR(6, "name: names starting with \\'hud.\\' are reserved for the built-in icons")
              PARAMS_ERROR(7, "path: the path is not a file")
              PARAMS_ERROR(8, "path: the file cannot be found")
              PARAMS_ERROR(9, "path: the SVG cannot be read")
              PARAMS_ERROR(10, "path: the file is larger than 4 MB")
              PARAMS_ERROR(11, "path: must be an absolute path")
              PARAMS_ERROR(12, "type: must be \\'image\\' or \\'style\\'")
              PARAMS_ERROR(13, "name: no image of this name is loaded"));

    /* A node shows its image once it is loaded, a failed load changes
       nothing, and a notification loads and unloads too. */
    uint32_t white[6 * 4], green[6 * 4], blue[6 * 4];
    for (int i = 0; i < 6 * 4; i++) {
        white[i] = 0xFFFFFFFF;
        green[i] = i / 6 >= 1 && i / 6 <= 2 && i % 6 < 4 ? 0xFF00FF00 : 0xFFFFFFFF;
        blue[i] = i % 6 < 2 ? 0xFF0000FF : 0xFFFFFFFF;
    }
    run_quoted(INIT IMAGE_OPEN IMAGE_VIEW SNAPSHOT(4, "{'window':'main'}") LOAD(5, "logo", IMAGE_FILE)
               SNAPSHOT(6, "{'window':'main'}") LOAD(7, "logo", BAD_FILE) SNAPSHOT(8, "{'window':'main'}")
               "{'jsonrpc':'2.0','method':'asset.unload','params':{'type':'image','name':'logo'}}\n"
               SNAPSHOT(9, "{'window':'main'}")
               "{'jsonrpc':'2.0','method':'asset.load','params':{'type':'image','name':'logo','path':'" OTHER_FILE
               "'}}\n"
               SNAPSHOT(10, "{'window':'main'}"));
    const char *next = output + strlen(INIT_REPLY) + strlen("{'jsonrpc':'2.0','id':2,'result':{'revision':5}}\n") +
                       strlen("{'jsonrpc':'2.0','id':3,'result':{'revision':8}}\n");
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':4,'result':{'revision':8,'width':6,'height':4,'png':'", white,
                          6, 4, false);
    static const char loaded[] = "{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":{\"width\":4,\"height\":2}}\n";
    CHECK(strncmp(next, loaded, sizeof loaded - 1) == 0);
    next = check_snapshot(next + sizeof loaded - 1,
                          "{'jsonrpc':'2.0','id':6,'result':{'revision':8,'width':6,'height':4,'png':'", green, 6, 4,
                          false);
    next = strchr(next, '\n') + 1;
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':8,'result':{'revision':8,'width':6,'height':4,'png':'", green,
                          6, 4, false);
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':9,'result':{'revision':8,'width':6,'height':4,'png':'", white,
                          6, 4, false);
    next = check_snapshot(next, "{'jsonrpc':'2.0','id':10,'result':{'revision':8,'width':6,'height':4,'png':'", blue,
                          6, 4, false);
    CHECK(*next == 0);
}

/* Every window is painted again after a load or an unload, but not after
   one that fails; and a dragged image is in the picture handed over. */
static void test_platform_assets(void)
{
    static const step steps[] = {
        INPUT(INIT WINDOW("a", 10, 10)),
        INPUT(WINDOW("b", 20, 10)),
        INPUT(LOAD(3, "logo", IMAGE_FILE)),
        INPUT(LOAD(4, "logo", BAD_FILE)),
        INPUT(UNLOAD(5, "logo")),
        INPUT(UNLOAD(6, "logo")),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY RESULT(2, "{'revision':4}") RESULT(2, "{'revision':4}")
                                RESULT(3, "{'width':4,'height':2}") PARAMS_ERROR(4, "path: the SVG cannot be read")
                                RESULT(5, "{}") PARAMS_ERROR(6, "name: no image of this name is loaded")) == 0);
    CHECK(fake_windows[0].repaints == 2 && fake_windows[1].repaints == 2);

    static const step drag[] = {
        INPUT(INIT DND_OPEN DND_VIEW),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':[{'op':'insert',"
              "'parent':'a','node':{'type':'image','image':'hud.folder','color':'#000000'}}]}}\n"),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_DOWN, 0, 100, 20),
        AT(HAL_POINTER_MOVE, 0, 230, 80),
        AT(HAL_POINTER_MOVE, 0, 100, 320),
        AT(HAL_POINTER_UP, 0, 100, 320),
        ENDED,
    };
    CHECK(RUN_SCRIPT(drag, INIT_REPLY DND_REPLY RESULT(4, "{'revision':80}")) == 0);
    /* The icon is drawn in the panel, 20 high within its padding, in the middle. */
    hal_window *w = &fake_windows[0];
    int dark = 0;
    for (int y = 0; y < 40; y++)
        for (int x = 0; x < 200; x++) {
            bool icon = x >= 90 && x < 110 && y >= 10 && y < 30;
            uint32_t p = w->image[y * w->image_width + x];
            CHECK(icon || p == 0xFFFF0000);
            dark += icon && (p >> 16 & 0xFF) < 0x80;
        }
    CHECK(dark > 20);
    /* So is the copy handed over, at 0.7. */
    CHECK(handed.count == 1 && handed.width == 200 && handed.height == 40);
    dark = 0;
    for (int y = 0; y < 40; y++)
        for (int x = 0; x < 200; x++) {
            bool icon = x >= 90 && x < 110 && y >= 10 && y < 30;
            uint32_t p = handed.pixels[y * 200 + x];
            CHECK(icon || p == 0xB3B30000);
            dark += icon && (p >> 16 & 0xFF) < 0x40;
        }
    CHECK(dark > 20);
}

/* Every window is painted again when the theme or a style sheet changes,
   but not after a change that fails. */
static void test_platform_style(void)
{
    static const step steps[] = {
        INPUT(INIT WINDOW("a", 10, 10)),
        INPUT(WINDOW("b", 20, 10)),
        INPUT("{'jsonrpc':'2.0','id':3,'method':'style.set','params':{'theme':'dark'}}\n"),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'style.set','params':{'theme':'dim'}}\n"),
        INPUT("{'jsonrpc':'2.0','id':5,'method':'asset.load','params':{'type':'style','name':'s','sheet':{}}}\n"),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY RESULT(2, "{'revision':4}") RESULT(2, "{'revision':4}") RESULT(3, "{'theme':'dark'}")
                                PARAMS_ERROR(4, "theme: must be \\'light\\', \\'dark\\' or \\'system\\'")
                                RESULT(5, "{}")) == 0);
    CHECK(fake_windows[0].repaints == 2 && fake_windows[1].repaints == 2);
}

#define THEME(is_dark) {.type = HAL_THEME_CHANGED, .dark = is_dark}
#define THEME_CHANGED(theme) "{'jsonrpc':'2.0','method':'event','params':{'type':'theme_changed','theme':'" theme "'}}\n"

/* The system's theme, asked for at the first event and reported on change,
   is followed by default: the host hears of a change, every window is
   painted again, and their title bars, also of windows opened later, follow
   the theme in use. */
static void test_platform_theme(void)
{
    static const step steps[] = {
        THEME(true),
        INPUT(INIT WINDOW("a", 10, 10)),
        THEME(true),
        THEME(false),
        INPUT(WINDOW("b", 20, 10)),
        THEME(true),
        INPUT("{'jsonrpc':'2.0','id':3,'method':'style.set','params':{'theme':'light'}}\n"),
        THEME(false),
        THEME(true),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, "{'jsonrpc':'2.0','id':1,'result':{'protocol':1,'version':'" HUD_VERSION "','theme':'dark'}}\n"
                            RESULT(2, "{'revision':4}") THEME_CHANGED("light") RESULT(2, "{'revision':4}")
                            THEME_CHANGED("dark") RESULT(3, "{'theme':'light'}")) == 0);
    /* a: opened dark, then light, dark and light again; b: opened light. */
    CHECK(fake_windows[0].darks == 4 && fake_windows[1].darks == 3);
    CHECK(fake_windows[0].repaints == 3 && fake_windows[1].repaints == 2);
    CHECK(!fake_windows[0].dark && !fake_windows[0].follow && !fake_windows[1].dark && !fake_windows[1].follow);

    /* Asked for before the first message, and a window opened while
       following is told so. */
    static const step following[] = {INPUT(INIT WINDOW("a", 10, 10)), ENDED};
    system_dark = true;
    CHECK(RUN_SCRIPT(following, "{'jsonrpc':'2.0','id':1,'result':{'protocol':1,'version':'" HUD_VERSION
                                "','theme':'dark'}}\n" RESULT(2, "{'revision':4}")) == 0);
    CHECK(fake_windows[0].darks == 1 && fake_windows[0].dark && fake_windows[0].follow);
    system_dark = false;
}

static void test_platform_failures(void)
{
    /* Reading failed. */
    static const step failed[] = {INPUT(INIT WINDOW("a", 10, 10)), {.type = HAL_INPUT_ENDED, .failed = true}};
    CHECK(RUN_SCRIPT(failed, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n") == 1);
    CHECK(stopped && !fake_windows[0].open);

    /* A window cannot be opened: hud stops. */
    static const step cannot_open[] = {
        INPUT(INIT "{'jsonrpc':'2.0','id':2,'method':'window.open','params':{'window':'a','title':'fail','width':1,'height':1}}\n"),
        INPUT(STATE(3)),
    };
    CHECK(RUN_SCRIPT(cannot_open, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n") == 1);
    CHECK(stopped && fake_window_count == 0);

    /* The script ends without the input ending: the platform stopped by itself. */
    static const step no_end[] = {INPUT(INIT WINDOW("a", 10, 10))};
    CHECK(RUN_SCRIPT(no_end, INIT_REPLY "{'jsonrpc':'2.0','id':2,'result':{'revision':4}}\n") == 0);
    CHECK(!stopped && !fake_windows[0].open);
}

/* A tabs node "t" at the top left of the window, within its padding of 10,
   asking for selected and close: tab a, 36 wide, an icon and its padding,
   from x 10, b, closable, 62 wide, its close mark from x 82, c, disabled,
   and d. The strip is from y 10. */
#define TABS_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'column'," \
                  "'padding':0,'children':[{'type':'tabs','id':'t','on':['selected','close'],'children':[" \
                  "{'type':'tab','id':'a','icon':'hud.close'},{'type':'tab','id':'b','icon':'hud.close','closable':true}," \
                  "{'type':'tab','id':'c','icon':'hud.close','disabled':true},{'type':'tab','id':'d','icon':'hud.close'}]}]}}}\n"
#define MIDDLE(px, py) AT(HAL_POINTER_MIDDLE, 0, px, py)
#define SELECTED(rev, id) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
                          ",'node':'t','type':'selected','selected':'" id "'}}\n"
#define CLOSE_TAB(rev, id) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" #rev \
                           ",'node':'t','type':'close','tab':'" id "'}}\n"

/* A click on a title selects its tab, and draws the window once more; one
   on a close mark, or a middle press, asks to close it, changing nothing. */
static void test_platform_tabs_pointer(void)
{
    step steps[] = {
        INPUT(INIT OPEN TABS_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        AT(HAL_POINTER_MOVE, 0, 60, 25),
        ON(HAL_PAINT, 0),
        CLICK(60, 25),
        ON(HAL_PAINT, 0),
        /* Again: already selected. */
        CLICK(60, 25),
        CLICK(95, 25),
        MIDDLE(95, 25),
        MIDDLE(60, 25),
        /* Not closable, and disabled. */
        MIDDLE(20, 25),
        CLICK(120, 25),
        MIDDLE(120, 25),
        /* On the page, not on any tab. */
        MIDDLE(60, 100),
        INPUT(STATE(4)),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':19}}\n"
                     SELECTED(31, "b") CLOSE_TAB(42, "b") CLOSE_TAB(42, "b") CLOSE_TAB(42, "b")
                     "{'jsonrpc':'2.0','id':4,'result':{'revision':44,'window':{'width':480,'height':320},"
                     "'nodes':{'t':{'selected':'b'}},'context':{'active':false,'focus':{'node':'t','path':['t']},"
                     "'pointer':{'node':'c','path':['c','t'],'x':120,'y':25}}}}\n") == 0);
    /* The press and the release each drew the window once more: the
       release, as the selection changed, only once. */
    run_fake(steps, 8);
    int clicked = fake_windows[0].repaints;
    steps[5] = (step)AT(HAL_POINTER_MOVE, 0, 60, 25);
    steps[6] = (step)AT(HAL_POINTER_MOVE, 0, 60, 25);
    run_fake(steps, 8);
    CHECK(fake_windows[0].repaints == clicked - 2);
}

/* With the focus on the tabs node, Left and Right move the selection past
   disabled tabs without wrapping, and Home and End to the ends. The host's
   selection sends no event. */
static void test_platform_tabs_keys(void)
{
    static const step steps[] = {
        INPUT(INIT OPEN TABS_VIEW),
        {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1},
        ON(HAL_PAINT, 0),
        ACTIVE(true),
        KEY(HAL_KEY_RIGHT, false), /* nothing has the focus */
        KEY(HAL_KEY_TAB, false),
        KEY(HAL_KEY_LEFT, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_HOME, false),
        KEY(HAL_KEY_HOME, false),
        KEY(HAL_KEY_END, false),
        KEY(HAL_KEY_LEFT, false),
        KEY(HAL_KEY_UP, false),
        KEY(HAL_KEY_DOWN, false),
        INPUT("{'jsonrpc':'2.0','id':4,'method':'view.patch','params':{'window':'main','ops':["
              "{'op':'set','node':'t','props':{'selected':'a'}}]}}\n"),
        ON(HAL_PAINT, 0),
        INPUT(STATE(5)),
        ENDED,
    };
    CHECK(RUN_SCRIPT(steps, INIT_REPLY OPEN_REPLY "{'jsonrpc':'2.0','id':3,'result':{'revision':19}}\n"
                     SELECTED(26, "b") SELECTED(30, "d") SELECTED(34, "a") SELECTED(38, "d") SELECTED(42, "b")
                     "{'jsonrpc':'2.0','id':4,'result':{'revision':47}}\n"
                     "{'jsonrpc':'2.0','id':5,'result':{'revision':50,'window':{'width':480,'height':320},"
                     "'nodes':{'t':{'selected':'a'}},'context':{'active':true,'focus':{'node':'t','path':['t']},"
                     "'pointer':null}}}\n") == 0);
}

/* An accordion "acc" at the top left of the window, within its padding of
   10, 300 wide: items a, b, disabled, and c, each asking for open_changed,
   with titles about 37 high, so from y 10, 47 and 84 while all are closed.
   a holds a box 30 high, so open it is 87 high, and moves b and c down 50. */
#define ACCORDION_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'column'," \
    "'padding':0,'children':[{'type':'accordion','id':'acc','width':300,'children':[" \
    "{'type':'accordion_item','id':'a','title':'A','on':['open_changed'],'children':[{'type':'box','height':30}]}," \
    "{'type':'accordion_item','id':'b','title':'B','disabled':true,'on':['open_changed']}," \
    "{'type':'accordion_item','id':'c','title':'C','on':['open_changed'],'children':[{'type':'box','height':30}]}]}]}}}\n"
#define ACCORDION_START INPUT(INIT OPEN ACCORDION_VIEW), \
    {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}, ON(HAL_PAINT, 0)
#define SET_SINGLE(id, value) "{'jsonrpc':'2.0','id':" #id ",'method':'view.patch','params':{'window':'main','ops':[" \
    "{'op':'set','node':'acc','props':{'single':" value "}}]}}\n"

/* A click on a title opens or closes its item at once, telling the host,
   and draws the window once more. A disabled one does nothing, nor does a
   click on what an item holds. With single, opening one closes the others,
   each telling the host. The host's changes send nothing. */
static void test_platform_accordion_pointer(void)
{
    reduce = true;
    step steps[] = {
        ACCORDION_START,
        AT(HAL_POINTER_MOVE, 0, 100, 20),
        ON(HAL_PAINT, 0),
        CLICK(100, 20),
        ON(HAL_PAINT, 0),
        /* On a's box, then on b, disabled, and then c, now from 134. */
        CLICK(100, 70),
        CLICK(100, 110),
        CLICK(100, 150),
        INPUT(SET_SINGLE(4, "true")),
        /* Closing a leaves c open; opening it again closes c. */
        CLICK(100, 20),
        CLICK(100, 20),
        INPUT(SET_OPEN(5, "c", "true")),
        INPUT(STATE(6)),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("a", "true") OPENED("c", "true") PATCHED(4) OPENED("a", "false")
                              OPENED("a", "true") OPENED("c", "false") PATCHED(5)
                              "{'jsonrpc':'2.0','id':6,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'a':{'open':false},'c':{'open':true}},'context':{'active':false,"
                              "'focus':{'node':'acc','path':['acc']},'pointer':{'node':'a','path':['a','acc'],"
                              "'x':100,'y':20}}}}\n") == 0);
    /* The press and the release each drew the window once more. */
    run_fake(steps, 8);
    int clicked = fake_windows[0].repaints;
    steps[5] = (step)AT(HAL_POINTER_MOVE, 0, 100, 20);
    steps[6] = (step)AT(HAL_POINTER_MOVE, 0, 100, 20);
    run_fake(steps, 8);
    CHECK(fake_windows[0].repaints == clicked - 2);
    reduce = false;
}

/* With the focus on the accordion, Up and Down move between the titles
   past disabled ones without wrapping, Home and End to the ends, and Enter
   and Space open or close the one the keys are on, telling the host. */
static void test_platform_accordion_keys(void)
{
    reduce = true;
    static const step steps[] = {
        ACCORDION_START,
        ACTIVE(true),
        KEY(HAL_KEY_ENTER, false), /* nothing has the focus */
        KEY(HAL_KEY_TAB, false),
        KEY(HAL_KEY_DOWN, false),
        KEY(HAL_KEY_DOWN, false),
        KEY(HAL_KEY_ENTER, false),
        KEY(HAL_KEY_UP, false),
        KEY(HAL_KEY_SPACE, false),
        KEY(HAL_KEY_LEFT, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_END, false),
        KEY(HAL_KEY_SPACE, false),
        KEY(HAL_KEY_HOME, false),
        KEY(HAL_KEY_UP, false),
        KEY(HAL_KEY_ENTER, false),
        INPUT(STATE(4)),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("c", "true") OPENED("a", "true") OPENED("c", "false")
                              OPENED("a", "false")
                              "{'jsonrpc':'2.0','id':4,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'a':{'open':false},'c':{'open':false}},'context':{'active':true,"
                              "'focus':{'node':'acc','path':['acc']},'pointer':null}}}\n") == 0);
    reduce = false;
}

/* Opened by the user, an item moves open over 0.16 seconds, as a section
   does, waking each frame until it arrives. */
static void test_platform_accordion_opening(void)
{
    static const step steps[] = {
        ACCORDION_START,
        TIMED(HAL_POINTER_DOWN, 100, 20, 1),
        TIMED(HAL_POINTER_UP, 100, 20, 1),
        TIMED(HAL_PAINT, 0, 0, 1),
        TIMED(HAL_PAINT, 0, 0, 1.08),
        TIMED(HAL_PAINT, 0, 0, 1.2),
        TIMED(HAL_PAINT, 0, 0, 1.3),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("a", "true")) == 0);
    hal_window *w = &fake_windows[0];
    CHECK(w->wakes >= 2 && w->wake == 0);
    int wakes = w->wakes;
    reduce = true;
    CHECK(RUN_OPEN(steps, OPEN_REPLIES OPENED("a", "true")) == 0);
    CHECK(fake_windows[0].wakes < wakes);
    reduce = false;
}

/* A tree 300 wide in a scroll 60 high, its rows 24 high: a, which holds a1
   and a2, then b, c, disabled, d and e. a's arrow is from 8 to 24. */
/* A tree 300 wide in a scroll 60 high, at 10, 10 in the window's padding,
   its rows 24 high: a, which holds a1 and a2, then b, c, disabled, d and e.
   a's arrow is from 18 to 34. */
#define TREE_VIEW "{'jsonrpc':'2.0','id':3,'method':'view.set','params':{'window':'main','root':{'type':'column'," \
    "'padding':0,'children':[{'type':'scroll','id':'s','height':60,'padding':0,'children':[{'type':'tree','id':'t','width':300," \
    "'on':['selected','activated'],'children':[{'type':'tree_item','id':'a','on':['open_changed'],'children':[" \
    "{'type':'tree_item','id':'a1'},{'type':'tree_item','id':'a2'}]},{'type':'tree_item','id':'b'}," \
    "{'type':'tree_item','id':'c','disabled':true},{'type':'tree_item','id':'d'},{'type':'tree_item','id':'e'}]}]}]}}}\n"
#define TREE_START INPUT(INIT OPEN TREE_VIEW), \
    {.type = HAL_RESIZED, .window = 0, .width = 480, .height = 320, .scale = 1}, ON(HAL_PAINT, 0)
#define PICKED(id) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':X,'node':'t'," \
    "'type':'selected','selected':'" id "'}}\n"
#define ACTIVATED(id) "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':X,'node':'t'," \
    "'type':'activated','item':'" id "'}}\n"
#define TIMED_CLICK(px, py, t) TIMED(HAL_POINTER_DOWN, px, py, t), TIMED(HAL_POINTER_UP, px, py, t + 0.05)

/* A click on a row selects it, and one on its arrow opens or closes it. A
   double click on a row that can open opens or closes it, and on one that
   cannot activates it, the first click selecting it. A disabled row does
   nothing, and two clicks too far apart are two clicks. */
static void test_platform_tree_pointer(void)
{
    static const step steps[] = {
        TREE_START,
        TIMED_CLICK(100, 22, 1),
        TIMED_CLICK(26, 22, 2),
        /* a1, below a, twice. */
        TIMED_CLICK(100, 46, 3),
        TIMED_CLICK(100, 46, 3.2),
        /* a, twice. */
        TIMED_CLICK(100, 22, 4),
        TIMED_CLICK(100, 22, 4.2),
        /* c, now at 58. */
        TIMED_CLICK(100, 70, 5),
        TIMED_CLICK(100, 70, 5.2),
        /* b, too slow. */
        TIMED_CLICK(100, 46, 6),
        TIMED_CLICK(100, 46, 6.6),
        INPUT(STATE(4)),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES PICKED("a") OPENED("a", "true") PICKED("a1") ACTIVATED("a1") PICKED("a")
                              OPENED("a", "false") PICKED("b")
                              "{'jsonrpc':'2.0','id':4,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'t':{'selected':'b'},'a':{'open':false}},'context':{'active':false,"
                              "'focus':{'node':'t','path':['t','s']},'pointer':{'node':'b','path':['b','t','s'],"
                              "'x':100,'y':46}}}}\n") == 0);
}

/* With the focus on the tree, Down from none selects the first row, Right
   opens it and then goes in, Enter activates a row that cannot open, Left
   goes out and then closes, and Up and Down pass disabled rows. The scroll
   moves to show the row a key selects. */
static void test_platform_tree_keys(void)
{
    static const step steps[] = {
        TREE_START,
        ACTIVE(true),
        KEY(HAL_KEY_TAB, false),
        KEY(HAL_KEY_DOWN, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_RIGHT, false),
        KEY(HAL_KEY_ENTER, false),
        KEY(HAL_KEY_SPACE, false),
        KEY(HAL_KEY_LEFT, false),
        KEY(HAL_KEY_LEFT, false),
        KEY(HAL_KEY_END, false),
        INPUT(STATE(4)),
        KEY(HAL_KEY_UP, false),
        KEY(HAL_KEY_UP, false),
        KEY(HAL_KEY_ENTER, false),
        KEY(HAL_KEY_HOME, false),
        INPUT(STATE(5)),
        ENDED,
    };
    CHECK(RUN_OPEN(steps, OPEN_REPLIES PICKED("a") OPENED("a", "true") PICKED("a1") ACTIVATED("a1") PICKED("a")
                              OPENED("a", "false") PICKED("e")
                              "{'jsonrpc':'2.0','id':4,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'s':{'scroll':{'x':0,'y':60}},'t':{'selected':'e'},'a':{'open':false}},'context':{'active':true,"
                              "'focus':{'node':'t','path':['t','s']},'pointer':null}}}\n"
                              PICKED("d") PICKED("b") ACTIVATED("b") PICKED("a")
                              "{'jsonrpc':'2.0','id':5,'result':{'revision':X,'window':{'width':480,'height':320},"
                              "'nodes':{'s':{'scroll':{'x':0,'y':0}},'t':{'selected':'a'},'a':{'open':false}},'context':{'active':true,"
                              "'focus':{'node':'t','path':['t','s']},'pointer':null}}}\n") == 0);
}

int main(void)
{
    test_conversation();
    test_headless_resized();
    test_lines_are_answered_in_order();
    test_long_line();
    test_no_reply();
    test_unfinished_line();
    test_nul_bytes();
    test_too_long();
    test_snapshot();
    test_snapshot_transparent();
    test_snapshot_atlas_full();
    test_snapshot_errors();
    write_files();
    test_assets();
    test_platform_window();
    test_platform_scroll();
    test_platform_click();
    test_platform_keys();
    test_platform_ring();
    test_platform_label();
    test_platform_button_states();
    test_platform_depth();
    test_platform_title_bar();
    test_platform_transparent();
    test_platform_system_buttons();
    test_platform_handle();
    test_platform_handle_header();
    test_platform_drop();
    test_platform_drag_picture();
    test_platform_files_over();
    test_platform_files_drop();
    test_platform_files_press();
    test_platform_hand_over();
    test_platform_hand_over_files();
    test_platform_own_drag();
    test_platform_own_drag_ends();
    test_platform_handle_escape();
    test_platform_open_host();
    test_platform_open_changes();
    test_platform_open_hover();
    test_platform_open_drag();
    test_platform_files_open();
    test_platform_open_overlay();
    test_platform_open_snapshot();
    test_platform_windows();
    test_platform_failures();
    test_platform_assets();
    test_platform_style();
    test_platform_theme();
    test_platform_tabs_pointer();
    test_platform_tabs_keys();
    test_platform_accordion_pointer();
    test_platform_accordion_keys();
    test_platform_accordion_opening();
    test_platform_tree_pointer();
    test_platform_tree_keys();
    for (int i = 0; i < fake_window_count; i++)
        free(fake_windows[i].image);
    return 0;
}
