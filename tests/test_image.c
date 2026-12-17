#include "image.h"
#include "test.h"

#include <string.h>
#include <time.h>

/* The names of the built-in icons, from the table image is built with. */
#include "icons_data.h"

/* Reads a big-endian number, as PNG stores them. */
static uint32_t number_at(const uint8_t *at)
{
    return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}

/* Checks the signature, the header and the chunk sequence: IHDR, IDAT, IEND.
   The color type is 2 for RGB and 6 for RGBA. */
static void check_png(const uint8_t *png, size_t size, int width, int height, int type)
{
    static const uint8_t signature[] = {137, 'P', 'N', 'G', '\r', '\n', 26, '\n'};
    CHECK(png && size > 8 + 25 + 12 + 12);
    CHECK(memcmp(png, signature, 8) == 0);
    CHECK(number_at(png + 8) == 13 && memcmp(png + 12, "IHDR", 4) == 0);
    CHECK(number_at(png + 16) == (uint32_t)width && number_at(png + 20) == (uint32_t)height);
    /* 8 bits, the only compression and filter methods, not interlaced. */
    CHECK(png[24] == 8 && png[25] == type && png[26] == 0 && png[27] == 0 && png[28] == 0);
    uint32_t data = number_at(png + 33);
    CHECK(memcmp(png + 37, "IDAT", 4) == 0 && 33 + 12 + data + 12 == size);
    CHECK(number_at(png + size - 12) == 0 && memcmp(png + size - 8, "IEND", 4) == 0);
}

static void test_encode(void)
{
    /* Red, green, blue; white, black and grey. The PNG is the same on every
       platform, so its bytes are checked exactly. They were checked once with
       Python's zlib: the first row is unfiltered, and the second uses the row
       above. */
    static const uint32_t pixels[] = {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFFFFFFFF, 0xFF000000, 0xFF808080};
    static const uint8_t want[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
        0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x02,
        0x08, 0x02, 0x00, 0x00, 0x00, 0x12, 0x16, 0xF1, 0x4D, 0x00, 0x00, 0x00,
        0x18, 0x49, 0x44, 0x41, 0x54, 0x78, 0x5E, 0x63, 0xF8, 0xCF, 0xC0, 0x00,
        0xC1, 0x4C, 0x0C, 0xFF, 0xFF, 0x33, 0x30, 0x32, 0x34, 0x34, 0x34, 0x02,
        0x00, 0x3E, 0xF2, 0x06, 0x80, 0xC3, 0x2A, 0xFD, 0x85, 0x00, 0x00, 0x00,
        0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };
    size_t size;
    uint8_t *png = image_png(pixels, 3, 2, false, &size);
    check_png(png, size, 3, 2, 2);
    CHECK(size == sizeof want && memcmp(png, want, size) == 0);

    /* The alpha is left out. */
    uint32_t clear[6];
    for (int i = 0; i < 6; i++)
        clear[i] = pixels[i] & 0x00FFFFFF;
    size_t clear_size;
    uint8_t *clear_png = image_png(clear, 3, 2, false, &clear_size);
    CHECK(clear_size == size && memcmp(clear_png, png, size) == 0);
    free(clear_png);
    free(png);
}

static void test_alpha(void)
{
    /* Opaque red, red at half, nothing, and a quarter of 0x804020, all
       premultiplied. They are written as RGBA with straight alpha: FF0000FF,
       FF000080, 00000000 and 80402040. The bytes were checked once with
       Python's zlib, as above. */
    static const uint32_t pixels[] = {0xFFFF0000, 0x80800000, 0x00000000, 0x40201008};
    static const uint8_t want[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
        0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02,
        0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xB6, 0x0D, 0x24, 0x00, 0x00, 0x00,
        0x16, 0x49, 0x44, 0x41, 0x54, 0x78, 0x5E, 0x63, 0xFC, 0xCF, 0xC0, 0x00,
        0x44, 0x0C, 0x8D, 0x0C, 0x20, 0xD0, 0xE0, 0xA0, 0xE0, 0x00, 0x00, 0x27,
        0x4F, 0x03, 0xA1, 0x8D, 0x7F, 0x3E, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x49,
        0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
    };
    size_t size;
    uint8_t *png = image_png(pixels, 2, 2, true, &size);
    check_png(png, size, 2, 2, 6);
    CHECK(size == sizeof want && memcmp(png, want, size) == 0);
    free(png);

    /* Without alpha, a pixel that is not opaque is written as it is. */
    png = image_png(pixels, 2, 2, false, &size);
    check_png(png, size, 2, 2, 2);
    free(png);

    /* The largest is allowed with alpha too. */
    static uint32_t row[8192];
    png = image_png(row, 8192, 1, true, &size);
    check_png(png, size, 8192, 1, 6);
    free(png);
}

