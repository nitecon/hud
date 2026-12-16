/* Writes images to files, for testing and viewing. Private to app. */
#ifndef HUD_APP_IMAGE_H
#define HUD_APP_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

/* Writes the pixels, 0xAARRGGBB in rows from the top, to an uncompressed
   24-bit BMP file, leaving out the alpha. Returns false if the file cannot be
   written, and removes what was written of it. */
bool app_image_write(const char *path, const uint32_t *pixels, int width, int height);

#endif
