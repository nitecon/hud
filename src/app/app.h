/* app: runs the main loop that connects the host to the session.

   It reads lines from the host, hands each to the session, and writes the
   replies. For a window.snapshot request it draws the window with the software
   renderer and hands the picture back to the session.

   With a platform, it also shows the store's windows on screen, keeps them
   drawn, and turns what the user does in them into events for the host. */
#ifndef HUD_APP_H
#define HUD_APP_H

#include <stdio.h>

struct hal_platform;

/* Serves one host until its input ends. A NULL platform means headless: no
   windows are shown. Returns the process exit code: 0 when the input ended,
   1 on an error, which is reported on stderr. */
int app_run(FILE *in, FILE *out, const struct hal_platform *platform);

#endif
