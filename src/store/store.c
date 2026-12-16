#include "store.h"

#include <stdlib.h>
#include <string.h>

enum { BUCKET_COUNT = 4096 };

typedef struct {
    uint16_t key;
    uint64_t revision;
    hud_value value;
} property;

/* Links are node indices. Index 0 is never used, so 0 means "none". */
typedef struct {
    uint32_t generation;
    bool live;
    uint16_t type;
    uint32_t root, parent, first, last, prev;
    uint32_t next; /* next sibling, or next free node when not live */
    uint32_t next_in_bucket;
    hud_str id;
    property *properties;
    uint32_t property_count, property_capacity;
    uint64_t revision; /* roots only */
} node;

struct hud_store {
    node *nodes;
    uint32_t count, capacity;
    uint32_t free_list;
    uint32_t buckets[BUCKET_COUNT]; /* nodes with an ID, by scope and ID */
};

/* Helpers */

static hud_str copy_string(hud_str s)
{
    char *data = hud_realloc(NULL, s.len, 1);
    if (s.len)
        memcpy(data, s.data, s.len);
    return (hud_str){data, s.len};
}

static void free_string(hud_str s)
{
    free((void *)(uintptr_t)s.data);
}

static void free_value(hud_value value)
{
    if (value.type == HUD_VALUE_STRING)
        free_string(value.as.string);
}

static bool is_no_handle(hud_handle handle)
{
    return hud_handle_equal(handle, HUD_NO_HANDLE);
}

/* Returns the node's index, or 0 if the handle is not valid. */
static uint32_t resolve(const hud_store *store, hud_handle handle)
{
    if (handle.index == 0 || handle.index >= store->count)
        return 0;
    const node *n = &store->nodes[handle.index];
    return n->live && n->generation == handle.generation ? handle.index : 0;
}

static hud_handle handle_of(const hud_store *store, uint32_t index)
{
    if (index == 0)
        return HUD_NO_HANDLE;
    return (hud_handle){index, store->nodes[index].generation};
}

static void touch(hud_store *store, uint32_t index)
{
    store->nodes[store->nodes[index].root].revision++;
}

/* ID lookup. The scope is the root's index, or 0 for the roots themselves. */

static uint32_t scope_of(const hud_store *store, uint32_t index)
{
    return store->nodes[index].parent ? store->nodes[index].root : 0;
}

static uint32_t bucket_of(uint32_t scope, hud_str id)
{
    uint32_t hash = 2166136261u ^ scope; /* FNV-1a */
    for (size_t i = 0; i < id.len; i++)
        hash = (hash ^ (uint8_t)id.data[i]) * 16777619u;
    return hash % BUCKET_COUNT;
}

static uint32_t find(const hud_store *store, uint32_t scope, hud_str id)
{
    uint32_t i = store->buckets[bucket_of(scope, id)];
    while (i && !(scope_of(store, i) == scope && hud_str_equal(store->nodes[i].id, id)))
        i = store->nodes[i].next_in_bucket;
    return i;
}

static void add_to_bucket(hud_store *store, uint32_t index)
{
    uint32_t bucket = bucket_of(scope_of(store, index), store->nodes[index].id);
    store->nodes[index].next_in_bucket = store->buckets[bucket];
    store->buckets[bucket] = index;
}

static void remove_from_bucket(hud_store *store, uint32_t index)
{
    uint32_t *link = &store->buckets[bucket_of(scope_of(store, index), store->nodes[index].id)];
    while (*link != index)
        link = &store->nodes[*link].next_in_bucket;
    *link = store->nodes[index].next_in_bucket;
}

/* Tree links */

static void link_node(hud_store *store, uint32_t index, uint32_t parent, uint32_t before)
{
    node *nodes = store->nodes;
    uint32_t prev = before ? nodes[before].prev : nodes[parent].last;

    nodes[index].parent = parent;
    nodes[index].prev = prev;
    nodes[index].next = before;

    if (prev)
        nodes[prev].next = index;
    else
        nodes[parent].first = index;

    if (before)
        nodes[before].prev = index;
    else
        nodes[parent].last = index;
}

