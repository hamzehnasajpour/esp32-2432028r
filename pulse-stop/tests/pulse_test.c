#include <assert.h>

#include "../main/pulse.h"

int main(void)
{
    pulse_t game = {0};
    assert(!pulse_tap(&game, BAR_CENTER, 0));
    pulse_start(&game, 100);
    assert(pulse_seconds(&game, 100) == 30);
    assert(pulse_marker(&game, 100) == BAR_LEFT);
    assert(pulse_marker(&game, 600) == BAR_CENTER);
    assert(pulse_marker(&game, 1100) == BAR_RIGHT);
    assert(pulse_marker(&game, 2100) == BAR_LEFT);

    assert(pulse_tap(&game, BAR_CENTER + PERFECT_RADIUS, 600));
    assert(game.score == 10 && game.combo == 1 && game.result == PULSE_PERFECT);
    assert(!pulse_tap(&game, BAR_CENTER, 849));
    assert(game.score == 10);
    assert(pulse_marker(&game, 849) == BAR_CENTER + PERFECT_RADIUS);
    assert(pulse_marker(&game, 850) == BAR_LEFT);
    assert(pulse_tap(&game, BAR_CENTER - GOOD_RADIUS, 850));
    assert(game.score == 16 && game.combo == 2 && game.result == PULSE_GOOD);
    assert(pulse_tap(&game, BAR_CENTER + GOOD_RADIUS + 1, 1100));
    assert(game.score == 16 && game.combo == 0 && game.result == PULSE_MISS);
    assert(pulse_tap(&game, BAR_CENTER + PERFECT_RADIUS + 1, 1350));
    assert(game.score == 21 && game.result == PULSE_GOOD);

    for (uint32_t now = 1600; now < 5000; now += STOP_MS) {
        assert(pulse_tap(&game, BAR_CENTER, now));
    }
    assert(game.period_ms < 2000 && game.best == game.score);
    assert(pulse_seconds(&game, 30099) == 1);
    uint32_t final_score = game.score;
    assert(!pulse_tap(&game, BAR_CENTER, 30100));
    assert(game.phase == PULSE_OVER && game.score == final_score);
    assert(!pulse_tick(&game, 30101));
    pulse_start(&game, 30200);
    assert(game.score == 0 && game.combo == 0 && game.best == final_score);

    pulse_start(&game, UINT32_MAX - 100);
    assert(pulse_marker(&game, 399) == BAR_CENTER);
    assert(!pulse_tick(&game, 29898));
    assert(pulse_tick(&game, 29899));

    touch_edge_t touch = {0};
    assert(!touch_edge_update(&touch, true, 0));
    assert(touch_edge_update(&touch, true, 20));
    assert(!touch_edge_update(&touch, true, 200));
    assert(!touch_edge_update(&touch, false, 201));
    assert(!touch_edge_update(&touch, true, 210));
    assert(!touch_edge_update(&touch, false, 211));
    assert(!touch_edge_update(&touch, false, 231));
    assert(!touch_edge_update(&touch, true, 232));
    assert(touch_edge_update(&touch, true, 252));
    return 0;
}
