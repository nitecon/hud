#include "primitives.h"
#include "primitives_types.h"
#include "image.h"
#include "paint.h"
#include "store.h"
#include "style.h"
#include "text.h"

#include <string.h>

static const hud_type *const types[] = {
    &primitives_box_type,
    &primitives_text_type,
    &primitives_heading_type,
    &primitives_divider_type,
    &primitives_image_type,
};

/* Defaults, where no style gives a value. A line is translucent, so it
   shows on white and on light grey. */
#define TEXT_SIZE 14
#define HEADING_SIZE 20
#define LINE_COLOR 0x00000026u
#define HIGHLIGHT 3
#define HIGHLIGHT_COLOR 0x2563EBCCu
/* How much of its color's alpha a scroll's thumb shows, and while its bar is
   hovered or pressed. */
#define THUMB_ALPHA 0.4f
#define THUMB_STRONG_ALPHA 0.7f
/* A drop target's outline, and the line where a drop between children lands. */
#define DROP_MARK 2
/* The focus ring's width, and how far outside the node it starts. */
#define FOCUS_RING 2
#define FOCUS_GAP 1
/* A drag's label: a raised box below and right of the pointer. */
#define LABEL_AT_X 12
#define LABEL_AT_Y 20
#define LABEL_PADDING_X 10
#define LABEL_PADDING_Y 6
#define LABEL_RADIUS 6
#define LABEL_ELEVATION 8
#define LABEL_BACKGROUND 0xFFFFFFFFu

const hud_type *primitives_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *primitives_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

static hud_str text_of(const hud_store *store, hud_handle node)
{
    const hud_value *text = store_get(store, node, HUD_KEY_TEXT);
    return text && text->type == HUD_VALUE_STRING ? text->as.string : HUD_STR("");
}

static double number(const hud_store *store, hud_handle node, uint16_t key, double fallback)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_NUMBER ? value->as.number : fallback;
}

/* A styled value of the node, a number, or the fallback. */
static double styled(const hud_store *store, const hud_style *style, const hud_type *type, hud_handle node,
                     uint16_t key, double fallback)
{
    hud_value value = style_get(style, store, type, node, key);
    return value.type == HUD_VALUE_NUMBER ? value.as.number : fallback;
}

/* The text size of a text or heading node, and 0 for any other. */
static float text_size(const hud_store *store, const hud_style *style, hud_handle node)
{
    uint16_t type = store_type(store, node);
    if (type == primitives_text_type.id)
        return (float)styled(store, style, &primitives_text_type, node, HUD_KEY_SIZE, TEXT_SIZE);
    if (type == primitives_heading_type.id)
        return (float)styled(store, style, &primitives_heading_type, node, HUD_KEY_SIZE, HEADING_SIZE);
    return 0;
}

/* The font of a text or heading node, kept as its text_font. */
static text_font font_of(const hud_store *store, const hud_style *style, hud_handle node)
{
    const hud_type *type = primitives_type_by_id(store_type(store, node));
    return styled(store, style, type, node, HUD_KEY_FONT, TEXT_SANS) == (double)TEXT_MONO ? TEXT_MONO : TEXT_SANS;
}

static hud_str image_of(const hud_store *store, hud_handle node)
{
    const hud_value *image = store_get(store, node, HUD_KEY_IMAGE);
    return image && image->type == HUD_VALUE_STRING ? image->as.string : HUD_STR("");
}

/* An image's own size, or with only one side set, the other from its proportions. */
static void measure_image(const hud_store *store, image_library *images, hud_handle node, float *width,
                          float *height)
{
    float own_width, own_height;
    if (!image_size(images, image_of(store, node), &own_width, &own_height))
        return;
    double set_width = number(store, node, HUD_KEY_WIDTH, -1), set_height = number(store, node, HUD_KEY_HEIGHT, -1);
    *width = own_width;
    *height = own_height;
    if (set_width >= 0 && set_height < 0) {
        *width = (float)set_width;
        *height = (float)(set_width * own_height / own_width);
    } else if (set_height >= 0 && set_width < 0) {
        *width = (float)(set_height * own_width / own_height);
        *height = (float)set_height;
    }
}

