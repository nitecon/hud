/* style: gives the value of a node's property, from the node, its style or
   the default (architecture 7.3).

   It keeps the style sheets, the theme and the sheet in use. A sheet is
   given piece by piece, as plain values, between style_sheet_begin and
   style_sheet_end. Imports and extends are checked as it is given, and
   inheritance and tokens are worked out whenever a sheet, the theme or the
   sheet in use changes, so reading a value costs only a few lookups. */
#ifndef HUD_STYLE_H
#define HUD_STYLE_H

#include "base.h"

typedef struct hud_style hud_style;
struct hud_store;

typedef enum { STYLE_LIGHT, STYLE_DARK } style_theme;

/* The window's styled properties, background, color and padding, under the
   type name "window". */
extern const hud_type style_window_type;

/* A new style has no sheets, the light theme, and "hud" as the sheet in use. */
hud_style *style_new(void);
void style_free(hud_style *style); /* NULL is allowed */

/* Changes after style_begin can be undone together, as in the store.
   Outside them each change is kept at once. Transactions do not nest. */
void style_begin(hud_style *style);
void style_commit(hud_style *style);
void style_rollback(hud_style *style);

/* Giving a sheet. Each call returns NULL, or what is wrong, after which the
   sheet is dropped, changing nothing, and no more calls are made for it.
   A sheet with the name of one loaded replaces it, and the sheets that
   import it then see the new one.

   Names are 1 to 64 bytes. A sheet has at most 16 imports, 256 tokens and
   256 styles, imports at most 8 levels deep, and with its imports has at
   most 4096 tokens and 4096 styles. A chain of extends is at most 16 long.
   At most 64 sheets are loaded. */
const char *style_sheet_begin(hud_style *style, hud_str name);

/* Gives a loaded sheet a local name, without ".", in this one. Imports come
   first, as tokens and styles use them. */
const char *style_import(hud_style *style, hud_str local, hud_str sheet);

/* A token's color, 0xRRGGBBAA, for the theme, or for -1 the value that every
   theme starts from. A name starting with an import's local name and "."
   overrides that import's token, which must exist, and so must a theme's
   token among the sheet's. Those for -1 come before the themes'. */
const char *style_token(hud_style *style, int theme, hud_str name, uint32_t color);

/* Starts a style, which extends the one named, if not empty: one of the
   sheet's, or an import's, with its local name in front. Its own name must
   not start with an import's local name and ".". */
const char *style_define(hud_style *style, hud_str name, hud_str extends);

/* A value of the style last started. A string names a token of the sheet,
   as a color. */
const char *style_value(hud_style *style, uint16_t key, hud_value value);

/* After this, style_value gives the values of the style last started for
   the state, WIDGET_HOVERED, WIDGET_PRESSED, WIDGET_DISABLED, STYLE_FOCUSED
   or STYLE_SELECTED, until the next style_state or style_define. */
const char *style_state(hud_style *style, int state);

/* Ends the sheet, which takes its place if every style it extends exists,
   without a circle. Otherwise sets *at to the name of the style at fault, or
   leaves it empty if the fault is in the imports. */
const char *style_sheet_end(hud_style *style, hud_str *at);

/* Unloads a sheet, unless it is in use or imported. */
const char *style_unload(hud_style *style, hud_str name);

/* Sets the sheet in use. False, changing nothing, if none has the name. */
bool style_use(hud_style *style, hud_str name);

void style_set_theme(hud_style *style, style_theme theme);
style_theme style_get_theme(const hud_style *style);

/* Whether the token exists: in the sheet being given, or otherwise in the
   sheet in use, with imported ones under their local names. */
bool style_has_token(const hud_style *style, hud_str name);

/* Whether the sheet in use has the style, with imported ones under their
   local names. */
bool style_has_style(const hud_style *style, hud_str name);

/* The node's value for a styled key, from the first of: the node itself,
   the style it names, the style named after its type in the sheet in use,
   and the same in "hud", with the tokens of it that the sheet in use
   replaces. In each style, and each it extends, the value for the node's
   state comes before the plain one. The state is disabled if the node's
   disabled is true, otherwise selected if its HUD_KEY_SELECTED_MARK is
   true, otherwise pressed or hovered as its widget state says, otherwise
   focused if it is its window's HUD_KEY_FOCUS. Pressed takes the
   style's hovered value where it has none of its own.
   A token is given as its color, and one that is missing counts as not set. A key the type has no property for is never
   set, except color, which a node passes on to what is in it. hud_none()
   if none has it, for the caller's default. HUD_NO_HANDLE as the node gives
   the styles of the type alone, and the store may then be NULL. */
hud_value style_get(const hud_style *style, const struct hud_store *store, const hud_type *type, hud_handle node,
                    uint16_t key);

/* Rises with every change, so a caller can tell when to draw again. A
   rollback puts it back as it was. */
uint64_t style_revision(const hud_style *style);

#endif
