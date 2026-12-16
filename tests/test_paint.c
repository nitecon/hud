#include "paint.h"
#include "test.h"
#include "text.h"

#include <string.h>

static hud_paint *p;

static const hud_draw *list(size_t *count)
{
    return paint_list(p, count);
}

/* Draws one box at the scale and checks its edges in pixels. */
static bool snaps_to(float scale, hud_rect rect, float left, float top, float right, float bottom)
{
    size_t count;
    paint_begin(p, scale);
    paint_box(p, rect, 0, 0xFFFFFFFF);
    const hud_draw *d = list(&count);
    return count == 1 && d->rect.x == left && d->rect.y == top && d->rect.x + d->rect.width == right &&
           d->rect.y + d->rect.height == bottom;
}

static bool is_whole(float v)
{
    return v == (float)(int64_t)v;
}

static void test_rounding(void)
{
    /* At 1.0: halves round up, below zero too. */
    CHECK(snaps_to(1, (hud_rect){0, 0, 10, 20}, 0, 0, 10, 20));
    CHECK(snaps_to(1, (hud_rect){0.5f, 2.4f, 2, 0.2f}, 1, 2, 3, 3));
    CHECK(snaps_to(1, (hud_rect){-0.5f, -1.5f, 3, 3}, 0, -1, 3, 2));
    CHECK(snaps_to(1, (hud_rect){-2.6f, -0.4f, 2, 1}, -3, 0, -1, 1));

    /* At 1.25. */
    CHECK(snaps_to(1.25f, (hud_rect){0, 0, 10, 20}, 0, 0, 13, 25));
    CHECK(snaps_to(1.25f, (hud_rect){2, 6, 4, 2}, 3, 8, 8, 10)); /* 2.5 and 7.5 round up */
    CHECK(snaps_to(1.25f, (hud_rect){-2, -6, 4, 2}, -2, -7, 3, -5));
    CHECK(snaps_to(1.25f, (hud_rect){1, 3, 1, 1}, 1, 4, 3, 5)); /* 1.25, 2.5, 3.75 and 5 */

    /* At 1.5. */
    CHECK(snaps_to(1.5f, (hud_rect){1, 3, 2, 2}, 2, 5, 5, 8)); /* 1.5, 4.5 and 7.5 round up */
    CHECK(snaps_to(1.5f, (hud_rect){-1, -3, 1, 1}, -1, -4, 0, -3));
    CHECK(snaps_to(1.5f, (hud_rect){0.3f, 0.7f, 10, 10}, 0, 1, 15, 16));

    /* At 2.0. */
    CHECK(snaps_to(2, (hud_rect){0.25f, 0.75f, 10, 10}, 1, 2, 21, 22));
    CHECK(snaps_to(2, (hud_rect){-0.25f, -0.75f, 1, 1}, 0, -1, 2, 1));
    CHECK(snaps_to(2, (hud_rect){5, 7, 100, 50}, 10, 14, 210, 114));
}

/* Neighbours placed edge to edge, as layout places them, still touch in pixels. */
static void test_neighbours_touch(void)
{
    static const float scales[] = {1.25f, 1.5f};
    for (size_t s = 0; s < sizeof scales / sizeof *scales; s++) {
        enum { N = 500 };
        size_t count;
        float x = 0.3f;
        paint_begin(p, scales[s]);
        for (int i = 0; i < N; i++) {
            paint_box(p, (hud_rect){x, 1.1f, 3.3f, 7.7f}, 0, 0xFFFFFFFF);
            x += 3.3f;
        }
        const hud_draw *d = list(&count);
        CHECK(count == N);
        for (size_t i = 0; i < count; i++) {
            CHECK(is_whole(d[i].rect.x) && is_whole(d[i].rect.y));
            CHECK(is_whole(d[i].rect.width) && is_whole(d[i].rect.height));
            CHECK(d[i].rect.width >= 4 && d[i].rect.width <= 5);
            CHECK(d[i].rect.y == d[0].rect.y && d[i].rect.height == d[0].rect.height);
            if (i > 0)
                CHECK(d[i - 1].rect.x + d[i - 1].rect.width == d[i].rect.x);
        }
    }
}