/* Whether the image is a built-in icon. */
static bool is_icon(hud_str name)
{
    return name.len >= 4 && memcmp(name.data, "hud.", 4) == 0;
}

void primitives_measure(const hud_store *store, const hud_style *style, text_engine *engine, image_library *images,
                        hud_handle node, float line, float *width, float *height)
{
    *width = *height = 0;
    uint16_t type = store_type(store, node);
    if (type == primitives_divider_type.id) {
        *width = *height = line;
        return;
    }
    if (type == primitives_image_type.id) {
        measure_image(store, images, node, width, height);
        return;
    }
    float size = text_size(store, style, node);
    if (size == 0)
        return;
    text_metrics m = text_measure(engine, text_of(store, node), font_of(store, style, node), size);
    *width = m.width;
    *height = m.line_height;
}

bool primitives_draw(const hud_store *store, const hud_style *style, hud_paint *paint, text_engine *engine,
                     image_library *images, hud_placed placed)
{
    const hud_type *type = primitives_type_by_id(store_type(store, placed.node));
    hud_rect rect = placed.rect;
    if (type == &primitives_image_type) {
        /* A built-in icon takes the color passed to it, like text. */
        hud_str name = image_of(store, placed.node);
        hud_value own = style_get(style, store, type, placed.node, HUD_KEY_COLOR);
        if (own.type == HUD_VALUE_NUMBER && !is_icon(name))
            paint_image(paint, images, rect, name, true, (uint32_t)own.as.number);
        else
            primitives_draw_icon(paint, images, rect, name, placed.color);
        return true;
    }
    if (type == &primitives_box_type || type == &primitives_heading_type)
        primitives_draw_box(store, style, type, paint, placed);
    if (type == &primitives_divider_type)
        paint_line(paint, rect, (uint32_t)styled(store, style, type, placed.node, HUD_KEY_COLOR, LINE_COLOR));
    if (type == &primitives_heading_type) {
        float padding = (float)styled(store, style, type, placed.node, HUD_KEY_PADDING, type->padding);
        rect = (hud_rect){rect.x + padding, rect.y + padding, rect.width - 2 * padding, rect.height - 2 * padding};
    }
    float size = text_size(store, style, placed.node);
    if (size == 0)
        return true;
    return paint_text(paint, engine, rect, text_of(store, placed.node), font_of(store, style, placed.node), size,
                      placed.color);
}

/* A shadow in logical units. blur is twice the gaussian's standard deviation. */
typedef struct {
    float x, y, blur;
    uint32_t color;
} shadow;

/* The standard shadow at an elevation, the one place it is decided. The
   light is above the window, so a shadow falls straight down, further and
   softer the higher a surface is. Sunken surfaces are a little stronger, as
   an inner shadow has less room to show. */
static shadow standard_shadow(float elevation)
{
    float e = elevation < 0 ? -elevation : elevation;
    float strength = elevation < 0 ? 0.32f + 0.01f * e : 0.2f + 0.005f * e;
    if (e == 0)
        return (shadow){0, 0, 0, 0};
    return (shadow){0, e / 2, e, (uint32_t)(strength * 255 + 0.5f)};
}

/* What a surface draws: its node and type, and the style that gives its values. */
typedef struct {
    const hud_store *store;
    const hud_style *style;
    const hud_type *type;
    hud_placed placed;
} surface;

static hud_value value_of(surface it, uint16_t key)
{
    return style_get(it.style, it.store, it.type, it.placed.node, key);
}

static float number_of(surface it, uint16_t key, float fallback)
{
    hud_value value = value_of(it, key);
    return value.type == HUD_VALUE_NUMBER ? (float)value.as.number : fallback;
}

