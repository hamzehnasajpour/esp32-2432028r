# Brick Bounce

An original retro brick-breaker inspired by classic arcade paddle games, designed for the **ESP32-2432S028R**. It uses original code and simple geometric graphics, not Atari software or assets.

## Play

1. At startup, tap the highlighted **LEFT** target, release, then tap the **RIGHT** target. This calibrates the paddle's horizontal control.
2. Tap to launch the ball. Drag your finger or stylus left and right anywhere on the screen to move the paddle. Using the bottom of the screen keeps the bricks visible.
3. Keep the ball above the paddle and destroy the colored bricks. Each brick earns **10 points**.
4. You have **three lives**. Tap to serve again after losing a ball.
5. Clear all 20 bricks to advance to the next level. The ball gets faster, up to level 7's speed. Paddle-edge hits send it sideways; center hits send it upward.
6. After game over, tap to restart, then tap to launch.

Release between taps. Score, lives, levels and calibration reset when the board restarts.

## Device design

Portrait 240x320 display, corrected horizontal orientation, 20 MHz display SPI, 7.5 KiB DMA strip buffer, and partial redraws rather than a full-screen framebuffer. Rendering starts no more than once every 31 ms (under 33 FPS), while ball physics uses fixed 10 ms steps.

## Build and flash

The parent project selects Brick Bounce by default after a full clean. Use **ESP-IDF: Build, Flash and Monitor** in VS Code. To select it explicitly in an ESP-IDF terminal at the parent folder, use `idf.py -D GAME=brick-bounce build`.

This folder is also a standalone ESP-IDF 5.2+ project. Open it in VS Code, select your installed ESP-IDF setup, `esp32` target and board serial port, then build and flash.

Keep the adjacent `common` folder, which contains the shared touch debounce helper and bitmap font.