static void test_radius(void)
{
    size_t count;
    const hud_draw *d;

    paint_begin(p, 2);
    paint_box(p, (hud_rect){0, 0, 20, 10}, 3, 0xFFFFFFFF);
    paint_box(p, (hud_rect){0, 0, 20, 10}, 0, 0xFFFFFFFF);
    paint_box(p, (hud_rect){0, 0, 20, 10}, 5, 0xFFFFFFFF);    /* exactly half the height */
    paint_box(p, (hud_rect){0, 0, 20, 10}, 100, 0xFFFFFFFF);  /* limited by the height */
    paint_box(p, (hud_rect){0, 0, 4, 30}, 100, 0xFFFFFFFF);   /* limited by the width */
    d = list(&count);
    CHECK(count == 5);
    CHECK(d[0].radius == 6);
    CHECK(d[1].radius == 0);
    CHECK(d[2].radius == 10);
    CHECK(d[3].radius == 10);
    CHECK(d[4].radius == 4);

    /* Scaled but not rounded, and limited by the size in pixels. */
    paint_begin(p, 1.5f);
    paint_box(p, (hud_rect){0, 0, 20, 20}, 1.25f, 0xFFFFFFFF);
    paint_box(p, (hud_rect){0, 0, 3, 20}, 100, 0xFFFFFFFF); /* 4.5 rounds to 5 pixels wide */
    d = list(&count);
    CHECK(count == 2);
    CHECK(d[0].radius == 1.875f);
    CHECK(d[1].rect.width == 5 && d[1].radius == 2.5f);
}

static void test_skipped(void)
{
    size_t count;

    paint_begin(p, 1);
    paint_box(p, (hud_rect){0, 0, 0, 10}, 0, 0xFFFFFFFF);
    paint_box(p, (hud_rect){0, 0, 10, 0}, 0, 0xFFFFFFFF);
    paint_box(p, (hud_rect){5, 5, -3, 10}, 0, 0xFFFFFFFF);
    paint_box(p, (hud_rect){0.1f, 0, 0.2f, 10}, 0, 0xFFFFFFFF); /* empty after rounding */
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0x11223300);      /* transparent */
    list(&count);
    CHECK(count == 0);

    /* Barely visible is still drawn. */
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0x11223301);
    paint_box(p, (hud_rect){0.4f, 0, 0.2f, 10}, 0, 0xFFFFFFFF); /* 0.4 to 0.6 is one pixel */
    const hud_draw *d = list(&count);
    CHECK(count == 2);
    CHECK(d[0].color == 0x11223301);
    CHECK(d[1].rect.x == 0 && d[1].rect.width == 1);

    /* Empty only at a smaller scale. */
    paint_begin(p, 2);
    paint_box(p, (hud_rect){0.1f, 0, 0.2f, 10}, 0, 0xFFFFFFFF); /* 0.2 to 0.6 */
    list(&count);
    CHECK(count == 1);
}

static void test_large(void)
{
    CHECK(snaps_to(2, (hud_rect){1000000, 1000000, 1000000, 1000000}, 2000000, 2000000, 4000000, 4000000));
    CHECK(snaps_to(1.5f, (hud_rect){-1000000, -3e9f, 1000000, 1e9f}, -1500000, -4.5e9f, 0, -3e9f));

    /* Beyond the range of a 64-bit integer. */
    size_t count;
    paint_begin(p, 1.25f);
    paint_box(p, (hud_rect){-1e20f, 1e30f, 3e20f, 1e30f}, 1e30f, 0xFFFFFFFF);
    const hud_draw *d = list(&count);
    CHECK(count == 1);
    CHECK(d->rect.x == (float)(-1e20f * 1.25));
    CHECK(d->rect.y == (float)(1e30f * 1.25));
    CHECK(d->rect.width > 0 && d->rect.height > 0);
    CHECK(d->radius > 0 && d->radius <= d->rect.width / 2 && d->radius <= d->rect.height / 2);
}