static void unlink_node(hud_store *store, uint32_t index)
{
    node *nodes = store->nodes;
    const node *n = &nodes[index];

    if (n->prev)
        nodes[n->prev].next = n->next;
    else
        nodes[n->parent].first = n->next;

    if (n->next)
        nodes[n->next].prev = n->prev;
    else
        nodes[n->parent].last = n->prev;
}

/* Checks an insertion point. On success sets the indices, with *before 0 for
   "at the end". */
static bool resolve_place(const hud_store *store, hud_handle parent_handle,
                          hud_handle before_handle, uint32_t *parent, uint32_t *before)
{
    *parent = resolve(store, parent_handle);
    *before = resolve(store, before_handle);

    if (!*parent)
        return false;
    if (is_no_handle(before_handle))
        return true;
    return *before && store->nodes[*before].parent == *parent;
}

/* Lifetime */

hud_store *store_new(void)
{
    hud_store *store = hud_realloc(NULL, 1, sizeof *store);
    memset(store, 0, sizeof *store);
    store->capacity = 64;
    store->nodes = hud_realloc(NULL, store->capacity, sizeof *store->nodes);
    store->nodes[0] = (node){0};
    store->count = 1;
    return store;
}

static void free_contents(node *n)
{
    for (uint32_t i = 0; i < n->property_count; i++)
        free_value(n->properties[i].value);
    free(n->properties);
    free_string(n->id);
}

void store_free(hud_store *store)
{
    if (!store)
        return;
    for (uint32_t i = 1; i < store->count; i++) {
        if (store->nodes[i].live)
            free_contents(&store->nodes[i]);
    }
    free(store->nodes);
    free(store);
}

/* Create */

static uint32_t allocate_node(hud_store *store)
{
    uint32_t index = store->free_list;
    uint32_t generation = 1;

    if (index) {
        store->free_list = store->nodes[index].next;
        generation = store->nodes[index].generation;
    } else {
        if (store->count == store->capacity) {
            store->capacity *= 2;
            store->nodes = hud_realloc(store->nodes, store->capacity, sizeof *store->nodes);
        }
        index = store->count++;
    }

    store->nodes[index] = (node){.generation = generation, .live = true};
    return index;
}

hud_handle store_create(hud_store *store, hud_handle parent_handle, hud_handle before_handle,
                        uint16_t type, hud_str id)
{
    bool is_root = is_no_handle(parent_handle) && is_no_handle(before_handle);
    uint32_t parent = 0, before = 0;

    if (!is_root && !resolve_place(store, parent_handle, before_handle, &parent, &before))
        return HUD_NO_HANDLE;

    uint32_t scope = is_root ? 0 : store->nodes[parent].root;
    if (id.len && find(store, scope, id))
        return HUD_NO_HANDLE;

    uint32_t index = allocate_node(store);
    node *n = &store->nodes[index];
    n->type = type;
    n->id = copy_string(id);
    n->root = is_root ? index : scope;
    if (!is_root)
        link_node(store, index, parent, before);
    if (id.len)
        add_to_bucket(store, index);

    touch(store, index);
    return handle_of(store, index);
}

/* Read */

/* Node 0 is all zeroes, so reading it gives the documented "none" results. */
static const node *read_node(const hud_store *store, hud_handle handle)
{
    return &store->nodes[resolve(store, handle)];
}

bool store_exists(const hud_store *store, hud_handle handle)
{
    return resolve(store, handle) != 0;
}

uint16_t store_type(const hud_store *store, hud_handle handle)
{
    return read_node(store, handle)->type;
}

hud_str store_id(const hud_store *store, hud_handle handle)
{
    return read_node(store, handle)->id;
}

hud_handle store_root(const hud_store *store, hud_handle handle)
{
    return handle_of(store, read_node(store, handle)->root);
}

hud_handle store_parent(const hud_store *store, hud_handle handle)
{
    return handle_of(store, read_node(store, handle)->parent);
}

hud_handle store_first_child(const hud_store *store, hud_handle handle)
{
    return handle_of(store, read_node(store, handle)->first);
}

