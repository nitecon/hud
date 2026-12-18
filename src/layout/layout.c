#include "layout.h"
#include "layout_types.h"
#include "primitives.h"
#include "store.h"
#include "style.h"
#include "widgets.h"

#include <float.h>
#include <stdlib.h>

static const hud_type *const types[] = {
    &layout_row_type,
    &layout_column_type,
    &layout_panel_type,
    &layout_dock_type,
    &layout_canvas_type,
    &layout_scroll_type,
};

const hud_type *layout_type(hud_str name)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (hud_str_equal(types[i]->name, name))
            return types[i];
    return NULL;
}

const hud_type *layout_type_by_id(uint16_t id)
{
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (types[i]->id == id)
            return types[i];
    return NULL;
}

/* Measuring and arranging */

#define NO_PARENT SIZE_MAX

/* The sides of an area are its hud_area values, from HUD_AREA_TOP to
   HUD_AREA_RIGHT: the axis each runs across, and whether it is at the start
   of that axis. */
static const int axis_of[] = {-1, 1, 1, 0, 0};
static const bool at_start[] = {false, true, false, true, false};

#define LINE_AT(side) (1u << (side))

/* How far to either side of its line a handle can be grabbed. */
#define GRAB 4

/* The elevation of an overlay that shows more than closed, without its own. */
#define OVERLAY_ELEVATION 8

/* A scroll's bar (architecture 7.10): how wide it is, how far its thumb is
   inset from its sides, and how short the thumb can be. */
#define BAR_WIDTH 10
#define BAR_INSET 2
#define BAR_MIN_THUMB 24

/* Working data for one node. Axis 0 is horizontal, axis 1 vertical. */
typedef struct {
    size_t parent;   /* index in the list, or NO_PARENT for the window's children */
    int direction;   /* the axis a row, column or button runs along, otherwise -1 */
    bool centre;     /* a button: its children, as a group, are centred */
    bool cuts;       /* a panel or dock: cuts what is in it at its outline */
    bool dock, canvas;
    float elevation, opacity;
    size_t nodes;    /* how many nodes it is, with everything in it */
    int area;        /* in a dock: a hud_area */
    float at[2];     /* in a canvas: where it is, from the canvas's top left within its padding */
    unsigned lines;  /* in a dock: LINE_AT each side with a divider line */
    float padding, gap, grow, margin;
    float set[2];    /* the node's own width and height, negative if not set */
    float natural[2]; /* the space it needs in its parent, with its margin and lines */
    float content[2];
    float sum[2], max[2]; /* of the children's natural sizes; in a dock, of the centre ones */
    float grow_total;     /* of the children with grow above zero */
    size_t children;
    float cursor;    /* where the next child goes along the direction, or a dock's centre */
    bool first;      /* in a row: goes before the others, whatever the host's order */
    float lead;      /* a row: what its first children take, with their gaps */
    float start;     /* a row: where the next of its first children goes */
    float pos[2], size[2];
    /* A child of a dock. user is an edge section's size from its handle, or
       -1, and a centre section's share of the centre, 1 by default. */
    bool resizable, active; /* active: its handle is hovered or pressed */
    float low, high, user; /* its min and max */
    float share;        /* a centre section's width, with its margin and lines */
    size_t next_centre; /* the centre section after it, or NO_PARENT */
    /* An edge section that opens: its closed, open and shown sizes along its
       axis, whether it is an overlay, whether it shows more than closed as
       one, and whether it then takes OVERLAY_ELEVATION. */
    bool opens, overlay, over, lifted;
    float closed, open, shown;
    /* A dock. Its content is max(centre + add, least) on each axis, which
       its edge sections build up from the centre outwards. */
    bool previous_flush; /* the last centre section listed can meet the next */
    size_t centres;
    float add[2], least[2], before[2]; /* before: what the top and left sections take */
    float free_pos[2], free_size[2];   /* the space left by the edge sections placed so far */
    float centre_pos[2], centre_size[2];
    float weights, centre_min; /* the sum of its centre sections' shares, and of their mins */
    size_t last_centre;
    /* A scroll: the axes it scrolls along, and the bars it shows, 1 for x and 2
       for y, its position, its view's size, whether it may show bars,
       and whether each is hovered or pressed, and pressed. */
    unsigned scrolls, bars;
    float offset[2], view[2];
    bool bar, lit[2], held[2];
    /* A tabs node (architecture 7.11): the height of its strip, which moves
       along x by offset[0], its selected tab, or NO_PARENT, how wide the tabs
       after that one are and it is, along the strip, whether the strip moves
       to show it, and its page's size, with its padding. A tab: the size of
       its title. Its children are its page, arranged as a column with the
       tabs node's padding and gap. */
    bool tabs, tab, show;
    float strip, after, chosen_width;
    size_t chosen;
    float page[2], title[2];
    /* An accordion, and an item of one, a fold: its title is title, and its
       children, its content, are arranged as a column below that with its
       padding and gap, while unfolded: open, or sliding open or closed, as
       far as part shows, from 0 to 1. While it slides it cuts its content
       at the bottom of its place in the accordion, `shown` high. */
    bool accordion, fold, unfolded, slide;
    float part;
    /* A tree, and an item of one, a row: placed as a row of the tree, at
       index tree_at, as wide as the tree within its padding, its children
       that are not rows arranged along it after its title, what
       widgets_measure gives it, and its gap, centred across it. The rows
       it holds are placed after it, in the tree, and only while it is
       open, not shut. Its padding is half as much above and below. */
    bool tree, row, shut;
    size_t tree_at;
} item;

/* A child, by what it is drawn in order of. */
typedef struct {
    float elevation;
    size_t index;
} ranked;

struct hud_layout {
    item *items;
    hud_placed *placed;
    size_t count, capacity;
    float line;   /* how thick lines are, in logical units */
    bool raised;  /* some node has an elevation above 0 */
    bool active;  /* some handle is hovered or pressed */
    bool final;   /* sections that open or close are arranged as they end */
    uint32_t color; /* the window's */
    uint16_t row_type; /* a tree item's */
    size_t *openings; /* the indices of sections that open, in order */
    size_t opening_count, opening_capacity;
    /* The handle highlighted, drawn after the node at highlight_after, or
       NO_PARENT for none. */
    size_t highlight, highlight_after;
    hud_rect highlight_line;
    /* The node with the focus ring, drawn after the node at ring_after and
       cut as the node at ring_cut is, or NO_PARENT for none. */
    size_t ring, ring_after, ring_cut;
    /* For putting the list in drawing order, when anything is raised. */
    item *spare_items;
    hud_placed *spare_placed;
    size_t *links;
    ranked *ranks;
    size_t spare_capacity;
};

hud_layout *layout_new(void)
{
    hud_layout *layout = hud_realloc(NULL, 1, sizeof *layout);
    *layout = (hud_layout){0};
    return layout;
}

void layout_free(hud_layout *layout)
{
    if (!layout)
        return;
    free(layout->items);
    free(layout->placed);
    free(layout->spare_items);
    free(layout->spare_placed);
    free(layout->links);
    free(layout->ranks);
    free(layout->openings);
    free(layout);
}

static float max_of(float a, float b)
{
    return a > b ? a : b;
}

static float min_of(float a, float b)
{
    return a < b ? a : b;
}

static float number(const hud_store *store, hud_handle node, uint16_t key, float fallback)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : fallback;
}

/* A value a style can give, for a node of a known type, or the fallback. */
static float styled(const hud_style *style, const hud_store *store, const hud_type *type, hud_handle node,
                    uint16_t key, float fallback)
{
    hud_value value = type ? style_get(style, store, type, node, key) : hud_none();
    return value.type == HUD_VALUE_NUMBER ? (float)value.as.number : fallback;
}

static const hud_type *type_of(uint16_t id)
{
    const hud_type *type = layout_type_by_id(id);
    if (!type)
        type = widgets_type_by_id(id);
    if (!type)
        type = primitives_type_by_id(id);
    return type;
}

