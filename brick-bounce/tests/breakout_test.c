#include <assert.h>

#include "../main/breakout.h"

static void near(float actual, float expected)
{
    assert(bounce_abs(actual - expected) < 0.01f);
}

int main(void)
{
    bounce_t game;
    bounce_start(&game);
    assert(game.phase == BOUNCE_SERVE && game.lives == 3 && game.bricks == ALL_BRICKS);
    bounce_paddle(&game, 0);
    near(game.paddle_x, 4);
    near(game.ball_x, 28);
    bounce_paddle(&game, 239);
    near(game.paddle_x, 188);
    bounce_paddle(&game, 120);
    bounce_launch(&game);
    assert(game.phase == BOUNCE_PLAY && game.vy < 0);

    game.ball_x = 7;
    game.ball_y = 200;
    game.vx = -150;
    game.vy = 0;
    bounce_step(&game);
    assert(game.vx > 0);
    near(game.ball_x, 7);

    game.ball_x = 120;
    game.ball_y = PADDLE_Y - BALL_RADIUS - 1;
    game.vx = 0;
    game.vy = 150;
    bounce_step(&game);
    assert(game.vy < 0);
    near(game.vx, 0);
    game.ball_x = game.paddle_x + PADDLE_WIDTH - 1;
    game.ball_y = PADDLE_Y - BALL_RADIUS - 1;
    game.vy = 150;
    bounce_step(&game);
    assert(game.vx > 0 && game.vy < 0);

    bounce_start(&game);
    bounce_launch(&game);
    game.ball_x = (float)brick_x(15) + 20;
    game.ball_y = (float)brick_y(15) + BRICK_HEIGHT + BALL_RADIUS + 1;
    game.vx = 0;
    game.vy = -150;
    bounce_step(&game);
    assert(!(game.bricks & (1UL << 15)));
    assert(game.score == 10 && game.vy > 0);
    bounce_step(&game);
    assert(game.score == 10);

    game.bricks = 1;
    game.ball_x = (float)brick_x(0) + 20;
    game.ball_y = (float)brick_y(0) + BRICK_HEIGHT + BALL_RADIUS + 1;
    game.vx = 0;
    game.vy = -150;
    bounce_step(&game);
    assert(game.level == 2 && game.phase == BOUNCE_SERVE && game.bricks == ALL_BRICKS);
    assert(game.score == 20 && game.lives == 3);
    assert(bounce_speed(&game) > 150);
    game.level = UINT32_MAX;
    near(bounce_speed(&game), 240);

    bounce_start(&game);
    for (unsigned int lives = 3; lives > 0; --lives) {
        bounce_launch(&game);
        game.ball_x = 10;
        game.ball_y = 294;
        game.vy = 150;
        bounce_step(&game);
        assert(game.lives == lives - 1);
    }
    assert(game.phase == BOUNCE_OVER);
    bounce_step(&game);
    assert(game.lives == 0);

    assert(bounce_touch_x(400, 400, 3800) == 32);
    assert(bounce_touch_x(3800, 400, 3800) == 208);
    assert(bounce_touch_x(2100, 3800, 400) == 120);
    assert(bounce_touch_x(0, 400, 3800) == 12);
    assert(bounce_touch_x(4095, 3800, 400) == 17);
    return 0;
}
