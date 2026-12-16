/* paint: turns boxes into a draw list, a flat array of rounded rectangles in
   device pixels, back to front. */
#ifndef HUD_PAINT_H
#define HUD_PAINT_H

#include "base.h"

typedef struct hud_paint hud_paint;

hud_paint *paint_new(void);
void paint_free(hud_paint *paint); /* NULL is allowed */

/* Starts an empty list. scale is device pixels per logical unit, above zero. */
void paint_begin(hud_paint *paint, float scale);

/* Adds a rounded rectangle given in logical units. Each edge is snapped to the
   nearest whole pixel on its own, so boxes that touch still touch. The radius
   is limited to half the shorter side. Nothing is added for an empty
   rectangle or a fully transparent color. */
void paint_box(hud_paint *paint, hud_rect rect, float radius, uint32_t color);

/* The list so far, in the order added. Valid until the next call that changes it. */
const hud_draw *paint_list(const hud_paint *paint, size_t *count);

#endif
