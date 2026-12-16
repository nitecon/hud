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

    int *numbers = hud_realloc(NULL, 2, sizeof *numbers);
    numbers[1] = 7;
    numbers = hud_realloc(numbers, 1000, sizeof *numbers);
    CHECK(numbers[1] == 7);
    free(numbers);
    return 0;
}
