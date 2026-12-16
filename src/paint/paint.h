/* paint: turns boxes, shadows and text into a draw list, a flat array of
   rounded rectangles, shadows and glyphs in device pixels, back to front,
   and the list of clips they are cut to. */
#ifndef HUD_PAINT_H
#define HUD_PAINT_H

#include "base.h"

typedef struct hud_paint hud_paint;
struct text_engine;

hud_paint *paint_new(void);
void paint_free(hud_paint *paint); /* NULL is allowed */

/* Starts an empty list, with no clips. scale is device pixels per logical
   unit, above zero. */
void paint_begin(hud_paint *paint, float scale);

/* Starts the items of node `index` of a placed list from layout_arrange,
   whose nodes are painted in order from the first. What is added next is cut
   to the clip that its nearest cutting ancestor, placed[index].clip, set
   with paint_cut, or to none. Without a call, nothing is cut. */
void paint_node(hud_paint *paint, const hud_placed *placed, size_t index);

/* Adds a clip, a rounded rectangle given in logical units and snapped as
   paint_box snaps it, within the current one. What is added next for the
   node, and for every node within it, is cut to it. */
void paint_cut(hud_paint *paint, hud_rect rect, float radius);

/* Adds a rounded rectangle given in logical units. Each edge is snapped to the
   nearest whole pixel on its own, so boxes that touch still touch. The radius
   is limited to half the shorter side. Nothing is added for an empty
   rectangle or a fully transparent color. Every item is left out if it is
   wholly outside the rectangle of its clip. */
void paint_box(hud_paint *paint, hud_rect rect, float radius, uint32_t color);

/* Adds the shadow of a surface whose outline is the rounded rectangle, given
   in logical units and snapped as paint_box snaps it: the outline moved by
   (x, y), blurred with a gaussian of standard deviation sigma, in the color.
   It shows outside the outline, or inside it if inside is true. Nothing is
   added for an empty outline or a fully transparent color, nor if what the
   shadow can reach is wholly outside its clip's rectangle. */
void paint_shadow(hud_paint *paint, hud_rect rect, float radius, float x, float y, float sigma, uint32_t color,
                  bool inside);

/* Adds a line: a rectangle snapped as paint_box snaps it, but at least one
   pixel on each side, so that it shows at any scale. Nothing is added for an
   empty rectangle or a fully transparent color. */
void paint_line(hud_paint *paint, hud_rect rect, uint32_t color);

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

/* The clips so far, which the list's items name. Valid until the next call
   that changes them. */
const hud_clip *paint_clips(const hud_paint *paint, size_t *count);

#endif
