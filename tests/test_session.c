#include "session.h"
#include "store.h"
#include "style.h"
#include "test.h"

#include <string.h>

/* Test text uses ' for ", to keep it readable. Replies are compared as exact
   strings. */

static hud_store *store;
static hud_style *style;
static hud_session *session;
static int next_id;
static char sent[1 << 16], want[1 << 16];

static void unquote(char *text)
{
    for (; *text; text++)
        if (*text == '\'')
            *text = '"';
}

/* Checks a line from the session, given without its newline; "" for none.
   line is what was sent, if anything. */
static void expect(int at, const char *line, hud_str got, const char *reply)
{
    size_t len = strlen(reply);
    bool same = len ? got.len == len + 1 && memcmp(got.data, reply, len) == 0 && got.data[len] == '\n'
                    : got.len == 0;
    if (!same) {
        fprintf(stderr, "test_session.c:%d:\n  sent: %s\n  want: %s\n  got:  %.*s\n", at, line, reply,
                (int)got.len, got.data);
        exit(1);
    }
}

/* Sends a line and checks the reply. */
static void check(int at, const char *line, const char *reply)
{
    expect(at, line, session_receive(session, (hud_str){line, strlen(line)}), reply);
}

static void raw(int at, const char *line, const char *reply)
{
    snprintf(sent, sizeof sent, "%s", line);
    snprintf(want, sizeof want, "%s", reply);
    unquote(sent);
    unquote(want);
    check(at, sent, want);
}

static void request(const char *method, const char *params)
{
    if (params)
        snprintf(sent, sizeof sent, "{'jsonrpc':'2.0','id':%d,'method':'%s','params':%s}", next_id, method, params);
    else
        snprintf(sent, sizeof sent, "{'jsonrpc':'2.0','id':%d,'method':'%s'}", next_id, method);
    unquote(sent);
}

static void ok(int at, const char *method, const char *params, const char *result)
{
    next_id++;
    request(method, params);
    snprintf(want, sizeof want, "{'jsonrpc':'2.0','id':%d,'result':%s}", next_id, result);
    unquote(want);
    check(at, sent, want);
}

/* The error message is plain text, also with ' for ". */
static void fail(int at, const char *method, const char *params, int code, const char *message)
{
    next_id++;
    request(method, params);
    int len = snprintf(want, sizeof want, "{'jsonrpc':'2.0','id':%d,'error':{'code':%d,'message':'", next_id, code);
    unquote(want);
    for (const char *c = message; *c; c++) {
        if (*c == '\'' || *c == '\\')
            want[len++] = '\\';
        want[len++] = *c == '\'' ? '"' : *c;
    }
    memcpy(want + len, "\"}}", 4);
    check(at, sent, want);
}

#define RAW(line, reply) raw(__LINE__, line, reply)
#define OK(method, params, result) ok(__LINE__, method, params, result)
#define FAIL(method, params, message) fail(__LINE__, method, params, -32602, message)
#define FAIL_CODE(method, params, code, message) fail(__LINE__, method, params, code, message)

static void begin(void)
{
    store = store_new();
    style = style_new();
    session = session_new(store, style);
    next_id = 0;
}

static void end(void)
{
    session_free(session);
    store_free(store);
    style_free(style);
}

/* Begins with an initialized session and a window "main" at revision 4. */
static void begin_main(void)
{
    begin();
    OK("hud.initialize", "{'protocol':1,'app':{'id':'test','name':'Test'}}",
       "{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}");
    OK("window.open", "{'window':'main','title':'Main','width':480,'height':320}", "{'revision':4}");
}

/* Begins as begin_main, with this view at revision 8. */
static void begin_view(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'col','children':["
       "{'type':'row','id':'r1'},{'type':'row','id':'r2'},{'type':'box','id':'b'}]}}",
       "{'revision':8}");
}

/* Store helpers */

static hud_handle window(const char *name)
{
    return store_find(store, HUD_NO_HANDLE, (hud_str){name, strlen(name)});
}

static hud_handle node(const char *window_name, const char *id)
{
    return store_find(store, window(window_name), (hud_str){id, strlen(id)});
}

static const hud_value *value_in(const char *window_name, const char *id, hud_key key)
{
    return store_get(store, node(window_name, id), (uint16_t)key);
}

static const hud_value *value(const char *id, hud_key key)
{
    return value_in("main", id, key);
}

/* The IDs of a node's children, separated by commas. */
static const char *children(const char *id)
{
    static char text[256];
    size_t len = 0;
    text[0] = 0;
    for (hud_handle c = store_first_child(store, node("main", id)); store_exists(store, c);
         c = store_next_sibling(store, c)) {
        hud_str child = store_id(store, c);
        len += (size_t)snprintf(text + len, sizeof text - len, "%s%.*s", len ? "," : "", (int)child.len, child.data);
    }
    return text;
}

/* Everything in a tree, for comparing before and after. Returns the length. */
static size_t dump(hud_handle n, char *out, size_t size, size_t len)
{
    hud_str id = store_id(store, n);
    len += (size_t)snprintf(out + len, size - len, "%u:%.*s{", store_type(store, n), (int)id.len, id.data);
    for (unsigned key = 1; key < HUD_KEY_WIDGET_STATE; key++) {
        const hud_value *v = store_get(store, n, (uint16_t)key);
        if (v)
            len += (size_t)snprintf(out + len, size - len, "%u=%d/%g/%.*s@%llu,", key, (int)v->type,
                                    v->type == HUD_VALUE_NUMBER ? v->as.number : 0,
                                    v->type == HUD_VALUE_STRING ? (int)v->as.string.len : 0,
                                    v->type == HUD_VALUE_STRING ? v->as.string.data : "",
                                    (unsigned long long)store_value_revision(store, n, (uint16_t)key));
    }
    for (hud_handle c = store_first_child(store, n); store_exists(store, c); c = store_next_sibling(store, c))
        len = dump(c, out, size, len);
    CHECK(len + 2 < size);
    return len + (size_t)snprintf(out + len, size - len, "}");
}

/* out holds SNAPSHOT_SIZE bytes. */
enum { SNAPSHOT_SIZE = 4096 };

static void snapshot(const char *window_name, char *out)
{
    hud_handle w = window(window_name);
    size_t len = (size_t)snprintf(out, SNAPSHOT_SIZE, "%llu ", (unsigned long long)store_revision(store, w));
    dump(w, out, SNAPSHOT_SIZE, len);
}

/* Tests */

static void test_example(void)
{
    /* The example in architecture 6.4. */
    begin();
    OK("hud.initialize", "{'protocol':1,'app':{'id':'com.example.notes','name':'Notes'}}",
       "{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}");
    OK("window.open", "{'window':'main','title':'Notes','width':480,'height':320}", "{'revision':4}");
    OK("view.set",
       "{'window':'main','root':{'type':'column','padding':16,'gap':8,'children':["
       "{'id':'status','type':'text','text':'Not saved'},"
       "{'id':'save','type':'button','on':['click'],'children':[{'type':'text','text':'Save'}]}]}}",
       "{'revision':13}");

    /* The host answers a click with a patch, as a notification. */
    RAW("{'jsonrpc':'2.0','method':'view.patch','params':{'window':'main','ops':["
        "{'op':'set','node':'status','props':{'text':'Saved'}},"
        "{'op':'set','node':'save','props':{'disabled':true}}]}}",
        "");
    CHECK(hud_value_equal(*value("status", HUD_KEY_TEXT), hud_string(HUD_STR("Saved"))));
    CHECK(value("save", HUD_KEY_DISABLED)->as.boolean);

    OK("state.get", "{'window':'main','since':3}", "{'revision':15,'window':{'height':320}}");

    /* What the store holds. */
    hud_handle w = window("main");
    CHECK(store_type(store, w) == HUD_WINDOW_TYPE);
    CHECK(hud_value_equal(*store_get(store, w, HUD_KEY_TITLE), hud_string(HUD_STR("Notes"))));
    hud_handle column = store_first_child(store, w);
    CHECK(store_type(store, column) == 0x101 && store_id(store, column).len == 0);
    CHECK(hud_value_equal(*store_get(store, column, HUD_KEY_PADDING), hud_number(16)));
    CHECK(hud_value_equal(*store_get(store, column, HUD_KEY_GAP), hud_number(8)));
    CHECK(store_type(store, node("main", "status")) == 0x301);
    CHECK(store_type(store, node("main", "save")) == 0x200);
    CHECK(value("save", HUD_KEY_ON_CLICK)->as.boolean);
    hud_handle label = store_first_child(store, node("main", "save"));
    CHECK(store_type(store, label) == 0x301);
    CHECK(hud_value_equal(*store_get(store, label, HUD_KEY_TEXT), hud_string(HUD_STR("Save"))));
    end();
}

static void test_text(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_main();
    /* Any string, even empty, any size from 0, and a color. */
    OK("view.set",
       "{'window':'main','root':{'type':'row','children':["
       "{'type':'text','id':'a','text':'','size':0,'color':'#FF000080'},"
       "{'type':'text','id':'b','text':'\\u00e9 \\ud83d\\ude00','size':1000000},"
       "{'type':'text','id':'c'},"
       "{'type':'button','id':'d','children':[{'type':'text','id':'e','text':'OK'},{'type':'text','id':'f'}]}]}}",
       "{'revision':17}");
    CHECK(hud_value_equal(*value("a", HUD_KEY_TEXT), hud_string(HUD_STR(""))));
    CHECK(hud_value_equal(*value("a", HUD_KEY_SIZE), hud_number(0)));
    CHECK(value("a", HUD_KEY_COLOR)->as.number == (double)0xFF000080);
    CHECK(hud_value_equal(*value("b", HUD_KEY_TEXT), hud_string(HUD_STR("\xC3\xA9 \xF0\x9F\x98\x80"))));
    CHECK(!value("c", HUD_KEY_TEXT) && !value("c", HUD_KEY_SIZE) && !value("c", HUD_KEY_COLOR));
    CHECK(strcmp(children("d"), "e,f") == 0);

    /* A patch changes the text, and null restores the default. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'e','props':{'text':'Cancel','size':20}}]}",
       "{'revision':19}");
    CHECK(hud_value_equal(*value("e", HUD_KEY_TEXT), hud_string(HUD_STR("Cancel"))));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'e','props':{'text':null,'color':null}}]}",
       "{'revision':20}");
    CHECK(!value("e", HUD_KEY_TEXT) && hud_value_equal(*value("e", HUD_KEY_SIZE), hud_number(20)));

    snapshot("main", before);
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','text':5}]}}",
         "root.children[0].text: must be a string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','text':true}]}}",
         "root.children[0].text: must be a string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','text':['a']}]}}",
         "root.children[0].text: must be a string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','size':-1}]}}",
         "root.children[0].size: must be a number from 0 to 1000000");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','size':'14'}]}}",
         "root.children[0].size: must be a number from 0 to 1000000");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','size':1000001}]}}",
         "root.children[0].size: must be a number from 0 to 1000000");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','color':'red'}]}}",
         "root.children[0].color: must be a color, '#RRGGBB' or '#RRGGBBAA', or a token, '$name'");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','children':[]}]}}",
         "root.children[0].children: text cannot have children");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','background':'#000000'}]}}",
         "root.children[0].background: not a property of text");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','padding':1}]}}",
         "root.children[0].padding: not a property of text");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'box','text':'a'}]}}",
         "root.children[0].text: not a property of box");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','text':'OK'}]}}",
         "root.children[0].text: not a property of button");
    FAIL("view.set", "{'window':'main','root':{'type':'text','text':'a'}}", "root.type: must be a layout, not 'text'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'e','props':{'text':1}}]}",
         "ops[0].props.text: must be a string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'e','node':{'type':'box'}}]}",
         "ops[0].parent: text cannot have children");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    end();
}

/* Docks, their areas, headings, dividers and margins. */
static void test_sections(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'dock','id':'d','padding':2,'gap':0,'background':'#FFFFFF','radius':8,'children':["
       "{'type':'heading','id':'h','area':'top','text':'Title','size':16,'color':'#FFFFFF','padding':6,'background':'#1E3A8A'},"
       "{'type':'panel','id':'l','area':'left','margin':4},"
       "{'type':'divider','id':'v','area':'right','color':'#00000040'},"
       "{'type':'column','id':'c','area':'center','children':[{'type':'text','id':'t','margin':2}]}]}}",
       "{'revision':26}");
    CHECK(hud_value_equal(*value("h", HUD_KEY_AREA), hud_number(HUD_AREA_TOP)));
    CHECK(hud_value_equal(*value("l", HUD_KEY_AREA), hud_number(HUD_AREA_LEFT)));
    CHECK(hud_value_equal(*value("v", HUD_KEY_AREA), hud_number(HUD_AREA_RIGHT)));
    CHECK(hud_value_equal(*value("c", HUD_KEY_AREA), hud_number(HUD_AREA_CENTER)));
    CHECK(hud_value_equal(*value("l", HUD_KEY_MARGIN), hud_number(4)));
    CHECK(hud_value_equal(*value("t", HUD_KEY_MARGIN), hud_number(2)));
    CHECK(hud_value_equal(*value("h", HUD_KEY_PADDING), hud_number(6)));
    CHECK(value("h", HUD_KEY_BACKGROUND)->as.number == (double)0x1E3A8AFF);
    CHECK(value("v", HUD_KEY_COLOR)->as.number == (double)0x00000040);
    CHECK(value("d", HUD_KEY_RADIUS)->as.number == 8);

    snapshot("main", before);
    /* An area needs a dock as the parent, wherever it is given. */
    FAIL("view.set", "{'window':'main','root':{'type':'dock','area':'top'}}", "root.area: needs the parent to be a dock");
    FAIL("view.set", "{'window':'main','root':{'type':'column','children':[{'type':'box','area':'left'}]}}",
         "root.children[0].area: needs the parent to be a dock");
    FAIL("view.set", "{'window':'main','root':{'type':'column','children':[{'type':'box','area':null}]}}",
         "root.children[0].area: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'area':'top'}}]}",
         "ops[0].props.area: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'box','area':'top'}}]}",
         "ops[0].node.area: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'h','parent':'c'}]}",
         "ops[0].parent: must be a dock, as the node has an area");
    FAIL("view.patch",
         "{'window':'main','ops':[{'op':'move','node':'t','parent':'d'},{'op':'set','node':'t','props':{'area':'top'}},"
         "{'op':'move','node':'t','parent':'c'}]}",
         "ops[2].parent: must be a dock, as the node has an area");
    /* Its value is one of five names. */
    static const char *const bad_areas[] = {"'middle'", "'Top'", "''", "1", "true"};
    for (size_t i = 0; i < sizeof bad_areas / sizeof *bad_areas; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'h','props':{'area':%s}}]}",
                 bad_areas[i]);
        FAIL("view.patch", params, "ops[0].props.area: must be 'top', 'bottom', 'left', 'right' or 'center'");
    }
    /* Each type has its own properties, and margin is every type's. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'h','props':{'radius':2}}]}",
         "ops[0].props.radius: not a property of heading");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'v','props':{'text':'a'}}]}",
         "ops[0].props.text: not a property of divider");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'v','props':{'background':'#000000'}}]}",
         "ops[0].props.background: not a property of divider");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'d','props':{'color':'#000000'}}]}",
         "ops[0].props.color: not a property of dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'margin':-1}}]}",
         "ops[0].props.margin: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'v','node':{'type':'box'}}]}",
         "ops[0].parent: divider cannot have children");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'h','node':{'type':'box'}}]}",
         "ops[0].parent: heading cannot have children");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* Without its area, a node may leave the dock, and any node may join one. */
    OK("view.patch",
       "{'window':'main','ops':[{'op':'set','node':'h','props':{'area':null}},{'op':'move','node':'h','parent':'c'},"
       "{'op':'move','node':'t','parent':'d','before':'l'},{'op':'set','node':'t','props':{'area':'bottom','margin':null}}]}",
       "{'revision':31}");
    CHECK(!value("h", HUD_KEY_AREA) && strcmp(children("c"), "h") == 0);
    CHECK(strcmp(children("d"), "t,l,v,c") == 0);
    CHECK(hud_value_equal(*value("t", HUD_KEY_AREA), hud_number(HUD_AREA_BOTTOM)) && !value("t", HUD_KEY_MARGIN));

    /* A null before is the end, as a drop event says it. */
    OK("view.patch", "{'window':'main','ops':[{'op':'move','node':'t','parent':'d','before':null}]}", "{'revision':32}");
    CHECK(strcmp(children("d"), "l,v,c,t") == 0);
    end();
}

static bool number_is(const char *id, hud_key key, double number)
{
    const hud_value *v = value(id, key);
    return v && v->type == HUD_VALUE_NUMBER && v->as.number == number;
}

