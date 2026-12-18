#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BRICK_COLS 5
#define BRICK_ROWS 4
#define BRICK_COUNT (BRICK_COLS * BRICK_ROWS)
#define ALL_BRICKS ((1UL << BRICK_COUNT) - 1)
#define BRICK_WIDTH 40
#define BRICK_HEIGHT 12
#define PADDLE_WIDTH 48
#define PADDLE_Y 274
#define BALL_RADIUS 3

typedef enum { BOUNCE_SERVE, BOUNCE_PLAY, BOUNCE_OVER } bounce_phase_t;

typedef struct {
    bounce_phase_t phase;
    uint32_t bricks;
    uint32_t score;
    uint32_t level;
    unsigned int lives;
    float paddle_x;
    float ball_x;
    float ball_y;
    float vx;
    float vy;
} bounce_t;

static inline float bounce_abs(float value)
{
    return value < 0 ? -value : value;
}

static inline int brick_x(int index)
{
    return 12 + (index % BRICK_COLS) * 44;
}

static inline int brick_y(int index)
{
    return 84 + (index / BRICK_COLS) * 18;
}

static inline float bounce_speed(const bounce_t *game)
{
    uint32_t level = game->level > 7 ? 7 : game->level;
    return 150.0f + (level - 1) * 15.0f;
}

static inline void bounce_serve(bounce_t *game)
{
    game->phase = BOUNCE_SERVE;
    game->ball_x = game->paddle_x + PADDLE_WIDTH / 2;
    game->ball_y = PADDLE_Y - BALL_RADIUS - 2;
}

static inline void bounce_start(bounce_t *game)
{
    *game = (bounce_t){
        .bricks = ALL_BRICKS,
        .level = 1,
        .lives = 3,
        .paddle_x = 96,
    };
    bounce_serve(game);
}

static inline void bounce_paddle(bounce_t *game, int center_x)
{
    float x = (float)center_x - PADDLE_WIDTH / 2;
    game->paddle_x = x < 4 ? 4 : x > 188 ? 188 : x;
    if (game->phase == BOUNCE_SERVE) {
        game->ball_x = game->paddle_x + PADDLE_WIDTH / 2;
    }
}

static inline void bounce_launch(bounce_t *game)
{
    if (game->phase == BOUNCE_SERVE) {
        float speed = bounce_speed(game);
        game->vx = (game->level % 2 ? 0.6f : -0.6f) * speed;
        game->vy = -0.8f * speed;
        game->phase = BOUNCE_PLAY;
    }
}

static inline void bounce_step(bounce_t *game)
{
    if (game->phase != BOUNCE_PLAY) {
        return;
    }
    float old_x = game->ball_x;
    float old_y = game->ball_y;
    game->ball_x += game->vx * 0.01f;
    game->ball_y += game->vy * 0.01f;

    if (game->ball_x < 4 + BALL_RADIUS) {
        game->ball_x = 4 + BALL_RADIUS;
        game->vx = bounce_abs(game->vx);
    } else if (game->ball_x > 236 - BALL_RADIUS) {
        game->ball_x = 236 - BALL_RADIUS;
        game->vx = -bounce_abs(game->vx);
    }
    if (game->ball_y < 68 + BALL_RADIUS) {
        game->ball_y = 68 + BALL_RADIUS;
        game->vy = bounce_abs(game->vy);
    }

    if (game->vy > 0 && old_y + BALL_RADIUS <= PADDLE_Y &&
        game->ball_y + BALL_RADIUS >= PADDLE_Y &&
        game->ball_x + BALL_RADIUS >= game->paddle_x &&
        game->ball_x - BALL_RADIUS <= game->paddle_x + PADDLE_WIDTH) {
        game->ball_y = PADDLE_Y - BALL_RADIUS;
        float offset = (game->ball_x - game->paddle_x - PADDLE_WIDTH / 2) /
                       (PADDLE_WIDTH / 2);
        if (offset < -1) offset = -1;
        if (offset > 1) offset = 1;
        float speed = bounce_speed(game);
        game->vx = offset * speed * 0.8f;
        game->vy = -speed * (1.0f - 0.3f * bounce_abs(offset));
    }

    for (int i = 0; i < BRICK_COUNT; ++i) {
        if (!(game->bricks & (1UL << i))) {
            continue;
        }
        float x = (float)brick_x(i);
        float y = (float)brick_y(i);
        if (game->ball_x + BALL_RADIUS < x || game->ball_x - BALL_RADIUS > x + BRICK_WIDTH ||
            game->ball_y + BALL_RADIUS < y || game->ball_y - BALL_RADIUS > y + BRICK_HEIGHT) {
            continue;
        }
        game->bricks &= ~(1UL << i);
        if (game->score <= UINT32_MAX - 10) {
            game->score += 10;
        }
        if (old_y - BALL_RADIUS >= y + BRICK_HEIGHT) {
            game->ball_y = y + BRICK_HEIGHT + BALL_RADIUS;
            game->vy = bounce_abs(game->vy);
        } else if (old_y + BALL_RADIUS <= y) {
            game->ball_y = y - BALL_RADIUS;
            game->vy = -bounce_abs(game->vy);
        } else if (old_x + BALL_RADIUS <= x) {
            game->ball_x = x - BALL_RADIUS;
            game->vx = -bounce_abs(game->vx);
        } else if (old_x - BALL_RADIUS >= x + BRICK_WIDTH) {
            game->ball_x = x + BRICK_WIDTH + BALL_RADIUS;
            game->vx = bounce_abs(game->vx);
        } else {
            game->ball_y = old_y;
            game->vy = -game->vy;
        }
        if (game->bricks == 0) {
            if (game->level < UINT32_MAX) {
                ++game->level;
            }
            game->bricks = ALL_BRICKS;
            bounce_serve(game);
        }
        break;
    }

    if (game->ball_y - BALL_RADIUS > 288) {
        --game->lives;
        if (game->lives == 0) {
            game->phase = BOUNCE_OVER;
        } else {
            bounce_serve(game);
        }
    }
}

static inline int bounce_touch_x(int raw, int left_raw, int right_raw)
{
    int x = 32 + (raw - left_raw) * 176 / (right_raw - left_raw);
    return x < 0 ? 0 : x > 239 ? 239 : x;
}
