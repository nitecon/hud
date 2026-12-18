#include "widgets.h"
#include "widgets_types.h"
#include "primitives.h"
#include "state.h"
#include "store.h"
#include "style.h"

static const hud_type *const types[] = {
    &widgets_button_type,
    &widgets_window_buttons_type,
    &widgets_tabs_type,
    &widgets_tab_type,
    &widgets_accordion_type,
    &widgets_accordion_item_type,
    &widgets_tree_type,
    &widgets_tree_item_type,
};

/* window_buttons: three parts of PART_WIDTH by HEIGHT, as on Windows, each
   with a symbol SYMBOL across in its middle. The close symbol is a glyph of
   CLOSE_SIZE, which is about as wide, and sits CLOSE_RAISE too low in its
   line. */
#define PART_WIDTH 46
#define HEIGHT 32
#define SYMBOL 10
#define CLOSE_SIZE 24
#define CLOSE_RAISE 1.5f
#define CLOSE_HOVER 0xC42B1CFFu
#define CLOSE_PRESSED 0xC42B1CE6u
#define CLOSE_SYMBOL 0xFFFFFFFFu
#define HOVER_ALPHA 0x1Au
#define PRESSED_ALPHA 0x33u

/* Kept under HUD_KEY_WIDGET_PART: the part, with this flag while pressed. */
#define PRESSED_PART 4

/* A tab's icon and close mark, and the arrow of an accordion item or a
   tree item, are ICON square, and the parts of a tab and of a tree item's
   row are kept as window_buttons' are. A tree is set in by INDENT for each
   level unless it has an indent. */
#define ICON 16
#define CLOSE_MARK "hud.close"
#define CLOSED_ARROW "hud.chevron-right"
#define OPEN_ARROW "hud.chevron-down"
#define INDENT 16
enum { TAB_TITLE = 1, TAB_CLOSE_MARK };
enum { ROW = 1, ROW_ARROW };

const hud_type *widgets_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *widgets_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

static int number(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_NUMBER ? (int)value->as.number : 0;
}

static bool is_true(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_BOOL && value->as.boolean;
}

static hud_str string_of(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_STRING ? value->as.string : (hud_str){"", 0};
}

/* A node's padding or gap, from its style, or its type's default. */
static float spacing(const hud_style *style, const hud_store *store, const hud_type *type, hud_handle node,
                     uint16_t key)
{
    hud_value value = style_get(style, store, type, node, key);
    return value.type == HUD_VALUE_NUMBER ? (float)value.as.number : key == HUD_KEY_GAP ? type->gap : type->padding;
}

static bool is_row(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == widgets_tree_item_type.id;
}

/* Whether a tree item can open, and so shows its arrow: it holds items or
   has expandable true. */
static bool can_open(const hud_store *store, hud_handle item)
{
    if (is_true(store, item, HUD_KEY_EXPANDABLE))
        return true;
    for (hud_handle c = store_first_child(store, item); store_exists(store, c); c = store_next_sibling(store, c))
        if (is_row(store, c))
            return true;
    return false;
}

/* How far a tree item's arrow is set in from its row's padding: its depth,
   the number of items it is in, by its tree's indent. */
static float indent_of(const hud_store *store, hud_handle item)
{
    float depth = 0;
    hud_handle up = store_parent(store, item);
    for (; is_row(store, up); up = store_parent(store, up))
        depth++;
    const hud_value *indent = store_get(store, up, HUD_KEY_INDENT);
    return depth * (indent && indent->type == HUD_VALUE_NUMBER ? (float)indent->as.number : INDENT);
}

static const hud_type *title_type(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == widgets_tab_type.id ? &widgets_tab_type : &widgets_accordion_item_type;
}

/* For window_buttons in a window whose buttons the system draws, the width
   they take. Otherwise 0. */
static float system_buttons(const hud_store *store, hud_handle node)
{
    if (store_type(store, node) != widgets_window_buttons_type.id)
        return 0;
    const hud_value *value = store_get(store, store_root(store, node), HUD_KEY_SYSTEM_BUTTONS);
    return value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : 0;
}

/* The size of a tab's or an accordion item's title, with its padding:
   its text and its icons, ICON square, apart by its gap. */
