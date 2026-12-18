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
    HUD_VALUE_STRING,
    HUD_VALUE_HANDLE /* a node, kept internally and never sent to the host */
} hud_value_type;

typedef struct {
    hud_value_type type;
    union {
        bool boolean;
        double number;
        hud_str string;
        hud_handle handle;
    } as;
} hud_value;

hud_value hud_none(void);
hud_value hud_bool(bool value);
hud_value hud_number(double value);
hud_value hud_string(hud_str value);
hud_value hud_handle_value(hud_handle value);
bool hud_value_equal(hud_value a, hud_value b);

/* Keys of the values kept on nodes. Shared, because several modules read them. */
typedef enum {
    HUD_KEY_WIDTH = 1, HUD_KEY_HEIGHT, HUD_KEY_GROW,
    HUD_KEY_PADDING, HUD_KEY_GAP, HUD_KEY_MARGIN,
    HUD_KEY_AREA, HUD_KEY_X, HUD_KEY_Y,
    HUD_KEY_BACKGROUND, HUD_KEY_RADIUS, HUD_KEY_ELEVATION,
    HUD_KEY_SHADOW, /* a shadow's color; the shadow property also sets the next three */
    HUD_KEY_SHADOW_X, HUD_KEY_SHADOW_Y, HUD_KEY_SHADOW_BLUR,
    HUD_KEY_DISABLED,
    HUD_KEY_ON_CLICK,
    HUD_KEY_TITLE,
    HUD_KEY_TITLE_BAR, /* a window's: false when it has none, otherwise not set */
    HUD_KEY_TRANSPARENT, /* a window's: true when it is transparent, otherwise not set */
    HUD_KEY_DRAG_WINDOW,
    HUD_KEY_TEXT, HUD_KEY_SIZE, HUD_KEY_COLOR,
    HUD_KEY_RESIZABLE, HUD_KEY_MIN, HUD_KEY_MAX, /* for a child of a dock */
    HUD_KEY_ON_RESIZED,
    HUD_KEY_OPACITY,
    HUD_KEY_DRAG,         /* a kind */
    HUD_KEY_DROP,         /* kinds, each followed by a NUL byte */
    HUD_KEY_DRAG_LABEL, HUD_KEY_DROP_BETWEEN,
    HUD_KEY_DRAG_FILES,   /* paths, each followed by a NUL byte */
    HUD_KEY_OPEN_SIZE, HUD_KEY_OPEN, HUD_KEY_OPEN_AS, HUD_KEY_OPEN_ON, /* for a child of a dock */
    HUD_KEY_ON_OPEN_CHANGED,
    HUD_KEY_IMAGE,        /* an image's name */
    HUD_KEY_STYLE,        /* the name of a style */
    HUD_KEY_BORDER,       /* a border's color; the border property also sets the next key */
    HUD_KEY_BORDER_WIDTH,
    HUD_KEY_AXIS,         /* a scroll's: a hud_axis */
    HUD_KEY_BAR,          /* a scroll's: false when it shows no bar */
    HUD_KEY_SCROLL_X,     /* a scroll's position, set by the scroll property and kept by layout and input */
    HUD_KEY_SCROLL_Y,
    HUD_KEY_FONT,         /* a text's or heading's font */
    HUD_KEY_FOCUSABLE,    /* any node's: whether it can have the keyboard focus, if not as its type says */
    HUD_KEY_ON_CONTEXT_CHANGED, /* a window's: true when the host asked for context_changed */
    HUD_KEY_SELECTED,     /* a control's selected item, as a handle, HUD_NO_HANDLE for none, set by the
                             host and kept by layout and widgets (architecture 7.11); an accordion's is
                             the item the keys are on */
    HUD_KEY_CLOSABLE,     /* a tab's */
    HUD_KEY_ON_SELECTED, HUD_KEY_ON_CLOSE,
    HUD_KEY_SINGLE,       /* an accordion's: true when opening one item closes the others */
    HUD_KEY_INDENT,       /* a tree's: how far each level is set in */
    HUD_KEY_EXPANDABLE,   /* a tree item's: true when it can open while it holds no items */
    HUD_KEY_ON_ACTIVATED,
    /* Internal: never set or read by the host. */
    HUD_KEY_WIDGET_STATE, /* kept by input */
    HUD_KEY_WIDGET_PART,  /* kept by widgets: the part of a widget hovered or pressed */
    HUD_KEY_MAXIMIZED,    /* kept by app: true on a maximized window, otherwise not set */
    HUD_KEY_SYSTEM_BUTTONS, /* kept by app: on a window whose buttons the system draws, the width they take */
    HUD_KEY_HANDLE_STATE, /* kept by input: a section's handle, as HUD_KEY_WIDGET_STATE; no value means normal */
    HUD_KEY_USER_SIZE,    /* kept by layout: an edge section's size from its handle, or a centre section's
                             share of the centre, against 1 for those without one */
    HUD_KEY_RESIZED_ASKED, /* kept by session: on a window, true once a node in it asked for resized */
    HUD_KEY_OPEN_USER_SIZE, /* kept by layout: a section's open size from its handle */
    HUD_KEY_OPENING,      /* kept by layout and app: while a section or an accordion item opens or
                             closes, how open it shows, from 0 for closed to 1 for open */
    HUD_KEY_BAR_STATE_X,  /* kept by input: a scroll's bar along x, as HUD_KEY_WIDGET_STATE; no value means normal */
    HUD_KEY_BAR_STATE_Y,  /* and along y */
    HUD_KEY_BAR_GRAB,     /* kept by input: while a scroll's thumb is held, how far along it it was pressed */
    HUD_KEY_FOCUS,        /* kept by input and layout: on a window, the node with the keyboard focus, as a
                             handle, HUD_NO_HANDLE for none, once it has first moved */
    HUD_KEY_FOCUS_KEYBOARD, /* kept by input: on a window, true when the focus was last moved by a key */
    HUD_KEY_ACTIVE,       /* kept by app: on a window, true while it is the one the system gives keys to */
    HUD_KEY_SELECTED_AT,  /* kept by layout: on a control, the index among its children of its selected item,
                             as it was last arranged */
    HUD_KEY_SELECTED_MARK /* kept by layout: true on a control's selected item, otherwise not set */
} hud_key;

