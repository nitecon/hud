#include "software.h"

#include <math.h>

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

/* Draws one pixel of a corner. dx and dy are its center's distance from the
   corner circle's center along each axis. */
static void corner(uint32_t *pixel, uint32_t rgb, uint32_t alpha, double radius, double dx, double dy)
{
    double coverage = radius - sqrt(dx * dx + dy * dy) + 0.5;
    if (coverage >= 1)
        fill(pixel, 0, 1, rgb, alpha);
    else if (coverage > 0)
        fill(pixel, 0, 1, rgb, (uint32_t)(alpha * coverage + 0.5));
}

/* The first pixel whose center is at or after the edge, rounding halves up,
   limited to 0 to size. The edge is not NaN. */
static int to_pixel(double edge, int size)
{
    if (!(edge > 0))
        return 0;
    if (!(edge < size))
        return size;
    return (int)(edge + 0.5);
}

/* Draws a glyph, whose edges are whole pixels. */
static void glyph(uint32_t *pixels, int width, int height, const hud_draw *d, const uint8_t *atlas,
                  int atlas_width)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    double left = d->rect.x, top = d->rect.y;
    int x0 = to_pixel(left, width), x1 = to_pixel(left + d->rect.width, width);
    int y0 = to_pixel(top, height), y1 = to_pixel(top + d->rect.height, height);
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

static void draw(uint32_t *pixels, int width, int height, const hud_draw *d)
{
    uint32_t alpha = d->color & 0xFF, rgb = d->color >> 8;
    double left = d->rect.x, top = d->rect.y;
    double right = left + d->rect.width, bottom = top + d->rect.height;
    if (alpha == 0 || !(right > left && bottom > top))
        return;

    int x0 = to_pixel(left, width), x1 = to_pixel(right, width);
    int y0 = to_pixel(top, height), y1 = to_pixel(bottom, height);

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

void software_draw(uint32_t *pixels, int width, int height, const hud_draw *list, size_t count,
                   const uint8_t *atlas, int atlas_width)
{
    if (width <= 0 || height <= 0)
        return;
    for (size_t i = 0; i < count; i++) {
        if (list[i].kind == HUD_DRAW_GLYPH)
            glyph(pixels, width, height, &list[i], atlas, atlas_width);
        else
            draw(pixels, width, height, &list[i]);
    }
}
