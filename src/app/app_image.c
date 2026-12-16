#include "app_image.h"
#include "base.h"

#include <stdio.h>
#include <stdlib.h>

/* BMP numbers are little-endian. */
static void put(uint8_t *at, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; i++)
        at[i] = (uint8_t)(value >> (8 * i));
}

enum { HEADER_SIZE = 54 }; /* the file header and BITMAPINFOHEADER */

bool app_image_write(const char *path, const uint32_t *pixels, int width, int height)
{
    /* Rows are padded to whole 4-byte words, and stored from the bottom. */
    size_t row_size = ((size_t)width * 3 + 3) & ~(size_t)3;
    size_t data_size = row_size * (size_t)height;

    uint8_t header[HEADER_SIZE] = {'B', 'M'};
    put(header + 2, (uint32_t)(HEADER_SIZE + data_size), 4); /* file size */
    put(header + 10, HEADER_SIZE, 4);                        /* where the pixels start */
    put(header + 14, 40, 4);                                 /* BITMAPINFOHEADER size */
    put(header + 18, (uint32_t)width, 4);
    put(header + 22, (uint32_t)height, 4);
    put(header + 26, 1, 2);                                  /* planes */
    put(header + 28, 24, 2);                                 /* bits per pixel */
    put(header + 34, (uint32_t)data_size, 4);                /* the rest stays 0 */

    uint8_t *row = hud_realloc(NULL, row_size, 1);
    for (size_t i = (size_t)width * 3; i < row_size; i++)
        row[i] = 0;

    FILE *file = fopen(path, "wb");
    bool ok = file && fwrite(header, 1, sizeof header, file) == sizeof header;
    for (int y = height; ok && y-- > 0;) {
        const uint32_t *from = pixels + (size_t)y * (size_t)width;
        for (int x = 0; x < width; x++)
            put(row + 3 * x, from[x], 3); /* blue, green, red */
        ok = fwrite(row, 1, row_size, file) == row_size;
    }
    if (file && fclose(file) != 0)
        ok = false;
    if (file && !ok)
        remove(path);
    free(row);
    return ok;
}
