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
    hud_draw d = {{x, y, w, h}, radius, color, HUD_DRAW_BOX, 0, 0, 0};
    software_draw(image, width, height, &d, 1, NULL, NULL, 0);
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
        {{0, 0, 3, 3}, 0, 0xFF0000FF, HUD_DRAW_BOX, 0, 0, 0},
        {{1, 1, 3, 3}, 0, 0x0000FFFF, HUD_DRAW_BOX, 0, 0, 0},
    };
    software_draw(image, width, height, list, 2, NULL, NULL, 0);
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
    software_draw(image, width, height, NULL, 0, NULL, NULL, 0);
    CHECK(only_in(0, 0, 0, 0, 0, WHITE));
    hud_draw d = {{0, 0, 1, 1}, 0, 0x000000FF, HUD_DRAW_BOX, 0, 0, 0};
    software_draw(NULL, 0, 0, &d, 1, NULL, NULL, 0);
    software_draw(NULL, -1, 5, &d, 1, NULL, NULL, 0);

    /* One pixel. */
    start(1, 1, WHITE);
    draw(0, 0, 1, 1, 0.5f, 0x00000080);
    CHECK(at(0, 0) == 0xFF7F7F7F);
    draw(-1, -1, 3, 3, 1.5f, 0x000000FF);
    CHECK(at(0, 0) == 0xFF000000);
}

/* Glyphs */

/* An atlas of 5 x 4, with coverage that differs everywhere. */
enum { ATLAS_WIDTH = 5 };
static const uint8_t atlas[] = {
    0,   1,   2,   3,   4,
    10,  255, 128, 0,   14,
    20,  64,  200, 255, 24,
    30,  31,  32,  33,  34,
};

static void glyph(float x, float y, float w, float h, int32_t atlas_x, int32_t atlas_y, uint32_t color)
{
    hud_draw d = {{x, y, w, h}, 0, color, HUD_DRAW_GLYPH, atlas_x, atlas_y, 0};
    software_draw(image, width, height, &d, 1, NULL, atlas, ATLAS_WIDTH);
}

/* The atlas coverage at (x, y). */
static uint32_t cover(int x, int y)
{
    return atlas[y * ATLAS_WIDTH + x];
}

/* The expected gray of a black glyph pixel with this coverage over white. */
static uint32_t gray(uint32_t coverage, uint32_t alpha)
{
    uint32_t v = over(0, 255, (alpha * coverage + 127) / 255);
    return 0xFF000000 | v << 16 | v << 8 | v;
}

static void test_glyphs(void)
{
    /* The 3 x 2 at (1, 1) in the atlas, drawn at (2, 1). Coverage 0 leaves the
       pixel alone; 255 with an opaque color gives the color itself. */
    start(6, 4, 0x00ABCDEF);
    glyph(2, 1, 3, 2, 1, 1, 0x000000FF);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 6; x++) {
            bool in = x >= 2 && x < 5 && y >= 1 && y < 3;
            uint32_t c = in ? cover(x - 1, y) : 0;
            if (!c)
                CHECK(at(x, y) == 0x00ABCDEF);
            else
                CHECK(at(x, y) == (0xFF000000 | over(0, 0xAB, c) << 16 | over(0, 0xCD, c) << 8 | over(0, 0xEF, c)));
        }
    }
    CHECK(at(2, 1) == 0xFF000000);

    /* Coverage scales the color's alpha, with no gamma step, for every
       coverage and a few alphas, each channel different. */
    static const uint32_t alphas[] = {1, 64, 128, 255};
    uint8_t ramp[256];
    for (int i = 0; i < 256; i++)
        ramp[i] = (uint8_t)i;
    for (size_t a = 0; a < sizeof alphas / sizeof *alphas; a++) {
        start(1, 1, 0);
        for (uint32_t c = 1; c < 256; c++) {
            image[0] = 0xFF2080F0;
            hud_draw d = {{0, 0, 1, 1}, 0, 0x10C04000 | alphas[a], HUD_DRAW_GLYPH, (int32_t)c, 0, 0};
            software_draw(image, 1, 1, &d, 1, NULL, ramp, 256);
            uint32_t alpha = (alphas[a] * c + 127) / 255;
            CHECK(image[0] == (0xFF000000 | over(0x10, 0x20, alpha) << 16 | over(0xC0, 0x80, alpha) << 8 |
                               over(0x40, 0xF0, alpha)));
        }
    }

    /* Translucent black text over white. */
    start(3, 1, WHITE);
    glyph(0, 0, 3, 1, 1, 2, 0x00000080);
    CHECK(at(0, 0) == gray(64, 0x80) && at(1, 0) == gray(200, 0x80) && at(2, 0) == gray(255, 0x80));
}

