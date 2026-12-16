#include "paint.h"

#include <stdlib.h>

struct hud_paint {
    hud_draw *items;
    size_t count, capacity;
    float scale;
};

hud_paint *paint_new(void)
{
    hud_paint *paint = hud_realloc(NULL, 1, sizeof *paint);
    *paint = (hud_paint){.scale = 1};
    return paint;
}

void paint_free(hud_paint *paint)
{
    if (!paint)
        return;
    free(paint->items);
    free(paint);
}

void paint_begin(hud_paint *paint, float scale)
{
    paint->count = 0;
    paint->scale = scale;
}

/* Every double at or beyond 2^52 is a whole number. */
#define WHOLE 4503599627370496.0

/* Converts an edge to device pixels, rounded to the nearest whole pixel with
   halves rounding up. Done without floorf, which may need the maths library. */
static float snap(float edge, float scale)
{
    double v = (double)edge * scale;
    if (!(v > -WHOLE && v < WHOLE))
        return (float)v;
    v += 0.5;
    double whole = (double)(int64_t)v; /* towards zero, so one too high below zero */
    return (float)(whole > v ? whole - 1 : whole);
}

void paint_box(hud_paint *paint, hud_rect rect, float radius, uint32_t color)
{
    float scale = paint->scale;
    float left = snap(rect.x, scale), right = snap(rect.x + rect.width, scale);
    float top = snap(rect.y, scale), bottom = snap(rect.y + rect.height, scale);

    if (!(right > left && bottom > top) || (color & 0xFF) == 0)
        return;

    float width = right - left, height = bottom - top;
    float half = (width < height ? width : height) / 2;
    radius *= scale;
    if (radius > half)
        radius = half;

    if (paint->count == paint->capacity) {
        paint->capacity = paint->capacity ? paint->capacity * 2 : 64;
        paint->items = hud_realloc(paint->items, paint->capacity, sizeof *paint->items);
    }
    paint->items[paint->count++] = (hud_draw){{left, top, width, height}, radius, color};
}

const hud_draw *paint_list(const hud_paint *paint, size_t *count)
{
    *count = paint->count;
    return paint->items;
}
