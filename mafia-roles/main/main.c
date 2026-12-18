#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "mafia.h"
#include "persian_roles.h"
#include "../../common/font.h"
#include "../../common/touch.h"

#define WIDTH 240
#define HEIGHT 320
#define STRIP_HEIGHT 16
#define FRAME_MS 31U
#define SPLASH_MS 7000U
#define BACKGROUND 0x1084
#define PANEL 0x2149
#define ACCENT 0x07F2
#define WHITE 0xFFFF
#define MUTED 0x8410
#define RED 0xF986
#define BLUE 0x5DFF
#define GREEN 0x07E0

static const char *TAG = "mafia_roles";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *pixels;
static spi_device_handle_t touch_device;
static mafia_t game;
static mafia_menu_t menu = {.values = {8, 2}, .replace = true};
static const char *error;
static bool splash_open = true;
static bool options_open;
static unsigned int countdown;
static unsigned int calibration_step = 1;
static const mafia_point_t targets[] = {{24, 24}, {216, 24}, {24, 296}};
static const char *role_names[] = {
    "CITIZEN", "MAFIA", "DOCTOR", "SNIPER", "DETECTIVE", "GODFATHER", "NOSTRADAMUS"
};

static bool on_transfer_done(esp_lcd_panel_io_handle_t io,
                             esp_lcd_panel_io_event_data_t *event, void *ctx)
{
    (void)io;
    (void)event;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &woken);
    return woken == pdTRUE;
}

static void rect(int x, int y, int width, int height, uint16_t color,
                 int strip_y, int strip_height)
{
    int x0 = x < 0 ? 0 : x;
    int x1 = x + width > WIDTH ? WIDTH : x + width;
    int y0 = y < strip_y ? strip_y : y;
    int y1 = y + height > strip_y + strip_height ? strip_y + strip_height : y + height;
    uint16_t swapped = (uint16_t)((color << 8) | (color >> 8));
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            pixels[(py - strip_y) * WIDTH + px] = swapped;
        }
    }
}

static void text_at(const char *s, int x, int y, int scale, uint16_t color,
                    int strip_y, int strip_height)
{
    for (; *s; ++s, x += 6 * scale) {
        for (size_t i = 0; i < sizeof(font) / sizeof(font[0]); ++i) {
            if (font[i].character != *s) continue;
            for (int row = 0; row < 7; ++row) {
                for (int col = 0; col < 5; ++col) {
                    if (font[i].rows[row] & (1U << (4 - col))) {
                        rect(x + col * scale, y + row * scale, scale, scale,
                             color, strip_y, strip_height);
                    }
                }
            }
            break;
        }
    }
}

static void text(const char *s, int y, int scale, uint16_t color,
                 int strip_y, int strip_height)
{
    text_at(s, (WIDTH - ((int)strlen(s) * 6 - 1) * scale) / 2,
            y, scale, color, strip_y, strip_height);
}

static void persian_role(mafia_role_t role, uint16_t color, int strip_y, int strip_height)
{
    const role_bitmap_t *label = &persian_roles[role];
    int left = (WIDTH - (int)label->width) / 2;
    for (unsigned int row = 0; row < label->height; ++row) {
        int y = 150 + (int)row;
        if (y < strip_y || y >= strip_y + strip_height) continue;
        for (unsigned int column = 0; column < label->width; ++column) {
            if (label->pixels[row * label->stride + column / 8] & (128U >> (column % 8))) {
                rect(left + (int)column, y, 1, 1, color, strip_y, strip_height);
            }
        }
    }
}

static void button(int x, int y, int width, int height, const char *label,
                   bool enabled, int strip_y, int strip_height)
{
    uint16_t border = enabled ? ACCENT : MUTED;
    rect(x, y, width, height, border, strip_y, strip_height);
    rect(x + 2, y + 2, width - 4, height - 4, PANEL, strip_y, strip_height);
    int text_width = ((int)strlen(label) * 6 - 1) * 2;
    text_at(label, x + (width - text_width) / 2, y + (height - 14) / 2,
            2, enabled ? WHITE : MUTED, strip_y, strip_height);
}

