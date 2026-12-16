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

void layout_draw(const hud_store *store, struct hud_paint *paint, hud_placed placed)
{
    if (store_type(store, placed.node) == layout_panel_type.id)
        primitives_draw_box(store, paint, placed);
}

/* Measuring and arranging */

#define NO_PARENT SIZE_MAX

/* Working data for one node. Axis 0 is horizontal, axis 1 vertical. */
typedef struct {
    size_t parent;   /* index in the list, or NO_PARENT for the window's children */
    int direction;   /* the axis a row, column or button runs along, otherwise -1 */
    bool centre;     /* a button: its children, as a group, are centred */
    float padding, gap, grow;
    float set[2];    /* the node's own width and height, negative if not set */
    float natural[2];
    float content[2];
    float sum[2], max[2]; /* of the children's natural sizes */
    float grow_total;     /* of the children with grow above zero */
    size_t children;
    float cursor;    /* where the next child goes along the direction */
    float pos[2], size[2];
} item;

struct hud_layout {
    item *items;
    hud_placed *placed;
    size_t capacity;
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

/* Adds the node to the end of the list, reading what measuring needs. */
static void add(hud_layout *layout, const hud_store *store, struct text_engine *engine, uint16_t button,
                hud_handle node, size_t parent, size_t index)
{
    if (index == layout->capacity) {
        layout->capacity = layout->capacity ? layout->capacity * 2 : 64;
        layout->items = hud_realloc(layout->items, layout->capacity, sizeof *layout->items);
        layout->placed = hud_realloc(layout->placed, layout->capacity, sizeof *layout->placed);
    }

    uint16_t type = store_type(store, node);
    item *it = &layout->items[index];
    *it = (item){
        .parent = parent,
        .direction = type == layout_row_type.id || type == button ? 0 : type == layout_column_type.id ? 1 : -1,
        .centre = type == button,
        .padding = type >= HUD_PRIMITIVE_TYPES ? 0 : number(store, node, HUD_KEY_PADDING, HUD_DEFAULT_SPACING),
        .gap = number(store, node, HUD_KEY_GAP, HUD_DEFAULT_SPACING),
        .grow = number(store, node, HUD_KEY_GROW, 0),
        .set = {number(store, node, HUD_KEY_WIDTH, -1), number(store, node, HUD_KEY_HEIGHT, -1)},
    };
    /* A primitive has no children, so its own content, such as text, is
       measured here, once, as if it were their largest. */
    if (type >= HUD_PRIMITIVE_TYPES && (it->set[0] < 0 || it->set[1] < 0))
        primitives_measure(store, engine, node, &it->max[0], &it->max[1]);
    layout->placed[index].node = node;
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

/* Works out natural sizes, children before their parents. */
static void measure(hud_layout *layout, size_t count)
{
    for (size_t i = count; i-- > 0;) {
        item *it = &layout->items[i];
        for (int a = 0; a < 2; a++) {
            it->content[a] = it->max[a];
            if (it->direction == a && it->children)
                it->content[a] = it->sum[a] + it->gap * (float)(it->children - 1);
            it->natural[a] = it->set[a] >= 0 ? it->set[a] : 2 * it->padding + it->content[a];
        }
        if (it->parent == NO_PARENT)
            continue;
        item *p = &layout->items[it->parent];
        p->children++;
        if (it->grow > 0)
            p->grow_total += it->grow;
        for (int a = 0; a < 2; a++) {
            p->sum[a] += it->natural[a];
            p->max[a] = max_of(p->max[a], it->natural[a]);
        }
    }
}

/* Places every node within its parent, parents before their children. */
static void place(hud_layout *layout, size_t count, const float window[2])
{
    for (size_t i = 0; i < count; i++) {
        item *it = &layout->items[i];
        for (int a = 0; a < 2; a++) {
            if (it->parent == NO_PARENT) {
                it->pos[a] = 0;
                it->size[a] = window[a];
                continue;
            }
            item *p = &layout->items[it->parent];
            float inner = max_of(0, p->size[a] - 2 * p->padding);
            if (p->centre && p->direction != a) {
                it->size[a] = it->natural[a];
                it->pos[a] = p->pos[a] + (p->size[a] - it->size[a]) / 2;
            } else if (p->direction == a) {
                it->size[a] = it->natural[a];
                if (it->grow > 0)
                    it->size[a] += max_of(0, inner - p->content[a]) * it->grow / p->grow_total;
                it->pos[a] = p->cursor;
                p->cursor += it->size[a] + p->gap;
            } else {
                it->size[a] = it->set[a] >= 0 ? it->set[a] : inner;
                it->pos[a] = p->pos[a] + p->padding;
            }
        }
        if (it->direction >= 0) {
            int d = it->direction;
            it->cursor = it->pos[d] + it->padding;
            if (it->centre && it->grow_total == 0)
                it->cursor = it->pos[d] + (it->size[d] - it->content[d]) / 2;
        }
        layout->placed[i].rect = (hud_rect){it->pos[0], it->pos[1], it->size[0], it->size[1]};
    }
}

const hud_placed *layout_arrange(hud_layout *layout, const hud_store *store, struct text_engine *engine,
                                 hud_handle window, size_t *count)
{
    *count = 0;
    if (store_type(store, window) != HUD_WINDOW_TYPE)
        return layout->placed;

    float size[2] = {number(store, window, HUD_KEY_WIDTH, 0), number(store, window, HUD_KEY_HEIGHT, 0)};
    *count = list(layout, store, engine, window);
    measure(layout, *count);
    place(layout, *count, size);
    return layout->placed;
}