static void test_sizes(void)
{
    static uint32_t row[8192];
    size_t size;

    /* The smallest, and the longest allowed in each direction. */
    uint8_t *png = image_png(row, 1, 1, false, &size);
    check_png(png, size, 1, 1, 2);
    free(png);
    png = image_png(row, 8192, 1, false, &size);
    check_png(png, size, 8192, 1, 2);
    free(png);
    png = image_png(row, 1, 8192, false, &size);
    check_png(png, size, 1, 8192, 2);
    free(png);

    /* Outside 1 to 8192. */
    static const int bad[][2] = {{0, 1}, {1, 0}, {-1, 1}, {1, -1}, {8193, 1}, {1, 8193}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        size = 99;
        CHECK(image_png(row, bad[i][0], bad[i][1], i % 2 == 0, &size) == NULL && size == 0);
    }
}

/* SVG */

#define SVG(body) "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>" body "</svg>"

static const char *load(image_library *library, const char *name, const char *svg)
{
    return image_load(library, (hud_str){name, strlen(name)}, (const uint8_t *)svg, strlen(svg));
}

static const uint32_t *draw(image_library *library, const char *name, int width, int height)
{
    return image_pixels(library, (hud_str){name, strlen(name)}, width, height);
}

/* Every pixel of a drawing is the same. */
static bool all(const uint32_t *pixels, int width, int height, uint32_t want)
{
    for (int i = 0; i < width * height; i++)
        if (pixels[i] != want)
            return false;
    return true;
}

/* FNV-1a, over the pixels as numbers, so the same on every platform. */
static uint64_t hash(const uint32_t *pixels, int width, int height)
{
    uint64_t h = 14695981039346656037u;
    for (int i = 0; i < width * height; i++) {
        h ^= pixels[i];
        h *= 1099511628211u;
    }
    return h;
}

static void check_size(image_library *library, const char *name, float width, float height)
{
    float w = -1, h = -1;
    CHECK(image_size(library, (hud_str){name, strlen(name)}, &w, &h));
    CHECK(w == width && h == height);
}