/* Elevation and shadows on surfaces, and positions on a canvas. */
static void test_depth(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'canvas','id':'c','padding':4,'children':["
       "{'type':'panel','id':'p','x':-10.5,'y':1000000,'elevation':8,'shadow':{'x':1,'y':-2,'blur':6,'color':'#11223344'}},"
       "{'type':'dock','id':'d','x':-1000000,'elevation':-24},"
       "{'type':'button','id':'b','elevation':24,'shadow':false},"
       "{'type':'box','id':'x','elevation':0.5,'shadow':null}]}}",
       "{'revision':22}");
    CHECK(number_is("p", HUD_KEY_X, -10.5) && number_is("p", HUD_KEY_Y, 1000000) && !value("b", HUD_KEY_X));
    CHECK(number_is("p", HUD_KEY_ELEVATION, 8) && number_is("d", HUD_KEY_ELEVATION, -24));
    CHECK(number_is("b", HUD_KEY_ELEVATION, 24) && number_is("x", HUD_KEY_ELEVATION, 0.5));
    CHECK(number_is("p", HUD_KEY_SHADOW, 0x11223344) && number_is("p", HUD_KEY_SHADOW_X, 1) &&
          number_is("p", HUD_KEY_SHADOW_Y, -2) && number_is("p", HUD_KEY_SHADOW_BLUR, 6));
    /* false is a shadow without color, and nothing else. */
    CHECK(number_is("b", HUD_KEY_SHADOW, 0) && !value("b", HUD_KEY_SHADOW_X) && !value("b", HUD_KEY_SHADOW_Y) &&
          !value("b", HUD_KEY_SHADOW_BLUR));
    CHECK(!value("x", HUD_KEY_SHADOW) && !value("d", HUD_KEY_SHADOW));

    snapshot("main", before);
    /* Elevation is a number from -24 to 24, on surfaces only. */
    static const char *const bad_elevations[] = {"24.001", "-25", "'8'", "true", "[]", "{}"};
    for (size_t i = 0; i < sizeof bad_elevations / sizeof *bad_elevations; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'p','props':{'elevation':%s}}]}",
                 bad_elevations[i]);
        FAIL("view.patch", params, "ops[0].props.elevation: must be a number from -24 to 24");
    }
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'text','elevation':1}}]}",
         "ops[0].node.elevation: not a property of text");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'shadow':false}}]}",
         "ops[0].props.shadow: not a property of canvas");
    /* A shadow is an object with exactly x, y, blur and color, false or null. */
    static const struct {
        const char *shadow, *message;
    } bad_shadows[] = {
        {"true", "shadow: must be an object with x, y, blur and color, false or null"},
        {"0", "shadow: must be an object with x, y, blur and color, false or null"},
        {"'none'", "shadow: must be an object with x, y, blur and color, false or null"},
        {"[]", "shadow: must be an object with x, y, blur and color, false or null"},
        {"{}", "shadow.x: required"},
        {"{'x':0,'y':0,'blur':0}", "shadow.color: required"},
        {"{'x':0,'blur':0,'color':'#000000'}", "shadow.y: required"},
        {"{'x':0,'y':0,'color':'#000000'}", "shadow.blur: required"},
        {"{'x':0,'y':0,'blur':0,'color':'#000000','spread':1}", "shadow.spread: unknown member"},
        {"{'x':1000001,'y':0,'blur':0,'color':'#000000'}", "shadow.x: must be a number from -1000000 to 1000000"},
        {"{'x':0,'y':-1000001,'blur':0,'color':'#000000'}", "shadow.y: must be a number from -1000000 to 1000000"},
        {"{'x':'0','y':0,'blur':0,'color':'#000000'}", "shadow.x: must be a number from -1000000 to 1000000"},
        {"{'x':0,'y':0,'blur':-1,'color':'#000000'}", "shadow.blur: must be a number from 0 to 1000000"},
        {"{'x':0,'y':0,'blur':null,'color':'#000000'}", "shadow.blur: must be a number from 0 to 1000000"},
        {"{'x':0,'y':0,'blur':0,'color':'black'}", "shadow.color: must be a color, '#RRGGBB' or '#RRGGBBAA', or a token, '$name'"},
        {"{'x':0,'y':0,'blur':0,'color':5}", "shadow.color: must be a color, '#RRGGBB' or '#RRGGBBAA', or a token, '$name'"},
    };
    for (size_t i = 0; i < sizeof bad_shadows / sizeof *bad_shadows; i++) {
        char params[256], message[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'x','props':{'shadow':%s}}]}",
                 bad_shadows[i].shadow);
        snprintf(message, sizeof message, "ops[0].props.%s", bad_shadows[i].message);
        FAIL("view.patch", params, message);
    }
    /* x and y need the parent to be a canvas, and are positions. */
    FAIL("view.set", "{'window':'main','root':{'type':'canvas','x':1}}", "root.x: needs the parent to be a canvas");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'p','node':{'type':'box','y':0}}]}",
         "ops[0].node.y: needs the parent to be a canvas");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'p','props':{'x':1000000.5}}]}",
         "ops[0].props.x: must be a number from -1000000 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'p','props':{'y':'1'}}]}",
         "ops[0].props.y: must be a number from -1000000 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'p','parent':'d'}]}",
         "ops[0].parent: must be a canvas, as the node has x or y");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'d','parent':'p'}]}",
         "ops[0].parent: must be a canvas, as the node has x or y");
    /* A failure late in a patch undoes the changes before it. */
    FAIL("view.patch",
         "{'window':'main','ops':[{'op':'set','node':'x','props':{'elevation':3,'shadow':{'x':0,'y':1,'blur':2,'color':'#000000'}}},"
         "{'op':'set','node':'p','props':{'shadow':false,'elevation':-1}},{'op':'set','node':'b','props':{'shadow':null}},"
         "{'op':'set','node':'d','props':{'shadow':{'x':0,'y':0,'blur':0}}}]}",
         "ops[3].props.shadow.color: required");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* Patches change and remove them. */
    OK("view.patch",
       "{'window':'main','ops':[{'op':'set','node':'p','props':{'elevation':null,'shadow':null,'x':null,'y':null}},"
       "{'op':'set','node':'b','props':{'shadow':{'x':0,'y':4,'blur':8,'color':'#000000'},'elevation':-3}},"
       "{'op':'set','node':'x','props':{'shadow':false}},{'op':'set','node':'d','props':{'x':5}}]}",
       "{'revision':36}");
    CHECK(!value("p", HUD_KEY_ELEVATION) && !value("p", HUD_KEY_SHADOW) && !value("p", HUD_KEY_SHADOW_X) &&
          !value("p", HUD_KEY_SHADOW_BLUR) && !value("p", HUD_KEY_X) && !value("p", HUD_KEY_Y));
    CHECK(number_is("b", HUD_KEY_SHADOW, 0x000000FF) && number_is("b", HUD_KEY_SHADOW_Y, 4) &&
          number_is("b", HUD_KEY_SHADOW_BLUR, 8) && number_is("b", HUD_KEY_ELEVATION, -3));
    CHECK(number_is("x", HUD_KEY_SHADOW, 0) && number_is("d", HUD_KEY_X, 5));
    /* Without x and y, a node may leave the canvas. */
    OK("view.patch", "{'window':'main','ops':[{'op':'move','node':'p','parent':'d'}]}", "{'revision':37}");
    CHECK(strcmp(children("d"), "p") == 0);
    end();
}

static void test_state_rules(void)
{
    begin();
    FAIL_CODE("window.open", "{'window':'main','title':'','width':1,'height':1}", -32000,
              "window.open is not allowed while waiting for hud.initialize");
    FAIL_CODE("view.set", "{}", -32000, "view.set is not allowed while waiting for hud.initialize");
    FAIL_CODE("view.patch", "{}", -32000, "view.patch is not allowed while waiting for hud.initialize");
    FAIL_CODE("window.close", "{}", -32000, "window.close is not allowed while waiting for hud.initialize");
    FAIL_CODE("state.get", "{}", -32000, "state.get is not allowed while waiting for hud.initialize");
    FAIL_CODE("window.frob", "{}", -32601, "unknown method 'window.frob'");

    /* A failed hud.initialize leaves the connection waiting. */
    FAIL("hud.initialize", "{'protocol':2,'app':{'id':'a','name':'b'}}", "protocol: only version 1 is supported");
    FAIL_CODE("state.get", "{}", -32000, "state.get is not allowed while waiting for hud.initialize");

    OK("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b'}}", "{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}");
    FAIL_CODE("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b'}}", -32000,
              "hud.initialize is not allowed while ready");
    FAIL_CODE("window.frob", "{}", -32601, "unknown method 'window.frob'");
    FAIL_CODE("", NULL, -32601, "unknown method ''");
    FAIL("state.get", "{}", "window: required");
    end();
}

static void test_initialize_errors(void)
{
    begin();
    FAIL("hud.initialize", NULL, "protocol: required");
    FAIL("hud.initialize", "{}", "protocol: required");
    FAIL("hud.initialize", "{'protocol':'1','app':{'id':'a','name':'b'}}", "protocol: only version 1 is supported");
    FAIL("hud.initialize", "{'protocol':1}", "app: required");
    FAIL("hud.initialize", "{'protocol':1,'app':[]}", "app: must be an object");
    FAIL("hud.initialize", "{'protocol':1,'app':{'name':'b'}}", "app.id: required");
    FAIL("hud.initialize", "{'protocol':1,'app':{'id':'','name':'b'}}", "app.id: must be a non-empty string");
    FAIL("hud.initialize", "{'protocol':1,'app':{'id':'a','name':3}}", "app.name: must be a non-empty string");
    FAIL("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b','icon':'x'}}", "app.icon: unknown member");
    FAIL("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b'},'extra':true}", "extra: unknown member");
    RAW("{'jsonrpc':'2.0','id':9,'method':'hud.initialize','params':[1]}",
        "{'jsonrpc':'2.0','id':9,'error':{'code':-32602,'message':'params: must be an object'}}");
    end();
}

#define INIT "{'protocol':1,'app':{'id':'a','name':'b'},"
#define INIT_REPLY(theme) "{'protocol':1,'version':'" HUD_VERSION "','theme':'" theme "'}"
#define APP_MEMBERS "'name':'app','sheet':{'imports':{'hud':'hud'},'tokens':{'brand':'#7C3AED'}," \
                    "'themes':{'dark':{'brand':'#A78BFA'}},'styles':{'card':{'background':'$hud.surface','radius':8}}}"
#define APP_SHEET "{" APP_MEMBERS "}"

/* Style sheets given in hud.initialize, and what goes wrong there. */
static void test_initialize_style(void)
{
    begin();
    FAIL("hud.initialize", INIT "'style':[]}", "style: must be an object");
    FAIL("hud.initialize", INIT "'style':{'fonts':[]}}", "style.fonts: unknown member");
    FAIL("hud.initialize", INIT "'style':{'theme':'dim'}}", "style.theme: must be 'light', 'dark' or 'system'");
    FAIL("hud.initialize", INIT "'style':{'theme':1}}", "style.theme: must be a string");
    FAIL("hud.initialize", INIT "'style':{'use':'nope'}}", "style.use: no style sheet is loaded with the name 'nope'");
    FAIL("hud.initialize", INIT "'style':{'sheets':{}}}", "style.sheets: must be an array");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'sheet':{}}]}}", "style.sheets[0].name: required");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'hudson','sheet':{}}]}}",
         "style.sheets[0].name: names starting with 'hud' are reserved for hud");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a'}]}}", "style.sheets[0].sheet: required");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'fonts':{}}}]}}",
         "style.sheets[0].sheet.fonts: unknown member");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'radius':-1}}}}]}}",
         "style.sheets[0].sheet.styles.button.radius: must be a number from 0 to 1000000");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'tab':{'selected':{'gap':1}}}}}]}}",
         "style.sheets[0].sheet.styles.tab.selected.gap: cannot be set in a state");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'tab':{'selected':[]}}}}]}}",
         "style.sheets[0].sheet.styles.tab.selected: must be an object");
    /* What a state cannot set. */
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'hover':1}}}}]}}",
         "style.sheets[0].sheet.styles.button.hover: must be an object");
    static const char *const refused[][2] = {
        {"padding", "1"}, {"gap", "1"}, {"margin", "1"}, {"size", "1"}, {"font", "'hud.mono'"}, {"extends", "'button'"},
        {"hover", "{}"}, {"pressed", "{}"}, {"disabled", "{}"}, {"focused", "{}"}, {"selected", "{}"},
    };
    for (size_t i = 0; i < sizeof refused / sizeof *refused; i++) {
        char params[256], message[128];
        snprintf(params, sizeof params,
                 INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'pressed':{'%s':%s}}}}}]}}",
                 refused[i][0], refused[i][1]);
        snprintf(message, sizeof message, "style.sheets[0].sheet.styles.button.pressed.%s: cannot be set in a state",
                 refused[i][0]);
        FAIL("hud.initialize", params, message);
    }
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'disabled':{'text':'x'}}}}}]}}",
         "style.sheets[0].sheet.styles.button.disabled.text: not a property a style can set");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'hover':{'color':null}}}}}]}}",
         "style.sheets[0].sheet.styles.button.hover.color: must not be null in a style");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'hover':{'color':'$x'}}}}}]}}",
         "style.sheets[0].sheet.styles.button.hover.color: unknown token '$x'");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'hover':{'opacity':2}}}}}]}}",
         "style.sheets[0].sheet.styles.button.hover.opacity: must be a number from 0 to 1");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'transition':1}}}}]}}",
         "style.sheets[0].sheet.styles.button.transition: not supported yet");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'text':'x'}}}}]}}",
         "style.sheets[0].sheet.styles.button.text: not a property a style can set");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'color':null}}}}]}}",
         "style.sheets[0].sheet.styles.button.color: must not be null in a style");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'button':{'color':'$x'}}}}]}}",
         "style.sheets[0].sheet.styles.button.color: unknown token '$x'");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'b':{'extends':'c'}}}}]}}",
         "style.sheets[0].sheet.styles.b.extends: extends no style of this sheet or its imports");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'styles':{'b':{'extends':'b'}}}}]}}",
         "style.sheets[0].sheet.styles.b.extends: extends itself, through the styles it extends");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'tokens':{'t':'red'}}}]}}",
         "style.sheets[0].sheet.tokens.t: must be a color, '#RRGGBB' or '#RRGGBBAA'");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'themes':{'dim':{}}}}]}}",
         "style.sheets[0].sheet.themes.dim: unknown member");
    FAIL("hud.initialize", INIT "'style':{'sheets':[{'name':'a','sheet':{'imports':{'x':'nope'}}}]}}",
         "style.sheets[0].sheet.imports.x: not a loaded style sheet");
    /* A later error undoes the sheets before it, so the call can be sent
       again. */
    FAIL("hud.initialize", INIT "'style':{'sheets':[" APP_SHEET "],'use':'app','theme':'nope'}}",
         "style.theme: must be 'light', 'dark' or 'system'");
    FAIL_CODE("view.set", "{'window':'main','root':{'type':'box'}}", -32000,
              "view.set is not allowed while waiting for hud.initialize");
    OK("hud.initialize", INIT "'style':{'sheets':[" APP_SHEET "],'use':'app','theme':'dark'}}",
       INIT_REPLY("dark"));
    OK("window.open", "{'window':'main','title':'','width':100,'height':100}", "{'revision':4}");
    OK("view.set", "{'window':'main','root':{'type':'panel','id':'p','style':'card','background':'$brand',"
                   "'children':[{'type':'text','text':'x','color':'$hud.muted'}]}}", "{'revision':10}");
    CHECK(hud_value_equal(*value("p", HUD_KEY_BACKGROUND), hud_string(HUD_STR("brand"))));
    CHECK(style_get_theme(style) == STYLE_DARK);
    end();

    begin();
    OK("hud.initialize", INIT "'style':{'theme':'system'}}", INIT_REPLY("light"));
    end();
}

/* style.set, asset.load and asset.unload of style sheets, and the properties
   that use them. */
static void test_style_messages(void)
{
    begin_main();
    OK("style.set", "{'theme':'dark'}", "{'theme':'dark'}");
    CHECK(style_get_theme(style) == STYLE_DARK);
    OK("style.set", "{}", "{'theme':'dark'}");
    CHECK(style_get_theme(style) == STYLE_DARK);
    FAIL("style.set", "{'theme':'dim'}", "theme: must be 'light', 'dark' or 'system'");
    FAIL("style.set", "{'use':'app'}", "use: no style sheet is loaded with the name 'app'");
    FAIL("style.set", "{'fonts':[]}", "fonts: unknown member");
    FAIL("style.set", "{'theme':'light','use':'app'}", "use: no style sheet is loaded with the name 'app'");
    CHECK(style_get_theme(style) == STYLE_DARK);

    /* Tokens and styles are those of the sheet in use, hud to begin with. */
    OK("view.set", "{'window':'main','root':{'type':'panel','id':'b','background':'$surface','style':'button.primary',"
                   "'border':{'width':1,'color':'$border'}}}", "{'revision':9}");
    CHECK(hud_value_equal(*value("b", HUD_KEY_BORDER_WIDTH), hud_number(1)));
    CHECK(hud_value_equal(*value("b", HUD_KEY_BORDER), hud_string(HUD_STR("border"))));
    FAIL("view.set", "{'window':'main','root':{'type':'panel','background':'$brand'}}",
         "root.background: unknown token '$brand'");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','style':'card'}}", "root.style: unknown style 'card'");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','style':3}}", "root.style: must be a non-empty string");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','border':{'width':1}}}", "root.border.color: required");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','border':{'color':'#000000'}}}",
         "root.border.width: required");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','border':{'width':1,'color':'#000000','x':1}}}",
         "root.border.x: unknown member");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','text':'x',"
                   "'border':{'width':1,'color':'#000000'}}]}}",
         "root.children[0].border: not a property of text");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'b','props':{'border':null,'style':null}}]}",
       "{'revision':12}");
    CHECK(!value("b", HUD_KEY_BORDER) && !value("b", HUD_KEY_BORDER_WIDTH) && !value("b", HUD_KEY_STYLE));

    /* A sheet is loaded, used, replaced and unloaded. */
    OK("asset.load", "{'type':'style'," APP_MEMBERS "}", "{}");
    OK("style.set", "{'use':'app','theme':'light'}", "{'theme':'light'}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'b','props':{'style':'card','background':'$brand'}}]}",
       "{'revision':14}");
    FAIL("asset.unload", "{'type':'style','name':'app'}", "name: the sheet is in use");
    OK("asset.load", "{'type':'style','name':'lib','sheet':{'tokens':{'x':'#000000'}}}", "{}");
    OK("asset.load", "{'type':'style','name':'user','sheet':{'imports':{'lib':'lib'}}}", "{}");
    FAIL("asset.unload", "{'type':'style','name':'lib'}", "name: the sheet is imported by another");
    FAIL("asset.load", "{'type':'style','name':'lib','sheet':{'imports':{'u':'user'}}}",
         "sheet.imports.u: would make imports circular");
    OK("asset.unload", "{'type':'style','name':'user'}", "{}");
    OK("asset.unload", "{'type':'style','name':'lib'}", "{}");
    FAIL("asset.unload", "{'type':'style','name':'lib'}", "name: no style sheet of this name is loaded");
    FAIL("asset.unload", "{'type':'style','name':'hud'}", "name: names starting with 'hud' are reserved for hud");
    FAIL("asset.load", "{'type':'style','name':'hud','sheet':{}}",
         "name: names starting with 'hud' are reserved for hud");
    FAIL("asset.load", "{'type':'style','name':'x'}", "sheet: required");
    FAIL("asset.load", "{'type':'style','name':'x','sheet':{},'path':'/x'}", "path: unknown member");
    FAIL("asset.load", "{'type':'style','name':'x','sheet':{'styles':{'s':{'size':'big'}}}}",
         "sheet.styles.s.size: must be a number from 0 to 1000000");
    FAIL("asset.unload", "{'type':'style'}", "name: required");

    /* A sheet with states, which style shows for the node's state. b's style
       and token are not in it, so count as not set. */
    OK("asset.load", "{'type':'style','name':'states','sheet':{'tokens':{'h':'#112233'},'styles':{'button':{"
                     "'background':'#000000','hover':{'background':'$h','opacity':0.9},"
                     "'pressed':{'border':{'width':2,'color':'#445566'}},'disabled':{'opacity':0.5}}}}}",
       "{}");
    OK("style.set", "{'use':'states'}", "{'theme':'light'}");
    static const hud_property properties[] = {{HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
                                              {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER}};
    static const hud_type button = {.id = 0x200, .name = HUD_STR("button"), .properties = properties,
                                    .property_count = 2};
    hud_handle b = node("main", "b");
    CHECK(style_get(style, store, &button, b, HUD_KEY_BACKGROUND).as.number == 0x000000FF);
    store_set(store, b, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_HOVERED));
    CHECK(style_get(style, store, &button, b, HUD_KEY_BACKGROUND).as.number == 0x112233FF);
    CHECK(style_get(style, store, &button, b, HUD_KEY_OPACITY).as.number == 0.9);
    store_set(store, b, HUD_KEY_WIDGET_STATE, hud_number(WIDGET_PRESSED));
    CHECK(style_get(style, store, &button, b, HUD_KEY_BACKGROUND).as.number == 0x112233FF);
    CHECK(style_get(style, store, &button, b, HUD_KEY_BORDER_WIDTH).as.number == 2);
    store_set(store, b, HUD_KEY_DISABLED, hud_bool(true));
    CHECK(style_get(style, store, &button, b, HUD_KEY_OPACITY).as.number == 0.5);
    CHECK(style_get(style, store, &button, b, HUD_KEY_BACKGROUND).as.number == 0x000000FF);
    CHECK(!session_asset_pending(session, &(session_asset){0}));
    end();
}

