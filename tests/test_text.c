#include "text.h"

#include "test.h"

#include <math.h>
#include <string.h>

/* In Inter, the default font, unless a test says otherwise. */
static text_metrics measure(text_engine *engine, const char *string, float size)
{
    return text_measure(engine, (hud_str){string, strlen(string)}, TEXT_SANS, size);
}

/* Widths at a size of 2048, Inter's units per em, are in font units. */
static float units(text_engine *engine, const char *string)
{
    return measure(engine, string, 2048).width;
}

static bool place(text_engine *engine, const char *string, float size, float scale,
                  const text_glyph **glyphs, size_t *count)
{
    return text_place(engine, (hud_str){string, strlen(string)}, TEXT_SANS, size, scale, glyphs, count);
}

/* Widths in JetBrains Mono at a size of 1000, its units per em, are in font
   units. */
static float mono_units(text_engine *engine, const char *string)
{
    return text_measure(engine, (hud_str){string, strlen(string)}, TEXT_MONO, 1000).width;
}

static bool place_mono(text_engine *engine, const char *string, float size, float scale,
                       const text_glyph **glyphs, size_t *count)
{
    return text_place(engine, (hud_str){string, strlen(string)}, TEXT_MONO, size, scale, glyphs, count);
}

/* FNV-1a. */
static uint32_t hash(uint32_t h, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; i++)
        h = (h ^ bytes[i]) * 16777619u;
    return h;
}

static uint32_t hash_coverage(text_engine *engine, const text_glyph *g, uint32_t h)
{
    text_atlas atlas = text_get_atlas(engine);
    for (int y = 0; y < g->height; y++)
        h = hash(h, atlas.pixels + (size_t)(g->atlas_y + y) * (size_t)atlas.width + (size_t)g->atlas_x,
                 (size_t)g->width);
    return h;
}

/* Over the glyphs' places and coverage, but not where they are in the atlas. */
static uint32_t hash_glyphs(text_engine *engine, const text_glyph *glyphs, size_t count)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < count; i++) {
        const text_glyph *g = &glyphs[i];
        int32_t where[4] = {g->x, g->y, g->width, g->height};
        h = hash_coverage(engine, g, hash(h, where, sizeof where));
    }
    return h;
}

static uint32_t hash_atlas(text_engine *engine)
{
    text_atlas atlas = text_get_atlas(engine);
    return hash(2166136261u, atlas.pixels, (size_t)atlas.width * (size_t)atlas.height);
}

static bool atlas_is_empty(text_engine *engine)
{
    text_atlas atlas = text_get_atlas(engine);
    for (size_t i = 0; i < (size_t)atlas.width * (size_t)atlas.height; i++)
        if (atlas.pixels[i])
            return false;
    return true;
}

static bool same_placement(text_engine *engine, const char *a, const char *b)
{
    const text_glyph *glyphs;
    size_t count_a, count_b;
    CHECK(place(engine, a, 14, 1.5f, &glyphs, &count_a));
    uint32_t hash_a = hash_glyphs(engine, glyphs, count_a);
    CHECK(place(engine, b, 14, 1.5f, &glyphs, &count_b));
    return count_a == count_b && hash_a == hash_glyphs(engine, glyphs, count_b);
}

static void test_metrics(text_engine *engine)
{
    /* Inter has 2048 units per em, an ascender of 1984, a descender of -494
       and no line gap. */
    text_metrics m = measure(engine, "Save", 14);
    CHECK(m.ascent == (float)(1984 * 14 / 2048.0));
    CHECK(m.descent == (float)(494 * 14 / 2048.0));
    CHECK(m.line_height == (float)(2478 * 14 / 2048.0));

    CHECK(units(engine, "0") == 1292);
    CHECK(units(engine, "Save") == 4739);
    CHECK(m.width == (float)(4739 * 14 / 2048.0));

    /* Not rounded: widths are exact multiples of the size. */
    CHECK(measure(engine, "Save", 28).width == 2 * m.width);
    CHECK(measure(engine, "Save", 7).width * 2 == m.width);
}

