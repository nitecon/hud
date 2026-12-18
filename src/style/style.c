#include "style.h"
#include "store.h"

#include <stdlib.h>
#include <string.h>

enum {
    MAX_NAME = 64,
    MAX_SHEETS = 64,
    MAX_IMPORTS = 16,
    MAX_TOKENS = 256,
    MAX_STYLES = 256,
    MAX_DEPTH = 8,   /* levels of imports */
    MAX_FLAT = 4096, /* tokens, and styles, of a sheet with its imports */
    MAX_REACHED = 256, /* sheets a sheet imports, directly or not, each as often as it is imported */
    MAX_EXTENDS = 16
};

static const hud_property window_properties[] = {
    {HUD_STR("background"), HUD_KEY_BACKGROUND, HUD_PROPERTY_COLOR},
    {HUD_STR("color"), HUD_KEY_COLOR, HUD_PROPERTY_COLOR},
    {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
};

const hud_type style_window_type = {
    .id = HUD_WINDOW_TYPE,
    .name = HUD_STR("window"),
    .has_children = true,
    .properties = window_properties,
    .property_count = sizeof window_properties / sizeof *window_properties,
};

/* A value of a style, for a state or for none, WIDGET_NORMAL. A string is
   the name of a token. */
typedef struct {
    uint16_t key, state;
    hud_value value;
} pair;

typedef struct {
    hud_str name, extends; /* extends is empty for none */
    pair *pairs;
    size_t count;
} entry;

typedef struct {
    hud_str name;
    uint32_t color;
    size_t order; /* in a flat sheet: later ones replace earlier ones of the same name */
} token;

typedef struct {
    hud_str local, sheet;
} import;

/* A sheet as it was given. Strings are owned. */
typedef struct {
    hud_str name;
    import imports[MAX_IMPORTS];
    size_t import_count;
    token *tokens[3]; /* for every theme, then light and dark */
    size_t token_count[3];
    entry *styles;
    size_t style_count;
} sheet;

/* A sheet worked out for the theme: every token and style it reaches, by the
   names it knows them by, sorted by name. Styles hold what they extend, and
   colors in place of tokens, and have every value for each state, with the
   plain ones where the state has none. */
typedef struct {
    token *tokens;
    size_t token_count;
    entry *styles;
    size_t style_count;
} flat;

struct hud_style {
    sheet *sheets[MAX_SHEETS];
    size_t count;
    hud_str use;
    style_theme theme;
    sheet *building; /* between style_sheet_begin and style_sheet_end */
    int state;       /* what style_value gives values for */
    hud_str fault;   /* the style style_sheet_end last named */
    bool in_transaction;
    sheet *saved[MAX_SHEETS];
    size_t saved_count;
    hud_str saved_use;
    style_theme saved_theme;
    uint64_t saved_revision;
    flat used, own; /* the sheet in use, and "hud" with the tokens as the sheet in use has them */
    uint64_t revision;
};

/* Strings */

static const hud_str empty = {"", 0};

static hud_str join(hud_str a, hud_str b)
{
    char *data = hud_realloc(NULL, a.len + b.len + 1, 1);
    if (a.len)
        memcpy(data, a.data, a.len);
    if (b.len)
        memcpy(data + a.len, b.data, b.len);
    return (hud_str){data, a.len + b.len};
}

static hud_str copy(hud_str s)
{
    return join(empty, s);
}

static void release(hud_str s)
{
    if (s.data != empty.data)
        free((void *)(uintptr_t)s.data);
}

static int compare(hud_str a, hud_str b)
{
    size_t n = a.len < b.len ? a.len : b.len;
    int c = n ? memcmp(a.data, b.data, n) : 0;
    if (c)
        return c;
    return a.len < b.len ? -1 : a.len > b.len;
}

static bool valid_name(hud_str name)
{
    return name.len >= 1 && name.len <= MAX_NAME;
}

#define NAMES "must be 1 to 64 bytes"

/* Freeing */

static void free_entry(entry *e)
{
    release(e->name);
    release(e->extends);
    for (size_t i = 0; i < e->count; i++)
        if (e->pairs[i].value.type == HUD_VALUE_STRING)
            release(e->pairs[i].value.as.string);
    free(e->pairs);
}

static void free_sheet(sheet *sh)
{
    if (!sh)
        return;
    release(sh->name);
    for (size_t i = 0; i < sh->import_count; i++) {
        release(sh->imports[i].local);
        release(sh->imports[i].sheet);
    }
    for (int t = 0; t < 3; t++) {
        for (size_t i = 0; i < sh->token_count[t]; i++)
            release(sh->tokens[t][i].name);
        free(sh->tokens[t]);
    }
    for (size_t i = 0; i < sh->style_count; i++)
        free_entry(&sh->styles[i]);
    free(sh->styles);
    free(sh);
}

static void free_flat(flat *f)
{
    for (size_t i = 0; i < f->token_count; i++)
        release(f->tokens[i].name);
    for (size_t i = 0; i < f->style_count; i++)
        free_entry(&f->styles[i]);
    free(f->tokens);
    free(f->styles);
    *f = (flat){0};
}

/* Finding */

static sheet *find_sheet(const hud_style *style, hud_str name)
{
    for (size_t i = 0; i < style->count; i++)
        if (hud_str_equal(style->sheets[i]->name, name))
            return style->sheets[i];
    return NULL;
}

/* The import whose local name and "." start the name, setting *rest to what
   follows, or NULL. */
static const import *import_of(const sheet *sh, hud_str name, hud_str *rest)
{
    for (size_t i = 0; i < sh->import_count; i++) {
        hud_str local = sh->imports[i].local;
        if (name.len > local.len + 1 && name.data[local.len] == '.' && memcmp(name.data, local.data, local.len) == 0) {
            *rest = (hud_str){name.data + local.len + 1, name.len - local.len - 1};
            return &sh->imports[i];
        }
    }
    return NULL;
}

static const token *find_own_token(const sheet *sh, int list, hud_str name)
{
    for (size_t i = 0; i < sh->token_count[list]; i++)
        if (hud_str_equal(sh->tokens[list][i].name, name))
            return &sh->tokens[list][i];
    return NULL;
}

static const entry *find_own_style(const sheet *sh, hud_str name)
{
    for (size_t i = 0; i < sh->style_count; i++)
        if (hud_str_equal(sh->styles[i].name, name))
            return &sh->styles[i];
    return NULL;
}

/* Whether the sheet has the token, or style, of its own or through its
   imports. Imports are never circular, and depth bounds the search anyway. */
static bool has_name(const hud_style *style, const sheet *sh, hud_str name, bool is_token, int depth)
{
    if (is_token ? find_own_token(sh, 0, name) != NULL : find_own_style(sh, name) != NULL)
        return true;
    hud_str rest;
    const import *in = import_of(sh, name, &rest);
    const sheet *imported = in ? find_sheet(style, in->sheet) : NULL;
    return imported && depth < MAX_DEPTH && has_name(style, imported, rest, is_token, depth + 1);
}

/* Whether the sheet imports the named one, directly or not. */
static bool imports_sheet(const hud_style *style, const sheet *sh, hud_str name, int depth)
{
    for (size_t i = 0; i < sh->import_count && depth <= MAX_DEPTH; i++) {
        const sheet *imported = find_sheet(style, sh->imports[i].sheet);
        if (hud_str_equal(sh->imports[i].sheet, name) ||
            (imported && imports_sheet(style, imported, name, depth + 1)))
            return true;
    }
    return false;
}

/* By name, in a flat sheet: binary searches. */

static const token *find_token(const flat *f, hud_str name)
{
    size_t lo = 0, hi = f->token_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int c = compare(f->tokens[mid].name, name);
        if (c == 0)
            return &f->tokens[mid];
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

static const entry *find_style(const flat *f, hud_str name)
{
    size_t lo = 0, hi = f->style_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int c = compare(f->styles[mid].name, name);
        if (c == 0)
            return &f->styles[mid];
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

/* Working out */

static void add_pair(entry *e, uint16_t key, int state, hud_value value)
{
    e->pairs = hud_realloc(e->pairs, e->count + 1, sizeof *e->pairs);
    e->pairs[e->count++] = (pair){key, (uint16_t)state, value};
}

static const pair *find_pair(const entry *e, uint16_t key, int state)
{
    for (size_t i = 0; i < e->count; i++)
        if (e->pairs[i].key == key && e->pairs[i].state == state)
            return &e->pairs[i];
    return NULL;
}

/* Adds what the sheet reaches to the flat sheet, with the prefix in front of
   every name: its imports first, so that its own tokens replace theirs. */
static void flatten_sheet(const hud_style *style, const sheet *sh, hud_str prefix, int depth, flat *out,
                          size_t *order)
{
    for (size_t i = 0; i < sh->import_count && depth < MAX_DEPTH; i++) {
        const sheet *imported = find_sheet(style, sh->imports[i].sheet);
        if (!imported)
            continue;
        hud_str local = join(prefix, sh->imports[i].local), inner = join(local, HUD_STR("."));
        flatten_sheet(style, imported, inner, depth + 1, out, order);
        release(local);
        release(inner);
    }
    int lists[] = {0, (int)style->theme + 1};
    for (int l = 0; l < 2; l++) {
        size_t n = sh->token_count[lists[l]];
        out->tokens = hud_realloc(out->tokens, out->token_count + n, sizeof *out->tokens);
        for (size_t i = 0; i < n; i++) {
            const token *t = &sh->tokens[lists[l]][i];
            out->tokens[out->token_count++] = (token){join(prefix, t->name), t->color, (*order)++};
        }
    }
    out->styles = hud_realloc(out->styles, out->style_count + sh->style_count, sizeof *out->styles);
    for (size_t i = 0; i < sh->style_count; i++) {
        const entry *e = &sh->styles[i];
        entry *f = &out->styles[out->style_count++];
        *f = (entry){join(prefix, e->name), e->extends.len ? join(prefix, e->extends) : empty, NULL, 0};
        for (size_t k = 0; k < e->count; k++) {
            hud_value v = e->pairs[k].value;
            if (v.type == HUD_VALUE_STRING)
                v.as.string = join(prefix, v.as.string);
            add_pair(f, e->pairs[k].key, e->pairs[k].state, v);
        }
    }
}

static int by_name_then_order(const void *a, const void *b)
{
    const token *x = a, *y = b;
    int c = compare(x->name, y->name);
    if (c)
        return c;
    return x->order < y->order ? -1 : x->order > y->order;
}

static int by_name(const void *a, const void *b)
{
    return compare(((const entry *)a)->name, ((const entry *)b)->name);
}

/* Works out the named sheet for the theme. A missing sheet gives an empty
   one, and so do names that are missing: a style they extend, or a token.
   With an outer flat sheet, which has this one's names after the prefix, the
   tokens are the colors they have there. */
static void flatten(const hud_style *style, hud_str name, const flat *outer, hud_str prefix, flat *out)
{
    free_flat(out);
    const sheet *sh = find_sheet(style, name);
    if (!sh)
        return;
    size_t order = 0;
    flatten_sheet(style, sh, empty, 0, out, &order);

    /* Of the tokens of one name, the last given wins. */
    if (out->token_count)
        qsort(out->tokens, out->token_count, sizeof *out->tokens, by_name_then_order);
    size_t kept = 0;
    for (size_t i = 0; i < out->token_count; i++) {
        if (i + 1 < out->token_count && hud_str_equal(out->tokens[i].name, out->tokens[i + 1].name)) {
            release(out->tokens[i].name);
            continue;
        }
        out->tokens[kept++] = out->tokens[i];
    }
    out->token_count = kept;
    for (size_t i = 0; outer && i < kept; i++) {
        hud_str there = join(prefix, out->tokens[i].name);
        const token *t = find_token(outer, there);
        if (t)
            out->tokens[i].color = t->color;
        release(there);
    }
    if (out->style_count)
        qsort(out->styles, out->style_count, sizeof *out->styles, by_name);

    /* For each state, each style takes what it does not set from those it
       extends, nearest first. In each of them, the state's values come
       before the plain ones, and for pressed the hovered ones between. Then
       tokens become colors. Focused and selected have no other state
       between. */
    static const int levels[][4] = {
        [WIDGET_NORMAL] = {WIDGET_NORMAL, -1},
        [WIDGET_HOVERED] = {WIDGET_HOVERED, WIDGET_NORMAL, -1},
        [WIDGET_PRESSED] = {WIDGET_PRESSED, WIDGET_HOVERED, WIDGET_NORMAL, -1},
        [WIDGET_DISABLED] = {WIDGET_DISABLED, WIDGET_NORMAL, -1},
        [STYLE_FOCUSED] = {STYLE_FOCUSED, WIDGET_NORMAL, -1},
        [STYLE_SELECTED] = {STYLE_SELECTED, WIDGET_NORMAL, -1},
    };
    pair **merged = hud_realloc(NULL, out->style_count ? out->style_count : 1, sizeof *merged);
    size_t *counts = hud_realloc(NULL, out->style_count ? out->style_count : 1, sizeof *counts);
    for (size_t i = 0; i < out->style_count; i++) {
        entry e = {0};
        for (int state = WIDGET_NORMAL; state <= STYLE_SELECTED; state++) {
            const entry *from = &out->styles[i];
            for (int steps = 0; from && steps <= MAX_DEPTH * MAX_EXTENDS; steps++) {
                for (const int *level = levels[state]; *level >= 0; level++)
                    for (size_t k = 0; k < from->count; k++) {
                        if (from->pairs[k].state != *level || find_pair(&e, from->pairs[k].key, state))
                            continue;
                        hud_value v = from->pairs[k].value;
                        if (v.type == HUD_VALUE_STRING) {
                            const token *t = find_token(out, v.as.string);
                            v = t ? hud_number(t->color) : hud_none();
                        }
                        add_pair(&e, from->pairs[k].key, state, v);
                    }
                from = from->extends.len ? find_style(out, from->extends) : NULL;
            }
        }
        merged[i] = e.pairs;
        counts[i] = e.count;
    }
    for (size_t i = 0; i < out->style_count; i++) {
        entry *e = &out->styles[i];
        for (size_t k = 0; k < e->count; k++)
            if (e->pairs[k].value.type == HUD_VALUE_STRING)
                release(e->pairs[k].value.as.string);
        free(e->pairs);
        e->pairs = merged[i];
        e->count = counts[i];
    }
    free(merged);
    free(counts);
}

/* What the sheet puts in front of the names of "hud", through the first of
   its imports that leads there, or empty if none does. Owned. */
static hud_str prefix_of_hud(const hud_style *style, const sheet *sh)
{
    for (size_t i = 0; sh && i < sh->import_count; i++) {
        bool direct = hud_str_equal(sh->imports[i].sheet, HUD_STR("hud"));
        hud_str rest = direct ? empty : prefix_of_hud(style, find_sheet(style, sh->imports[i].sheet));
        if (!direct && !rest.len)
            continue;
        hud_str local = join(sh->imports[i].local, HUD_STR(".")), whole = join(local, rest);
        release(local);
        release(rest);
        return whole;
    }
    return empty;
}

static void changed(hud_style *style)
{
    flatten(style, style->use, NULL, empty, &style->used);
    /* hud's defaults follow the tokens of "hud" that the sheet in use replaces. */
    hud_str prefix = prefix_of_hud(style, find_sheet(style, style->use));
    flatten(style, HUD_STR("hud"), prefix.len ? &style->used : NULL, prefix, &style->own);
    release(prefix);
    style->revision++;
}

/* Lifetime */

hud_style *style_new(void)
{
    hud_style *style = hud_realloc(NULL, 1, sizeof *style);
    *style = (hud_style){.use = copy(HUD_STR("hud")), .fault = empty, .saved_use = empty};
    return style;
}

void style_free(hud_style *style)
{
    if (!style)
        return;
    if (style->in_transaction)
        style_commit(style);
    for (size_t i = 0; i < style->count; i++)
        free_sheet(style->sheets[i]);
    free_sheet(style->building);
    free_flat(&style->used);
    free_flat(&style->own);
    release(style->use);
    release(style->fault);
    free(style);
}

/* Transactions */

static bool listed(sheet *const *list, size_t count, const sheet *sh)
{
    for (size_t i = 0; i < count; i++)
        if (list[i] == sh)
            return true;
    return false;
}

/* Frees a sheet taken out of the list, unless a rollback may need it. */
static void drop(hud_style *style, sheet *sh)
{
    if (!style->in_transaction || !listed(style->saved, style->saved_count, sh))
        free_sheet(sh);
}

void style_begin(hud_style *style)
{
    memcpy(style->saved, style->sheets, style->count * sizeof *style->sheets);
    style->saved_count = style->count;
    style->saved_use = copy(style->use);
    style->saved_theme = style->theme;
    style->saved_revision = style->revision;
    style->in_transaction = true;
}

void style_commit(hud_style *style)
{
    for (size_t i = 0; i < style->saved_count; i++)
        if (!listed(style->sheets, style->count, style->saved[i]))
            free_sheet(style->saved[i]);
    release(style->saved_use);
    style->saved_use = empty;
    style->in_transaction = false;
}

void style_rollback(hud_style *style)
{
    free_sheet(style->building);
    style->building = NULL;
    for (size_t i = 0; i < style->count; i++)
        if (!listed(style->saved, style->saved_count, style->sheets[i]))
            free_sheet(style->sheets[i]);
    memcpy(style->sheets, style->saved, style->saved_count * sizeof *style->sheets);
    style->count = style->saved_count;
    release(style->use);
    style->use = style->saved_use;
    style->saved_use = empty;
    style->theme = style->saved_theme;
    style->in_transaction = false;
    /* What is in use is as it was, and so is its revision. */
    if (style->revision != style->saved_revision) {
        changed(style);
        style->revision = style->saved_revision;
    }
}

/* Giving a sheet */

/* Drops the sheet being given, returning the problem. */
static const char *fail(hud_style *style, const char *problem)
{
    free_sheet(style->building);
    style->building = NULL;
    return problem;
}

const char *style_sheet_begin(hud_style *style, hud_str name)
{
    fail(style, NULL);
    if (!valid_name(name))
        return "names " NAMES;
    if (!find_sheet(style, name) && style->count == MAX_SHEETS)
        return "too many style sheets: at most 64 are loaded";
    style->building = hud_realloc(NULL, 1, sizeof *style->building);
    *style->building = (sheet){.name = copy(name)};
    style->state = WIDGET_NORMAL;
    return NULL;
}

const char *style_import(hud_style *style, hud_str local, hud_str name)
{
    sheet *b = style->building;
    if (b->import_count == MAX_IMPORTS)
        return fail(style, "too many imports: at most 16");
    if (!valid_name(local) || memchr(local.data, '.', local.len))
        return fail(style, "local names " NAMES ", without \".\"");
    for (size_t i = 0; i < b->import_count; i++)
        if (hud_str_equal(b->imports[i].local, local))
            return fail(style, "given twice");
    if (hud_str_equal(name, b->name))
        return fail(style, "a sheet cannot import itself");
    const sheet *imported = find_sheet(style, name);
    if (!imported)
        return fail(style, "not a loaded style sheet");
    if (imports_sheet(style, imported, b->name, 0))
        return fail(style, "would make imports circular");
    b->imports[b->import_count++] = (import){copy(local), copy(name)};
    return NULL;
}

const char *style_token(hud_style *style, int theme, hud_str name, uint32_t color)
{
    sheet *b = style->building;
    int list = theme + 1;
    if (!valid_name(name))
        return fail(style, "names " NAMES);
    if (b->token_count[list] == MAX_TOKENS)
        return fail(style, "too many tokens: at most 256");
    hud_str rest;
    const import *in = import_of(b, name, &rest);
    const sheet *imported = in ? find_sheet(style, in->sheet) : NULL;
    if (list == 0 && in && !(imported && has_name(style, imported, rest, true, 1)))
        return fail(style, "not a token of the imported sheet");
    if (list > 0 && !has_name(style, b, name, true, 0))
        return fail(style, "not a token of this sheet");
    if (find_own_token(b, list, name))
        return fail(style, "given twice");
    b->tokens[list] = hud_realloc(b->tokens[list], b->token_count[list] + 1, sizeof *b->tokens[list]);
    b->tokens[list][b->token_count[list]++] = (token){copy(name), color, 0};
    return NULL;
}

const char *style_define(hud_style *style, hud_str name, hud_str extends)
{
    sheet *b = style->building;
    hud_str rest;
    if (b->style_count == MAX_STYLES)
        return fail(style, "too many styles: at most 256");
    if (!valid_name(name))
        return fail(style, "names " NAMES);
    if (import_of(b, name, &rest))
        return fail(style, "must not start with the local name of an import");
    if (find_own_style(b, name))
        return fail(style, "given twice");
    b->styles = hud_realloc(b->styles, b->style_count + 1, sizeof *b->styles);
    b->styles[b->style_count++] = (entry){copy(name), extends.len ? copy(extends) : empty, NULL, 0};
    style->state = WIDGET_NORMAL;
    return NULL;
}

const char *style_state(hud_style *style, int state)
{
    sheet *b = style->building;
    if (!b || !b->style_count)
        return fail(style, "no style is started");
    if (state != WIDGET_HOVERED && state != WIDGET_PRESSED && state != WIDGET_DISABLED && state != STYLE_FOCUSED &&
        state != STYLE_SELECTED)
        return fail(style, "not a state a style has");
    style->state = state;
    return NULL;
}

const char *style_value(hud_style *style, uint16_t key, hud_value value)
{
    sheet *b = style->building;
    entry *e = &b->styles[b->style_count - 1];
    if (value.type == HUD_VALUE_STRING) {
        if (!has_name(style, b, value.as.string, true, 0))
            return fail(style, "not a token of this sheet");
        value.as.string = copy(value.as.string);
    }
    pair *old = (pair *)(uintptr_t)find_pair(e, key, style->state);
    if (old) {
        if (old->value.type == HUD_VALUE_STRING)
            release(old->value.as.string);
        old->value = value;
    } else {
        add_pair(e, key, style->state, value);
    }
    return NULL;
}

/* Checks what the extends of the sheet being given lead to, setting the
   fault to the style at fault. */
static const char *check_extends(hud_style *style)
{
    const sheet *b = style->building;
    for (size_t i = 0; i < b->style_count; i++) {
        const entry *e = &b->styles[i];
        release(style->fault);
        style->fault = copy(e->name);
        if (e->extends.len && !has_name(style, b, e->extends, false, 0))
            return "extends no style of this sheet or its imports";
        size_t steps = 0;
        for (const entry *at = e; at->extends.len && (at = find_own_style(b, at->extends)) != NULL;) {
            if (at == e)
                return "extends itself, through the styles it extends";
            if (++steps > MAX_EXTENDS)
                return "has more than 16 levels of extends";
        }
    }
    release(style->fault);
    style->fault = empty;
    return NULL;
}

/* What each sheet reaches through its imports. */
typedef struct {
    int state; /* 0 not measured, 1 being measured, 2 done */
    size_t depth, sheets, tokens, styles;
} measure;

static const char *measure_sheet(const hud_style *style, size_t index, measure *m)
{
    measure *own = &m[index];
    if (own->state == 2)
        return NULL;
    if (own->state == 1)
        return "would make imports circular";
    const sheet *sh = style->sheets[index];
    own->state = 1;
    own->tokens = sh->token_count[0];
    own->styles = sh->style_count;
    for (size_t i = 0; i < sh->import_count; i++) {
        size_t k = 0;
        while (k < style->count && !hud_str_equal(style->sheets[k]->name, sh->imports[i].sheet))
            k++;
        if (k == style->count)
            continue;
        const char *problem = measure_sheet(style, k, m);
        if (problem)
            return problem;
        own->depth = own->depth > m[k].depth + 1 ? own->depth : m[k].depth + 1;
        own->sheets += m[k].sheets + 1;
        own->tokens += m[k].tokens;
        own->styles += m[k].styles;
        /* Stopping early keeps the sums from growing without bound. */
        if (own->depth > MAX_DEPTH)
            return "would make imports more than 8 levels deep";
        if (own->sheets > MAX_REACHED)
            return "would make a sheet import more than 256 sheets, with those they import";
        if (own->tokens > MAX_FLAT || own->styles > MAX_FLAT)
            return "would make a sheet have more than 4096 tokens or styles with its imports";
    }
    own->state = 2;
    return NULL;
}

const char *style_sheet_end(hud_style *style, hud_str *at)
{
    *at = empty;
    const char *problem = check_extends(style);
    if (problem) {
        *at = style->fault;
        return fail(style, problem);
    }

    /* The sheet takes its place, and every sheet is measured with it. */
    sheet *b = style->building, *old = NULL;
    style->building = NULL;
    size_t index = 0;
    while (index < style->count && !hud_str_equal(style->sheets[index]->name, b->name))
        index++;
    if (index < style->count)
        old = style->sheets[index];
    else
        style->count++;
    style->sheets[index] = b;

    measure m[MAX_SHEETS] = {0};
    for (size_t i = 0; i < style->count && !problem; i++)
        problem = measure_sheet(style, i, m);
    if (problem) {
        if (old)
            style->sheets[index] = old;
        else
            style->count--;
        free_sheet(b);
        return problem;
    }
    if (old)
        drop(style, old);
    changed(style);
    return NULL;
}

/* Changing what is used */

const char *style_unload(hud_style *style, hud_str name)
{
    size_t index = 0;
    while (index < style->count && !hud_str_equal(style->sheets[index]->name, name))
        index++;
    if (index == style->count)
        return "no style sheet of this name is loaded";
    if (hud_str_equal(style->use, name))
        return "the sheet is in use";
    for (size_t i = 0; i < style->count; i++)
        for (size_t k = 0; k < style->sheets[i]->import_count; k++)
            if (hud_str_equal(style->sheets[i]->imports[k].sheet, name))
                return "the sheet is imported by another";
    sheet *sh = style->sheets[index];
    memmove(&style->sheets[index], &style->sheets[index + 1], (style->count - index - 1) * sizeof *style->sheets);
    style->count--;
    drop(style, sh);
    changed(style);
    return NULL;
}

bool style_use(hud_style *style, hud_str name)
{
    if (!find_sheet(style, name))
        return false;
    release(style->use);
    style->use = copy(name);
    changed(style);
    return true;
}

void style_set_theme(hud_style *style, style_theme theme)
{
    style->theme = theme;
    changed(style);
}

style_theme style_get_theme(const hud_style *style)
{
    return style->theme;
}

/* Reading */

bool style_has_token(const hud_style *style, hud_str name)
{
    if (style->building)
        return has_name(style, style->building, name, true, 0);
    return find_token(&style->used, name) != NULL;
}

bool style_has_style(const hud_style *style, hud_str name)
{
    return find_style(&style->used, name) != NULL;
}

/* The value of the style of this name for the state, or none. */
static hud_value from_style(const flat *f, hud_str name, uint16_t key, int state)
{
    const entry *e = find_style(f, name);
    const pair *p = e ? find_pair(e, key, state) : NULL;
    return p ? p->value : hud_none();
}

/* The state a node's styles show: disabled, else selected if it is marked
   as its control's selected item, else pressed or hovered, which only
   widgets are, else focused if it has its window's keyboard focus. */
static int state_of(const hud_store *store, hud_handle node)
{
    const hud_value *disabled = store_get(store, node, HUD_KEY_DISABLED);
    if (disabled && disabled->type == HUD_VALUE_BOOL && disabled->as.boolean)
        return WIDGET_DISABLED;
    const hud_value *selected = store_get(store, node, HUD_KEY_SELECTED_MARK);
    if (selected && selected->type == HUD_VALUE_BOOL && selected->as.boolean)
        return STYLE_SELECTED;
    const hud_value *widget = store_get(store, node, HUD_KEY_WIDGET_STATE);
    int state = widget && widget->type == HUD_VALUE_NUMBER ? (int)widget->as.number : WIDGET_NORMAL;
    if (state == WIDGET_HOVERED || state == WIDGET_PRESSED)
        return state;
    const hud_value *focus = store_get(store, store_root(store, node), HUD_KEY_FOCUS);
    bool focused = focus && focus->type == HUD_VALUE_HANDLE && hud_handle_equal(focus->as.handle, node);
    return focused ? STYLE_FOCUSED : WIDGET_NORMAL;
}

hud_value style_get(const hud_style *style, const hud_store *store, const hud_type *type, hud_handle node,
                    uint16_t key)
{
    if (key != HUD_KEY_COLOR && !hud_has_key(type, key))
        return hud_none();
    bool alone = hud_handle_equal(node, HUD_NO_HANDLE);
    const hud_value *own = alone ? NULL : store_get(store, node, key);
    hud_value value = own ? *own : hud_none();
    if (value.type == HUD_VALUE_STRING) {
        const token *t = find_token(&style->used, value.as.string);
        value = t ? hud_number(t->color) : hud_none();
    }
    const hud_value *named = alone ? NULL : store_get(store, node, HUD_KEY_STYLE);
    int state = alone ? WIDGET_NORMAL : state_of(store, node);
    if (value.type == HUD_VALUE_NONE && named && named->type == HUD_VALUE_STRING)
        value = from_style(&style->used, named->as.string, key, state);
    if (value.type == HUD_VALUE_NONE)
        value = from_style(&style->used, type->name, key, state);
    if (value.type == HUD_VALUE_NONE)
        value = from_style(&style->own, type->name, key, state);
    return value;
}

uint64_t style_revision(const hud_style *style)
{
    return style->revision;
}
