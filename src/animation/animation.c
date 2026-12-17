#include "animation.h"

float animation_ease_out(float from, float to, double time, double duration)
{
    if (!(time > 0))
        return from;
    if (!(time < duration))
        return to;
    /* A cubic, whose slope is 0 at the end. */
    double rest = 1 - time / duration;
    return (float)(from + (to - from) * (1 - rest * rest * rest));
}