static void test_window(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_main();
    OK("state.get", "{'window':'main'}", "{'revision':4,'window':{'width':480,'height':320},'context':{'active':false,'focus':null,'pointer':null}}");
    CHECK(hud_value_equal(*store_get(store, window("main"), HUD_KEY_TITLE), hud_string(HUD_STR("Main"))));

    FAIL("window.open", "{'window':'main','title':'','width':1,'height':1}", "window: 'main' is already open");
    FAIL("window.open", "{'window':'','title':'','width':1,'height':1}", "window: must be a non-empty string");
    FAIL("window.open", "{'window':'x','width':1,'height':1}", "title: required");
    FAIL("window.open", "{'window':'x','title':1,'width':1,'height':1}", "title: must be a string");
    FAIL("window.open", "{'window':'x','title':'','width':0,'height':1}", "width: must be a number above 0, up to 1000000");
    FAIL("window.open", "{'window':'x','title':'','width':1,'height':-5}", "height: must be a number above 0, up to 1000000");
    FAIL("window.open", "{'window':'x','title':'','width':1000001,'height':1}", "width: must be a number above 0, up to 1000000");
    FAIL("window.open", "{'window':'x','title':'','width':1,'height':1e300}", "height: must be a number above 0, up to 1000000");
    FAIL("window.open", "{'window':'x','title':'','width':1}", "height: required");
    FAIL("window.open", "{'window':'x','title':'','width':1,'height':1,'x':0}", "x: unknown member");
    CHECK(!store_exists(store, window("x")));

    /* An empty title is allowed. */
    OK("window.open", "{'window':'x','title':'','width':1.5,'height':1}", "{'revision':4}");
    CHECK(hud_value_equal(*store_get(store, window("x"), HUD_KEY_WIDTH), hud_number(1.5)));

    snapshot("main", before);
    FAIL("window.close", "{'window':'nope'}", "window: unknown window 'nope'");
    FAIL("window.close", "{}", "window: required");
    FAIL("window.close", "{'window':'main','x':1}", "x: unknown member");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    OK("window.close", "{'window':'x'}", "{}");
    CHECK(!store_exists(store, window("x")));
    FAIL("view.set", "{'window':'x','root':{'type':'row'}}", "window: unknown window 'x'");
    FAIL("state.get", "{'window':'x'}", "window: unknown window 'x'");

    /* A closed name can be opened again. */
    OK("window.open", "{'window':'x','title':'','width':1,'height':1}", "{'revision':4}");

    /* Padding is optional, and kept only when given. */
    CHECK(!store_get(store, window("x"), HUD_KEY_PADDING));
    FAIL("window.open", "{'window':'p','title':'','width':1,'height':1,'padding':-1}",
         "padding: must be a number from 0 to 1000000");
    FAIL("window.open", "{'window':'p','title':'','width':1,'height':1,'padding':'1'}",
         "padding: must be a number from 0 to 1000000");
    FAIL("window.open", "{'window':'p','title':'','width':1,'height':1,'padding':1000001}",
         "padding: must be a number from 0 to 1000000");
    CHECK(!store_exists(store, window("p")));
    OK("window.open", "{'window':'p','title':'','width':1,'height':1,'padding':0}", "{'revision':5}");
    CHECK(hud_value_equal(*store_get(store, window("p"), HUD_KEY_PADDING), hud_number(0)));
    OK("window.open", "{'window':'q','title':'','width':1,'height':1,'padding':24.5}", "{'revision':5}");
    CHECK(hud_value_equal(*store_get(store, window("q"), HUD_KEY_PADDING), hud_number(24.5)));
    end();
}

/* Architecture 7.6: a window without a title bar, the parts that move it,
   and its buttons. */
static void test_title_bar(void)
{
    begin_main();
    /* Kept only when false. */
    CHECK(!store_get(store, window("main"), HUD_KEY_TITLE_BAR));
    OK("window.open", "{'window':'a','title':'','width':1,'height':1,'title_bar':true}", "{'revision':4}");
    CHECK(!store_get(store, window("a"), HUD_KEY_TITLE_BAR));
    OK("window.open", "{'window':'b','title':'','width':1,'height':1,'title_bar':false}", "{'revision':5}");
    CHECK(hud_value_equal(*store_get(store, window("b"), HUD_KEY_TITLE_BAR), hud_bool(false)));
    FAIL("window.open", "{'window':'c','title':'','width':1,'height':1,'title_bar':0}", "title_bar: must be true or false");
    FAIL("window.open", "{'window':'c','title':'','width':1,'height':1,'title_bar':'no'}",
         "title_bar: must be true or false");
    FAIL("window.open", "{'window':'c','title':'','width':1,'height':1,'title_bar':null}",
         "title_bar: must be true or false");
    CHECK(!store_exists(store, window("c")));

    /* drag_window on every surface but a button, which is a widget, and on a heading. */
    OK("view.set",
       "{'window':'main','root':{'type':'dock','id':'d','drag_window':true,'children':["
       "{'type':'panel','id':'p','area':'top','drag_window':false,'children':["
       "{'type':'heading','id':'h','text':'T','drag_window':true},{'type':'box','id':'x','drag_window':true},"
       "{'type':'window_buttons','id':'w','color':'#FFFFFF'}]}]}}",
       "{'revision':16}");
    CHECK(value("d", HUD_KEY_DRAG_WINDOW)->as.boolean && !value("p", HUD_KEY_DRAG_WINDOW)->as.boolean);
    CHECK(value("h", HUD_KEY_DRAG_WINDOW)->as.boolean && value("x", HUD_KEY_DRAG_WINDOW)->as.boolean);
    CHECK(store_type(store, node("main", "w")) == 0x201 && value("w", HUD_KEY_COLOR)->as.number == (double)0xFFFFFFFF);
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'h','props':{'drag_window':null}}]}",
       "{'revision':17}");
    CHECK(!value("h", HUD_KEY_DRAG_WINDOW));
    FAIL("view.set", "{'window':'main','root':{'type':'row','drag_window':true}}",
         "root.drag_window: not a property of row");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','drag_window':true}]}}",
         "root.children[0].drag_window: not a property of button");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'text','drag_window':true}]}}",
         "root.children[0].drag_window: not a property of text");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'window_buttons','drag_window':true}]}}",
         "root.children[0].drag_window: not a property of window_buttons");
    FAIL("view.set", "{'window':'main','root':{'type':'panel','drag_window':1}}", "root.drag_window: must be true or false");

    /* window_buttons has a color and nothing else. */
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'window_buttons','background':'#FFFFFF'}]}}",
         "root.children[0].background: not a property of window_buttons");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'window_buttons','children':[]}]}}",
         "root.children[0].children: window_buttons cannot have children");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'window_buttons','id':'q','on':['click']}]}}",
         "root.children[0].on[0]: window_buttons has no event 'click'");
    FAIL("view.set", "{'window':'main','root':{'type':'window_buttons'}}", "root.type: must be a layout, not 'window_buttons'");
    end();
}

/* Architecture 7.5: a transparent window, which has no title bar. */
static void test_transparent(void)
{
    begin_main();
    /* Kept only when true. */
    CHECK(!store_get(store, window("main"), HUD_KEY_TRANSPARENT));
    OK("window.open", "{'window':'a','title':'','width':1,'height':1,'transparent':false}", "{'revision':4}");
    CHECK(!store_get(store, window("a"), HUD_KEY_TRANSPARENT) && !store_get(store, window("a"), HUD_KEY_TITLE_BAR));
    /* Without a title bar unless asked, and it cannot have one. */
    OK("window.open", "{'window':'b','title':'','width':1,'height':1,'transparent':true}", "{'revision':6}");
    CHECK(hud_value_equal(*store_get(store, window("b"), HUD_KEY_TRANSPARENT), hud_bool(true)));
    CHECK(hud_value_equal(*store_get(store, window("b"), HUD_KEY_TITLE_BAR), hud_bool(false)));
    OK("window.open", "{'window':'c','title':'','width':1,'height':1,'transparent':true,'title_bar':false}",
       "{'revision':6}");
    CHECK(store_get(store, window("c"), HUD_KEY_TRANSPARENT) && store_get(store, window("c"), HUD_KEY_TITLE_BAR));
    FAIL("window.open", "{'window':'d','title':'','width':1,'height':1,'transparent':true,'title_bar':true}",
         "title_bar: must be false for a transparent window");
    FAIL("window.open", "{'window':'d','title':'','width':1,'height':1,'transparent':1}",
         "transparent: must be true or false");
    FAIL("window.open", "{'window':'d','title':'','width':1,'height':1,'transparent':null}",
         "transparent: must be true or false");
    CHECK(!store_exists(store, window("d")));
    end();
}

static void test_view_set(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_view();
    CHECK(strcmp(children("col"), "r1,r2,b") == 0);

    /* Replacing the view. */
    OK("view.set",
       "{'window':'main','root':{'type':'panel','id':'p','background':'#AABBCC','radius':4,'grow':1,"
       "'children':[{'type':'button','id':'b','disabled':false,'on':['click','click']}]}}",
       "{'revision':16}");
    CHECK(!store_exists(store, node("main", "col")));
    CHECK(strcmp(children("p"), "b") == 0);
    CHECK(value("p", HUD_KEY_BACKGROUND)->as.number == (double)0xAABBCCFF);
    CHECK(hud_value_equal(*value("b", HUD_KEY_DISABLED), hud_bool(false)));

    /* Colours in either case, with and without alpha. null sets nothing. */
    OK("view.set",
       "{'window':'main','root':{'type':'row','children':[{'type':'box','id':'a','background':'#aabbcc80'},"
       "{'type':'box','id':'c','background':'#00000000','radius':null}]}}",
       "{'revision':22}");
    CHECK(value("a", HUD_KEY_BACKGROUND)->as.number == (double)0xAABBCC80);
    CHECK(value("c", HUD_KEY_BACKGROUND)->as.number == 0);
    CHECK(!value("c", HUD_KEY_RADIUS));

    snapshot("main", before);
    FAIL("view.set", "{'window':'main'}", "root: required");
    FAIL("view.set", "{'window':'main','root':[]}", "root: must be an object");
    FAIL("view.set", "{'window':'main','root':{}}", "root.type: required");
    FAIL("view.set", "{'window':'main','root':{'type':5}}", "root.type: must be a string");
    FAIL("view.set", "{'window':'main','root':{'type':'button'}}", "root.type: must be a layout, not 'button'");
    FAIL("view.set", "{'window':'main','root':{'type':'box'}}", "root.type: must be a layout, not 'box'");
    FAIL("view.set", "{'window':'main','root':{'type':'colunm'}}", "root.type: unknown type 'colunm'");
    FAIL("view.set", "{'window':'main','root':{'type':'row','id':''}}", "root.id: must be a non-empty string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','colour':'#000000'}}",
         "root.colour: not a property of row");
    FAIL("view.set", "{'window':'main','root':{'type':'row','padding':-1}}",
         "root.padding: must be a number from 0 to 1000000");
    FAIL("view.set", "{'window':'main','root':{'type':'row','padding':'1'}}",
         "root.padding: must be a number from 0 to 1000000");
    FAIL("view.set", "{'window':'main','root':{'type':'row','id':'r','on':['click']}}", "root.on[0]: row has no event 'click'");
    FAIL("view.set", "{'window':'main','root':{'type':'row','on':['click']}}", "root.on: needs the node to have an id");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':{}}}", "root.children: must be an array");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[1]}}", "root.children[0]: must be an object");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'row'},{'type':'colunm'}]}}",
         "root.children[1].type: unknown type 'colunm'");
    FAIL("view.set",
         "{'window':'main','root':{'type':'row','children':[{'type':'row'},{'type':'column','padding':true}]}}",
         "root.children[1].padding: must be a number from 0 to 1000000");
    FAIL("view.set",
         "{'window':'main','root':{'type':'row','children':[{'type':'row','children':[{'type':'box','children':[]}]}]}}",
         "root.children[0].children[0].children: box cannot have children");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','on':'click'}]}}",
         "root.children[0].on: must be an array");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','id':'b','on':['click',1]}]}}",
         "root.children[0].on[1]: must be a string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','id':'b','on':['hover']}]}}",
         "root.children[0].on[0]: button has no event 'hover'");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','disabled':1}]}}",
         "root.children[0].disabled: must be true or false");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'box','id':'a'},{'type':'box','id':'a'}]}}",
         "root.children[1].id: 'a' is already used in this window");
    FAIL("view.set", "{'window':'main','root':{'type':'row','id':'a','children':[{'type':'box','id':'a'}]}}",
         "root.children[0].id: 'a' is already used in this window");
    static const char *const bad_colors[] = {"'#abc'", "'aabbcc'", "'#aabbc'", "'#aabbccd'", "'#gg0000'", "'#aabbcc0g'", "1"};
    for (size_t i = 0; i < sizeof bad_colors / sizeof *bad_colors; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','root':{'type':'panel','background':%s}}", bad_colors[i]);
        FAIL("view.set", params, "root.background: must be a color, '#RRGGBB' or '#RRGGBBAA', or a token, '$name'");
    }
    FAIL("view.set", "{'window':'main','root':{'type':'row'},'x':1}", "x: unknown member");
    FAIL("view.set", "{'root':{'type':'row'}}", "window: required");

    /* None of the failures changed the view. */
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    end();
}

static void test_patch(void)
{
    begin_view();
    OK("view.patch", "{'window':'main','ops':[]}", "{'revision':8}");

    /* insert without and with before */
    OK("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1','node':{'type':'box','id':'x'}}]}",
       "{'revision':9}");
    OK("view.patch",
       "{'window':'main','ops':[{'op':'insert','parent':'r1','before':'x','node':{'type':'box','id':'y'}}]}",
       "{'revision':10}");
    CHECK(strcmp(children("r1"), "y,x") == 0);

    /* move without and with before */
    OK("view.patch", "{'window':'main','ops':[{'op':'move','node':'x','parent':'r2'}]}", "{'revision':11}");
    OK("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'r2','before':'x'}]}",
       "{'revision':12}");
    CHECK(strcmp(children("r1"), "y") == 0);
    CHECK(strcmp(children("r2"), "b,x") == 0);
    CHECK(strcmp(children("col"), "r1,r2") == 0);

    /* Later ops see the effects of earlier ones. */
    OK("view.patch",
       "{'window':'main','ops':["
       "{'op':'insert','parent':'r1','node':{'type':'box','id':'z'}},"
       "{'op':'set','node':'z','props':{'background':'#000000'}},"
       "{'op':'move','node':'z','parent':'r2','before':'x'},"
       "{'op':'insert','parent':'r1','before':'y','node':{'type':'box','id':'w'}}]}",
       "{'revision':16}");
    CHECK(strcmp(children("r1"), "w,y") == 0);
    CHECK(strcmp(children("r2"), "b,z,x") == 0);
    CHECK(value("z", HUD_KEY_BACKGROUND)->as.number == (double)0x000000FF);

    /* set, and null restores the default. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'r2','props':{'padding':0,'gap':3}}]}",
       "{'revision':18}");
    CHECK(hud_value_equal(*value("r2", HUD_KEY_PADDING), hud_number(0)));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'r2','props':{'padding':null}}]}",
       "{'revision':19}");
    CHECK(!value("r2", HUD_KEY_PADDING));
    CHECK(hud_value_equal(*value("r2", HUD_KEY_GAP), hud_number(3)));

    /* remove takes everything below, so its IDs are free again. */
    OK("view.patch", "{'window':'main','ops':[{'op':'remove','node':'r1'}]}", "{'revision':20}");
    CHECK(!store_exists(store, node("main", "y")));
    OK("view.patch",
       "{'window':'main','ops':[{'op':'insert','parent':'r2','node':{'type':'row','id':'y','children':[{'type':'box','id':'w'}]}},"
       "{'op':'remove','node':'w'},{'op':'insert','parent':'y','node':{'type':'box','id':'w'}}]}",
       "{'revision':24}");
    CHECK(strcmp(children("r2"), "b,z,x,y") == 0);
    CHECK(strcmp(children("y"), "w") == 0);
    end();
}

static void test_patch_errors(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];

    begin_view();
    OK("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1','node':{'type':'row','id':'inner'}}]}",
       "{'revision':9}");
    snapshot("main", before);

    FAIL("view.patch", "{'window':'nope','ops':[]}", "window: unknown window 'nope'");
    FAIL("view.patch", "{'window':'main'}", "ops: required");
    FAIL("view.patch", "{'window':'main','ops':{}}", "ops: must be an array");
    FAIL("view.patch", "{'window':'main','ops':[1]}", "ops[0]: must be an object");
    FAIL("view.patch", "{'window':'main','ops':[{}]}", "ops[0].op: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'frob'}]}", "ops[0].op: unknown operation 'frob'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'remove','node':'b','extra':1}]}", "ops[0].extra: unknown member");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'remove','node':'b','props':{}}]}", "ops[0].props: unknown member");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'remove'}]}", "ops[0].node: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'remove','node':''}]}", "ops[0].node: must be a non-empty string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'remove','node':'nope'}]}", "ops[0].node: unknown node 'nope'");

    /* set */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'b'}]}", "ops[0].props: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'b','props':[]}]}", "ops[0].props: must be an object");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'nope','props':{}}]}", "ops[0].node: unknown node 'nope'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'b','props':{'colour':1}}]}",
         "ops[0].props.colour: not a property of box");
    static const char *const not_props[] = {"type", "id", "on", "children"};
    for (size_t i = 0; i < 4; i++) {
        char params[256], message[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'b','props':{'%s':'x'}}]}", not_props[i]);
        snprintf(message, sizeof message, "ops[0].props.%s: not a property of box", not_props[i]);
        FAIL("view.patch", params, message);
    }
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'b','props':{'radius':-1}}]}",
         "ops[0].props.radius: must be a number from 0 to 1000000");

    /* insert */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','node':{'type':'box'}}]}", "ops[0].parent: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'main','node':{'type':'box'}}]}",
         "ops[0].parent: unknown node 'main'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1'}]}", "ops[0].node: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'b','node':{'type':'box'}}]}",
         "ops[0].parent: box cannot have children");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1','before':'b','node':{'type':'box'}}]}",
         "ops[0].before: not a child of the parent");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1','before':'nope','node':{'type':'box'}}]}",
         "ops[0].before: unknown node 'nope'");
    FAIL("view.patch",
         "{'window':'main','ops':[{'op':'insert','parent':'r1','node':{'type':'box'}},"
         "{'op':'insert','parent':'r1','node':{'type':'colunm'}}]}",
         "ops[1].node.type: unknown type 'colunm'");
    FAIL("view.patch",
         "{'window':'main','ops':[{'op':'insert','parent':'r1','node':{'type':'box'}},"
         "{'op':'insert','parent':'r2','node':{'type':'row','children':[{'type':'row'},{'type':'row','gap':'x'}]}}]}",
         "ops[1].node.children[1].gap: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'r1','node':{'type':'box','id':'b'}}]}",
         "ops[0].node.id: 'b' is already used in this window");

    /* move */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'r1'}]}", "ops[0].parent: required");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'r1','parent':'r1'}]}",
         "ops[0].parent: cannot move a node inside itself");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'r1','parent':'inner'}]}",
         "ops[0].parent: cannot move a node inside itself");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'col','parent':'r2'}]}",
         "ops[0].parent: cannot move a node inside itself");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'r1','before':'b'}]}",
         "ops[0].before: cannot be the node being moved");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'col','before':'b'}]}",
         "ops[0].before: cannot be the node being moved");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'r2','before':'inner'}]}",
         "ops[0].before: not a child of the parent");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'r2','parent':'b'}]}",
         "ops[0].parent: box cannot have children");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'r1','node2':1}]}",
         "ops[0].node2: unknown member");

    /* A patch whose last op fails changes nothing, including the revision. */
    FAIL("view.patch",
         "{'window':'main','ops':["
         "{'op':'set','node':'b','props':{'background':'#111111','radius':2}},"
         "{'op':'insert','parent':'r2','node':{'type':'box','id':'q'}},"
         "{'op':'remove','node':'inner'},"
         "{'op':'move','node':'b','parent':'r1'},"
         "{'op':'set','node':'col','props':{'padding':null}},"
         "{'op':'set','node':'q','props':{'radius':'big'}}]}",
         "ops[5].props.radius: must be a number from 0 to 1000000");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    OK("state.get", "{'window':'main'}", "{'revision':9,'window':{'width':480,'height':320},'context':{'active':false,'focus':null,'pointer':null}}");

    /* A failed view.set keeps the old view. */
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'box','id':'b'},{'type':'nope'}]}}",
         "root.children[1].type: unknown type 'nope'");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    end();
}

