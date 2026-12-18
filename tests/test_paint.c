#include "paint.h"
#include "image.h"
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

/* An edge a rounding error below a half pixel counts as a half, so edges
   meant to be whole pixels apart are, but a value clearly below a half is
   not rounded up. */
static void test_half_pixels(void)
{
    float third = 4.0f / 3; /* 31 + third is 48.4999981 pixels at 1.5 */
    CHECK(snaps_to(1.5f, (hud_rect){0, 31, 2, third}, 0, 47, 3, 49));
    CHECK(snaps_to(1, (hud_rect){0.497f, -0.503f, 1, 1}, 1, 0, 2, 1));
    CHECK(snaps_to(1, (hud_rect){0.49f, -0.51f, 1, 1}, 0, -1, 1, 0));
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

static void test_line(void)
{
    size_t count;
    const hud_draw *d;

    /* Snapped as a box, and square. */
    paint_begin(p, 1.5f);
    paint_line(p, (hud_rect){1, 3, 20, 1}, 0x00000026);
    d = list(&count);
    CHECK(count == 1 && d->rect.x == 2 && d->rect.y == 5 && d->rect.width == 30 && d->rect.height == 1);
    CHECK(d->radius == 0 && d->color == 0x00000026 && d->kind == HUD_DRAW_BOX);

    /* A side that would be empty after snapping is one pixel, from its
       first edge, on either axis. */
    paint_begin(p, 0.5f);
    paint_line(p, (hud_rect){3, 0, 1, 10}, 0x000000FF);  /* 1.5 to 2: 2 to 2 */
    paint_line(p, (hud_rect){0, 3, 10, 1}, 0x000000FF);
    d = list(&count);
    CHECK(count == 2 && d[0].rect.x == 2 && d[0].rect.width == 1 && d[0].rect.height == 5);
    CHECK(d[1].rect.y == 2 && d[1].rect.height == 1 && d[1].rect.width == 5);

    /* Nothing for an empty rectangle or a transparent color. */
    paint_begin(p, 2);
    paint_line(p, (hud_rect){0, 0, 0, 10}, 0x000000FF);
    paint_line(p, (hud_rect){0, 0, 10, -1}, 0x000000FF);
    paint_line(p, (hud_rect){0, 0, 10, 1}, 0x00000000);
    list(&count);
    CHECK(count == 0);
}

static void test_shadow(void)
{
    size_t count;
    const hud_draw *d;

    /* Snapped as a box, with the offset and blur in pixels, and a blur
       below half a pixel as half a pixel. */
    paint_begin(p, 1.5f);
    paint_shadow(p, (hud_rect){1, 3, 20, 10}, 4, 0, 2, 3, 0x00000040, false);
    paint_shadow(p, (hud_rect){1, 3, 20, 10}, 100, -1, 0.5f, 0, 0x11223344, true);
    d = list(&count);
    CHECK(count == 2);
    CHECK(d[0].rect.x == 2 && d[0].rect.y == 5 && d[0].rect.width == 30 && d[0].rect.height == 15);
    CHECK(d[0].kind == HUD_DRAW_SHADOW && d[0].radius == 6 && d[0].color == 0x00000040 && d[0].clip == 0);
    CHECK(d[0].shadow_x == 0 && d[0].shadow_y == 3 && d[0].sigma == 4.5f);
    CHECK(d[1].kind == HUD_DRAW_INNER_SHADOW && d[1].radius == 7.5f && d[1].color == 0x11223344);
    CHECK(d[1].shadow_x == -1.5f && d[1].shadow_y == 0.75f && d[1].sigma == 0.5f);

    /* Nothing for an empty outline or a transparent color. */
    paint_begin(p, 1);
    paint_shadow(p, (hud_rect){0, 0, 0, 10}, 0, 0, 2, 3, 0x000000FF, false);
    paint_shadow(p, (hud_rect){0, 0, 10, 10}, 0, 0, 2, 3, 0x00000000, true);
    list(&count);
    CHECK(count == 0);

    /* A shadow is kept while what it can reach, three standard deviations
       past the moved outline, is in its clip's rectangle, and an inner one
       while its outline is. */
    hud_placed placed[] = {{{1, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, {{2, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}}};
    paint_begin(p, 1);
    paint_node(p, placed, 0);
    paint_cut(p, (hud_rect){0, 0, 100, 100}, 0);
    paint_node(p, placed, 1);
    paint_shadow(p, (hud_rect){110, 0, 10, 10}, 0, -2, 0, 3, 0x000001FF, false);  /* reaches 99 */
    paint_shadow(p, (hud_rect){110, 0, 10, 10}, 0, 0, 0, 3, 0x000002FF, false);   /* reaches 101: dropped */
    paint_shadow(p, (hud_rect){0, 110, 10, 10}, 0, 0, -2, 3, 0x000003FF, false);
    paint_shadow(p, (hud_rect){0, -19, 10, 10}, 0, 0, 0, 3, 0x000004FF, false);   /* dropped */
    paint_shadow(p, (hud_rect){95, 0, 10, 10}, 0, 20, 0, 3, 0x000005FF, true);
    paint_shadow(p, (hud_rect){100, 0, 10, 10}, 0, -20, 0, 3, 0x000006FF, true); /* dropped */
    d = list(&count);
    CHECK(count == 3 && d[0].color == 0x000001FF && d[1].color == 0x000003FF && d[2].color == 0x000005FF);
    CHECK(d[0].clip == 1 && d[1].clip == 1 && d[2].clip == 1);
}

static bool is_clip(const hud_clip *c, float x, float y, float width, float height, float radius, uint32_t parent)
{
    return c->rect.x == x && c->rect.y == y && c->rect.width == width && c->rect.height == height &&
           c->radius == radius && c->parent == parent;
}

static void test_clips(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    const hud_clip *c;

    /* Without paint_node, nothing is cut. */
    paint_begin(p, 2);
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0xFFFFFFFF);
    d = list(&count);
    paint_clips(p, &clip_count);
    CHECK(count == 1 && d->clip == 0 && clip_count == 0);

    /* Node 0 cuts, node 1 is in it and cuts too, node 2 is in node 1, node 3
       in node 0, and node 4 in nothing. */
    hud_placed placed[] = {
        {{1, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
        {{2, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{3, 1}, {0, 0, 0, 0}, 1, 0, 0, {0, 0}, false, {0, 0}},
        {{4, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{5, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
    };
    paint_begin(p, 2);
    paint_node(p, placed, 0);
    paint_box(p, (hud_rect){0, 0, 50, 50}, 3, 0x000001FF); /* before its cut, so in none */
    paint_cut(p, (hud_rect){0.25f, 0, 50, 40}, 30);
    paint_box(p, (hud_rect){0, 0, 50, 50}, 0, 0x000002FF);
    paint_node(p, placed, 1);
    paint_cut(p, (hud_rect){10, 30, 100, 100}, 2);
    paint_box(p, (hud_rect){10, 30, 5, 5}, 0, 0x000003FF);
    paint_node(p, placed, 2);
    paint_box(p, (hud_rect){12, 32, 5, 5}, 0, 0x000004FF);
    paint_box(p, (hud_rect){51, 35, 5, 5}, 0, 0x000005FF);  /* within node 1 but not node 0: dropped */
    paint_box(p, (hud_rect){5, 5, 3, 3}, 0, 0x000006FF);    /* outside node 1: dropped */
    paint_node(p, placed, 3);
    paint_box(p, (hud_rect){45, 35, 5, 5}, 0, 0x000007FF);
    paint_box(p, (hud_rect){-10, 0, 10, 10}, 0, 0x000008FF); /* touching from outside: dropped */
    paint_box(p, (hud_rect){-10, 0, 11, 10}, 0, 0x000009FF);   /* one pixel in */
    paint_node(p, placed, 4);
    paint_box(p, (hud_rect){200, 200, 5, 5}, 0, 0x00000AFF);
    d = list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 7);
    static const uint32_t colors[] = {0x000001FF, 0x000002FF, 0x000003FF, 0x000004FF, 0x000007FF, 0x000009FF, 0x00000AFF};
    static const uint32_t clips[] = {0, 1, 2, 2, 1, 1, 0};
    for (size_t i = 0; i < count; i++)
        CHECK(d[i].color == colors[i] && d[i].clip == clips[i]);
    /* Snapped as boxes are, with the radius limited to half the shorter side. */
    CHECK(clip_count == 2);
    CHECK(is_clip(&c[0], 1, 0, 100, 80, 40, 0));
    CHECK(is_clip(&c[1], 20, 60, 200, 200, 4, 1));

    /* An empty clip leaves out everything in it, and the next paint starts
       with none. */
    paint_begin(p, 1);
    paint_node(p, placed, 0);
    paint_cut(p, (hud_rect){0, 0, 0, 10}, 5);
    paint_box(p, (hud_rect){0, 0, 10, 10}, 0, 0xFFFFFFFF);
    list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 0 && clip_count == 1 && c->radius == 0);
    paint_begin(p, 1);
    paint_clips(p, &clip_count);
    CHECK(clip_count == 0);

    /* Many nodes and clips. */
    enum { N = 1000 };
    static hud_placed many[N];
    paint_begin(p, 1);
    for (size_t i = 0; i < N; i++) {
        many[i] = (hud_placed){{(uint32_t)i + 1, 1}, {0, 0, 0, 0}, i ? i - 1 : HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}};
        paint_node(p, many, i);
        paint_cut(p, (hud_rect){(float)i, 0, 2000, 10}, 0);
        paint_box(p, (hud_rect){(float)i, 0, 1, 1}, 0, 0xFFFFFFFF);
    }
    d = list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == N && clip_count == N && d[N - 1].clip == N && c[N - 1].parent == N - 1);
}

static bool is_rect(hud_rect r, float x, float y, float width, float height)
{
    return r.x == x && r.y == y && r.width == width && r.height == height;
}

static void test_fades(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    const hud_clip *c;

    /* Node 0 fades, and cuts within its fade. Node 1 is in its cut, node 2
       fades within it and holds node 3, node 4 is in node 0 but not node 2,
       and node 5 is in nothing. */
    hud_placed placed[] = {
        {{1, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
        {{2, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{3, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{4, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{5, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{6, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
    };
    paint_begin(p, 1);
    paint_node(p, placed, 0);
    paint_fade(p, 0.5f, 5);
    paint_shadow(p, (hud_rect){10, 10, 20, 20}, 0, 0, 2, 1, 0x00000040, false); /* 2 lower, and reaches 3 out */
    paint_cut(p, (hud_rect){10, 10, 20, 20}, 4);
    paint_box(p, (hud_rect){0, 0, 100, 100}, 0, 0x000001FF);
    paint_node(p, placed, 1);
    paint_box(p, (hud_rect){12, 12, 2, 2}, 0, 0x000002FF);
    paint_node(p, placed, 2);
    paint_fade(p, 0.25f, 4);
    paint_box(p, (hud_rect){14.5f, 14, 2, 2}, 0, 0x000003FF);
    paint_node(p, placed, 3);
    paint_box(p, (hud_rect){16, 16, 2, 2}, 0, 0x000004FF);
    paint_node(p, placed, 4);
    paint_box(p, (hud_rect){18, 18, 2, 2}, 0, 0x000005FF);
    paint_node(p, placed, 5);
    paint_box(p, (hud_rect){50, 50, 2, 2}, 0, 0x000006FF);
    /* Drawn again for node 3 after the rest, as a highlight is: still in its fades. */
    paint_node(p, placed, 3);
    paint_box(p, (hud_rect){16, 16, 1, 1}, 0, 0x000007FF);
    d = list(&count);
    c = paint_clips(p, &clip_count);
    static const uint32_t clips[] = {1, 2, 2, 3, 3, 2, 0, 3};
    CHECK(count == 8 && clip_count == 3);
    for (size_t i = 0; i < count; i++)
        CHECK(d[i].color == (i ? (uint32_t)i << 8 | 0xFF : 0x00000040u) && d[i].clip == clips[i]);
    /* A fade holds what is in it, on whole pixels, within what cuts it. */
    CHECK(c[0].opacity == 0.5f && c[0].radius == 0 && c[0].parent == 0 && is_rect(c[0].rect, 7, 9, 26, 26));
    CHECK(c[1].opacity == 1 && c[1].parent == 1 && is_rect(c[1].rect, 10, 10, 20, 20));
    CHECK(c[2].opacity == 0.25f && c[2].parent == 2 && is_rect(c[2].rect, 15, 14, 3, 4));

    /* A fade within a node holds nothing beyond it, opacity 0 holds
       nothing at all, and 1 or more is no fade. */
    paint_begin(p, 2);
    paint_node(p, placed, 0);
    paint_fade(p, 1, 5);
    paint_fade(p, 1.5f, 5);
    paint_box(p, (hud_rect){1, 1, 1, 1}, 0, 0x000001FF);
    paint_fade(p, 0, 5);
    paint_box(p, (hud_rect){1, 1, 1, 1}, 0, 0x000002FF);
    paint_node(p, placed, 1);
    paint_cut(p, (hud_rect){0, 0, 10, 10}, 0);
    paint_fade(p, 0.5f, 2);
    paint_box(p, (hud_rect){1, 1, 1, 1}, 0, 0x000003FF);
    paint_node(p, placed, 5);
    paint_box(p, (hud_rect){1, 1, 1, 1}, 0, 0x000004FF);
    d = list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 2 && d[0].clip == 0 && d[1].color == 0x000004FF && d[1].clip == 0);
    CHECK(clip_count == 3 && c[0].opacity == 0 && c[0].rect.width == 0 && c[2].opacity == 0.5f &&
          c[2].rect.width == 0);
    /* Without paint_node, a fade holds what follows, and paint_begin ends it. */
    paint_begin(p, 1);
    paint_fade(p, 0.5f, 0);
    paint_box(p, (hud_rect){-3, -4, 1, 1}, 0, 0x000001FF);
    d = list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 1 && d->clip == 1 && clip_count == 1 && is_rect(c->rect, -3, -4, 1, 1));
    paint_begin(p, 1);
    paint_box(p, (hud_rect){0, 0, 1, 1}, 0, 0x000001FF);
    d = list(&count);
    CHECK(count == 1 && d->clip == 0);
}

static void test_lift(void)
{
    size_t count, clip_count;
    const hud_draw *d;
    const hud_clip *c;

    /* Node 0 cuts and holds node 1, which cuts and holds node 2. Node 1 is
       painted again, moved, and is no longer cut by node 0. */
    hud_placed placed[] = {
        {{1, 1}, {0, 0, 0, 0}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}},
        {{2, 1}, {0, 0, 0, 0}, 0, 0, 0, {0, 0}, false, {0, 0}},
        {{3, 1}, {0, 0, 0, 0}, 1, 0, 0, {0, 0}, false, {0, 0}},
    };
    paint_begin(p, 1.5f);
    paint_node(p, placed, 0);
    paint_fade(p, 0.5f, 3);
    paint_cut(p, (hud_rect){0, 0, 10, 10}, 0);
    paint_node(p, placed, 1);
    paint_cut(p, (hud_rect){2, 2, 4, 4}, 1);
    paint_node(p, placed, 2);
    paint_box(p, (hud_rect){2, 2, 2, 2}, 0, 0x000001FF);
    paint_lift(p, 1, 20.2f, -1);
    paint_box(p, (hud_rect){0, 0, 1, 1}, 0, 0x000002FF); /* before paint_node: in nothing */
    paint_node(p, placed, 1);
    paint_fade(p, 0.7f, 3);
    paint_box(p, (hud_rect){2, 2, 2, 2}, 0, 0x000003FF);
    paint_cut(p, (hud_rect){2, 2, 4, 4}, 1);
    paint_node(p, placed, 2);
    paint_outline(p, (hud_rect){2, 2, 2, 2}, 1, 1, 0x000004FF);
    d = list(&count);
    c = paint_clips(p, &clip_count);
    CHECK(count == 4 && clip_count == 5);
    CHECK(d[0].clip == 3 && is_rect(d[0].rect, 3, 3, 3, 3));
    /* Moved by whole pixels: 30 and -1 at 1.5, halves rounding up. */
    CHECK(d[1].clip == 0 && is_rect(d[1].rect, 30, -1, 2, 2));
    CHECK(d[2].clip == 4 && is_rect(d[2].rect, 33, 2, 3, 3));
    CHECK(c[3].parent == 0 && c[3].opacity == 0.7f && is_rect(c[3].rect, 33, 2, 3, 3));
    CHECK(c[4].parent == 4 && c[4].opacity == 1 && is_rect(c[4].rect, 33, 2, 6, 6));
    CHECK(d[3].clip == 5 && d[3].kind == HUD_DRAW_OUTLINE && d[3].sigma == 2 && d[3].radius == 1.5f &&
          is_rect(d[3].rect, 33, 2, 3, 3));
}

static void test_outline(void)
{
    size_t count;
    const hud_draw *d;
    paint_begin(p, 1.25f);
    paint_outline(p, (hud_rect){0, 0, 20, 10}, 100, 2, 0x2563EBCC);
    paint_outline(p, (hud_rect){0, 0, 20, 10}, 0, 0.1f, 0x2563EBCC); /* at least a pixel */
    paint_outline(p, (hud_rect){0, 0, 0, 10}, 0, 2, 0x2563EBCC);     /* empty */
    paint_outline(p, (hud_rect){0, 0, 20, 10}, 0, 2, 0x2563EB00);    /* transparent */
    d = list(&count);
    CHECK(count == 2);
    CHECK(d[0].kind == HUD_DRAW_OUTLINE && d[0].sigma == 3 && d[0].radius == 6.5f && d[0].color == 0x2563EBCC &&
          is_rect(d[0].rect, 0, 0, 25, 13));
    CHECK(d[1].sigma == 1 && d[1].radius == 0);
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
    return paint_text(p, engine, rect, str(string), TEXT_SANS, size, 0x11223380);
}

/* The glyphs of the text placed with its origin at (x, y) in pixels, cut to
   the edges given, as the list should hold them. */
static bool is_cut(float scale, float x, float y, const char *string, float size, float left, float top,
                   float right, float bottom)
{
    size_t count, placed_count, n = 0;
    const hud_draw *d = list(&count);
    const text_glyph *g;
    CHECK(text_place(engine, str(string), TEXT_SANS, size, scale, &g, &placed_count));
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
                         g[i].atlas_x + cut_x, g[i].atlas_y + cut_y, 0, 0, 0, 0, 0};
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
        text_metrics m = text_measure(engine, str("Save"), TEXT_SANS, 14);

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
    text_metrics m = text_measure(engine, str(string), TEXT_SANS, 40);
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
    text_metrics m = text_measure(engine, str(string), TEXT_SANS, 20);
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
    CHECK(paint_text(p, engine, rect, str("Hi"), TEXT_SANS, 14, 0x11223300)); /* transparent */
    list(&count);
    CHECK(count == 0);

    /* Boxes and glyphs share the list, in order. */
    paint_begin(p, 1);
    paint_box(p, rect, 0, 0xFFFFFFFF);
    CHECK(paint_text(p, engine, rect, str("Hi"), TEXT_SANS, 14, 0x000000FF));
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

/* Images */

static image_library *images;

/* A red rectangle 20 wide and 10 high, as "wide". */
static const char wide_svg[] = "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'>"
                               "<rect width='20' height='10' fill='#FF0000'/></svg>";

/* Paints "wide" alone at the scale in the rectangle. Returns the count. */
static size_t image_at(float scale, hud_rect rect, bool tinted, uint32_t color)
{
    size_t count;
    paint_begin(p, scale);
    paint_image(p, images, rect, HUD_STR("wide"), tinted, color);
    list(&count);
    return count;
}

static void test_image_fit(void)
{
    CHECK(image_load(images, HUD_STR("wide"), (const uint8_t *)wide_svg, sizeof wide_svg - 1) == NULL);
    size_t count, image_count;

    /* Its own size, in its own colors, naming its pixels in the image list. */
    CHECK(image_at(1, (hud_rect){3, 4, 20, 10}, false, 0x12345678) == 1);
    const hud_draw *d = list(&count);
    const hud_image *img = paint_images(p, &image_count);
    CHECK(d[0].kind == HUD_DRAW_IMAGE && d[0].image == 0 && is_rect(d[0].rect, 3, 4, 20, 10) && d[0].clip == 0);
    CHECK(image_count == 1 && img[0].width == 20 && img[0].height == 10);
    CHECK(img[0].pixels == image_pixels(images, HUD_STR("wide"), 20, 10) && img[0].pixels[0] == 0xFFFF0000);

    /* As large as fits, in the middle, never stretched out of shape. */
    CHECK(image_at(1, (hud_rect){0, 0, 40, 40}, false, 0) == 1);
    d = list(&count);
    CHECK(is_rect(d[0].rect, 0, 10, 40, 20));
    CHECK(image_at(1, (hud_rect){0, 0, 10, 40}, false, 0) == 1);
    CHECK(is_rect(list(&count)[0].rect, 0, 18, 10, 5)); /* 17.5 rounds up */

    /* In whole pixels at the scale, the top left snapped. */
    CHECK(image_at(1.25f, (hud_rect){1, 1, 20, 10}, false, 0) == 1);
    d = list(&count);
    CHECK(is_rect(d[0].rect, 1, 1, 25, 13)); /* 12.5 rounds to 13 */
    CHECK(paint_images(p, &image_count)[0].width == 25 && paint_images(p, &image_count)[0].height == 13);
    CHECK(image_at(1.5f, (hud_rect){0.5f, 0.5f, 20, 10}, false, 0) == 1);
    d = list(&count);
    CHECK(is_whole(d[0].rect.x) && is_whole(d[0].rect.y) && d[0].rect.width == 30 && d[0].rect.height == 15);

    /* A side that would round to 0 is 1. */
    CHECK(image_at(1, (hud_rect){0, 0, 0.8f, 10}, false, 0) == 1);
    d = list(&count);
    CHECK(d[0].rect.width == 1 && d[0].rect.height == 1);

    /* Tinted: the color, keeping the image's alpha. */
    CHECK(image_at(2, (hud_rect){0, 0, 20, 10}, true, 0x11223380) == 1);
    d = list(&count);
    CHECK(d[0].kind == HUD_DRAW_TINTED_IMAGE && d[0].color == 0x11223380 && is_rect(d[0].rect, 0, 0, 40, 20));

    /* Each image item has its own entry, from 0 after paint_begin. */
    paint_begin(p, 1);
    paint_box(p, (hud_rect){0, 0, 5, 5}, 0, 0xFFFFFFFF);
    paint_image(p, images, (hud_rect){0, 0, 20, 10}, HUD_STR("wide"), false, 0);
    paint_image(p, images, (hud_rect){0, 0, 40, 20}, HUD_STR("wide"), false, 0);
    d = list(&count);
    img = paint_images(p, &image_count);
    CHECK(count == 3 && image_count == 2 && d[1].image == 0 && d[2].image == 1 && img[1].width == 40);
}

static void test_image_nothing(void)
{
    /* Nothing for an empty rectangle, a clear tint, an unknown name, or a
       side above 8192 pixels. */
    CHECK(image_at(1, (hud_rect){0, 0, 0, 10}, false, 0) == 0);
    CHECK(image_at(1, (hud_rect){0, 0, 20, -1}, false, 0) == 0);
    CHECK(image_at(1, (hud_rect){0, 0, 20, 10}, true, 0x11223300) == 0);
    paint_begin(p, 1);
    paint_image(p, images, (hud_rect){0, 0, 20, 10}, HUD_STR("nothing"), false, 0);
    paint_image(p, images, (hud_rect){0, 0, 20, 10}, HUD_STR("hud.nothing"), true, 0x000000FF);
    size_t count, image_count;
    list(&count);
    paint_images(p, &image_count);
    CHECK(count == 0 && image_count == 0);
    CHECK(image_at(1, (hud_rect){0, 0, 8194, 4097}, false, 0) == 0);
    CHECK(image_at(4, (hud_rect){0, 0, 2049, 1025}, false, 0) == 0);

    /* Nor for one wholly outside its clip, whose pixels are not drawn. */
    paint_begin(p, 1);
    paint_cut(p, (hud_rect){0, 0, 10, 10}, 0);
    paint_image(p, images, (hud_rect){10, 0, 20, 10}, HUD_STR("wide"), false, 0);
    list(&count);
    paint_images(p, &image_count);
    CHECK(count == 0 && image_count == 0);
    paint_image(p, images, (hud_rect){5, 0, 20, 10}, HUD_STR("wide"), false, 0);
    const hud_draw *d = list(&count);
    paint_images(p, &image_count);
    CHECK(count == 1 && d[0].clip == 1 && image_count == 1);
}

/* A built-in icon is found by name; lift and fade move and hold images as
   any other item. */
static void test_image_lift_and_fade(void)
{
    size_t count;
    hud_placed placed[2] = {{HUD_NO_HANDLE, {0, 0, 50, 50}, HUD_NO_CLIP, 0, 0, {0, 0}, false, {0, 0}}, {HUD_NO_HANDLE, {0, 0, 24, 24}, 0, 0, 0, {0, 0}, false, {0, 0}}};
    paint_begin(p, 1);
    paint_node(p, placed, 0);
    paint_fade(p, 0.5f, 2);
    paint_node(p, placed, 1);
    paint_image(p, images, (hud_rect){10, 10, 24, 24}, HUD_STR("hud.folder"), true, 0x000000FF);
    paint_lift(p, 1, 5.4f, -3.6f);
    paint_node(p, placed, 1);
    paint_image(p, images, (hud_rect){10, 10, 24, 24}, HUD_STR("hud.folder"), true, 0x000000FF);
    const hud_draw *d = list(&count);
    size_t clip_count;
    const hud_clip *c = paint_clips(p, &clip_count);
    CHECK(count == 2 && d[0].kind == HUD_DRAW_TINTED_IMAGE && is_rect(d[0].rect, 10, 10, 24, 24));
    CHECK(d[0].clip == 1 && clip_count == 1 && c[0].opacity == 0.5f && is_rect(c[0].rect, 10, 10, 24, 24));
    CHECK(d[1].clip == 0 && is_rect(d[1].rect, 15, 6, 24, 24) && d[1].image == 1);
}

int main(void)
{
    paint_free(NULL);
    p = paint_new();
    test_rounding();
    test_half_pixels();
    test_neighbours_touch();
    test_radius();
    test_skipped();
    test_large();
    test_order_and_reuse();
    test_line();
    test_clips();
    test_shadow();
    test_fades();
    test_lift();
    test_outline();

    engine = text_new();
    test_text_place();
    test_text_fits();
    test_text_cut();
    test_text_nothing();
    test_text_atlas_full();
    text_free(engine);

    images = image_library_new();
    test_image_fit();
    test_image_nothing();
    test_image_lift_and_fade();
    image_library_free(images);
    paint_free(p);
    return 0;
}
