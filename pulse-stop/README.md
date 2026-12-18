# Pulse Stop

A fast touchscreen timing game for the **ESP32-2432S028R**, built with ESP-IDF 5.2 or newer.

## Play

1. Tap anywhere to start a **30-second round**.
2. A white marker sweeps across the bar. Tap when it crosses the **green zone**.
3. The gold center is **PERFECT** (10 points); the rest of the green zone is **GOOD** (5 points).
4. Consecutive hits add a combo bonus of up to 5 points. Missing resets your combo.
5. The marker gets faster as your score rises. Each tap briefly freezes it to show where you landed; taps during that 250 ms pause are ignored.
6. At the end, tap to restart and beat your best score.

Holding counts only once. No touch calibration is needed. Your best score survives new rounds but resets when the board restarts. Hits are judged against the marker visible when you first touch the screen, before debounce.

The display uses small DMA strips (7.5 KiB), partial redraws, a 20 MHz SPI clock and a minimum 31 ms frame interval (no more than 33 updates per second). The horizontal orientation correction from Tap Points is retained.

## Build and flash

Open this folder in VS Code, select your installed ESP-IDF setup, the `esp32` target and your serial port, then use **ESP-IDF: Build, Flash and Monitor**. Or select it from the parent folder with `idf.py -D GAME=pulse-stop build` in an ESP-IDF terminal.

The board pinout is display MOSI 13, clock 14, CS 15, DC 2 and backlight 21; touch MOSI 32, MISO 39, clock 25, CS 33 and IRQ 36.

Keep the adjacent `common` folder, which contains the touch debounce helper shared with Brick Bounce.
