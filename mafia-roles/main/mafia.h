#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MIN_PLAYERS 4U
#define MAX_PLAYERS 15U
#define REVEAL_DELAY_MS 3000U
#define OPTIONAL_ROLE_COUNT 5U

typedef enum { MAFIA_SETUP, MAFIA_HIDDEN, MAFIA_WAITING, MAFIA_SHOWN, MAFIA_DONE, MAFIA_MAP } mafia_phase_t;
typedef enum {
    ROLE_CITIZEN, ROLE_MAFIA, ROLE_DOCTOR, ROLE_SNIPER,
    ROLE_DETECTIVE, ROLE_GODFATHER, ROLE_NOSTRADAMUS
} mafia_role_t;

static const mafia_role_t optional_roles[OPTIONAL_ROLE_COUNT] = {
    ROLE_DOCTOR, ROLE_SNIPER, ROLE_DETECTIVE, ROLE_GODFATHER, ROLE_NOSTRADAMUS
};

typedef struct {
    mafia_phase_t phase;
    unsigned int players;
    unsigned int mafia;
    unsigned int current;
    uint32_t reveal_started_ms;
    mafia_role_t roles[MAX_PLAYERS];
} mafia_t;

static inline bool mafia_valid(unsigned int players, unsigned int mafia)
{
    return players >= MIN_PLAYERS && players <= MAX_PLAYERS &&
           mafia >= 1 && mafia <= players / 2;
}

static inline bool mafia_is_mafia(mafia_role_t role)
{
    return role == ROLE_MAFIA || role == ROLE_GODFATHER;
}

static inline unsigned int mafia_citizen_specials(uint32_t options)
{
    unsigned int count = 0;
    for (unsigned int i = 0; i < OPTIONAL_ROLE_COUNT; ++i) {
        if ((options & (1U << i)) && !mafia_is_mafia(optional_roles[i])) {
            ++count;
        }
    }
    return count;
}

static inline bool mafia_valid_roles(unsigned int players, unsigned int mafia, uint32_t options)
{
    return mafia_valid(players, mafia) && !(options & ~31U) &&
           mafia_citizen_specials(options) <= players - mafia;
}

static inline uint32_t mafia_random_below(uint32_t bound, uint32_t (*random_value)(void))
{
    uint32_t threshold = (0U - bound) % bound;
    uint32_t value;
    do {
        value = random_value();
    } while (value < threshold);
    return value % bound;
}

static inline bool mafia_start(mafia_t *game, unsigned int players, unsigned int mafia, uint32_t options,
                               uint32_t (*random_value)(void))
{
    if (game->phase != MAFIA_SETUP || !mafia_valid_roles(players, mafia, options) || !random_value) {
        return false;
    }
    *game = (mafia_t){.players = players, .mafia = mafia};
    for (unsigned int i = 0; i < mafia; ++i) {
        game->roles[i] = ROLE_MAFIA;
    }
    unsigned int citizen = mafia;
    for (unsigned int i = 0; i < OPTIONAL_ROLE_COUNT; ++i) {
        if (options & (1U << i)) {
            if (mafia_is_mafia(optional_roles[i])) {
                game->roles[0] = optional_roles[i];
            } else {
                game->roles[citizen++] = optional_roles[i];
            }
        }
    }
    for (unsigned int i = players - 1; i > 0; --i) {
        unsigned int other = mafia_random_below(i + 1, random_value);
        mafia_role_t role = game->roles[i];
        game->roles[i] = game->roles[other];
        game->roles[other] = role;
    }
    game->phase = MAFIA_HIDDEN;
    return true;
}

static inline bool mafia_reveal(mafia_t *game, uint32_t now_ms)
{
    if (game->phase != MAFIA_HIDDEN) {
        return false;
    }
    game->phase = MAFIA_WAITING;
    game->reveal_started_ms = now_ms;
    return true;
}

static inline unsigned int mafia_countdown(const mafia_t *game, uint32_t now_ms)
{
    uint32_t elapsed = (uint32_t)(now_ms - game->reveal_started_ms);
    return game->phase != MAFIA_WAITING || elapsed >= REVEAL_DELAY_MS ?
           0 : (REVEAL_DELAY_MS - elapsed + 999) / 1000;
}