/* The values kept under HUD_KEY_WIDGET_STATE, HUD_KEY_HANDLE_STATE and the bar states. */
enum { WIDGET_NORMAL, WIDGET_HOVERED, WIDGET_PRESSED, WIDGET_DISABLED };

/* States of styles that are not a widget's (architecture 7.3): the node has
   its window's keyboard focus, or it is its control's selected item. */
enum { STYLE_FOCUSED = WIDGET_DISABLED + 1, STYLE_SELECTED };

/* Keeps sizes well within what a float can add up. */
enum { HUD_MAX_SIZE = 1000000 };

/* What the host may give a property. */
typedef enum {
    HUD_PROPERTY_BOOL,
    HUD_PROPERTY_SIZE,      /* a number from 0 to HUD_MAX_SIZE */
    HUD_PROPERTY_POSITION,  /* a number from -HUD_MAX_SIZE to HUD_MAX_SIZE */
    HUD_PROPERTY_ELEVATION, /* a number from -HUD_MAX_ELEVATION to HUD_MAX_ELEVATION */
    HUD_PROPERTY_COLOR,     /* "#RRGGBB" or "#RRGGBBAA", or "$" and the name of a token, kept
                               as the name without "$" */
    HUD_PROPERTY_STRING,    /* any string, including an empty one */
    HUD_PROPERTY_NAME,      /* a non-empty string */
    HUD_PROPERTY_OPACITY,   /* a number from 0 to 1 */
    HUD_PROPERTY_KIND,      /* a kind of drag: a non-empty string without NUL, not starting with "hud." */
    HUD_PROPERTY_KINDS,     /* a list of kinds, which may also have HUD_KIND_FILES, kept as under HUD_KEY_DROP */
    HUD_PROPERTY_PATHS,     /* a list of one or more absolute paths without NUL, kept as kinds are */
    HUD_PROPERTY_AREA,      /* a hud_area, given by name */
    HUD_PROPERTY_OPEN_AS,   /* a hud_open_as, given by name */
    HUD_PROPERTY_OPEN_ON,   /* a hud_open_on, given by name */
    HUD_PROPERTY_SHADOW,    /* {"x", "y", "blur", "color"}, kept under HUD_KEY_SHADOW and the
                               three keys after it, or false for none, kept as a color
                               without alpha */
    HUD_PROPERTY_BORDER,    /* {"width", "color"}, kept under HUD_KEY_BORDER and HUD_KEY_BORDER_WIDTH */
    HUD_PROPERTY_STYLE,     /* the name of a style in the sheet in use */
    HUD_PROPERTY_AXIS,      /* a hud_axis, given by name */
    HUD_PROPERTY_SCROLL,    /* {"x", "y"}, each optional and a size, kept under HUD_KEY_SCROLL_X and
                               HUD_KEY_SCROLL_Y; a member left out leaves its key alone */
    HUD_PROPERTY_FONT,      /* a built-in font, given by name, "hud.sans" or "hud.mono", kept as
                               0 or 1, its text_font (architecture 8.2) */
    HUD_PROPERTY_ITEM       /* the ID of one of the node's items, such as a tab of a tabs or an item of a
                               tree at any depth, or null, kept as the item's handle, HUD_NO_HANDLE for
                               null */
} hud_property_kind;