/* Draws the node's shadow if it falls on this side of its outline: inside
   for a sunken surface, and outside otherwise. */
static void draw_shadow(surface it, hud_paint *paint, float elevation, bool inside)
{
    if ((elevation < 0) != inside)
        return;
    hud_value color = value_of(it, HUD_KEY_SHADOW);
    bool custom = color.type == HUD_VALUE_NUMBER;
    if (elevation == 0 && !custom)
        return;
    shadow s = standard_shadow(elevation);
    if (custom)
        s = (shadow){number_of(it, HUD_KEY_SHADOW_X, 0), number_of(it, HUD_KEY_SHADOW_Y, 0),
                     number_of(it, HUD_KEY_SHADOW_BLUR, 0), (uint32_t)color.as.number};
    paint_shadow(paint, it.placed.rect, it.placed.radius, s.x, s.y, s.blur / 2, s.color, inside);
}

static void draw_background(surface it, hud_paint *paint, float radius)
{
    hud_value background = value_of(it, HUD_KEY_BACKGROUND);
    if (background.type == HUD_VALUE_NUMBER)
        paint_box(paint, it.placed.rect, radius, (uint32_t)background.as.number);
}

/* A border is drawn inside the outline, so it takes no space. */
static void draw_border(surface it, hud_paint *paint)
{
    hud_value color = value_of(it, HUD_KEY_BORDER);
    float width = number_of(it, HUD_KEY_BORDER_WIDTH, 0);
    if (color.type == HUD_VALUE_NUMBER && width > 0)
        paint_outline(paint, it.placed.rect, it.placed.radius, width, (uint32_t)color.as.number);
}

void primitives_draw_box(const hud_store *store, const hud_style *style, const hud_type *type, hud_paint *paint,
                         hud_placed placed)
{
    surface it = {store, style, type, placed};
    float elevation = number_of(it, HUD_KEY_ELEVATION, 0);
    draw_shadow(it, paint, elevation, false);
    draw_background(it, paint, placed.radius);
    draw_shadow(it, paint, elevation, true);
    draw_border(it, paint);
}

void primitives_draw_cutting_box(const hud_store *store, const hud_style *style, const hud_type *type,
                                 hud_paint *paint, hud_placed placed, float elevation)
{
    surface it = {store, style, type, placed};
    draw_shadow(it, paint, elevation, false);
    paint_cut(paint, placed.rect, placed.radius);
    draw_background(it, paint, 0);
    draw_shadow(it, paint, elevation, true);
    draw_border(it, paint);
}

void primitives_draw_cut(const hud_store *store, const hud_style *style, const hud_type *type, hud_paint *paint,
                         hud_placed placed, float elevation)
{
    surface it = {store, style, type, placed};
    if (elevation > 0 && value_of(it, HUD_KEY_SHADOW).type == HUD_VALUE_NONE)
        draw_shadow(it, paint, elevation, false);
    paint_cut(paint, placed.rect, placed.radius);
}

void primitives_draw_fade(hud_paint *paint, float opacity, size_t end)
{
    paint_fade(paint, opacity, end);
}

void primitives_draw_line(const hud_style *style, hud_paint *paint, hud_rect rect)
{
    paint_line(paint, rect,
               (uint32_t)styled(NULL, style, &primitives_divider_type, HUD_NO_HANDLE, HUD_KEY_COLOR, LINE_COLOR));
}

/* Draws a line of the accent color, thick, centred on the line given
   without thickness, cut as node `index` of the placed list is. */
static void draw_accent_line(hud_paint *paint, const hud_placed *placed, size_t index, hud_rect line, float thick)
{
    float half = thick / 2;
    hud_rect r = line.width < line.height ? (hud_rect){line.x - half, line.y, thick, line.height}
                                          : (hud_rect){line.x, line.y - half, line.width, thick};
    paint_node(paint, placed, index);
    paint_box(paint, r, 0, HIGHLIGHT_COLOR);
}