static void measure_title(const hud_store *store, const hud_style *style, struct text_engine *engine,
                          hud_handle node, int icons, float *width, float *height)
{
    const hud_type *type = title_type(store, node);
    float padding = spacing(style, store, type, node, HUD_KEY_PADDING);
    float gap = spacing(style, store, type, node, HUD_KEY_GAP);
    hud_str title = string_of(store, node, HUD_KEY_TITLE);
    float w, h, parts = (float)icons;
    primitives_measure_text(engine, title, &w, &h);
    if (!title.len)
        w = 0;
    else
        parts++;
    w += ICON * (float)icons;
    *width = w + (parts > 1 ? gap * (parts - 1) : 0) + 2 * padding;
    *height = (h > ICON ? h : ICON) + 2 * padding;
}

void widgets_measure(const hud_store *store, const hud_style *style, struct text_engine *engine, hud_handle node,
                     float *width, float *height)
{
    if (store_type(store, node) == widgets_tab_type.id) {
        int icons = (string_of(store, node, HUD_KEY_IMAGE).len ? 1 : 0) + (is_true(store, node, HUD_KEY_CLOSABLE) ? 1 : 0);
        measure_title(store, style, engine, node, icons, width, height);
        return;
    }
    if (store_type(store, node) == widgets_accordion_item_type.id) {
        measure_title(store, style, engine, node, 1, width, height);
        return;
    }
    if (is_row(store, node)) {
        *width = indent_of(store, node) + ICON;
        *height = ICON;
        return;
    }
    bool buttons = store_type(store, node) == widgets_window_buttons_type.id;
    float system = system_buttons(store, node);
    *width = system > 0 ? system : buttons ? 3 * PART_WIDTH : 0;
    *height = buttons ? HEIGHT : 0;
}

bool widgets_at_start(const hud_store *store, hud_handle node)
{
    return system_buttons(store, node) > 0;
}

widgets_part widgets_part_at(const hud_store *store, hud_placed placed, float x, float y)
{
    hud_rect r = placed.rect;
    if (store_type(store, placed.node) != widgets_window_buttons_type.id || system_buttons(store, placed.node) > 0 ||
        !(x >= r.x && y >= r.y) || !(x < r.x + r.width && y < r.y + r.height))
        return WIDGETS_NO_PART;
    int part = (int)((x - r.x) * 3 / r.width);
    return (widgets_part)(WIDGETS_MINIMIZE + (part < 2 ? part : 2));
}

/* The part of a tab at x, y, within its place: its close mark, from the
   mark's left to its right edge, if it is closable, or else its title.
   0 outside it. */
static int tab_part_at(const hud_store *store, const hud_style *style, hud_placed placed, float x, float y)
{
    hud_rect r = placed.rect;
    if (!(x >= r.x && y >= r.y) || !(x < r.x + r.width && y < r.y + r.height))
        return 0;
    float mark = r.x + r.width - spacing(style, store, &widgets_tab_type, placed.node, HUD_KEY_PADDING) - ICON;
    return is_true(store, placed.node, HUD_KEY_CLOSABLE) && x >= mark ? TAB_CLOSE_MARK : TAB_TITLE;
}

/* The part of a tree item's row at x, y, within its place: its arrow, as
   wide as it is, from the top to the bottom of the row, if it can open, or
   else the row. 0 outside it. */
static int row_part_at(const hud_store *store, const hud_style *style, hud_placed placed, float x, float y)
{
    hud_rect r = placed.rect;
    if (!(x >= r.x && y >= r.y) || !(x < r.x + r.width && y < r.y + r.height))
        return 0;
    float arrow = r.x + spacing(style, store, &widgets_tree_item_type, placed.node, HUD_KEY_PADDING) +
                  indent_of(store, placed.node);
    return can_open(store, placed.node) && x >= arrow && x < arrow + ICON ? ROW_ARROW : ROW;
}

/* Selects the item in its control. Returns false if it was selected. */
static bool select_item(hud_store *store, hud_handle control, hud_handle item)
{
    const hud_value *selected = store_get(store, control, HUD_KEY_SELECTED);
    if (selected && selected->type == HUD_VALUE_HANDLE && hud_handle_equal(selected->as.handle, item))
        return false;
    store_set(store, control, HUD_KEY_SELECTED, hud_handle_value(item));
    return true;
}