static inline bool mafia_tick(mafia_t *game, uint32_t now_ms)
{
    if (game->phase != MAFIA_WAITING ||
        (uint32_t)(now_ms - game->reveal_started_ms) < REVEAL_DELAY_MS) {
        return false;
    }
    game->phase = MAFIA_SHOWN;
    return true;
}

static inline bool mafia_role(const mafia_t *game, mafia_role_t *role)
{
    if (game->phase != MAFIA_SHOWN || game->current >= game->players) {
        return false;
    }
    *role = game->roles[game->current];
    return true;
}

static inline bool mafia_next(mafia_t *game)
{
    if (game->phase != MAFIA_SHOWN) {
        return false;
    }
    ++game->current;
    game->phase = game->current == game->players ? MAFIA_DONE : MAFIA_HIDDEN;
    return true;
}

static inline bool mafia_open_map(mafia_t *game)
{
    if (game->phase != MAFIA_DONE) {
        return false;
    }
    game->phase = MAFIA_MAP;
    return true;
}

static inline bool mafia_map_role(const mafia_t *game, unsigned int seat, mafia_role_t *role)
{
    if (game->phase != MAFIA_MAP || seat >= game->players) {
        return false;
    }
    *role = game->roles[seat];
    return true;
}

static inline bool mafia_close_map(mafia_t *game)
{
    if (game->phase != MAFIA_MAP) {
        return false;
    }
    game->phase = MAFIA_DONE;
    return true;
}

static inline bool mafia_new_game(mafia_t *game)
{
    if (game->phase != MAFIA_DONE) {
        return false;
    }
    *game = (mafia_t){0};
    return true;
}

typedef struct {
    unsigned int values[2];
    unsigned int selected;
    bool replace;
    uint32_t options;
} mafia_menu_t;

static inline void mafia_select(mafia_menu_t *menu, unsigned int field)
{
    menu->selected = field;
    menu->replace = true;
}

static inline bool mafia_digit(mafia_menu_t *menu, unsigned int digit)
{
    unsigned int value = (menu->replace ? 0 : menu->values[menu->selected]) * 10 + digit;
    if (value > 99U) {
        return false;
    }
    menu->values[menu->selected] = value;
    menu->replace = false;
    return true;
}

typedef struct {
    int x;
    int y;
} mafia_point_t;

typedef struct {
    mafia_point_t origin;
    mafia_point_t horizontal;
    mafia_point_t vertical;
    int64_t determinant;
} mafia_calibration_t;

static inline bool mafia_calibrate(mafia_calibration_t *calibration,
                                   mafia_point_t origin, mafia_point_t right,
                                   mafia_point_t bottom)
{
    mafia_point_t h = {right.x - origin.x, right.y - origin.y};
    mafia_point_t v = {bottom.x - origin.x, bottom.y - origin.y};
    int64_t determinant = (int64_t)h.x * v.y - (int64_t)h.y * v.x;
    if (determinant > -500000 && determinant < 500000) {
        return false;
    }
    *calibration = (mafia_calibration_t){origin, h, v, determinant};
    return true;
}

static inline mafia_point_t mafia_touch_map(const mafia_calibration_t *calibration,
                                           mafia_point_t raw)
{
    int dx = raw.x - calibration->origin.x;
    int dy = raw.y - calibration->origin.y;
    int64_t x = 24 + ((int64_t)dx * calibration->vertical.y -
                     (int64_t)dy * calibration->vertical.x) * 192 / calibration->determinant;
    int64_t y = 24 + ((int64_t)calibration->horizontal.x * dy -
                     (int64_t)calibration->horizontal.y * dx) * 272 / calibration->determinant;
    return (mafia_point_t){x < 0 ? 0 : x > 239 ? 239 : (int)x,
                          y < 0 ? 0 : y > 319 ? 319 : (int)y};
}

static inline int mafia_key_at(mafia_point_t point)
{
    if (point.x < 12 || point.x >= 228 || point.y < 132 || point.y >= 278) {
        return -1;
    }
    int column = (point.x - 12) / 74;
    int row = (point.y - 132) / 38;
    if (column >= 3 || row >= 4 || (point.x - 12) % 74 >= 68 ||
        (point.y - 132) % 38 >= 32) {
        return -1;
    }
    return row * 3 + column;
}