static void test_state_get(void)
{
    begin_main();
    OK("state.get", "{'window':'main'}", "{'revision':4,'window':{'width':480,'height':320},'context':{'active':false,'focus':null,'pointer':null}}");
    OK("state.get", "{'window':'main','since':0}", "{'revision':4,'window':{'width':480,'height':320}}");
    OK("state.get", "{'window':'main','since':2}", "{'revision':4,'window':{'width':480,'height':320}}");
    OK("state.get", "{'window':'main','since':3}", "{'revision':4,'window':{'height':320}}");
    OK("state.get", "{'window':'main','since':4}", "{'revision':4,'window':{}}");
    OK("state.get", "{'window':'main','since':1000}", "{'revision':4,'window':{}}");

    /* Other changes raise the revision but not the window's values. */
    OK("view.set", "{'window':'main','root':{'type':'row'}}", "{'revision':5}");
    OK("state.get", "{'window':'main','since':4}", "{'revision':5,'window':{}}");

    FAIL("state.get", "{'window':'main','since':-1}", "since: must be a whole number, zero or more");
    FAIL("state.get", "{'window':'main','since':1.5}", "since: must be a whole number, zero or more");
    FAIL("state.get", "{'window':'main','since':'1'}", "since: must be a whole number, zero or more");
    FAIL("state.get", "{'window':'main','since':1e300}", "since: must be a whole number, zero or more");
    FAIL("state.get", "{'window':'main','nodes':[]}", "nodes: unknown member");
    FAIL("state.get", "{}", "window: required");
    end();
}

/* Sends a window.snapshot request, which waits for its picture, then checks
   what it asks for and the reply once given the bytes "PNG". */
static void snapshot_ok(int at, const char *params, const char *window_name, int width, int height,
                        float scale, const char *result)
{
    session_snapshot shot;
    next_id++;
    request("window.snapshot", params);
    check(at, sent, "");
    CHECK(session_snapshot_pending(session, &shot));
    CHECK(hud_handle_equal(shot.window, window(window_name)));
    CHECK(shot.width == width && shot.height == height && shot.scale == scale);

    hud_str reply = session_snapshot_reply(session, (const uint8_t *)"PNG", 3);
    snprintf(want, sizeof want, "{'jsonrpc':'2.0','id':%d,'result':%s}\n", next_id, result);
    unquote(want);
    if (!hud_str_equal(reply, (hud_str){want, strlen(want)})) {
        fprintf(stderr, "test_session.c:%d:\n  want: %s  got:  %.*s\n", at, want, (int)reply.len, reply.data);
        exit(1);
    }
    CHECK(!session_snapshot_pending(session, &shot));
    CHECK(session_snapshot_reply(session, (const uint8_t *)"PNG", 3).len == 0);
}

#define SNAPSHOT_OK(params, window_name, width, height, scale, result) \
    snapshot_ok(__LINE__, params, window_name, width, height, scale, result)

static void test_window_snapshot(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    session_snapshot shot;

    begin();
    FAIL_CODE("window.snapshot", "{'window':'main'}", -32000,
              "window.snapshot is not allowed while waiting for hud.initialize");
    CHECK(!session_snapshot_pending(session, &shot));
    end();

    /* "PNG" is UE5H in base64. */
    begin_view();
    snapshot("main", before);
    SNAPSHOT_OK("{'window':'main'}", "main", 480, 320, 1, "{'revision':8,'width':480,'height':320,'png':'UE5H'}");
    SNAPSHOT_OK("{'window':'main','scale':1.5}", "main", 720, 480, 1.5f,
                "{'revision':8,'width':720,'height':480,'png':'UE5H'}");
    SNAPSHOT_OK("{'window':'main','scale':0.5}", "main", 240, 160, 0.5f,
                "{'revision':8,'width':240,'height':160,'png':'UE5H'}");
    SNAPSHOT_OK("{'window':'main','scale':4}", "main", 1920, 1280, 4,
                "{'revision':8,'width':1920,'height':1280,'png':'UE5H'}");

    /* Failures. */
    FAIL("window.snapshot", "{'window':'nope'}", "window: unknown window 'nope'");
    FAIL("window.snapshot", "{}", "window: required");
    FAIL("window.snapshot", NULL, "window: required");
    FAIL("window.snapshot", "{'window':'main','size':2}", "size: unknown member");
    FAIL("window.snapshot", "{'window':'main','scale':0.4}", "scale: must be a number from 0.5 to 4");
    FAIL("window.snapshot", "{'window':'main','scale':4.5}", "scale: must be a number from 0.5 to 4");
    FAIL("window.snapshot", "{'window':'main','scale':'2'}", "scale: must be a number from 0.5 to 4");
    FAIL("window.snapshot", "{'window':'main','scale':null}", "scale: must be a number from 0.5 to 4");
    CHECK(!session_snapshot_pending(session, &shot));

    /* It changes nothing. */
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    OK("state.get", "{'window':'main','since':7}", "{'revision':8,'window':{}}");

    /* Without an id it is checked, but nothing waits. */
    RAW("{'jsonrpc':'2.0','method':'window.snapshot','params':{'window':'main'}}", "");
    CHECK(!session_snapshot_pending(session, &shot));
    RAW("{'jsonrpc':'2.0','method':'window.snapshot','params':{'window':'nope'}}", "");

    /* A request straight after one that was never answered gets its own reply. */
    next_id++;
    request("window.snapshot", "{'window':'main'}");
    check(__LINE__, sent, "");
    CHECK(session_snapshot_pending(session, &shot));
    OK("state.get", "{'window':'main','since':8}", "{'revision':8,'window':{}}");
    CHECK(!session_snapshot_pending(session, &shot));
    CHECK(session_snapshot_reply(session, (const uint8_t *)"PNG", 3).len == 0);
    end();
}

static void test_snapshot_sizes(void)
{
    session_snapshot shot;

    begin_main();
    /* Two windows; sizes are rounded, and at least 1 pixel. */
    OK("window.open", "{'window':'small','title':'','width':0.2,'height':2.5}", "{'revision':4}");
    SNAPSHOT_OK("{'window':'small'}", "small", 1, 3, 1, "{'revision':4,'width':1,'height':3,'png':'UE5H'}");
    SNAPSHOT_OK("{'window':'small','scale':1.25}", "small", 1, 3, 1.25f,
                "{'revision':4,'width':1,'height':3,'png':'UE5H'}");
    SNAPSHOT_OK("{'window':'main','scale':1.25}", "main", 600, 400, 1.25f,
                "{'revision':4,'width':600,'height':400,'png':'UE5H'}");

    /* The largest allowed, then too big, by size or by scale. */
    OK("window.open", "{'window':'wide','title':'','width':8192,'height':4096}", "{'revision':4}");
    SNAPSHOT_OK("{'window':'wide'}", "wide", 8192, 4096, 1, "{'revision':4,'width':8192,'height':4096,'png':'UE5H'}");
    OK("window.open", "{'window':'over','title':'','width':8192.5,'height':1}", "{'revision':4}");
    OK("window.open", "{'window':'tall','title':'','width':1,'height':1000000}", "{'revision':4}");
    FAIL("window.snapshot", "{'window':'wide','scale':2}", "window: would be over 8192 pixels on a side at this scale");
    FAIL("window.snapshot", "{'window':'over'}", "window: would be over 8192 pixels on a side at this scale");
    FAIL("window.snapshot", "{'window':'tall','scale':4}", "window: would be over 8192 pixels on a side at this scale");
    SNAPSHOT_OK("{'window':'over','scale':0.5}", "over", 4096, 1, 0.5f, "{'revision':4,'width':4096,'height':1,'png':'UE5H'}");
    CHECK(!session_snapshot_pending(session, &shot));
    end();
}

static void test_notifications(void)
{
    begin();
    /* Before hud.initialize, a failing notification has no reply. */
    RAW("{'jsonrpc':'2.0','method':'view.set','params':{}}", "");
    RAW("{'jsonrpc':'2.0','method':'hud.initialize','params':{'protocol':1,'app':{'id':'a','name':'b'}}}", "");
    RAW("{'jsonrpc':'2.0','method':'window.open','params':{'window':'main','title':'','width':10,'height':10}}", "");
    CHECK(store_exists(store, window("main")));

    /* Failures without an id are logged, not answered. */
    RAW("{'jsonrpc':'2.0','method':'window.open','params':{'window':'main','title':'','width':10,'height':10}}", "");
    RAW("{'jsonrpc':'2.0','method':'view.set','params':{'window':'main','root':{'type':'nope'}}}", "");
    RAW("{'jsonrpc':'2.0','method':'no.such','params':{}}", "");
    RAW("{'jsonrpc':'2.0','method':'view.set','params':[]}", "");
    CHECK(!store_exists(store, store_first_child(store, window("main"))));

    /* Parse errors and invalid requests are answered with a null id. */
    RAW("{'jsonrpc':'2.0','method'", "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}");
    RAW("", "{'jsonrpc':'2.0','id':null,'error':{'code':-32700,'message':'not valid JSON'}}");
    RAW("{'jsonrpc':'2.0'}",
        "{'jsonrpc':'2.0','id':null,'error':{'code':-32600,'message':'not a valid JSON-RPC 2.0 request'}}");
    RAW("[{'jsonrpc':'2.0','id':1,'method':'state.get'}]",
        "{'jsonrpc':'2.0','id':null,'error':{'code':-32600,'message':'not a valid JSON-RPC 2.0 request'}}");
    RAW("{'jsonrpc':'2.0','id':[],'method':'state.get'}",
        "{'jsonrpc':'2.0','id':null,'error':{'code':-32600,'message':'not a valid JSON-RPC 2.0 request'}}");
    /* An invalid request with a usable id is answered with it. */
    RAW("{'jsonrpc':'1.0','id':'abc','method':'state.get'}",
        "{'jsonrpc':'2.0','id':'abc','error':{'code':-32600,'message':'not a valid JSON-RPC 2.0 request'}}");
    /* String ids work like numbers. */
    RAW("{'jsonrpc':'2.0','id':'r1','method':'window.close','params':{'window':'main'}}",
        "{'jsonrpc':'2.0','id':'r1','result':{}}");
    end();
}

static void test_windows_share_ids(void)
{
    begin_main();
    OK("window.open", "{'window':'other','title':'Other','width':100,'height':50}", "{'revision':4}");
    const char *view = "{'type':'row','id':'r','children':[{'type':'box','id':'main'},{'type':'box','id':'other'}]}";
    char params[512];
    snprintf(params, sizeof params, "{'window':'main','root':%s}", view);
    OK("view.set", params, "{'revision':7}");
    snprintf(params, sizeof params, "{'window':'other','root':%s}", view);
    OK("view.set", params, "{'revision':7}");

    OK("view.patch", "{'window':'other','ops':[{'op':'set','node':'main','props':{'radius':3}}]}", "{'revision':8}");
    CHECK(hud_value_equal(*store_get(store, node("other", "main"), HUD_KEY_RADIUS), hud_number(3)));
    CHECK(!store_get(store, node("main", "main"), HUD_KEY_RADIUS));
    OK("state.get", "{'window':'other'}", "{'revision':8,'window':{'width':100,'height':50},'context':{'active':false,'focus':null,'pointer':null}}");
    OK("state.get", "{'window':'main'}", "{'revision':7,'window':{'width':480,'height':320},'context':{'active':false,'focus':null,'pointer':null}}");

    /* A node may not be moved to another window: its parent is looked up in this one. */
    OK("view.patch", "{'window':'main','ops':[{'op':'remove','node':'other'}]}", "{'revision':8}");
    CHECK(store_exists(store, node("other", "other")));
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'main','parent':'x'}]}",
         "ops[0].parent: unknown node 'x'");

    OK("window.close", "{'window':'main'}", "{}");
    CHECK(store_exists(store, node("other", "r")));
    end();
}

static void test_hostile_text(void)
{
    char params[4096], message[1024], name[512];

    begin_main();

    /* Long text is cut, with ... to show it. */
    memset(name, 'a', 200);
    name[200] = 0;
    snprintf(params, sizeof params, "{'window':'main','root':{'type':'%s'}}", name);
    snprintf(message, sizeof message, "root.type: unknown type '%.64s...'", name);
    FAIL("view.set", params, message);

    /* Exactly 64 bytes is not cut. */
    name[64] = 0;
    snprintf(params, sizeof params, "{'window':'%s'}", name);
    snprintf(message, sizeof message, "window: unknown window '%s'", name);
    FAIL("state.get", params, message);

    /* A two-byte character at the limit is left out whole. */
    memset(name, 'a', 63);
    memcpy(name + 63, "\xC3\xA9tail", 7);
    snprintf(params, sizeof params, "{'window':'%s'}", name);
    snprintf(message, sizeof message, "window: unknown window '%.63s...'", name);
    FAIL("state.get", params, message);

    /* One that just fits is kept. */
    memset(name, 'a', 62);
    memcpy(name + 62, "\xC3\xA9", 3);
    snprintf(params, sizeof params, "{'window':'%s'}", name);
    snprintf(message, sizeof message, "window: unknown window '%s'", name);
    FAIL("state.get", params, message);

    /* A four-byte character across the limit. */
    memset(name, 'a', 62);
    memcpy(name + 62, "\xF0\x9F\x98\x80", 5);
    snprintf(params, sizeof params, "{'window':'%s'}", name);
    snprintf(message, sizeof message, "window: unknown window '%.62s...'", name);
    FAIL("state.get", params, message);

    /* NUL and other control characters become ?. */
    FAIL("view.set", "{'window':'main','root':{'type':'a\\u0000b\\nc'}}", "root.type: unknown type 'a?b?c'");
    FAIL("state.get", "{'window':'main','x\\u0000y':1}", "x?y: unknown member");
    FAIL_CODE("a\\u0000b", "{}", -32601, "unknown method 'a?b'");

    /* Quotes and backslashes in host text are escaped in the reply. */
    FAIL("state.get", "{'window':'q\\'\\\\'}", "window: unknown window 'q'\\'");

    /* Long member names in the path are cut too. */
    memset(name, 'k', 100);
    name[100] = 0;
    snprintf(params, sizeof params, "{'window':'main','root':{'type':'row','%s':1}}", name);
    snprintf(message, sizeof message, "root.%.64s...: not a property of row", name);
    FAIL("view.set", params, message);

    /* A path longer than the message is cut, and the reply is still valid. */
    size_t len = (size_t)snprintf(params, sizeof params, "{'window':'main','root':");
    for (int i = 0; i < 100; i++)
        len += (size_t)snprintf(params + len, sizeof params - len, "{'type':'row','children':[");
    len += (size_t)snprintf(params + len, sizeof params - len, "{'type':'nope'}");
    for (int i = 0; i < 100; i++)
        len += (size_t)snprintf(params + len, sizeof params - len, "]}");
    snprintf(params + len, sizeof params - len, "}");
    next_id++;
    request("view.set", params);
    hud_str got = session_receive(session, (hud_str){sent, strlen(sent)});
    const char *start = "{\"jsonrpc\":\"2.0\",\"id\":";
    CHECK(got.len > 500 && memcmp(got.data, start, strlen(start)) == 0 && got.data[got.len - 1] == '\n');
    char *reply = malloc(got.len + 1);
    memcpy(reply, got.data, got.len);
    reply[got.len] = 0;
    CHECK(strstr(reply, "-32602") && strstr(reply, "\"message\":\"root.children[0].children[0]."));
    free(reply);
    CHECK(!store_exists(store, store_first_child(store, window("main"))));
    end();
}

/* Checks an event line, given without its newline and with ' for ". */
static void check_event(int at, hud_str got, const char *line)
{
    snprintf(want, sizeof want, "%s", line);
    unquote(want);
    expect(at, "", got, want);
}

#define EVENT(got, line) check_event(__LINE__, got, line)

#define THEME_CHANGED(theme) "{'jsonrpc':'2.0','method':'event','params':{'type':'theme_changed','theme':'" theme "'}}"

