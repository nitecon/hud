#include "animation.h"
#include "test.h"

#include <math.h>

int main(void)
{
    /* The ends are exact, also beyond them and for a duration of 0. */
    CHECK(animation_ease_out(10, 20, 0, 0.16) == 10);
    CHECK(animation_ease_out(10, 20, -1, 0.16) == 10);
    CHECK(animation_ease_out(10, 20, 0.16, 0.16) == 20);
    CHECK(animation_ease_out(10, 20, 5, 0.16) == 20);
    CHECK(animation_ease_out(10, 20, 0, 0) == 10);
    CHECK(animation_ease_out(10, 20, 0.1, 0) == 20);
    /* A time that is not a number gives the start. */
    CHECK(animation_ease_out(10, 20, NAN, 0.16) == 10);

    /* Eased out: half way in time, past half way in value, and each step
       smaller than the one before. Backwards too. */
    CHECK(animation_ease_out(0, 1, 0.5, 1) == 0.875f);
    float last = 0, step = 1;
    for (int i = 1; i <= 10; i++) {
        float value = animation_ease_out(0, 1, i / 10.0, 1);
        CHECK(value > last && value - last < step);
        step = value - last;
        last = value;
    }
    CHECK(animation_ease_out(1, 0, 0.5, 1) == 0.125f);
    return 0;
}
