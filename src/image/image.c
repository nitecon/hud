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

/* A channel premultiplied by alpha, as it was before, rounded. */
static uint8_t straight(uint32_t channel, uint32_t alpha)
{
    uint32_t value = alpha ? (channel * 255 + alpha / 2) / alpha : 0;
    return (uint8_t)(value < 255 ? value : 255);
}

uint8_t *image_png(const uint32_t *pixels, int width, int height, bool alpha, size_t *size)
{
    *size = 0;
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE)
        return NULL;

    size_t count = (size_t)width * (size_t)height;
    int channels = alpha ? 4 : 3;
    uint8_t *out = hud_realloc(NULL, count, (size_t)channels);
    for (size_t i = 0; i < count; i++) {
        uint32_t p = pixels[i], a = alpha ? p >> 24 : 255;
        uint8_t *o = out + (size_t)channels * i;
        o[0] = straight(p >> 16 & 0xFF, a);
        o[1] = straight(p >> 8 & 0xFF, a);
        o[2] = straight(p & 0xFF, a);
        if (alpha)
            o[3] = (uint8_t)a;
    }
    int len = 0;
    uint8_t *png = stbi_write_png_to_mem(out, 0, width, height, channels, &len);
    free(out);
    if (png)
        *size = (size_t)len;
    return png;
}