widgets_part widgets_pointer(hud_store *store, const hud_style *style, const hud_placed *placed, size_t count,
                             float x, float y, hud_handle clicked)
{
    widgets_part result = WIDGETS_NO_PART;
    for (size_t i = 0; i < count; i++) {
        hud_handle node = placed[i].node;
        /* An accordion item has no parts. */
        if (store_type(store, node) == widgets_accordion_item_type.id && hud_handle_equal(node, clicked)) {
            select_item(store, store_parent(store, node), node);
            result = WIDGETS_OPEN;
        }
        bool buttons = store_type(store, node) == widgets_window_buttons_type.id && system_buttons(store, node) == 0;
        bool tab = store_type(store, node) == widgets_tab_type.id, row = is_row(store, node);
        if (!buttons && !tab && !row)
            continue;
        int kept = number(store, node, HUD_KEY_WIDGET_PART), state = number(store, node, HUD_KEY_WIDGET_STATE);
        int at = buttons ? (int)widgets_part_at(store, placed[i], x, y)
                 : tab   ? tab_part_at(store, style, placed[i], x, y)
                         : row_part_at(store, style, placed[i], x, y);
        int part = 0;
        /* A press keeps the part it began on, and is a click only if it
           ends there too. */
        if (hud_handle_equal(node, clicked) && kept == (at | PRESSED_PART)) {
            if (buttons)
                result = (widgets_part)at;
            else if (tab && at == TAB_CLOSE_MARK)
                result = WIDGETS_CLOSE_TAB;
            else if (row && at == ROW_ARROW)
                result = WIDGETS_OPEN;
            else if (select_item(store, widgets_control(store, node), node))
                result = WIDGETS_SELECT;
        }
        if (state == WIDGET_PRESSED)
            part = kept & PRESSED_PART ? kept : at | PRESSED_PART;
        else if (state == WIDGET_HOVERED)
            part = at;
        store_set(store, node, HUD_KEY_WIDGET_PART, part ? hud_number(part) : hud_none());
    }
    return result;
}

widgets_part widgets_middle(const hud_store *store, hud_handle node)
{
    return store_type(store, node) == widgets_tab_type.id && is_true(store, node, HUD_KEY_CLOSABLE) &&
                   !is_true(store, node, HUD_KEY_DISABLED)
               ? WIDGETS_CLOSE_TAB
               : WIDGETS_NO_PART;
}

widgets_part widgets_double(const hud_store *store, hud_handle node)
{
    if (!is_row(store, node) || is_true(store, node, HUD_KEY_DISABLED) ||
        number(store, node, HUD_KEY_WIDGET_PART) != (ROW | PRESSED_PART))
        return WIDGETS_NO_PART;
    return can_open(store, node) ? WIDGETS_OPEN : WIDGETS_ACTIVATE;
}

/* The first tree item among node and the siblings after it. */
static hud_handle row_from(const hud_store *store, hud_handle node)
{
    while (store_exists(store, node) && !is_row(store, node))
        node = store_next_sibling(store, node);
    return node;
}

/* The item of a control after `item`, in the order its keys move through
   them, or its first for the control itself: for a tree, the rows that
   show, in the order of the tree. HUD_NO_HANDLE after the last. */
static hud_handle next_item(const hud_store *store, hud_handle control, hud_handle item)
{
    if (store_type(store, control) != widgets_tree_type.id)
        return hud_handle_equal(item, control) ? store_first_child(store, control) : store_next_sibling(store, item);
    bool inside = hud_handle_equal(item, control) || is_true(store, item, HUD_KEY_OPEN);
    hud_handle next = inside ? row_from(store, store_first_child(store, item)) : HUD_NO_HANDLE;
    while (!store_exists(store, next) && store_exists(store, item) && !hud_handle_equal(item, control)) {
        next = row_from(store, store_next_sibling(store, item));
        item = store_parent(store, item);
    }
    return next;
}

static hud_handle selected_of(const hud_store *store, hud_handle control)
{
    const hud_value *selected = store_get(store, control, HUD_KEY_SELECTED);
    return selected && selected->type == HUD_VALUE_HANDLE ? selected->as.handle : HUD_NO_HANDLE;
}

/* The moves of a control's selection. */
enum { PREVIOUS, NEXT, FIRST, LAST };

