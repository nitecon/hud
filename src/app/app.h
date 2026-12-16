/* app: runs the main loop that connects the host to the session.

   It reads lines from the host, hands each to the session, and writes the
   replies. Without a display it can draw the window to an image file. */
#ifndef HUD_APP_H
#define HUD_APP_H

#include <stdio.h>

/* Serves one host until its input ends. Returns the process exit code: 0 when
   the input ended, 1 on an error, which is reported on stderr.

   With an image path, once the input has ended without error, it also draws
   the one open window to that file as a BMP, at the scale given (0.5 to 4).
   No open window, more than one, or an image over 16384 pixels on a side is
   an error. NULL means no image. */
int app_run(FILE *in, FILE *out, const char *image_path, float image_scale);

#endif
