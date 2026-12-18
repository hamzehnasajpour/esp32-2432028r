# Tap Points

A simple ESP-IDF game for the **ESP32-2432S028R** (ILI9341 display and XPT2046 resistive touch). On startup, tap the highlighted top and bottom bars, then the left and right side bars to calibrate touch. Tap the top-left menu icon to open the upgrade drawer; swipe up or down to browse upgrades, and tap an upgrade to buy it. Tap the X or outside the drawer to close it. Tap the main play area to add points. Holding the screen counts once; release before tapping again.

The upgrade menu has Auto Upgrade (150 points, +1 point per second, price increases by 10), Tap Upgrade (50 points, +1 point per tap, price increases by 15), and Auto Boost (250 points, +5 points per second, price increases by 50). Swipe up for three more auto upgrades: +10 per second for 500 points (+100 per purchase), +25 for 1500 (+300), and +100 for 5000 (+1000). Each purchase keeps its upgrade permanently until reset. Existing Tap Upgrade purchases now add one point each instead of doubling.

Tap RESET ALL to clear the score and all upgrades. Score and upgrade counts are saved to ESP32 NVS after each change and survive restarts and normal app reflashing. A full flash erase clears the saved game.

The display is updated only when game state changes, at most once every 31 ms (under 33 updates per second). Touch calibration supports either raw axis direction.

The display uses portrait orientation with the controller's X-axis mirror enabled to correct the panel's reversed horizontal scan direction.

## Build and flash

1. Install ESP-IDF 5.2 or newer and the VS Code ESP-IDF extension.
2. Open this folder in VS Code, select the `esp32` target and the board's serial port in the extension.
3. Use **ESP-IDF: Build, Flash and Monitor**. The first build downloads Espressif's ILI9341 component.

The default pinout is LCD MOSI 13, clock 14, CS 15, DC 2, backlight 21; touch MOSI 32, MISO 39, clock 25, CS 33 and IRQ 36. Some boards differ; change the pin definitions in `main/main.c` if necessary. The display is driven at 20 MHz for compatibility with common board revisions.

This folder is a standalone project. From the parent games folder, you can also select it using `idf.py -D GAME=tap-points build` in an ESP-IDF terminal.