/* Moves the control's selection: to the item before or after the selected
   one, without wrapping, or the first or the last, leaving out disabled
   items. Returns true if it changed. */
static bool select_by(hud_store *store, hud_handle control, int move)
{
    hud_handle current = selected_of(store, control);
    /* A tree may have none, from which Down goes to the first and Up to the
       last. */
    if (!store_exists(store, current) && store_type(store, control) == widgets_tree_type.id)
        move = move == NEXT ? FIRST : move == PREVIOUS ? LAST : move;
    /* Whether the selected item has been passed, in order. */
    bool passed = false;
    hud_handle found = HUD_NO_HANDLE;
    for (hud_handle c = next_item(store, control, control); store_exists(store, c); c = next_item(store, control, c)) {
        bool here = hud_handle_equal(c, current);
        passed = passed || here;
        if (is_true(store, c, HUD_KEY_DISABLED) || (here && (move == PREVIOUS || move == NEXT)))
            continue;
        if (move == LAST || (move == PREVIOUS && !passed))
            found = c;
        else if (!store_exists(store, found) && (move == FIRST || (move == NEXT && passed)))
            found = c;
    }
    /* Before or after a selection that is not among them is nowhere. */
    if (!passed && (move == PREVIOUS || move == NEXT))
        return false;
    return store_exists(store, found) && select_item(store, control, found);
}

widgets_part widgets_key(hud_store *store, hud_handle node, widgets_key_code key, hud_handle *item)
{
    *item = HUD_NO_HANDLE;
    uint16_t type = store_type(store, node);
    bool tabs = type == widgets_tabs_type.id, accordion = type == widgets_accordion_type.id;
    bool tree = type == widgets_tree_type.id;
    if (!tabs && !accordion && !tree)
        return WIDGETS_NO_PART;
    int move = -1;
    if (key == WIDGETS_KEY_HOME || key == WIDGETS_KEY_END)
        move = key == WIDGETS_KEY_HOME ? FIRST : LAST;
    else if (key == (tabs ? WIDGETS_KEY_LEFT : WIDGETS_KEY_UP))
        move = PREVIOUS;
    else if (key == (tabs ? WIDGETS_KEY_RIGHT : WIDGETS_KEY_DOWN))
        move = NEXT;
    if (move >= 0) {
        if (!select_by(store, node, move))
            return WIDGETS_NO_PART;
        *item = selected_of(store, node);
        return WIDGETS_SELECT;
    }
    hud_handle current = selected_of(store, node);
    if (!hud_handle_equal(widgets_control(store, current), node))
        return WIDGETS_NO_PART;
    bool off = is_true(store, current, HUD_KEY_DISABLED), open = is_true(store, current, HUD_KEY_OPEN);
    if (accordion && (key == WIDGETS_KEY_ENTER || key == WIDGETS_KEY_SPACE) && !off) {
        *item = current;
        return WIDGETS_OPEN;
    }
    if (!tree)
        return WIDGETS_NO_PART;
    /* Right opens, or goes in to the first item, and Left closes, or goes
       out to the item that holds it. Enter opens or closes, or activates. */
    bool opens = !off && can_open(store, current);
    hud_handle to = HUD_NO_HANDLE;
    if ((key == WIDGETS_KEY_RIGHT && opens && !open) || (key == WIDGETS_KEY_LEFT && opens && open) ||
        (key == WIDGETS_KEY_ENTER && opens)) {
        *item = current;
        return WIDGETS_OPEN;
    }
    if (key == WIDGETS_KEY_ENTER && !off) {
        *item = current;
        return WIDGETS_ACTIVATE;
    }
    if (key == WIDGETS_KEY_RIGHT && open)
        to = row_from(store, store_first_child(store, current));
    if (key == WIDGETS_KEY_LEFT)
        to = store_parent(store, current);
    if (!is_row(store, to) || is_true(store, to, HUD_KEY_DISABLED))
        return WIDGETS_NO_PART;
    select_item(store, node, to);
    *item = to;
    return WIDGETS_SELECT;
}

hud_handle widgets_control(const hud_store *store, hud_handle item)
{
    uint16_t type = store_type(store, item);
    if (type != widgets_tab_type.id && type != widgets_accordion_item_type.id && type != widgets_tree_item_type.id)
        return HUD_NO_HANDLE;
    /* Tree items are in each other, up to their tree. */
    hud_handle up = store_parent(store, item);
    while (store_type(store, up) == type)
        up = store_parent(store, up);
    return up;
}