/* The theme "system" follows the system's, as app reports it. */
static void test_system_theme(void)
{
    /* Light until reported. Before hud.initialize there is no event. */
    begin();
    CHECK(session_follows_system(session) && style_get_theme(style) == STYLE_LIGHT);
    EVENT(session_system_theme(session, true), "");
    CHECK(style_get_theme(style) == STYLE_DARK);
    OK("hud.initialize", INIT "'style':{'theme':'system'}}", INIT_REPLY("dark"));
    EVENT(session_system_theme(session, true), "");
    EVENT(session_system_theme(session, false), THEME_CHANGED("light"));
    CHECK(style_get_theme(style) == STYLE_LIGHT);

    /* A fixed theme ignores the system's, and the host's own change sends no
       event. */
    OK("style.set", "{'theme':'dark'}", "{'theme':'dark'}");
    CHECK(!session_follows_system(session));
    EVENT(session_system_theme(session, false), "");
    EVENT(session_system_theme(session, true), "");
    EVENT(session_system_theme(session, false), "");
    CHECK(style_get_theme(style) == STYLE_DARK);

    /* Following again takes the system's last report at once. */
    OK("style.set", "{'theme':'system'}", "{'theme':'light'}");
    CHECK(session_follows_system(session) && style_get_theme(style) == STYLE_LIGHT);

    /* A failed message changes nothing. */
    FAIL("style.set", "{'theme':'dark','use':'nope'}", "use: no style sheet is loaded with the name 'nope'");
    CHECK(session_follows_system(session) && style_get_theme(style) == STYLE_LIGHT);
    EVENT(session_system_theme(session, true), THEME_CHANGED("dark"));
    OK("style.set", "{'theme':'light'}", "{'theme':'light'}");
    FAIL("style.set", "{'theme':'system','use':'nope'}", "use: no style sheet is loaded with the name 'nope'");
    CHECK(!session_follows_system(session) && style_get_theme(style) == STYLE_LIGHT);
    EVENT(session_system_theme(session, false), "");
    EVENT(session_system_theme(session, true), "");
    CHECK(style_get_theme(style) == STYLE_LIGHT);
    end();

    /* Without a style, or without reports, as headless, it is light and
       follows. */
    begin();
    OK("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b'}}", INIT_REPLY("light"));
    CHECK(session_follows_system(session));
    EVENT(session_system_theme(session, true), THEME_CHANGED("dark"));
    end();

    /* A failed hud.initialize leaves it following, and a fixed theme there
       holds from the start. */
    begin();
    EVENT(session_system_theme(session, true), "");
    FAIL("hud.initialize", INIT "'style':{'theme':'light','use':'nope'}}",
         "style.use: no style sheet is loaded with the name 'nope'");
    CHECK(session_follows_system(session) && style_get_theme(style) == STYLE_DARK);
    OK("hud.initialize", INIT "'style':{'theme':'light'}}", INIT_REPLY("light"));
    EVENT(session_system_theme(session, false), "");
    EVENT(session_system_theme(session, true), "");
    CHECK(style_get_theme(style) == STYLE_LIGHT);
    end();
}

/* Style sheets a host could give to make hud do too much are refused. */
static void test_hostile_sheets(void)
{
    static char params[1 << 15];
    char name[128];
    size_t len;

    begin_main();
    /* A name longer than 64 bytes. */
    memset(name, 'a', 65);
    name[65] = 0;
    snprintf(params, sizeof params, "{'type':'style','name':'%s','sheet':{}}", name);
    FAIL("asset.load", params, "name: names must be 1 to 64 bytes");

    /* More than 256 tokens. */
    len = (size_t)snprintf(params, sizeof params, "{'type':'style','name':'t','sheet':{'tokens':{");
    for (int i = 0; i < 257; i++)
        len += (size_t)snprintf(params + len, sizeof params - len, "%s't%d':'#000000'", i ? "," : "", i);
    snprintf(params + len, sizeof params - len, "}}}");
    FAIL("asset.load", params, "sheet.tokens.t256: too many tokens: at most 256");

    /* More than 16 levels of extends. */
    len = (size_t)snprintf(params, sizeof params, "{'type':'style','name':'e','sheet':{'styles':{'s0':{}");
    for (int i = 1; i < 18; i++)
        len += (size_t)snprintf(params + len, sizeof params - len, ",'s%d':{'extends':'s%d'}", i, i - 1);
    snprintf(params + len, sizeof params - len, "}}}");
    FAIL("asset.load", params, "sheet.styles.s17.extends: has more than 16 levels of extends");

    /* Imports more than 8 levels deep. */
    OK("asset.load", "{'type':'style','name':'i0','sheet':{}}", "{}");
    for (int i = 1; i <= 8; i++) {
        snprintf(params, sizeof params, "{'type':'style','name':'i%d','sheet':{'imports':{'x':'i%d'}}}", i, i - 1);
        OK("asset.load", params, "{}");
    }
    FAIL("asset.load", "{'type':'style','name':'i9','sheet':{'imports':{'x':'i8'}}}",
         "sheet: would make imports more than 8 levels deep");

    /* More than 64 sheets. */
    for (int i = 10; i < 64; i++) {
        snprintf(params, sizeof params, "{'type':'style','name':'n%d','sheet':{}}", i);
        OK("asset.load", params, "{}");
    }
    FAIL("asset.load", "{'type':'style','name':'last','sheet':{}}",
         "name: too many style sheets: at most 64 are loaded");
    end();
}

static void test_events(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'row','children':["
       "{'type':'button','id':'ok','on':['click'],'children':[{'type':'box','id':'inner'}]},"
       "{'type':'button','id':'quiet'},{'type':'button','id':'empty','on':[]},{'type':'button','on':[]}]}}",
       "{'revision':11}");

    EVENT(session_click(session, node("main", "ok")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':11,'node':'ok','type':'click'}}");
    /* Nodes that did not ask for clicks, and ones that cannot be clicked. */
    EVENT(session_click(session, node("main", "quiet")), "");
    EVENT(session_click(session, node("main", "empty")), "");
    EVENT(session_click(session, node("main", "inner")), "");
    EVENT(session_click(session, window("main")), "");
    EVENT(session_click(session, HUD_NO_HANDLE), "");

    /* Close requests are always sent, with the current revision. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'ok','props':{'disabled':true}}]}", "{'revision':12}");
    EVENT(session_close_requested(session, window("main")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':12,'type':'close_requested'}}");

    /* The node or window is gone. */
    hud_handle ok_node = node("main", "ok"), main_window = window("main");
    OK("view.patch", "{'window':'main','ops':[{'op':'remove','node':'ok'}]}", "{'revision':13}");
    EVENT(session_click(session, ok_node), "");
    OK("window.close", "{'window':'main'}", "{}");
    EVENT(session_close_requested(session, main_window), "");

    /* The event does not disturb the next reply. */
    OK("window.open", "{'window':'next','title':'','width':1,'height':1}", "{'revision':4}");
    end();
}

/* Resizable sections: their properties, the user's size and the resized event. */
static void test_resizable(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'dock','children':["
       "{'type':'panel','id':'side','area':'left','width':200,'resizable':true,'min':100,'max':400,'on':['resized']},"
       "{'type':'box','id':'top','area':'top','height':30,'resizable':false},"
       "{'type':'box','id':'body','min':50},{'type':'column','id':'col','children':[{'type':'box','id':'inner'}]}]}}",
       "{'revision':21}");
    CHECK(hud_value_equal(*value("side", HUD_KEY_RESIZABLE), hud_bool(true)));
    CHECK(hud_value_equal(*value("side", HUD_KEY_MIN), hud_number(100)));
    CHECK(hud_value_equal(*value("side", HUD_KEY_MAX), hud_number(400)));
    CHECK(hud_value_equal(*value("top", HUD_KEY_RESIZABLE), hud_bool(false)));
    CHECK(hud_value_equal(*value("side", HUD_KEY_ON_RESIZED), hud_bool(true)));
    CHECK(store_get(store, window("main"), HUD_KEY_RESIZED_ASKED));

    /* Only a child of a dock has them, wherever they are given. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','resizable':true}}]}",
         "ops[0].node.resizable: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','min':1}}]}",
         "ops[0].node.min: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'inner','props':{'resizable':true}}]}",
         "ops[0].props.resizable: needs the parent to be a dock");
    FAIL("view.set", "{'window':'main','root':{'type':'dock','max':10}}", "root.max: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'top','parent':'col'}]}",
         "ops[0].parent: must be a dock, as the node has an area");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'body','parent':'col'}]}",
         "ops[0].parent: must be a dock, as the node has resizable, min, max, open_size, open, open_as or open_on");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'side','props':{'resizable':1}}]}",
         "ops[0].props.resizable: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'side','props':{'min':-1}}]}",
         "ops[0].props.min: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'side','props':{'max':'1'}}]}",
         "ops[0].props.max: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','on':['resized']}}]}",
         "ops[0].node.on: needs the node to have an id");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','id':'x','on':['resize']}}]}",
         "ops[0].node.on[0]: box has no event 'resize'");
    /* A column without them moves anywhere, and null removes them. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'body','props':{'min':null}},"
                     "{'op':'move','node':'body','parent':'col'}]}", "{'revision':23}");

    /* The user's size is state: state.get returns it, other properties
       leave it, and setting the size it replaces removes it. */
    store_set(store, node("main", "side"), HUD_KEY_USER_SIZE, hud_number(250.4f));
    store_set(store, node("main", "top"), HUD_KEY_USER_SIZE, hud_number(40));
    uint64_t revision = store_revision(store, window("main"));
    char result[256];
    snprintf(result, sizeof result, "{'revision':%d,'window':{},'nodes':{'side':{'size':250.4},'top':{'size':40}}}",
             (int)revision);
    OK("state.get", "{'window':'main','since':5}", result);
    snprintf(result, sizeof result, "{'revision':%d,'window':{},'nodes':{'top':{'size':40}}}", (int)revision);
    char since[64];
    snprintf(since, sizeof since, "{'window':'main','since':%d}", (int)revision - 1);
    OK("state.get", since, result);
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'side','props':{'height':10,'margin':2}},"
                     "{'op':'set','node':'top','props':{'width':10}}]}", "{'revision':28}");
    CHECK(value("side", HUD_KEY_USER_SIZE) && value("top", HUD_KEY_USER_SIZE));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'side','props':{'width':null}},"
                     "{'op':'set','node':'top','props':{'height':35}}]}", "{'revision':32}");
    CHECK(!value("side", HUD_KEY_USER_SIZE) && !value("top", HUD_KEY_USER_SIZE));
    OK("state.get", "{'window':'main','since':5}", "{'revision':32,'window':{}}");
    /* A centre section's share is not a size. */
    store_set(store, node("main", "col"), HUD_KEY_USER_SIZE, hud_number(1.5));
    store_set(store, node("main", "top"), HUD_KEY_USER_SIZE, hud_number(40));
    store_set(store, node("main", "top"), HUD_KEY_AREA, hud_none());
    OK("state.get", "{'window':'main','since':5}", "{'revision':35,'window':{}}");

    /* The event names the node, with its size to a thousandth. */
    EVENT(session_resized(session, node("main", "side"), 240.4f, 1.0f / 3, true),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':35,'node':'side','type':'resized',"
          "'width':240.4,'height':0.333,'dragging':true}}");
    EVENT(session_resized(session, node("main", "side"), 240, 560, false),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':35,'node':'side','type':'resized',"
          "'width':240,'height':560,'dragging':false}}");
    EVENT(session_resized(session, node("main", "top"), 1, 1, false), "");
    EVENT(session_resized(session, HUD_NO_HANDLE, 1, 1, false), "");

    /* A new view forgets that the window asked for it, unless it asks too. */
    OK("view.set", "{'window':'main','root':{'type':'row','id':'r','on':['resized']}}", "{'revision':40}");
    CHECK(store_get(store, window("main"), HUD_KEY_RESIZED_ASKED));
    OK("view.set", "{'window':'main','root':{'type':'row'}}", "{'revision':43}");
    CHECK(!store_get(store, window("main"), HUD_KEY_RESIZED_ASKED));
    /* A failed view leaves it as it was. */
    FAIL("view.set", "{'window':'main','root':{'type':'row','id':'r','on':['resized'],'x':1}}",
         "root.x: needs the parent to be a canvas");
    CHECK(!store_get(store, window("main"), HUD_KEY_RESIZED_ASKED));
    end();
}

/* Sections that open: their properties, the host opening and closing them,
   their state and the open_changed event. */
static void test_open(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'dock','children':["
       "{'type':'panel','id':'rail','area':'left','width':40,'open_size':200,'open_as':'overlay','open_on':'hover',"
       "'on':['open_changed']},"
       "{'type':'panel','id':'plain','area':'right','open':true,'open_size':100,'open_as':'displace','open_on':'host'},"
       "{'type':'box','id':'mid','open':true},"
       "{'type':'column','id':'col','children':[{'type':'box','id':'inner'}]}]}}",
       "{'revision':22}");
    CHECK(hud_value_equal(*value("rail", HUD_KEY_OPEN_SIZE), hud_number(200)));
    CHECK(hud_value_equal(*value("rail", HUD_KEY_OPEN_AS), hud_number(HUD_OPEN_AS_OVERLAY)));
    CHECK(hud_value_equal(*value("rail", HUD_KEY_OPEN_ON), hud_number(HUD_OPEN_ON_HOVER)));
    CHECK(hud_value_equal(*value("rail", HUD_KEY_ON_OPEN_CHANGED), hud_bool(true)));
    CHECK(hud_value_equal(*value("plain", HUD_KEY_OPEN), hud_bool(true)));
    CHECK(hud_value_equal(*value("plain", HUD_KEY_OPEN_AS), hud_number(HUD_OPEN_AS_DISPLACE)));
    CHECK(hud_value_equal(*value("plain", HUD_KEY_OPEN_ON), hud_number(HUD_OPEN_ON_HOST)));
    CHECK(!value("plain", HUD_KEY_OPENING)); /* made open, it does not move */

    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open_as':'aside'}}]}",
         "ops[0].props.open_as: must be 'displace' or 'overlay'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open_on':'click'}}]}",
         "ops[0].props.open_on: must be 'host' or 'hover'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open_on':1}}]}",
         "ops[0].props.open_on: must be 'host' or 'hover'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open':1}}]}",
         "ops[0].props.open: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open_size':-1}}]}",
         "ops[0].props.open_size: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','open_size':9}}]}",
         "ops[0].node.open_size: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'inner','props':{'open':true}}]}",
         "ops[0].props.open: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'mid','parent':'col'}]}",
         "ops[0].parent: must be a dock, as the node has resizable, min, max, open_size, open, open_as or open_on");
    FAIL("view.patch",
         "{'window':'main','ops':[{'op':'insert','parent':'col','node':{'type':'box','on':['open_changed']}}]}",
         "ops[0].node.on: needs the node to have an id");
    /* A failed patch moves nothing. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open':true}},"
                       "{'op':'set','node':'rail','props':{'open':2}}]}",
         "ops[1].props.open: must be true or false");
    CHECK(!value("rail", HUD_KEY_OPENING) && !value("rail", HUD_KEY_OPEN));

    /* Opened by the host, it moves from where it was. Closed again while it
       moves, it goes back from where it is. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open':true}}]}", "{'revision':24}");
    CHECK(hud_value_equal(*value("rail", HUD_KEY_OPENING), hud_number(0)));
    store_set(store, node("main", "rail"), HUD_KEY_OPENING, hud_number(0.4));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open':false}}]}", "{'revision':26}");
    CHECK(hud_value_equal(*value("rail", HUD_KEY_OPENING), hud_number(0.4)));
    /* Other properties, or the same value, do not move it. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'plain','props':{'open':true,'margin':1}}]}",
       "{'revision':27}");
    CHECK(!value("plain", HUD_KEY_OPENING));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'plain','props':{'open':null}}]}", "{'revision':29}");
    CHECK(hud_value_equal(*value("plain", HUD_KEY_OPENING), hud_number(1)));
    /* Without an open size it does not move, and does not open. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'plain','props':{'open_size':null}}]}",
       "{'revision':31}");
    CHECK(!value("plain", HUD_KEY_OPENING));

    /* Setting the open size replaces the user's. */
    store_set(store, node("main", "rail"), HUD_KEY_OPEN_USER_SIZE, hud_number(150));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'width':30}}]}", "{'revision':33}");
    CHECK(value("rail", HUD_KEY_OPEN_USER_SIZE));
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'rail','props':{'open_size':220}}]}",
       "{'revision':35}");
    CHECK(!value("rail", HUD_KEY_OPEN_USER_SIZE));

    /* state.get gives whether it is open, and its open size as its size.
       The user's size of the closed section is not its size. */
    store_set(store, node("main", "rail"), HUD_KEY_USER_SIZE, hud_number(35));
    OK("state.get", "{'window':'main','since':33}", "{'revision':36,'window':{}}");
    store_set(store, node("main", "rail"), HUD_KEY_OPEN_USER_SIZE, hud_number(150.25));
    store_set(store, node("main", "rail"), HUD_KEY_OPEN, hud_bool(true));
    OK("state.get", "{'window':'main','since':33}",
       "{'revision':38,'window':{},'nodes':{'rail':{'size':150.25,'open':true}}}");
    OK("state.get", "{'window':'main','since':37}", "{'revision':38,'window':{},'nodes':{'rail':{'open':true}}}");
    OK("state.get", "{'window':'main','since':38}", "{'revision':38,'window':{}}");

    /* The event names the node and its new value. */
    EVENT(session_open_changed(session, node("main", "rail"), true),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':38,'node':'rail',"
          "'type':'open_changed','open':true}}");
    EVENT(session_open_changed(session, node("main", "rail"), false),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':38,'node':'rail',"
          "'type':'open_changed','open':false}}");
    EVENT(session_open_changed(session, node("main", "plain"), true), "");
    EVENT(session_open_changed(session, HUD_NO_HANDLE, true), "");
    end();
}

