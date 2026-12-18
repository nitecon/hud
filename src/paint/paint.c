#include "paint.h"
#include "image.h"
#include "text.h"

#include <float.h>
#include <stdlib.h>

/* A group faded by paint_fade, for nodes up to end, not including end. */
typedef struct {
    size_t end;
    uint32_t clip;
} fade;

struct hud_paint {
    hud_draw *items;
    size_t count, capacity;
    hud_clip *clips;
    hud_rect *visible; /* of each clip: the part within all the clips it is in */
    size_t clip_count, clip_capacity;
    hud_image *images;
    size_t image_count, image_capacity;
    uint32_t *node_clips; /* by placed index: the clip a node's descendants are in */
    uint32_t *node_starts; /* by placed index: the clip a node's own items start in */
    size_t node_capacity;
    size_t next;       /* the nodes before it have been painted, and may be again */
    size_t node;       /* the node being painted, or SIZE_MAX */
    uint32_t clip;     /* the clip of the items added next, as in hud_draw */
    float scale;
    fade *fades;       /* those that may still hold nodes, innermost last */
    size_t fade_count, fade_capacity;
    bool fading;       /* some clip has an opacity below 1 */
    size_t lift;       /* after paint_lift, the first node; nodes before it cut nothing */
    float dx, dy;      /* after paint_lift, how far everything is moved, in pixels */
};

/* What a clip that cuts nothing leaves visible, and what one that hides
   everything does. */
static const hud_rect everywhere = {-FLT_MAX / 2, -FLT_MAX / 2, FLT_MAX, FLT_MAX};
static const hud_rect nowhere = {-FLT_MAX, -FLT_MAX, 0, 0};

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
    free(paint->images);
    free(paint->node_clips);
    free(paint->node_starts);
    free(paint->fades);
    free(paint);
}

void paint_begin(hud_paint *paint, float scale)
{
    paint->count = 0;
    paint->clip_count = 0;
    paint->image_count = 0;
    paint->node = SIZE_MAX;
    paint->clip = 0;
    paint->scale = scale;
    paint->fade_count = 0;
    paint->fading = false;
    paint->next = 0;
    paint->lift = 0;
    paint->dx = paint->dy = 0;
}

static bool overlaps(hud_rect a, hud_rect b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

/* Every double at or beyond 2^52 is a whole number. */
#define WHOLE 4503599627370496.0

/* The whole number at or below v, and at or above it. Done without floorf,
   which may need the maths library. */
static float down(float v)
{
    if (!(v > -WHOLE && v < WHOLE))
        return v;
    double whole = (double)(int64_t)v; /* towards zero */
    return (float)(whole > v ? whole - 1 : whole);
}

static float up(float v)
{
    return -down(-v);
}

/* Widens each fading clip the item is in to hold what it can draw on, its
   extent within its clip, on whole pixels. */
static void grow(hud_paint *paint, hud_rect extent, uint32_t clip)
{
    float left = extent.x, top = extent.y, right = extent.x + extent.width, bottom = extent.y + extent.height;
    if (clip) {
        hud_rect v = paint->visible[clip - 1];
        left = left > v.x ? left : v.x;
        top = top > v.y ? top : v.y;
        right = right < v.x + v.width ? right : v.x + v.width;
        bottom = bottom < v.y + v.height ? bottom : v.y + v.height;
    }
    left = down(left);
    top = down(top);
    right = up(right);
    bottom = up(bottom);
    for (; clip; clip = paint->clips[clip - 1].parent) {
        hud_clip *c = &paint->clips[clip - 1];
        if (!(c->opacity < 1))
            continue;
        if (c->rect.width > 0) {
            left = left < c->rect.x ? left : c->rect.x;
            top = top < c->rect.y ? top : c->rect.y;
            right = right > c->rect.x + c->rect.width ? right : c->rect.x + c->rect.width;
            bottom = bottom > c->rect.y + c->rect.height ? bottom : c->rect.y + c->rect.height;
        }
        c->rect = (hud_rect){left, top, right - left, bottom - top};
    }
}

/* Adds the item in the current clip, moved as paint_lift asks, unless what
   it can draw on, its extent, is wholly outside it. */
static void add_within(hud_paint *paint, hud_draw item, hud_rect extent)
{
    item.rect.x += paint->dx;
    item.rect.y += paint->dy;
    extent.x += paint->dx;
    extent.y += paint->dy;
    if (paint->clip && !overlaps(extent, paint->visible[paint->clip - 1]))
        return;
    item.clip = paint->clip;
    if (paint->count == paint->capacity) {
        paint->capacity = paint->capacity ? paint->capacity * 2 : 64;
        paint->items = hud_realloc(paint->items, paint->capacity, sizeof *paint->items);
    }
    paint->items[paint->count++] = item;
    if (paint->fading)
        grow(paint, extent, item.clip);
}

static void add(hud_paint *paint, hud_draw item)
{
    add_within(paint, item, item.rect);
}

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
    add(paint, (hud_draw){r, limit_radius(r, radius, paint->scale), color, HUD_DRAW_BOX, 0, 0, 0, 0, 0, 0, 0});
}

