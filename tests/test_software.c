#include "software.h"
#include "test.h"

#define WHITE 0xFFFFFFFFu

enum { MAX_SIDE = 32 };

static uint32_t image[MAX_SIDE * MAX_SIDE];
static int width, height;

/* Starts an image of the given size, all of one value. */
static void start(int w, int h, uint32_t value)
{
    width = w;
    height = h;
    for (int i = 0; i < w * h; i++)
        image[i] = value;
}

static void draw(float x, float y, float w, float h, float radius, uint32_t color)
{
    hud_draw d = {{x, y, w, h}, radius, color};
    software_draw(image, width, height, &d, 1);
}

static uint32_t at(int x, int y)
{
    return image[y * width + x];
}

/* True if the pixels inside the rectangle are inside and the rest outside. */
static bool only_in(int x0, int y0, int x1, int y1, uint32_t inside, uint32_t outside)
{
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            if (at(x, y) != (x >= x0 && x < x1 && y >= y0 && y < y1 ? inside : outside))
                return false;
    return true;
}

/* True if the image is the same when flipped either way. */
static bool is_symmetric(void)
{
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            if (at(x, y) != at(width - 1 - x, y) || at(x, y) != at(x, height - 1 - y))
                return false;
    return true;
}

static void test_plain(void)
{
    start(4, 3, WHITE);
    draw(1, 1, 2, 1, 0, 0x112233FF);
    CHECK(only_in(1, 1, 3, 2, 0xFF112233, WHITE));

    /* Over a pixel whose alpha is not FF, the result is still opaque. */
    start(2, 2, 0x00000000);
    draw(0, 0, 2, 2, 0, 0xABCDEFFF);
    CHECK(only_in(0, 0, 2, 2, 0xFFABCDEF, 0));
}

static void test_overlapping(void)
{
    /* Later items are on top. */
    start(4, 4, WHITE);
    hud_draw list[] = {
        {{0, 0, 3, 3}, 0, 0xFF0000FF},
        {{1, 1, 3, 3}, 0, 0x0000FFFF},
    };
    software_draw(image, width, height, list, 2);
    CHECK(at(0, 0) == 0xFFFF0000 && at(2, 0) == 0xFFFF0000 && at(0, 2) == 0xFFFF0000);
    CHECK(at(1, 1) == 0xFF0000FF && at(3, 3) == 0xFF0000FF && at(2, 2) == 0xFF0000FF);
    CHECK(at(3, 0) == WHITE && at(0, 3) == WHITE);
}

/* The expected channel: the color over the pixel, rounded to the nearest. */
static uint32_t over(uint32_t color, uint32_t pixel, uint32_t alpha)
{
    return (color * alpha + pixel * (255 - alpha) + 127) / 255;
}

static void test_translucent(void)
{
    /* Black at half over white, and twice. */
    start(3, 1, WHITE);
    draw(0, 0, 2, 1, 0, 0x00000080);
    CHECK(at(0, 0) == 0xFF7F7F7F && at(2, 0) == WHITE);
    draw(1, 0, 2, 1, 0, 0x00000080);
    CHECK(at(0, 0) == 0xFF7F7F7F && at(1, 0) == 0xFF3F3F3F && at(2, 0) == 0xFF7F7F7F);

    /* Alpha 0 changes nothing, not even the pixel's alpha. */
    start(1, 1, 0x00123456);
    draw(0, 0, 1, 1, 0, 0xFFFFFF00);
    CHECK(at(0, 0) == 0x00123456);

    /* Every alpha and color value over a few backgrounds, with each channel
       different so that a mix-up between them shows. */
    static const uint32_t backgrounds[] = {0, 1, 127, 128, 254, 255};
    start(1, 1, 0);
    for (size_t b = 0; b < sizeof backgrounds / sizeof *backgrounds; b++) {
        uint32_t back = backgrounds[b];
        for (uint32_t alpha = 1; alpha < 256; alpha++) {
            for (uint32_t c = 0; c < 256; c++) {
                uint32_t red = c, green = 255 - c, blue = (c * 7) & 0xFF;
                image[0] = back << 16 | (255 - back) << 8 | back;
                draw(0, 0, 1, 1, 0, red << 24 | green << 16 | blue << 8 | alpha);
                uint32_t want = 0xFF000000 | over(red, back, alpha) << 16 | over(green, 255 - back, alpha) << 8 |
                                over(blue, back, alpha);
                CHECK(image[0] == want);
            }
        }
    }
}