static void test_glyph_clipping(void)
{
    /* Past the top left and the bottom right, the right part of the atlas is used. */
    start(2, 2, WHITE);
    glyph(-1, -1, 3, 3, 1, 1, 0x000000FF);
    CHECK(at(0, 0) == gray(cover(2, 2), 255) && at(1, 0) == gray(cover(3, 2), 255));
    CHECK(at(0, 1) == gray(cover(2, 3), 255) && at(1, 1) == gray(cover(3, 3), 255));
    start(2, 2, WHITE);
    glyph(1, 1, 4, 3, 0, 0, 0x000000FF);
    CHECK(at(0, 0) == WHITE && at(1, 0) == WHITE && at(0, 1) == WHITE && at(1, 1) == WHITE); /* coverage 0 */
    glyph(1, 1, 4, 3, 1, 1, 0x000000FF);
    CHECK(at(1, 1) == 0xFF000000 && at(0, 0) == WHITE && at(0, 1) == WHITE);

    /* Wholly outside, far away, transparent, or empty: nothing. */
    start(3, 3, WHITE);
    glyph(-3, 0, 3, 3, 1, 1, 0x000000FF);
    glyph(3, 0, 3, 3, 1, 1, 0x000000FF);
    glyph(0, 3, 3, 3, 1, 1, 0x000000FF);
    glyph(0, -3, 3, 3, 1, 1, 0x000000FF);
    glyph(1e12f, 1, 3, 1, 1, 1, 0x000000FF);
    glyph(1, -1e12f, 3, 1, 1, 1, 0x000000FF);
    glyph(0, 0, 3, 3, 1, 1, 0x00000000);
    glyph(0, 0, 0, 3, 1, 1, 0x000000FF);
    CHECK(only_in(0, 0, 0, 0, 0, WHITE));

    /* Glyphs and boxes are drawn in list order. */
    start(2, 1, WHITE);
    hud_draw list[] = {
        {{0, 0, 2, 1}, 0, 0xFF0000FF, HUD_DRAW_BOX, 0, 0, 0},
        {{0, 0, 2, 1}, 0, 0x0000FFFF, HUD_DRAW_GLYPH, 1, 1, 0},
        {{1, 0, 1, 1}, 0, 0x00FF00FF, HUD_DRAW_BOX, 0, 0, 0},
    };
    software_draw(image, width, height, list, 3, NULL, atlas, ATLAS_WIDTH);
    CHECK(at(0, 0) == 0xFF0000FF && at(1, 0) == 0xFF00FF00);
}

/* Clips */

static hud_draw box(float x, float y, float w, float h, float radius, uint32_t color, uint32_t clip)
{
    return (hud_draw){{x, y, w, h}, radius, color, HUD_DRAW_BOX, 0, 0, clip};
}

static void draw_list(const hud_draw *list, size_t count, const hud_clip *clips)
{
    software_draw(image, width, height, list, count, clips, atlas, ATLAS_WIDTH);
}

static uint32_t saved[MAX_SIDE * MAX_SIDE];

static void save(void)
{
    for (int i = 0; i < width * height; i++)
        saved[i] = image[i];
}

static bool same_as_saved(void)
{
    for (int i = 0; i < width * height; i++)
        if (image[i] != saved[i])
            return false;
    return true;
}

static void test_clip_rectangle(void)
{
    /* A square clip keeps items within its rectangle, glyphs too. */
    hud_clip clips[] = {{{1, 1, 2, 2}, 0, 0}};
    hud_draw list[] = {box(0, 0, 4, 4, 0, 0x000000FF, 1)};
    start(4, 4, WHITE);
    draw_list(list, 1, clips);
    CHECK(only_in(1, 1, 3, 3, 0xFF000000, WHITE));
    hud_draw text[] = {{{0, 0, 4, 2}, 0, 0x000000FF, HUD_DRAW_GLYPH, 0, 1, 1}};
    start(4, 4, WHITE);
    draw_list(text, 1, clips);
    CHECK(at(0, 1) == WHITE && at(1, 1) == gray(cover(1, 2), 255) && at(2, 1) == gray(cover(2, 2), 255));
    CHECK(at(3, 1) == WHITE && at(1, 0) == WHITE && at(1, 2) == WHITE);

    /* Clips partly or wholly outside the image, and empty ones. */
    hud_clip outside[] = {{{-5, 2, 7, 10}, 3, 0}, {{10, 0, 4, 4}, 0, 0}, {{1, 1, 0, 2}, 0, 0}};
    hud_draw cut[] = {box(0, 0, 4, 4, 0, 0x000000FF, 1), box(0, 0, 4, 4, 0, 0x000000FF, 2),
                      box(0, 0, 4, 4, 0, 0x000000FF, 3)};
    start(4, 4, WHITE);
    draw_list(cut, 3, outside);
    CHECK(at(0, 3) == 0xFF000000 && at(0, 2) != 0xFF000000 && at(0, 2) != WHITE && at(1, 2) == WHITE);
    CHECK(at(2, 3) == WHITE && at(0, 1) == WHITE);
}