/* Glyphs sit where unrounded advances put them, at every scale. */
static void test_scale(text_engine *engine)
{
    float advance = 1292 * 14 / 2048.0f;
    float scales[] = {1, 1.25f, 1.5f, 2, 3};
    for (int i = 0; i < 5; i++) {
        const text_glyph *glyphs;
        size_t count;
        CHECK(place(engine, "0000000000", 14, scales[i], &glyphs, &count));
        CHECK(count == 10);
        float span = (float)(glyphs[9].x - glyphs[0].x);
        CHECK(fabsf(span - 9 * advance * scales[i]) <= 1);
    }
    CHECK(measure(engine, "0000000000", 14).width == 10 * advance);
}

static void test_shaping(text_engine *engine)
{
    /* Kerning. */
    CHECK(units(engine, "AV") == 2686);
    CHECK(units(engine, "A") + units(engine, "V") == 2826);

    /* Inter's contextual alternates make an arrow of "->". */
    const text_glyph *glyphs;
    size_t count;
    CHECK(place(engine, "->", 14, 1, &glyphs, &count));
    CHECK(count == 1);

    /* A combining acute takes no space, and goes above the q. */
    CHECK(units(engine, "q\xCC\x81") == units(engine, "q"));
    CHECK(place(engine, "q\xCC\x81", 14, 1.5f, &glyphs, &count));
    CHECK(count == 2);
    CHECK(glyphs[1].y + glyphs[1].height <= glyphs[0].y);
    CHECK(glyphs[1].x >= glyphs[0].x && glyphs[1].x + glyphs[1].width <= glyphs[0].x + glyphs[0].width);

    /* e and a combining acute become the font's é. */
    CHECK(same_placement(engine, "e\xCC\x81", "\xC3\xA9"));
}

static void test_odd_text(text_engine *engine)
{
    const text_glyph *glyphs;
    size_t count;

    /* Empty text has a height but nothing to draw. */
    text_metrics empty = measure(engine, "", 14);
    CHECK(empty.width == 0 && empty.ascent > 0);
    CHECK(text_measure(engine, (hud_str){NULL, 0}, TEXT_SANS, 14).width == 0);
    CHECK(place(engine, "", 14, 1, &glyphs, &count) && count == 0);
    CHECK(place(engine, "   ", 14, 1, &glyphs, &count) && count == 0);
    CHECK(units(engine, "   ") > 0);

    /* A missing character draws the missing-glyph box. Inter has no U+FFFD,
       so invalid UTF-8 draws the box too. */
    float box = units(engine, "\xE4\xB8\xAD");
    CHECK(box > 0);
    CHECK(place(engine, "\xE4\xB8\xAD", 14, 1, &glyphs, &count) && count == 1);
    CHECK(glyphs[0].width > 0 && glyphs[0].height > 0);
    CHECK(same_placement(engine, "\xE4\xB8\xAD", "\xEF\xBF\xBD"));
    CHECK(units(engine, "\xEF\xBF\xBD") == box);

    const char *invalid[] = {"\xFF", "\xC0\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80"};
    for (int i = 0; i < 5; i++) {
        CHECK(units(engine, invalid[i]) >= box);
        CHECK(place(engine, invalid[i], 14, 1, &glyphs, &count) && count >= 1);
    }
    CHECK(units(engine, "a\xE2\x82") >= units(engine, "a") + box);
    CHECK(same_placement(engine, "a\xFF" "b", "a\xEF\xBF\xBD" "b"));

    /* Control characters are spaces. */
    CHECK(same_placement(engine, "a\nb", "a b"));
    CHECK(same_placement(engine, "a\r\nb", "a  b"));
    CHECK(same_placement(engine, "a\tb\x7F" "c\xC2\x85" "d", "a b c d"));
    CHECK(units(engine, "a\nb") == units(engine, "a b"));
    CHECK(text_measure(engine, (hud_str){"a\0b", 3}, TEXT_SANS, 14).width == measure(engine, "a b", 14).width);
}