static void role_button(const char *label, uint16_t color, int strip_y, int strip_height)
{
    int text_width = ((int)strlen(label) * 6 - 1) * 2;
    rect(12, 236, 216, 64, color, strip_y, strip_height);
    text_at(label, 12 + (216 - text_width) / 2, 261,
            2, BACKGROUND, strip_y, strip_height);
}

static const char *validation(void)
{
    if (menu.values[0] < MIN_PLAYERS || menu.values[0] > MAX_PLAYERS) {
        return "PLAYERS 4 TO 15";
    }
    if (menu.values[1] == 0 || menu.values[1] > menu.values[0] / 2) {
        return "MAFIA 1 TO HALF TOTAL";
    }
    if (mafia_citizen_specials(menu.options) > menu.values[0] - menu.values[1]) {
        return "TOO MANY CITIZEN ROLES";
    }
    return NULL;
}

static void draw_screen(void)
{
    static const char *keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9",
                                 "CLR", "0", "DEL"};
    char players[24];
    char mafia[24];
    char player[32];
    char timer[12];
    char build_date[] = "BUILT " __DATE__;
    for (char *letter = build_date; *letter; ++letter) {
        *letter = (char)toupper((unsigned char)*letter);
    }
    snprintf(players, sizeof(players), "PLAYERS %u", menu.values[0]);
    snprintf(mafia, sizeof(mafia), "MAFIA %u", menu.values[1]);
    snprintf(player, sizeof(player), "PLAYER %u OF %u", game.current + 1, game.players);
    snprintf(timer, sizeof(timer), "%u", countdown);
    const char *invalid = validation();
    for (int y = 0; y < HEIGHT; y += STRIP_HEIGHT) {
        rect(0, y, WIDTH, STRIP_HEIGHT, BACKGROUND, y, STRIP_HEIGHT);
        if (splash_open) {
            text("MAFIA ROLES", 108, 3, ACCENT, y, STRIP_HEIGHT);
            text("by Ali", 154, 2, WHITE, y, STRIP_HEIGHT);
            text(build_date, 198, 1, MUTED, y, STRIP_HEIGHT);
        } else if (calibration_step) {
            mafia_point_t target = targets[calibration_step - 1];
            text("CALIBRATE", 144, 2, ACCENT, y, STRIP_HEIGHT);
            rect(target.x - 10, target.y - 10, 21, 21, ACCENT, y, STRIP_HEIGHT);
            rect(target.x - 2, target.y - 6, 5, 13, BACKGROUND, y, STRIP_HEIGHT);
        } else if (game.phase == MAFIA_SETUP && options_open) {
            text("ROLES", 10, 2, WHITE, y, STRIP_HEIGHT);
            for (unsigned int i = 0; i < OPTIONAL_ROLE_COUNT; ++i) {
                int row_y = 48 + (int)i * 42;
                rect(12, row_y, 216, 34, PANEL, y, STRIP_HEIGHT);
                rect(20, row_y + 6, 22, 22, ACCENT, y, STRIP_HEIGHT);
                rect(22, row_y + 8, 18, 18, BACKGROUND, y, STRIP_HEIGHT);
                if (menu.options & (1U << i)) {
                    text_at("X", 26, row_y + 10, 2, WHITE, y, STRIP_HEIGHT);
                }
                text_at(role_names[optional_roles[i]], 52, row_y + 10,
                        2, WHITE, y, STRIP_HEIGHT);
            }
            button(12, 276, 216, 38, "DONE", true, y, STRIP_HEIGHT);
        } else if (game.phase == MAFIA_SETUP) {
            text("MAFIA", 10, 2, WHITE, y, STRIP_HEIGHT);
            button(12, 40, 216, 34, players, true, y, STRIP_HEIGHT);
            button(12, 82, 216, 34, mafia, true, y, STRIP_HEIGHT);
            rect(14, menu.selected == 0 ? 42 : 84, 5, 30, ACCENT, y, STRIP_HEIGHT);
            const char *message = error ? error : invalid;
            if (message) {
                text(message, 120, 1, RED, y, STRIP_HEIGHT);
            }
            for (int key = 0; key < 12; ++key) {
                button(12 + (key % 3) * 74, 132 + (key / 3) * 38,
                       68, 32, keys[key], true, y, STRIP_HEIGHT);
            }
            button(12, 286, 102, 28, "ROLES", true, y, STRIP_HEIGHT);
            button(126, 286, 102, 28, "START", invalid == NULL, y, STRIP_HEIGHT);
        } else if (game.phase == MAFIA_DONE) {
            text("ALL ROLES GIVEN", 118, 2, ACCENT, y, STRIP_HEIGHT);
            button(12, 200, 216, 44, "GOD", true, y, STRIP_HEIGHT);
            button(12, 256, 216, 44, "NEW GAME", true, y, STRIP_HEIGHT);
        } else if (game.phase == MAFIA_MAP) {
            text("GOD MAP", 10, 2, WHITE, y, STRIP_HEIGHT);
            for (unsigned int seat = 0; seat < game.players; ++seat) {
                mafia_role_t role;
                if (!mafia_map_role(&game, seat, &role) || role < ROLE_CITIZEN || role > ROLE_NOSTRADAMUS) {
                    ESP_LOGE(TAG, "Invalid moderator map state");
                    abort();
                }
                int x = 30 + (int)(seat % 3) * 69;
                int row_y = 36 + (int)(seat / 3) * 48;
                char number[12];
                char initial[] = {role_names[role][0], '\0', '\0'};
                if (role == ROLE_DOCTOR) {
                    initial[1] = 'r';
                } else if (role == ROLE_DETECTIVE) {
                    initial[1] = 'e';
                }
                int initial_width = ((int)strlen(initial) * 6 - 1) * 2;
                snprintf(number, sizeof(number), "%u", seat + 1);
                rect(x, row_y, 42, 42, mafia_is_mafia(role) ? RED : GREEN, y, STRIP_HEIGHT);
                text_at(number, x + 4, row_y + 4, 1, BACKGROUND, y, STRIP_HEIGHT);
                text_at(initial, x + (42 - initial_width) / 2, row_y + 19,
                        2, BACKGROUND, y, STRIP_HEIGHT);
            }
            button(12, 282, 216, 32, "BACK", true, y, STRIP_HEIGHT);
        } else {
            text(player, 66, 2, MUTED, y, STRIP_HEIGHT);
            if (game.phase == MAFIA_SHOWN) {
                mafia_role_t role;
                if (!mafia_role(&game, &role) || role < ROLE_CITIZEN || role > ROLE_NOSTRADAMUS) {
                    ESP_LOGE(TAG, "Invalid role reveal state");
                    abort();
                }
                persian_role(role, mafia_is_mafia(role) ? RED : BLUE, y, STRIP_HEIGHT);
                role_button(game.current + 1 == game.players ? "FINISH" : "NEXT PLAYER",
                            BLUE, y, STRIP_HEIGHT);
            } else if (game.phase == MAFIA_WAITING) {
                text(timer, 138, 6, ACCENT, y, STRIP_HEIGHT);
            } else {
                role_button("SHOW MY ROLE", GREEN, y, STRIP_HEIGHT);
            }
        }
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH,
                                                 y + STRIP_HEIGHT, pixels));
        if (xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            ESP_LOGE(TAG, "Display transfer timed out");
            abort();
        }
    }
}