/* The space the lines on a node's sides take along an axis. */
static float lines_along(unsigned lines, int axis, float line)
{
    unsigned start = axis ? HUD_AREA_TOP : HUD_AREA_LEFT, end = axis ? HUD_AREA_BOTTOM : HUD_AREA_RIGHT;
    return line * (float)(((lines >> start) & 1) + ((lines >> end) & 1));
}

/* An edge section of a dock has a line along its whole inner side, and so has
   a centre section where it meets the one before it, unless a margin or a gap
   keeps them apart, or either is raised or sunken, as its shadow shows the
   edge. The line's space is added to the section's own. */
static void list_in_dock(item *dock, item *it)
{
    static const unsigned inner[] = {0, LINE_AT(HUD_AREA_BOTTOM), LINE_AT(HUD_AREA_TOP), LINE_AT(HUD_AREA_RIGHT),
                                     LINE_AT(HUD_AREA_LEFT)};
    bool flush = it->margin == 0 && dock->gap == 0 && it->elevation == 0;
    if (it->area != HUD_AREA_CENTER) {
        it->lines = flush ? inner[it->area] : 0;
        return;
    }
    if (flush && dock->previous_flush)
        it->lines = LINE_AT(HUD_AREA_LEFT);
    dock->previous_flush = flush;
    dock->centres++;
}

static bool is_true(const hud_store *store, hud_handle node, uint16_t key)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_BOOL && value->as.boolean;
}

/* Reads an edge section with an open size. Its closed size is its own, or
   0 without one: its natural size would be that of the content, which is
   arranged at the open size. min and max bound the open size. While it
   opens or closes, it shows the part of the way from closed to open that
   HUD_KEY_OPENING gives, unless the arrangement is final. A displacing
   section takes the space it shows from the dock, and an overlay keeps its
   closed size there and reaches over its neighbours. While closed, it has
   no handle. */
static void read_opening(hud_layout *layout, const hud_store *store, const hud_style *style, hud_handle node,
                         item *it)
{
    float open_size = number(store, node, HUD_KEY_OPEN_SIZE, -1);
    if (open_size < 0 || it->area == HUD_AREA_CENTER)
        return;
    int d = axis_of[it->area];
    bool open = is_true(store, node, HUD_KEY_OPEN);
    float part = layout->final ? (open ? 1 : 0) : number(store, node, HUD_KEY_OPENING, open ? 1 : 0);
    it->opens = true;
    it->overlay = number(store, node, HUD_KEY_OPEN_AS, 0) == (float)HUD_OPEN_AS_OVERLAY;
    it->closed = max_of(0, it->set[d]);
    it->open = max_of(it->low, min_of(number(store, node, HUD_KEY_OPEN_USER_SIZE, open_size), it->high));
    it->shown = it->closed + (it->open - it->closed) * max_of(0, min_of(part, 1));
    it->over = it->overlay && it->shown > it->closed;
    const hud_type *type = type_of(store_type(store, node));
    it->lifted = it->over && !(type && style_get(style, store, type, node, HUD_KEY_ELEVATION).type != HUD_VALUE_NONE);
    if (it->lifted) {
        it->elevation = OVERLAY_ELEVATION;
        layout->raised = true;
    }
    it->set[d] = it->overlay ? it->closed : it->shown;
    it->resizable = it->resizable && open;
    layout->opening_count++;
}

/* Reads what a child of a dock has for its handle: whether it has one, its
   limits, the user's size, and whether the handle is hovered or pressed. A
   min above the max wins. */
static void read_section(hud_layout *layout, const hud_store *store, const hud_style *style, hud_handle node,
                         size_t parent, size_t index)
{
    item *dock = &layout->items[parent], *it = &layout->items[index];
    const hud_value *resizable = store_get(store, node, HUD_KEY_RESIZABLE);
    it->resizable = resizable && resizable->type == HUD_VALUE_BOOL && resizable->as.boolean;
    it->active = it->resizable && store_get(store, node, HUD_KEY_HANDLE_STATE);
    it->low = number(store, node, HUD_KEY_MIN, 0);
    it->high = max_of(number(store, node, HUD_KEY_MAX, FLT_MAX), it->low);
    it->user = number(store, node, HUD_KEY_USER_SIZE, -1);
    if (it->area != HUD_AREA_CENTER) {
        if (it->user >= 0)
            it->set[axis_of[it->area]] = it->user;
        read_opening(layout, store, style, node, it);
        it->active = it->active && it->resizable;
        if (it->active)
            layout->active = true;
        return;
    }
    if (it->active)
        layout->active = true;
    if (it->user < 0)
        it->user = 1;
    dock->weights += it->user;
    dock->centre_min += it->low;
    if (dock->centres > 1)
        layout->items[dock->last_centre].next_centre = index;
    dock->last_centre = index;
}

/* Reads a scroll: its axes, whose children are arranged as a column's, or
   a row's for x alone, its position and its bars. */
static void read_scroll(const hud_store *store, hud_handle node, item *it)
{
    int axis = (int)number(store, node, HUD_KEY_AXIS, HUD_AXIS_BOTH);
    it->direction = axis == HUD_AXIS_HORIZONTAL ? 0 : 1;
    it->scrolls = axis == HUD_AXIS_HORIZONTAL ? 1 : axis == HUD_AXIS_BOTH ? 3 : 2;
    const hud_value *bar = store_get(store, node, HUD_KEY_BAR);
    it->bar = !(bar && bar->type == HUD_VALUE_BOOL && !bar->as.boolean);
    for (int a = 0; a < 2; a++) {
        it->offset[a] = number(store, node, (uint16_t)(HUD_KEY_SCROLL_X + a), 0);
        int state = (int)number(store, node, (uint16_t)(HUD_KEY_BAR_STATE_X + a), WIDGET_NORMAL);
        it->lit[a] = state == WIDGET_HOVERED || state == WIDGET_PRESSED;
        it->held[a] = state == WIDGET_PRESSED;
    }
}

/* Adds the node to the end of the list, reading what measuring needs. */
static void add(hud_layout *layout, const hud_store *store, const hud_style *style, struct text_engine *engine,
                struct image_library *images, uint16_t button, hud_handle node, size_t parent, size_t index)
{
    if (index == layout->capacity) {
        layout->capacity = layout->capacity ? layout->capacity * 2 : 64;
        layout->items = hud_realloc(layout->items, layout->capacity, sizeof *layout->items);
        layout->placed = hud_realloc(layout->placed, layout->capacity, sizeof *layout->placed);
    }

