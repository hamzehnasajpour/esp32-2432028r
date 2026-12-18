#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "../../common/touch.h"

#define ROUND_MS 30000U
#define STOP_MS 250U
#define BAR_LEFT 20
#define BAR_RIGHT 220
#define BAR_CENTER 120
#define GOOD_RADIUS 20
#define PERFECT_RADIUS 8

typedef enum { PULSE_READY, PULSE_PLAYING, PULSE_OVER } pulse_phase_t;
typedef enum { PULSE_MISS, PULSE_GOOD, PULSE_PERFECT } pulse_result_t;

typedef struct {
    pulse_phase_t phase;
    pulse_result_t result;
    uint32_t score;
    uint32_t best;
    uint32_t combo;
    uint32_t started_ms;
    uint32_t sweep_ms;
    uint32_t last_tap_ms;
    uint32_t period_ms;
    int stopped_marker;
    bool has_result;
} pulse_t;

static inline void pulse_start(pulse_t *game, uint32_t now_ms)
{
    uint32_t best = game->best;
    *game = (pulse_t){
        .phase = PULSE_PLAYING,
        .best = best,
        .started_ms = now_ms,
        .sweep_ms = now_ms,
        .period_ms = 2000,
    };
}

static inline bool pulse_tick(pulse_t *game, uint32_t now_ms)
{
    if (game->phase == PULSE_PLAYING &&
        (uint32_t)(now_ms - game->started_ms) >= ROUND_MS) {
        game->phase = PULSE_OVER;
        if (game->score > game->best) {
            game->best = game->score;
        }
        return true;
    }
    return false;
}

static inline uint32_t pulse_seconds(const pulse_t *game, uint32_t now_ms)
{
    uint32_t elapsed = (uint32_t)(now_ms - game->started_ms);
    return elapsed >= ROUND_MS ? 0 : (ROUND_MS - elapsed + 999) / 1000;
}

static inline int pulse_marker(const pulse_t *game, uint32_t now_ms)
{
    uint32_t elapsed = (uint32_t)(now_ms - game->sweep_ms);
    if (game->has_result) {
        if ((uint32_t)(now_ms - game->last_tap_ms) < STOP_MS) {
            return game->stopped_marker;
        }
        elapsed -= STOP_MS;
    }
    uint32_t phase = elapsed % game->period_ms;
    uint32_t half = game->period_ms / 2;
    uint32_t travel = phase <= half ? phase : game->period_ms - phase;
    return BAR_LEFT + (int)(travel * (BAR_RIGHT - BAR_LEFT) / half);
}

static inline bool pulse_tap(pulse_t *game, int visible_marker, uint32_t now_ms)
{
    if (game->phase != PULSE_PLAYING || pulse_tick(game, now_ms) ||
        (game->has_result && (uint32_t)(now_ms - game->last_tap_ms) < STOP_MS)) {
        return false;
    }
    int distance = visible_marker - BAR_CENTER;
    if (distance < 0) {
        distance = -distance;
    }
    if (distance <= GOOD_RADIUS) {
        ++game->combo;
        game->result = distance <= PERFECT_RADIUS ? PULSE_PERFECT : PULSE_GOOD;
        uint32_t bonus = game->combo > 5 ? 5 : game->combo - 1;
        game->score += (game->result == PULSE_PERFECT ? 10 : 5) + bonus;
    } else {
        game->combo = 0;
        game->result = PULSE_MISS;
    }
    if (game->score > game->best) {
        game->best = game->score;
    }
    uint32_t level = game->score / 50;
    game->period_ms = 2000 - (level > 7 ? 7 : level) * 150;
    game->has_result = true;
    game->stopped_marker = visible_marker;
    game->last_tap_ms = now_ms;
    game->sweep_ms = now_ms;
    return true;
}
