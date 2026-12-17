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

/* Images by name, used by one thread. Names starting with "hud." are the
   built-in icons of docs/Icons.md, loaded the first time they are asked for. */
typedef struct image_library image_library;

image_library *image_library_new(void);
void image_library_free(image_library *library); /* NULL is allowed */

/* Loads an SVG of at most 4 MB from bytes it does not keep, replacing any
   image of that name. Returns NULL, or why not, changing nothing, as for a
   name starting with "hud.".

   Its size is the width and height it states, in pixels at 96 per inch. A
   side it does not state, or cannot be read, is 100%. A side that is 0 or
   a percentage, of a size that is not known here, comes from the viewBox:
   its size, or the other side scaled by its proportions. Without a
   viewBox, a side of 100% is 300 wide or 150 high, and any other
   percentage or 0 is an error. A side must come out from above 0 to
   HUD_MAX_SIZE. */
const char *image_load(image_library *library, hud_str name, const uint8_t *bytes, size_t len);

bool image_unload(image_library *library, hud_str name); /* false if there is none, or it is built in */
bool image_size(image_library *library, hud_str name, float *width, float *height);

/* The whole image drawn at exactly width x height pixels, 0xAARRGGBB
   premultiplied, rows from the top without padding. A size with other
   proportions than the image's stretches it to fit. Kept for reuse; valid
   until image_trim, or until that name is loaded again or unloaded. NULL if
   not loaded or a side is not 1 to 8192. */
const uint32_t *image_pixels(image_library *library, hud_str name, int width, int height);

/* Drops the pixels used least recently until those kept take at most 64 MB. */
void image_trim(image_library *library);

#endif
