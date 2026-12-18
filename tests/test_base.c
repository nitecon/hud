#include "base.h"
#include "test.h"

int main(void)
{
    CHECK(hud_str_equal(HUD_STR("save"), HUD_STR("save")));
    CHECK(!hud_str_equal(HUD_STR("save"), HUD_STR("safe")));
    CHECK(!hud_str_equal(HUD_STR("save"), HUD_STR("saved")));
    CHECK(hud_str_equal((hud_str){NULL, 0}, HUD_STR("")));

    CHECK(hud_handle_equal((hud_handle){3, 1}, (hud_handle){3, 1}));
    CHECK(!hud_handle_equal((hud_handle){3, 1}, (hud_handle){3, 2}));

    CHECK(hud_value_equal(hud_none(), hud_none()));
    CHECK(hud_value_equal(hud_bool(true), hud_bool(true)));
    CHECK(!hud_value_equal(hud_bool(true), hud_bool(false)));
    CHECK(hud_value_equal(hud_number(1.5), hud_number(1.5)));
    CHECK(!hud_value_equal(hud_number(1), hud_bool(true)));
    CHECK(hud_value_equal(hud_string(HUD_STR("a")), hud_string(HUD_STR("a"))));
    CHECK(!hud_value_equal(hud_string(HUD_STR("a")), hud_string(HUD_STR("b"))));
    CHECK(hud_value_equal(hud_handle_value((hud_handle){3, 1}), hud_handle_value((hud_handle){3, 1})));
    CHECK(!hud_value_equal(hud_handle_value((hud_handle){3, 1}), hud_handle_value((hud_handle){3, 2})));
    CHECK(!hud_value_equal(hud_handle_value(HUD_NO_HANDLE), hud_none()));

    static const hud_property props[] = {
        {HUD_STR("padding"), HUD_KEY_PADDING, HUD_PROPERTY_SIZE},
    };
    static const hud_event events[] = {
        {HUD_STR("click"), HUD_KEY_ON_CLICK},
    };
    const hud_type full = {.id = 1, .name = HUD_STR("full"), .properties = props, .property_count = 1,
                           .events = events, .event_count = 1};
    const hud_type bare = {.id = 2, .name = HUD_STR("bare")};

    const hud_property *property = hud_find_property(&full, HUD_STR("grow"));
    CHECK(property && property->key == HUD_KEY_GROW && property->kind == HUD_PROPERTY_SIZE);
    property = hud_find_property(&bare, HUD_STR("width"));
    CHECK(property && property->key == HUD_KEY_WIDTH);
    property = hud_find_property(&bare, HUD_STR("margin"));
    CHECK(property && property->key == HUD_KEY_MARGIN && property->kind == HUD_PROPERTY_SIZE);
    property = hud_find_property(&bare, HUD_STR("area"));
    CHECK(property && property->key == HUD_KEY_AREA && property->kind == HUD_PROPERTY_AREA);
    CHECK(HUD_AREA_CENTER == 0); /* an unset area is the centre */
    property = hud_find_property(&bare, HUD_STR("x"));
    CHECK(property && property->key == HUD_KEY_X && property->kind == HUD_PROPERTY_POSITION);
    property = hud_find_property(&bare, HUD_STR("y"));
    CHECK(property && property->key == HUD_KEY_Y && property->kind == HUD_PROPERTY_POSITION);
    CHECK(!hud_find_property(&bare, HUD_STR("elevation")) && !hud_find_property(&bare, HUD_STR("shadow")));
    /* Resizing a section, for a child of a dock. */
    property = hud_find_property(&bare, HUD_STR("resizable"));
    CHECK(property && property->key == HUD_KEY_RESIZABLE && property->kind == HUD_PROPERTY_BOOL);
    property = hud_find_property(&bare, HUD_STR("min"));
    CHECK(property && property->key == HUD_KEY_MIN && property->kind == HUD_PROPERTY_SIZE);
    property = hud_find_property(&bare, HUD_STR("max"));
    CHECK(property && property->key == HUD_KEY_MAX && property->kind == HUD_PROPERTY_SIZE);
    CHECK(!hud_find_property(&bare, HUD_STR("minimum")));
    /* Opening a section, for a child of a dock. */
    property = hud_find_property(&bare, HUD_STR("open_size"));
    CHECK(property && property->key == HUD_KEY_OPEN_SIZE && property->kind == HUD_PROPERTY_SIZE);
    property = hud_find_property(&bare, HUD_STR("open"));
    CHECK(property && property->key == HUD_KEY_OPEN && property->kind == HUD_PROPERTY_BOOL);
    property = hud_find_property(&bare, HUD_STR("open_as"));
    CHECK(property && property->key == HUD_KEY_OPEN_AS && property->kind == HUD_PROPERTY_OPEN_AS);
    property = hud_find_property(&bare, HUD_STR("open_on"));
    CHECK(property && property->key == HUD_KEY_OPEN_ON && property->kind == HUD_PROPERTY_OPEN_ON);
    CHECK(HUD_OPEN_AS_DISPLACE == 0 && HUD_OPEN_ON_HOST == 0); /* the defaults, unset */
    /* A shadow's keys follow its color's. */
    CHECK(HUD_KEY_SHADOW_X == HUD_KEY_SHADOW + 1 && HUD_KEY_SHADOW_Y == HUD_KEY_SHADOW + 2 &&
          HUD_KEY_SHADOW_BLUR == HUD_KEY_SHADOW + 3 && HUD_MAX_ELEVATION == 24);
    /* Opacity and drag and drop are for every type. */
    property = hud_find_property(&bare, HUD_STR("opacity"));
    CHECK(property && property->key == HUD_KEY_OPACITY && property->kind == HUD_PROPERTY_OPACITY);
    property = hud_find_property(&bare, HUD_STR("drag"));
    CHECK(property && property->key == HUD_KEY_DRAG && property->kind == HUD_PROPERTY_KIND);
    property = hud_find_property(&bare, HUD_STR("drop"));
    CHECK(property && property->key == HUD_KEY_DROP && property->kind == HUD_PROPERTY_KINDS);
    property = hud_find_property(&bare, HUD_STR("drag_label"));
    CHECK(property && property->key == HUD_KEY_DRAG_LABEL && property->kind == HUD_PROPERTY_STRING);
    property = hud_find_property(&bare, HUD_STR("drag_files"));
    CHECK(property && property->key == HUD_KEY_DRAG_FILES && property->kind == HUD_PROPERTY_PATHS);
    CHECK(!hud_find_property(&bare, HUD_STR("drop_between")));
    /* Every type may name a style. */
    property = hud_find_property(&bare, HUD_STR("style"));
    CHECK(property && property->key == HUD_KEY_STYLE && property->kind == HUD_PROPERTY_STYLE);
    /* Keys by type: the common ones, its own, and those a shadow or border also sets. */
    static const hud_property surface[] = {
        {HUD_STR("shadow"), HUD_KEY_SHADOW, HUD_PROPERTY_SHADOW},
        {HUD_STR("border"), HUD_KEY_BORDER, HUD_PROPERTY_BORDER},
    };
    const hud_type boxed = {.id = 3, .name = HUD_STR("boxed"), .properties = surface, .property_count = 2};
    CHECK(hud_has_key(&bare, HUD_KEY_MARGIN) && hud_has_key(&bare, HUD_KEY_OPACITY) && hud_has_key(&bare, HUD_KEY_STYLE));
    CHECK(!hud_has_key(&bare, HUD_KEY_PADDING) && hud_has_key(&full, HUD_KEY_PADDING));
    CHECK(!hud_has_key(&bare, HUD_KEY_SHADOW_X) && !hud_has_key(&bare, HUD_KEY_BORDER_WIDTH));
    CHECK(hud_has_key(&boxed, HUD_KEY_SHADOW_Y) && hud_has_key(&boxed, HUD_KEY_SHADOW_BLUR) &&
          hud_has_key(&boxed, HUD_KEY_BORDER) && hud_has_key(&boxed, HUD_KEY_BORDER_WIDTH));
    CHECK(!hud_has_key(&boxed, HUD_KEY_COLOR));
    property = hud_find_property(&full, HUD_STR("padding"));
    CHECK(property && property->key == HUD_KEY_PADDING);
    CHECK(!hud_find_property(&bare, HUD_STR("padding")));
    CHECK(!hud_find_property(&full, HUD_STR("gap")));
    CHECK(!hud_find_property(&full, HUD_STR("")));
    CHECK(!hud_find_property(&bare, HUD_STR("")));

    const hud_event *event = hud_find_event(&full, HUD_STR("click"));
    CHECK(event && event->key == HUD_KEY_ON_CLICK);
    CHECK(!hud_find_event(&full, HUD_STR("hover")));
    CHECK(!hud_find_event(&full, HUD_STR("")));
    CHECK(!hud_find_event(&bare, HUD_STR("click")));
    /* Every type has resized. */
    event = hud_find_event(&bare, HUD_STR("resized"));
    CHECK(event && event->key == HUD_KEY_ON_RESIZED && hud_find_event(&full, HUD_STR("resized")) == event);
    CHECK(!hud_find_event(&bare, HUD_STR("resize")));
    /* And open_changed. */
    event = hud_find_event(&bare, HUD_STR("open_changed"));
    CHECK(event && event->key == HUD_KEY_ON_OPEN_CHANGED);

    int *numbers = hud_realloc(NULL, 2, sizeof *numbers);
    numbers[1] = 7;
    numbers = hud_realloc(numbers, 1000, sizeof *numbers);
    CHECK(numbers[1] == 7);
    free(numbers);

    /* Draw items are fourteen 32-bit fields with no padding, and one left at
       zero is a box in no clip. */
    CHECK(sizeof(hud_draw) == 14 * sizeof(uint32_t));
    hud_draw item = {{1, 2, 3, 4}, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(item.kind == HUD_DRAW_BOX && HUD_DRAW_GLYPH != HUD_DRAW_BOX && item.clip == 0 && item.sigma == 0);
    CHECK(HUD_DRAW_SHADOW != HUD_DRAW_BOX && HUD_DRAW_SHADOW != HUD_DRAW_GLYPH &&
          HUD_DRAW_INNER_SHADOW != HUD_DRAW_SHADOW && HUD_DRAW_INNER_SHADOW != HUD_DRAW_BOX &&
          HUD_DRAW_INNER_SHADOW != HUD_DRAW_GLYPH && HUD_DRAW_OUTLINE > HUD_DRAW_INNER_SHADOW &&
          HUD_DRAW_IMAGE > HUD_DRAW_OUTLINE && HUD_DRAW_TINTED_IMAGE > HUD_DRAW_IMAGE);
    /* So are clips, four of them for the rectangle. */
    CHECK(sizeof(hud_clip) == 7 * sizeof(uint32_t));

    /* Spacing is defined once, and types without it default to none. */
    CHECK(HUD_DEFAULT_SPACING == 10 && bare.padding == 0 && bare.gap == 0);
    return 0;
}
