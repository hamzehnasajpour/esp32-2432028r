# Mafia Roles

A private role dealer for the **ESP32-2432S028R**, with Mafia and Citizen teams and optional special roles.

## Use

1. At startup, a splash displays **Mafia Roles**, **by Ali**, and the firmware compilation date for **seven seconds**. On the first startup, tap the three highlighted calibration targets: top-left, top-right, then bottom-left, releasing between taps. Calibration is saved in flash; subsequent startups go straight to the menu. To recalibrate, hold the touchscreen for three seconds during the splash, then release. Other splash taps are ignored; a held touch must be released before continuing.
2. Tap **Players** or **Mafia** to select that field. Type its count with the touchscreen keypad. The first digit replaces the selected value; **CLR** clears it and **DEL** removes the last digit.
3. Choose **4-15 players** and **1 to half the total players as mafia**, including Godfather. For odd totals, round the maximum down: 7 players allow at most 3 mafia; 15 allow at most 7. Exactly half is allowed for even totals, such as 2 mafia among 4 players. The menu shows an error and disables Start for invalid counts.
4. Press **Roles** to choose optional roles using checkboxes, then **Done** to return. Each checked role is included exactly once. Doctor, Sniper, Detective and Nostradamus replace citizen slots; Godfather replaces one mafia slot. Unchecked slots remain ordinary citizens or mafia. If there are too few citizen slots, Start is disabled.
5. Press **Start** and pass the board to player 1. Each player presses the **green Show My Role** button, waits for the **3-2-1 countdown**, then sees their role. The **blue Next Player** button hides it and advances to the next player; pass the board to that player. The last player presses the **blue Finish** button and hands the board to GOD. Taps begun during the countdown are ignored, so they cannot accidentally skip a revealed role.
6. After every player has received a role, pass the board to the moderator (GOD). **GOD** opens the seating map: one numbered square per player, ordered left-to-right then top-to-bottom in the original dealing order. Citizen-team squares are green; mafia-team squares are red, including Godfather. Each square shows its English role abbreviation: C, M, **Dr** (Doctor), **De** (Detective), S, G or N. **Back** hides the map; **New Game** returns to the menu and clears the deck. The GOD button is separate from the Godfather player role and has no authentication; only hand the board to the moderator after dealing.

Only players' revealed role names are Persian; menus, controls and the moderator map remain English:

| English | Persian |
| --- | --- |
| Citizen | شهروند |
| Mafia | مافیا |
| Doctor | دکتر |
| Sniper | تک تیرانداز |
| Detective | کاراگاه |
| Godfather | پدرخوانده |
| Nostradamus | نوستراداموس |

The deck contains exactly the requested mafia-team count, including Godfather if selected. All other players are on the citizen team, including Nostradamus. A Fisher-Yates shuffle uses ESP32 random values with unbiased bounded selection. Roles are assigned once when Start is pressed, not rerolled when revealed.

The screens show only essential labels, controls, errors and the current player or role. Touch coordinate mapping is unchanged; only the calibration points are saved, never player roles. Missing or invalid saved calibration requires calibration again; storage errors are reported rather than silently ignored.

Holding a button counts once. Players cannot revisit previous roles through the dealing interface. The moderator map becomes available only after everyone has received a role. Roles remain in RAM until **New Game** or a board reset, are never printed to serial logs, and are not saved to flash.

Persian labels are pre-shaped right-to-left bitmaps, avoiding a runtime font or shaping library. On Windows, regenerate [persian_roles.h](main/persian_roles.h) with `.\tools\generate-role-labels.ps1` using the included [generator](tools/generate-role-labels.ps1) (requires the installed Tahoma font and permission to run local PowerShell scripts). This preserves connected Persian letters and uses only a few kilobytes of flash.

## Build and flash

ESP-IDF 5.2 or newer is required. Open this folder in VS Code, select your installed ESP-IDF setup, `esp32` target and board serial port, then use **ESP-IDF: Build, Flash and Monitor**.

The parent project selects Mafia Roles by default after a full clean. To select it explicitly in an ESP-IDF terminal at the parent folder, use `idf.py -D GAME=mafia-roles build`.

Keep the adjacent `common` folder for the shared touch debounce helper and bitmap font. The display uses the existing orientation correction and a 7.5 KiB DMA strip buffer, with redraws only after interaction and no more than once every 31 ms.
