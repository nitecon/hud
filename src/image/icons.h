/* The built-in icons of image. Private: used inside image only. */
#ifndef HUD_IMAGE_ICONS_H
#define HUD_IMAGE_ICONS_H

#include "base.h"

/* Finds the SVG of a built-in icon by its whole name, such as "hud.folder".
   Returns it, not ending in a zero, with its size in *len. Returns NULL if
   there is no such icon. */
const uint8_t *image_icon(hud_str name, size_t *len);

#endif
