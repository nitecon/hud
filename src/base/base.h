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

#endif
