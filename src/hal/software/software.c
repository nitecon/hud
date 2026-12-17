#include "software.h"

#include <math.h>
#include <stdlib.h>

/* Mixes two pixels, 0xAARRGGBB with premultiplied alpha, taking alpha from
   0 to 255 of the second and the rest of the first, rounding each channel to
   the nearest value. (x + 128 + ((x + 128) >> 8)) >> 8 is x / 255 rounded for
   any x up to 255 * 255. Channels two apart are 16 bits apart, so they are
   worked out together.

   Mixing an opaque color over a pixel is drawing it over that pixel; and a
   group drawn over what was there, mixed back with what was there, is the
   group faded over it. */
static uint32_t mix(uint32_t pixel, uint32_t over, uint32_t alpha)
{
    uint32_t rest = 255 - alpha;
    uint32_t rb = (over & 0xFF00FF) * alpha + (pixel & 0xFF00FF) * rest + 0x800080;
    uint32_t ag = (over >> 8 & 0xFF00FF) * alpha + (pixel >> 8 & 0xFF00FF) * rest + 0x800080;
    rb = ((rb + ((rb >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    ag = ((ag + ((ag >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    return ag << 8 | rb;
}

/* Draws a color 0x00RRGGBB with an alpha from 0 to 255 over the pixels. */
static void fill(uint32_t *row, int from, int to, uint32_t rgb, uint32_t alpha)
{
    if (alpha == 255) {
        for (int x = from; x < to; x++)
            row[x] = 0xFF000000 | rgb;
    } else {
        for (int x = from; x < to; x++)
            row[x] = mix(row[x], 0xFF000000 | rgb, alpha);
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

/* Draws a pixel, 0xAARRGGBB with premultiplied alpha, over another: the
   pixel, and what it does not cover of the other. */
static uint32_t over(uint32_t pixel, uint32_t source)
{
    uint32_t rest = 255 - (source >> 24);
    uint32_t rb = (pixel & 0xFF00FF) * rest + 0x800080;
    uint32_t ag = (pixel >> 8 & 0xFF00FF) * rest + 0x800080;
    rb = ((rb + ((rb >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    ag = ((ag + ((ag >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    return (ag << 8 | rb) + source;
}

/* Draws an image, whose edges are whole pixels: its own pixels, or the
   color with their alpha if tinted. */
static void draw_image(uint32_t *pixels, int width, bounds b, const hud_draw *d, const hud_image *img)
{
    double left = d->rect.x, top = d->rect.y;
    int x0 = to_pixel(left, b.x0, b.x1), x1 = to_pixel(left + img->width, b.x0, b.x1);
    int y0 = to_pixel(top, b.y0, b.y1), y1 = to_pixel(top + img->height, b.y0, b.y1);
    if (x0 >= x1 || y0 >= y1)
        return;

    /* Some of it is in the image, so its corner is within reach of an int. */
    int to_image_x = -(int)left, to_image_y = -(int)top;
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    bool tinted = d->kind == HUD_DRAW_TINTED_IMAGE;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = pixels + (size_t)y * (size_t)width;
        const uint32_t *source = img->pixels + (size_t)(to_image_y + y) * (size_t)img->width;
        for (int x = x0; x < x1; x++) {
            uint32_t p = source[to_image_x + x];
            if (!(p >> 24))
                continue;
            if (tinted)
                fill(&row[x], 0, 1, rgb, (alpha * (p >> 24) + 127) / 255);
            else
                row[x] = over(row[x], p);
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
   outline show nothing of what is beneath them, whatever their number.

   A clip with an opacity below 1 saves every pixel of its rectangle instead,
   and when it ends mixes each with what was saved by the opacity. */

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

    if (clip->opacity < 1) {
        bounds w = g->within;
        size_t need = c->saved_count + (size_t)(w.x1 - w.x0) * (size_t)(w.y1 - w.y0);
        if (need > c->saved_capacity) {
            c->saved_capacity = need * 2;
            c->saved = hud_realloc(c->saved, c->saved_capacity, sizeof *c->saved);
        }
        for (int py = w.y0; py < w.y1; py++)
            for (int px = w.x0; px < w.x1; px++)
                c->saved[c->saved_count++] = c->pixels[(size_t)py * (size_t)c->width + (size_t)px];
        return;
    }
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
    size_t saved = g->saved;
    if (clip->opacity < 1) {
        uint32_t alpha = clip->opacity > 0 ? (uint32_t)(clip->opacity * 255 + 0.5f) : 0;
        bounds w = g->within;
        for (int py = w.y0; py < w.y1; py++) {
            for (int px = w.x0; px < w.x1; px++) {
                uint32_t *pixel = &c->pixels[(size_t)py * (size_t)c->width + (size_t)px];
                *pixel = mix(c->saved[saved++], *pixel, alpha);
            }
        }
        c->saved_count = g->saved;
        return;
    }
    int x[4], y[4];
    corners(c, clip, x, y);
    for (int band = 0; band < 4; band += 2) {
        for (int py = y[band]; py < y[band + 1]; py++) {
            for (int side = 0; side < 4; side += 2) {
                for (int px = x[side]; px < x[side + 1]; px++) {
                    uint32_t *pixel = &c->pixels[(size_t)py * (size_t)c->width + (size_t)px];
                    uint32_t before = c->saved[saved++];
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
                        *pixel = mix(before, *pixel, alpha);
                }
            }
        }
    }
    c->saved_count = g->saved;
}

/* Shadows.

   A shadow's strength at a pixel comes from d, the signed distance from the
   pixel's center to the moved outline, negative inside it: the share of a
   gaussian of standard deviation sigma that lies beyond -d, cdf(-d / sigma).
   Along a straight edge that is the edge blurred exactly. A shape less than
   three standard deviations across lets light in from its far side too,
   which the factor `finite` gives for each axis, as the blurred far edge at
   the near one. A raised shadow is then scaled by how much of the pixel the
   outline leaves uncovered, so it never shows through its own surface. An
   inner shadow is 1 less that strength, scaled by how much of the pixel the
   outline covers: so it is strongest where the moved outline does not reach.

   cdf is exactly 0 or 1 beyond three standard deviations, so each row is
   cut into spans: those the shadow cannot reach or the outline hides are
   skipped, those where it is even are filled, and only the soft edge is
   worked out pixel by pixel. The spans are chosen a pixel inside what they
   are sure of, so the result is the same as working out every pixel. */

/* A rounded rectangle about its center: half its width and height less the
   radius, and the radius. */
typedef struct {
    double cx, cy, hx, hy, radius;
} rounded;

static rounded rounded_of(hud_rect rect, double radius, double dx, double dy)
{
    double half = (rect.width < rect.height ? rect.width : rect.height) / 2;
    radius = radius > 0 ? radius < half ? radius : half : 0;
    return (rounded){rect.x + dx + rect.width / 2.0, rect.y + dy + rect.height / 2.0, rect.width / 2.0 - radius,
                     rect.height / 2.0 - radius, radius};
}

/* The signed distance from (x, y) to the rounded rectangle, negative inside. */
static double distance(const rounded *r, double x, double y)
{
    double qx = (x < r->cx ? r->cx - x : x - r->cx) - r->hx;
    double qy = (y < r->cy ? r->cy - y : y - r->cy) - r->hy;
    if (qx > 0 && qy > 0)
        return sqrt(qx * qx + qy * qy) - r->radius;
    return (qx > qy ? qx : qy) - r->radius;
}

/* The x range, *x0 to *x1, at height y where the distance is at most m.
   False if there is none. */
static bool row_span(const rounded *r, double m, double y, double *x0, double *x1)
{
    double rho = r->radius + m, qy = (y < r->cy ? r->cy - y : y - r->cy) - r->hy;
    if (!(qy <= rho))
        return false;
    double half = r->hx + (rho > 0 && qy > 0 ? sqrt(rho * rho - qy * qy) : rho);
    if (half < 0)
        return false;
    *x0 = r->cx - half;
    *x1 = r->cx + half;
    return true;
}

/* The whole number nearest below v, limited to lo to hi. */
static int whole_within(double v, int lo, int hi)
{
    if (!(v > lo))
        return lo;
    if (!(v < hi))
        return hi;
    return (int)floor(v);
}

/* A span of pixels, x0 to x1, exclusive. */
typedef struct {
    int x0, x1;
} span;

/* The pixels within lo to hi whose centers may be at most m from the
   rounded rectangle on row y, or are surely so. */
static span may_be_within(const rounded *r, double m, int y, int lo, int hi)
{
    double x0, x1;
    if (!row_span(r, m, y + 0.5, &x0, &x1))
        return (span){lo, lo};
    return (span){whole_within(x0 - 1, lo, hi), whole_within(x1 + 2, lo, hi)};
}

static span surely_within(const rounded *r, double m, int y, int lo, int hi)
{
    double x0, x1;
    if (!row_span(r, m, y + 0.5, &x0, &x1) || !(x1 - x0 > 3))
        return (span){lo, lo};
    return (span){whole_within(ceil(x0 + 0.5), lo, hi), whole_within(x1 - 0.5, lo, hi)};
}

static bool in(span s, int x)
{
    return x >= s.x0 && x < s.x1;
}

/* The share of a standard gaussian below z. erf is approximated by
   Abramowitz and Stegun 7.1.27, within 0.0005 with only arithmetic, so it is
   the same everywhere. It is scaled to reach exactly 0 and 1 at three
   standard deviations. */
static double cdf(double z)
{
    double x = (z < 0 ? -z : z) * 0.70710678118654752;
    if (!(x < 2.1213203435596426))
        return z < 0 ? 0 : 1;
    double q = 1 + x * (0.278393 + x * (0.230389 + x * (0.000972 + x * 0.078108)));
    q *= q;
    q *= q;
    double e = (1 - 1 / q) / 0.9968416542921555; /* the same at three standard deviations */
    if (e > 1)
        e = 1;
    return z < 0 ? 0.5 - 0.5 * e : 0.5 + 0.5 * e;
}

static void fill_span(uint32_t *row, int from, int to, uint32_t rgb, uint32_t alpha, double share)
{
    uint32_t a = (uint32_t)(alpha * share + 0.5);
    if (a)
        fill(row, from, to, rgb, a);
}

static void shadow(uint32_t *pixels, int width, bounds b, const hud_draw *d)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    bool inner = d->kind == HUD_DRAW_INNER_SHADOW;
    if (alpha == 0 || !(d->rect.width > 0 && d->rect.height > 0))
        return;
    double sigma = d->sigma >= 0.5f ? d->sigma : 0.5, reach = 3 * sigma;
    hud_clip outline = {d->rect, d->radius, 0, 1};
    rounded o = rounded_of(d->rect, d->radius, 0, 0), s = rounded_of(d->rect, d->radius, d->shadow_x, d->shadow_y);
    double finite = (2 * cdf(d->rect.width / sigma) - 1) * (2 * cdf(d->rect.height / sigma) - 1);

    /* The rows it can reach. */
    double top = inner ? d->rect.y : s.cy - s.hy - s.radius - reach - 1;
    double bottom = inner ? d->rect.y + d->rect.height : s.cy + s.hy + s.radius + reach + 1;
    int y0 = whole_within(top, b.y0, b.y1), y1 = whole_within(bottom + 1, b.y0, b.y1);

    for (int y = y0; y < y1; y++) {
        uint32_t *row = pixels + (size_t)y * (size_t)width;
        span reached = may_be_within(&s, reach, y, b.x0, b.x1), even = surely_within(&s, -reach, y, b.x0, b.x1);
        span touched = may_be_within(&o, 0.5, y, b.x0, b.x1), covered = surely_within(&o, -0.5, y, b.x0, b.x1);
        /* Where any span starts or ends, in order. */
        int cuts[10] = {b.x0, b.x1, reached.x0, reached.x1, even.x0, even.x1,
                        touched.x0, touched.x1, covered.x0, covered.x1};
        for (int i = 1; i < 10; i++)
            for (int j = i; j > 0 && cuts[j] < cuts[j - 1]; j--) {
                int t = cuts[j];
                cuts[j] = cuts[j - 1];
                cuts[j - 1] = t;
            }
        for (int i = 0; i + 1 < 10; i++) {
            int from = cuts[i], to = cuts[i + 1];
            if (from >= to)
                continue;
            bool r = in(reached, from), e = in(even, from), t = in(touched, from), c = in(covered, from);
            if (inner ? !t : c || !r)
                continue;
            if (inner && c && e) {
                fill_span(row, from, to, rgb, alpha, 1 - finite);
                continue;
            }
            if (inner && c && !r) {
                fill_span(row, from, to, rgb, alpha, 1);
                continue;
            }
            if (!inner && e && !t) {
                fill_span(row, from, to, rgb, alpha, finite);
                continue;
            }
            for (int x = from; x < to; x++) {
                double strength = finite * cdf(-distance(&s, x + 0.5, y + 0.5) / sigma);
                double cover = clip_coverage(&outline, x, y);
                fill_span(row, x, x + 1, rgb, alpha, inner ? cover * (1 - strength) : strength * (1 - cover));
            }
        }
    }
}

/* Draws the band of an outline: what the rounded rectangle covers less what
   the inset one does. Rows that pass through the inset one's straight
   sides cover nothing between them. */
static void outline(uint32_t *pixels, int width, bounds b, const hud_draw *d)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    if (alpha == 0 || !(d->rect.width > 0 && d->rect.height > 0))
        return;
    double band = d->sigma;
    hud_clip outer = {d->rect, d->radius, 0, 1};
    hud_clip inner = {{(float)(d->rect.x + band), (float)(d->rect.y + band), (float)(d->rect.width - 2 * band),
                       (float)(d->rect.height - 2 * band)},
                      d->radius - band > 0 ? (float)(d->radius - band) : 0, 0, 1};
    double inner_top = inner.rect.y + (double)inner.radius;
    double inner_bottom = inner.rect.y + (double)inner.rect.height - inner.radius;
    int x0 = to_pixel(d->rect.x, b.x0, b.x1), x1 = to_pixel((double)d->rect.x + d->rect.width, b.x0, b.x1);
    int y0 = to_pixel(d->rect.y, b.y0, b.y1), y1 = to_pixel((double)d->rect.y + d->rect.height, b.y0, b.y1);
    int hole0 = to_pixel(inner.rect.x, x0, x1), hole1 = to_pixel((double)inner.rect.x + inner.rect.width, hole0, x1);
    for (int y = y0; y < y1; y++) {
        uint32_t *row = pixels + (size_t)y * (size_t)width;
        bool straight = y + 0.5 > inner_top && y + 0.5 < inner_bottom;
        for (int x = x0; x < x1; x++) {
            if (straight && x == hole0)
                x = hole1;
            if (x >= x1)
                break;
            double share = clip_coverage(&outer, x, y) - clip_coverage(&inner, x, y);
            fill_span(row, x, x + 1, rgb, alpha, share > 0 ? share : 0);
        }
    }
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
                   const hud_clip *clips, const uint8_t *atlas, int atlas_width, const hud_image *images)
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
        else if (list[i].kind == HUD_DRAW_SHADOW || list[i].kind == HUD_DRAW_INNER_SHADOW)
            shadow(pixels, width, b, &list[i]);
        else if (list[i].kind == HUD_DRAW_OUTLINE)
            outline(pixels, width, b, &list[i]);
        else if (list[i].kind == HUD_DRAW_IMAGE || list[i].kind == HUD_DRAW_TINTED_IMAGE)
            draw_image(pixels, width, b, &list[i], &images[list[i].image]);
        else
            draw(pixels, width, b, &list[i]);
    }
    while (c.depth)
        end_group(&c);
    free(c.groups);
    free(c.saved);
}
