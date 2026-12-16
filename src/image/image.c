#include "image.h"

#include <stdlib.h>

/* stb_image_write is private to this file. It runs out of memory the way the
   rest of hud does, and writes no files. */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#define STBIW_MALLOC(size) hud_realloc(NULL, (size), 1)
#define STBIW_REALLOC(block, size) hud_realloc((block), (size), 1)
#define STBIW_FREE(block) free(block)
#include "stb_image_write.h"

/* The most pixels on a side. Well within what stb_image_write can encode. */
enum { MAX_SIDE = 8192 };

uint8_t *image_png(const uint32_t *pixels, int width, int height, size_t *size)
{
    *size = 0;
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE)
        return NULL;

    size_t count = (size_t)width * (size_t)height;
    uint8_t *rgb = hud_realloc(NULL, count, 3);
    for (size_t i = 0; i < count; i++) {
        rgb[3 * i] = (uint8_t)(pixels[i] >> 16);
        rgb[3 * i + 1] = (uint8_t)(pixels[i] >> 8);
        rgb[3 * i + 2] = (uint8_t)pixels[i];
    }
    int len = 0;
    uint8_t *png = stbi_write_png_to_mem(rgb, 0, width, height, 3, &len);
    free(rgb);
    if (png)
        *size = (size_t)len;
    return png;
}
