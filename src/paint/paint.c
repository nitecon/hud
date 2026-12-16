#include "paint.h"
#include "text.h"

#include <float.h>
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

static void add(hud_paint *paint, hud_draw item)
{
    if (paint->count == paint->capacity) {
        paint->capacity = paint->capacity ? paint->capacity * 2 : 64;
        paint->items = hud_realloc(paint->items, paint->capacity, sizeof *paint->items);
    }
    paint->items[paint->count++] = item;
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

    add(paint, (hud_draw){{left, top, width, height}, radius, color, HUD_DRAW_BOX, 0, 0});
}

bool paint_text(hud_paint *paint, text_engine *engine, hud_rect rect, hud_str string, float size, uint32_t color)
{
    if ((color & 0xFF) == 0)
        return true;
    float scale = paint->scale;
    text_metrics m = text_measure(engine, string, size);
    float baseline = rect.y + (rect.height - m.ascent - m.descent) / 2 + m.ascent;
    float x = snap(rect.x, scale), y = snap(baseline, scale);

    /* Where glyphs are cut, in pixels: nowhere on an axis where the text fits. */
    float left = -FLT_MAX, right = FLT_MAX, top = -FLT_MAX, bottom = FLT_MAX;
    if (m.width > rect.width) {
        left = snap(rect.x, scale);
        right = snap(rect.x + rect.width, scale);
    }
    if (m.line_height > rect.height) {
        top = snap(rect.y, scale);
        bottom = snap(rect.y + rect.height, scale);
    }

    const text_glyph *glyphs;
    size_t count;
    bool complete = text_place(engine, string, size, scale, &glyphs, &count);
    for (size_t i = 0; i < count; i++) {
        const text_glyph *g = &glyphs[i];
        float x0 = x + (float)g->x, y0 = y + (float)g->y;
        float x1 = x0 + (float)g->width, y1 = y0 + (float)g->height;
        float cut_left = x0 < left ? left - x0 : 0, cut_top = y0 < top ? top - y0 : 0;
        x0 += cut_left;
        y0 += cut_top;
        if (x1 > right)
            x1 = right;
        if (y1 > bottom)
            y1 = bottom;
        if (x1 > x0 && y1 > y0)
            add(paint, (hud_draw){{x0, y0, x1 - x0, y1 - y0}, 0, color, HUD_DRAW_GLYPH,
                                  g->atlas_x + (int32_t)cut_left, g->atlas_y + (int32_t)cut_top});
    }
    return complete;
}

const hud_draw *paint_list(const hud_paint *paint, size_t *count)
{
    *count = paint->count;
    return paint->items;
}
