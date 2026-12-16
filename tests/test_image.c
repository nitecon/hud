#include "image.h"
#include "test.h"

#include <string.h>

/* Reads a big-endian number, as PNG stores them. */
static uint32_t number_at(const uint8_t *at)
{
    return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}

/* Checks the signature, the header and the chunk sequence: IHDR, IDAT, IEND. */
static void check_png(const uint8_t *png, size_t size, int width, int height)
{
    static const uint8_t signature[] = {137, 'P', 'N', 'G', '\r', '\n', 26, '\n'};
    CHECK(png && size > 8 + 25 + 12 + 12);
    CHECK(memcmp(png, signature, 8) == 0);
    CHECK(number_at(png + 8) == 13 && memcmp(png + 12, "IHDR", 4) == 0);
    CHECK(number_at(png + 16) == (uint32_t)width && number_at(png + 20) == (uint32_t)height);
    /* 8 bits, RGB, the only compression and filter methods, not interlaced. */
    CHECK(png[24] == 8 && png[25] == 2 && png[26] == 0 && png[27] == 0 && png[28] == 0);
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
    uint8_t *png = image_png(pixels, 3, 2, &size);
    check_png(png, size, 3, 2);
    CHECK(size == sizeof want && memcmp(png, want, size) == 0);

    /* The alpha is left out. */
    uint32_t clear[6];
    for (int i = 0; i < 6; i++)
        clear[i] = pixels[i] & 0x00FFFFFF;
    size_t clear_size;
    uint8_t *clear_png = image_png(clear, 3, 2, &clear_size);
    CHECK(clear_size == size && memcmp(clear_png, png, size) == 0);
    free(clear_png);
    free(png);
}

static void test_sizes(void)
{
    static uint32_t row[8192];
    size_t size;

    /* The smallest, and the longest allowed in each direction. */
    uint8_t *png = image_png(row, 1, 1, &size);
    check_png(png, size, 1, 1);
    free(png);
    png = image_png(row, 8192, 1, &size);
    check_png(png, size, 8192, 1);
    free(png);
    png = image_png(row, 1, 8192, &size);
    check_png(png, size, 1, 8192);
    free(png);

    /* Outside 1 to 8192. */
    static const int bad[][2] = {{0, 1}, {1, 0}, {-1, 1}, {1, -1}, {8193, 1}, {1, 8193}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        size = 99;
        CHECK(image_png(row, bad[i][0], bad[i][1], &size) == NULL && size == 0);
    }
}

int main(void)
{
    test_encode();
    test_sizes();
    return 0;
}