/* Opacity, and the properties and event of drag and drop. */
static void test_drag_and_drop(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'list','drop':['card','note'],'drop_between':true,'children':["
       "{'type':'panel','drag':'card','id':'a','drag_label':'A card','opacity':0.5},"
       "{'type':'panel'},{'type':'box','id':'c','drop':[]},{'type':'row','id':'d','drop_between':false}]}}",
       "{'revision':16}");
    const hud_value *kinds = value("list", HUD_KEY_DROP);
    CHECK(kinds && kinds->type == HUD_VALUE_STRING && kinds->as.string.len == 10 &&
          memcmp(kinds->as.string.data, "card\0note\0", 10) == 0);
    CHECK(hud_value_equal(*value("a", HUD_KEY_DRAG), hud_string(HUD_STR("card"))));
    CHECK(hud_value_equal(*value("a", HUD_KEY_DRAG_LABEL), hud_string(HUD_STR("A card"))));
    CHECK(hud_value_equal(*value("a", HUD_KEY_OPACITY), hud_number(0.5)));
    CHECK(hud_value_equal(*value("list", HUD_KEY_DROP_BETWEEN), hud_bool(true)));
    CHECK(value("c", HUD_KEY_DROP) && value("c", HUD_KEY_DROP)->as.string.len == 0);

    /* Opacity is from 0 to 1. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'opacity':0}},"
                     "{'op':'set','node':'c','props':{'opacity':1}}]}", "{'revision':18}");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'opacity':1.5}}]}",
         "ops[0].props.opacity: must be a number from 0 to 1");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'opacity':-0.1}}]}",
         "ops[0].props.opacity: must be a number from 0 to 1");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'opacity':'1'}}]}",
         "ops[0].props.opacity: must be a number from 0 to 1");

    /* A kind is a non-empty string, not starting with hud. and without NUL,
       except that a target may take files from other programs. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drag':''}}]}",
         "ops[0].props.drag: must be a non-empty string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drag':3}}]}",
         "ops[0].props.drag: must be a non-empty string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drag':'hud.files'}}]}",
         "ops[0].props.drag: kinds starting with 'hud.' are reserved for hud: 'hud.files'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drag':'a\\u0000b'}}]}",
         "ops[0].props.drag: must not contain a NUL character");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop':['card','hud.file']}}]}",
         "ops[0].props.drop[1]: kinds starting with 'hud.' are reserved for hud: 'hud.file'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop':['hud.files','hud.text']}}]}",
         "ops[0].props.drop[1]: kinds starting with 'hud.' are reserved for hud: 'hud.text'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop':['card',['x']]}}]}",
         "ops[0].props.drop[1]: must be a non-empty string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop':'card'}}]}",
         "ops[0].props.drop: must be a list of kinds, or null");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop':[1]}}]}",
         "ops[0].props.drop[0]: must be a non-empty string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drag_label':1}}]}",
         "ops[0].props.drag_label: must be a string");
    /* A failed list leaves the one before. */
    CHECK(value("c", HUD_KEY_DROP) && value("c", HUD_KEY_DROP)->as.string.len == 0);
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'d','props':{'drop':['hud.files','card']}}]}",
       "{'revision':19}");
    kinds = value("d", HUD_KEY_DROP);
    CHECK(kinds && kinds->as.string.len == 15 && memcmp(kinds->as.string.data, "hud.files\0card\0", 15) == 0);

    /* A source or target needs an ID, wherever it is given; null needs none. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'list','node':{'type':'box','drag':'card'}}]}",
         "ops[0].node.drag: needs the node to have an id");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'list','node':{'type':'box','drop':[]}}]}",
         "ops[0].node.drop: needs the node to have an id");
    OK("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'list','node':{'drop':['x'],'type':'box','id':'e'}},"
                     "{'op':'insert','parent':'list','node':{'type':'box','drag':null,'drop':null}}]}",
       "{'revision':22}");
    CHECK(value("e", HUD_KEY_DROP));

    /* drop_between is only on rows and columns. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drop_between':true}}]}",
         "ops[0].props.drop_between: not a property of panel");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'drop_between':true}}]}",
         "ops[0].props.drop_between: not a property of box");

    /* The event names the target, the source and its kind; before is the
       next child with an ID, or null, and only with drop_between. */
    hud_handle list = node("main", "list"), a = node("main", "a");
    hud_handle unnamed = store_next_sibling(store, a);
    char line[512];
    uint64_t revision = store_revision(store, window("main"));
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'list','type':'drop',"
             "'kind':'card','source':'a','before':'c','action':'move'}}", (int)revision);
    EVENT(session_drop(session, list, a, true, unnamed, false), line);
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'list','type':'drop',"
             "'kind':'card','source':'a','before':null,'action':'copy'}}", (int)revision);
    EVENT(session_drop(session, list, a, true, HUD_NO_HANDLE, true), line);
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'c','type':'drop',"
             "'kind':'card','source':'a','action':'move'}}", (int)revision);
    EVENT(session_drop(session, node("main", "c"), a, false, node("main", "d"), false), line);
    /* The last child without an ID is the end. */
    OK("view.patch", "{'window':'main','ops':[{'op':'remove','node':'e'},{'op':'remove','node':'d'}]}", "{'revision':24}");
    hud_handle last = store_first_child(store, list);
    while (store_exists(store, store_next_sibling(store, last)))
        last = store_next_sibling(store, last);
    revision = store_revision(store, window("main"));
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'list','type':'drop',"
             "'kind':'card','source':'a','before':null,'action':'move'}}", (int)revision);
    EVENT(session_drop(session, list, a, true, last, false), line);

    /* Files from another program: their paths in place of a source, and
       always copied. */
    static const hud_str paths[] = {{"/tmp/a b", 8}, {"C:\\x\\caf\xC3\xA9 100%", 15}, {"/\"q\"/", 5}};
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'list','type':'drop',"
             "'kind':'hud.files','paths':['/tmp/a b','C:\\\\x\\\\caf\xC3\xA9 100%%','/\\'q\\'/'],'before':'c',"
             "'action':'copy'}}", (int)revision);
    EVENT(session_drop_files(session, list, true, unnamed, paths, 3), line);
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'c','type':'drop',"
             "'kind':'hud.files','paths':['/tmp/a b'],'action':'copy'}}", (int)revision);
    EVENT(session_drop_files(session, node("main", "c"), false, unnamed, paths, 1), line);
    EVENT(session_drop_files(session, list, false, HUD_NO_HANDLE, paths, 0), "");
    EVENT(session_drop_files(session, HUD_NO_HANDLE, false, HUD_NO_HANDLE, paths, 1), "");

    /* A source from another window, which has IDs of its own, and the
       files it drags to other programs: one or more absolute paths in the
       system's own form. */
#ifdef _WIN32
#define ABSOLUTE "C:\\\\a b\\\\caf\xC3\xA9 100%"
#define SHARE "\\\\\\\\server\\\\x"
#define STORED "C:\\a b\\caf\xC3\xA9 100%\0\\\\server\\x"
#define RELATIVE "/tmp/x"
#else
#define ABSOLUTE "/a b/caf\xC3\xA9 100%"
#define SHARE "/"
#define STORED "/a b/caf\xC3\xA9 100%\0/"
#define RELATIVE "C:\\\\x"
#endif
    OK("window.open", "{'window':'other','title':'Other','width':100,'height':100}", "{'revision':4}");
    OK("view.set", "{'window':'other','root':{'type':'row','children':[{'type':'panel','id':'a','drag':'card',"
                   "'drag_files':['" ABSOLUTE "','" SHARE "']}]}}", "{'revision':8}");
    const hud_value *files = value_in("other", "a", HUD_KEY_DRAG_FILES);
    CHECK(files && files->type == HUD_VALUE_STRING && files->as.string.len == sizeof STORED &&
          memcmp(files->as.string.data, STORED, sizeof STORED) == 0);
#define FILES_FAIL(files, at, message) \
    FAIL("view.patch", "{'window':'other','ops':[{'op':'set','node':'a','props':{'drag_files':" files "}}]}", \
         "ops[0].props.drag_files" at ": " message)
    FILES_FAIL("[]", "", "must be a list of one or more absolute paths, or null");
    FILES_FAIL("'" ABSOLUTE "'", "", "must be a list of one or more absolute paths, or null");
    FILES_FAIL("['" ABSOLUTE "','x']", "[1]", "must be an absolute path");
    FILES_FAIL("['" RELATIVE "']", "[0]", "must be an absolute path");
    FILES_FAIL("['']", "[0]", "must be an absolute path");
    FILES_FAIL("[1]", "[0]", "must be an absolute path");
    FILES_FAIL("[['" ABSOLUTE "']]", "[0]", "must be an absolute path");
    FILES_FAIL("['" ABSOLUTE "\\u0000']", "[0]", "must not contain a NUL character");
#ifdef _WIN32
    FILES_FAIL("['\\\\x']", "[0]", "must be an absolute path");
    FILES_FAIL("['C:x']", "[0]", "must be an absolute path");
#endif
    /* A failed list leaves the one before, and null removes it. */
    CHECK(value_in("other", "a", HUD_KEY_DRAG_FILES)->as.string.len == sizeof STORED);
    OK("view.patch", "{'window':'other','ops':[{'op':'set','node':'a','props':{'drag_files':null}}]}",
       "{'revision':9}");
    CHECK(!value_in("other", "a", HUD_KEY_DRAG_FILES));
    snprintf(line, sizeof line,
             "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':%d,'node':'list','type':'drop',"
             "'kind':'card','source':'a','source_window':'other','before':'c','action':'move'}}", (int)revision);
    EVENT(session_drop(session, list, node("other", "a"), true, unnamed, false), line);

    /* Nothing if either is gone, or the source no longer drags. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'drag':null}}]}", "{'revision':25}");
    EVENT(session_drop(session, list, a, false, HUD_NO_HANDLE, false), "");
    EVENT(session_drop(session, HUD_NO_HANDLE, a, false, HUD_NO_HANDLE, false), "");
    EVENT(session_drop(session, list, HUD_NO_HANDLE, false, HUD_NO_HANDLE, false), "");
    end();
}

/* Sends an asset request, which waits for app, and checks what it asks for. */
static void asset_waits(int at, const char *method, const char *params, bool load, const char *name,
                        const char *path)
{
    next_id++;
    request(method, params);
    check(at, sent, "");
    session_asset asset;
    CHECK(session_asset_pending(session, &asset));
    CHECK(asset.load == load && hud_str_equal(asset.name, (hud_str){name, strlen(name)}));
    CHECK(!load || hud_str_equal(asset.path, (hud_str){path, strlen(path)}));
}

/* Answers the waiting request and checks the reply. */
static void asset_reply(int at, const char *error, float width, float height, const char *reply)
{
    snprintf(want, sizeof want, "%s", reply);
    unquote(want);
    expect(at, "(the asset reply)", session_asset_reply(session, error, width, height), want);
    session_asset asset;
    CHECK(!session_asset_pending(session, &asset));
}

#define ASSET_WAITS(method, params, load, name, path) asset_waits(__LINE__, method, params, load, name, path)
#define ASSET_REPLY(error, width, height, reply) asset_reply(__LINE__, error, width, height, reply)

static void test_assets(void)
{
    session_asset asset;
    begin();
    /* Nothing waits at first, and a reply then is nothing. */
    CHECK(!session_asset_pending(session, &asset));
    CHECK(session_asset_reply(session, NULL, 1, 1).len == 0);
    FAIL_CODE("asset.load", "{}", -32000, "asset.load is not allowed while waiting for hud.initialize");
    CHECK(!session_asset_pending(session, &asset));

    /* Before any window is open, a load waits for app, which answers with
       the size, or an error about the path. */
    OK("hud.initialize", "{'protocol':1,'app':{'id':'a','name':'b'}}", "{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}");
    ASSET_WAITS("asset.load", "{'type':'image','name':'logo','path':'" ABSOLUTE "'}", true, "logo",
                STORED);
    ASSET_REPLY(NULL, 24, 12.5f, "{'jsonrpc':'2.0','id':3,'result':{'width':24,'height':12.5}}");
    CHECK(session_asset_reply(session, NULL, 1, 1).len == 0);
    ASSET_WAITS("asset.load", "{'type':'image','name':'logo','path':'" ABSOLUTE "'}", true, "logo", STORED);
    ASSET_REPLY("the file cannot be found", 0, 0,
                "{'jsonrpc':'2.0','id':4,'error':{'code':-32602,'message':'path: the file cannot be found'}}");
    ASSET_WAITS("asset.unload", "{'type':'image','name':'logo'}", false, "logo", "");
    ASSET_REPLY(NULL, 0, 0, "{'jsonrpc':'2.0','id':5,'result':{}}");
    ASSET_WAITS("asset.unload", "{'type':'image','name':'logo'}", false, "logo", "");
    ASSET_REPLY("no image of this name is loaded", 0, 0,
                "{'jsonrpc':'2.0','id':6,'error':{'code':-32602,'message':'name: no image of this name is loaded'}}");

    /* A request not yet answered is dropped by the next message. */
    ASSET_WAITS("asset.unload", "{'type':'image','name':'x'}", false, "x", "");
    OK("window.open", "{'window':'main','title':'','width':10,'height':10}", "{'revision':4}");
    CHECK(!session_asset_pending(session, &asset));
    CHECK(session_asset_reply(session, NULL, 1, 1).len == 0);

    /* Checked before app sees it. */
    FAIL("asset.load", "{'name':'a','path':'" ABSOLUTE "'}", "type: required");
    FAIL("asset.load", "{'type':'font','name':'a','path':'" ABSOLUTE "'}",
         "type: must be 'image' or 'style'");
    FAIL("asset.load", "{'type':1,'name':'a','path':'" ABSOLUTE "'}", "type: must be a string");
    FAIL("asset.unload", "{'type':'view','name':'a'}", "type: must be 'image' or 'style'");
    FAIL("asset.load", "{'type':'image','path':'" ABSOLUTE "'}", "name: required");
    FAIL("asset.load", "{'type':'image','name':'','path':'" ABSOLUTE "'}", "name: must be a non-empty string");
    FAIL("asset.load", "{'type':'image','name':'hud.folder','path':'" ABSOLUTE "'}",
         "name: names starting with 'hud.' are reserved for the built-in icons");
    FAIL("asset.unload", "{'type':'image','name':'hud.folder'}",
         "name: names starting with 'hud.' are reserved for the built-in icons");
    FAIL("asset.load", "{'type':'image','name':'a'}", "path: required");
    FAIL("asset.load", "{'type':'image','name':'a','path':'" RELATIVE "'}", "path: must be an absolute path");
    FAIL("asset.load", "{'type':'image','name':'a','path':''}", "path: must be an absolute path");
    FAIL("asset.load", "{'type':'image','name':'a','path':['" ABSOLUTE "']}", "path: must be an absolute path");
    FAIL("asset.load", "{'type':'image','name':'a','path':'" ABSOLUTE "\\u0000'}",
         "path: must not contain a NUL character");
    FAIL("asset.load", "{'type':'image','name':'a','path':'" ABSOLUTE "','size':1}", "size: unknown member");
    FAIL("asset.unload", "{'type':'image','name':'a','path':'" ABSOLUTE "'}", "path: unknown member");
    CHECK(!session_asset_pending(session, &asset));

    /* Without an id it still waits, and its answer is logged, not sent. */
    RAW("{'jsonrpc':'2.0','method':'asset.load','params':{'type':'image','name':'a','path':'" ABSOLUTE "'}}", "");
    CHECK(session_asset_pending(session, &asset) && asset.load);
    ASSET_REPLY(NULL, 1, 1, "");
    RAW("{'jsonrpc':'2.0','method':'asset.unload','params':{'type':'image','name':'a'}}", "");
    CHECK(session_asset_pending(session, &asset) && !asset.load);
    ASSET_REPLY("no image of this name is loaded", 0, 0, "");
    RAW("{'jsonrpc':'2.0','method':'asset.unload','params':{'type':'image','name':'hud.x'}}", "");
    CHECK(!session_asset_pending(session, &asset));

    /* A string id is kept for the reply. */
    RAW("{'jsonrpc':'2.0','id':'s','method':'asset.unload','params':{'type':'image','name':'a'}}", "");
    ASSET_REPLY(NULL, 0, 0, "{'jsonrpc':'2.0','id':'s','result':{}}");
    /* A session freed while one waits releases it. */
    RAW("{'jsonrpc':'2.0','id':'t','method':'asset.unload','params':{'type':'image','name':'a'}}", "");
    end();
}

/* An image node names its image, and may have a color. */
static void test_image_node(void)
{
    begin_main();
    OK("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'image','id':'i','image':'hud.folder',"
                   "'width':16,'color':'#11223344'}]}}", "{'revision':9}");
    CHECK(hud_value_equal(*store_get(store, node("main", "i"), HUD_KEY_IMAGE), hud_string(HUD_STR("hud.folder"))));
    CHECK(hud_value_equal(*store_get(store, node("main", "i"), HUD_KEY_COLOR), hud_number(0x11223344)));
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'image','image':''}]}}",
         "root.children[0].image: must be a non-empty string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'image','image':3}]}}",
         "root.children[0].image: must be a non-empty string");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'image','children':[]}]}}",
         "root.children[0].children: image cannot have children");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'i','props':{'image':null,'color':null}}]}",
       "{'revision':11}");
    CHECK(!store_get(store, node("main", "i"), HUD_KEY_IMAGE) && !store_get(store, node("main", "i"), HUD_KEY_COLOR));
    end();
}