/* The kind of files dropped from another program (architecture 7.9). */
#define HUD_KIND_FILES "hud.files"

/* How far a surface may stand above or below what it sits on (architecture 7.5). */
enum { HUD_MAX_ELEVATION = 24 };

/* Where a child of a dock goes (architecture 7.5). */
typedef enum { HUD_AREA_CENTER, HUD_AREA_TOP, HUD_AREA_BOTTOM, HUD_AREA_LEFT, HUD_AREA_RIGHT } hud_area;

/* How a section that opens does, and what opens it (architecture 7.8). */
typedef enum { HUD_OPEN_AS_DISPLACE, HUD_OPEN_AS_OVERLAY } hud_open_as;
typedef enum { HUD_OPEN_ON_HOST, HUD_OPEN_ON_HOVER } hud_open_on;

/* The axes a scroll moves along (architecture 7.10). */
typedef enum { HUD_AXIS_VERTICAL, HUD_AXIS_HORIZONTAL, HUD_AXIS_BOTH } hud_axis;

/* How far one step of a wheel moves a scroll, in logical units: 3 lines of
   text at the default size, 14, whose line is about 17 (architecture 7.10). */
#define HUD_WHEEL_STEP 51.0f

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
    float padding, gap;   /* the defaults, for a type with those properties */
    bool focusable;       /* it can have the keyboard focus unless disabled (architecture 8.3) */
} hud_type;

/* The store type of a window, the root of each tree. */
enum { HUD_WINDOW_TYPE = 1 };

/* Type IDs start here for each module, so the owner of a node is known from its type. */
enum { HUD_LAYOUT_TYPES = 0x100, HUD_WIDGET_TYPES = 0x200, HUD_PRIMITIVE_TYPES = 0x300 };

/* The spacing types use by default where they add any (architecture 7.2). */
enum { HUD_DEFAULT_SPACING = 10 };

typedef struct {
    float x, y, width, height;
} hud_rect;

/* Where a node is within its window, in logical units. clip is the index, in
   the same list, of the nearest ancestor that cuts it at its outline, or
   HUD_NO_CLIP. radius is its corner radius, and color the color its own or
   the nearest ancestor's style or node gives it (architecture 7.3), 0xRRGGBBAA.
   range is how far a scroll's content can move along x and y, and 0 for
   any other node (architecture 7.10). focusable: it can have the keyboard
   focus now, as its type or its focusable says, and is not disabled
   (architecture 8.3). strip is how much a scroll's bars take of its
   rectangle: the width of the one along its right edge and the height of
   the one along its bottom, 0 where it shows none and for any other node.
   Its content shows in the rest, its view, and is cut to that. */
typedef struct {
    hud_handle node;
    hud_rect rect;
    size_t clip;
    float radius;
    uint32_t color;
    float range[2];
    bool focusable;
    float strip[2];
} hud_placed;

/* A scroll's bar along an axis, 0 for x and 1 for y, in logical units on
   that axis: where the thumb can move from and how far, and where the thumb
   starts and how long it is. node is HUD_NO_HANDLE for none. over: the
   pointer is on the bar. */
