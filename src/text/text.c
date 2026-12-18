#include "text.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* FreeType and HarfBuzz are private to this file. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include <hb.h>

/* From font.c. */
extern const unsigned char text_inter[];
extern const unsigned char text_inter_end[];
extern const unsigned char text_mono[];
extern const unsigned char text_mono_end[];

enum { FONTS = TEXT_MONO + 1 };

enum {
    /* The atlas is square, one byte per pixel: 1 MiB. */
    ATLAS_SIZE = 1024,
    /* Glyphs wider or taller than this are not drawn, so that a few large
       glyphs cannot fill the atlas. */
    MAX_GLYPH = 256,
    /* Horizontal positions per pixel at which glyphs are drawn. A quarter
       pixel is too small an error to see, and keeps the number of copies of
       each glyph small. Vertical positions are whole pixels. */
    SUBPIXELS = 4,
    /* The glyph cache is an open hash table kept at most half full. */
    CACHE_SLOTS = 8192,
    MAX_CACHED = CACHE_SLOTS / 2
};

/* Glyphs further than this from the origin are not placed, so that positions
   fit in an int. */
#define MAX_POSITION 16777216.0

/* Text larger than this draws nothing, since almost every glyph is then larger
   than MAX_GLYPH. Keeps the scale in cached_glyph well within 32 bits. */
#define MAX_PIXELS_PER_EM 1024.0

/* A glyph drawn at one size and subpixel position. A width of 0 means there is
   nothing to draw. */
typedef struct {
    uint32_t key_glyph;  /* glyph index plus 1; 0 marks a free slot */
    int32_t key_font;    /* a text_font */
    int32_t key_scale;   /* from font units to 26.6 pixels, in 16.16 */
    int32_t key_subpixel;
    int32_t left, top;   /* from the pen position to the top-left, y up */
    int32_t atlas_x, atlas_y, width, height;
} cached_glyph;

/* One of the embedded fonts, as FreeType and HarfBuzz read it. */
typedef struct {
    FT_Face face;
    hb_font_t *font;
    double units_per_em;
    hb_font_extents_t extents;
} font_face;

struct text_engine {
    FT_Library library;
    font_face fonts[FONTS];
    hb_buffer_t *buffer;

    uint8_t *atlas;
    int shelf_x, shelf_y, shelf_height; /* the row being filled */
    cached_glyph *cache;
    size_t cached;

    text_glyph *glyphs;
    size_t glyph_capacity;
};

static void fail(void)
{
    fputs("hud: out of memory\n", stderr);
    exit(1);
}

static void open_font(text_engine *engine, font_face *font, const unsigned char *data, const unsigned char *end)
{
    size_t size = (size_t)(end - data);
    if (FT_New_Memory_Face(engine->library, data, (FT_Long)size, 0, &font->face))
        fail();

    hb_blob_t *blob = hb_blob_create((const char *)data, (unsigned)size, HB_MEMORY_MODE_READONLY, NULL, NULL);
    hb_face_t *face = hb_face_create(blob, 0);
    font->font = hb_font_create(face);
    hb_face_destroy(face);
    hb_blob_destroy(blob);

    /* Positions come back in font units, so that they do not depend on any
       size and are exact. */
    int units = font->face->units_per_EM;
    hb_font_set_scale(font->font, units, units);
    font->units_per_em = units;
    hb_font_get_h_extents(font->font, &font->extents);
}

text_engine *text_new(void)
{
    text_engine *engine = hud_realloc(NULL, 1, sizeof *engine);
    memset(engine, 0, sizeof *engine);

    if (FT_Init_FreeType(&engine->library))
        fail();
    open_font(engine, &engine->fonts[TEXT_SANS], text_inter, text_inter_end);
    open_font(engine, &engine->fonts[TEXT_MONO], text_mono, text_mono_end);
    engine->buffer = hb_buffer_create();
    if (!hb_buffer_allocation_successful(engine->buffer))
        fail();

    engine->atlas = hud_realloc(NULL, ATLAS_SIZE, ATLAS_SIZE);
    engine->cache = hud_realloc(NULL, CACHE_SLOTS, sizeof *engine->cache);
    text_clear_atlas(engine);
    return engine;
}

void text_free(text_engine *engine)
{
    if (!engine)
        return;
    hb_buffer_destroy(engine->buffer);
    for (int i = 0; i < FONTS; i++) {
        hb_font_destroy(engine->fonts[i].font);
        FT_Done_Face(engine->fonts[i].face);
    }
    FT_Done_FreeType(engine->library);
    free(engine->atlas);
    free(engine->cache);
    free(engine->glyphs);
    free(engine);
}

static bool valid_size(float size)
{
    return size > 0 && size <= (float)HUD_MAX_SIZE;
}

/* Code ligatures, such as "!=" and "->" as one sign, are off in the
   fixed-width font, so the text reads as typed. */
