/* win32: the Windows platform backend, built only on Windows. */
#ifndef HUD_WIN32_H
#define HUD_WIN32_H

#include "hal.h"

extern const hal_platform win32_platform;

/* Runs a drag that drag_start handed over, as DoDragDrop, whose arguments
   these are without their types: the IDataObject, the IDropSource, the
   effects allowed, and where the one taken goes. A test replaces it, as
   DoDragDrop follows the real pointer. */
extern long (*win32_drag_loop)(void *data, void *source, unsigned long allowed, unsigned long *effect);

#endif
