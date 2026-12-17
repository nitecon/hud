/* portal: the system's theme on Linux, private to linux. It is the desktop
   portal's setting org.freedesktop.appearance color-scheme, read over the
   session bus with libdbus, which is loaded when first needed, so hud still
   starts on a machine without it. No library, bus, portal or preference
   means light. Only portal_open waits, for at most a quarter of a second. */
#ifndef HUD_PORTAL_H
#define HUD_PORTAL_H

#include "base.h"

#include <poll.h>

/* Connects to the session bus, asks for the setting, waits briefly for the
   answer, and listens for its changes. Does nothing without a bus. */
void portal_open(void);
void portal_close(void);

/* What poll should wait for: fd is -1 without a connection. */
struct pollfd portal_poll(void);

/* Handles what poll reported for it. Returns true if the setting changed. */
bool portal_serve(short revents);

/* Whether the setting is dark, as last heard. */
bool portal_dark(void);

#endif
