/* paint: turns boxes and text into a draw list, a flat array of rounded
   rectangles and glyphs in device pixels, back to front. */
#ifndef HUD_PAINT_H
#define HUD_PAINT_H

#include "base.h"

typedef struct hud_paint hud_paint;
struct text_engine;

hud_paint *paint_new(void);
void paint_free(hud_paint *paint); /* NULL is allowed */

/* Starts an empty list. scale is device pixels per logical unit, above zero. */
void paint_begin(hud_paint *paint, float scale);

/* Adds a rounded rectangle given in logical units. Each edge is snapped to the
   nearest whole pixel on its own, so boxes that touch still touch. The radius
   is limited to half the shorter side. Nothing is added for an empty
   rectangle or a fully transparent color. */
void paint_box(hud_paint *paint, hud_rect rect, float radius, uint32_t color);

/* Adds the glyphs of one line of text, given in logical units, drawn from the
   left of the rectangle and vertically centred in it. The origin is snapped to
   a whole pixel. Text wider or taller than the rectangle is cut at its edges,
   snapped as a box's are, on that axis only, so text that fits keeps every
   pixel of its glyphs. Their coverage is in the engine's atlas.

   Returns false if the atlas is full, adding what fits. Every glyph added
   since the atlas was last cleared is then invalid: clear it and paint the
   list again from paint_begin. */
bool paint_text(hud_paint *paint, struct text_engine *engine, hud_rect rect, hud_str string, float size,
                uint32_t color);

/* The list so far, in the order added. Valid until the next call that changes it. */
const hud_draw *paint_list(const hud_paint *paint, size_t *count);

#endif
