/* image: converts between image formats and pixels. */
#ifndef HUD_IMAGE_H
#define HUD_IMAGE_H

#include "base.h"

/* Encodes pixels, 0xAARRGGBB with premultiplied alpha in rows from the top
   without padding, as an 8-bit PNG: with alpha, RGBA with straight alpha,
   and otherwise opaque RGB, leaving out the alpha. The same pixels give the
   same bytes on every platform. Returns the PNG, to be released with free(),
   and its size in *size. Returns NULL, with a size of 0, if a side is not
   from 1 to 8192 pixels. */
uint8_t *image_png(const uint32_t *pixels, int width, int height, bool alpha, size_t *size);

#endif
