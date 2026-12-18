/* text: turns text and fonts into positioned glyphs.

   Text is one line of UTF-8, set left to right in one of the embedded fonts
   and shaped with HarfBuzz, so kerning, ligatures and combining marks work.
   A character the font lacks draws the font's missing-glyph box.
   Invalid UTF-8 draws the replacement character, U+FFFD. Control characters,
   including newlines and tabs, are set as spaces.

   Sizes are in logical units (architecture 8.1): the font size, in units per
   em, must be greater than 0 and at most HUD_MAX_SIZE; other sizes measure and
   draw nothing. Widths are not rounded or hinted, so they do not depend on the
   display scale.

   An engine is used by one thread at a time. */
#ifndef HUD_TEXT_H
#define HUD_TEXT_H

#include "base.h"

typedef struct text_engine text_engine;

/* The embedded fonts: Inter Regular, and JetBrains Mono Regular, fixed-width,
   for code. Its code ligatures are off, so each character keeps its own
   cell, the same width for all. */
typedef enum { TEXT_SANS, TEXT_MONO } text_font;

/* Exits if memory runs out, like hud_realloc. */
text_engine *text_new(void);
void text_free(text_engine *engine); /* NULL is allowed */

/* In logical units. The ascent is above the baseline and the descent below
   it, both positive. The line height includes the font's line gap. */
typedef struct {
    float width;
    float ascent;
    float descent;
    float line_height;
} text_metrics;

text_metrics text_measure(text_engine *engine, hud_str string, text_font font, float size);

/* A glyph to draw, in device pixels. Its top-left corner is (x, y) from the
   origin, the left end of the baseline, with y pointing down. Its coverage is
   the rectangle of the same size at (atlas_x, atlas_y) in the atlas. Put the
   origin on a whole device pixel. */
typedef struct {
    int x, y;
    int atlas_x, atlas_y;
    int width, height;
} text_glyph;

/* Places text at a display scale greater than 0, giving the glyphs to draw in
   *glyphs and their number in *count. The list is valid until the next call
   to text_place. Glyphs with nothing to draw, such as spaces, are left out,
   and so are glyphs too large for the atlas, so text above about 200 device
   pixels per em may draw only in part or not at all.

   Returns false if the atlas is full. The glyphs that did not fit are left out
   and the rest are valid. Clear the atlas and place everything again. */
bool text_place(text_engine *engine, hud_str string, text_font font, float size, float scale,
                const text_glyph **glyphs, size_t *count);

/* The atlas: 8-bit coverage, one byte per pixel, in rows of width bytes from
   the top. The pointer stays the same for the life of the engine.

   Glyphs are added only to unused parts of the atlas, so a rectangle given by
   text_place keeps its pixels until text_clear_atlas or text_free. */
typedef struct {
    const uint8_t *pixels;
    int width, height;
} text_atlas;

text_atlas text_get_atlas(const text_engine *engine);

/* Empties the atlas. Every rectangle given before is then invalid, so drop
   anything drawn from them and place all text again. A frame whose text does
   not fit even in an empty atlas draws what fits. */
void text_clear_atlas(text_engine *engine);

#endif
