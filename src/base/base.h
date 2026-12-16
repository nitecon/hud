/* base: memory, handles and plain data types shared by several modules. */
#ifndef HUD_BASE_H
#define HUD_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Resizes a heap block. Passing NULL allocates. Exits if memory runs out, so
   the result is never NULL. Release with free(). */
void *hud_realloc(void *block, size_t count, size_t item_size);

/* A UTF-8 string slice. Not null-terminated, and does not own its memory. */
typedef struct {
    const char *data;
    size_t len;
} hud_str;

#define HUD_STR(literal) ((hud_str){(literal), sizeof(literal) - 1})

bool hud_str_equal(hud_str a, hud_str b);

/* Refers to an item owned by a module. All zeroes means "no item". The
   generation lets the owner detect a handle whose item has been deleted. */
typedef struct {
    uint32_t index;
    uint32_t generation;
} hud_handle;

#define HUD_NO_HANDLE ((hud_handle){0, 0})

bool hud_handle_equal(hud_handle a, hud_handle b);

typedef enum {
    HUD_VALUE_NONE,
    HUD_VALUE_BOOL,
    HUD_VALUE_NUMBER,
    HUD_VALUE_STRING
} hud_value_type;

typedef struct {
    hud_value_type type;
    union {
        bool boolean;
        double number;
        hud_str string;
    } as;
} hud_value;

hud_value hud_none(void);
hud_value hud_bool(bool value);
hud_value hud_number(double value);
hud_value hud_string(hud_str value);
bool hud_value_equal(hud_value a, hud_value b);

/* Keys of the values kept on nodes. Shared, because several modules read them. */
typedef enum {
    HUD_KEY_WIDTH = 1, HUD_KEY_HEIGHT, HUD_KEY_GROW,
    HUD_KEY_PADDING, HUD_KEY_GAP,
    HUD_KEY_BACKGROUND, HUD_KEY_RADIUS,
    HUD_KEY_DISABLED,
    HUD_KEY_ON_CLICK,
    HUD_KEY_TITLE,
    HUD_KEY_TEXT, HUD_KEY_SIZE, HUD_KEY_COLOR,
    HUD_KEY_WIDGET_STATE /* internal: kept by input, never set or read by the host */
} hud_key;

/* Keeps sizes well within what a float can add up. */
enum { HUD_MAX_SIZE = 1000000 };

/* What the host may give a property. */
typedef enum {
    HUD_PROPERTY_BOOL,
    HUD_PROPERTY_SIZE,   /* a number from 0 to HUD_MAX_SIZE */
    HUD_PROPERTY_COLOR,  /* "#RRGGBB" or "#RRGGBBAA" */
    HUD_PROPERTY_STRING  /* any string, including an empty one */
} hud_property_kind;

typedef struct {
    hud_str name;
    hud_key key;
    hud_property_kind kind;
} hud_property;

/* key: a bool, true when the host asked for the event. */
typedef struct {
    hud_str name;
    hud_key key;
} hud_event;

/* The public description of a layout, widget or primitive (architecture 5.7). */
typedef struct {
    uint16_t id;          /* unique across modules; see the ranges below */
    hud_str name;
    bool has_children;
    const hud_property *properties;   /* besides the common ones */
    size_t property_count;
    const hud_event *events;
    size_t event_count;
} hud_type;

/* The store type of a window, the root of each tree. */
enum { HUD_WINDOW_TYPE = 1 };

/* Type IDs start here for each module, so the owner of a node is known from its type. */
enum { HUD_LAYOUT_TYPES = 0x100, HUD_WIDGET_TYPES = 0x200, HUD_PRIMITIVE_TYPES = 0x300 };

/* The default padding and gap of every type that has them (architecture 7.2). */
enum { HUD_DEFAULT_SPACING = 10 };

typedef struct {
    float x, y, width, height;
} hud_rect;

/* Where a node is within its window, in logical units. */
typedef struct {
    hud_handle node;
    hud_rect rect;
} hud_placed;

/* What a draw list item is. */
enum { HUD_DRAW_BOX, HUD_DRAW_GLYPH };

/* One item to draw, in device pixels. The color is 0xRRGGBBAA.

   A box is a rounded rectangle filled with the color.

   A glyph is a rectangle on whole pixels whose coverage comes from the text
   atlas, from the rectangle of the same size at (atlas_x, atlas_y). Each
   pixel gets the color with its alpha scaled by the coverage there.

   Every field is 32 bits, so a GPU renderer can use the list as it is. */
typedef struct {
    hud_rect rect;
    float radius;      /* a box's corner radius */
    uint32_t color;
    uint32_t kind;     /* HUD_DRAW_BOX or HUD_DRAW_GLYPH */
    int32_t atlas_x, atlas_y; /* a glyph's coverage */
} hud_draw;

/* Finds a property of this type, including those every type has (width,
   height, grow). NULL if there is none. */
const hud_property *hud_find_property(const hud_type *type, hud_str name);

/* Finds an event of this type. NULL if there is none. */
const hud_event *hud_find_event(const hud_type *type, hud_str name);

#endif
