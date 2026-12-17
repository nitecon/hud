/* Includes icons.c itself, to reach the table, so it links only base. */
#include "icons.c"
#include "test.h"

static bool found(const char *name)
{
    size_t len = 0;
    return image_icon((hud_str){name, strlen(name)}, &len) != NULL && len > 0;
}

int main(void)
{
    size_t len = 0;

    /* Found: the bytes are the SVG. */
    const uint8_t *svg = image_icon(HUD_STR("hud.folder"), &len);
    CHECK(svg && len > 20 && memcmp(svg, "<svg", 4) == 0);
    CHECK(memcmp(svg + len - 6, "</svg>", 6) == 0);

    /* Not found, in each way a name can be wrong. */
    len = 99;
    CHECK(image_icon(HUD_STR("hud.nonsense"), &len) == NULL);
    CHECK(image_icon(HUD_STR("folder"), &len) == NULL);   /* without the prefix */
    CHECK(image_icon(HUD_STR(""), &len) == NULL);
    CHECK(image_icon(HUD_STR("hud."), &len) == NULL);
    CHECK(image_icon(HUD_STR("hud.folde"), &len) == NULL); /* a prefix of a name */
    CHECK(image_icon(HUD_STR("hud.folder2"), &len) == NULL);
    CHECK(image_icon(HUD_STR("HUD.folder"), &len) == NULL);
    CHECK(image_icon((hud_str){"hud.folder\0x", 12}, &len) == NULL); /* a zero inside */

    /* The first and last of the table. */
    size_t count = sizeof icon_table / sizeof icon_table[0];
    CHECK(count > 100);
    CHECK(found(icon_table[0].name));
    CHECK(found(icon_table[count - 1].name));

    /* Every entry is found by its name, is an SVG, and is sorted. */
    for (size_t i = 0; i < count; i++) {
        CHECK(strncmp(icon_table[i].name, "hud.", 4) == 0);
        CHECK(strncmp(icon_table[i].svg, "<svg", 4) == 0);
        CHECK(icon_table[i].len == strlen(icon_table[i].svg));
        CHECK(found(icon_table[i].name));
        if (i > 0)
            CHECK(strcmp(icon_table[i - 1].name, icon_table[i].name) < 0);
    }
    return 0;
}