static const hb_feature_t mono_features[] = {
    {HB_TAG('l', 'i', 'g', 'a'), 0, HB_FEATURE_GLOBAL_START, HB_FEATURE_GLOBAL_END},
    {HB_TAG('c', 'a', 'l', 't'), 0, HB_FEATURE_GLOBAL_START, HB_FEATURE_GLOBAL_END},
};

/* Shapes the string into engine->buffer. Returns the number of glyphs. */
static unsigned shape(text_engine *engine, hud_str string, text_font font)
{
    hb_buffer_t *buffer = engine->buffer;
    hb_buffer_clear_contents(buffer);
    hb_buffer_set_flags(buffer, HB_BUFFER_FLAG_BOT | HB_BUFFER_FLAG_EOT);
    int len = string.len > INT_MAX ? INT_MAX : (int)string.len;
    hb_buffer_add_utf8(buffer, string.data, len, 0, len);

    unsigned count;
    hb_glyph_info_t *info = hb_buffer_get_glyph_infos(buffer, &count);
    for (unsigned i = 0; i < count; i++) {
        hb_codepoint_t c = info[i].codepoint;
        if (c < 0x20 || (c >= 0x7F && c < 0xA0))
            info[i].codepoint = ' ';
    }

    hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
    hb_buffer_guess_segment_properties(buffer);
    if (font == TEXT_MONO)
        hb_shape(engine->fonts[font].font, buffer, mono_features, sizeof mono_features / sizeof *mono_features);
    else
        hb_shape(engine->fonts[font].font, buffer, NULL, 0);
    if (!hb_buffer_allocation_successful(buffer))
        return 0;
    return hb_buffer_get_length(buffer);
}

text_metrics text_measure(text_engine *engine, hud_str string, text_font font, float size)
{
    text_metrics metrics = {0};
    if (!valid_size(size))
        return metrics;

    double per_unit = size / engine->fonts[font].units_per_em;
    const hb_font_extents_t *extents = &engine->fonts[font].extents;
    metrics.ascent = (float)(extents->ascender * per_unit);
    metrics.descent = (float)(-extents->descender * per_unit);
    metrics.line_height =
        (float)((extents->ascender - extents->descender + extents->line_gap) * per_unit);

    unsigned count = shape(engine, string, font);
    hb_glyph_position_t *position = hb_buffer_get_glyph_positions(engine->buffer, NULL);
    int64_t advance = 0;
    for (unsigned i = 0; i < count; i++)
        advance += position[i].x_advance;
    metrics.width = (float)((double)advance * per_unit);
    return metrics;
}

/* Finds room for a w by h glyph, leaving a pixel between glyphs. Rows are
   filled left to right, and each is as tall as its tallest glyph. */
static bool allocate(text_engine *engine, int w, int h, int *x, int *y)
{
    if (engine->shelf_x + w > ATLAS_SIZE) {
        engine->shelf_y += engine->shelf_height + 1;
        engine->shelf_x = 0;
        engine->shelf_height = 0;
    }
    if (engine->shelf_y + h > ATLAS_SIZE)
        return false;
    *x = engine->shelf_x;
    *y = engine->shelf_y;
    engine->shelf_x += w + 1;
    if (h > engine->shelf_height)
        engine->shelf_height = h;
    return true;
}

static FT_Pos floor_pixel(FT_Pos v)
{
    return v >= 0 ? v / 64 : -((-v + 63) / 64);
}

static FT_Pos ceil_pixel(FT_Pos v)
{
    return -floor_pixel(-v);
}

