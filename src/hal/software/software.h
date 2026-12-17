/* software: the renderer that draws a draw list with the CPU. */
#ifndef HUD_SOFTWARE_H
#define HUD_SOFTWARE_H

#include "base.h"

/* Draws the list, in order, onto an image of width x height pixels, stored in
   rows from the top without padding. Each pixel is 0xAARRGGBB with
   premultiplied alpha, so an opaque image stays opaque and drawing on a
   transparent one keeps what shows through. Edges are rounded to
   the nearest whole pixel; the parts outside the image are left out. The same
   input gives the same pixels on every platform.

   Items are cut to their clips in the clip list, and faded with those that
   have an opacity below 1. The list must hold every clip they name, and
   every clip a clip names as its parent must come before it.
   The items of a clip and of the clips in it must follow one another.

   Glyphs read their coverage from the atlas, one byte per pixel in rows of
   atlas_width bytes, which must hold every glyph's rectangle. The coverage
   scales the alpha directly, without a gamma step.

   Images take their pixels from the image list, which must hold every image
   the items name, each the size of its item. They are not scaled. */
void software_draw(uint32_t *pixels, int width, int height, const hud_draw *list, size_t count,
                   const hud_clip *clips, const uint8_t *atlas, int atlas_width, const hud_image *images);

#endif