    uint16_t id = store_type(store, node);
    const hud_type *type = type_of(id);
    item *it = &layout->items[index];
    *it = (item){
        .parent = parent,
        .direction = id == layout_row_type.id || id == button ? 0 : id == layout_column_type.id ? 1 : -1,
        .centre = id == button,
        .cuts = id == layout_panel_type.id || id == layout_dock_type.id || id == layout_scroll_type.id,
        .dock = id == layout_dock_type.id,
        .canvas = id == layout_canvas_type.id,
        .elevation = styled(style, store, type, node, HUD_KEY_ELEVATION, 0),
        .opacity = styled(style, store, type, node, HUD_KEY_OPACITY, 1),
        .nodes = 1,
        .area = (int)number(store, node, HUD_KEY_AREA, HUD_AREA_CENTER),
        .padding = styled(style, store, type, node, HUD_KEY_PADDING, type ? type->padding : 0),
        .gap = styled(style, store, type, node, HUD_KEY_GAP, type ? type->gap : 0),
        .grow = number(store, node, HUD_KEY_GROW, 0),
        .margin = styled(style, store, type, node, HUD_KEY_MARGIN, 0),
        .set = {number(store, node, HUD_KEY_WIDTH, -1), number(store, node, HUD_KEY_HEIGHT, -1)},
        .next_centre = NO_PARENT,
    };
    if (id == layout_scroll_type.id)
        read_scroll(store, node, it);
    item *p = parent == NO_PARENT ? NULL : &layout->items[parent];
    it->tabs = type && hud_str_equal(type->name, HUD_STR("tabs"));
    it->tab = p && p->tabs;
    it->accordion = type && hud_str_equal(type->name, HUD_STR("accordion"));
    it->fold = p && p->accordion;
    if (it->accordion)
        it->direction = 1;
    it->tree = type && hud_str_equal(type->name, HUD_STR("tree"));
    it->row = p && (p->tree || p->row) && id == layout->row_type;
    if (it->tree)
        it->direction = 1;
    if (it->row) {
        it->tree_at = p->tree ? parent : p->tree_at;
        it->shut = !is_true(store, node, HUD_KEY_OPEN);
        it->direction = 0;
        it->centre = true;
    }
    if (it->fold) {
        /* Its content shows as far as it is open, or while it opens or
           closes, as far as it has come, and only an open one that does
           not move grows. */
        bool open = is_true(store, node, HUD_KEY_OPEN);
        const hud_value *opening = store_get(store, node, HUD_KEY_OPENING);
        it->slide = !layout->final && opening && opening->type == HUD_VALUE_NUMBER;
        it->part = it->slide ? max_of(0, min_of((float)opening->as.number, 1)) : open ? 1 : 0;
        it->unfolded = open || it->slide;
        it->direction = 1;
        if (!open || it->slide)
            it->grow = 0;
        layout->opening_count++;
    }
    if (it->tabs) {
        it->cuts = true;
        it->chosen = NO_PARENT;
        it->offset[0] = number(store, node, HUD_KEY_SCROLL_X, 0);
    }
    if (it->tab) {
        it->direction = 1;
        it->padding = p->padding;
        it->gap = p->gap;
        if (is_true(store, node, HUD_KEY_SELECTED_MARK))
            p->chosen = index;
    }
    /* Its own content, such as text, is measured here, once, as if it were
       the largest of its children. A tab's or a fold's is its title, apart
       from its page or content. */
    if (it->tab || it->fold || it->row)
        widgets_measure(store, style, engine, node, &it->title[0], &it->title[1]);
    else if (id >= HUD_PRIMITIVE_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        primitives_measure(store, style, engine, images, node, layout->line, &it->max[0], &it->max[1]);
    else if (id >= HUD_WIDGET_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        widgets_measure(store, style, engine, node, &it->max[0], &it->max[1]);
    if (it->elevation > 0)
        layout->raised = true;

    hud_placed *placed = &layout->placed[index];
    placed->node = node;
    placed->clip = HUD_NO_CLIP;
    placed->range[0] = placed->range[1] = 0;
    placed->strip[0] = placed->strip[1] = 0;
    placed->radius = styled(style, store, type, node, HUD_KEY_RADIUS, 0);
    const hud_value *focusable = store_get(store, node, HUD_KEY_FOCUSABLE);
    placed->focusable = focusable && focusable->type == HUD_VALUE_BOOL ? focusable->as.boolean
                                                                       : type && type->focusable;
    placed->focusable = placed->focusable && !is_true(store, node, HUD_KEY_DISABLED);
    /* Its own color, or the one passed down to its parent. */
    hud_value color = type ? style_get(style, store, type, node, HUD_KEY_COLOR) : hud_none();
    placed->color = color.type == HUD_VALUE_NUMBER ? (uint32_t)color.as.number
                    : parent == NO_PARENT                ? layout->color
                                                         : layout->placed[parent].color;
    if (!(p && p->dock) || it->area < HUD_AREA_CENTER || it->area > HUD_AREA_RIGHT)
        it->area = HUD_AREA_CENTER;
    if (p && p->canvas) {
        it->at[0] = number(store, node, HUD_KEY_X, 0);
        it->at[1] = number(store, node, HUD_KEY_Y, 0);
    }
    if (!p)
        return;
    placed->clip = p->cuts || p->opens || p->slide ? parent : layout->placed[parent].clip;
    if (p->dock) {
        list_in_dock(p, it);
        read_section(layout, store, style, node, parent, index);
    }
    /* It keeps its own width, so the others start after it. */
    if (p->direction == 0 && !p->centre && widgets_at_start(store, node)) {
        it->first = true;
        it->grow = 0;
    }
}

/* Keeps a tabs node's selection, or the item an accordion's keys are on,
   under HUD_KEY_SELECTED, on one of its items (architecture 7.11). Where
   it is on none, as when the selected item was removed, it goes to the one
   now at the index the selected one last had, under HUD_KEY_SELECTED_AT,
   which was after it, or else the last, and to the first if none was
   kept, or to none, HUD_NO_HANDLE, without items. With mark, marks the
   selected item, and only it, under HUD_KEY_SELECTED_MARK. Returns true if
   the mark moved, so a strip moves to show it. */
static bool keep_selection(hud_store *store, hud_handle control, bool mark)
{
    const hud_value *value = store_get(store, control, HUD_KEY_SELECTED);
    hud_handle selected = value && value->type == HUD_VALUE_HANDLE ? value->as.handle : HUD_NO_HANDLE;
    size_t count = 0, at = NO_PARENT;
    for (hud_handle c = store_first_child(store, control); store_exists(store, c); c = store_next_sibling(store, c)) {
        if (hud_handle_equal(c, selected))
            at = count;
        count++;
    }
    if (at == NO_PARENT && count) {
        at = (size_t)number(store, control, HUD_KEY_SELECTED_AT, 0);
        at = at < count ? at : count - 1;
        selected = store_first_child(store, control);
        for (size_t k = 0; k < at; k++)
            selected = store_next_sibling(store, selected);
    }
    store_set(store, control, HUD_KEY_SELECTED, hud_handle_value(count ? selected : HUD_NO_HANDLE));
    store_set(store, control, HUD_KEY_SELECTED_AT, count ? hud_number((double)at) : hud_none());
    bool moved = false;
    for (hud_handle c = store_first_child(store, control); mark && store_exists(store, c);
         c = store_next_sibling(store, c)) {
        bool mine = hud_handle_equal(c, selected);
        moved = moved || (mine && !is_true(store, c, HUD_KEY_SELECTED_MARK));
        store_set(store, c, HUD_KEY_SELECTED_MARK, mine ? hud_bool(true) : hud_none());
    }
    return moved;
}

/* Keeps a tree's selection, under HUD_KEY_SELECTED, on one of its items,
   at any depth, that shows: where it is on one that is not, as when it was
   removed or moved out, it goes to none, HUD_NO_HANDLE, and where it is on
   one an item holds that is closed, to the outermost such item, the nearest
   that shows. Marks the selected item, and only it, under
   HUD_KEY_SELECTED_MARK. */
static void keep_tree(hud_store *store, hud_handle tree, uint16_t row_type)
{
    const hud_value *value = store_get(store, tree, HUD_KEY_SELECTED);
    hud_handle selected = value && value->type == HUD_VALUE_HANDLE ? value->as.handle : HUD_NO_HANDLE;
    if (!hud_handle_equal(widgets_control(store, selected), tree))
        selected = HUD_NO_HANDLE;
    for (hud_handle up = store_parent(store, selected); store_exists(store, selected) && !hud_handle_equal(up, tree);
         up = store_parent(store, up))
        if (!is_true(store, up, HUD_KEY_OPEN))
            selected = up;
    if (value || store_exists(store, selected))
        store_set(store, tree, HUD_KEY_SELECTED, hud_handle_value(selected));
    /* Through every item of the tree, and not into its rows' other nodes. */
    hud_handle node = store_first_child(store, tree);
    while (store_exists(store, node)) {
        bool row = store_type(store, node) == row_type;
        if (row)
            store_set(store, node, HUD_KEY_SELECTED_MARK, hud_handle_equal(node, selected) ? hud_bool(true) : hud_none());
        hud_handle next = row ? store_first_child(store, node) : HUD_NO_HANDLE;
        while (!store_exists(store, next) && !hud_handle_equal(node, tree)) {
            next = store_next_sibling(store, node);
            node = store_parent(store, node);
        }
        node = next;
    }
}

/* The node, or the first sibling after it that is listed in the parent at
   index `parent`: past the items a shut row holds. */
static hud_handle listed(const hud_layout *layout, const hud_store *store, size_t parent, hud_handle node)
{
    if (parent == NO_PARENT || !layout->items[parent].shut)
        return node;
    while (store_exists(store, node) && store_type(store, node) == layout->row_type)
        node = store_next_sibling(store, node);
    return node;
}

/* Lists the window's nodes in pre-order, without recursion, keeping the
   selection of each tabs node, accordion and tree, whose tabs other than
   the selected one, and folds that are not unfolded, are listed without
   what is in them, and shut rows without the rows they hold. Returns the
   count. */
static size_t list(hud_layout *layout, hud_store *store, const hud_style *style, struct text_engine *engine,
                   struct image_library *images, hud_handle window)
{
    size_t count = 0, parent = NO_PARENT;
    hud_handle node = store_first_child(store, window);
    uint16_t button = widgets_type(HUD_STR("button"))->id;

    while (store_exists(store, node)) {
        add(layout, store, style, engine, images, button, node, parent, count);
        item *it = &layout->items[count];
        if (it->tabs || it->accordion)
            it->show = keep_selection(store, node, it->tabs);
        if (it->tree)
            keep_tree(store, node, layout->row_type);
        hud_handle child = listed(layout, store, count, store_first_child(store, node));
        if ((it->tab && !is_true(store, node, HUD_KEY_SELECTED_MARK)) || (it->fold && !it->unfolded))
            child = HUD_NO_HANDLE;
        if (store_exists(store, child)) {
            parent = count++;
            node = child;
            continue;
        }
        count++;
        node = listed(layout, store, parent, store_next_sibling(store, node));
        while (!store_exists(store, node) && parent != NO_PARENT) {
            size_t up = layout->items[parent].parent;
            node = listed(layout, store, up, store_next_sibling(store, layout->placed[parent].node));
            parent = up;
        }
    }
    return count;
}

/* Adds a child's natural size to its dock. Centre sections sit side by side;
   each edge section, from the last, wraps what is inside it. */
static void measure_in_dock(item *dock, const item *it)
{
    if (it->area == HUD_AREA_CENTER) {
        dock->sum[0] += it->natural[0];
        dock->max[1] = max_of(dock->max[1], it->natural[1]);
        return;
    }
    int d = axis_of[it->area];
    float take = it->natural[d] + dock->gap;
    dock->add[d] += take;
    dock->least[d] += take;
    dock->least[1 - d] = max_of(dock->least[1 - d], it->natural[1 - d]);
    if (at_start[it->area])
        dock->before[d] += take;
}

/* Works out natural sizes, children before their parents. A canvas holds
   its children where they are, from its top left. */
static void measure(hud_layout *layout, size_t count)
{
    for (size_t i = count; i-- > 0;) {
        item *it = &layout->items[i];
        item *p = it->parent == NO_PARENT ? NULL : &layout->items[it->parent];

        float centre[2] = {it->centres ? it->sum[0] + it->gap * (float)(it->centres - 1) : 0, it->max[1]};
        /* An edge section is kept within its limits along its axis, unless
           they bound its open size instead. */
        int limited = p && p->dock && !it->opens ? axis_of[it->area] : -1;
        for (int a = 0; a < 2; a++) {
            it->content[a] = it->max[a];
            if (it->direction == a && it->children)
                it->content[a] = it->sum[a] + it->gap * (float)(it->children - 1);
            if (it->dock)
                it->content[a] = max_of(centre[a] + it->add[a], it->least[a]);
            /* A row has its title before its children, and is as high as both. */
            if (it->row)
                it->content[a] = a ? max_of(it->content[1], it->title[1])
                                   : it->title[0] + (it->children ? it->gap + it->content[0] : 0);
            /* A tabs node holds its strip above its page, which has its padding. */
            if (it->tabs)
                it->content[a] = a ? it->max[1] + it->page[1] : max_of(it->sum[0], it->page[0]);
            /* Along an axis it scrolls, a scroll wants no length of its own. */
            /* A fold's content shows below its title as far as it is open. */
            float shown = it->unfolded ? 2 * it->padding + it->content[a] : 0;
            float own = it->set[a] >= 0              ? it->set[a]
                        : (it->scrolls >> a) & 1 ? 0
                        : it->tab                ? it->title[a]
                        : it->tabs               ? it->content[a]
                        : it->fold               ? (a ? it->title[1] + it->part * shown : max_of(it->title[0], shown))
                        : it->row && a           ? it->padding + it->content[1]
                                                  : 2 * it->padding + it->content[a];
            if (a == limited)
                own = max_of(it->low, min_of(own, it->high));
            it->natural[a] = own + 2 * it->margin + lines_along(it->lines, a, layout->line);
        }
        if (it->tabs)
            it->strip = it->max[1];
        if (it->row)
            it->lead += it->title[0] + it->gap;
        if (!p)
            continue;
        /* A row is one of its tree's, not part of what holds it. */
        if (it->row) {
            item *tree = &layout->items[it->tree_at];
            p->nodes += it->nodes;
            tree->children++;
            tree->sum[1] += it->natural[1];
            tree->max[0] = max_of(tree->max[0], it->natural[0]);
            continue;
        }
        /* The tabs after the selected one are measured before it. */
        if (p->tabs && i == p->chosen) {
            p->after = p->sum[0];
            p->chosen_width = it->natural[0];
            for (int a = 0; a < 2; a++)
                p->page[a] = it->content[a] + 2 * it->padding;
        }
        p->children++;
        p->nodes += it->nodes;
        if (it->grow > 0)
            p->grow_total += it->grow;
        if (p->dock) {
            measure_in_dock(p, it);
            continue;
        }
        if (it->first)
            p->lead += it->natural[0] + p->gap;
        for (int a = 0; a < 2; a++) {
            p->sum[a] += it->natural[a];
            p->max[a] = max_of(p->max[a], it->at[a] + it->natural[a]);
        }
    }
}

/* Where a child of a dock goes, with its margin and lines: edge sections take
   space from the edges in order, and centre sections share what is left
   side by side, by their shares, or evenly if those add up to none. */
static void slot_in_dock(item *dock, item *it, float pos[2], float size[2])
{
    if (it->area == HUD_AREA_CENTER) {
        float space = max_of(0, dock->centre_size[0] - dock->gap * (float)(dock->centres - 1));
        float share = dock->weights > 0 ? space * it->user / dock->weights : space / (float)dock->centres;
        it->share = share;
        pos[0] = dock->cursor;
        size[0] = share;
        dock->cursor += share + dock->gap;
        pos[1] = dock->centre_pos[1];
        size[1] = dock->centre_size[1];
        return;
    }
    int d = axis_of[it->area], o = 1 - d;
    float take = it->natural[d];
    pos[o] = dock->free_pos[o];
    size[o] = max_of(0, dock->free_size[o]);
    size[d] = take;
    pos[d] = at_start[it->area] ? dock->free_pos[d] : dock->free_pos[d] + dock->free_size[d] - take;
    if (at_start[it->area])
        dock->free_pos[d] += take + dock->gap;
    dock->free_size[d] -= take + dock->gap;
}

/* Places an edge section that opens, from its slot in the dock: sets *shown
   to what shows of it, which an overlay extends from its closed size over
   its neighbours, and its own place to its open size from the left or top of
   that, where what is in it is arranged. So the icons at the start of its
   rows show on either side of a window. */
static void place_opening(item *it, hud_rect *shown)
{
    int d = axis_of[it->area];
    float start = it->pos[d], size = it->size[d];
    if (it->overlay) {
        if (!at_start[it->area])
            start -= it->shown - size;
        size = it->shown;
    }
    *shown = d ? (hud_rect){it->pos[0], start, it->size[0], size} : (hud_rect){start, it->pos[1], size, it->size[1]};
    it->pos[d] = start;
    it->size[d] = it->open;
}

/* The width or height a scroll's bars take of it, along the axis: the bar
   along the other axis takes a strip BAR_WIDTH across it. */
static float strip_of(unsigned bars, int axis)
{
    return (bars >> (1 - axis)) & 1 ? BAR_WIDTH : 0;
}

/* Works out which bars a scroll shows: one along each axis it scrolls that
   its content is longer than its view on, unless it has bar false. Each
   bar's strip shortens the view across it, so may call for the other bar.
   Bars are only added, so this settles within three passes: none, one and
   both. Then works out its view, which is its size less its bars' strips,
   how far its content can move along each axis, and keeps its position
   within that. */
static void fit_scroll(item *it, hud_placed *placed)
{
    for (int pass = 0; pass < 3 && it->bar; pass++) {
        unsigned need = 0;
        for (int a = 0; a < 2; a++)
            if ((it->scrolls >> a) & 1 && it->content[a] + 2 * it->padding > it->size[a] - strip_of(it->bars, a))
                need |= 1u << a;
        if (need == it->bars)
            break;
        it->bars = need;
    }
    for (int a = 0; a < 2; a++) {
        placed->strip[a] = strip_of(it->bars, a);
        it->view[a] = max_of(0, it->size[a] - placed->strip[a]);
        float range = (it->scrolls >> a) & 1 ? max_of(0, it->content[a] + 2 * it->padding - it->view[a]) : 0;
        placed->range[a] = range;
        it->offset[a] = max_of(0, min_of(it->offset[a], range));
    }
}

/* Works out how far a tabs node's strip can move, keeps its position within
   that, moving it first just enough to show the selected tab if it is to,
   and starts the strip at its left. */
static void fit_strip(item *it, hud_placed *placed)
{
    float range = max_of(0, it->sum[0] - it->size[0]);
    if (it->show && it->chosen != NO_PARENT) {
        float end = it->sum[0] - it->after, start = end - it->chosen_width;
        if (end > it->offset[0] + it->size[0])
            it->offset[0] = end - it->size[0];
        if (start < it->offset[0])
            it->offset[0] = start;
    }
    it->offset[0] = max_of(0, min_of(it->offset[0], range));
    placed->range[0] = range;
    it->cursor = it->pos[0];
}

/* Places every node within the area given to the window's children, parents
   before their children. A tab is placed as its title, along its tabs
   node's strip, and its page below that. */
static void place(hud_layout *layout, size_t count, const float area_pos[2], const float area_size[2])
{
    float line = layout->line;
    for (size_t i = 0; i < count; i++) {
        item *it = &layout->items[i];
        item *p = it->parent == NO_PARENT ? NULL : &layout->items[it->parent];
        float pos[2], size[2]; /* with its margin and lines */
        if (p && p->dock)
            slot_in_dock(p, it, pos, size);
        if (p && p->tabs) {
            pos[0] = p->cursor - p->offset[0];
            size[0] = it->natural[0];
            p->cursor += size[0];
            pos[1] = p->pos[1];
            size[1] = p->strip;
        }
        /* A row is placed below the row before it in its tree. */
        if (it->row) {
            item *tree = &layout->items[it->tree_at];
            pos[0] = tree->pos[0] + tree->padding;
            size[0] = max_of(0, tree->size[0] - 2 * tree->padding);
            pos[1] = tree->cursor;
            size[1] = it->natural[1];
            tree->cursor += size[1] + tree->gap;
        }
        for (int a = 0; a < 2 && !(p && (p->dock || p->tabs)) && !it->row; a++) {
            if (!p) {
                pos[a] = area_pos[a];
                size[a] = area_size[a];
                continue;
            }
            float inner = max_of(0, (p->scrolls ? p->view[a] : p->size[a]) - 2 * p->padding);
            if (p->canvas) {
                size[a] = it->natural[a];
                pos[a] = p->pos[a] + p->padding + it->at[a];
            } else if (p->centre && p->direction != a) {
                size[a] = it->natural[a];
                pos[a] = p->pos[a] + (p->size[a] - size[a]) / 2;
            } else if (p->direction == a) {
                size[a] = it->natural[a];
                if (it->grow > 0)
                    size[a] += max_of(0, inner - p->content[a]) * it->grow / p->grow_total;
                float *at = it->first ? &p->start : &p->cursor;
                pos[a] = *at;
                *at += size[a] + p->gap;
            } else {
                /* Across a scroll that also scrolls that way, as wide as the widest. */
                size[a] = it->set[a] >= 0 ? it->natural[a] : inner;
                if (it->set[a] < 0 && (p->scrolls >> a) & 1)
                    size[a] = max_of(inner, p->content[a]);
                pos[a] = p->pos[a] + p->padding;
            }
            pos[a] -= p->offset[a];
        }
        for (int a = 0; a < 2; a++) {
            unsigned start = a ? HUD_AREA_TOP : HUD_AREA_LEFT;
            it->pos[a] = pos[a] + it->margin + ((it->lines >> start) & 1 ? line : 0);
            it->size[a] = max_of(0, size[a] - 2 * it->margin - lines_along(it->lines, a, line));
        }
        hud_rect shown = {it->pos[0], it->pos[1], it->size[0], it->size[1]};
        if (it->opens)
            place_opening(it, &shown);
        if (it->scrolls)
            fit_scroll(it, &layout->placed[i]);
        if (it->tabs)
            fit_strip(it, &layout->placed[i]);
        if (it->tab) {
            it->pos[0] = p->pos[0];
            it->pos[1] = p->pos[1] + p->strip;
            it->size[0] = p->size[0];
            it->size[1] = max_of(0, p->size[1] - p->strip);
        }
        /* A fold is placed as its title, and its content is arranged below
           that, in the rest of its place, or while it slides, as high as it
           wants, cut to its place. */
        if (it->fold) {
            it->shown = it->size[1];
            shown.height = min_of(it->title[1], it->size[1]);
            it->pos[1] += shown.height;
            it->size[1] = it->slide ? 2 * it->padding + it->content[1] : max_of(0, it->size[1] - shown.height);
        }
        if (it->direction >= 0) {
            int d = it->direction;
            it->cursor = it->pos[d] + it->padding;
            if (it->centre && it->grow_total == 0 && !it->row)
                it->cursor = it->pos[d] + (it->size[d] - it->content[d]) / 2;
            it->start = it->cursor;
            it->cursor += it->lead;
        }
        if (it->dock) {
            for (int a = 0; a < 2; a++) {
                it->free_pos[a] = it->pos[a] + it->padding;
                it->free_size[a] = max_of(0, it->size[a] - 2 * it->padding);
                it->centre_pos[a] = it->free_pos[a] + it->before[a];
                it->centre_size[a] = max_of(0, it->free_size[a] - it->add[a]);
            }
            it->cursor = it->centre_pos[0];
        }
        layout->placed[i].rect = shown;
    }
}

static int by_elevation(const void *a, const void *b)
{
    const ranked *x = a, *y = b;
    if (x->elevation != y->elevation)
        return x->elevation < y->elevation ? -1 : 1;
    return x->index < y->index ? -1 : x->index > y->index;
}

/* Sorts the child list that starts at *first, linked by next, by elevation,
   those below 0 counting as 0 and equal ones keeping their order, unless
   none is raised. */
static void sort_children(hud_layout *layout, size_t *first, size_t *next)
{
    const item *items = layout->items;
    size_t c = *first;
    while (c != NO_PARENT && !(items[c].elevation > 0))
        c = next[c];
    if (c == NO_PARENT)
        return;

    size_t n = 0;
    for (c = *first; c != NO_PARENT; c = next[c])
        layout->ranks[n++] = (ranked){items[c].elevation > 0 ? items[c].elevation : 0, c};
    qsort(layout->ranks, n, sizeof *layout->ranks, by_elevation);
    *first = layout->ranks[0].index;
    for (size_t k = 0; k + 1 < n; k++)
        next[layout->ranks[k].index] = layout->ranks[k + 1].index;
    next[layout->ranks[n - 1].index] = NO_PARENT;
}

/* Puts the list in the order it is drawn and clicked in: each node followed
   by everything in it, and the children of each node sorted by
   sort_children. */
static void order_by_elevation(hud_layout *layout, size_t count)
{
    if (layout->spare_capacity < layout->capacity) {
        layout->spare_capacity = layout->capacity;
        layout->spare_items = hud_realloc(layout->spare_items, layout->capacity, sizeof *layout->spare_items);
        layout->spare_placed = hud_realloc(layout->spare_placed, layout->capacity, sizeof *layout->spare_placed);
        layout->links = hud_realloc(layout->links, 3 * layout->capacity + 1, sizeof *layout->links);
        layout->ranks = hud_realloc(layout->ranks, layout->capacity, sizeof *layout->ranks);
    }
    item *items = layout->items;
    hud_placed *placed = layout->placed;
    /* The first child of each node, and of the window at count, and the
       next sibling of each, in the host's order. */
    size_t *first = layout->links, *next = first + count + 1, *where = next + count;
    for (size_t i = 0; i <= count; i++)
        first[i] = NO_PARENT;
    for (size_t i = count; i-- > 0;) {
        size_t parent = items[i].parent == NO_PARENT ? count : items[i].parent;
        next[i] = first[parent];
        first[parent] = i;
    }
    for (size_t i = 0; i <= count; i++)
        sort_children(layout, &first[i], next);

    size_t n = 0;
    for (size_t i = first[count]; i != NO_PARENT;) {
        where[i] = n;
        layout->spare_items[n] = items[i];
        layout->spare_placed[n++] = placed[i];
        if (first[i] != NO_PARENT) {
            i = first[i];
            continue;
        }
        while (i != NO_PARENT && next[i] == NO_PARENT)
            i = items[i].parent;
        if (i != NO_PARENT)
            i = next[i];
    }
    for (size_t k = 0; k < count; k++) {
        item *it = &layout->spare_items[k];
        hud_placed *p = &layout->spare_placed[k];
        if (it->parent != NO_PARENT)
            it->parent = where[it->parent];
        if (it->next_centre != NO_PARENT)
            it->next_centre = where[it->next_centre];
        if (p->clip != HUD_NO_CLIP)
            p->clip = where[p->clip];
    }
    layout->items = layout->spare_items;
    layout->placed = layout->spare_placed;
    layout->spare_items = items;
    layout->spare_placed = placed;
}

/* Handles */

/* Where the handle of node i of the last arrange is: the axis it moves
   along, where its line is on that axis, and the line, without thickness,
   along the side it runs. An edge section's line is in the middle of its
   divider, or at its edge without one, and a centre section's is midway to
   the next. Returns false if it has none. */
static bool handle_of(const hud_layout *layout, size_t i, int *axis, float *at, hud_rect *line)
{
    const item *it = &layout->items[i];
    if (!it->resizable || it->parent == NO_PARENT || !layout->items[it->parent].dock)
        return false;
    hud_rect r = layout->placed[i].rect;
    if (it->area == HUD_AREA_CENTER) {
        if (it->next_centre == NO_PARENT)
            return false;
        *axis = 0;
        *at = (r.x + r.width + layout->placed[it->next_centre].rect.x) / 2;
    } else {
        int d = axis_of[it->area];
        float pos = d ? r.y : r.x, size = d ? r.height : r.width, divider = it->lines ? layout->line / 2 : 0;
        *axis = d;
        *at = at_start[it->area] ? pos + size + divider : pos - divider;
    }
    *line = *axis == 0 ? (hud_rect){*at, r.y, 0, r.height} : (hud_rect){r.x, *at, r.width, 0};
    return true;
}

static bool inside(hud_rect r, float x, float y)
{
    return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

/* Where a node's content shows: its rectangle, less a scroll's bars. */
static hud_rect view_of(const hud_placed *p)
{
    return (hud_rect){p->rect.x, p->rect.y, max_of(0, p->rect.width - p->strip[0]),
                      max_of(0, p->rect.height - p->strip[1])};
}

/* The index of the topmost node at x, y, within what cuts it, and within
   the view of a scroll that does, or the count if there is none. */
static size_t top_at(const hud_layout *layout, float x, float y)
{
    for (size_t k = layout->count; k-- > 0;) {
        if (!inside(layout->placed[k].rect, x, y))
            continue;
        size_t clip = layout->placed[k].clip;
        while (clip != HUD_NO_CLIP && inside(view_of(&layout->placed[clip]), x, y))
            clip = layout->placed[clip].clip;
        if (clip == HUD_NO_CLIP)
            return k;
    }
    return layout->count;
}

/* Whether something covers the handle of section i at x, y: the topmost
   node there, within what cuts it, is not in the section's dock, or is in
   something raised within the dock other than the section. */
static bool covered(const hud_layout *layout, size_t i, float x, float y)
{
    size_t top = top_at(layout, x, y);
    size_t dock = layout->items[i].parent;
    for (size_t k = top; k != dock; k = layout->items[k].parent)
        if (k >= layout->count || (k != i && layout->items[k].elevation > 0))
            return true;
    return false;
}

/* The index of the node in the last arrange, or NO_PARENT. */
static size_t index_of(const hud_layout *layout, hud_handle node)
{
    for (size_t i = 0; i < layout->count; i++)
        if (hud_handle_equal(layout->placed[i].node, node))
            return i;
    return NO_PARENT;
}

/* The value within lo and hi, which are first widened to include 0, so a
   section beyond a limit can always move back towards it. */
static float limit(float value, float lo, float hi)
{
    return max_of(min_of(lo, 0), min_of(value, max_of(hi, 0)));
}

hud_handle layout_handle_at(const hud_layout *layout, float x, float y, int *axis, float *offset)
{
    size_t found = NO_PARENT;
    for (size_t i = 0; i < layout->count; i++) {
        int a;
        float at;
        hud_rect line;
        if (!handle_of(layout, i, &a, &at, &line))
            continue;
        float along = a ? y : x, across = a ? x : y, start = a ? line.x : line.y;
        float length = a ? line.width : line.height;
        if (along - at >= -GRAB && along - at <= GRAB && across >= start && across < start + length &&
            !covered(layout, i, x, y)) {
            found = i;
            *axis = a;
            *offset = along - at;
        }
    }
    return found == NO_PARENT ? HUD_NO_HANDLE : layout->placed[found].node;
}

bool layout_drag(const hud_layout *layout, hud_store *store, hud_handle section, float at)
{
    size_t i = index_of(layout, section);
    int axis;
    float line_at;
    hud_rect line;
    if (i == NO_PARENT || !handle_of(layout, i, &axis, &line_at, &line))
        return false;
    const item *it = &layout->items[i], *dock = &layout->items[it->parent];
    float move = at - line_at;
    if (it->area == HUD_AREA_CENTER) {
        /* The line between two centre sections moves, and the others keep
           their shares. */
        const item *next = &layout->items[it->next_centre];
        float a = layout->placed[i].rect.width, b = layout->placed[it->next_centre].rect.width;
        move = limit(move, max_of(it->low - a, b - next->high), min_of(it->high - a, b - next->low));
        float pair = it->user + next->user, shares = it->share + next->share;
        if (move == 0 || !(pair > 0) || !(shares > 0))
            return false;
        store_set(store, section, HUD_KEY_USER_SIZE, hud_number(pair * (it->share + move) / shares));
        store_set(store, layout->placed[it->next_centre].node, HUD_KEY_USER_SIZE,
                  hud_number(pair * (next->share - move) / shares));
        return true;
    }
    /* An edge section grows into the centre, and stops at the centre's min.
       An overlay reaches over the centre, up to its far side. */
    float size = axis ? layout->placed[i].rect.height : layout->placed[i].rect.width;
    if (!at_start[it->area])
        move = -move;
    float room = dock->centre_size[axis] - (axis == 0 ? dock->centre_min : 0);
    if (it->overlay)
        room = dock->centre_size[axis] + it->closed - size;
    move = limit(move, it->low - size, min_of(it->high - size, room));
    if (move == 0)
        return false;
    store_set(store, section, it->opens ? HUD_KEY_OPEN_USER_SIZE : HUD_KEY_USER_SIZE, hud_number(size + move));
    return true;
}

void layout_restore(const hud_layout *layout, hud_store *store, hud_handle section)
{
    size_t i = index_of(layout, section);
    if (i == NO_PARENT)
        return;
    store_set(store, section, layout->items[i].opens ? HUD_KEY_OPEN_USER_SIZE : HUD_KEY_USER_SIZE, hud_none());
    if (layout->items[i].area != HUD_AREA_CENTER || layout->items[i].parent == NO_PARENT)
        return;
    for (size_t k = 0; k < layout->count; k++)
        if (layout->items[k].parent == layout->items[i].parent && layout->items[k].area == HUD_AREA_CENTER)
            store_set(store, layout->placed[k].node, HUD_KEY_USER_SIZE, hud_none());
}

/* Bars */

/* Where the bar of scroll i along the axis is, if it shows one: its strip
   along its right or bottom edge, BAR_WIDTH wide and as long as its view,
   so short of the corner when it shows both. Sets *bar to it, and *out to
   its thumb, which keeps BAR_INSET from the bar's sides. */
static bool bar_of(const hud_layout *layout, size_t i, int axis, hud_rect *bar, hud_bar *out)
{
    const item *it = &layout->items[i];
    if (!(it->bars >> axis & 1))
        return false;
    hud_rect r = layout->placed[i].rect, v = view_of(&layout->placed[i]);
    *bar = axis ? (hud_rect){v.x + v.width, r.y, BAR_WIDTH, v.height}
                : (hud_rect){r.x, v.y + v.height, v.width, BAR_WIDTH};
    float view = axis ? v.height : v.width, range = layout->placed[i].range[axis];
    float start = (axis ? bar->y : bar->x) + BAR_INSET;
    float length = max_of(0, (axis ? bar->height : bar->width) - 2 * BAR_INSET);
    float thumb = min_of(length, max_of(BAR_MIN_THUMB, length * view / (view + range)));
    *out = (hud_bar){layout->placed[i].node, axis, start, length,
                     start + (length - thumb) * it->offset[axis] / range, thumb, false};
    return true;
}

hud_bar layout_bar_at(const hud_layout *layout, float x, float y)
{
    hud_bar found = {.node = HUD_NO_HANDLE};
    size_t top = layout->count;
    bool topped = false;
    for (size_t i = 0; i < layout->count; i++) {
        for (int a = 0; a < 2; a++) {
            hud_rect r;
            hud_bar bar;
            if (!bar_of(layout, i, a, &r, &bar))
                continue;
            if (!inside(r, x, y) && !layout->items[i].held[a])
                continue;
            if (!topped) {
                top = top_at(layout, x, y);
                topped = true;
            }
            /* Nothing outside the scroll covers it there. */
            bar.over = inside(r, x, y) && top >= i && top < i + layout->items[i].nodes;
            if (layout->items[i].held[a])
                return bar;
            if (bar.over)
                found = bar;
        }
    }
    return found;
}

hud_bar layout_wheel_at(const hud_layout *layout, float x, float y)
{
    hud_bar bar = layout_bar_at(layout, x, y);
    if (bar.over)
        return bar;
    for (size_t i = layout->count; i-- > 0;) {
        const item *it = &layout->items[i];
        hud_rect r = layout->placed[i].rect;
        if (!it->tabs || !(layout->placed[i].range[0] > 0) || !inside((hud_rect){r.x, r.y, r.width, it->strip}, x, y))
            continue;
        size_t top = top_at(layout, x, y);
        if (top == i || (top < layout->count && layout->items[top].parent == i))
            return (hud_bar){.node = layout->placed[i].node, .over = true};
    }
    return (hud_bar){.node = HUD_NO_HANDLE};
}

/* Finds the handle to highlight, hovered or pressed, and the last node
   within its dock, after which it is drawn. */
static void find_highlight(hud_layout *layout, size_t count)
{
    layout->highlight = layout->highlight_after = NO_PARENT;
    int axis;
    float at;
    for (size_t i = 0; layout->active && i < count; i++) {
        if (!layout->items[i].active || !handle_of(layout, i, &axis, &at, &layout->highlight_line))
            continue;
        size_t dock = layout->items[i].parent;
        layout->highlight = i;
        layout->highlight_after = dock + layout->items[dock].nodes - 1;
        return;
    }
}

/* Drops the window's keyboard focus from a node that is no longer placed or
   can no longer have it, and finds the node with the focus ring: the focus,
   or its selected item where it has one, while it was last moved by a key
   and the window is active. The ring is drawn after the last node within
   the focus, and cut as the node it is around is. */
static void keep_focus(hud_layout *layout, hud_store *store, hud_handle window, size_t count)
{
    layout->ring = layout->ring_after = layout->ring_cut = NO_PARENT;
    const hud_value *focus = store_get(store, window, HUD_KEY_FOCUS);
    if (!focus || focus->type != HUD_VALUE_HANDLE || hud_handle_equal(focus->as.handle, HUD_NO_HANDLE))
        return;
    size_t i = 0;
    while (i < count && !hud_handle_equal(layout->placed[i].node, focus->as.handle))
        i++;
    if (i == count || !layout->placed[i].focusable) {
        store_set(store, window, HUD_KEY_FOCUS, hud_handle_value(HUD_NO_HANDLE));
        return;
    }
    if (is_true(store, window, HUD_KEY_FOCUS_KEYBOARD) && is_true(store, window, HUD_KEY_ACTIVE)) {
        layout->ring = layout->ring_cut = i;
        layout->ring_after = i + layout->items[i].nodes - 1;
        const hud_value *selected = store_get(store, layout->placed[i].node, HUD_KEY_SELECTED);
        for (size_t k = i + 1; selected && selected->type == HUD_VALUE_HANDLE && k <= layout->ring_after; k++)
            if (hud_handle_equal(layout->placed[k].node, selected->as.handle))
                layout->ring = layout->ring_cut = k;
    }
}

/* Lists the sections that open. */
static void find_openings(hud_layout *layout, size_t count)
{
    size_t found = layout->opening_count;
    layout->opening_count = 0;
    if (!found)
        return;
    if (layout->opening_capacity < found) {
        layout->opening_capacity = found;
        layout->openings = hud_realloc(layout->openings, found, sizeof *layout->openings);
    }
    for (size_t i = 0; i < count; i++)
        if (layout->items[i].opens || layout->items[i].fold)
            layout->openings[layout->opening_count++] = i;
}

/* Keeps each scroll's position as placed, where the store has one beyond
   its range, and each tabs node's strip's, where it differs. */
static void keep_positions(const hud_layout *layout, hud_store *store, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const item *it = &layout->items[i];
        if (it->tabs && number(store, layout->placed[i].node, HUD_KEY_SCROLL_X, 0) != it->offset[0])
            store_set(store, layout->placed[i].node, HUD_KEY_SCROLL_X, hud_number(it->offset[0]));
        for (int a = 0; it->scrolls && a < 2; a++) {
            uint16_t key = (uint16_t)(HUD_KEY_SCROLL_X + a);
            const hud_value *value = store_get(store, layout->placed[i].node, key);
            if (value && value->type == HUD_VALUE_NUMBER && (float)value->as.number != it->offset[a])
                store_set(store, layout->placed[i].node, key, hud_number(it->offset[a]));
        }
    }
}

const hud_placed *layout_arrange(hud_layout *layout, hud_store *store, const hud_style *style,
                                 struct text_engine *engine, struct image_library *images, float scale,
                                 hud_handle window, bool final, size_t *count)
{
    *count = layout->count = layout->opening_count = 0;
    if (store_type(store, window) != HUD_WINDOW_TYPE)
        return layout->placed;

    /* A whole number of pixels, at least one, so every line is as thick. */
    float pixels = (float)(int)(scale + 0.5f);
    layout->line = scale > 0 ? (pixels >= 1 ? pixels : 1) / scale : 1;
    layout->raised = false;
    layout->active = false;
    layout->final = final;
    layout->row_type = widgets_type(HUD_STR("tree_item"))->id;

    /* Sections are part of the window, so they reach its edges by default. */
    bool sections = store_type(store, store_first_child(store, window)) == layout_dock_type.id;
    float padding = styled(style, store, &style_window_type, window, HUD_KEY_PADDING, sections ? 0 : HUD_DEFAULT_SPACING);
    hud_value color = style_get(style, store, &style_window_type, window, HUD_KEY_COLOR);
    layout->color = color.type == HUD_VALUE_NUMBER ? (uint32_t)color.as.number : PRIMITIVES_TEXT_COLOR;
    float pos[2] = {padding, padding};
    float size[2] = {max_of(0, number(store, window, HUD_KEY_WIDTH, 0) - 2 * padding),
                     max_of(0, number(store, window, HUD_KEY_HEIGHT, 0) - 2 * padding)};
    *count = layout->count = list(layout, store, style, engine, images, window);
    measure(layout, *count);
    place(layout, *count, pos, size);
    keep_positions(layout, store, *count);
    if (layout->raised)
        order_by_elevation(layout, *count);
    find_highlight(layout, *count);
    keep_focus(layout, store, window, *count);
    find_openings(layout, *count);
    return layout->placed;
}

float layout_line(const hud_layout *layout)
{
    return layout->line;
}

const size_t *layout_openings(const hud_layout *layout, size_t *count)
{
    *count = layout->opening_count;
    return layout->openings;
}

void layout_opened(hud_store *store, hud_handle section, bool was)
{
    const hud_type *type = widgets_type_by_id(store_type(store, section));
    bool fold = type && hud_str_equal(type->name, HUD_STR("accordion_item"));
    if (!store_get(store, section, HUD_KEY_OPEN_SIZE) && !fold)
        store_set(store, section, HUD_KEY_OPENING, hud_none());
    else if (is_true(store, section, HUD_KEY_OPEN) != was && !store_get(store, section, HUD_KEY_OPENING))
        store_set(store, section, HUD_KEY_OPENING, hud_number(was ? 1 : 0));
}

size_t layout_end(const hud_layout *layout, size_t index)
{
    return index < layout->count ? index + layout->items[index].nodes : index;
}

hud_handle layout_drop_before(const hud_layout *layout, size_t index, float x, float y, hud_rect *line)
{
    *line = (hud_rect){0, 0, 0, 0};
    if (index >= layout->count || layout->items[index].direction < 0 || layout->items[index].centre)
        return HUD_NO_HANDLE;
    const item *it = &layout->items[index];
    int d = it->direction;
    hud_rect r = layout->placed[index].rect;
    float start = d ? r.y : r.x, length = d ? r.height : r.width, at = d ? y : x;
    /* The children around the pointer: the first whose middle it has not
       passed, and the last whose middle it has. */
    size_t before = NO_PARENT, after = NO_PARENT;
    float before_start = 0, after_end = 0, before_middle = 0, after_middle = 0;
    for (size_t k = index + 1; k < index + it->nodes; k++) {
        if (layout->items[k].parent != index)
            continue;
        hud_rect c = layout->placed[k].rect;
        float c_start = d ? c.y : c.x, c_length = d ? c.height : c.width, middle = c_start + c_length / 2;
        if (middle > at && (before == NO_PARENT || middle < before_middle)) {
            before = k;
            before_start = c_start;
            before_middle = middle;
        } else if (middle <= at && (after == NO_PARENT || middle > after_middle)) {
            after = k;
            after_end = c_start + c_length;
            after_middle = middle;
        }
    }
    /* Midway between them, or half a gap beyond the one there is, kept a
       unit inside the row or column. */
    float place = start + it->padding;
    if (before != NO_PARENT && after != NO_PARENT)
        place = (after_end + before_start) / 2;
    else if (before != NO_PARENT)
        place = before_start - it->gap / 2;
    else if (after != NO_PARENT)
        place = after_end + it->gap / 2;
    place = max_of(start + 1, min_of(place, start + length - 1));
    float across = (d ? r.x : r.y) + it->padding, span = max_of(0, (d ? r.width : r.height) - 2 * it->padding);
    *line = d ? (hud_rect){across, place, span, 0} : (hud_rect){place, across, 0, span};
    return before == NO_PARENT ? HUD_NO_HANDLE : layout->placed[before].node;
}

/* Drawing */

/* Draws the lines, each line thick, on the sides of a dock's child. The top
   and bottom ones run across the left and right ones. */
static void draw_lines(const hud_style *style, struct hud_paint *paint, unsigned lines, hud_rect r, float line)
{
    float left = lines & LINE_AT(HUD_AREA_LEFT) ? line : 0, right = lines & LINE_AT(HUD_AREA_RIGHT) ? line : 0;
    float x = r.x - left, width = r.width + left + right;
    if (lines & LINE_AT(HUD_AREA_TOP))
        primitives_draw_line(style, paint, (hud_rect){x, r.y - line, width, line});
    if (lines & LINE_AT(HUD_AREA_BOTTOM))
        primitives_draw_line(style, paint, (hud_rect){x, r.y + r.height, width, line});
    if (left > 0)
        primitives_draw_line(style, paint, (hud_rect){r.x - line, r.y, line, r.height});
    if (right > 0)
        primitives_draw_line(style, paint, (hud_rect){r.x + r.width, r.y, line, r.height});
}

void layout_draw(const hud_layout *layout, const hud_store *store, const hud_style *style, struct hud_paint *paint,
                 size_t index)
{
    if (index >= layout->count)
        return;
    const item *it = &layout->items[index];
    const hud_placed *placed = &layout->placed[index];
    /* A node deleted since it was arranged still cuts. */
    const hud_type *type = type_of(store_type(store, placed->node));
    if (!type)
        type = it->dock ? &layout_dock_type : &layout_panel_type;
    if (it->opacity < 1)
        primitives_draw_fade(paint, it->opacity, index + it->nodes);
    if (it->lines && !it->over)
        draw_lines(style, paint, it->lines, placed->rect, layout->line);
    if (it->slide) {
        hud_placed cut = *placed;
        cut.rect.height = it->shown;
        primitives_draw_cut(store, style, type, paint, cut, 0);
    }
    if (it->tabs) {
        /* The background is its strip's. */
        hud_placed strip = *placed;
        strip.rect.height = min_of(it->strip, strip.rect.height);
        primitives_draw_cut(store, style, type, paint, *placed, 0);
        primitives_draw_box(store, style, type, paint, strip);
    } else if (it->cuts) {
        primitives_draw_cutting_box(store, style, type, paint, *placed, it->elevation);
        /* A scroll's content is cut short of its bars' strips. */
        if (it->bars) {
            hud_placed view = *placed;
            view.rect = view_of(placed);
            view.radius = 0;
            primitives_draw_cut(store, style, type, paint, view, 0);
        }
    } else if (it->opens)
        primitives_draw_cut(store, style, type, paint, *placed, it->lifted ? it->elevation : 0);
}

void layout_draw_after(const hud_layout *layout, struct hud_paint *paint, size_t index)
{
    /* The bars of the scrolls that end here, the innermost first. */
    for (size_t k = index; k < layout->count && k + layout->items[k].nodes - 1 == index; k = layout->items[k].parent) {
        for (int a = 0; a < 2; a++) {
            hud_rect r;
            hud_bar bar;
            if (!bar_of(layout, k, a, &r, &bar))
                continue;
            hud_rect thumb = a ? (hud_rect){r.x + BAR_INSET, bar.thumb, BAR_WIDTH - 2 * BAR_INSET, bar.thumb_length}
                               : (hud_rect){bar.thumb, r.y + BAR_INSET, bar.thumb_length, BAR_WIDTH - 2 * BAR_INSET};
            primitives_draw_thumb(paint, layout->placed, k, thumb, layout->items[k].lit[a]);
        }
    }
    if (index == layout->ring_after && index < layout->count)
        primitives_draw_focus_ring(paint, layout->placed, layout->ring_cut, layout->ring);
    if (index == layout->highlight_after && index < layout->count)
        primitives_draw_highlight(paint, layout->placed, layout->highlight, layout->highlight_line);
}