/* A scroll's axis, bar and position (architecture 7.10). */
static void test_scroll(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','children':["
       "{'type':'scroll','id':'s','axis':'both','bar':false,'scroll':{'x':5,'y':10.5},'color':'$muted',"
       "'background':'#FFFFFF','padding':2,'gap':3,'children':[{'type':'box'}]},"
       "{'type':'scroll','id':'plain','axis':'horizontal','scroll':{'y':7}},{'type':'scroll','id':'v','axis':'vertical'}]}}",
       "{'revision':20}");
    CHECK(number_is("s", HUD_KEY_AXIS, HUD_AXIS_BOTH) && number_is("plain", HUD_KEY_AXIS, HUD_AXIS_HORIZONTAL) &&
          number_is("v", HUD_KEY_AXIS, HUD_AXIS_VERTICAL));
    CHECK(hud_value_equal(*value("s", HUD_KEY_BAR), hud_bool(false)) && !value("plain", HUD_KEY_BAR));
    CHECK(number_is("s", HUD_KEY_SCROLL_X, 5) && number_is("s", HUD_KEY_SCROLL_Y, 10.5));
    CHECK(!value("plain", HUD_KEY_SCROLL_X) && number_is("plain", HUD_KEY_SCROLL_Y, 7));
    /* The position is state, also as the host set it. */
    OK("state.get", "{'window':'main'}",
       "{'revision':20,'window':{'width':480,'height':320},'nodes':{'s':{'scroll':{'x':5,'y':10.5}},"
       "'plain':{'scroll':{'x':0,'y':7}}},'context':{'active':false,'focus':null,'pointer':null}}");

    snapshot("main", before);
    static const char *const bad[][2] = {
        {"{'axis':'diagonal'}", "ops[0].props.axis: must be 'vertical', 'horizontal' or 'both'"},
        {"{'axis':1}", "ops[0].props.axis: must be 'vertical', 'horizontal' or 'both'"},
        {"{'bar':'no'}", "ops[0].props.bar: must be true or false"},
        {"{'scroll':5}", "ops[0].props.scroll: must be an object with x, y or both, or null"},
        {"{'scroll':[1,2]}", "ops[0].props.scroll: must be an object with x, y or both, or null"},
        {"{'scroll':{'x':-1}}", "ops[0].props.scroll.x: must be a number from 0 to 1000000"},
        {"{'scroll':{'y':'end'}}", "ops[0].props.scroll.y: must be a number from 0 to 1000000"},
        {"{'scroll':{'y':1e300}}", "ops[0].props.scroll.y: must be a number from 0 to 1000000"},
        {"{'scroll':{'z':1}}", "ops[0].props.scroll.z: unknown member"},
        {"{'radius':4}", "ops[0].props.radius: not a property of scroll"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'s','props':%s}]}", bad[i][0]);
        FAIL("view.patch", params, bad[i][1]);
    }
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'s','node':{'type':'row','scroll':{'y':1}}}]}",
         "ops[0].node.scroll: not a property of row");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* Another property leaves it alone, and a member left out too. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'s','props':{'gap':4,'axis':'vertical'}}]}",
       "{'revision':22}");
    CHECK(number_is("s", HUD_KEY_SCROLL_X, 5) && number_is("s", HUD_KEY_SCROLL_Y, 10.5));
    OK("state.get", "{'window':'main','since':20}", "{'revision':22,'window':{}}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'s','props':{'scroll':{'y':1000000}}}]}",
       "{'revision':23}");
    CHECK(number_is("s", HUD_KEY_SCROLL_X, 5) && number_is("s", HUD_KEY_SCROLL_Y, 1000000));
    OK("state.get", "{'window':'main','since':22}",
       "{'revision':23,'window':{},'nodes':{'s':{'scroll':{'x':5,'y':1000000}}}}");
    /* As the user moves it. */
    store_set(store, node("main", "v"), HUD_KEY_SCROLL_Y, hud_number(0));
    OK("state.get", "{'window':'main','since':23}", "{'revision':24,'window':{},'nodes':{'v':{'scroll':{'x':0,'y':0}}}}");
    /* null puts it back at the start, and {} changes nothing. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'s','props':{'scroll':{}}},"
       "{'op':'set','node':'plain','props':{'scroll':null}}]}",
       "{'revision':25}");
    CHECK(number_is("s", HUD_KEY_SCROLL_Y, 1000000) && !value("plain", HUD_KEY_SCROLL_Y));
    end();
}

/* A text's or heading's font, set on the node or by a style (architecture 8.2). */
static void test_font(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    begin();
    OK("hud.initialize",
       INIT "'style':{'sheets':[{'name':'app','sheet':{'styles':{'code':{'font':'hud.mono','size':13},"
            "'text':{'font':'hud.sans'}}}}],'use':'app'}}",
       INIT_REPLY("light"));
    OK("window.open", "{'window':'main','title':'','width':100,'height':100}", "{'revision':4}");
    OK("view.set",
       "{'window':'main','root':{'type':'column','children':["
       "{'type':'text','id':'m','text':'x != y','font':'hud.mono'},{'type':'heading','id':'h','font':'hud.mono'},"
       "{'type':'text','id':'s','font':'hud.sans'},{'type':'text','id':'c','style':'code','text':'a -> b'},"
       "{'type':'text','id':'plain'}]}}",
       "{'revision':16}");
    CHECK(number_is("m", HUD_KEY_FONT, 1) && number_is("h", HUD_KEY_FONT, 1) && number_is("s", HUD_KEY_FONT, 0));
    CHECK(!value("c", HUD_KEY_FONT) && !value("plain", HUD_KEY_FONT));

    /* The style gives a node without one of its own its font. */
    static const hud_property properties[] = {{HUD_STR("font"), HUD_KEY_FONT, HUD_PROPERTY_FONT}};
    static const hud_type text = {.id = 0x301, .name = HUD_STR("text"), .properties = properties,
                                  .property_count = 1};
    CHECK(style_get(style, store, &text, node("main", "c"), HUD_KEY_FONT).as.number == 1);
    CHECK(style_get(style, store, &text, node("main", "plain"), HUD_KEY_FONT).as.number == 0);
    CHECK(style_get(style, store, &text, node("main", "m"), HUD_KEY_FONT).as.number == 1);

    snapshot("main", before);
    static const char *const bad[][2] = {
        {"{'font':'hud.serif'}", "ops[0].props.font: must be 'hud.sans' or 'hud.mono'"},
        {"{'font':'Inter'}", "ops[0].props.font: must be 'hud.sans' or 'hud.mono'"},
        {"{'font':''}", "ops[0].props.font: must be 'hud.sans' or 'hud.mono'"},
        {"{'font':1}", "ops[0].props.font: must be 'hud.sans' or 'hud.mono'"},
        {"{'font':['hud.mono']}", "ops[0].props.font: must be 'hud.sans' or 'hud.mono'"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'m','props':%s}]}", bad[i][0]);
        FAIL("view.patch", params, bad[i][1]);
    }
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'heading','font':'mono'}]}}",
         "root.children[0].font: must be 'hud.sans' or 'hud.mono'");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'button','font':'hud.mono'}]}}",
         "root.children[0].font: not a property of button");
    FAIL("view.set", "{'window':'main','root':{'type':'row','font':'hud.mono'}}", "root.font: not a property of row");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* null restores the style's or the default. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'m','props':{'font':null}}]}", "{'revision':17}");
    CHECK(!value("m", HUD_KEY_FONT));

    /* In a sheet. */
    FAIL("asset.load", "{'type':'style','name':'x','sheet':{'styles':{'s':{'font':'hud.serif'}}}}",
         "sheet.styles.s.font: must be 'hud.sans' or 'hud.mono'");
    FAIL("asset.load", "{'type':'style','name':'x','sheet':{'styles':{'s':{'font':null}}}}",
         "sheet.styles.s.font: must not be null in a style");
    FAIL("asset.load", "{'type':'style','name':'x','sheet':{'styles':{'s':{'hover':{'font':'hud.mono'}}}}}",
         "sheet.styles.s.hover.font: cannot be set in a state");
    end();
}

#define CONTEXT_VIEW                                                                                          \
    "{'window':'main','root':{'type':'column','id':'col','children':["                                        \
    "{'type':'button','id':'a'},{'type':'button','id':'off','focusable':false},"                              \
    "{'type':'button','id':'dis','disabled':true},{'type':'box','id':'box'},"                                 \
    "{'type':'panel','id':'p','focusable':true,'children':[{'type':'row','children':[{'type':'button','id':'deep'}]}]}," \
    "{'type':'row'}]}}"

/* focus.set, the focusable property and the context in state.get. */
static void test_focus_set(void)
{
    begin_main();
    OK("view.set", CONTEXT_VIEW, "{'revision':16}");
    OK("focus.set", "{'window':'main','node':'a'}", "{'revision':17}");
    OK("state.get", "{'window':'main'}",
       "{'revision':17,'window':{'width':480,'height':320},"
       "'context':{'active':false,'focus':{'node':'a','path':['a','col']},'pointer':null}}");
    /* With since, only once the focus or active changed after it. */
    OK("state.get", "{'window':'main','since':16}",
       "{'revision':17,'window':{},'context':{'active':false,'focus':{'node':'a','path':['a','col']},'pointer':null}}");
    OK("state.get", "{'window':'main','since':17}", "{'revision':17,'window':{}}");
    /* A path through nodes without IDs, and a node that is focusable by its
       property. */
    OK("focus.set", "{'window':'main','node':'deep'}", "{'revision':18}");
    OK("state.get", "{'window':'main','since':17}",
       "{'revision':18,'window':{},'context':{'active':false,'focus':{'node':'deep','path':['deep','p','col']},'pointer':null}}");
    OK("focus.set", "{'window':'main','node':'p'}", "{'revision':19}");
    OK("focus.set", "{'window':'main','node':null}", "{'revision':20}");
    OK("state.get", "{'window':'main','since':19}",
       "{'revision':20,'window':{},'context':{'active':false,'focus':null,'pointer':null}}");
    CHECK(store_get(store, window("main"), HUD_KEY_FOCUS)->type == HUD_VALUE_HANDLE);

    FAIL("focus.set", "{'window':'main','node':'off'}", "node: cannot have the focus");
    FAIL("focus.set", "{'window':'main','node':'box'}", "node: cannot have the focus");
    FAIL("focus.set", "{'window':'main','node':'dis'}", "node: is disabled");
    FAIL("focus.set", "{'window':'main','node':'nope'}", "node: unknown node 'nope'");
    FAIL("focus.set", "{'window':'main','node':1}", "node: must be a non-empty string");
    FAIL("focus.set", "{'window':'main'}", "node: required");
    FAIL("focus.set", "{'node':'a'}", "window: required");
    FAIL("focus.set", "{'window':'nope','node':'a'}", "window: unknown window 'nope'");
    FAIL("focus.set", "{'window':'main','node':'a','x':1}", "x: unknown member");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'focusable':1}}]}",
         "ops[0].props.focusable: must be true or false");
    OK("state.get", "{'window':'main','since':20}", "{'revision':20,'window':{}}");
    /* Disabled later, as a patch may: it is refused, and the focus kept
       until layout drops it. */
    OK("focus.set", "{'window':'main','node':'a'}", "{'revision':21}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'focusable':false}}]}",
       "{'revision':22}");
    FAIL("focus.set", "{'window':'main','node':'a'}", "node: cannot have the focus");
    end();
}

/* The pointer in state.get, as app tells it. */
static void test_pointer(void)
{
    begin_main();
    OK("view.set", CONTEXT_VIEW, "{'revision':16}");
    hud_handle w = window("main");
    session_pointer(session, w, true, 10, 20.5f, node("main", "deep"));
    OK("state.get", "{'window':'main'}",
       "{'revision':16,'window':{'width':480,'height':320},"
       "'context':{'active':false,'focus':null,'pointer':{'node':'deep','path':['deep','p','col'],'x':10,'y':20.5}}}");
    /* Over a node without an ID, or none, inside the window. */
    hud_handle row = store_parent(store, node("main", "deep"));
    session_pointer(session, w, true, 1, 2, row);
    OK("state.get", "{'window':'main'}",
       "{'revision':16,'window':{'width':480,'height':320},"
       "'context':{'active':false,'focus':null,'pointer':{'node':'p','path':['p','col'],'x':1,'y':2}}}");
    session_pointer(session, w, true, 1, 2, HUD_NO_HANDLE);
    OK("state.get", "{'window':'main'}",
       "{'revision':16,'window':{'width':480,'height':320},"
       "'context':{'active':false,'focus':null,'pointer':{'node':null,'path':[],'x':1,'y':2}}}");
    /* Moving the pointer raises no revision. */
    OK("state.get", "{'window':'main','since':16}", "{'revision':16,'window':{}}");
    store_set(store, w, HUD_KEY_ACTIVE, hud_bool(true));
    session_pointer(session, w, false, 1, 2, HUD_NO_HANDLE);
    OK("state.get", "{'window':'main','since':16}",
       "{'revision':17,'window':{},'context':{'active':true,'focus':null,'pointer':null}}");
    /* A window that is gone. */
    session_pointer(session, window("nope"), true, 1, 2, HUD_NO_HANDLE);
    end();
}

#define CONTEXT_EVENT(revision, active, focus, pointer)                                              \
    "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':" revision ",'type':'context_changed'," \
    "'active':" active ",'focus':" focus ",'pointer':" pointer "}}"

/* context_changed: asked for in window.open, and sent only on a change. */
static void test_context_changed(void)
{
    begin();
    OK("hud.initialize", "{'protocol':1,'app':{'id':'test','name':'Test'}}",
       "{'protocol':1,'version':'" HUD_VERSION "','theme':'light'}");
    FAIL("window.open", "{'window':'main','title':'','width':1,'height':1,'events':'context_changed'}",
         "events: must be an array");
    FAIL("window.open", "{'window':'main','title':'','width':1,'height':1,'events':[1]}",
         "events[0]: must be a string");
    FAIL("window.open", "{'window':'main','title':'','width':1,'height':1,'events':['context_changed','click']}",
         "events[1]: unknown event 'click'");
    OK("window.open", "{'window':'quiet','title':'','width':480,'height':320}", "{'revision':4}");
    OK("window.open", "{'window':'main','title':'','width':480,'height':320,'events':['context_changed']}",
       "{'revision':5}");
    OK("view.set", CONTEXT_VIEW, "{'revision':17}");
    hud_handle w = window("main"), quiet = window("quiet");

    /* Inactive with nothing is where it starts. */
    EVENT(session_context(session, w), "");
    store_set(store, w, HUD_KEY_ACTIVE, hud_bool(true));
    store_set(store, quiet, HUD_KEY_ACTIVE, hud_bool(true));
    EVENT(session_context(session, quiet), "");
    EVENT(session_context(session, w), CONTEXT_EVENT("18", "true", "null", "null"));
    EVENT(session_context(session, w), "");
    /* The pointer: a change of named node, not of place. */
    session_pointer(session, w, true, 5, 5, node("main", "a"));
    EVENT(session_context(session, w), CONTEXT_EVENT("18", "true", "null", "{'node':'a','path':['a','col']}"));
    session_pointer(session, w, true, 6, 5, node("main", "a"));
    EVENT(session_context(session, w), "");
    session_pointer(session, w, true, 6, 5, node("main", "deep"));
    EVENT(session_context(session, w), CONTEXT_EVENT("18", "true", "null", "{'node':'deep','path':['deep','p','col']}"));
    session_pointer(session, w, true, 6, 5, store_parent(store, node("main", "deep")));
    EVENT(session_context(session, w), CONTEXT_EVENT("18", "true", "null", "{'node':'p','path':['p','col']}"));
    /* A change undone before hud looks sends nothing. */
    session_pointer(session, w, true, 6, 5, node("main", "a"));
    session_pointer(session, w, true, 6, 5, node("main", "p"));
    EVENT(session_context(session, w), "");
    session_pointer(session, w, false, 0, 0, HUD_NO_HANDLE);
    EVENT(session_context(session, w), CONTEXT_EVENT("18", "true", "null", "null"));
    /* Over the window but no named node is no change from outside it. */
    session_pointer(session, w, true, 0, 0, HUD_NO_HANDLE);
    EVENT(session_context(session, w), "");
    session_pointer(session, w, false, 0, 0, HUD_NO_HANDLE);
    /* The focus. */
    store_set(store, w, HUD_KEY_FOCUS, hud_handle_value(node("main", "a")));
    EVENT(session_context(session, w), CONTEXT_EVENT("19", "true", "{'node':'a','path':['a','col']}", "null"));
    store_set(store, w, HUD_KEY_ACTIVE, hud_bool(false));
    EVENT(session_context(session, w), CONTEXT_EVENT("20", "false", "{'node':'a','path':['a','col']}", "null"));
    store_set(store, w, HUD_KEY_FOCUS, hud_handle_value(HUD_NO_HANDLE));
    EVENT(session_context(session, w), CONTEXT_EVENT("21", "false", "null", "null"));
    EVENT(session_context(session, HUD_NO_HANDLE), "");
    /* The event does not disturb the next reply. */
    OK("state.get", "{'window':'quiet','since':5}", "{'revision':5,'window':{}}");
    end();
}

/* A placed node for context.near, with the clip of the node at clip. */
static hud_placed near_placed(const char *id, float x, float y, float width, float height, size_t clip)
{
    return (hud_placed){id ? node("main", id) : window("main"), {x, y, width, height}, clip, 0, 0, {0, 0}, false, {0, 0}};
}

static void near_ok(int at, const char *params, hud_placed *placed, size_t count, const char *result)
{
    hud_handle w;
    next_id++;
    request("context.near", params);
    check(at, sent, "");
    CHECK(session_near_pending(session, &w) && hud_handle_equal(w, window("main")));
    hud_str reply = session_near_reply(session, placed, count);
    snprintf(want, sizeof want, "{'jsonrpc':'2.0','id':%d,'result':%s}", next_id, result);
    unquote(want);
    expect(at, sent, reply, want);
    CHECK(!session_near_pending(session, &w));
    CHECK(session_near_reply(session, placed, count).len == 0);
}

#define NEAR_OK(params, placed, count, result) near_ok(__LINE__, params, placed, count, result)

static void test_context_near(void)
{
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'col','children':["
       "{'type':'box','id':'a'},{'type':'box','id':'b'},{'type':'box','id':'c'},{'type':'box'},"
       "{'type':'scroll','id':'s','children':[{'type':'box','id':'cut'}]}]}}",
       "{'revision':11}");
    hud_placed placed[] = {
        near_placed("col", 0, 0, 480, 320, HUD_NO_CLIP), near_placed("a", 100, 0, 10, 10, 0),
        near_placed("b", 0, 100, 10, 10, 0),             near_placed("c", 60, 60, 10, 10, 0),
        near_placed("c", 50, 50, 10, 10, 0),
        near_placed("s", 200, 200, 50, 50, 0),           near_placed("cut", 200, 260, 50, 50, 5),
    };
    placed[4].node = store_next_sibling(store, node("main", "c")); /* the box with no ID, nearer than c */
    hud_handle w = window("main");

    /* The pointer outside the window: none. */
    NEAR_OK("{'window':'main'}", placed, 7, "{'nodes':[]}");
    /* Inside: nearest first, ties in the order of the tree; col is under
       the pointer; one with no ID and one cut off are left out. */
    session_pointer(session, w, true, 3, 3, HUD_NO_HANDLE);
    NEAR_OK("{'window':'main','radius':1000}", placed, 7,
            "{'nodes':[{'node':'col','distance':0},{'node':'c','distance':80.61},{'node':'a','distance':97},"
            "{'node':'b','distance':97},{'node':'s','distance':278.6}]}");
    NEAR_OK("{'window':'main'}", placed, 7, "{'nodes':[{'node':'col','distance':0}]}");
    NEAR_OK("{'window':'main','radius':97}", placed, 7,
            "{'nodes':[{'node':'col','distance':0},{'node':'c','distance':80.61},{'node':'a','distance':97},"
            "{'node':'b','distance':97}]}");
    NEAR_OK("{'window':'main','radius':0}", placed, 7, "{'nodes':[{'node':'col','distance':0}]}");
    /* What a scroll's bars' strips cover is cut off too: cut shows only
       below 230, under a strip that takes the scroll's view to 220. */
    placed[6].rect.y = 230;
    for (int strip = 0; strip <= 30; strip += 30) {
        placed[5].strip[1] = (float)strip;
        next_id++;
        request("context.near", "{'window':'main','radius':1000}");
        check(__LINE__, sent, "");
        hud_str near = session_near_reply(session, placed, 7);
        bool listed = false;
        for (size_t i = 0; i + 5 <= near.len; i++)
            listed = listed || memcmp(near.data + i, "\"cut\"", 5) == 0;
        CHECK(listed == (strip == 0));
    }
    /* No more than 32. */
    hud_placed many[40];
    for (size_t i = 0; i < 40; i++)
        many[i] = near_placed("a", (float)i, 0, 1, 1, HUD_NO_CLIP);
    next_id++;
    request("context.near", "{'window':'main','radius':1000}");
    check(__LINE__, sent, "");
    hud_str reply = session_near_reply(session, many, 40);
    size_t entries = 0;
    for (size_t i = 0; i + 8 <= reply.len; i++)
        entries += memcmp(reply.data + i, "\"node\":", 7) == 0;
    CHECK(entries == 32);

    FAIL("context.near", "{'window':'main','radius':-1}", "radius: must be a number from 0 to 1000");
    FAIL("context.near", "{'window':'main','radius':1001}", "radius: must be a number from 0 to 1000");
    FAIL("context.near", "{'window':'main','radius':'5'}", "radius: must be a number from 0 to 1000");
    FAIL("context.near", "{'window':'nope'}", "window: unknown window 'nope'");
    FAIL("context.near", "{}", "window: required");
    FAIL("context.near", "{'window':'main','x':1}", "x: unknown member");
    CHECK(!session_near_pending(session, &w));
    /* Without an id nothing waits; the next request drops one waiting. */
    RAW("{'jsonrpc':'2.0','method':'context.near','params':{'window':'main'}}", "");
    CHECK(!session_near_pending(session, &w));
    next_id++;
    request("context.near", "{'window':'main'}");
    check(__LINE__, sent, "");
    OK("state.get", "{'window':'main','since':11}", "{'revision':11,'window':{}}");
    CHECK(!session_near_pending(session, &w));
    end();
}

/* tabs and tab (architecture 7.11): their properties, where they may be,
   the selection the host sets and reads, and the user's events. */
