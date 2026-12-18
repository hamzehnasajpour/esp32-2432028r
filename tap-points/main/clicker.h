#pragma once

#include <stdbool.h>
#include <stdint.h>

#define EXTRA_UPGRADES 3
#define MENU_LIST_TOP 64
#define MENU_LIST_BOTTOM 312
#define MENU_ITEM_HEIGHT 58
#define MENU_ITEM_SPACING 68
#define MENU_ITEM_COUNT 6
#define MENU_SCROLL_MAX (MENU_ITEM_SPACING * (MENU_ITEM_COUNT - 1) + \
                         MENU_ITEM_HEIGHT - (MENU_LIST_BOTTOM - MENU_LIST_TOP))

static inline bool menu_touch_is_drag(int start_y, int current_y)
{
    return current_y - start_y >= 12 || start_y - current_y >= 12;
}

static inline int menu_scroll_clamp(int scroll)
{
    return scroll < 0 ? 0 : scroll > MENU_SCROLL_MAX ? MENU_SCROLL_MAX : scroll;
}

static inline int menu_scroll_position(int initial_scroll, int start_y, int current_y)
{
    return menu_scroll_clamp(initial_scroll + start_y - current_y);
}

static inline int menu_scroll_decelerate(int velocity)
{
    return velocity * 3 / 4;
}

static inline int menu_item_at(int y, int scroll)
{
    if (y < MENU_LIST_TOP || y >= MENU_LIST_BOTTOM) {
        return -1;
    }
    int position = y - MENU_LIST_TOP + scroll;
    int item = position / MENU_ITEM_SPACING;
    return item < MENU_ITEM_COUNT && position % MENU_ITEM_SPACING < MENU_ITEM_HEIGHT
        ? item : -1;
}

typedef struct {
    bool candidate;
    bool pressed;
    uint32_t changed_at_ms;
} clicker_t;

static inline bool clicker_update(clicker_t *clicker, bool touch, uint32_t now_ms)
{
    if (touch != clicker->candidate) {
        clicker->candidate = touch;
        clicker->changed_at_ms = now_ms;
    }

    if (clicker->candidate != clicker->pressed &&
        (uint32_t)(now_ms - clicker->changed_at_ms) >= 20) {
        clicker->pressed = clicker->candidate;
        return clicker->pressed;
    }
    return false;
}

typedef struct {
    uint64_t score;
    uint32_t upgrades;
    uint32_t last_auto_ms;
    uint32_t tap_upgrades;
    uint32_t auto_boosts;
    uint32_t extra_upgrades[EXTRA_UPGRADES];
} game_t;

static inline void game_reset(game_t *game)
{
    game->score = 0;
    game->upgrades = 0;
    game->last_auto_ms = 0;
    game->tap_upgrades = 0;
    game->auto_boosts = 0;
    for (unsigned int i = 0; i < EXTRA_UPGRADES; ++i) {
        game->extra_upgrades[i] = 0;
    }
}

static inline uint64_t game_auto_rate(const game_t *game)
{
    return (uint64_t)game->upgrades + 5ULL * game->auto_boosts +
           10ULL * game->extra_upgrades[0] + 25ULL * game->extra_upgrades[1] +
           100ULL * game->extra_upgrades[2];
}

static inline uint64_t game_extra_upgrade_cost(const game_t *game, unsigned int tier)
{
    static const uint32_t base[] = {500, 1500, 5000};
    static const uint32_t step[] = {100, 300, 1000};
    return base[tier] + (uint64_t)step[tier] * game->extra_upgrades[tier];
}

static inline bool game_buy_extra_upgrade(game_t *game, unsigned int tier, uint32_t now_ms)
{
    uint64_t cost = game_extra_upgrade_cost(game, tier);
    if (game->score < cost || game->extra_upgrades[tier] == UINT32_MAX) {
        return false;
    }
    if (game_auto_rate(game) == 0) {
        game->last_auto_ms = now_ms;
    }
    game->score -= cost;
    ++game->extra_upgrades[tier];
    return true;
}

static inline uint64_t game_cost(const game_t *game)
{
    return 150ULL + 10ULL * game->upgrades;
}

static inline bool game_buy(game_t *game, uint32_t now_ms)
{
    uint64_t cost = game_cost(game);
    if (game->score < cost || game->upgrades == UINT32_MAX) {
        return false;
    }
    if (game_auto_rate(game) == 0) {
        game->last_auto_ms = now_ms;
    }
    game->score -= cost;
    ++game->upgrades;
    return true;
}

static inline uint64_t game_auto_boost_cost(const game_t *game)
{
    return 250ULL + 50ULL * game->auto_boosts;
}

static inline bool game_buy_auto_boost(game_t *game, uint32_t now_ms)
{
    uint64_t cost = game_auto_boost_cost(game);
    if (game->score < cost || game->auto_boosts == UINT32_MAX) {
        return false;
    }
    if (game_auto_rate(game) == 0) {
        game->last_auto_ms = now_ms;
    }
    game->score -= cost;
    ++game->auto_boosts;
    return true;
}

static inline uint64_t game_tap_upgrade_cost(const game_t *game)
{
    return 50ULL + 15ULL * game->tap_upgrades;
}

static inline bool game_buy_tap_upgrade(game_t *game)
{
    uint64_t cost = game_tap_upgrade_cost(game);
    if (game->score < cost || game->tap_upgrades == UINT32_MAX) {
        return false;
    }
    game->score -= cost;
    ++game->tap_upgrades;
    return true;
}

static inline uint64_t game_tap_points(const game_t *game)
{
    return 1ULL + game->tap_upgrades;
}

static inline bool game_manual_tap(game_t *game)
{
    uint64_t room = UINT64_MAX - game->score;
    if (room == 0) {
        return false;
    }
    uint64_t points = game_tap_points(game);
    game->score += points > room ? room : points;
    return true;
}

static inline bool game_tick(game_t *game, uint32_t now_ms)
{
    uint64_t rate = game_auto_rate(game);
    uint32_t seconds = (uint32_t)(now_ms - game->last_auto_ms) / 1000;
    if (rate == 0 || seconds == 0) {
        return false;
    }
    game->last_auto_ms += seconds * 1000;
    uint64_t points = seconds > UINT64_MAX / rate ? UINT64_MAX : (uint64_t)seconds * rate;
    uint64_t room = UINT64_MAX - game->score;
    game->score += points > room ? room : points;
    return room != 0;
}

static inline int touch_screen_y(int raw, int top_raw, int bottom_raw)
{
    int y = 32 + (raw - top_raw) * 256 / (bottom_raw - top_raw);
    return y < 0 ? 0 : y > 319 ? 319 : y;
}

static inline int touch_screen_x(int raw, int left_raw, int right_raw)
{
    int x = 32 + (raw - left_raw) * 176 / (right_raw - left_raw);
    return x < 0 ? 0 : x > 239 ? 239 : x;
}