typedef struct {
    hud_handle node;
    int axis;
    float start, length, thumb, thumb_length;
    bool over;
} hud_bar;

#define HUD_NO_CLIP SIZE_MAX

/* What a draw list item is. */
enum {
    HUD_DRAW_BOX, HUD_DRAW_GLYPH, HUD_DRAW_SHADOW, HUD_DRAW_INNER_SHADOW, HUD_DRAW_OUTLINE,
    HUD_DRAW_IMAGE, HUD_DRAW_TINTED_IMAGE
};

/* One item to draw, in device pixels. The color is 0xRRGGBBAA.

   A box is a rounded rectangle filled with the color.

   A glyph is a rectangle on whole pixels whose coverage comes from the text
   atlas, from the rectangle of the same size at (atlas_x, atlas_y). Each
   pixel gets the color with its alpha scaled by the coverage there.

   A shadow belongs to a surface whose outline is the rounded rectangle. It
   is the outline moved by (shadow_x, shadow_y) and blurred with a gaussian
   whose standard deviation is sigma, at least half a pixel, in the color.
   It shows only outside the outline, on what is beneath the surface. An
   inner shadow is the opposite: the outline's edge casting into it, inside
   the outline only, strongest where the moved outline does not reach. The
   renderer works both out from these fields alone.

   An outline is the band along the inside of the rounded rectangle, sigma
   pixels wide, a whole number: the rectangle less the same one inset by
   sigma on each side, whose radius is less by sigma, at least 0.

   An image is a rectangle on whole pixels showing the pixels of entry
   `image` of the image list, which are its size. Its own colors are drawn
   over what is beneath; a tinted image is drawn in the color instead, each
   pixel's alpha scaled by the image's alpha there.

   An item with a clip is cut to that clip and to every clip it is in.

   Every field is 32 bits, so a GPU renderer can use the list as it is. */
typedef struct {
    hud_rect rect;
    float radius;      /* the corner radius of a box or of a shadow's outline */
    uint32_t color;
    uint32_t kind;     /* one of HUD_DRAW_BOX to HUD_DRAW_TINTED_IMAGE */
    int32_t atlas_x, atlas_y; /* a glyph's coverage */
    uint32_t clip;     /* 0, or 1 + the index of its clip in the clip list */
    float shadow_x, shadow_y, sigma; /* a shadow's, and an outline's width in sigma */
    uint32_t image;    /* an image's index in the image list */
} hud_draw;

/* The pixels an image item of a draw list shows, in the list that goes with
   it: width x height, 0xAARRGGBB with premultiplied alpha, in rows from the
   top without padding. */
typedef struct {
    const uint32_t *pixels;
    int32_t width, height;
} hud_image;

/* A rounded rectangle that draw list items are cut to, in device pixels, with
   edges on whole pixels and a radius at most half the shorter side. Together,
   the items of one clip and of the clips in it are cut as one picture, so
   colors that meet at its edge show none of what is beneath.

   A clip with an opacity below 1 fades that picture as a whole, mixing it
   with what was beneath by the opacity. Such a clip has a radius of 0 and a
   rectangle that holds all its items, so it cuts nothing. */
typedef struct {
    hud_rect rect;
    float radius;
    uint32_t parent;   /* 0, or 1 + the index of the clip it is in */
    float opacity;     /* from 0 to 1 */
} hud_clip;

/* Finds a property of this type, including those every type has (width,
   height, grow, margin, opacity, style, focusable, drag, drop, drag_label and drag_files, area,
   resizable, min, max, open_size, open, open_as and open_on, which only a
   child of a dock may have, and x and y, which only a child of a canvas
   may have).
   NULL if there is none. */
const hud_property *hud_find_property(const hud_type *type, hud_str name);

/* Whether the type has the property kept under the key, as hud_find_property
   finds them. The keys a shadow, border or scroll also sets count as theirs. */
bool hud_has_key(const hud_type *type, uint16_t key);

/* Finds an event of this type, including resized and open_changed, which
   every type has.
   NULL if there is none. */
const hud_event *hud_find_event(const hud_type *type, hud_str name);

#endif