static void test_order_and_reuse(void)
{
    size_t count;
    const hud_draw *d;

    paint_begin(p, 1);
    list(&count);
    CHECK(count == 0);

    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0x000001FF);
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0x000002FF);
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0x000003FF);
    d = list(&count);
    CHECK(count == 3);
    CHECK(d[0].color == 0x000001FF && d[1].color == 0x000002FF && d[2].color == 0x000003FF);

    /* Painting again at another scale starts over and reuses the memory. */
    enum { N = 1000 };
    paint_begin(p, 2);
    for (int i = 0; i < N; i++)
        paint_box(p, (hud_rect){(float)i, 0, 1, 1}, 0, 0xFFFFFFFF);
    const hud_draw *first = list(&count);
    CHECK(count == N);
    CHECK(first[N - 1].rect.x == 2 * (N - 1) && first[N - 1].rect.width == 2);

    paint_begin(p, 1.5f);
    for (int i = 0; i < N; i++)
        paint_box(p, (hud_rect){(float)i, 0, 1, 1}, 0, 0xFFFFFFFF);
    d = list(&count);
    CHECK(d == first && count == N);
    CHECK(d[1].rect.x == 2 && d[1].rect.width == 1); /* 1.5 to 3 */
    CHECK(d[2].rect.x == 3 && d[2].rect.width == 2); /* 3 to 4.5 */
}

/* Text */

static text_engine *engine;

static hud_str str(const char *text)
{
    return (hud_str){text, strlen(text)};
}

/* Paints the text alone at the scale. Returns what paint_text returned. */
static bool text(float scale, hud_rect rect, const char *string, float size)
{
    paint_begin(p, scale);
    return paint_text(p, engine, rect, str(string), size, 0x11223380);
}

/* The glyphs of the text placed with its origin at (x, y) in pixels, cut to
   the edges given, as the list should hold them. */
static bool is_cut(float scale, float x, float y, const char *string, float size, float left, float top,
                   float right, float bottom)
{
    size_t count, placed_count, n = 0;
    const hud_draw *d = list(&count);
    const text_glyph *g;
    CHECK(text_place(engine, str(string), size, scale, &g, &placed_count));
    for (size_t i = 0; i < placed_count; i++) {
        float x0 = x + (float)g[i].x, y0 = y + (float)g[i].y;
        float x1 = x0 + (float)g[i].width, y1 = y0 + (float)g[i].height;
        int32_t cut_x = x0 < left ? (int32_t)(left - x0) : 0, cut_y = y0 < top ? (int32_t)(top - y0) : 0;
        x0 += (float)cut_x;
        y0 += (float)cut_y;
        x1 = x1 < right ? x1 : right;
        y1 = y1 < bottom ? y1 : bottom;
        if (!(x1 > x0 && y1 > y0))
            continue;
        hud_draw want = {{x0, y0, x1 - x0, y1 - y0}, 0, 0x11223380, HUD_DRAW_GLYPH,
                         g[i].atlas_x + cut_x, g[i].atlas_y + cut_y};
        if (n >= count || memcmp(&d[n++], &want, sizeof want) != 0)
            return false;
    }
    return n == count && count > 0;
}

static bool is_placed(float scale, float x, float y, const char *string, float size)
{
    return is_cut(scale, x, y, string, size, -1e30f, -1e30f, 1e30f, 1e30f);
}

static float pixel(float v)
{
    return (float)(int64_t)(v + 0.5f); /* v is above zero here */
}

static void test_text_place(void)
{
    static const float scales[] = {1, 1.25f, 1.5f, 2};
    for (size_t i = 0; i < sizeof scales / sizeof *scales; i++) {
        float scale = scales[i];
        text_metrics m = text_measure(engine, str("Save"), 14);

        /* From the left, centred vertically on whole pixels, in a rectangle
           its own size and in a taller one. */
        hud_rect rect = {3.3f, 5.6f, m.width, m.line_height};
        CHECK(text(scale, rect, "Save", 14));
        float baseline = rect.y + (rect.height - m.ascent - m.descent) / 2 + m.ascent;
        CHECK(is_placed(scale, pixel(rect.x * scale), pixel(baseline * scale), "Save", 14));

        rect.height = 100;
        CHECK(text(scale, rect, "Save", 14));
        baseline = rect.y + (rect.height - m.ascent - m.descent) / 2 + m.ascent;
        CHECK(is_placed(scale, pixel(rect.x * scale), pixel(baseline * scale), "Save", 14));
    }
}

static void test_text_fits(void)
{
    /* Glyphs that reach past the text's own rectangle, such as the descender
       of the j and the overhang of the f, keep every pixel when the text fits. */
    const char *string = "jfj";
    text_metrics m = text_measure(engine, str(string), 40);
    hud_rect rect = {0, 0, m.width, m.line_height};
    CHECK(text(1, rect, string, 40));
    size_t count;
    const hud_draw *d = list(&count);
    float x = 0, y = pixel((m.line_height - m.ascent - m.descent) / 2 + m.ascent);
    CHECK(is_placed(1, x, y, string, 40));
    bool beyond = false;
    for (size_t i = 0; i < count; i++)
        beyond = beyond || d[i].rect.x < 0 || d[i].rect.x + d[i].rect.width > m.width;
    CHECK(beyond);
}

