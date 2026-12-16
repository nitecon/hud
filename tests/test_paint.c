#include "paint.h"
#include "test.h"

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
    paint_free(p);
    return 0;
}
