/* linux: the Linux platform backend, built only on Linux. It shows windows
   through X11, which Wayland desktops also run through XWayland, and loads
   libX11 when run starts, so hud still starts on a machine without it. */
#ifndef HUD_LINUX_H
#define HUD_LINUX_H

#include "hal.h"

extern const hal_platform linux_platform;

#endif
