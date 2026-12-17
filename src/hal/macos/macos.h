/* macos: the macOS platform backend, built only on Apple. */
#ifndef HUD_MACOS_H
#define HUD_MACOS_H

#include "hal.h"

extern const hal_platform macos_platform;

#ifdef __OBJC__
#import <AppKit/AppKit.h>
/* Begins the drag session that drag_start hands to AppKit, and returns it,
   or nil. Tests replace it, as a real one follows the real pointer. */
extern id (*macos_drag_begin)(NSView *view, NSArray<NSDraggingItem *> *items, NSEvent *event,
                              id<NSDraggingSource> source);
#endif

#endif