hud_handle store_next_sibling(const hud_store *store, hud_handle handle)
{
    return handle_of(store, read_node(store, handle)->next);
}

hud_handle store_find(const hud_store *store, hud_handle root, hud_str id)
{
    uint32_t scope = resolve(store, root);
    bool scope_is_valid = is_no_handle(root) || (scope && !store->nodes[scope].parent);

    if (!scope_is_valid || id.len == 0)
        return HUD_NO_HANDLE;
    return handle_of(store, find(store, scope, id));
}

static property *find_property(const node *n, uint16_t key)
{
    for (uint32_t i = 0; i < n->property_count; i++) {
        if (n->properties[i].key == key)
            return &n->properties[i];
    }
    return NULL;
}

const hud_value *store_get(const hud_store *store, hud_handle handle, uint16_t key)
{
    const property *p = find_property(read_node(store, handle), key);
    return p ? &p->value : NULL;
}

uint64_t store_revision(const hud_store *store, hud_handle handle)
{
    return store->nodes[read_node(store, handle)->root].revision;
}

uint64_t store_value_revision(const hud_store *store, hud_handle handle, uint16_t key)
{
    const property *p = find_property(read_node(store, handle), key);
    return p ? p->revision : 0;
}

/* Update */

static property *add_property(node *n, uint16_t key)
{
    if (n->property_count == n->property_capacity) {
        n->property_capacity = n->property_capacity ? n->property_capacity * 2 : 4;
        n->properties = hud_realloc(n->properties, n->property_capacity, sizeof *n->properties);
    }
    property *p = &n->properties[n->property_count++];
    *p = (property){.key = key};
    return p;
}

bool store_set(hud_store *store, hud_handle handle, uint16_t key, hud_value value)
{
    uint32_t index = resolve(store, handle);
    if (!index)
        return false;

    node *n = &store->nodes[index];
    property *p = find_property(n, key);
    if (hud_value_equal(p ? p->value : hud_none(), value))
        return true;

    touch(store, index);

    if (value.type == HUD_VALUE_NONE) {
        free_value(p->value);
        *p = n->properties[--n->property_count];
        return true;
    }

    /* Copy before freeing: the new string may be part of the old one. */
    if (value.type == HUD_VALUE_STRING)
        value.as.string = copy_string(value.as.string);
    if (p)
        free_value(p->value);
    else
        p = add_property(n, key);

    p->value = value;
    p->revision = store->nodes[n->root].revision;
    return true;
}

bool store_move(hud_store *store, hud_handle handle, hud_handle parent_handle,
                hud_handle before_handle)
{
    uint32_t index = resolve(store, handle);
    uint32_t parent, before;

    if (!index || !store->nodes[index].parent)
        return false;
    if (!resolve_place(store, parent_handle, before_handle, &parent, &before))
        return false;
    if (before == index || store->nodes[parent].root != store->nodes[index].root)
        return false;
    for (uint32_t i = parent; i; i = store->nodes[i].parent) {
        if (i == index)
            return false;
    }

    unlink_node(store, index);
    link_node(store, index, parent, before);
    touch(store, index);
    return true;
}

/* Delete */

static void release_node(hud_store *store, uint32_t index)
{
    node *n = &store->nodes[index];
    uint32_t generation = n->generation + 1;

    if (n->id.len)
        remove_from_bucket(store, index);
    if (n->parent)
        unlink_node(store, index);
    free_contents(n);

    *n = (node){.generation = generation ? generation : 1, .next = store->free_list};
    store->free_list = index;
}

bool store_delete(hud_store *store, hud_handle handle)
{
    uint32_t top = resolve(store, handle);
    if (!top)
        return false;

    touch(store, top);

    /* Children first, without recursion so that depth is not limited. */
    uint32_t i = top;
    for (;;) {
        while (store->nodes[i].first)
            i = store->nodes[i].first;
        uint32_t parent = store->nodes[i].parent;
        release_node(store, i);
        if (i == top)
            return true;
        i = parent;
    }
}
