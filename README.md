# ESP32 Touch Games

Four independent ESP-IDF games for the **ESP32-2432S028R**:

- [Tap Points](tap-points/README.md): the original clicker with repeatable auto-click upgrades.
- [Pulse Stop](pulse-stop/README.md): a 30-second timing challenge. Tap as the marker crosses the green zone, build a combo, and beat your best score.
- [Brick Bounce](brick-bounce/README.md): an original retro brick-breaker with a touch-controlled paddle, three lives and progressively faster levels.
- [Mafia Roles](mafia-roles/README.md): enter player and mafia counts, then privately reveal one shuffled role per player.

The root project builds **Mafia Roles** by default after a full clean, using the existing VS Code ESP-IDF setup. Use **ESP-IDF: Build, Flash and Monitor** to play it. Flashing replaces the game on the board, not the other game's source.

Each game folder is also a standalone project: open that folder in VS Code, select your installed ESP-IDF version, the `esp32` target and the board's serial port, then build and flash.

Alternatively, in an ESP-IDF terminal at this root, use `idf.py -D GAME=mafia-roles build`, `idf.py -D GAME=tap-points build`, `idf.py -D GAME=pulse-stop build` or `idf.py -D GAME=brick-bounce build` to choose a game. Your selection is cached until changed or fully cleaned. The root build directory and generated configuration are shared; the games' standalone build directories are independent.
