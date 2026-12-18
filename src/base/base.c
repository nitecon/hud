#include "base.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *hud_realloc(void *block, size_t count, size_t item_size)
{
    size_t size = count * item_size;
    bool overflow = item_size != 0 && size / item_size != count;
    void *result = overflow ? NULL : realloc(block, size ? size : 1);

    if (!result) {
        fputs("hud: out of memory\n", stderr);
        exit(1);
    }
    return result;
}

bool hud_str_equal(hud_str a, hud_str b)
{
    return a.len == b.len && (a.len == 0 || memcmp(a.data, b.data, a.len) == 0);
}

bool hud_handle_equal(hud_handle a, hud_handle b)
{
    return a.index == b.index && a.generation == b.generation;
}

hud_value hud_none(void)
{
    return (hud_value){.type = HUD_VALUE_NONE};
}

hud_value hud_bool(bool value)
{
    return (hud_value){.type = HUD_VALUE_BOOL, .as.boolean = value};
}

hud_value hud_number(double value)
{
    return (hud_value){.type = HUD_VALUE_NUMBER, .as.number = value};
}

hud_value hud_string(hud_str value)
{
    return (hud_value){.type = HUD_VALUE_STRING, .as.string = value};
}

hud_value hud_handle_value(hud_handle value)
{
    return (hud_value){.type = HUD_VALUE_HANDLE, .as.handle = value};
}

bool hud_value_equal(hud_value a, hud_value b)
{
    if (a.type != b.type)
        return false;

    switch (a.type) {
    case HUD_VALUE_NONE:   return true;
    case HUD_VALUE_BOOL:   return a.as.boolean == b.as.boolean;
    case HUD_VALUE_NUMBER: return a.as.number == b.as.number;
    case HUD_VALUE_STRING: return hud_str_equal(a.as.string, b.as.string);
    case HUD_VALUE_HANDLE: return hud_handle_equal(a.as.handle, b.as.handle);
    }
    return false;
}

/* The properties every type has. */
static const hud_property common_properties[] = {
    {HUD_STR("width"), HUD_KEY_WIDTH, HUD_PROPERTY_SIZE},
    {HUD_STR("height"), HUD_KEY_HEIGHT, HUD_PROPERTY_SIZE},
    {HUD_STR("grow"), HUD_KEY_GROW, HUD_PROPERTY_SIZE},
    {HUD_STR("margin"), HUD_KEY_MARGIN, HUD_PROPERTY_SIZE},
    {HUD_STR("opacity"), HUD_KEY_OPACITY, HUD_PROPERTY_OPACITY},
    {HUD_STR("style"), HUD_KEY_STYLE, HUD_PROPERTY_STYLE},
    {HUD_STR("focusable"), HUD_KEY_FOCUSABLE, HUD_PROPERTY_BOOL},
    {HUD_STR("drag"), HUD_KEY_DRAG, HUD_PROPERTY_KIND},
    {HUD_STR("drop"), HUD_KEY_DROP, HUD_PROPERTY_KINDS},
    {HUD_STR("drag_label"), HUD_KEY_DRAG_LABEL, HUD_PROPERTY_STRING},
    {HUD_STR("drag_files"), HUD_KEY_DRAG_FILES, HUD_PROPERTY_PATHS},
    {HUD_STR("area"), HUD_KEY_AREA, HUD_PROPERTY_AREA}, /* for a child of a dock */
    {HUD_STR("resizable"), HUD_KEY_RESIZABLE, HUD_PROPERTY_BOOL}, /* for a child of a dock */
    {HUD_STR("min"), HUD_KEY_MIN, HUD_PROPERTY_SIZE},
    {HUD_STR("max"), HUD_KEY_MAX, HUD_PROPERTY_SIZE},
    {HUD_STR("open_size"), HUD_KEY_OPEN_SIZE, HUD_PROPERTY_SIZE}, /* for a child of a dock */
    {HUD_STR("open"), HUD_KEY_OPEN, HUD_PROPERTY_BOOL},
    {HUD_STR("open_as"), HUD_KEY_OPEN_AS, HUD_PROPERTY_OPEN_AS},
    {HUD_STR("open_on"), HUD_KEY_OPEN_ON, HUD_PROPERTY_OPEN_ON},
    {HUD_STR("x"), HUD_KEY_X, HUD_PROPERTY_POSITION},   /* for a child of a canvas */
    {HUD_STR("y"), HUD_KEY_Y, HUD_PROPERTY_POSITION},
};

const hud_property *hud_find_property(const hud_type *type, hud_str name)
{
    for (size_t i = 0; i < sizeof common_properties / sizeof *common_properties; i++)
        if (hud_str_equal(common_properties[i].name, name))
            return &common_properties[i];
    for (size_t i = 0; i < type->property_count; i++)
        if (hud_str_equal(type->properties[i].name, name))
            return &type->properties[i];
    return NULL;
}

bool hud_has_key(const hud_type *type, uint16_t key)
{
    if (key >= HUD_KEY_SHADOW_X && key <= HUD_KEY_SHADOW_BLUR)
        key = HUD_KEY_SHADOW;
    if (key == HUD_KEY_BORDER_WIDTH)
        key = HUD_KEY_BORDER;
    if (key == HUD_KEY_SCROLL_Y)
        key = HUD_KEY_SCROLL_X;
    for (size_t i = 0; i < sizeof common_properties / sizeof *common_properties; i++)
        if (common_properties[i].key == key)
            return true;
    for (size_t i = 0; i < type->property_count; i++)
        if (type->properties[i].key == key)
            return true;
    return false;
}

/* The events every type has. */
static const hud_event common_events[] = {
    {HUD_STR("resized"), HUD_KEY_ON_RESIZED},
    {HUD_STR("open_changed"), HUD_KEY_ON_OPEN_CHANGED},
};

const hud_event *hud_find_event(const hud_type *type, hud_str name)
{
    for (size_t i = 0; i < sizeof common_events / sizeof *common_events; i++)
        if (hud_str_equal(common_events[i].name, name))
            return &common_events[i];
    for (size_t i = 0; i < type->event_count; i++)
        if (hud_str_equal(type->events[i].name, name))
            return &type->events[i];
    return NULL;
}
