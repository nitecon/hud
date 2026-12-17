#include "primitives.h"
#include "primitives_types.h"
#include "image.h"
#include "paint.h"
#include "store.h"
#include "text.h"

static const hud_type *const types[] = {
    &primitives_box_type,
    &primitives_text_type,
    &primitives_heading_type,
    &primitives_divider_type,
    &primitives_image_type,
};

/* Defaults. A line is translucent, so it shows on white and on light grey. */
#define TEXT_SIZE 14
#define HEADING_SIZE 20
#define LINE_COLOR 0x00000026u
#define HIGHLIGHT 3
#define HIGHLIGHT_COLOR 0x2563EBCCu
/* A drop target's outline, and the line where a drop between children lands. */
#define DROP_MARK 2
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

/* The text size of a text or heading node, and 0 for any other. */
static float text_size(const hud_store *store, hud_handle node)
{
    uint16_t type = store_type(store, node);
    if (type == primitives_text_type.id)
        return (float)number(store, node, HUD_KEY_SIZE, TEXT_SIZE);
    if (type == primitives_heading_type.id)
        return (float)number(store, node, HUD_KEY_SIZE, HEADING_SIZE);
    return 0;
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

void primitives_measure(const hud_store *store, text_engine *engine, image_library *images, hud_handle node,
                        float line, float *width, float *height)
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
    float size = text_size(store, node);
    if (size == 0)
        return;
    text_metrics m = text_measure(engine, text_of(store, node), size);
    *width = m.width;
    *height = m.line_height;
}

bool primitives_draw(const hud_store *store, hud_paint *paint, text_engine *engine, image_library *images,
                     hud_placed placed)
{
    uint16_t type = store_type(store, placed.node);
    hud_rect rect = placed.rect;
    if (type == primitives_image_type.id) {
        const hud_value *color = store_get(store, placed.node, HUD_KEY_COLOR);
        bool tinted = color && color->type == HUD_VALUE_NUMBER;
        paint_image(paint, images, rect, image_of(store, placed.node), tinted, tinted ? (uint32_t)color->as.number : 0);
        return true;
    }
    if (type == primitives_box_type.id || type == primitives_heading_type.id)
        primitives_draw_box(store, paint, placed);
    if (type == primitives_divider_type.id)
        paint_line(paint, rect, (uint32_t)number(store, placed.node, HUD_KEY_COLOR, LINE_COLOR));
    if (type == primitives_heading_type.id) {
        float padding = (float)number(store, placed.node, HUD_KEY_PADDING, primitives_heading_type.padding);
        rect = (hud_rect){rect.x + padding, rect.y + padding, rect.width - 2 * padding, rect.height - 2 * padding};
    }
    float size = text_size(store, placed.node);
    if (size == 0)
        return true;
    return paint_text(paint, engine, rect, text_of(store, placed.node), size,
                      (uint32_t)number(store, placed.node, HUD_KEY_COLOR, PRIMITIVES_TEXT_COLOR));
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

/* Draws the node's shadow if it falls on this side of its outline: inside
   for a sunken surface, and outside otherwise. */
static void draw_shadow(const hud_store *store, hud_paint *paint, hud_placed placed, float elevation, bool inside)
{
    if ((elevation < 0) != inside)
        return;
    const hud_value *color = store_get(store, placed.node, HUD_KEY_SHADOW);
    bool custom = color && color->type == HUD_VALUE_NUMBER;
    if (elevation == 0 && !custom)
        return;
    shadow s = standard_shadow(elevation);
    if (custom)
        s = (shadow){(float)number(store, placed.node, HUD_KEY_SHADOW_X, 0),
                     (float)number(store, placed.node, HUD_KEY_SHADOW_Y, 0),
                     (float)number(store, placed.node, HUD_KEY_SHADOW_BLUR, 0), (uint32_t)color->as.number};
    paint_shadow(paint, placed.rect, (float)number(store, placed.node, HUD_KEY_RADIUS, 0), s.x, s.y, s.blur / 2,
                 s.color, inside);
}

void primitives_draw_box(const hud_store *store, hud_paint *paint, hud_placed placed)
{
    const hud_value *background = store_get(store, placed.node, HUD_KEY_BACKGROUND);
    float elevation = (float)number(store, placed.node, HUD_KEY_ELEVATION, 0);
    draw_shadow(store, paint, placed, elevation, false);
    if (background && background->type == HUD_VALUE_NUMBER)
        paint_box(paint, placed.rect, (float)number(store, placed.node, HUD_KEY_RADIUS, 0),
                  (uint32_t)background->as.number);
    draw_shadow(store, paint, placed, elevation, true);
}

void primitives_draw_cutting_box(const hud_store *store, hud_paint *paint, hud_placed placed, float elevation)
{
    draw_shadow(store, paint, placed, elevation, false);
    paint_cut(paint, placed.rect, (float)number(store, placed.node, HUD_KEY_RADIUS, 0));
    const hud_value *background = store_get(store, placed.node, HUD_KEY_BACKGROUND);
    if (background && background->type == HUD_VALUE_NUMBER)
        paint_box(paint, placed.rect, 0, (uint32_t)background->as.number);
    draw_shadow(store, paint, placed, elevation, true);
}

void primitives_draw_cut(const hud_store *store, hud_paint *paint, hud_placed placed, float elevation)
{
    if (elevation > 0 && !store_get(store, placed.node, HUD_KEY_SHADOW))
        draw_shadow(store, paint, placed, elevation, false);
    paint_cut(paint, placed.rect, (float)number(store, placed.node, HUD_KEY_RADIUS, 0));
}

void primitives_draw_fade(hud_paint *paint, float opacity, size_t end)
{
    paint_fade(paint, opacity, end);
}

void primitives_draw_line(hud_paint *paint, hud_rect rect)
{
    paint_line(paint, rect, LINE_COLOR);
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

void primitives_draw_drop_target(const hud_store *store, hud_paint *paint, const hud_placed *placed, size_t index)
{
    paint_node(paint, placed, index);
    paint_outline(paint, placed[index].rect, (float)number(store, placed[index].node, HUD_KEY_RADIUS, 0), DROP_MARK,
                  HIGHLIGHT_COLOR);
}

bool primitives_draw_drag_label(hud_paint *paint, text_engine *engine, float x, float y, hud_str text)
{
    text_metrics m = text_measure(engine, text, TEXT_SIZE);
    hud_rect r = {x + LABEL_AT_X, y + LABEL_AT_Y, m.width + 2 * LABEL_PADDING_X, m.line_height + 2 * LABEL_PADDING_Y};
    shadow s = standard_shadow(LABEL_ELEVATION);
    paint_shadow(paint, r, LABEL_RADIUS, s.x, s.y, s.blur / 2, s.color, false);
    paint_box(paint, r, LABEL_RADIUS, LABEL_BACKGROUND);
    return paint_text(paint, engine,
                      (hud_rect){r.x + LABEL_PADDING_X, r.y + LABEL_PADDING_Y, m.width, m.line_height}, text,
                      TEXT_SIZE, PRIMITIVES_TEXT_COLOR);
}

void primitives_draw_rect(hud_paint *paint, hud_rect rect, uint32_t color)
{
    paint_box(paint, rect, 0, color);
}

bool primitives_draw_centred_text(hud_paint *paint, text_engine *engine, hud_rect rect, hud_str text, float size,
                                  uint32_t color)
{
    float width = text_measure(engine, text, size).width;
    return paint_text(paint, engine, (hud_rect){rect.x + (rect.width - width) / 2, rect.y, width, rect.height}, text,
                      size, color);
}