static void test_sizes(text_engine *engine)
{
    const text_glyph *glyphs;
    size_t count;
    float bad[] = {0, -1, NAN, INFINITY, (float)HUD_MAX_SIZE * 1.01f};
    for (int i = 0; i < 5; i++) {
        text_metrics m = measure(engine, "Save", bad[i]);
        CHECK(m.width == 0 && m.ascent == 0 && m.descent == 0 && m.line_height == 0);
        CHECK(place(engine, "Save", bad[i], 1, &glyphs, &count) && count == 0);
        CHECK(place(engine, "Save", 14, bad[i], &glyphs, &count) && count == 0);
    }

    /* Huge text measures, but is too large to draw. */
    text_metrics huge = measure(engine, "Save", HUD_MAX_SIZE);
    CHECK(huge.width == (float)(4739 * (double)HUD_MAX_SIZE / 2048));
    CHECK(place(engine, "Save", HUD_MAX_SIZE, 4, &glyphs, &count) && count == 0);
    CHECK(place(engine, "Save", 600, 1, &glyphs, &count) && count == 0);
    CHECK(place(engine, "Save", 400, 1, &glyphs, &count) && count > 0 && count < 4);
    CHECK(place(engine, "Save", 100, 2, &glyphs, &count) && count == 4);

    /* So many glyphs that they go beyond where positions are kept. */
    size_t len = 100000;
    char *many = hud_realloc(NULL, len, 1);
    memset(many, '.', len);
    CHECK(text_place(engine, (hud_str){many, len}, TEXT_SANS, 500, 2, &glyphs, &count));
    CHECK(count > 1000 && count < len);
    CHECK(glyphs[count - 1].x < (1 << 24));
    free(many);

    /* Tiny text draws little or nothing. */
    CHECK(place(engine, "Save", 0.01f, 1, &glyphs, &count) && count == 0);
    CHECK(measure(engine, "Save", 0.01f).width > 0);
    CHECK(place(engine, "Save", 1, 1, &glyphs, &count));
    for (size_t i = 0; i < count; i++)
        CHECK(glyphs[i].width <= 2 && glyphs[i].height <= 2);
}

static void test_reuse(text_engine *engine)
{
    text_clear_atlas(engine);
    CHECK(atlas_is_empty(engine));

    const text_glyph *glyphs;
    size_t count;
    CHECK(place(engine, "Save Cancel", 14, 1.5f, &glyphs, &count));
    text_glyph first[16];
    CHECK(count == 10);
    memcpy(first, glyphs, count * sizeof *glyphs);
    uint32_t atlas = hash_atlas(engine);
    CHECK(!atlas_is_empty(engine));

    /* The same text again draws nothing new. */
    CHECK(place(engine, "Save Cancel", 14, 1.5f, &glyphs, &count));
    CHECK(count == 10 && memcmp(first, glyphs, count * sizeof *glyphs) == 0);
    CHECK(hash_atlas(engine) == atlas);

    /* Another scale draws new glyphs, elsewhere, and leaves the others be. */
    CHECK(place(engine, "Save Cancel", 14, 2, &glyphs, &count));
    CHECK(count == 10 && glyphs[0].atlas_x != first[0].atlas_x);
    CHECK(hash_atlas(engine) != atlas);
    CHECK(place(engine, "Save Cancel", 14, 1.5f, &glyphs, &count));
    CHECK(count == 10 && memcmp(first, glyphs, count * sizeof *glyphs) == 0);

    /* A text_atlas points at the same pixels throughout. */
    text_atlas a = text_get_atlas(engine);
    text_clear_atlas(engine);
    CHECK(text_get_atlas(engine).pixels == a.pixels && a.width == 1024 && a.height == 1024);
}