static void test_tabs(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'c','children':[{'type':'tabs','id':'t','selected':'b','padding':4,'gap':6,'background':'#FFFFFF',"
       "'color':'#000000','on':['selected','close'],'children':["
       "{'type':'tab','id':'a','title':'One','icon':'hud.close','closable':true,'padding':2,'gap':3,"
       "'background':'#FF0000','color':'#00FF00','radius':4,'border':{'width':1,'color':'#0000FF'},'children':[{'type':'box'}]},"
       "{'type':'tab','id':'b','disabled':true},{'type':'tab'}]},"
       "{'type':'tabs','id':'q','children':[{'type':'tab','id':'qa','closable':true}]}]}}",
       "{'revision':31}");
    hud_handle b = node("main", "b");
    CHECK(value("t", HUD_KEY_SELECTED)->type == HUD_VALUE_HANDLE &&
          hud_handle_equal(value("t", HUD_KEY_SELECTED)->as.handle, b));
    CHECK(number_is("t", HUD_KEY_PADDING, 4) && number_is("t", HUD_KEY_GAP, 6) &&
          number_is("t", HUD_KEY_BACKGROUND, 0xFFFFFFFF) && number_is("t", HUD_KEY_COLOR, 0x000000FF));
    CHECK(hud_value_equal(*value("t", HUD_KEY_ON_SELECTED), hud_bool(true)) &&
          hud_value_equal(*value("t", HUD_KEY_ON_CLOSE), hud_bool(true)));
    CHECK(hud_str_equal(value("a", HUD_KEY_TITLE)->as.string, HUD_STR("One")) &&
          hud_str_equal(value("a", HUD_KEY_IMAGE)->as.string, HUD_STR("hud.close")) &&
          hud_value_equal(*value("a", HUD_KEY_CLOSABLE), hud_bool(true)) &&
          hud_value_equal(*value("b", HUD_KEY_DISABLED), hud_bool(true)));
    CHECK(number_is("a", HUD_KEY_PADDING, 2) && number_is("a", HUD_KEY_GAP, 3) &&
          number_is("a", HUD_KEY_BACKGROUND, 0xFF0000FF) && number_is("a", HUD_KEY_COLOR, 0x00FF00FF) &&
          number_is("a", HUD_KEY_RADIUS, 4) && value("a", HUD_KEY_BORDER));
    /* Without since, every selection kept, by the host or as arranged:
       none for q yet, which has not been. */
    OK("state.get", "{'window':'main'}",
       "{'revision':31,'window':{'width':480,'height':320},'nodes':{'t':{'selected':'b'}},"
       "'context':{'active':false,'focus':null,'pointer':null}}");

    /* What is refused changes nothing. */
    snapshot("main", before);
    static const char *const bad[][2] = {
        {"{'selected':'zz'}", "ops[0].props.selected: no item of it has the id 'zz'"},
        {"{'selected':'t'}", "ops[0].props.selected: no item of it has the id 't'"},
        {"{'selected':1}", "ops[0].props.selected: must be an id, or null"},
        {"{'selected':''}", "ops[0].props.selected: must be an id, or null"},
        {"{'radius':4}", "ops[0].props.radius: not a property of tabs"},
        {"{'title':'x'}", "ops[0].props.title: not a property of tabs"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char params[256];
        snprintf(params, sizeof params, "{'window':'main','ops':[{'op':'set','node':'t','props':%s}]}", bad[i][0]);
        FAIL("view.patch", params, bad[i][1]);
    }
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'selected':'a'}}]}",
         "ops[0].props.selected: not a property of tab");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'closable':1}}]}",
         "ops[0].props.closable: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'title':5}}]}",
         "ops[0].props.title: must be a string");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'elevation':2}}]}",
         "ops[0].props.elevation: not a property of tab");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'tabs','id':'n','on':['click']}}]}",
         "ops[0].node.on[0]: tabs has no event 'click'");
    /* A tab only in a tabs, and only tabs in one. */
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'t','node':{'type':'box'}}]}",
         "ops[0].node.type: a child of a tabs must be a tab");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'a','node':{'type':'tab'}}]}",
         "ops[0].node.type: a tab must be a child of a tabs");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'a','node':{'type':'row','children':["
         "{'type':'tab'}]}}]}",
         "ops[0].node.children[0].type: a tab must be a child of a tabs");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'a'}]}",
         "ops[0].parent: a tab must be a child of a tabs");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'tab'}]}}",
         "root.children[0].type: a tab must be a child of a tabs");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'tabs','children':[{'type':'tab',"
         "'children':[{'type':'tab'}]}]}]}}",
         "root.children[0].children[0].children[0].type: a tab must be a child of a tabs");
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'tabs','children':["
         "{'type':'text','text':'x'}]}]}}",
         "root.children[0].children[0].type: a child of a tabs must be a tab");
    /* An item that is not a child: one deeper down, or in another window. */
    FAIL("view.set", "{'window':'main','root':{'type':'row','children':[{'type':'tabs','selected':'x','children':["
         "{'type':'tab','children':[{'type':'box','id':'x'}]}]}]}}",
         "root.children[0].selected: no item of it has the id 'x'");

    /* The host's selection, which state.get reports since it changed. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':'a'}}]}", "{'revision':32}");
    OK("state.get", "{'window':'main','since':31}", "{'revision':32,'window':{},'nodes':{'t':{'selected':'a'}}}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':null}}]}", "{'revision':33}");
    CHECK(value("t", HUD_KEY_SELECTED)->type == HUD_VALUE_HANDLE &&
          !store_exists(store, value("t", HUD_KEY_SELECTED)->as.handle));
    /* null is reported too, since it changed. */
    OK("state.get", "{'window':'main','since':32}", "{'revision':33,'window':{},'nodes':{'t':{'selected':null}}}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':null}}]}", "{'revision':33}");
    /* A tab moved or removed is selected no longer. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':'b'}},"
       "{'op':'remove','node':'b'}]}", "{'revision':35}");
    OK("state.get", "{'window':'main','since':33}", "{'revision':35,'window':{},'nodes':{'t':{'selected':null}}}");

    /* Events, only for what asked for them, and only the user's. */
    hud_handle a = node("main", "a");
    store_set(store, node("main", "t"), HUD_KEY_SELECTED, hud_handle_value(a));
    EVENT(session_selected(session, node("main", "t")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':36,'node':'t','type':'selected',"
          "'selected':'a'}}");
    EVENT(session_close(session, a),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':36,'node':'t','type':'close',"
          "'tab':'a'}}");
    CHECK(store_exists(store, a));
    store_set(store, node("main", "t"), HUD_KEY_SELECTED, hud_none());
    EVENT(session_selected(session, node("main", "t")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':37,'node':'t','type':'selected',"
          "'selected':null}}");
    EVENT(session_selected(session, node("main", "q")), "");
    EVENT(session_close(session, node("main", "qa")), "");
    EVENT(session_selected(session, a), "");
    EVENT(session_close(session, node("main", "t")), "");
    EVENT(session_selected(session, HUD_NO_HANDLE), "");
    EVENT(session_close(session, HUD_NO_HANDLE), "");
    end();
}

/* accordion and accordion_item (architecture 7.11): their properties,
   where they may be, open set by the host, single, state.get and the
   user's events. */
static void test_accordions(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'c','children':[{'type':'accordion','id':'acc','single':true,"
       "'padding':4,'gap':2,'background':'#FFFFFF','color':'#000000','children':["
       "{'type':'accordion_item','id':'a','title':'One','open':true,'grow':1,'padding':2,'gap':3,'background':'#FF0000',"
       "'color':'#00FF00','border':{'width':1,'color':'#0000FF'},'on':['open_changed'],'children':[{'type':'box'}]},"
       "{'type':'accordion_item','id':'b','disabled':true,'on':['open_changed']},{'type':'accordion_item','id':'x'}]}]}}",
       "{'revision':27}");
    CHECK(hud_value_equal(*value("acc", HUD_KEY_SINGLE), hud_bool(true)) && number_is("acc", HUD_KEY_PADDING, 4) &&
          number_is("acc", HUD_KEY_GAP, 2) && number_is("acc", HUD_KEY_BACKGROUND, 0xFFFFFFFF) &&
          number_is("acc", HUD_KEY_COLOR, 0x000000FF));
    CHECK(hud_str_equal(value("a", HUD_KEY_TITLE)->as.string, HUD_STR("One")) &&
          hud_value_equal(*value("a", HUD_KEY_OPEN), hud_bool(true)) && number_is("a", HUD_KEY_GROW, 1) &&
          hud_value_equal(*value("b", HUD_KEY_DISABLED), hud_bool(true)));
    CHECK(number_is("a", HUD_KEY_PADDING, 2) && number_is("a", HUD_KEY_GAP, 3) &&
          number_is("a", HUD_KEY_BACKGROUND, 0xFF0000FF) && number_is("a", HUD_KEY_COLOR, 0x00FF00FF) &&
          value("a", HUD_KEY_BORDER) && hud_value_equal(*value("a", HUD_KEY_ON_OPEN_CHANGED), hud_bool(true)));
    /* The open item is reported, the others not until opened or closed,
       and an accordion has no selection to report. */
    OK("state.get", "{'window':'main'}",
       "{'revision':27,'window':{'width':480,'height':320},'nodes':{'a':{'open':true}},"
       "'context':{'active':false,'focus':null,'pointer':null}}");

    /* What is refused changes nothing. */
    snapshot("main", before);
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'acc','props':{'selected':'a'}}]}",
         "ops[0].props.selected: not a property of accordion");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'acc','props':{'single':1}}]}",
         "ops[0].props.single: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'open':'yes'}}]}",
         "ops[0].props.open: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'radius':2}}]}",
         "ops[0].props.radius: not a property of accordion_item");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'open_size':20}}]}",
         "ops[0].props.open_size: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'c','props':{'open':true}}]}",
         "ops[0].props.open: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'acc','node':{'type':'text','text':'x'}}]}",
         "ops[0].node.type: a child of an accordion must be an accordion_item");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'accordion_item'}}]}",
         "ops[0].node.type: an accordion_item must be a child of an accordion");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'a','node':{'type':'accordion_item'}}]}",
         "ops[0].node.type: an accordion_item must be a child of an accordion");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'a','parent':'c'}]}",
         "ops[0].parent: an accordion_item must be a child of an accordion");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'accordion','children':["
         "{'type':'tab'}]}}]}",
         "ops[0].node.children[0].type: a tab must be a child of a tabs");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* An open item moves to another accordion with its open, and back, to
       the end. */
    OK("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'accordion','id':'acc2'}},"
       "{'op':'move','node':'a','parent':'acc2'},{'op':'move','node':'a','parent':'acc'}]}", "{'revision':30}");
    /* The host opens one in a single accordion: the other closes, without
       an event, and both are reported. Closing changes nothing else. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'x','props':{'open':true}}]}", "{'revision':34}");
    CHECK(hud_value_equal(*value("a", HUD_KEY_OPEN), hud_bool(false)) &&
          hud_value_equal(*value("x", HUD_KEY_OPEN), hud_bool(true)));
    OK("state.get", "{'window':'main','since':30}",
       "{'revision':34,'window':{},'nodes':{'x':{'open':true},'a':{'open':false}}}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'x','props':{'open':false}}]}", "{'revision':35}");
    OK("state.get", "{'window':'main','since':34}", "{'revision':35,'window':{},'nodes':{'x':{'open':false}}}");
    /* Not single: both open. Set again while open, nothing closes. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'acc','props':{'single':false}},"
       "{'op':'set','node':'a','props':{'open':true}},{'op':'set','node':'x','props':{'open':true}},"
       "{'op':'set','node':'acc','props':{'single':true}},{'op':'set','node':'a','props':{'title':'Again'}}]}",
       "{'revision':40}");
    CHECK(hud_value_equal(*value("a", HUD_KEY_OPEN), hud_bool(true)) &&
          hud_value_equal(*value("x", HUD_KEY_OPEN), hud_bool(true)));
    /* Opening and closing by the host move it, as a section's does. */
    CHECK(value("a", HUD_KEY_OPENING) && value("x", HUD_KEY_OPENING));

    /* Events, for what asked, with the open_changed payload. */
    EVENT(session_open_changed(session, node("main", "a"), true),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':40,'node':'a','type':'open_changed',"
          "'open':true}}");
    EVENT(session_open_changed(session, node("main", "x"), true), "");
    end();
}

/* Trees: items in a tree or in each other, the selection at any depth or
   none, and open on items, reported by state.get. */
static void test_trees(void)
{
    char before[SNAPSHOT_SIZE], after[SNAPSHOT_SIZE];
    begin_main();
    OK("view.set",
       "{'window':'main','root':{'type':'column','id':'c','children':[{'type':'tree','id':'t','selected':'a1',"
       "'indent':10,'padding':4,'gap':2,'background':'#FFFFFF','color':'#000000','on':['selected','activated'],"
       "'children':[{'type':'tree_item','id':'a','open':true,'padding':2,'gap':3,'radius':4,'background':'#FF0000',"
       "'color':'#00FF00','on':['open_changed'],'children':[{'type':'text','text':'A'},"
       "{'type':'tree_item','id':'a1','expandable':true},{'type':'tree_item','id':'a2','disabled':true}]},"
       "{'type':'tree_item','id':'b'}]}]}}",
       "{'revision':29}");
    CHECK(number_is("t", HUD_KEY_INDENT, 10) && number_is("t", HUD_KEY_PADDING, 4) && number_is("t", HUD_KEY_GAP, 2) &&
          number_is("t", HUD_KEY_BACKGROUND, 0xFFFFFFFF) && number_is("t", HUD_KEY_COLOR, 0x000000FF) &&
          hud_value_equal(*value("t", HUD_KEY_ON_ACTIVATED), hud_bool(true)));
    CHECK(hud_handle_equal(value("t", HUD_KEY_SELECTED)->as.handle, node("main", "a1")));
    CHECK(hud_value_equal(*value("a", HUD_KEY_OPEN), hud_bool(true)) && number_is("a", HUD_KEY_PADDING, 2) &&
          number_is("a", HUD_KEY_GAP, 3) && number_is("a", HUD_KEY_RADIUS, 4) &&
          number_is("a", HUD_KEY_BACKGROUND, 0xFF0000FF) && number_is("a", HUD_KEY_COLOR, 0x00FF00FF) &&
          hud_value_equal(*value("a1", HUD_KEY_EXPANDABLE), hud_bool(true)) &&
          hud_value_equal(*value("a2", HUD_KEY_DISABLED), hud_bool(true)));
    OK("state.get", "{'window':'main'}",
       "{'revision':29,'window':{'width':480,'height':320},'nodes':{'t':{'selected':'a1'},'a':{'open':true}},"
       "'context':{'active':false,'focus':null,'pointer':null}}");

    /* What is refused changes nothing. */
    snapshot("main", before);
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':'c'}}]}",
         "ops[0].props.selected: no item of it has the id 'c'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':'nope'}}]}",
         "ops[0].props.selected: no item of it has the id 'nope'");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'indent':-1}}]}",
         "ops[0].props.indent: must be a number from 0 to 1000000");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'open':true}}]}",
         "ops[0].props.open: needs the parent to be a dock");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'expandable':1}}]}",
         "ops[0].props.expandable: must be true or false");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'set','node':'a','props':{'title':'x'}}]}",
         "ops[0].props.title: not a property of tree_item");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'t','node':{'type':'text','text':'x'}}]}",
         "ops[0].node.type: a child of a tree must be a tree_item");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'c','node':{'type':'tree_item'}}]}",
         "ops[0].node.type: a tree_item must be a child of a tree or a tree_item");
    FAIL("view.patch", "{'window':'main','ops':[{'op':'move','node':'b','parent':'c'}]}",
         "ops[0].parent: a tree_item must be a child of a tree or a tree_item");
    snapshot("main", after);
    CHECK(strcmp(before, after) == 0);

    /* Items go in items, and with any other nodes. */
    OK("view.patch", "{'window':'main','ops':[{'op':'insert','parent':'a1','node':{'type':'tree_item','id':'a1x',"
       "'children':[{'type':'button','children':[{'type':'text','text':'x'}]}]}},{'op':'move','node':'b','parent':'a1'}]}",
       "{'revision':34}");
    /* Selected deep, or none, and reported with since. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':'a1x'}}]}", "{'revision':35}");
    CHECK(hud_handle_equal(value("t", HUD_KEY_SELECTED)->as.handle, node("main", "a1x")));
    OK("state.get", "{'window':'main','since':34}", "{'revision':35,'window':{},'nodes':{'t':{'selected':'a1x'}}}");
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'t','props':{'selected':null}}]}", "{'revision':36}");
    CHECK(value("t", HUD_KEY_SELECTED)->type == HUD_VALUE_HANDLE &&
          !store_exists(store, value("t", HUD_KEY_SELECTED)->as.handle));
    OK("state.get", "{'window':'main','since':35}", "{'revision':36,'window':{},'nodes':{'t':{'selected':null}}}");
    /* Opened by the host, and reported. */
    OK("view.patch", "{'window':'main','ops':[{'op':'set','node':'a1','props':{'open':true}}]}", "{'revision':37}");
    OK("state.get", "{'window':'main','since':36}", "{'revision':37,'window':{},'nodes':{'a1':{'open':true}}}");

    /* Events, for what asked. */
    store_set(store, node("main", "t"), HUD_KEY_SELECTED, hud_handle_value(node("main", "a1")));
    EVENT(session_selected(session, node("main", "t")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':38,'node':'t','type':'selected',"
          "'selected':'a1'}}");
    EVENT(session_activated(session, node("main", "t"), node("main", "a1x")),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':38,'node':'t','type':'activated',"
          "'item':'a1x'}}");
    EVENT(session_open_changed(session, node("main", "a"), false),
          "{'jsonrpc':'2.0','method':'event','params':{'window':'main','revision':38,'node':'a','type':'open_changed',"
          "'open':false}}");
    EVENT(session_open_changed(session, node("main", "a1"), true), "");
    store_set(store, node("main", "t"), HUD_KEY_ON_ACTIVATED, hud_none());
    EVENT(session_activated(session, node("main", "t"), node("main", "a1x")), "");
    end();
}

int main(void)
{
    test_example();
    test_text();
    test_sections();
    test_depth();
    test_state_rules();
    test_initialize_errors();
    test_initialize_style();
    test_style_messages();
    test_window();
    test_title_bar();
    test_transparent();
    test_view_set();
    test_patch();
    test_patch_errors();
    test_state_get();
    test_window_snapshot();
    test_snapshot_sizes();
    test_notifications();
    test_windows_share_ids();
    test_hostile_text();
    test_hostile_sheets();
    test_events();
    test_system_theme();
    test_resizable();
    test_open();
    test_drag_and_drop();
    test_assets();
    test_image_node();
    test_scroll();
    test_font();
    test_focus_set();
    test_pointer();
    test_context_changed();
    test_context_near();
    test_tabs();
    test_accordions();
    test_trees();
    return 0;
}
