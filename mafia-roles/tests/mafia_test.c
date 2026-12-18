#include <assert.h>

#include "../main/mafia.h"
#include "../main/persian_roles.h"
#include "../../common/touch.h"

static uint32_t seed;

static uint32_t random_value(void)
{
    seed = seed * 1664525U + 1013904223U;
    return seed;
}

static unsigned int draws;

static uint32_t rejection_random(void)
{
    return draws++ == 0 ? 0 : UINT32_MAX;
}

int main(void)
{
    mafia_t game = {0};
    assert(!mafia_start(&game, 3, 1, 0, random_value));
    assert(!mafia_start(&game, 16, 1, 0, random_value));
    assert(!mafia_start(&game, 8, 0, 0, random_value));
    assert(!mafia_start(&game, 8, 8, 0, random_value));
    assert(!mafia_start(&game, 4, 3, 0, random_value));
    assert(!mafia_start(&game, 15, 8, 0, random_value));
    assert(game.phase == MAFIA_SETUP && game.players == 0 && game.mafia == 0);
    mafia_role_t role = ROLE_CITIZEN;
    assert(!mafia_role(&game, &role));
    assert(mafia_random_below(3, rejection_random) == 0 && draws == 2);

    mafia_role_t first_deck[8] = {0};
    bool varied = false;
    for (unsigned int round = 0; round < 20; ++round) {
        game = (mafia_t){0};
        assert(mafia_start(&game, 8, 3, 0, random_value));
        if (round == 0) {
            memcpy(first_deck, game.roles, sizeof(first_deck));
        } else if (memcmp(first_deck, game.roles, sizeof(first_deck)) != 0) {
            varied = true;
        }
        unsigned int mafia_count = 0;
        mafia_role_t dealt[8];
        assert(!mafia_open_map(&game));
        assert(!mafia_start(&game, 8, 3, 0, random_value));
        for (unsigned int player = 0; player < 8; ++player) {
            assert(game.current == player && game.phase == MAFIA_HIDDEN);
            assert(!mafia_role(&game, &role));
            assert(!mafia_map_role(&game, player, &role));
            assert(!mafia_next(&game));
            assert(!mafia_open_map(&game));
            uint32_t now = (round * 8 + player) * 4000;
            assert(mafia_reveal(&game, now));
            assert(!mafia_reveal(&game, now));
            assert(!mafia_role(&game, &role));
            assert(!mafia_next(&game));
            assert(!mafia_open_map(&game) && !mafia_new_game(&game));
            assert(mafia_countdown(&game, now) == 3);
            assert(mafia_countdown(&game, now + 1000) == 2);
            assert(mafia_countdown(&game, now + 2000) == 1);
            assert(!mafia_tick(&game, now + 2999));
            assert(!mafia_role(&game, &role));
            assert(mafia_tick(&game, now + 3000));
            assert(mafia_role(&game, &role));
            dealt[player] = role;
            assert(!mafia_open_map(&game));
            mafia_count += mafia_is_mafia(role) ? 1U : 0U;
            mafia_role_t again;
            assert(mafia_role(&game, &again) && role == again);
            assert(mafia_next(&game));
            assert(!mafia_next(&game));
        }
        assert(mafia_count == 3 && game.phase == MAFIA_DONE);
        assert(!mafia_reveal(&game, 0) && !mafia_role(&game, &role));
        assert(!mafia_map_role(&game, 0, &role));
        assert(mafia_open_map(&game));
        assert(!mafia_open_map(&game) && !mafia_next(&game));
        assert(!mafia_new_game(&game));
        assert(!mafia_reveal(&game, 0) && !mafia_role(&game, &role));
        for (unsigned int seat = 0; seat < 8; ++seat) {
            assert(mafia_map_role(&game, seat, &role) && role == dealt[seat]);
        }
        assert(!mafia_map_role(&game, 8, &role));
        assert(mafia_close_map(&game));
        assert(!mafia_close_map(&game));
        assert(mafia_open_map(&game));
        assert(mafia_map_role(&game, 7, &role) && role == dealt[7]);
        assert(mafia_close_map(&game));
        assert(mafia_new_game(&game));
        assert(!mafia_open_map(&game) && !mafia_map_role(&game, 0, &role));
        for (unsigned int i = 0; i < MAX_PLAYERS; ++i) {
            assert(!game.roles[i]);
        }
    }
    assert(varied);
    game = (mafia_t){0};
    assert(mafia_start(&game, 15, 7, 31, random_value));
    unsigned int count = 0;
    for (unsigned int i = 0; i < game.players; ++i) count += mafia_is_mafia(game.roles[i]) ? 1U : 0U;
    assert(count == 7);
    mafia_role_t max_dealt[MAX_PLAYERS];
    for (unsigned int seat = 0; seat < game.players; ++seat) {
        uint32_t now = seat * 4000;
        assert(mafia_reveal(&game, now) && mafia_tick(&game, now + 3000));
        assert(mafia_role(&game, &max_dealt[seat]));
        assert(mafia_next(&game));
    }
    assert(mafia_open_map(&game));
    for (unsigned int seat = 0; seat < game.players; ++seat) {
        assert(mafia_map_role(&game, seat, &role) && role == max_dealt[seat]);
    }
    assert(!mafia_map_role(&game, 15, &role));
    game = (mafia_t){0};
    assert(mafia_start(&game, 4, 2, 0, random_value));
    count = 0;
    for (unsigned int i = 0; i < game.players; ++i) count += mafia_is_mafia(game.roles[i]) ? 1U : 0U;
    assert(count == 2);

    game = (mafia_t){0};
    assert(!mafia_start(&game, 4, 1, 31, random_value));
    assert(!mafia_start(&game, 8, 2, 32, random_value));
    assert(game.phase == MAFIA_SETUP);
    assert(mafia_start(&game, 8, 2, 31, random_value));
    unsigned int counts[7] = {0};
    for (unsigned int i = 0; i < game.players; ++i) {
        ++counts[game.roles[i]];
    }
    assert(counts[ROLE_MAFIA] == 1 && counts[ROLE_GODFATHER] == 1);
    assert(counts[ROLE_CITIZEN] == 2);
    assert(counts[ROLE_DOCTOR] == 1 && counts[ROLE_SNIPER] == 1);
    assert(counts[ROLE_DETECTIVE] == 1 && counts[ROLE_NOSTRADAMUS] == 1);
    game = (mafia_t){0};
    assert(mafia_start(&game, 4, 1, 1U << 3, random_value));
    count = 0;
    for (unsigned int i = 0; i < game.players; ++i) count += mafia_is_mafia(game.roles[i]) ? 1U : 0U;
    assert(count == 1);
    assert(game.roles[0] == ROLE_GODFATHER || game.roles[1] == ROLE_GODFATHER ||
           game.roles[2] == ROLE_GODFATHER || game.roles[3] == ROLE_GODFATHER);
    assert(mafia_reveal(&game, UINT32_MAX - 1000));
    assert(!mafia_tick(&game, 1998));
    assert(!mafia_role(&game, &role));
    assert(mafia_tick(&game, 1999));
    assert(mafia_role(&game, &role));

    for (unsigned int i = 0; i < sizeof(persian_roles) / sizeof(persian_roles[0]); ++i) {
        const role_bitmap_t *label = &persian_roles[i];
        assert(label->width <= 216 && label->height <= 48);
        bool visible = false;
        for (unsigned int byte = 0; byte < label->stride * label->height; ++byte) {
            visible |= label->pixels[byte] != 0;
        }
        assert(visible);
    }

    mafia_menu_t menu = {.values = {8, 2}, .replace = true};
    assert(mafia_digit(&menu, 1) && menu.values[0] == 1);
    assert(mafia_digit(&menu, 2) && menu.values[0] == 12);
    assert(!mafia_digit(&menu, 3) && menu.values[0] == 12);
    mafia_select(&menu, 1);
    assert(mafia_digit(&menu, 4) && menu.values[1] == 4);
    assert(menu.values[0] == 12);
    assert(mafia_key_at((mafia_point_t){20, 140}) == 0);
    assert(mafia_key_at((mafia_point_t){100, 260}) == 10);
    assert(mafia_key_at((mafia_point_t){82, 140}) == -1);
    assert(mafia_key_at((mafia_point_t){20, 165}) == -1);
    assert(mafia_key_at((mafia_point_t){228, 260}) == -1);

    mafia_calibration_t calibration;
    assert(!mafia_calibrate(&calibration, (mafia_point_t){0, 0},
                            (mafia_point_t){0, 0}, (mafia_point_t){0, 0}));
    assert(mafia_calibrate(&calibration, (mafia_point_t){400, 400},
                           (mafia_point_t){3600, 400}, (mafia_point_t){400, 3600}));
    mafia_point_t point = mafia_touch_map(&calibration, (mafia_point_t){2000, 2000});
    assert(point.x == 120 && point.y == 160);
    assert(mafia_calibrate(&calibration, (mafia_point_t){3600, 400},
                           (mafia_point_t){3600, 3600}, (mafia_point_t){400, 400}));
    point = mafia_touch_map(&calibration, (mafia_point_t){2000, 2000});
    assert(point.x == 120 && point.y == 160);
    point = mafia_touch_map(&calibration, (mafia_point_t){0, 4095});
    assert(point.x == 239 && point.y == 319);

    touch_edge_t touch = {0};
    assert(!touch_edge_update(&touch, true, 0));
    assert(touch_edge_update(&touch, true, 20));
    assert(!touch_edge_update(&touch, true, 200));
    assert(!touch_edge_update(&touch, false, 201));
    assert(!touch_edge_update(&touch, false, 221));
    assert(!touch_edge_update(&touch, true, 222));
    assert(touch_edge_update(&touch, true, 242));
    return 0;
}
