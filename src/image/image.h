/* image: converts between image formats and pixels. */
#ifndef HUD_IMAGE_H
#define HUD_IMAGE_H

#include "base.h"

/* Encodes pixels, 0xAARRGGBB in rows from the top without padding, as an
   opaque 8-bit RGB PNG, leaving out the alpha. The same pixels give the same
   bytes on every platform. Returns the PNG, to be released with free(), and
   its size in *size. Returns NULL, with a size of 0, if a side is not from 1
   to 8192 pixels. */
uint8_t *image_png(const uint32_t *pixels, int width, int height, size_t *size);

#endif