hud_handle widgets_single(const hud_store *store, hud_handle item)
{
    hud_handle accordion = store_parent(store, item);
    if (store_type(store, item) != widgets_accordion_item_type.id || !is_true(store, item, HUD_KEY_OPEN) ||
        !is_true(store, accordion, HUD_KEY_SINGLE))
        return HUD_NO_HANDLE;
    for (hud_handle c = store_first_child(store, accordion); store_exists(store, c); c = store_next_sibling(store, c))
        if (!hud_handle_equal(c, item) && is_true(store, c, HUD_KEY_OPEN))
            return c;
    return HUD_NO_HANDLE;
}

/* Draws the symbol of a part, centred at x, y, with lines line thick. */
static bool draw_symbol(const hud_store *store, struct hud_paint *paint, struct text_engine *engine,
                        hud_handle node, int part, float x, float y, float line, uint32_t color)
{
    float left = x - SYMBOL / 2.0f, top = y - SYMBOL / 2.0f, s = SYMBOL, t = line;
    if (part == WIDGETS_MINIMIZE) {
        primitives_draw_rect(paint, (hud_rect){left, y - t / 2, s, t}, color);
        return true;
    }
    if (part == WIDGETS_CLOSE)
        /* Twice as large as the symbol, as text is cut to its rectangle. */
        return primitives_draw_centred_text(paint, engine, (hud_rect){x - s, y - s - CLOSE_RAISE, 2 * s, 2 * s},
                                            HUD_STR("\xC3\x97"), CLOSE_SIZE, color);
    const hud_value *maximized = store_get(store, store_root(store, node), HUD_KEY_MAXIMIZED);
    if (maximized && maximized->type == HUD_VALUE_BOOL && maximized->as.boolean) {
        /* Restore: the back square shows above and to the right of the front one. */
        float back = 2;
        primitives_draw_rect(paint, (hud_rect){left + back, top, s - back, t}, color);
        primitives_draw_rect(paint, (hud_rect){left + s - t, top + t, t, s - back - t}, color);
        primitives_draw_rect(paint, (hud_rect){left + back, top + t, t, back - t}, color);
        primitives_draw_rect(paint, (hud_rect){left + s - back, top + s - back - t, back - t, t}, color);
        top += back;
        s -= back;
    }
    /* A square outline, its sides between the top and bottom. */
    primitives_draw_rect(paint, (hud_rect){left, top, s, t}, color);
    primitives_draw_rect(paint, (hud_rect){left, top + s - t, s, t}, color);
    primitives_draw_rect(paint, (hud_rect){left, top + t, t, s - 2 * t}, color);
    primitives_draw_rect(paint, (hud_rect){left + s - t, top + t, t, s - 2 * t}, color);
    return true;
}

static bool draw_window_buttons(const hud_store *store, struct hud_paint *paint, struct text_engine *engine,
                                hud_placed placed, float line)
{
    uint32_t color = placed.color;
    int kept = number(store, placed.node, HUD_KEY_WIDGET_PART);
    hud_rect r = placed.rect;
    float width = r.width / 3;
    bool complete = true;

    for (int part = WIDGETS_MINIMIZE; part <= WIDGETS_CLOSE; part++) {
        hud_rect area = {r.x + width * (float)(part - WIDGETS_MINIMIZE), r.y, width, r.height};
        uint32_t symbol = color;
        if ((kept & ~PRESSED_PART) == part) {
            bool pressed = kept & PRESSED_PART;
            uint32_t shade = (color & 0xFFFFFF00u) | (pressed ? PRESSED_ALPHA : HOVER_ALPHA);
            if (part == WIDGETS_CLOSE) {
                shade = pressed ? CLOSE_PRESSED : CLOSE_HOVER;
                symbol = CLOSE_SYMBOL;
            }
            primitives_draw_rect(paint, area, shade);
        }
        if (!draw_symbol(store, paint, engine, placed.node, part, area.x + width / 2, area.y + area.height / 2, line,
                         symbol))
            complete = false;
    }
    return complete;
}

/* Draws a tab or an accordion item: its box, and its title in the placed
   color, after its icon, if it has one, and before its close mark, if
   that shows. */
