#include <assert.h>
#include <stdint.h>

#include "../main/clicker.h"

int main(void)
{
    clicker_t clicker = {0};
    assert(!clicker_update(&clicker, true, 0));
    assert(!clicker_update(&clicker, true, 19));
    assert(clicker_update(&clicker, true, 20));
    assert(!clicker_update(&clicker, true, 100));
    assert(!clicker_update(&clicker, false, 101));
    assert(!clicker_update(&clicker, true, 110));
    assert(!clicker_update(&clicker, false, 120));
    assert(!clicker_update(&clicker, false, 140));
    assert(!clicker_update(&clicker, true, 141));
    assert(clicker_update(&clicker, true, 161));

    clicker_t wrap = {0};
    assert(!clicker_update(&wrap, true, UINT32_MAX - 10));
    assert(clicker_update(&wrap, true, 9));

    game_t game = {0};
    game.score = 149;
    assert(!game_buy(&game, 500));
    assert(game.score == 149 && game.upgrades == 0);
    assert(!game_tick(&game, 10000));
    game.score = 150;
    assert(game_buy(&game, 10000));
    assert(game.score == 0 && game.upgrades == 1 && game_cost(&game) == 160);
    assert(!game_tick(&game, 10999));
    assert(game_tick(&game, 11000));
    assert(game.score == 1);
    game.score = 160;
    assert(game_buy(&game, 11000));
    assert(game.score == 0 && game.upgrades == 2 && game_cost(&game) == 170);
    assert(game_tick(&game, 14500));
    assert(game.score == 6);
    assert(!game_tick(&game, 14999));
    assert(game_tick(&game, 15000));
    assert(game.score == 8);

    game_t boost_game = {0};
    assert(game_auto_boost_cost(&boost_game) == 250);
    boost_game.score = 249;
    assert(!game_buy_auto_boost(&boost_game, 1000));
    assert(boost_game.score == 249 && boost_game.auto_boosts == 0);
    boost_game.score = 250;
    assert(game_buy_auto_boost(&boost_game, 1000));
    assert(boost_game.score == 0 && boost_game.auto_boosts == 1);
    assert(game_auto_rate(&boost_game) == 5);
    assert(game_auto_boost_cost(&boost_game) == 300);
    assert(!game_tick(&boost_game, 1999));
    assert(game_tick(&boost_game, 2000));
    assert(boost_game.score == 5);
    boost_game.score = 300;
    assert(game_buy_auto_boost(&boost_game, 2000));
    assert(boost_game.auto_boosts == 2 && game_auto_rate(&boost_game) == 10);
    assert(game_auto_boost_cost(&boost_game) == 350);

    game_t tap_upgrade_game = {0};
    assert(game_tap_upgrade_cost(&tap_upgrade_game) == 50);
    tap_upgrade_game.score = 49;
    assert(!game_buy_tap_upgrade(&tap_upgrade_game));
    assert(tap_upgrade_game.score == 49 && tap_upgrade_game.tap_upgrades == 0);
    tap_upgrade_game.score = 50;
    assert(game_buy_tap_upgrade(&tap_upgrade_game));
    assert(tap_upgrade_game.score == 0 && tap_upgrade_game.tap_upgrades == 1);
    assert(game_tap_upgrade_cost(&tap_upgrade_game) == 65);
    assert(game_tap_points(&tap_upgrade_game) == 2);
    tap_upgrade_game.score = 65;
    assert(game_buy_tap_upgrade(&tap_upgrade_game));
    assert(tap_upgrade_game.score == 0 && tap_upgrade_game.tap_upgrades == 2);
    assert(game_tap_upgrade_cost(&tap_upgrade_game) == 80);
    assert(game_manual_tap(&tap_upgrade_game));
    assert(tap_upgrade_game.score == 3);
    tap_upgrade_game.tap_upgrades = 64;
    assert(game_tap_points(&tap_upgrade_game) == 65);
    tap_upgrade_game.tap_upgrades = UINT32_MAX;
    tap_upgrade_game.score = UINT64_MAX;
    assert(!game_buy_tap_upgrade(&tap_upgrade_game));

    tap_upgrade_game.score = UINT64_MAX - 2;
    assert(game_manual_tap(&tap_upgrade_game));
    assert(tap_upgrade_game.score == UINT64_MAX);
    assert(!game_manual_tap(&tap_upgrade_game));
    tap_upgrade_game.upgrades = 2;
    tap_upgrade_game.last_auto_ms = 1234;
    tap_upgrade_game.auto_boosts = 3;
    tap_upgrade_game.extra_upgrades[1] = 4;
    game_reset(&tap_upgrade_game);
    assert(tap_upgrade_game.score == 0 && tap_upgrade_game.upgrades == 0);
    assert(tap_upgrade_game.last_auto_ms == 0 && tap_upgrade_game.tap_upgrades == 0);
    assert(tap_upgrade_game.auto_boosts == 0);
    assert(tap_upgrade_game.extra_upgrades[1] == 0);

    game_t extra = {0};
    const uint64_t costs[] = {500, 1500, 5000};
    const uint64_t steps[] = {100, 300, 1000};
    const uint64_t rates[] = {10, 25, 100};
    for (unsigned int i = 0; i < EXTRA_UPGRADES; ++i) {
        game_reset(&extra);
        extra.score = costs[i] - 1;
        assert(!game_buy_extra_upgrade(&extra, i, 5000));
        assert(extra.score == costs[i] - 1 && extra.extra_upgrades[i] == 0);
        extra.score = costs[i];
        assert(game_buy_extra_upgrade(&extra, i, 5000));
        assert(extra.score == 0 && game_auto_rate(&extra) == rates[i]);
        assert(game_extra_upgrade_cost(&extra, i) == costs[i] + steps[i]);
        assert(!game_tick(&extra, 5999));
        assert(game_tick(&extra, 6000));
        assert(extra.score == rates[i]);
    }

    game_t timer_wrap = {150, 0, 0};
    assert(game_buy(&timer_wrap, UINT32_MAX - 500));
    assert(!game_tick(&timer_wrap, 498));
    assert(game_tick(&timer_wrap, 499));
    assert(timer_wrap.score == 1);
    timer_wrap.score = UINT64_MAX;
    assert(!game_tick(&timer_wrap, 1499));
    assert(timer_wrap.score == UINT64_MAX);

    assert(touch_screen_y(400, 400, 3800) == 32);
    assert(touch_screen_y(3800, 400, 3800) == 288);
    assert(touch_screen_y(400, 3800, 400) == 288);
    assert(touch_screen_y(2100, 3800, 400) == 160);
    assert(touch_screen_x(400, 400, 3800) == 32);
    assert(touch_screen_x(3800, 400, 3800) == 208);
    assert(touch_screen_x(400, 3800, 400) == 208);
    assert(touch_screen_x(2100, 3800, 400) == 120);

    assert(!menu_touch_is_drag(100, 111));
    assert(menu_touch_is_drag(100, 112));
    assert(menu_touch_is_drag(100, 88));
    assert(menu_scroll_position(0, 250, 50) == MENU_SCROLL_MAX);
    assert(menu_scroll_position(0, 100, 200) == 0);
    assert(menu_scroll_position(30, 200, 150) == 80);
    assert(menu_scroll_clamp(-5) == 0);
    assert(menu_scroll_clamp(MENU_SCROLL_MAX + 5) == MENU_SCROLL_MAX);
    assert(menu_scroll_decelerate(20) == 15);
    assert(menu_scroll_decelerate(-20) == -15);
    assert(menu_scroll_decelerate(1) == 0);
    assert(menu_item_at(MENU_LIST_TOP - 1, 0) == -1);
    assert(menu_item_at(MENU_LIST_TOP, 0) == 0);
    assert(menu_item_at(MENU_LIST_TOP + MENU_ITEM_HEIGHT, 0) == -1);
    assert(menu_item_at(MENU_LIST_TOP + MENU_ITEM_SPACING, 0) == 1);
    assert(menu_item_at(MENU_LIST_BOTTOM - 1, MENU_SCROLL_MAX) == 5);
    assert(menu_item_at(MENU_LIST_BOTTOM, MENU_SCROLL_MAX) == -1);
    return 0;
}