static void test_clip_corners(void)
{
    /* An opaque square in a rounded clip is the same as a rounded box. */
    start(20, 20, WHITE);
    draw(2, 2, 16, 16, 5, 0x2563EBFF);
    save();
    hud_clip clips[] = {{{2, 2, 16, 16}, 5, 0}, {{2, 2, 16, 16}, 5, 1}, {{4, 4, 12, 12}, 3, 1}};
    hud_draw one[] = {box(2, 2, 16, 16, 0, 0x2563EBFF, 1)};
    start(20, 20, WHITE);
    draw_list(one, 1, clips);
    CHECK(same_as_saved());

    /* A square over another at the corners shows nothing of the one beneath,
       nor of the white beyond: the same as a rounded box of its color. Also
       when it reaches past the clip, and when the beneath one was drawn with
       its own rounding. */
    hud_draw two[] = {box(2, 2, 16, 16, 0, 0xDC2626FF, 1), box(0, 0, 20, 20, 0, 0x2563EBFF, 1)};
    start(20, 20, WHITE);
    draw_list(two, 2, clips);
    CHECK(same_as_saved());
    two[0].radius = 5;
    start(20, 20, WHITE);
    draw_list(two, 2, clips);
    CHECK(at(2, 2) == WHITE && at(10, 10) == 0xFF2563EB && at(3, 3) == saved[3 * 20 + 3]);

    /* The same with a clip in a clip of the same outline. */
    hud_draw nested[] = {box(2, 2, 16, 16, 0, 0xDC2626FF, 1), box(2, 2, 16, 16, 0, 0x059669FF, 2),
                         box(2, 2, 16, 16, 0, 0x2563EBFF, 2)};
    start(20, 20, WHITE);
    draw_list(nested, 3, clips);
    CHECK(same_as_saved());

    /* A smaller clip inside: its corners are rounded over the outer color,
       as boxes drawn one over the other would be. */
    start(20, 20, WHITE);
    draw(2, 2, 16, 16, 5, 0xDC2626FF);
    draw(4, 4, 12, 12, 3, 0x2563EBFF);
    save();
    hud_draw inner[] = {box(2, 2, 16, 16, 0, 0xDC2626FF, 1), box(0, 0, 20, 20, 0, 0x2563EBFF, 3)};
    start(20, 20, WHITE);
    draw_list(inner, 2, clips);
    CHECK(same_as_saved());

    /* Something drawn later, in no clip, is not cut, even at the corners. */
    hud_draw after[] = {box(2, 2, 16, 16, 0, 0xDC2626FF, 1), box(0, 0, 4, 4, 0, 0x059669FF, 0)};
    start(20, 20, WHITE);
    draw_list(after, 2, clips);
    CHECK(at(0, 0) == 0xFF059669 && at(2, 2) == 0xFF059669 && at(3, 3) == 0xFF059669);
    CHECK(at(4, 4) == 0xFFDC2626 && at(2, 6) != 0xFFDC2626 && at(2, 6) != WHITE);

    /* Two clips one after the other, each cut at its own corners. */
    hud_clip pair[] = {{{0, 0, 10, 10}, 5, 0}, {{10, 0, 10, 10}, 5, 0}};
    hud_draw both[] = {box(0, 0, 10, 10, 0, 0x000000FF, 1), box(10, 0, 10, 10, 0, 0x000000FF, 2)};
    start(20, 10, WHITE);
    draw(0, 0, 10, 10, 5, 0x000000FF);
    draw(10, 0, 10, 10, 5, 0x000000FF);
    save();
    start(20, 10, WHITE);
    draw_list(both, 2, pair);
    CHECK(same_as_saved());

    /* A translucent color in a clip is within a step of rounding of the same
       rounded box. */
    start(20, 20, WHITE);
    draw(2, 2, 16, 16, 5, 0x2563EB80);
    save();
    hud_draw faint[] = {box(2, 2, 16, 16, 0, 0x2563EB80, 1)};
    start(20, 20, WHITE);
    draw_list(faint, 1, clips);
    for (int i = 0; i < width * height; i++)
        for (int shift = 0; shift < 24; shift += 8) {
            int a = (int)(image[i] >> shift & 0xFF), b = (int)(saved[i] >> shift & 0xFF);
            CHECK(a - b <= 1 && b - a <= 1);
        }
}

int main(void)
{
    test_plain();
    test_overlapping();
    test_translucent();
    test_corners();
    test_clipping();
    test_edge_cases();
    test_glyphs();
    test_glyph_clipping();
    test_clip_rectangle();
    test_clip_corners();
    return 0;
}
