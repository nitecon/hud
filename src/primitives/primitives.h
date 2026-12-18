/* primitives: the public description of its types, for validating what the
   host sends, and the drawing that layouts and widgets do through it. */
#ifndef HUD_PRIMITIVES_H
#define HUD_PRIMITIVES_H

#include "base.h"

struct hud_store;
struct hud_style;
struct hud_paint;
struct text_engine;
struct image_library;

/* The color of text where no node or style gives one. */
#define PRIMITIVES_TEXT_COLOR 0x111827FFu

/* Finds a type of this module by name. NULL for a name the module does not own. */
const hud_type *primitives_type(hud_str name);

/* Finds a type of this module by ID. NULL for an ID the module does not own. */
const hud_type *primitives_type_by_id(uint16_t id);

/* Every value this module draws or measures with that a style can give is
   asked of style; type is the node's own type. */

/* The size of the node's own content, in logical units, such as the width and
   line height of the text of a text or heading node, and line by line for a
   divider, which a row or column stretches across. An image has its own
   size, or with only its width or height set, that side and the other from
   its proportions. 0 by 0 for nodes without any, as an image that is not
   loaded. */
void primitives_measure(const struct hud_store *store, const struct hud_style *style, struct text_engine *engine,
                        struct image_library *images, hud_handle node, float line, float *width, float *height);

/* Draws one node of this module at its place. Its children are separate nodes
   and are not drawn here. A node the module does not own draws nothing.
   Text, headings and built-in icons, whose names start with "hud.", are
   drawn in the placed color, and other images only in a color of their own.
   Returns false if the text atlas is full, as paint_text does. */
bool primitives_draw(const struct hud_store *store, const struct hud_style *style, struct hud_paint *paint,
                     struct text_engine *engine, struct image_library *images, hud_placed placed);

/* Draws what every surface shares: the node's background, with the placed
   radius, its shadow, and its border, a band of its width along the inside
   of its outline, over the background, that takes no space. No background
   or border is drawn without one.

   A raised surface, with an elevation above 0, casts its shadow outside its
   outline, beneath the background. A sunken one, below 0, has it inside,
   over the background and beneath whatever is drawn next. The standard
   shadow follows from the elevation, with one light above the window, and
   the node's shadow replaces it, for any elevation. */
void primitives_draw_box(const struct hud_store *store, const struct hud_style *style, const hud_type *type,
                         struct hud_paint *paint, hud_placed placed);

/* As primitives_draw_box, for a node that cuts what is in it at its outline,
   at the elevation given in place of its own: cuts what is drawn next for
   the node and its descendants to its rectangle and radius, and draws its
   background and border within that, beneath what is in it. A shadow
   outside is drawn before the cut, so only what the node is in cuts it. */
void primitives_draw_cutting_box(const struct hud_store *store, const struct hud_style *style,
                                 const hud_type *type, struct hud_paint *paint, hud_placed placed, float elevation);

/* Cuts what is drawn next for the node and its descendants to its rectangle
   and radius, as primitives_draw_cutting_box does, for a node that draws
   its own background. With an elevation above 0, it first casts the
   standard shadow of that elevation, unless the node has a shadow of its
   own, which it draws itself. */
void primitives_draw_cut(const struct hud_store *store, const struct hud_style *style, const hud_type *type,
                         struct hud_paint *paint, hud_placed placed, float elevation);

/* Fades what is drawn next for the node being painted, and for the nodes
   after it up to end, as one picture, as paint_fade does. */
void primitives_draw_fade(struct hud_paint *paint, float opacity, size_t end);

/* Draws a divider line filling the rectangle, in the color the styles give
   dividers, or the default. */
void primitives_draw_line(const struct hud_style *style, struct hud_paint *paint, hud_rect rect);

/* Draws the highlight of a section's handle, hovered or dragged, over the
   line given without thickness: 3 units thick, centred on it, in the accent
   color. It is cut as node `index` of the placed list is, from
   layout_arrange. */
void primitives_draw_highlight(struct hud_paint *paint, const hud_placed *placed, size_t index, hud_rect line);

/* Draws where a drop between children would land, over the line given
   without thickness: 2 units thick, centred on it, in the accent color of
   primitives_draw_highlight, cut as node `index` of the placed list is. */
void primitives_draw_drop_line(struct hud_paint *paint, const hud_placed *placed, size_t index, hud_rect line);

/* Marks node `index` of the placed list as the target of a drop: an outline
   2 units wide along the inside of its rectangle, with its radius, in the
   accent color, cut as the node is. */
void primitives_draw_drop_target(struct hud_paint *paint, const hud_placed *placed, size_t index);

/* Draws the ring of the keyboard focus (architecture 8.3) around node
   `around` of the placed list: 2 units wide, 1 unit outside its rectangle,
   following its radius, in the color of primitives_draw_highlight, cut as
   node `index`, which has the focus, is. */
void primitives_draw_focus_ring(struct hud_paint *paint, const hud_placed *placed, size_t index, size_t around);

/* Draws the thumb of a scroll's bar (architecture 7.10) filling the
   rectangle, with fully rounded ends, in the placed color of node `index`
   of the placed list at 40% of its alpha, or 70% if strong, while the bar
   is hovered or pressed. It is cut as that node is. */
void primitives_draw_thumb(struct hud_paint *paint, const hud_placed *placed, size_t index, hud_rect rect,
                           bool strong);

/* Draws the label of a drag, below and right of the pointer at x, y: the
   text in a small raised box. Returns false if the text atlas is full, as
   paint_text does. */
bool primitives_draw_drag_label(struct hud_paint *paint, struct text_engine *engine, float x, float y, hud_str text);

/* Draws the rectangle filled with the color, each edge on the nearest whole
   pixel: a highlight, or a stroke of a symbol. */
void primitives_draw_rect(struct hud_paint *paint, hud_rect rect, uint32_t color);

/* The width and line height of one line of text at the size and in the
   font of a text node that sets neither. */
void primitives_measure_text(struct text_engine *engine, hud_str text, float *width, float *height);

/* Draws one line of text as primitives_measure_text measures it, from the
   left of the rectangle, as a text node does. Returns false if the text
   atlas is full, as paint_text does. */
bool primitives_draw_text(struct hud_paint *paint, struct text_engine *engine, hud_rect rect, hud_str text,
                          uint32_t color);

/* Draws the image of this name as an image node without a color of its
   own does: a built-in icon in the color, and another in its own colors,
   as large as fits the rectangle. */
void primitives_draw_icon(struct hud_paint *paint, struct image_library *images, hud_rect rect, hud_str name,
                          uint32_t color);

/* Draws one line of text centred in the rectangle, as a symbol. Returns false
   if the text atlas is full, as paint_text does. */
bool primitives_draw_centred_text(struct hud_paint *paint, struct text_engine *engine, hud_rect rect, hud_str text,
                                  float size, uint32_t color);

#endif