static void test_load(void)
{
    image_library *library = image_library_new();
    CHECK(load(library, "red", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);
    check_size(library, "red", 24, 24);
    const uint32_t *pixels = draw(library, "red", 24, 24);
    CHECK(pixels && all(pixels, 24, 24, 0xFFFF0000));

    /* Any size, stretched to it. */
    pixels = draw(library, "red", 3, 7);
    CHECK(pixels && all(pixels, 3, 7, 0xFFFF0000));

    /* Names are told apart exactly, and need not end in a NUL. */
    float w, h;
    CHECK(!image_size(library, HUD_STR("Red"), &w, &h));
    CHECK(!image_size(library, HUD_STR(""), &w, &h));
    CHECK(image_size(library, (hud_str){"redder", 3}, &w, &h));
    CHECK(!draw(library, "blue", 24, 24));

    /* The bytes are not kept. */
    char svg[] = SVG("<rect width='24' height='24' fill='blue'/>");
    CHECK(image_load(library, HUD_STR("blue"), (const uint8_t *)svg, strlen(svg)) == NULL);
    memset(svg, 'x', strlen(svg));
    pixels = draw(library, "blue", 2, 2);
    CHECK(pixels && all(pixels, 2, 2, 0xFF0000FF));

    /* An empty name is a name like any other. */
    CHECK(load(library, "", SVG("")) == NULL);
    pixels = draw(library, "", 4, 4);
    CHECK(pixels && all(pixels, 4, 4, 0));
    image_library_free(library);
    image_library_free(NULL);
}

static void test_replace(void)
{
    image_library *library = image_library_new();
    CHECK(load(library, "a", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);
    uint32_t *pixels = (uint32_t *)draw(library, "a", 4, 4);
    CHECK(pixels && all(pixels, 4, 4, 0xFFFF0000));

    /* A load that fails changes nothing: the pixels kept are still there. */
    pixels[0] = 0x12345678;
    CHECK(load(library, "a", "<svg") != NULL);
    CHECK(load(library, "a", "<svg xmlns='http://www.w3.org/2000/svg' width='0' height='5'/>") != NULL);
    check_size(library, "a", 24, 24);
    CHECK(draw(library, "a", 4, 4) == pixels && pixels[0] == 0x12345678);

    /* One that works replaces the image and drops its pixels. */
    CHECK(load(library, "a", "<svg xmlns='http://www.w3.org/2000/svg' width='48' height='24'>"
                             "<rect width='48' height='24' fill='lime'/></svg>") == NULL);
    check_size(library, "a", 48, 24);
    pixels = (uint32_t *)draw(library, "a", 4, 4);
    CHECK(pixels && all(pixels, 4, 4, 0xFF00FF00));

    /* Others are left alone. */
    CHECK(load(library, "b", SVG("<rect width='24' height='24' fill='blue'/>")) == NULL);
    CHECK(load(library, "a", SVG("")) == NULL);
    pixels = (uint32_t *)draw(library, "b", 4, 4);
    CHECK(pixels && all(pixels, 4, 4, 0xFF0000FF));
    image_library_free(library);
}

static void test_unload(void)
{
    image_library *library = image_library_new();
    CHECK(!image_unload(library, HUD_STR("a")));
    CHECK(load(library, "a", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);
    CHECK(load(library, "b", SVG("<rect width='24' height='24' fill='blue'/>")) == NULL);
    CHECK(load(library, "c", SVG("<rect width='24' height='24' fill='lime'/>")) == NULL);
    CHECK(draw(library, "a", 8, 8) && draw(library, "b", 8, 8));
    CHECK(image_unload(library, HUD_STR("a")));
    CHECK(!image_unload(library, HUD_STR("a")));
    float w, h;
    CHECK(!image_size(library, HUD_STR("a"), &w, &h));
    CHECK(!draw(library, "a", 8, 8));
    CHECK(all(draw(library, "b", 8, 8), 8, 8, 0xFF0000FF));
    CHECK(all(draw(library, "c", 8, 8), 8, 8, 0xFF00FF00));

    /* It can be loaded again. */
    CHECK(load(library, "a", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);
    CHECK(all(draw(library, "a", 8, 8), 8, 8, 0xFFFF0000));
    image_library_free(library);
}

/* The size an SVG states, and what it has without one. */
static void test_svg_size(void)
{
    static const struct {
        const char *attributes;
        float width, height; /* 0 if it does not load */
    } cases[] = {
        {"width='24' height='16'", 24, 16},
        {"width='24px' height='1.5e1'", 24, 15},
        {"width='1in' height='2.54cm'", 96, 96},
        {"width='72pt' height='6pc'", 96, 96},
        {"width='25.4mm' height='1000000'", 96, 1000000},
        /* From the viewBox: its size, or its proportions. */
        {"viewBox='0 0 48 24'", 48, 24},
        {"viewBox='-10,-10,48,24'", 48, 24},
        {"width='96' viewBox='0 0 48 24'", 96, 48},
        {"height='96' viewBox='0 0 48 24'", 192, 96},
        {"width='50%' height='50%' viewBox='0 0 48 24'", 48, 24},
        {"width='0' viewBox='0 0 10 20'", 10, 20},
        {"width='0' height='10' viewBox='0 0 10 20'", 5, 10},
        {"width='100%' viewBox='0 0 48 24'", 48, 24},
        /* Neither: 300 by 150. A side that cannot be read is not stated. */
        {"", 300, 150},
        {"width='100%' height='100%'", 300, 150},
        {"width='NaN' height='10'", 300, 10},
        {"width='-5' height='10'", 300, 10},
        {"width='1e39' height='10'", 300, 10},
        {"width='10' height='inf'", 10, 150},
        {"viewBox='0 0 0 10'", 300, 150},
        {"viewBox='0 0 NaN 10'", 300, 150},
        /* What is left out. */
        {"width='0' height='10'", 0, 0},
        {"width='10' height='0'", 0, 0},
        {"width='50%' height='10'", 0, 0},
        {"width='1000001' height='10'", 0, 0},
        {"width='1e38in' height='10'", 0, 0},
        {"viewBox='0 0 3e38 1e-38'", 0, 0},
        {"width='1e38in' viewBox='0 0 3e38 1e-38'", 0, 0},
    };
    image_library *library = image_library_new();
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        char svg[200];
        snprintf(svg, sizeof svg, "<svg xmlns='http://www.w3.org/2000/svg' %s/>", cases[i].attributes);
        const char *error = load(library, "a", svg);
        if (cases[i].width == 0) {
            CHECK(error != NULL && *error);
        } else {
            CHECK(error == NULL);
            check_size(library, "a", cases[i].width, cases[i].height);
        }
        image_unload(library, HUD_STR("a"));
    }
    image_library_free(library);
}

static void test_pixels(void)
{
    image_library *library = image_library_new();

    /* Premultiplied, rows from the top: the top half is half-transparent red. */
    CHECK(load(library, "half", SVG("<rect width='24' height='12' fill='red' fill-opacity='0.5'/>"
                                    "<rect y='12' width='24' height='12' fill='#0000ff'/>")) == NULL);
    const uint32_t *pixels = draw(library, "half", 4, 4);
    CHECK(all(pixels, 4, 2, 0x80800000) && all(pixels + 8, 4, 2, 0xFF0000FF));

    /* The viewBox maps to the whole image, so a stretched image fills it. */
    CHECK(load(library, "box", "<svg xmlns='http://www.w3.org/2000/svg' viewBox='10 10 2 2'>"
                               "<rect x='10' y='10' width='1' height='2' fill='red'/>"
                               "<rect x='11' y='10' width='1' height='2' fill='blue'/></svg>") == NULL);
    pixels = draw(library, "box", 6, 2);
    static const uint32_t box[] = {0xFFFF0000, 0xFFFF0000, 0xFFFF0000, 0xFF0000FF, 0xFF0000FF, 0xFF0000FF};
    CHECK(memcmp(pixels, box, sizeof box) == 0 && memcmp(pixels + 6, box, sizeof box) == 0);

    /* The same drawing every time, at each size, and on every platform: curves,
       strokes, dashes, gradients, rotation, skew and transparency. */
    CHECK(load(library, "art", SVG(
        "<defs>"
        "<linearGradient id='l' x1='0' y1='0' x2='1' y2='1' spreadMethod='reflect' gradientTransform='scale(0.5)'>"
        "<stop offset='0' stop-color='#ff8000'/><stop offset='0.6' stop-color='teal' stop-opacity='0.5'/>"
        "<stop offset='1' stop-color='rgb(20%,40%,90%)'/></linearGradient>"
        "<radialGradient id='r' cx='12' cy='12' r='9' fx='9' fy='8' gradientUnits='userSpaceOnUse'>"
        "<stop offset='0' stop-color='white'/><stop offset='1' stop-color='navy'/></radialGradient>"
        "</defs>"
        "<rect width='24' height='24' rx='4' fill='url(#l)'/>"
        "<circle cx='12' cy='12' r='8' fill='url(#r)' opacity='0.75'/>"
        "<path d='M3 20 C6 4 18 4 21 20 Q12 14 3 20 Z M8 9 A4 3 30 1 1 16 9' fill='#c03' fill-opacity='0.6'"
        " fill-rule='evenodd' stroke='black' stroke-width='0.7' stroke-linejoin='round'/>"
        "<g transform='rotate(30 12 12) skewX(10)' opacity='0.8'>"
        "<polyline points='4,4 12,8 20,4 16,16' fill='none' stroke='#08f' stroke-width='1.5'"
        " stroke-dasharray='3 1.5' stroke-dashoffset='1' stroke-linecap='round'/>"
        "<ellipse cx='12' cy='18' rx='6' ry='2.5' fill='none' stroke='gold' stroke-linecap='square'/>"
        "</g>")) == NULL);
    static const struct {
        int width, height;
        uint64_t hash;
    } sizes[] = {
        {24, 24, 0xed47a2cacdc0470b}, {37, 37, 0x7b0327c365833c38}, {100, 50, 0x62f69fbd1d46e240},
        {256, 256, 0x785c9db5b7c4c304}, {1, 1, 0xfe81322cc370c5ae},
    };
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        pixels = draw(library, "art", sizes[i].width, sizes[i].height);
        CHECK(hash(pixels, sizes[i].width, sizes[i].height) == sizes[i].hash);
    }
    image_library_free(library);
}

static void test_reuse(void)
{
    image_library *library = image_library_new();
    CHECK(load(library, "a", SVG("<circle cx='12' cy='12' r='10' fill='red'/>")) == NULL);
    CHECK(load(library, "b", SVG("<circle cx='12' cy='12' r='10' fill='blue'/>")) == NULL);

    /* Each size is drawn once and kept, so earlier pixels stay valid. */
    uint32_t *a16 = (uint32_t *)draw(library, "a", 16, 16);
    uint32_t *a32 = (uint32_t *)draw(library, "a", 32, 32);
    uint32_t *b16 = (uint32_t *)draw(library, "b", 16, 16);
    CHECK(a16 && a32 && b16 && a16 != a32 && a16 != b16);
    a16[0] = 1, a32[0] = 2, b16[0] = 3;
    CHECK(draw(library, "a", 16, 16) == a16 && draw(library, "a", 32, 32) == a32);
    CHECK(draw(library, "b", 16, 16) == b16);
    CHECK(a16[0] == 1 && a32[0] == 2 && b16[0] == 3);

    /* Within the limit, trimming keeps them. */
    image_trim(library);
    CHECK(draw(library, "a", 16, 16) == a16 && a16[0] == 1);
    CHECK(draw(library, "b", 16, 16) == b16 && b16[0] == 3);
    image_library_free(library);
}

static void test_trim(void)
{
    image_library *library = image_library_new();
    CHECK(load(library, "a", SVG("")) == NULL);
    CHECK(load(library, "b", SVG("")) == NULL);

    /* Exactly 64 MB is kept. */
    uint32_t *a = (uint32_t *)draw(library, "a", 4096, 2048);
    uint32_t *b = (uint32_t *)draw(library, "b", 2048, 4096);
    a[0] = 1, b[0] = 2;
    image_trim(library);
    CHECK(draw(library, "b", 2048, 4096) == b && b[0] == 2);
    CHECK(draw(library, "a", 4096, 2048) == a && a[0] == 1);

    /* Past it, what was used least recently goes: b, then a. A pixel set
       in each shows whether it was kept or drawn again. */
    uint32_t *small = (uint32_t *)draw(library, "b", 1, 1);
    small[0] = 3;
    image_trim(library);
    a = (uint32_t *)draw(library, "a", 4096, 2048);
    CHECK(a[0] == 1);
    CHECK(draw(library, "b", 1, 1)[0] == 3);
    b = (uint32_t *)draw(library, "b", 2048, 4096);
    CHECK(b[0] == 0);
    b[0] = 2;

    /* One drawing larger than the limit goes at once, and so may all. */
    uint32_t *big = (uint32_t *)draw(library, "a", 8192, 8192);
    big[0] = 4;
    image_trim(library);
    CHECK(draw(library, "a", 4096, 2048)[0] == 0);
    CHECK(draw(library, "b", 2048, 4096)[0] == 0);
    CHECK(draw(library, "b", 1, 1)[0] == 0);
    CHECK(draw(library, "a", 8192, 8192)[0] == 0);
    image_trim(library);
    image_library_free(library);
}

static void test_limits(void)
{
    image_library *library = image_library_new();
    CHECK(load(library, "a", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);

    /* Sides from 1 to 8192. */
    static const int bad[][2] = {{0, 1}, {1, 0}, {-1, 1}, {1, -1}, {8193, 1}, {1, 8193}, {-2147483647 - 1, 1}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(!draw(library, "a", bad[i][0], bad[i][1]));
    CHECK(all(draw(library, "a", 8192, 1), 8192, 1, 0xFFFF0000));
    CHECK(all(draw(library, "a", 1, 8192), 1, 8192, 0xFFFF0000));

    /* Nothing, and more than 4 MB, are refused without being read. */
    CHECK(image_load(library, HUD_STR("a"), NULL, 0) != NULL);
    size_t huge = ((size_t)4 << 20) + 1;
    uint8_t *bytes = calloc(huge, 1);
    CHECK(bytes);
    CHECK(image_load(library, HUD_STR("a"), bytes, huge) != NULL);

    /* Exactly 4 MB is read: here, an SVG padded with spaces. */
    const char *svg = SVG("<rect width='24' height='24' fill='blue'/>");
    memset(bytes, ' ', huge - 1);
    memcpy(bytes, svg, strlen(svg));
    CHECK(image_load(library, HUD_STR("a"), bytes, huge - 1) == NULL);
    free(bytes);
    CHECK(all(draw(library, "a", 2, 2), 2, 2, 0xFF0000FF));
    image_library_free(library);
}

/* Copies text to the end of a string, returning its new end. */
static char *append(char *end, const char *text)
{
    size_t len = strlen(text);
    memcpy(end, text, len + 1);
    return end + len;
}

/* SVGs from someone else may be hostile. These load or fail, but draw only
   what they say inside themselves. */
static void test_hostile(void)
{
    image_library *library = image_library_new();

    /* An <image> draws nothing, from a file, a URL or data inside the SVG. A
       1 by 1 red PNG in base64 is left out too. */
    static const char *const images[] = {
        SVG("<image href='/etc/passwd' width='24' height='24'/>"),
        SVG("<image href='C:/Windows/win.ini' width='24' height='24'/>"),
        SVG("<image xlink:href='file:///etc/hosts' width='24' height='24'/>"),
        SVG("<image href='http://127.0.0.1:9/x.png' width='24' height='24'/>"),
        SVG("<image href='data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4"
            "nGP4z8DwHwAFAAH/iZk9HQAAAABJRU5ErkJggg==' width='24' height='24'/>"),
        SVG("<image href='data:image/jpeg;base64,/9j/4AAQ' width='24' height='24'/>"),
        /* Text, styles, scripts, animation and other content are left out. */
        SVG("<text x='2' y='20' font-family='Arial' font-size='20'>Hi</text>"
            "<style>@import url(http://127.0.0.1:9/a.css); rect { fill: red }</style>"
            "<script>alert(1)</script><foreignObject width='24' height='24'><p>Hi</p></foreignObject>"
            "<animate attributeName='x' dur='1s'/><filter id='f'/><rect width='0' height='24'/>"),
        /* Entities are not expanded. */
        "<?xml version='1.0'?><!DOCTYPE svg [<!ENTITY a 'aaaaaaaaaa'><!ENTITY b '&a;&a;&a;&a;'>]>"
        SVG("<rect width='&b;' height='24' fill='red'/>"),
        /* A <use> of itself, of one that uses it, or of nothing. */
        SVG("<use id='a' href='#a'/><use id='b' href='#c'/><use id='c' href='#b'/><use href='#none'/><use href='x.svg#a'/>"),
    };
    for (size_t i = 0; i < sizeof images / sizeof *images; i++) {
        CHECK(load(library, "a", images[i]) == NULL);
        CHECK(all(draw(library, "a", 24, 24), 24, 24, 0));
    }

    /* Nesting has no limit, but only 256 levels are drawn. */
    enum { DEEP = 100000 };
    char *deep = hud_realloc(NULL, DEEP * 7 + 200, 1);
    char *at = append(deep, "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>");
    for (int i = 0; i < DEEP; i++)
        at = append(at, i == 200 ? "<g><rect width='12' height='24' fill='red'/>" : "<g>");
    at = append(at, "<rect x='12' width='12' height='24' fill='red'/>");
    for (int i = 0; i < DEEP; i++)
        at = append(at, "</g>");
    append(at, "</svg>");
    CHECK(load(library, "a", deep) == NULL);
    const uint32_t *pixels = draw(library, "a", 2, 1);
    CHECK(pixels[0] == 0xFFFF0000 && pixels[1] == 0);
    free(deep);

    /* What is not well formed, or not an SVG, is refused. */
    static const char *const bad[] = {
        "", " ", "<svg", "<svg xmlns='http://www.w3.org/2000/svg'>", SVG("<g>"), SVG("</g>"),
        SVG("<rect width='1' height='1'></circle>"), "<svg width='1' height='1'/><svg width='1' height='1'/>",
        "<html><svg width='1' height='1'/></html>", "<!-- <svg width='1' height='1'/>",
        SVG("<![CDATA[ x"), "<!DOCTYPE [[ <svg width='1' height='1'/>", SVG("<rect width='1 height='1'/>"),
        "<?xml version=1.0?><svg width='1' height='1'/>", "<svg width='1' height='1'/>x",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(load(library, "a", bad[i]) != NULL);

    /* A NUL in the bytes ends nothing early: here it is inside a comment. */
    static const char nul[] = "<svg xmlns='http://www.w3.org/2000/svg' width='2' height='2'><!-- \0 -->"
                              "<rect width='2' height='2' fill='red'/></svg>";
    CHECK(image_load(library, HUD_STR("a"), (const uint8_t *)nul, sizeof nul - 1) == NULL);
    CHECK(all(draw(library, "a", 2, 2), 2, 2, 0xFFFF0000));

    /* Bytes that are not text at all. */
    uint8_t noise[4096];
    uint32_t seed = 1;
    for (size_t i = 0; i < sizeof noise; i++) {
        seed = seed * 1664525u + 1013904223u;
        noise[i] = (uint8_t)(seed >> 24);
    }
    CHECK(image_load(library, HUD_STR("a"), noise, sizeof noise) != NULL);
    image_library_free(library);
}

/* Loads an SVG made by the caller, draws it at 64 by 64, and frees it, in a
   bounded time even with the sanitizers: about 3 seconds at most in a debug
   build. Returns the pixels, or NULL if it
   did not load. */
static const uint32_t *bounded(image_library *library, char *svg)
{
    clock_t start = clock();
    const char *error = load(library, "a", svg);
    const uint32_t *pixels = error ? NULL : draw(library, "a", 64, 64);
    CHECK((double)(clock() - start) / CLOCKS_PER_SEC < 20);
    free(svg);
    return pixels;
}

/* Text repeated, in a new string. */
static char *repeat(const char *before, const char *text, int count, const char *after)
{
    char *out = hud_realloc(NULL, strlen(before) + strlen(text) * (size_t)count + strlen(after) + 1, 1);
    char *at = append(out, before);
    for (int i = 0; i < count; i++)
        at = append(at, text);
    append(at, after);
    return out;
}

static char *copy(const char *text)
{
    return repeat(text, "", 0, "");
}

#define SVG64 "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'>"

/* Files that once ran for ever, or out of memory, or out of bounds: each now
   ends in a bounded time and draws what it can. */
static void test_bounded(void)
{
    image_library *library = image_library_new();

    /* A <use> inside what it uses made the parents a loop. The rect is drawn
       once, then the <use> of its own group is left out. */
    const uint32_t *pixels = bounded(library, copy(SVG64 "<g id='a'><rect width='32' height='64' fill='red'/>"
                                                         "<use href='#a' x='32'/></g></svg>"));
    CHECK(pixels && pixels[0] == 0xFFFF0000 && pixels[63] == 0);
    CHECK(bounded(library, copy(SVG64 "<g id='a'><g><g><use href='#a'/></g></g><rect width='9' height='9'/></g>"
                                      "<use href='#a'/><use href='#a'/></svg>")));

    /* Uses that double at each of 40 levels stop at the bound on work. */
    char *svg = hud_realloc(NULL, 4096, 1), *at = append(svg, SVG64 "<defs><rect id='l0' width='64' height='64' fill-opacity='0.01'/>");
    for (int i = 1; i < 40; i++)
        at += snprintf(at, 100, "<g id='l%d'><use href='#l%d'/><use href='#l%d'/></g>", i, i - 1, i - 1);
    append(at, "</defs><use href='#l39'/></svg>");
    pixels = bounded(library, svg);
    CHECK(pixels && pixels[0] >> 24 > 0x80);

    /* A chain of uses, each of the next, is nesting too. */
    svg = hud_realloc(NULL, 100000, 1);
    at = append(svg, SVG64);
    for (int i = 0; i < 3000; i++)
        at += snprintf(at, 100, "<use id='u%d' href='#u%d'/>", i, i + 1);
    append(at, "<rect id='u3000' width='64' height='64'/></svg>");
    pixels = bounded(library, svg);
    CHECK(pixels && pixels[0] == 0);

    /* Dashes: too many pieces, or too short to move on, give a solid rest. */
    CHECK(bounded(library, copy(SVG64 "<path d='M0 0 L1e7 0' stroke='red' stroke-dasharray='0.001'/></svg>")));
    pixels = bounded(library, copy(SVG64 "<path d='M0 0.5 L3e38 0.5' stroke='red' stroke-dasharray='1'/></svg>"));
    CHECK(pixels && pixels[0] == 0xFFFF0000);
    CHECK(bounded(library, repeat(SVG64 "<path d='M0 0 L64 64' stroke='red' stroke-dasharray='", "1e-30 ", 128, "'/></svg>")));
    CHECK(bounded(library, copy(SVG64 "<path d='M0 0 L64 64' stroke='red' stroke-dasharray='1e-30 1' stroke-dashoffset='3e38'/></svg>")));
    CHECK(bounded(library, copy(SVG64 "<path d='M0 0 L64 64' stroke='red' stroke-dasharray='0 0 0' stroke-linecap='round'/></svg>")));
    /* A dashed curve too large to flatten at the usual detail. */
    CHECK(bounded(library, copy(SVG64 "<path d='M14.7276 1.6455 A1.555e33 8.8215,4.5263 10.6575,3.739e-01' stroke='red' "
                                "stroke-dasharray='2.7971 2.948'/></svg>")));
    /* Ordinary dashes are still dashes. */
    pixels = bounded(library, copy(SVG64 "<path d='M0 0.5 L64 0.5' stroke='red' stroke-dasharray='4'/></svg>"));
    CHECK(pixels && pixels[1] == 0xFFFF0000 && pixels[5] == 0);

    /* The colour of a gradient stop, 100000 levels down, walked up the
       parents once at each level. */
    svg = repeat(SVG64 "<defs>", "<g color='lime'>", 100000, "<linearGradient id='g'><stop stop-color='currentColor'/></linearGradient>");
    char *end = repeat("", "</g>", 100000, "</defs><rect width='64' height='64' fill='url(#g)'/></svg>");
    svg = hud_realloc(svg, strlen(svg) + strlen(end) + 1, 1);
    append(svg + strlen(svg), end);
    free(end);
    pixels = bounded(library, svg);
    CHECK(pixels && pixels[0] == 0xFF00FF00);

    /* Ids that all fall in one bucket of the table: "Aa" and "BB" hash alike. */
    svg = hud_realloc(NULL, 4 << 20, 1);
    at = append(svg, SVG64);
    for (int i = 0; i < 65536; i++) {
        at = append(at, "<g id='");
        for (int bit = 0; bit < 16; bit++)
            at = append(at, i >> bit & 1 ? "BB" : "Aa");
        at = append(at, "'/>");
    }
    append(at, "<rect width='64' height='64'/></svg>");
    bounded(library, svg);

    /* Coordinates, sizes and transforms far out of range, and NaN. */
    static const char *const huge[] = {
        "<path d='M0 0 L3e38 3e38 L0 3e38Z'/><path d='M-3e38 -3e38 L3e38 -3e38 L3e38 3e38Z'/>",
        "<path d='M1.5e21 1.5e21 C1.7 10.8 17 10.9 5.9 10.3 L1e9 1e9 L2e9 1e9Z'/>",
        "<rect width='3e38' height='3e38'/><circle r='3e38'/><ellipse rx='3e38' ry='1'/>",
        "<rect x='-1e30' y='-1e30' width='1e30' height='1e30' rx='1e30'/>",
        "<path d='M0 0 L64 64' stroke='red' stroke-width='3e38'/>",
        "<circle cx='32' cy='32' r='10' stroke='red' stroke-width='1e9' stroke-linejoin='round'/>",
        "<path d='M0 0 L64 0 L0 1' fill='none' stroke='red' stroke-width='10' stroke-miterlimit='3e38'/>",
        "<path d='M0 0 L64 0 L0 1' fill='none' stroke='red' stroke-width='10' stroke-miterlimit='0.5'/>",
        "<path d='M0 0 A1e38 1e-38 1e38 1 1 3e38 1 A0 0 0 0 0 5 5 A1 1 0 1 1 1 1'/>",
        "<g transform='scale(1e30)'><rect width='1' height='1'/></g><g transform='rotate(1e30) skewX(90)'><rect width='9' height='9'/></g>",
        "<g transform='matrix(0 0 0 0 0 0)'><rect width='10' height='10' stroke='red'/></g>",
        "<defs><radialGradient id='g' r='3e38' fx='1e30'><stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue'/>"
        "</radialGradient></defs><rect width='64' height='64' fill='url(#g)'/>",
        "<defs><linearGradient id='g' x2='1e-30' gradientTransform='scale(1e30)' spreadMethod='repeat'><stop offset='0' stop-color='red'/>"
        "<stop offset='1' stop-color='blue'/></linearGradient></defs><rect width='64' height='64' fill='url(#g)'/>",
        "<svg width='1e38' height='1e38' viewBox='0 0 1e-38 1e-38'><rect width='1' height='1'/></svg>",
        "<path d='M0 0 A1e-30 1e-30 0 0 1 1 1 A1e-20 1 0 0 1 2e-20 1' stroke='red'/>",
        "<defs><linearGradient id='g'><stop offset='0.5' stop-color='red'/><stop offset='0.50000001' stop-color='blue'/>"
        "</linearGradient></defs><rect width='64' height='64' fill='url(#g)'/>",
    };
    for (size_t i = 0; i < sizeof huge / sizeof *huge; i++) {
        svg = repeat(SVG64, huge[i], 1, "</svg>");
        CHECK(bounded(library, svg));
    }
    CHECK(bounded(library, copy("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 1e-30 1e-30'><rect width='1' height='1'/></svg>")));
    image_library_free(library);
}

/* Every built-in icon, by its name, without loading it first. */
static void test_icons(void)
{
    image_library *library = image_library_new();
    size_t count = sizeof icon_table / sizeof *icon_table;
    CHECK(count == 213);
    for (size_t i = 0; i < count; i++) {
        hud_str name = {icon_table[i].name, strlen(icon_table[i].name)};
        float w = 0, h = 0;
        CHECK(image_size(library, name, &w, &h) && w == 24 && h == 24);
        const uint32_t *pixels = image_pixels(library, name, 24, 24);
        CHECK(pixels && !all(pixels, 24, 24, 0));
        /* Drawn in black, the colour a host changes later. */
        bool black = false;
        for (int p = 0; p < 24 * 24; p++)
            black |= pixels[p] == 0xFF000000;
        CHECK(black);
    }

    /* Names starting with "hud." cannot be loaded or unloaded by a host. */
    CHECK(image_load(library, HUD_STR("hud.folder"), (const uint8_t *)SVG(""), strlen(SVG(""))) != NULL);
    CHECK(image_load(library, HUD_STR("hud.mine"), (const uint8_t *)SVG(""), strlen(SVG(""))) != NULL);
    CHECK(!image_unload(library, HUD_STR("hud.folder")));
    float w, h;
    CHECK(image_size(library, HUD_STR("hud.folder"), &w, &h));
    CHECK(!image_size(library, HUD_STR("hud.mine"), &w, &h));
    CHECK(!image_pixels(library, HUD_STR("hud."), 24, 24));
    CHECK(!image_pixels(library, HUD_STR("hud.nonsense"), 24, 24));

    /* Other names may hold icons as they like. */
    CHECK(load(library, "folder", SVG("<rect width='24' height='24' fill='red'/>")) == NULL);
    CHECK(load(library, "hud", SVG("")) == NULL);
    CHECK(load(library, "HUD.folder", SVG("")) == NULL);
    CHECK(all(image_pixels(library, HUD_STR("folder"), 2, 2), 2, 2, 0xFFFF0000));
    image_library_free(library);
}

int main(void)
{
    test_encode();
    test_alpha();
    test_sizes();
    test_load();
    test_replace();
    test_unload();
    test_svg_size();
    test_pixels();
    test_reuse();
    test_trim();
    test_limits();
    test_hostile();
    test_bounded();
    test_icons();
    return 0;
}