static void init_display(void)
{
    transfer_done = xSemaphoreCreateBinary();
    pixels = heap_caps_malloc(WIDTH * STRIP_HEIGHT * sizeof(*pixels), MALLOC_CAP_DMA);
    if (!transfer_done || !pixels) {
        ESP_LOGE(TAG, "Failed to allocate display resources");
        abort();
    }
    const gpio_config_t backlight = {.pin_bit_mask = 1ULL << 21, .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&backlight));
    ESP_ERROR_CHECK(gpio_set_level(21, 0));
    const spi_bus_config_t bus = ILI9341_PANEL_BUS_SPI_CONFIG(
        14, 13, WIDTH * STRIP_HEIGHT * sizeof(*pixels));
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = 15,
        .dc_gpio_num = 2,
        .spi_mode = 0,
        .pclk_hz = 20 * 1000 * 1000,
        .trans_queue_depth = 1,
        .on_color_trans_done = on_transfer_done,
        .user_ctx = transfer_done,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,
                                            &io_config, &io));
    const esp_lcd_panel_dev_config_t config = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(io, &config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));
    draw_screen();
    ESP_ERROR_CHECK(gpio_set_level(21, 1));
}

static int read_axis(uint8_t command)
{
    unsigned int sum = 0;
    for (int i = 0; i < 6; ++i) {
        spi_transaction_t transaction = {
            .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
            .length = 24,
            .tx_data = {command, 0, 0},
        };
        ESP_ERROR_CHECK(spi_device_polling_transmit(touch_device, &transaction));
        if (i > 0) {
            sum += (((unsigned int)transaction.rx_data[1] << 8) |
                    transaction.rx_data[2]) >> 3;
        }
    }
    return (int)(sum / 5);
}