void paint_shadow(hud_paint *paint, hud_rect rect, float radius, float x, float y, float sigma, uint32_t color,
                  bool inside)
{
    hud_rect r = snap_rect(rect, paint->scale);
    if (!(r.width > 0 && r.height > 0) || (color & 0xFF) == 0)
        return;
    float scale = paint->scale, blur = sigma * scale;
    hud_draw item = {r, limit_radius(r, radius, scale), color, inside ? HUD_DRAW_INNER_SHADOW : HUD_DRAW_SHADOW,
                     0, 0, 0, x * scale, y * scale, blur >= 0.5f ? blur : 0.5f, 0};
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
    add(paint, (hud_draw){r, 0, color, HUD_DRAW_BOX, 0, 0, 0, 0, 0, 0, 0});
}

void paint_outline(hud_paint *paint, hud_rect rect, float radius, float width, uint32_t color)
{
    hud_rect r = snap_rect(rect, paint->scale);
    if (!(r.width > 0 && r.height > 0) || (color & 0xFF) == 0)
        return;
    float pixels = (float)(int)(width * paint->scale + 0.5f);
    add(paint, (hud_draw){r, limit_radius(r, radius, paint->scale), color, HUD_DRAW_OUTLINE, 0, 0, 0, 0, 0,
                          pixels >= 1 ? pixels : 1, 0});
}

void paint_node(hud_paint *paint, const hud_placed *placed, size_t index)
{
    if (index >= paint->node_capacity) {
        paint->node_capacity = index < 32 ? 64 : index * 2;
        paint->node_clips = hud_realloc(paint->node_clips, paint->node_capacity, sizeof *paint->node_clips);
        paint->node_starts = hud_realloc(paint->node_starts, paint->node_capacity, sizeof *paint->node_starts);
    }
    uint32_t clip;
    if (index < paint->next) {
        clip = paint->node_starts[index]; /* painted again, as a highlight is */
    } else {
        size_t cut_by = placed[index].clip;
        clip = cut_by == HUD_NO_CLIP || cut_by < paint->lift ? 0 : paint->node_clips[cut_by];
        /* Nodes are first painted in order, so a fade whose nodes are all
           before this one is over. The innermost of the others is within or
           around the clip of its cutting ancestor, which was made before it
           if it is around. */
        while (paint->fade_count && paint->fades[paint->fade_count - 1].end <= index)
            paint->fade_count--;
        if (paint->fade_count && paint->fades[paint->fade_count - 1].clip > clip)
            clip = paint->fades[paint->fade_count - 1].clip;
        paint->node_starts[index] = clip;
        paint->next = index + 1;
    }
    paint->clip = clip;
    paint->node_clips[index] = clip;
    paint->node = index;
}

/* Adds a clip within the current one, which what is added next is in. */
static void add_clip(hud_paint *paint, hud_clip clip, hud_rect visible)
{
    if (paint->clip_count == paint->clip_capacity) {
        paint->clip_capacity = paint->clip_capacity ? paint->clip_capacity * 2 : 16;
        paint->clips = hud_realloc(paint->clips, paint->clip_capacity, sizeof *paint->clips);
        paint->visible = hud_realloc(paint->visible, paint->clip_capacity, sizeof *paint->visible);
    }
    paint->clips[paint->clip_count] = clip;
    paint->visible[paint->clip_count] = visible;
    paint->clip = (uint32_t)++paint->clip_count;
    if (paint->node != SIZE_MAX)
        paint->node_clips[paint->node] = paint->clip;
}

void paint_fade(hud_paint *paint, float opacity, size_t end)
{
    if (!(opacity < 1))
        return;
    if (!(opacity > 0))
        opacity = 0;
    hud_rect visible = opacity == 0 ? nowhere : paint->clip ? paint->visible[paint->clip - 1] : everywhere;
    add_clip(paint, (hud_clip){{0, 0, 0, 0}, 0, paint->clip, opacity}, visible);
    paint->fading = true;
    if (paint->fade_count == paint->fade_capacity) {
        paint->fade_capacity = paint->fade_capacity ? paint->fade_capacity * 2 : 8;
        paint->fades = hud_realloc(paint->fades, paint->fade_capacity, sizeof *paint->fades);
    }
    paint->fades[paint->fade_count++] = (fade){end, paint->clip};
}

