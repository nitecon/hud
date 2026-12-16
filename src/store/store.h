/* store: creates, reads, updates and deletes nodes.

   Nodes form trees. A tree's root is a window, and the rest are its contents.
   Each node has a type, an optional ID and a set of keyed values. What types,
   keys and values mean is up to the caller: the store only keeps them.

   Every change to a tree raises its revision by one. */
#ifndef HUD_STORE_H
#define HUD_STORE_H

#include "base.h"

typedef struct hud_store hud_store;

hud_store *store_new(void);
void store_free(hud_store *store);

/* Create. HUD_NO_HANDLE as both parent and before starts a new tree. With a
   parent, HUD_NO_HANDLE as before adds the node after its siblings. The ID may
   be empty; otherwise it must be unique within the tree, or among roots for a
   new tree. Returns HUD_NO_HANDLE if a handle is invalid or the ID is taken. */
hud_handle store_create(hud_store *store, hud_handle parent, hud_handle before,
                        uint16_t type, hud_str id);

/* Read. Functions given an invalid handle return zero, NULL or
   HUD_NO_HANDLE. Returned strings and value pointers are valid until the next
   call that changes the store. */
bool store_exists(const hud_store *store, hud_handle node);
uint16_t store_type(const hud_store *store, hud_handle node);
hud_str store_id(const hud_store *store, hud_handle node);
hud_handle store_root(const hud_store *store, hud_handle node);
hud_handle store_parent(const hud_store *store, hud_handle node);
hud_handle store_first_child(const hud_store *store, hud_handle node);
hud_handle store_next_sibling(const hud_store *store, hud_handle node);

/* Steps through the roots: returns the first for HUD_NO_HANDLE, otherwise the
   one after the given root. Returns HUD_NO_HANDLE at the end, or if the handle
   is not a root. The order is not otherwise defined. */
hud_handle store_next_root(const hud_store *store, hud_handle after);

/* Finds a node by ID below the given root. HUD_NO_HANDLE as the root searches
   the roots themselves. */
hud_handle store_find(const hud_store *store, hud_handle root, hud_str id);

/* NULL if the node has no value for the key. */
const hud_value *store_get(const hud_store *store, hud_handle node, uint16_t key);

/* The current revision of the node's tree. */
uint64_t store_revision(const hud_store *store, hud_handle node);

/* The revision at which a value last changed, or 0 if it is not set. */
uint64_t store_value_revision(const hud_store *store, hud_handle node, uint16_t key);

/* Update. Copies the value. Setting hud_none() removes it. Setting a value
   equal to the current one is not a change. Returns false if the handle is
   invalid. */
bool store_set(hud_store *store, hud_handle node, uint16_t key, hud_value value);

/* Moves a node and everything below it within its tree. Returns false, changing
   nothing, if a handle is invalid, the node is a root, or the node would end up
   inside itself. */
bool store_move(hud_store *store, hud_handle node, hud_handle parent, hud_handle before);

/* Deletes a node and everything below it. Returns false if the handle is
   invalid. */
bool store_delete(hud_store *store, hud_handle node);

/* Transactions. Changes after store_begin can be undone together. Transactions do not nest. */
void store_begin(hud_store *store);
void store_commit(hud_store *store);    /* keeps the changes */
void store_rollback(hud_store *store);  /* undoes them all */

#endif
