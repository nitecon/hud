#include "paint.h"
#include "text.h"

#include <float.h>
#include <stdlib.h>

struct hud_paint {
    hud_draw *items;
    size_t count, capacity;
    hud_clip *clips;
    hud_rect *visible; /* of each clip: the part within all the clips it is in */
    size_t clip_count, clip_capacity;
    uint32_t *node_clips; /* by placed index: the clip a node's descendants are in */
    size_t node_capacity;
    size_t node;       /* the node being painted, or SIZE_MAX */
    uint32_t clip;     /* the clip of the items added next, as in hud_draw */
    float scale;
};

hud_paint *paint_new(void)
{
    hud_paint *paint = hud_realloc(NULL, 1, sizeof *paint);
    *paint = (hud_paint){.node = SIZE_MAX, .scale = 1};
    return paint;
}

void paint_free(hud_paint *paint)
{
    if (!paint)
        return;
    free(paint->items);
    free(paint->clips);
    free(paint->visible);
    free(paint->node_clips);
    free(paint);
}

void paint_begin(hud_paint *paint, float scale)
{
    paint->count = 0;
    paint->clip_count = 0;
    paint->node = SIZE_MAX;
    paint->clip = 0;
    paint->scale = scale;
}

static bool overlaps(hud_rect a, hud_rect b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

/* Adds the item in the current clip, unless what it can draw on, its extent,
   is wholly outside it. */
static void add_within(hud_paint *paint, hud_draw item, hud_rect extent)
{
    if (paint->clip && !overlaps(extent, paint->visible[paint->clip - 1]))
        return;
    item.clip = paint->clip;
    if (paint->count == paint->capacity) {
        paint->capacity = paint->capacity ? paint->capacity * 2 : 64;
        paint->items = hud_realloc(paint->items, paint->capacity, sizeof *paint->items);
    }
    paint->items[paint->count++] = item;
}

static void add(hud_paint *paint, hud_draw item)
{
    add_within(paint, item, item.rect);
}

/* Every double at or beyond 2^52 is a whole number. */
#define WHOLE 4503599627370496.0

/* Converts an edge to device pixels, rounded to the nearest whole pixel with
   halves rounding up. Done without floorf, which may need the maths library.

   Layout adds up positions in floats, so an edge that is exactly on a half
   pixel, as many are at 125% and 150%, may arrive a rounding error below
   it, and two edges that should be a whole number of pixels apart would
   round apart. So anything within EVEN of a half counts as one. */
#define EVEN (1.0 / 256)

static float snap(float edge, float scale)
{
    double v = (double)edge * scale;
    if (!(v > -WHOLE && v < WHOLE))
        return (float)v;
    v += 0.5 + EVEN;
    double whole = (double)(int64_t)v; /* towards zero, so one too high below zero */
    return (float)(whole > v ? whole - 1 : whole);
}

/* The rectangle in pixels, each edge snapped on its own. */
static hud_rect snap_rect(hud_rect rect, float scale)
{
    float left = snap(rect.x, scale), top = snap(rect.y, scale);
    return (hud_rect){left, top, snap(rect.x + rect.width, scale) - left, snap(rect.y + rect.height, scale) - top};
}

/* The radius in pixels, limited to half the shorter side. */
static float limit_radius(hud_rect pixels, float radius, float scale)
{
    float half = (pixels.width < pixels.height ? pixels.width : pixels.height) / 2;
    radius *= scale;
    return radius > half ? half : radius;
}

void paint_box(hud_paint *paint, hud_rect rect, float radius, uint32_t color)
{
    hud_rect r = snap_rect(rect, paint->scale);
    if (!(r.width > 0 && r.height > 0) || (color & 0xFF) == 0)
        return;
    add(paint, (hud_draw){r, limit_radius(r, radius, paint->scale), color, HUD_DRAW_BOX, 0, 0, 0, 0, 0, 0});
}

void paint_shadow(hud_paint *paint, hud_rect rect, float radius, float x, float y, float sigma, uint32_t color,
                  bool inside)
{
    hud_rect r = snap_rect(rect, paint->scale);
    if (!(r.width > 0 && r.height > 0) || (color & 0xFF) == 0)
        return;
    float scale = paint->scale, blur = sigma * scale;
    hud_draw item = {r, limit_radius(r, radius, scale), color, inside ? HUD_DRAW_INNER_SHADOW : HUD_DRAW_SHADOW,
                     0, 0, 0, x * scale, y * scale, blur >= 0.5f ? blur : 0.5f};
    /* Three standard deviations out, the shadow is too faint to change a pixel. */
    float reach = 3 * item.sigma;
    hud_rect extent = {r.x + item.shadow_x - reach, r.y + item.shadow_y - reach, r.width + 2 * reach,
                       r.height + 2 * reach};
    add_within(paint, item, inside ? r : extent);
}

void paint_line(hud_paint *paint, hud_rect rect, uint32_t color)
{
    if (!(rect.width > 0 && rect.height > 0) || (color & 0xFF) == 0)
        return;
    hud_rect r = snap_rect(rect, paint->scale);
    if (r.width < 1)
        r.width = 1;
    if (r.height < 1)
        r.height = 1;
    add(paint, (hud_draw){r, 0, color, HUD_DRAW_BOX, 0, 0, 0, 0, 0, 0});
}

void paint_node(hud_paint *paint, const hud_placed *placed, size_t index)
{
    if (index >= paint->node_capacity) {
        paint->node_capacity = index < 32 ? 64 : index * 2;
        paint->node_clips = hud_realloc(paint->node_clips, paint->node_capacity, sizeof *paint->node_clips);
    }
    size_t cut_by = placed[index].clip;
    paint->clip = cut_by == HUD_NO_CLIP ? 0 : paint->node_clips[cut_by];
    paint->node_clips[index] = paint->clip;
    paint->node = index;
}

void paint_cut(hud_paint *paint, hud_rect rect, float radius)
{
    if (paint->clip_count == paint->clip_capacity) {
        paint->clip_capacity = paint->clip_capacity ? paint->clip_capacity * 2 : 16;
        paint->clips = hud_realloc(paint->clips, paint->clip_capacity, sizeof *paint->clips);
        paint->visible = hud_realloc(paint->visible, paint->clip_capacity, sizeof *paint->visible);
    }
    hud_rect r = snap_rect(rect, paint->scale), visible = r;
    if (paint->clip) {
        hud_rect outer = paint->visible[paint->clip - 1];
        float right = r.x + r.width, bottom = r.y + r.height;
        float outer_right = outer.x + outer.width, outer_bottom = outer.y + outer.height;
        visible.x = r.x > outer.x ? r.x : outer.x;
        visible.y = r.y > outer.y ? r.y : outer.y;
        visible.width = (right < outer_right ? right : outer_right) - visible.x;
        visible.height = (bottom < outer_bottom ? bottom : outer_bottom) - visible.y;
    }
    paint->clips[paint->clip_count] = (hud_clip){r, r.width > 0 && r.height > 0 ? limit_radius(r, radius, paint->scale) : 0,
                                                 paint->clip};
    paint->visible[paint->clip_count] = visible;
    paint->clip = (uint32_t)++paint->clip_count;
    if (paint->node != SIZE_MAX)
        paint->node_clips[paint->node] = paint->clip;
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
                                  g->atlas_x + (int32_t)cut_left, g->atlas_y + (int32_t)cut_top, 0, 0, 0, 0});
    }
    return complete;
}

const hud_draw *paint_list(const hud_paint *paint, size_t *count)
{
    *count = paint->count;
    return paint->items;
}

const hud_clip *paint_clips(const hud_paint *paint, size_t *count)
{
    *count = paint->clip_count;
    return paint->clips;
}
