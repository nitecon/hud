#include "layout.h"
#include "layout_types.h"
#include "primitives.h"
#include "store.h"
#include "widgets.h"

#include <stdlib.h>

static const hud_type *const types[] = {
    &layout_row_type,
    &layout_column_type,
    &layout_panel_type,
    &layout_dock_type,
    &layout_canvas_type,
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

/* Working data for one node. Axis 0 is horizontal, axis 1 vertical. */
typedef struct {
    size_t parent;   /* index in the list, or NO_PARENT for the window's children */
    int direction;   /* the axis a row, column or button runs along, otherwise -1 */
    bool centre;     /* a button: its children, as a group, are centred */
    bool cuts;       /* a panel or dock: cuts what is in it at its outline */
    bool dock, canvas;
    float elevation;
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
    /* A dock. Its content is max(centre + add, least) on each axis, which
       its edge sections build up from the centre outwards. */
    bool previous_flush; /* the last centre section listed can meet the next */
    size_t centres;
    float add[2], least[2], before[2]; /* before: what the top and left sections take */
    float free_pos[2], free_size[2];   /* the space left by the edge sections placed so far */
    float centre_pos[2], centre_size[2];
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
    free(layout);
}

static float max_of(float a, float b)
{
    return a > b ? a : b;
}

static float number(const hud_store *store, hud_handle node, uint16_t key, float fallback)
{
    const hud_value *value = store_get(store, node, key);
    return value && value->type == HUD_VALUE_NUMBER ? (float)value->as.number : fallback;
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

/* Adds the node to the end of the list, reading what measuring needs. */
static void add(hud_layout *layout, const hud_store *store, struct text_engine *engine, uint16_t button,
                hud_handle node, size_t parent, size_t index)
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
        .cuts = id == layout_panel_type.id || id == layout_dock_type.id,
        .dock = id == layout_dock_type.id,
        .canvas = id == layout_canvas_type.id,
        .elevation = number(store, node, HUD_KEY_ELEVATION, 0),
        .area = (int)number(store, node, HUD_KEY_AREA, HUD_AREA_CENTER),
        .padding = number(store, node, HUD_KEY_PADDING, type ? type->padding : 0),
        .gap = number(store, node, HUD_KEY_GAP, type ? type->gap : 0),
        .grow = number(store, node, HUD_KEY_GROW, 0),
        .margin = number(store, node, HUD_KEY_MARGIN, 0),
        .set = {number(store, node, HUD_KEY_WIDTH, -1), number(store, node, HUD_KEY_HEIGHT, -1)},
    };
    /* Its own content, such as text, is measured here, once, as if it were
       the largest of its children. */
    if (id >= HUD_PRIMITIVE_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        primitives_measure(store, engine, node, layout->line, &it->max[0], &it->max[1]);
    else if (id >= HUD_WIDGET_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        widgets_measure(store, node, &it->max[0], &it->max[1]);
    if (it->elevation > 0)
        layout->raised = true;

    hud_placed *placed = &layout->placed[index];
    placed->node = node;
    placed->clip = HUD_NO_CLIP;
    item *p = parent == NO_PARENT ? NULL : &layout->items[parent];
    if (!(p && p->dock) || it->area < HUD_AREA_CENTER || it->area > HUD_AREA_RIGHT)
        it->area = HUD_AREA_CENTER;
    if (p && p->canvas) {
        it->at[0] = number(store, node, HUD_KEY_X, 0);
        it->at[1] = number(store, node, HUD_KEY_Y, 0);
    }
    if (!p)
        return;
    placed->clip = p->cuts ? parent : layout->placed[parent].clip;
    if (p->dock)
        list_in_dock(p, it);
    /* It keeps its own width, so the others start after it. */
    if (p->direction == 0 && !p->centre && widgets_at_start(store, node)) {
        it->first = true;
        it->grow = 0;
    }
}

/* Lists the window's nodes in pre-order, without recursion. Returns the count. */
static size_t list(hud_layout *layout, const hud_store *store, struct text_engine *engine, hud_handle window)
{
    size_t count = 0, parent = NO_PARENT;
    hud_handle node = store_first_child(store, window);
    uint16_t button = widgets_type(HUD_STR("button"))->id;

    while (store_exists(store, node)) {
        add(layout, store, engine, button, node, parent, count);
        hud_handle child = store_first_child(store, node);
        if (store_exists(store, child)) {
            parent = count++;
            node = child;
            continue;
        }
        count++;
        node = store_next_sibling(store, node);
        while (!store_exists(store, node) && parent != NO_PARENT) {
            node = store_next_sibling(store, layout->placed[parent].node);
            parent = layout->items[parent].parent;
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
        for (int a = 0; a < 2; a++) {
            it->content[a] = it->max[a];
            if (it->direction == a && it->children)
                it->content[a] = it->sum[a] + it->gap * (float)(it->children - 1);
            if (it->dock)
                it->content[a] = max_of(centre[a] + it->add[a], it->least[a]);
            it->natural[a] = (it->set[a] >= 0 ? it->set[a] : 2 * it->padding + it->content[a]) + 2 * it->margin +
                             lines_along(it->lines, a, layout->line);
        }
        if (!p)
            continue;
        p->children++;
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
   evenly, side by side. */
static void slot_in_dock(item *dock, const item *it, float pos[2], float size[2])
{
    if (it->area == HUD_AREA_CENTER) {
        float share = max_of(0, dock->centre_size[0] - dock->gap * (float)(dock->centres - 1)) / (float)dock->centres;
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

/* Places every node within the area given to the window's children, parents
   before their children. */
static void place(hud_layout *layout, size_t count, const float area_pos[2], const float area_size[2])
{
    float line = layout->line;
    for (size_t i = 0; i < count; i++) {
        item *it = &layout->items[i];
        item *p = it->parent == NO_PARENT ? NULL : &layout->items[it->parent];
        float pos[2], size[2]; /* with its margin and lines */
        if (p && p->dock)
            slot_in_dock(p, it, pos, size);
        for (int a = 0; a < 2 && !(p && p->dock); a++) {
            if (!p) {
                pos[a] = area_pos[a];
                size[a] = area_size[a];
                continue;
            }
            float inner = max_of(0, p->size[a] - 2 * p->padding);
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
                size[a] = it->set[a] >= 0 ? it->natural[a] : inner;
                pos[a] = p->pos[a] + p->padding;
            }
        }
        for (int a = 0; a < 2; a++) {
            unsigned start = a ? HUD_AREA_TOP : HUD_AREA_LEFT;
            it->pos[a] = pos[a] + it->margin + ((it->lines >> start) & 1 ? line : 0);
            it->size[a] = max_of(0, size[a] - 2 * it->margin - lines_along(it->lines, a, line));
        }
        if (it->direction >= 0) {
            int d = it->direction;
            it->cursor = it->pos[d] + it->padding;
            if (it->centre && it->grow_total == 0)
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
        layout->placed[i].rect = (hud_rect){it->pos[0], it->pos[1], it->size[0], it->size[1]};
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
        if (p->clip != HUD_NO_CLIP)
            p->clip = where[p->clip];
    }
    layout->items = layout->spare_items;
    layout->placed = layout->spare_placed;
    layout->spare_items = items;
    layout->spare_placed = placed;
}

const hud_placed *layout_arrange(hud_layout *layout, const hud_store *store, struct text_engine *engine,
                                 float scale, hud_handle window, size_t *count)
{
    *count = layout->count = 0;
    if (store_type(store, window) != HUD_WINDOW_TYPE)
        return layout->placed;

    /* A whole number of pixels, at least one, so every line is as thick. */
    float pixels = (float)(int)(scale + 0.5f);
    layout->line = scale > 0 ? (pixels >= 1 ? pixels : 1) / scale : 1;
    layout->raised = false;

    /* Sections are part of the window, so they reach its edges by default. */
    bool sections = store_type(store, store_first_child(store, window)) == layout_dock_type.id;
    float padding = number(store, window, HUD_KEY_PADDING, sections ? 0 : HUD_DEFAULT_SPACING);
    float pos[2] = {padding, padding};
    float size[2] = {max_of(0, number(store, window, HUD_KEY_WIDTH, 0) - 2 * padding),
                     max_of(0, number(store, window, HUD_KEY_HEIGHT, 0) - 2 * padding)};
    *count = layout->count = list(layout, store, engine, window);
    measure(layout, *count);
    place(layout, *count, pos, size);
    if (layout->raised)
        order_by_elevation(layout, *count);
    return layout->placed;
}

float layout_line(const hud_layout *layout)
{
    return layout->line;
}

/* Drawing */

/* Draws the lines, each line thick, on the sides of a dock's child. The top
   and bottom ones run across the left and right ones. */
static void draw_lines(struct hud_paint *paint, unsigned lines, hud_rect r, float line)
{
    float left = lines & LINE_AT(HUD_AREA_LEFT) ? line : 0, right = lines & LINE_AT(HUD_AREA_RIGHT) ? line : 0;
    float x = r.x - left, width = r.width + left + right;
    if (lines & LINE_AT(HUD_AREA_TOP))
        primitives_draw_line(paint, (hud_rect){x, r.y - line, width, line});
    if (lines & LINE_AT(HUD_AREA_BOTTOM))
        primitives_draw_line(paint, (hud_rect){x, r.y + r.height, width, line});
    if (left > 0)
        primitives_draw_line(paint, (hud_rect){r.x - line, r.y, line, r.height});
    if (right > 0)
        primitives_draw_line(paint, (hud_rect){r.x + r.width, r.y, line, r.height});
}

void layout_draw(const hud_layout *layout, const hud_store *store, struct hud_paint *paint, size_t index)
{
    if (index >= layout->count)
        return;
    const item *it = &layout->items[index];
    if (it->lines)
        draw_lines(paint, it->lines, layout->placed[index].rect, layout->line);
    if (it->cuts)
        primitives_draw_cutting_box(store, paint, layout->placed[index]);
}