static mafia_point_t read_touch(void)
{
    return (mafia_point_t){read_axis(0xD0), read_axis(0x90)};
}

static void init_touch(void)
{
    const gpio_config_t irq = {.pin_bit_mask = 1ULL << 36, .mode = GPIO_MODE_INPUT};
    ESP_ERROR_CHECK(gpio_config(&irq));
    const spi_bus_config_t bus = {
        .mosi_io_num = 32,
        .miso_io_num = 39,
        .sclk_io_num = 25,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_DISABLED));
    const spi_device_interface_config_t config = {
        .clock_speed_hz = 1000000,
        .mode = 0,
        .spics_io_num = 33,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &config, &touch_device));
    // Power down the ADC and enable its pen interrupt output.
    (void)read_axis(0xD0);
}

static mafia_point_t calibration_press(touch_edge_t *touch)
{
    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        if (touch_edge_update(touch, gpio_get_level(36) == 0, now)) {
            mafia_point_t raw = read_touch();
            while (touch->pressed) {
                now = (uint32_t)(esp_timer_get_time() / 1000);
                touch_edge_update(touch, gpio_get_level(36) == 0, now);
                vTaskDelay(1);
            }
            return raw;
        }
        vTaskDelay(1);
    }
}

static bool inside(mafia_point_t point, int x, int y, int width, int height)
{
    return point.x >= x && point.x < x + width && point.y >= y && point.y < y + height;
}

static bool handle_tap(mafia_point_t point, uint32_t now_ms)
{
    if (game.phase == MAFIA_SETUP) {
        if (options_open) {
            for (unsigned int i = 0; i < OPTIONAL_ROLE_COUNT; ++i) {
                if (inside(point, 12, 48 + (int)i * 42, 216, 34)) {
                    menu.options ^= 1U << i;
                    error = NULL;
                    return true;
                }
            }
            if (inside(point, 12, 276, 216, 38)) {
                options_open = false;
                error = NULL;
                return true;
            }
            return false;
        }
        if (inside(point, 12, 40, 216, 34) || inside(point, 12, 82, 216, 34)) {
            mafia_select(&menu, point.y < 82 ? 0 : 1);
            error = NULL;
            return true;
        }
        int key = mafia_key_at(point);
        if (key >= 0) {
            error = NULL;
            if (key == 9) {
                menu.values[menu.selected] = 0;
                menu.replace = false;
            } else if (key == 11) {
                menu.values[menu.selected] /= 10;
                menu.replace = false;
            } else if (!mafia_digit(&menu, key == 10 ? 0 : (unsigned int)key + 1)) {
                error = "MAX 99 PER FIELD";
            }
            return true;
        }
        if (inside(point, 12, 286, 102, 28)) {
            options_open = true;
            error = NULL;
            return true;
        }
        if (inside(point, 126, 286, 102, 28)) {
            error = validation();
            if (!error && !mafia_start(&game, menu.values[0], menu.values[1], menu.options, esp_random)) {
                ESP_LOGE(TAG, "Failed to prepare a valid role deck");
                error = "START FAILED";
            }
            return true;
        }
    } else if (game.phase == MAFIA_DONE) {
        if (inside(point, 12, 200, 216, 44)) {
            return mafia_open_map(&game);
        }
        if (inside(point, 12, 256, 216, 44)) {
            if (!mafia_new_game(&game)) {
                ESP_LOGE(TAG, "Invalid new-game transition");
                return false;
            }
            mafia_select(&menu, 0);
            error = NULL;
            return true;
        }
    } else if (game.phase == MAFIA_MAP) {
        if (inside(point, 12, 282, 216, 32)) {
            return mafia_close_map(&game);
        }
    } else if (game.phase != MAFIA_WAITING && inside(point, 12, 236, 216, 64)) {
        bool changed;
        if (game.phase == MAFIA_HIDDEN) {
            changed = mafia_reveal(&game, now_ms);
        } else if (game.phase == MAFIA_SHOWN) {
            changed = mafia_next(&game);
        } else {
            ESP_LOGE(TAG, "Invalid role-dealing phase");
            return false;
        }
        if (!changed) {
            ESP_LOGE(TAG, "Invalid role-dealing transition");
        }
        return changed;
    }
    return false;
}

