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

/* How thick a divider line between two sections of a dock is. */
#define LINE 1.0f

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
    bool dock;
    int area;        /* in a dock: a hud_area */
    unsigned lines;  /* in a dock: LINE_AT each side with a divider line */
    float padding, gap, grow, margin;
    float set[2];    /* the node's own width and height, negative if not set */
    float natural[2]; /* the space it needs in its parent, with its margin and lines */
    float content[2];
    float sum[2], max[2]; /* of the children's natural sizes; in a dock, of the centre ones */
    float grow_total;     /* of the children with grow above zero */
    size_t children;
    float cursor;    /* where the next child goes along the direction, or a dock's centre */
    float pos[2], size[2];
    /* A dock. Its content is max(centre + add, least) on each axis, which
       its edge sections build up from the centre outwards. */
    bool previous_flush; /* the last centre section listed can meet the next */
    size_t centres;
    float add[2], least[2], before[2]; /* before: what the top and left sections take */
    float free_pos[2], free_size[2];   /* the space left by the edge sections placed so far */
    float centre_pos[2], centre_size[2];
} item;

struct hud_layout {
    item *items;
    hud_placed *placed;
    size_t count, capacity;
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
static float lines_along(unsigned lines, int axis)
{
    unsigned start = axis ? HUD_AREA_TOP : HUD_AREA_LEFT, end = axis ? HUD_AREA_BOTTOM : HUD_AREA_RIGHT;
    return LINE * (float)(((lines >> start) & 1) + ((lines >> end) & 1));
}

/* An edge section of a dock has a line along its whole inner side, and so has
   a centre section where it meets the one before it, unless a margin or a gap
   keeps them apart. The line's space is added to the section's own. */
static void list_in_dock(item *dock, item *it)
{
    static const unsigned inner[] = {0, LINE_AT(HUD_AREA_BOTTOM), LINE_AT(HUD_AREA_TOP), LINE_AT(HUD_AREA_RIGHT),
                                     LINE_AT(HUD_AREA_LEFT)};
    bool flush = it->margin == 0 && dock->gap == 0;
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
        .area = (int)number(store, node, HUD_KEY_AREA, HUD_AREA_CENTER),
        .padding = number(store, node, HUD_KEY_PADDING, type ? type->padding : 0),
        .gap = number(store, node, HUD_KEY_GAP, type ? type->gap : 0),
        .grow = number(store, node, HUD_KEY_GROW, 0),
        .margin = number(store, node, HUD_KEY_MARGIN, 0),
        .set = {number(store, node, HUD_KEY_WIDTH, -1), number(store, node, HUD_KEY_HEIGHT, -1)},
    };
    /* A primitive has no children, so its own content, such as text, is
       measured here, once, as if it were their largest. */
    if (id >= HUD_PRIMITIVE_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        primitives_measure(store, engine, node, &it->max[0], &it->max[1]);

    hud_placed *placed = &layout->placed[index];
    placed->node = node;
    placed->clip = HUD_NO_CLIP;
    item *p = parent == NO_PARENT ? NULL : &layout->items[parent];
    if (!(p && p->dock) || it->area < HUD_AREA_CENTER || it->area > HUD_AREA_RIGHT)
        it->area = HUD_AREA_CENTER;
    if (!p)
        return;
    placed->clip = p->cuts ? parent : layout->placed[parent].clip;
    if (p->dock)
        list_in_dock(p, it);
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

/* Works out natural sizes, children before their parents. */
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
                             lines_along(it->lines, a);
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
        for (int a = 0; a < 2; a++) {
            p->sum[a] += it->natural[a];
            p->max[a] = max_of(p->max[a], it->natural[a]);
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
            if (p->centre && p->direction != a) {
                size[a] = it->natural[a];
                pos[a] = p->pos[a] + (p->size[a] - size[a]) / 2;
            } else if (p->direction == a) {
                size[a] = it->natural[a];
                if (it->grow > 0)
                    size[a] += max_of(0, inner - p->content[a]) * it->grow / p->grow_total;
                pos[a] = p->cursor;
                p->cursor += size[a] + p->gap;
            } else {
                size[a] = it->set[a] >= 0 ? it->natural[a] : inner;
                pos[a] = p->pos[a] + p->padding;
            }
        }
        for (int a = 0; a < 2; a++) {
            unsigned start = a ? HUD_AREA_TOP : HUD_AREA_LEFT;
            it->pos[a] = pos[a] + it->margin + ((it->lines >> start) & 1 ? LINE : 0);
            it->size[a] = max_of(0, size[a] - 2 * it->margin - lines_along(it->lines, a));
        }
        if (it->direction >= 0) {
            int d = it->direction;
            it->cursor = it->pos[d] + it->padding;
            if (it->centre && it->grow_total == 0)
                it->cursor = it->pos[d] + (it->size[d] - it->content[d]) / 2;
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

const hud_placed *layout_arrange(hud_layout *layout, const hud_store *store, struct text_engine *engine,
                                 hud_handle window, size_t *count)
{
    *count = layout->count = 0;
    if (store_type(store, window) != HUD_WINDOW_TYPE)
        return layout->placed;

    float padding = number(store, window, HUD_KEY_PADDING, HUD_DEFAULT_SPACING);
    float pos[2] = {padding, padding};
    float size[2] = {max_of(0, number(store, window, HUD_KEY_WIDTH, 0) - 2 * padding),
                     max_of(0, number(store, window, HUD_KEY_HEIGHT, 0) - 2 * padding)};
    *count = layout->count = list(layout, store, engine, window);
    measure(layout, *count);
    place(layout, *count, pos, size);
    return layout->placed;
}

/* Drawing */

/* Draws the lines on the sides of a dock's child. The top and bottom ones
   run across the left and right ones. */
static void draw_lines(struct hud_paint *paint, unsigned lines, hud_rect r)
{
    float left = lines & LINE_AT(HUD_AREA_LEFT) ? LINE : 0, right = lines & LINE_AT(HUD_AREA_RIGHT) ? LINE : 0;
    float x = r.x - left, width = r.width + left + right;
    if (lines & LINE_AT(HUD_AREA_TOP))
        primitives_draw_line(paint, (hud_rect){x, r.y - LINE, width, LINE});
    if (lines & LINE_AT(HUD_AREA_BOTTOM))
        primitives_draw_line(paint, (hud_rect){x, r.y + r.height, width, LINE});
    if (left > 0)
        primitives_draw_line(paint, (hud_rect){r.x - LINE, r.y, LINE, r.height});
    if (right > 0)
        primitives_draw_line(paint, (hud_rect){r.x + r.width, r.y, LINE, r.height});
}

void layout_draw(const hud_layout *layout, const hud_store *store, struct hud_paint *paint, size_t index)
{
    if (index >= layout->count)
        return;
    const item *it = &layout->items[index];
    if (it->lines)
        draw_lines(paint, it->lines, layout->placed[index].rect);
    if (it->cuts)
        primitives_draw_cutting_box(store, paint, layout->placed[index]);
}