static void test_text_cut(void)
{
    size_t count, full_count;
    const char *string = "Wide text here";
    text_metrics m = text_measure(engine, str(string), 20);
    float baseline = (m.line_height - m.ascent - m.descent) / 2 + m.ascent;

    /* Too narrow: cut at the edges, snapped as a box's, on that axis only. */
    CHECK(text(1.5f, (hud_rect){1, 1, m.width, m.line_height}, string, 20));
    list(&full_count);
    CHECK(text(1.5f, (hud_rect){1, 1, m.width / 2, m.line_height}, string, 20));
    list(&count);
    CHECK(count < full_count);
    CHECK(is_cut(1.5f, 2, pixel((1 + baseline) * 1.5f), string, 20, 2, -1e30f, pixel(1.5f * (1 + m.width / 2)), 1e30f));

    /* Too short: cut at the top and bottom, and the atlas place moves down
       by what is cut from the top. Every glyph keeps its middle. */
    float top = 10 + m.line_height / 4, height = m.line_height / 2;
    CHECK(text(2, (hud_rect){0, top, m.width, height}, string, 20));
    list(&count);
    CHECK(count == full_count);
    float y = pixel((top + (height - m.ascent - m.descent) / 2 + m.ascent) * 2);
    CHECK(is_cut(2, 0, y, string, 20, -1e30f, pixel(top * 2), 1e30f, pixel((top + height) * 2)));

    /* Both, and a rectangle that is empty. */
    CHECK(text(1, (hud_rect){5, 0, 20, 5}, string, 20));
    CHECK(is_cut(1, 5, pixel((5 - m.ascent - m.descent) / 2 + m.ascent), string, 20, 5, 0, 25, 5));
    CHECK(text(1, (hud_rect){0, 0, 0, 0}, string, 20));
    list(&count);
    CHECK(count == 0);
}

static void test_text_nothing(void)
{
    size_t count;
    hud_rect rect = {0, 0, 100, 100};
    CHECK(text(1, rect, "", 14));
    list(&count);
    CHECK(count == 0);
    CHECK(text(1, rect, "   ", 14));
    list(&count);
    CHECK(count == 0);
    CHECK(text(1, rect, "Hi", 0));
    list(&count);
    CHECK(count == 0);
    paint_begin(p, 1);
    CHECK(paint_text(p, engine, rect, str("Hi"), 14, 0x11223300)); /* transparent */
    list(&count);
    CHECK(count == 0);

    /* Boxes and glyphs share the list, in order. */
    paint_begin(p, 1);
    paint_box(p, rect, 0, 0xFFFFFFFF);
    CHECK(paint_text(p, engine, rect, str("Hi"), 14, 0x000000FF));
    paint_box(p, rect, 0, 0xFFFFFFFF);
    const hud_draw *d = list(&count);
    CHECK(count == 4 && d[0].kind == HUD_DRAW_BOX && d[1].kind == HUD_DRAW_GLYPH && d[2].kind == HUD_DRAW_GLYPH &&
          d[3].kind == HUD_DRAW_BOX);
}

static void test_text_atlas_full(void)
{
    /* Large distinct glyphs fill the atlas: what fits is added. */
    const char *many = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    size_t count;
    hud_rect rect = {0, 0, 10000, 1000};
    CHECK(!text(2, rect, many, 100));
    list(&count);
    CHECK(count > 0 && count < strlen(many));

    /* Once cleared, small text fits again, as if painted first. */
    text_clear_atlas(engine);
    CHECK(text(1, rect, "Save", 14));
    list(&count);
    CHECK(count == 4);
}

int main(void)
{
    paint_free(NULL);
    p = paint_new();
    test_rounding();
    test_neighbours_touch();
    test_radius();
    test_skipped();
    test_large();
    test_order_and_reuse();

    engine = text_new();
    test_text_place();
    test_text_fits();
    test_text_cut();
    test_text_nothing();
    test_text_atlas_full();
    text_free(engine);
    paint_free(p);
    return 0;
}