void primitives_draw_highlight(hud_paint *paint, const hud_placed *placed, size_t index, hud_rect line)
{
    draw_accent_line(paint, placed, index, line, HIGHLIGHT);
}

void primitives_draw_drop_line(hud_paint *paint, const hud_placed *placed, size_t index, hud_rect line)
{
    draw_accent_line(paint, placed, index, line, DROP_MARK);
}

void primitives_draw_drop_target(hud_paint *paint, const hud_placed *placed, size_t index)
{
    paint_node(paint, placed, index);
    paint_outline(paint, placed[index].rect, placed[index].radius, DROP_MARK, HIGHLIGHT_COLOR);
}

void primitives_draw_focus_ring(hud_paint *paint, const hud_placed *placed, size_t index, size_t around)
{
    hud_rect r = placed[around].rect;
    float out = FOCUS_GAP + FOCUS_RING;
    paint_node(paint, placed, index);
    paint_outline(paint, (hud_rect){r.x - out, r.y - out, r.width + 2 * out, r.height + 2 * out},
                  placed[around].radius + out, FOCUS_RING, HIGHLIGHT_COLOR);
}

void primitives_draw_thumb(hud_paint *paint, const hud_placed *placed, size_t index, hud_rect rect, bool strong)
{
    uint32_t color = placed[index].color;
    uint32_t alpha = (uint32_t)((float)(color & 0xFF) * (strong ? THUMB_STRONG_ALPHA : THUMB_ALPHA) + 0.5f);
    float radius = (rect.width < rect.height ? rect.width : rect.height) / 2;
    paint_node(paint, placed, index);
    paint_box(paint, rect, radius, (color & 0xFFFFFF00u) | alpha);
}

bool primitives_draw_drag_label(hud_paint *paint, text_engine *engine, float x, float y, hud_str text)
{
    text_metrics m = text_measure(engine, text, TEXT_SANS, TEXT_SIZE);
    hud_rect r = {x + LABEL_AT_X, y + LABEL_AT_Y, m.width + 2 * LABEL_PADDING_X, m.line_height + 2 * LABEL_PADDING_Y};
    shadow s = standard_shadow(LABEL_ELEVATION);
    paint_shadow(paint, r, LABEL_RADIUS, s.x, s.y, s.blur / 2, s.color, false);
    paint_box(paint, r, LABEL_RADIUS, LABEL_BACKGROUND);
    return paint_text(paint, engine,
                      (hud_rect){r.x + LABEL_PADDING_X, r.y + LABEL_PADDING_Y, m.width, m.line_height}, text,
                      TEXT_SANS, TEXT_SIZE, PRIMITIVES_TEXT_COLOR);
}

void primitives_draw_rect(hud_paint *paint, hud_rect rect, uint32_t color)
{
    paint_box(paint, rect, 0, color);
}

void primitives_measure_text(text_engine *engine, hud_str text, float *width, float *height)
{
    text_metrics m = text_measure(engine, text, TEXT_SANS, TEXT_SIZE);
    *width = m.width;
    *height = m.line_height;
}

bool primitives_draw_text(hud_paint *paint, text_engine *engine, hud_rect rect, hud_str text, uint32_t color)
{
    return paint_text(paint, engine, rect, text, TEXT_SANS, TEXT_SIZE, color);
}

void primitives_draw_icon(hud_paint *paint, image_library *images, hud_rect rect, hud_str name, uint32_t color)
{
    paint_image(paint, images, rect, name, is_icon(name), is_icon(name) ? color : 0);
}

bool primitives_draw_centred_text(hud_paint *paint, text_engine *engine, hud_rect rect, hud_str text, float size,
                                  uint32_t color)
{
    float width = text_measure(engine, text, TEXT_SANS, size).width;
    return paint_text(paint, engine, (hud_rect){rect.x + (rect.width - width) / 2, rect.y, width, rect.height}, text,
                      TEXT_SANS, size, color);
}