void app_main(void)
{
    init_touch();
    init_display();
    touch_edge_t touch = {0};
    draw_screen();
    uint32_t splash_started = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t splash_now;
    bool force_calibration = false;
    do {
        splash_now = (uint32_t)(esp_timer_get_time() / 1000);
        bool down = gpio_get_level(36) == 0;
        touch_edge_update(&touch, down, splash_now);
        if (down && touch.pressed && (uint32_t)(splash_now - touch.changed_ms) >= 3000) {
            force_calibration = true;
        }
        vTaskDelay(1);
    } while ((uint32_t)(splash_now - splash_started) < SPLASH_MS ||
             touch.candidate || touch.pressed);
    splash_open = false;
    ESP_ERROR_CHECK(nvs_flash_init());
    nvs_handle_t storage;
    ESP_ERROR_CHECK(nvs_open("mafia_roles", NVS_READWRITE, &storage));
    mafia_calibration_t calibration;
    mafia_point_t raw[3];
    bool calibrated = false;
    if (force_calibration) {
        ESP_LOGI(TAG, "Touch recalibration requested");
    } else {
        size_t size = sizeof(raw);
        esp_err_t result = nvs_get_blob(storage, "touch_raw", raw, &size);
        if (result == ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGI(TAG, "No saved touch calibration; calibrate once");
        } else if (result == ESP_ERR_NVS_INVALID_LENGTH) {
            ESP_LOGW(TAG, "Invalid saved calibration size; recalibration required");
        } else {
            ESP_ERROR_CHECK(result);
            calibrated = size == sizeof(raw) &&
                         mafia_calibrate(&calibration, raw[0], raw[1], raw[2]);
            if (!calibrated) {
                ESP_LOGW(TAG, "Invalid saved touch calibration; recalibration required");
            } else {
                ESP_LOGI(TAG, "Restored touch calibration");
            }
        }
    }
    while (!calibrated) {
        for (unsigned int i = 0; i < 3; ++i) {
            calibration_step = i + 1;
            draw_screen();
            raw[i] = calibration_press(&touch);
        }
        calibrated = mafia_calibrate(&calibration, raw[0], raw[1], raw[2]);
        if (!calibrated) {
            ESP_LOGW(TAG, "Invalid touch calibration; tap the three targets again");
        } else {
            ESP_ERROR_CHECK(nvs_set_blob(storage, "touch_raw", raw, sizeof(raw)));
            ESP_ERROR_CHECK(nvs_commit(storage));
            ESP_LOGI(TAG, "Saved touch calibration");
        }
    }
    nvs_close(storage);
    calibration_step = 0;
    draw_screen();
    uint32_t last_frame = (uint32_t)(esp_timer_get_time() / 1000);
    bool dirty = false;
    bool blocked_press = false;
    ESP_LOGI(TAG, "Ready: enter player and mafia counts");
    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        bool was_waiting = game.phase == MAFIA_WAITING;
        bool down = gpio_get_level(36) == 0;
        if (down && !touch.candidate) {
            blocked_press = was_waiting;
        }
        dirty |= mafia_tick(&game, now);
        if (touch_edge_update(&touch, down, now) && !blocked_press && !was_waiting) {
            mafia_point_t point = mafia_touch_map(&calibration, read_touch());
            dirty |= handle_tap(point, now);
        }
        unsigned int remaining = mafia_countdown(&game, now);
        if (remaining != countdown) {
            countdown = remaining;
            dirty = true;
        }
        if (dirty && (uint32_t)(now - last_frame) >= FRAME_MS) {
            draw_screen();
            last_frame = now;
            dirty = false;
        }
        vTaskDelay(1);
    }
}