/* Places text in the font until the atlas is full, checking that nothing
   given before has changed. Returns how many attempts it took. */
static int fill(text_engine *engine, text_font font, const char *string, float first_size, float step)
{
    enum { MAX_KEPT = 20000 };
    static text_glyph kept[MAX_KEPT];
    static uint32_t kept_hash[MAX_KEPT];
    size_t kept_count = 0;

    text_clear_atlas(engine);
    for (int i = 0; i < 1000; i++) {
        const text_glyph *glyphs;
        size_t count;
        bool fits = text_place(engine, (hud_str){string, strlen(string)}, font, first_size + (float)i * step, 1,
                               &glyphs, &count);
        for (size_t j = 0; j < count && kept_count < MAX_KEPT; j++) {
            kept[kept_count] = glyphs[j];
            kept_hash[kept_count++] = hash_coverage(engine, &glyphs[j], 0);
        }
        if (!fits) {
            for (size_t j = 0; j < kept_count; j++)
                CHECK(hash_coverage(engine, &kept[j], 0) == kept_hash[j]);
            return i + 1;
        }
    }
    CHECK(false); /* the atlas never filled */
    return 0;
}

static void test_full(text_engine *engine)
{
    /* Large glyphs fill the atlas, and many small ones fill the cache. */
    int large = fill(engine, TEXT_SANS, "AgjQ\xC3\x89W@|", 60, 3);
    int small = fill(engine, TEXT_SANS, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", 4, 0.25f);
    CHECK(large > 2 && small > 2);
    CHECK(fill(engine, TEXT_MONO, "AgjQ\xC3\x89W@|", 60, 3) > 2);

    /* Clearing makes room again. */
    text_clear_atlas(engine);
    CHECK(atlas_is_empty(engine));
    const text_glyph *glyphs;
    size_t count;
    CHECK(place(engine, "AgjQ\xC3\x89W@|", 60, 1, &glyphs, &count) && count == 8);
}

/* The same coverage, to the byte, on every platform. */
static void test_coverage(text_engine *engine)
{
    const char *line = "Save  Cancel  AVATAR  office  \xC3\xA9\xC3\xB1\xC3\xBC 0123";
    float scales[] = {1, 1.25f, 1.5f, 2};
    uint32_t expected[] = {0x17063ebf, 0x42159c60, 0xd480b0cb, 0xeb798338};
    for (int i = 0; i < 4; i++) {
        text_clear_atlas(engine);
        const text_glyph *glyphs;
        size_t count;
        CHECK(place(engine, line, 14, scales[i], &glyphs, &count));
        CHECK(count == 29);
        uint32_t h = hash_glyphs(engine, glyphs, count);
        if (h != expected[i])
            fprintf(stderr, "scale %g: coverage hash %08x\n", (double)scales[i], h);
        CHECK(h == expected[i]);
    }
}

/* JetBrains Mono: fixed-width, with its code ligatures off. */
static void test_mono(text_engine *engine)
{
    /* It has 1000 units per em, an ascender of 1020, a descender of -300
       and no line gap, and every character is 600 wide. */
    text_metrics m = text_measure(engine, HUD_STR("Save"), TEXT_MONO, 14);
    CHECK(m.ascent == (float)(1020 * 14 / 1000.0));
    CHECK(m.descent == (float)(300 * 14 / 1000.0));
    CHECK(m.line_height == (float)(1320 * 14 / 1000.0));
    CHECK(m.width == (float)(4 * 600 * 14 / 1000.0));
    CHECK(m.width != measure(engine, "Save", 14).width);
    CHECK(m.ascent != measure(engine, "Save", 14).ascent);

    /* N characters are N cells, sequences it would join included. */
    const char *code[] = {"!=", "->", "=>", "==", "<=", ">=", "===", "!==", "<-", "::", "//", "/*",
                          "&&", "||", "++", "fi", "www", "iiWW", "AV", "x != y -> z => w == v"};
    for (size_t i = 0; i < sizeof code / sizeof *code; i++) {
        float width = mono_units(engine, code[i]);
        if (width != 600 * (float)strlen(code[i]))
            fprintf(stderr, "\"%s\": %g units\n", code[i], (double)width);
        CHECK(width == 600 * (float)strlen(code[i]));
    }

    /* Each character of "->" is its own glyph, one cell apart, where Inter
       makes one arrow. */
    const text_glyph *glyphs;
    size_t count;
    CHECK(place_mono(engine, "->", 10, 1, &glyphs, &count));
    CHECK(count == 2);
    CHECK(place_mono(engine, "!=!=", 10, 1, &glyphs, &count));
    CHECK(count == 4 && glyphs[2].x - glyphs[0].x == 12);
    CHECK(place(engine, "->", 14, 1, &glyphs, &count) && count == 1);

    /* The missing-glyph box fills a cell, and invalid UTF-8 draws one too. */
    CHECK(mono_units(engine, "\xE4\xB8\xAD") == 600);
    CHECK(place_mono(engine, "\xE4\xB8\xAD", 14, 1, &glyphs, &count) && count == 1);
    CHECK(glyphs[0].width > 0 && glyphs[0].height > 0);
    CHECK(place_mono(engine, "\xFF", 14, 1, &glyphs, &count) && count == 1);

    /* Sizes are limited as Inter's are. */
    CHECK(text_measure(engine, HUD_STR("Save"), TEXT_MONO, 0).width == 0);
    CHECK(place_mono(engine, "Save", 600, 1, &glyphs, &count) && count == 0);
    CHECK(place_mono(engine, "Save", 100, 2, &glyphs, &count) && count == 4);
}

/* The two fonts' glyphs never share a rectangle of the atlas, so the same
   glyph index in each draws its own shape. */
static void test_atlas_fonts(text_engine *engine)
{
    text_clear_atlas(engine);
    const char *line = "Save Cancel 0123 !=->";
    const text_glyph *glyphs;
    size_t count;
    text_glyph sans[32], mono[32];
    CHECK(place(engine, line, 14, 1.5f, &glyphs, &count) && count <= 32);
    size_t sans_count = count;
    memcpy(sans, glyphs, count * sizeof *glyphs);
    uint32_t sans_hash = hash_glyphs(engine, sans, sans_count);
    CHECK(place_mono(engine, line, 14, 1.5f, &glyphs, &count) && count <= 32);
    size_t mono_count = count;
    memcpy(mono, glyphs, count * sizeof *glyphs);
    CHECK(hash_glyphs(engine, mono, mono_count) != sans_hash);

    for (size_t i = 0; i < sans_count; i++)
        for (size_t j = 0; j < mono_count; j++) {
            const text_glyph *a = &sans[i], *b = &mono[j];
            bool apart = a->atlas_x + a->width <= b->atlas_x || b->atlas_x + b->width <= a->atlas_x ||
                         a->atlas_y + a->height <= b->atlas_y || b->atlas_y + b->height <= a->atlas_y;
            CHECK(apart);
        }

    /* Each font's glyphs come back from the cache unchanged. */
    CHECK(place(engine, line, 14, 1.5f, &glyphs, &count) && count == sans_count);
    CHECK(memcmp(glyphs, sans, count * sizeof *glyphs) == 0 && hash_glyphs(engine, glyphs, count) == sans_hash);
    CHECK(place_mono(engine, line, 14, 1.5f, &glyphs, &count) && count == mono_count);
    CHECK(memcmp(glyphs, mono, count * sizeof *glyphs) == 0);
}

int main(void)
{
    text_free(NULL);
    text_engine *engine = text_new();
    test_metrics(engine);
    test_scale(engine);
    test_shaping(engine);
    test_odd_text(engine);
    test_sizes(engine);
    test_reuse(engine);
    test_full(engine);
    test_coverage(engine);
    test_mono(engine);
    test_atlas_fonts(engine);
    text_free(engine);
    return 0;
}
