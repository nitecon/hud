/* animation: works out animated values at a given time. */
#ifndef HUD_ANIMATION_H
#define HUD_ANIMATION_H

#include "base.h"

/* The value `time` seconds into a change from `from` to `to` that takes
   `duration` seconds, eased out: fast at first, slowing down to `to`. It is
   `from` at 0 or before, and `to` at `duration` or after. */
float animation_ease_out(float from, float to, double time, double duration);

#endif