/* Draws the glyph into the atlas. Returns false if it does not fit. */
static bool draw(text_engine *engine, cached_glyph *glyph)
{
    FT_Face face = engine->fonts[glyph->key_font].face;
    if (FT_Load_Glyph(face, glyph->key_glyph - 1, FT_LOAD_NO_SCALE) ||
        face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
        return true;

    /* Scaled from font units to 26.6 pixels, then moved to its subpixel
       position. All of this is integer arithmetic in FreeType. */
    FT_Outline *outline = &face->glyph->outline;
    FT_Matrix matrix = {glyph->key_scale, 0, 0, glyph->key_scale};
    FT_Outline_Transform(outline, &matrix);
    FT_Outline_Translate(outline, glyph->key_subpixel * 64 / SUBPIXELS, 0);

    FT_BBox box;
    FT_Outline_Get_CBox(outline, &box);
    FT_Pos left = floor_pixel(box.xMin), bottom = floor_pixel(box.yMin);
    FT_Pos w = ceil_pixel(box.xMax) - left, h = ceil_pixel(box.yMax) - bottom;
    if (w <= 0 || h <= 0 || w > MAX_GLYPH || h > MAX_GLYPH)
        return true;

    int x, y;
    if (!allocate(engine, (int)w, (int)h, &x, &y))
        return false;
    glyph->left = (int32_t)left;
    glyph->top = (int32_t)(bottom + h);
    glyph->atlas_x = x;
    glyph->atlas_y = y;
    glyph->width = (int32_t)w;
    glyph->height = (int32_t)h;

    /* A positive pitch puts the first row at the top. The rasteriser writes
       only within the bitmap, onto pixels that are still 0. */
    FT_Outline_Translate(outline, -left * 64, -bottom * 64);
    FT_Bitmap bitmap = {0};
    bitmap.rows = (unsigned)h;
    bitmap.width = (unsigned)w;
    bitmap.pitch = ATLAS_SIZE;
    bitmap.buffer = engine->atlas + (size_t)y * ATLAS_SIZE + (size_t)x;
    bitmap.num_grays = 256;
    bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
    FT_Outline_Get_Bitmap(engine->library, outline, &bitmap);
    return true;
}

/* Finds the glyph in the cache, drawing it if it is new. NULL if the atlas or
   the cache is full. */
static const cached_glyph *find(text_engine *engine, text_font font, uint32_t index, int32_t scale,
                                int32_t subpixel)
{
    uint32_t hash = (index * 0x9E3779B1u) ^ ((uint32_t)scale * 0x85EBCA77u) ^ (uint32_t)subpixel ^
                    ((uint32_t)font * 0xC2B2AE3Du);
    for (uint32_t i = hash;; i++) {
        cached_glyph *glyph = &engine->cache[i & (CACHE_SLOTS - 1)];
        if (glyph->key_glyph == 0) {
            if (engine->cached == MAX_CACHED)
                return NULL;
            *glyph = (cached_glyph){.key_glyph = index + 1, .key_font = (int32_t)font, .key_scale = scale,
                                    .key_subpixel = subpixel};
            if (!draw(engine, glyph)) {
                glyph->key_glyph = 0;
                return NULL;
            }
            engine->cached++;
            return glyph;
        }
        if (glyph->key_glyph == index + 1 && glyph->key_font == (int32_t)font && glyph->key_scale == scale &&
            glyph->key_subpixel == subpixel)
            return glyph;
    }
}

bool text_place(text_engine *engine, hud_str string, text_font font, float size, float scale,
                const text_glyph **glyphs, size_t *count)
{
    *glyphs = engine->glyphs;
    *count = 0;
    double pixels_per_em = (double)size * scale;
    if (!valid_size(size) || !(scale > 0) || pixels_per_em > MAX_PIXELS_PER_EM)
        return true;

    unsigned length = shape(engine, string, font);
    if (length > engine->glyph_capacity) {
        engine->glyphs = hud_realloc(engine->glyphs, length, sizeof *engine->glyphs);
        engine->glyph_capacity = length;
        *glyphs = engine->glyphs;
    }
    hb_glyph_info_t *info = hb_buffer_get_glyph_infos(engine->buffer, NULL);
    hb_glyph_position_t *position = hb_buffer_get_glyph_positions(engine->buffer, NULL);

    /* Positions are worked out in logical units, as text_measure does, then
       scaled, so that both agree. */
    double units_per_em = engine->fonts[font].units_per_em;
    double per_unit = size / units_per_em;
    int32_t key_scale = (int32_t)lround(pixels_per_em * 64 * 65536 / units_per_em);
    bool complete = true;
    int64_t pen = 0;
    for (unsigned i = 0; i < length; i++) {
        double x = (double)(pen + position[i].x_offset) * per_unit * scale;
        double y = position[i].y_offset * per_unit * scale;
        pen += position[i].x_advance;
        if (fabs(x) > MAX_POSITION || fabs(y) > MAX_POSITION)
            break;

        double whole = floor(x);
        int subpixel = (int)lround((x - whole) * (double)SUBPIXELS);
        int pixel_x = (int)whole;
        if (subpixel == SUBPIXELS) {
            pixel_x++;
            subpixel = 0;
        }

        const cached_glyph *glyph = find(engine, font, info[i].codepoint, key_scale, subpixel);
        if (!glyph) {
            complete = false;
            continue;
        }
        if (glyph->width == 0)
            continue;
        engine->glyphs[(*count)++] = (text_glyph){
            .x = pixel_x + glyph->left,
            .y = -glyph->top - (int)lround(y),
            .atlas_x = glyph->atlas_x,
            .atlas_y = glyph->atlas_y,
            .width = glyph->width,
            .height = glyph->height,
        };
    }
    return complete;
}

text_atlas text_get_atlas(const text_engine *engine)
{
    return (text_atlas){engine->atlas, ATLAS_SIZE, ATLAS_SIZE};
}

void text_clear_atlas(text_engine *engine)
{
    memset(engine->atlas, 0, (size_t)ATLAS_SIZE * ATLAS_SIZE);
    memset(engine->cache, 0, CACHE_SLOTS * sizeof *engine->cache);
    engine->cached = 0;
    engine->shelf_x = 0;
    engine->shelf_y = 0;
    engine->shelf_height = 0;
}
