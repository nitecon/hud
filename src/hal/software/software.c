#include "software.h"

#include <math.h>
#include <stdlib.h>

/* Blends a color 0x00RRGGBB with an alpha from 0 to 255 over an opaque pixel,
   rounding each channel to the nearest value. (x + 128 + ((x + 128) >> 8)) >> 8
   is x / 255 rounded for any x up to 255 * 255. Red and blue are 16 bits apart,
   so they are worked out together. */
static uint32_t blend(uint32_t pixel, uint32_t rgb, uint32_t alpha)
{
    uint32_t rest = 255 - alpha;
    uint32_t rb = (rgb & 0xFF00FF) * alpha + (pixel & 0xFF00FF) * rest + 0x800080;
    uint32_t g = (rgb & 0xFF00) * alpha + (pixel & 0xFF00) * rest + 0x8000;
    rb = ((rb + ((rb >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    g = ((g + ((g >> 8) & 0xFF00)) >> 8) & 0xFF00;
    return 0xFF000000 | rb | g;
}

static void fill(uint32_t *row, int from, int to, uint32_t rgb, uint32_t alpha)
{
    if (alpha == 255) {
        for (int x = from; x < to; x++)
            row[x] = 0xFF000000 | rgb;
    } else {
        for (int x = from; x < to; x++)
            row[x] = blend(row[x], rgb, alpha);
    }
}

/* How much of a corner pixel a rounded shape covers, from 0 to 1. dx and dy
   are the pixel center's distance from the corner circle's center along
   each axis. */
static double corner_coverage(double radius, double dx, double dy)
{
    double coverage = radius - sqrt(dx * dx + dy * dy) + 0.5;
    return coverage >= 1 ? 1 : coverage > 0 ? coverage : 0;
}

/* Draws one pixel of a corner. */
static void corner(uint32_t *pixel, uint32_t rgb, uint32_t alpha, double radius, double dx, double dy)
{
    double coverage = corner_coverage(radius, dx, dy);
    if (coverage >= 1)
        fill(pixel, 0, 1, rgb, alpha);
    else if (coverage > 0)
        fill(pixel, 0, 1, rgb, (uint32_t)(alpha * coverage + 0.5));
}

/* Where items may draw, in whole pixels: x0 to x1 and y0 to y1, exclusive. */
typedef struct {
    int x0, y0, x1, y1;
} bounds;

/* The first pixel whose center is at or after the edge, rounding halves up,
   limited to lo to hi. The edge is not NaN. */
static int to_pixel(double edge, int lo, int hi)
{
    if (!(edge > lo))
        return lo;
    if (!(edge < hi))
        return hi;
    return (int)(edge + 0.5);
}

/* Draws a glyph, whose edges are whole pixels. */
static void glyph(uint32_t *pixels, int width, bounds b, const hud_draw *d, const uint8_t *atlas, int atlas_width)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    double left = d->rect.x, top = d->rect.y;
    int x0 = to_pixel(left, b.x0, b.x1), x1 = to_pixel(left + d->rect.width, b.x0, b.x1);
    int y0 = to_pixel(top, b.y0, b.y1), y1 = to_pixel(top + d->rect.height, b.y0, b.y1);
    if (x0 >= x1 || y0 >= y1)
        return;

    /* Some of it is in the image, so its corner is within reach of an int. */
    int to_atlas_x = d->atlas_x - (int)left, to_atlas_y = d->atlas_y - (int)top;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = pixels + (size_t)y * (size_t)width;
        const uint8_t *coverage = atlas + (size_t)(to_atlas_y + y) * (size_t)atlas_width;
        for (int x = x0; x < x1; x++) {
            uint32_t c = coverage[to_atlas_x + x];
            if (c)
                fill(&row[x], 0, 1, rgb, (alpha * c + 127) / 255);
        }
    }
}

static void draw(uint32_t *pixels, int width, bounds b, const hud_draw *d)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    double left = d->rect.x, top = d->rect.y;
    double right = left + d->rect.width, bottom = top + d->rect.height;
    if (alpha == 0 || !(right > left && bottom > top))
        return;

    int x0 = to_pixel(left, b.x0, b.x1), x1 = to_pixel(right, b.x0, b.x1);
    int y0 = to_pixel(top, b.y0, b.y1), y1 = to_pixel(bottom, b.y0, b.y1);

    /* The radius is at most half the shorter side, so the corners do not meet.
       Inside these edges there are no corners. */
    double half = (right - left < bottom - top ? right - left : bottom - top) / 2;
    double radius = d->radius > 0 ? d->radius : 0;
    if (radius > half)
        radius = half;
    double inner_left = left + radius, inner_right = right - radius;
    double inner_top = top + radius, inner_bottom = bottom - radius;

    for (int y = y0; y < y1; y++) {
        uint32_t *row = pixels + (size_t)y * (size_t)width;
        double cy = y + 0.5;
        double dy = cy < inner_top ? inner_top - cy : cy > inner_bottom ? cy - inner_bottom : 0;
        int from = x0, to = x1;
        if (dy > 0) {
            for (; from < to && from + 0.5 < inner_left; from++)
                corner(&row[from], rgb, alpha, radius, inner_left - (from + 0.5), dy);
            for (; to > from && to - 0.5 > inner_right; to--)
                corner(&row[to - 1], rgb, alpha, radius, (to - 0.5) - inner_right, dy);
        }
        fill(row, from, to, rgb, alpha);
    }
}

/* Clips.

   The items of a clip, and of the clips in it, are drawn as one group, which
   is cut at the clip's outline once, when it ends. Its straight edges are on
   whole pixels, so items need only be kept within its rectangle. At its
   corners, the pixels are saved when the group begins, the items are drawn
   there in full, and when it ends each pixel is mixed back with what was
   saved by how much of it the clip covers. So colors that meet at the
   outline show nothing of what is beneath them, whatever their number. */

/* An open group. */
typedef struct {
    uint32_t clip;  /* as in hud_draw */
    bounds within;  /* the clip's rectangle within those of the groups it is in */
    size_t saved;   /* where its corner pixels start in the saved list */
} group;

typedef struct {
    uint32_t *pixels;
    int width, height;
    const hud_clip *clips;
    group *groups;
    size_t depth, group_capacity;
    uint32_t *saved;
    size_t saved_count, saved_capacity;
} canvas;

/* How much of the pixel the clip covers, from 0 to 1, as draw would cover it
   for a box of the same shape. */
static double clip_coverage(const hud_clip *c, int x, int y)
{
    double left = c->rect.x, top = c->rect.y, right = left + c->rect.width, bottom = top + c->rect.height;
    double cx = x + 0.5, cy = y + 0.5;
    if (!(cx > left && cx < right && cy > top && cy < bottom))
        return 0;
    double half = (right - left < bottom - top ? right - left : bottom - top) / 2;
    double radius = c->radius > 0 ? c->radius : 0;
    if (radius > half)
        radius = half;
    double dx = cx < left + radius ? left + radius - cx : cx > right - radius ? cx - (right - radius) : 0;
    double dy = cy < top + radius ? top + radius - cy : cy > bottom - radius ? cy - (bottom - radius) : 0;
    return dx > 0 && dy > 0 ? corner_coverage(radius, dx, dy) : 1;
}

/* The pixels of the clip's corners within the image, in the order both
   save_corners and end_group visit them: rows y[0] to y[1] and y[2] to y[3],
   each with columns x[0] to x[1] and x[2] to x[3]. The corners never overlap. */
static void corners(const canvas *c, const hud_clip *clip, int x[4], int y[4])
{
    double left = clip->rect.x, top = clip->rect.y;
    double right = left + clip->rect.width, bottom = top + clip->rect.height;
    double size = right > left && bottom > top && clip->radius > 0 ? ceil(clip->radius) : 0;
    double middle_x = left + floor((right - left) / 2), middle_y = top + floor((bottom - top) / 2);
    x[0] = to_pixel(left, 0, c->width);
    x[1] = to_pixel(left + size < middle_x ? left + size : middle_x, 0, c->width);
    x[2] = to_pixel(right - size > middle_x ? right - size : middle_x, 0, c->width);
    x[3] = to_pixel(right, 0, c->width);
    y[0] = to_pixel(top, 0, c->height);
    y[1] = to_pixel(top + size < middle_y ? top + size : middle_y, 0, c->height);
    y[2] = to_pixel(bottom - size > middle_y ? bottom - size : middle_y, 0, c->height);
    y[3] = to_pixel(bottom, 0, c->height);
}

static void begin_group(canvas *c, size_t depth)
{
    group *g = &c->groups[depth];
    const hud_clip *clip = &c->clips[g->clip - 1];
    bounds outer = depth ? c->groups[depth - 1].within : (bounds){0, 0, c->width, c->height};
    double left = clip->rect.x, top = clip->rect.y;
    g->within = (bounds){to_pixel(left, outer.x0, outer.x1), to_pixel(top, outer.y0, outer.y1),
                         to_pixel(left + clip->rect.width, outer.x0, outer.x1),
                         to_pixel(top + clip->rect.height, outer.y0, outer.y1)};
    g->saved = c->saved_count;

    int x[4], y[4];
    corners(c, clip, x, y);
    size_t need = c->saved_count + (size_t)(x[1] - x[0] + x[3] - x[2]) * (size_t)(y[1] - y[0] + y[3] - y[2]);
    if (need > c->saved_capacity) {
        c->saved_capacity = need * 2;
        c->saved = hud_realloc(c->saved, c->saved_capacity, sizeof *c->saved);
    }
    for (int band = 0; band < 4; band += 2)
        for (int py = y[band]; py < y[band + 1]; py++)
            for (int side = 0; side < 4; side += 2)
                for (int px = x[side]; px < x[side + 1]; px++)
                    c->saved[c->saved_count++] = c->pixels[(size_t)py * (size_t)c->width + (size_t)px];
}

/* Cuts the top group at its clip's corners. Its share of a pixel is how much
   the clip covers of what the groups it is in cover, which those groups then
   cut further when they end. */
static void end_group(canvas *c)
{
    group *g = &c->groups[--c->depth];
    const hud_clip *clip = &c->clips[g->clip - 1];
    const uint32_t *saved = c->saved + g->saved;
    int x[4], y[4];
    corners(c, clip, x, y);
    for (int band = 0; band < 4; band += 2) {
        for (int py = y[band]; py < y[band + 1]; py++) {
            for (int side = 0; side < 4; side += 2) {
                for (int px = x[side]; px < x[side + 1]; px++) {
                    uint32_t *pixel = &c->pixels[(size_t)py * (size_t)c->width + (size_t)px];
                    uint32_t before = *saved++;
                    double outer = 1;
                    for (size_t i = 0; i < c->depth; i++) {
                        double v = clip_coverage(&c->clips[c->groups[i].clip - 1], px, py);
                        outer = v < outer ? v : outer;
                    }
                    double own = clip_coverage(clip, px, py);
                    double share = outer > 0 ? (own < outer ? own : outer) / outer : 0;
                    uint32_t alpha = (uint32_t)(share * 255 + 0.5);
                    if (alpha == 0)
                        *pixel = before;
                    else if (alpha < 255)
                        *pixel = blend(before, *pixel & 0xFFFFFF, alpha);
                }
            }
        }
    }
    c->saved_count = g->saved;
}

static bool in_chain(const hud_clip *clips, uint32_t clip, uint32_t wanted)
{
    for (; clip; clip = clips[clip - 1].parent)
        if (clip == wanted)
            return true;
    return false;
}

/* Ends the groups the clip is not in, and begins those it is in that are not
   yet open, outermost first. */
static void enter(canvas *c, uint32_t clip)
{
    while (c->depth && !in_chain(c->clips, clip, c->groups[c->depth - 1].clip))
        end_group(c);
    uint32_t open = c->depth ? c->groups[c->depth - 1].clip : 0;
    size_t first = c->depth;
    for (uint32_t k = clip; k != open; k = c->clips[k - 1].parent) {
        if (c->depth == c->group_capacity) {
            c->group_capacity = c->group_capacity ? c->group_capacity * 2 : 8;
            c->groups = hud_realloc(c->groups, c->group_capacity, sizeof *c->groups);
        }
        c->groups[c->depth++].clip = k;
    }
    for (size_t i = first, j = c->depth; i + 1 < j; i++, j--) {
        uint32_t k = c->groups[i].clip;
        c->groups[i].clip = c->groups[j - 1].clip;
        c->groups[j - 1].clip = k;
    }
    for (size_t i = first; i < c->depth; i++)
        begin_group(c, i);
}

void software_draw(uint32_t *pixels, int width, int height, const hud_draw *list, size_t count,
                   const hud_clip *clips, const uint8_t *atlas, int atlas_width)
{
    if (width <= 0 || height <= 0)
        return;
    canvas c = {.pixels = pixels, .width = width, .height = height, .clips = clips};
    bounds image = {0, 0, width, height};
    for (size_t i = 0; i < count; i++) {
        uint32_t open = c.depth ? c.groups[c.depth - 1].clip : 0;
        if (list[i].clip != open)
            enter(&c, list[i].clip);
        bounds b = c.depth ? c.groups[c.depth - 1].within : image;
        if (list[i].kind == HUD_DRAW_GLYPH)
            glyph(pixels, width, b, &list[i], atlas, atlas_width);
        else
            draw(pixels, width, b, &list[i]);
    }
    while (c.depth)
        end_group(&c);
    free(c.groups);
    free(c.saved);
}