static bool draw_title(const hud_store *store, const hud_style *style, struct hud_paint *paint,
                       struct text_engine *engine, struct image_library *images, hud_placed placed, hud_str icon,
                       bool closable, bool mark)
{
    hud_handle node = placed.node;
    const hud_type *type = title_type(store, node);
    hud_rect r = placed.rect;
    float padding = spacing(style, store, type, node, HUD_KEY_PADDING), gap = spacing(style, store, type, node, HUD_KEY_GAP);
    float x = r.x + padding, middle = r.y + r.height / 2;
    primitives_draw_box(store, style, type, paint, placed);
    hud_str title = string_of(store, node, HUD_KEY_TITLE);
    if (icon.len) {
        primitives_draw_icon(paint, images, (hud_rect){x, middle - ICON / 2.0f, ICON, ICON}, icon, placed.color);
        x += ICON + gap;
    }
    bool complete = true;
    if (title.len) {
        float width, height, end = r.x + r.width - padding - (closable ? ICON + gap : 0);
        primitives_measure_text(engine, title, &width, &height);
        if (width > end - x)
            width = end - x > 0 ? end - x : 0;
        complete = primitives_draw_text(paint, engine, (hud_rect){x, r.y, width, r.height}, title, placed.color);
    }
    if (mark)
        primitives_draw_icon(paint, images,
                             (hud_rect){r.x + r.width - padding - ICON, middle - ICON / 2.0f, ICON, ICON},
                             HUD_STR(CLOSE_MARK), placed.color);
    return complete;
}

/* A tab's close mark shows only while it is selected, hovered or pressed. */
static bool draw_tab(const hud_store *store, const hud_style *style, struct hud_paint *paint,
                     struct text_engine *engine, struct image_library *images, hud_placed placed)
{
    hud_handle node = placed.node;
    bool closable = is_true(store, node, HUD_KEY_CLOSABLE);
    int state = number(store, node, HUD_KEY_WIDGET_STATE);
    bool mark = closable && (is_true(store, node, HUD_KEY_SELECTED_MARK) || state == WIDGET_HOVERED ||
                             state == WIDGET_PRESSED);
    return draw_title(store, style, paint, engine, images, placed, string_of(store, node, HUD_KEY_IMAGE), closable,
                      mark);
}

bool widgets_draw(const hud_store *store, const struct hud_style *style, struct hud_paint *paint,
                  struct text_engine *engine, struct image_library *images, hud_placed placed, float line)
{
    uint16_t type = store_type(store, placed.node);
    if (type == widgets_button_type.id)
        primitives_draw_box(store, style, &widgets_button_type, paint, placed);
    if (type == widgets_accordion_type.id)
        primitives_draw_box(store, style, &widgets_accordion_type, paint, placed);
    if (type == widgets_tree_type.id)
        primitives_draw_box(store, style, &widgets_tree_type, paint, placed);
    /* A tree item draws its box and its arrow, set in by its depth. */
    if (type == widgets_tree_item_type.id) {
        primitives_draw_box(store, style, &widgets_tree_item_type, paint, placed);
        hud_rect r = placed.rect;
        float x = r.x + spacing(style, store, &widgets_tree_item_type, placed.node, HUD_KEY_PADDING) +
                  indent_of(store, placed.node);
        hud_str arrow = is_true(store, placed.node, HUD_KEY_OPEN) ? HUD_STR(OPEN_ARROW) : HUD_STR(CLOSED_ARROW);
        if (can_open(store, placed.node))
            primitives_draw_icon(paint, images, (hud_rect){x, r.y + r.height / 2 - ICON / 2.0f, ICON, ICON}, arrow,
                                 placed.color);
    }
    if (type == widgets_tab_type.id)
        return draw_tab(store, style, paint, engine, images, placed);
    if (type == widgets_accordion_item_type.id) {
        hud_str arrow = is_true(store, placed.node, HUD_KEY_OPEN) ? HUD_STR(OPEN_ARROW) : HUD_STR(CLOSED_ARROW);
        return draw_title(store, style, paint, engine, images, placed, arrow, false, false);
    }
    if (type == widgets_window_buttons_type.id && system_buttons(store, placed.node) == 0)
        return draw_window_buttons(store, paint, engine, placed, line);
    return true;
}
