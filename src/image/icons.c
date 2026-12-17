#include "icons.h"

#include <string.h>

/* The icons, sorted by name, made from icons.txt by tools/icons.py. */
#include "icons_data.h"

const uint8_t *image_icon(hud_str name, size_t *len)
{
    size_t low = 0;
    size_t high = sizeof icon_table / sizeof icon_table[0];
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        size_t have = strlen(icon_table[mid].name);
        size_t common = have < name.len ? have : name.len;
        int order = memcmp(name.data, icon_table[mid].name, common);
        if (order == 0)
            order = name.len < have ? -1 : name.len > have;
        if (order == 0) {
            *len = icon_table[mid].len;
            return (const uint8_t *)icon_table[mid].svg;
        }
        if (order < 0)
            high = mid;
        else
            low = mid + 1;
    }
    return NULL;
}