void paint_lift(hud_paint *paint, size_t first, float x, float y)
{
    paint->fade_count = 0;
    paint->next = first;
    paint->lift = first;
    paint->dx = snap(x, paint->scale);
    paint->dy = snap(y, paint->scale);
    paint->clip = 0;
    paint->node = SIZE_MAX;
}

void paint_cut(hud_paint *paint, hud_rect rect, float radius)
{
    hud_rect r = snap_rect(rect, paint->scale), visible;
    r.x += paint->dx;
    r.y += paint->dy;
    visible = r;
    if (paint->clip) {
        hud_rect outer = paint->visible[paint->clip - 1];
        float right = r.x + r.width, bottom = r.y + r.height;
        float outer_right = outer.x + outer.width, outer_bottom = outer.y + outer.height;
        visible.x = r.x > outer.x ? r.x : outer.x;
        visible.y = r.y > outer.y ? r.y : outer.y;
        visible.width = (right < outer_right ? right : outer_right) - visible.x;
        visible.height = (bottom < outer_bottom ? bottom : outer_bottom) - visible.y;
    }
    add_clip(paint, (hud_clip){r, r.width > 0 && r.height > 0 ? limit_radius(r, radius, paint->scale) : 0, paint->clip, 1},
             visible);
}

bool paint_text(hud_paint *paint, text_engine *engine, hud_rect rect, hud_str string, text_font font, float size,
                uint32_t color)
{
    if ((color & 0xFF) == 0)
        return true;
    float scale = paint->scale;
    text_metrics m = text_measure(engine, string, font, size);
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
    bool complete = text_place(engine, string, font, size, scale, &glyphs, &count);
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
                                  g->atlas_x + (int32_t)cut_left, g->atlas_y + (int32_t)cut_top, 0, 0, 0, 0, 0});
    }
    return complete;
}

/* The most pixels on a side of an image. */
#define MAX_IMAGE_SIDE 8192

/* A side of an image in whole pixels, nearest to `side`, at least 1, or 0
   if it is above MAX_IMAGE_SIDE. */
static int32_t image_side(float side)
{
    if (!(side < MAX_IMAGE_SIDE + 0.5f))
        return 0;
    int32_t whole = (int32_t)(side + 0.5f);
    return whole >= 1 ? whole : 1;
}

void paint_image(hud_paint *paint, image_library *library, hud_rect rect, hud_str name, bool tinted, uint32_t color)
{
    float width, height, scale = paint->scale;
    if (!(rect.width > 0 && rect.height > 0) || (tinted && (color & 0xFF) == 0) ||
        !image_size(library, name, &width, &height))
        return;
    /* As large as fits, keeping its proportions. */
    float fit = rect.width / width < rect.height / height ? rect.width / width : rect.height / height;
    int32_t pixels_wide = image_side(width * fit * scale), pixels_high = image_side(height * fit * scale);
    if (!pixels_wide || !pixels_high)
        return;
    hud_rect r = {snap(rect.x + (rect.width - (float)pixels_wide / scale) / 2, scale),
                  snap(rect.y + (rect.height - (float)pixels_high / scale) / 2, scale), (float)pixels_wide,
                  (float)pixels_high};
    /* Drawn only if some of it shows. */
    hud_rect moved = {r.x + paint->dx, r.y + paint->dy, r.width, r.height};
    if (paint->clip && !overlaps(moved, paint->visible[paint->clip - 1]))
        return;
    const uint32_t *pixels = image_pixels(library, name, pixels_wide, pixels_high);
    if (!pixels)
        return;
    if (paint->image_count == paint->image_capacity) {
        paint->image_capacity = paint->image_capacity ? paint->image_capacity * 2 : 16;
        paint->images = hud_realloc(paint->images, paint->image_capacity, sizeof *paint->images);
    }
    paint->images[paint->image_count] = (hud_image){pixels, pixels_wide, pixels_high};
    add(paint, (hud_draw){r, 0, color, tinted ? HUD_DRAW_TINTED_IMAGE : HUD_DRAW_IMAGE, 0, 0, 0, 0, 0, 0,
                          (uint32_t)paint->image_count++});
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

const hud_image *paint_images(const hud_paint *paint, size_t *count)
{
    *count = paint->image_count;
    return paint->images;
}