static void test_corners(void)
{
    /* Radius 5 on 16 x 16, at (2, 2). */
    start(20, 20, WHITE);
    draw(2, 2, 16, 16, 5, 0x000000FF);
    CHECK(is_symmetric());
    CHECK(at(2, 2) == WHITE);      /* outside the circle */
    CHECK(at(3, 3) == 0xFF737373); /* 0.55 covered */
    CHECK(at(7, 2) == 0xFF000000 && at(2, 7) == 0xFF000000); /* where the straight edges start */
    CHECK(at(6, 2) != 0xFF000000 && at(2, 6) != 0xFF000000);
    CHECK(at(10, 10) == 0xFF000000 && at(1, 10) == WHITE && at(10, 18) == WHITE);

    /* A full circle, and a radius above half the side gives the same. */
    start(10, 10, WHITE);
    draw(0, 0, 10, 10, 5, 0x000000FF);
    CHECK(is_symmetric());
    CHECK(at(0, 4) == 0xFF070707); /* 0.97 covered */
    CHECK(at(0, 0) == WHITE && at(4, 4) == 0xFF000000);
    uint32_t circle[100];
    for (int i = 0; i < 100; i++)
        circle[i] = image[i];
    start(10, 10, WHITE);
    draw(0, 0, 10, 10, 100, 0x000000FF);
    for (int i = 0; i < 100; i++)
        CHECK(image[i] == circle[i]);

    /* Radius 0, and below 0, are square. */
    start(4, 4, WHITE);
    draw(0, 0, 4, 4, 0, 0x000000FF);
    CHECK(only_in(0, 0, 4, 4, 0xFF000000, 0));
    draw(0, 0, 4, 4, -3, 0xFFFFFFFF);
    CHECK(only_in(0, 0, 4, 4, WHITE, 0));

    /* Below a pixel: only the corner pixel itself is partly covered. */
    start(4, 4, WHITE);
    draw(0, 0, 4, 4, 0.75f, 0x000000FF);
    CHECK(is_symmetric());
    CHECK(at(0, 0) == 0xFF1A1A1A && at(1, 0) == 0xFF000000 && at(0, 1) == 0xFF000000);

    /* Translucent corners scale the color's alpha. */
    start(10, 10, WHITE);
    draw(0, 0, 10, 10, 5, 0x00000080);
    CHECK(is_symmetric());
    CHECK(at(0, 4) == 0xFF838383 && at(4, 4) == 0xFF7F7F7F && at(0, 0) == WHITE);
}

static void test_clipping(void)
{
    /* Past each side. */
    start(3, 3, WHITE);
    draw(-2, -2, 4, 4, 0, 0x000000FF);
    CHECK(only_in(0, 0, 2, 2, 0xFF000000, WHITE));
    start(3, 3, WHITE);
    draw(2, 1, 10, 10, 0, 0x000000FF);
    CHECK(only_in(2, 1, 3, 3, 0xFF000000, WHITE));

    /* Wholly outside on each side, and empty. */
    start(3, 3, WHITE);
    draw(-3, 0, 3, 3, 0, 0x000000FF);
    draw(3, 0, 3, 3, 0, 0x000000FF);
    draw(0, -3, 3, 3, 0, 0x000000FF);
    draw(0, 3, 3, 3, 0, 0x000000FF);
    draw(1, 1, 0, 1, 0, 0x000000FF);
    draw(1, 1, 1, -1, 0, 0x000000FF);
    CHECK(only_in(0, 0, 0, 0, 0, WHITE));

    /* Far beyond the range of int. */
    draw(1e12f, 0, 10, 10, 0, 0x000000FF);
    draw(0, -1e12f, 10, 10, 0, 0x000000FF);
    draw(-1e12f, -1e12f, 1e12f, 1e12f, 3, 0x000000FF);
    CHECK(only_in(0, 0, 0, 0, 0, WHITE));
    draw(-1e12f, -1e12f, 2e12f, 2e12f, 1e12f, 0x000000FF);
    CHECK(only_in(0, 0, 3, 3, 0xFF000000, 0));
    start(3, 3, WHITE);
    draw(1, 1, 1e12f, 1e12f, 0, 0x000000FF);
    CHECK(only_in(1, 1, 3, 3, 0xFF000000, WHITE));

    /* A rounded corner partly outside keeps its shape. */
    start(10, 10, WHITE);
    draw(0, 0, 10, 10, 5, 0x000000FF);
    uint32_t whole = at(5, 0);
    start(10, 10, WHITE);
    draw(-5, 0, 10, 10, 5, 0x000000FF);
    CHECK(at(0, 0) == whole);
}

static void test_edge_cases(void)
{
    /* An empty list, and an image without pixels. */
    start(2, 2, WHITE);
    software_draw(image, width, height, NULL, 0);
    CHECK(only_in(0, 0, 0, 0, 0, WHITE));
    hud_draw d = {{0, 0, 1, 1}, 0, 0x000000FF};
    software_draw(NULL, 0, 0, &d, 1);
    software_draw(NULL, -1, 5, &d, 1);

    /* One pixel. */
    start(1, 1, WHITE);
    draw(0, 0, 1, 1, 0.5f, 0x00000080);
    CHECK(at(0, 0) == 0xFF7F7F7F);
    draw(-1, -1, 3, 3, 1.5f, 0x000000FF);
    CHECK(at(0, 0) == 0xFF000000);
}

int main(void)
{
    test_plain();
    test_overlapping();
    test_translucent();
    test_corners();
    test_clipping();
    test_edge_cases();
    return 0;
}
