#include <inttypes.h>
#include <stdint.h>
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
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "clicker.h"

#define WIDTH 240
#define HEIGHT 320
#define STRIP_HEIGHT 16
#define SCORE_TOP 120
#define SCORE_BOTTOM HEIGHT
#define RESET_TOP 276
#define RESET_BOTTOM 300
#define MENU_WIDTH 176
#define MENU_ICON_RIGHT 48
#define MENU_ICON_BOTTOM 52
#define FRAME_INTERVAL_MS 31

#define LCD_HOST SPI2_HOST
#define TOUCH_HOST SPI3_HOST
#define LCD_MOSI 13
#define LCD_CLK 14
#define LCD_CS 15
#define LCD_DC 2
#define LCD_BL 21
#define TOUCH_MOSI 32
#define TOUCH_MISO 39
#define TOUCH_CLK 25
#define TOUCH_CS 33
#define TOUCH_IRQ 36

#define BACKGROUND 0x1084
#define PANEL 0x2149
#define ACCENT 0x07F2
#define WHITE 0xFFFF
#define MUTED 0xA576

static const char *TAG = "tap_points";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *pixels;
static spi_device_handle_t touch;
static game_t game;
static nvs_handle_t game_storage;
static bool menu_open;
static int menu_scroll;
static int render_clip_top;
static int render_clip_bottom = HEIGHT;

typedef struct {
    uint32_t version;
    uint64_t score;
    uint32_t upgrades;
    uint32_t tap_upgrades;
    uint32_t auto_boosts;
    uint32_t extra_upgrades[EXTRA_UPGRADES];
} saved_game_t;

typedef struct {
    uint32_t version;
    uint64_t score;
    uint32_t upgrades;
} saved_game_v1_t;

typedef struct {
    uint32_t version;
    uint64_t score;
    uint32_t upgrades;
    uint32_t tap_upgrades;
} saved_game_v2_t;

typedef struct {
    uint32_t version;
    uint64_t score;
    uint32_t upgrades;
    uint32_t tap_upgrades;
    uint32_t auto_boosts;
} saved_game_v3_t;

static void save_game(void);

static void init_game_storage(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("tap_points", NVS_READWRITE, &game_storage));

    saved_game_t saved = {0};
    size_t size = sizeof(saved);
    esp_err_t err = nvs_get_blob(game_storage, "game", &saved, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return;
    }
    if (err == ESP_ERR_NVS_INVALID_LENGTH) {
        ESP_LOGW(TAG, "Saved game data has an unexpected size; starting a new game");
        return;
    }
    ESP_ERROR_CHECK(err);
    if (saved.version == 1 && size == sizeof(saved_game_v1_t)) {
        game.score = saved.score;
        game.upgrades = saved.upgrades;
        ESP_LOGI(TAG, "Migrating saved game data");
        save_game();
        return;
    }
    if (saved.version == 2 && size == sizeof(saved_game_v2_t)) {
        game.score = saved.score;
        game.upgrades = saved.upgrades;
        game.tap_upgrades = saved.tap_upgrades;
        ESP_LOGI(TAG, "Migrating saved game data");
        save_game();
        return;
    }
    if (saved.version == 3 && size == sizeof(saved_game_v3_t)) {
        game.score = saved.score;
        game.upgrades = saved.upgrades;
        game.tap_upgrades = saved.tap_upgrades;
        game.auto_boosts = saved.auto_boosts;
        ESP_LOGI(TAG, "Migrating saved game data");
        save_game();
        return;
    }
    if (size != sizeof(saved) || saved.version != 4) {
        ESP_LOGW(TAG, "Saved game data has an unsupported version; starting a new game");
        return;
    }

    game.score = saved.score;
    game.upgrades = saved.upgrades;
    game.tap_upgrades = saved.tap_upgrades;
    game.auto_boosts = saved.auto_boosts;
    memcpy(game.extra_upgrades, saved.extra_upgrades, sizeof(game.extra_upgrades));
    ESP_LOGI(TAG, "Loaded game: score=%" PRIu64 ", auto=%" PRIu64 ", tap=%" PRIu32,
             game.score, game_auto_rate(&game), game.tap_upgrades);
}

static void save_game(void)
{
    saved_game_t saved = {
        .version = 4,
        .score = game.score,
        .upgrades = game.upgrades,
        .tap_upgrades = game.tap_upgrades,
        .auto_boosts = game.auto_boosts,
    };
    memcpy(saved.extra_upgrades, game.extra_upgrades, sizeof(saved.extra_upgrades));
    ESP_ERROR_CHECK(nvs_set_blob(game_storage, "game", &saved, sizeof(saved)));
    ESP_ERROR_CHECK(nvs_commit(game_storage));
}

typedef struct {
    char character;
    uint8_t rows[7];
} glyph_t;

static const glyph_t font[] = {
    {'0', {14, 17, 19, 21, 25, 17, 14}},
    {'1', {4, 12, 4, 4, 4, 4, 14}},
    {'2', {14, 17, 1, 2, 4, 8, 31}},
    {'3', {30, 1, 1, 14, 1, 1, 30}},
    {'4', {2, 6, 10, 18, 31, 2, 2}},
    {'5', {31, 16, 16, 30, 1, 1, 30}},
    {'6', {14, 16, 16, 30, 17, 17, 14}},
    {'7', {31, 1, 2, 4, 8, 8, 8}},
    {'8', {14, 17, 17, 14, 17, 17, 14}},
    {'9', {14, 17, 17, 15, 1, 1, 14}},
    {'A', {14, 17, 17, 31, 17, 17, 17}},
    {'B', {30, 17, 17, 30, 17, 17, 30}},
    {'C', {14, 17, 16, 16, 16, 17, 14}},
    {'D', {30, 17, 17, 17, 17, 17, 30}},
    {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'G', {14, 17, 16, 23, 17, 17, 15}},
    {'H', {17, 17, 17, 31, 17, 17, 17}},
    {'I', {14, 4, 4, 4, 4, 4, 14}},
    {'L', {16, 16, 16, 16, 16, 16, 31}},
    {'M', {17, 27, 21, 21, 17, 17, 17}},
    {'N', {17, 25, 21, 19, 17, 17, 17}},
    {'O', {14, 17, 17, 17, 17, 17, 14}},
    {'P', {30, 17, 17, 30, 16, 16, 16}},
    {'R', {30, 17, 17, 30, 20, 18, 17}},
    {'S', {15, 16, 16, 14, 1, 1, 30}},
    {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'U', {17, 17, 17, 17, 17, 17, 14}},
    {'W', {17, 17, 17, 21, 21, 21, 10}},
    {'X', {17, 17, 10, 4, 10, 17, 17}},
    {'Y', {17, 17, 10, 4, 4, 4, 4}},
    {'+', {0, 4, 4, 31, 4, 4, 0}},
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
    if (y0 < render_clip_top) {
        y0 = render_clip_top;
    }
    if (y1 > render_clip_bottom) {
        y1 = render_clip_bottom;
    }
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
            if (font[i].character != *s) {
                continue;
            }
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
    int x = (WIDTH - ((int)strlen(s) * 6 - 1) * scale) / 2;
    text_at(s, x, y, scale, color, strip_y, strip_height);
}

static void draw_region(int top, int bottom)
{
    char number[21];
    char rate[32];
    char multiplier[32];
    snprintf(number, sizeof(number), "%" PRIu64, game.score);
    snprintf(rate, sizeof(rate), "AUTO %" PRIu64, game_auto_rate(&game));
    snprintf(multiplier, sizeof(multiplier), "TAP %" PRIu64, game_tap_points(&game));
    size_t digits = strlen(number);
    int number_scale = digits <= 8 ? 5 : digits <= 13 ? 3 : 2;
    const uint64_t costs[] = {game_cost(&game), game_tap_upgrade_cost(&game),
                              game_auto_boost_cost(&game),
                              game_extra_upgrade_cost(&game, 0),
                              game_extra_upgrade_cost(&game, 1),
                              game_extra_upgrade_cost(&game, 2)};
    const uint32_t counts[] = {game.upgrades, game.tap_upgrades, game.auto_boosts,
                               game.extra_upgrades[0], game.extra_upgrades[1],
                               game.extra_upgrades[2]};
    static const char *names[] = {"AUTO UPGRADE", "TAP UPGRADE", "AUTO BOOST",
                                  "AUTO 10", "AUTO 25", "AUTO 100"};
    static const char *effects[] = {"PLUS 1 SEC", "PLUS 1 TAP", "PLUS 5 SEC",
                                    "PLUS 10 SEC", "PLUS 25 SEC", "PLUS 100 SEC"};

    for (int y = top; y < bottom; y += STRIP_HEIGHT) {
        int height = bottom - y < STRIP_HEIGHT ? bottom - y : STRIP_HEIGHT;
        rect(0, y, WIDTH, height, BACKGROUND, y, height);
        rect(12, 16, 216, 288, PANEL, y, height);
        rect(12, 16, 216, 4, ACCENT, y, height);
        rect(10, 16, 36, 2, WHITE, y, height);
        rect(10, 46, 36, 2, WHITE, y, height);
        rect(10, 16, 2, 32, WHITE, y, height);
        rect(44, 16, 2, 32, WHITE, y, height);
        rect(16, 23, 24, 2, WHITE, y, height);
        rect(16, 30, 24, 2, WHITE, y, height);
        rect(16, 37, 24, 2, WHITE, y, height);
        text("TAP POINTS", 56, 3, WHITE, y, height);
        text("POINTS", 108, 2, MUTED, y, height);
        text(number, 153 - 7 * number_scale / 2, number_scale, ACCENT, y, height);
        text(rate, 188, 2, ACCENT, y, height);
        text(multiplier, 206, 1, ACCENT, y, height);
        rect(12, RESET_TOP, WIDTH - 24, 2, MUTED, y, height);
        rect(12, RESET_BOTTOM - 2, WIDTH - 24, 2, MUTED, y, height);
        rect(12, RESET_TOP, 2, RESET_BOTTOM - RESET_TOP, MUTED, y, height);
        rect(WIDTH - 14, RESET_TOP, 2, RESET_BOTTOM - RESET_TOP, MUTED, y, height);
        text("RESET ALL", 284, 1, WHITE, y, height);

        if (menu_open) {
            rect(0, 0, MENU_WIDTH, HEIGHT, PANEL, y, height);
            rect(MENU_WIDTH - 2, 0, 2, HEIGHT, ACCENT, y, height);
            rect(MENU_WIDTH - 40, 16, 32, 2, WHITE, y, height);
            rect(MENU_WIDTH - 40, 46, 32, 2, WHITE, y, height);
            rect(MENU_WIDTH - 40, 16, 2, 32, WHITE, y, height);
            rect(MENU_WIDTH - 10, 16, 2, 32, WHITE, y, height);
            text_at("MENU", 16, 26, 2, WHITE, y, height);
            text_at("X", MENU_WIDTH - 28, 24, 2, WHITE, y, height);
            text_at("UPGRADES", 16, 56, 1, MUTED, y, height);
            render_clip_top = MENU_LIST_TOP;
            render_clip_bottom = MENU_LIST_BOTTOM;
            for (int i = 0; i < MENU_ITEM_COUNT; ++i) {
                int item_top = MENU_LIST_TOP + i * MENU_ITEM_SPACING - menu_scroll;
                uint16_t color = game.score >= costs[i] && counts[i] < UINT32_MAX
                    ? ACCENT : MUTED;
                char cost_text[32];
                snprintf(cost_text, sizeof(cost_text), "COST %" PRIu64, costs[i]);
                rect(8, item_top, MENU_WIDTH - 16, 2, color, y, height);
                rect(8, item_top + MENU_ITEM_HEIGHT - 2, MENU_WIDTH - 16, 2, color, y, height);
                rect(8, item_top, 2, MENU_ITEM_HEIGHT, color, y, height);
                rect(MENU_WIDTH - 10, item_top, 2, MENU_ITEM_HEIGHT, color, y, height);
                text_at(names[i], 16, item_top + 8, 1, WHITE, y, height);
                text_at(cost_text, 16, item_top + 24, 1, color, y, height);
                text_at(effects[i], 16, item_top + 40, 1, WHITE, y, height);
            }
            render_clip_top = 0;
            render_clip_bottom = HEIGHT;
            rect(MENU_WIDTH - 5, MENU_LIST_TOP, 2, MENU_LIST_BOTTOM - MENU_LIST_TOP,
                 MUTED, y, height);
            int thumb_height = (MENU_LIST_BOTTOM - MENU_LIST_TOP) *
                               (MENU_LIST_BOTTOM - MENU_LIST_TOP) /
                               (MENU_LIST_BOTTOM - MENU_LIST_TOP + MENU_SCROLL_MAX);
            int thumb_y = MENU_LIST_TOP + menu_scroll *
                          (MENU_LIST_BOTTOM - MENU_LIST_TOP - thumb_height) / MENU_SCROLL_MAX;
            rect(MENU_WIDTH - 5, thumb_y, 2, thumb_height, WHITE, y, height);
        }

        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH, y + height, pixels));
        if (xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            ESP_LOGE(TAG, "Display transfer timed out");
            abort();
        }
    }
}

static bool buy_menu_item(int item, uint32_t now_ms)
{
    bool purchased;
    switch (item) {
    case 0:
        purchased = game_buy(&game, now_ms);
        break;
    case 1:
        purchased = game_buy_tap_upgrade(&game);
        break;
    case 2:
        purchased = game_buy_auto_boost(&game, now_ms);
        break;
    default:
        purchased = game_buy_extra_upgrade(&game, (unsigned int)(item - 3), now_ms);
        break;
    }
    if (purchased) {
        ESP_LOGI(TAG, "Upgrade %d purchased", item + 1);
    } else {
        ESP_LOGI(TAG, "Upgrade %d unavailable", item + 1);
    }
    return purchased;
}

static void init_display(void)
{
    transfer_done = xSemaphoreCreateBinary();
    pixels = heap_caps_malloc(WIDTH * STRIP_HEIGHT * sizeof(*pixels), MALLOC_CAP_DMA);
    if (!transfer_done || !pixels) {
        ESP_LOGE(TAG, "Failed to allocate display resources");
        abort();
    }

    const gpio_config_t backlight = {
        .pin_bit_mask = 1ULL << LCD_BL,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&backlight));
    ESP_ERROR_CHECK(gpio_set_level(LCD_BL, 0));

    const spi_bus_config_t bus = ILI9341_PANEL_BUS_SPI_CONFIG(
        LCD_CLK, LCD_MOSI, WIDTH * STRIP_HEIGHT * sizeof(*pixels));
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO));

    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = LCD_CS,
        .dc_gpio_num = LCD_DC,
        .spi_mode = 0,
        .pclk_hz = 20 * 1000 * 1000,
        .trans_queue_depth = 1,
        .on_color_trans_done = on_transfer_done,
        .user_ctx = transfer_done,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_config, &io));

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
    draw_region(0, HEIGHT);
    ESP_ERROR_CHECK(gpio_set_level(LCD_BL, 1));
}

static void init_touch(void)
{
    const gpio_config_t irq = {
        .pin_bit_mask = 1ULL << TOUCH_IRQ,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&irq));

    const spi_bus_config_t bus = {
        .mosi_io_num = TOUCH_MOSI,
        .miso_io_num = TOUCH_MISO,
        .sclk_io_num = TOUCH_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(TOUCH_HOST, &bus, SPI_DMA_DISABLED));
    const spi_device_interface_config_t config = {
        .clock_speed_hz = 1000000,
        .mode = 0,
        .spics_io_num = TOUCH_CS,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(TOUCH_HOST, &config, &touch));

    // Power down the XPT2046 ADC and enable its pen interrupt output.
    spi_transaction_t transaction = {
        .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
        .length = 24,
        .tx_data = {0xD0, 0, 0},
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(touch, &transaction));
}

static int read_touch_axis(uint8_t command)
{
    unsigned int sum = 0;
    for (int i = 0; i < 6; ++i) {
        spi_transaction_t transaction = {
            .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
            .length = 24,
            .tx_data = {command, 0, 0},
        };
        ESP_ERROR_CHECK(spi_device_polling_transmit(touch, &transaction));
        if (i > 0) {
            sum += (((unsigned int)transaction.rx_data[1] << 8) |
                    transaction.rx_data[2]) >> 3;
        }
    }
    return (int)(sum / 5);
}

static int read_touch_x(void)
{
    return read_touch_axis(0xD0);
}

static int read_touch_y(void)
{
    return read_touch_axis(0x90);
}

static int calibration_press(clicker_t *clicker, bool horizontal)
{
    while (true) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        if (clicker_update(clicker, gpio_get_level(TOUCH_IRQ) == 0, now_ms)) {
            int raw = horizontal ? read_touch_x() : read_touch_y();
            while (clicker->pressed) {
                now_ms = (uint32_t)(esp_timer_get_time() / 1000);
                clicker_update(clicker, gpio_get_level(TOUCH_IRQ) == 0, now_ms);
                vTaskDelay(1);
            }
            return raw;
        }
        vTaskDelay(1);
    }
}

static void draw_calibration_x(bool right)
{
    for (int y = 0; y < HEIGHT; y += STRIP_HEIGHT) {
        rect(0, y, WIDTH, STRIP_HEIGHT, BACKGROUND, y, STRIP_HEIGHT);
        text("TAP THE BAR", 130, 2, WHITE, y, STRIP_HEIGHT);
        text(right ? "SIDE 2" : "SIDE 1", 162, 2, ACCENT, y, STRIP_HEIGHT);
        rect((right ? 208 : 32) - 4, 0, 8, HEIGHT, ACCENT, y, STRIP_HEIGHT);
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH,
                                                 y + STRIP_HEIGHT, pixels));
        if (xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            ESP_LOGE(TAG, "Horizontal calibration display transfer timed out");
            abort();
        }
    }
}

static void draw_calibration(bool bottom)
{
    for (int y = 0; y < HEIGHT; y += STRIP_HEIGHT) {
        rect(0, y, WIDTH, STRIP_HEIGHT, BACKGROUND, y, STRIP_HEIGHT);
        text("TAP THE BAR", 130, 2, WHITE, y, STRIP_HEIGHT);
        text(bottom ? "BOTTOM" : "TOP", 162, 2, ACCENT, y, STRIP_HEIGHT);
        rect(0, (bottom ? 288 : 32) - 4, WIDTH, 8, ACCENT, y, STRIP_HEIGHT);
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH,
                                                 y + STRIP_HEIGHT, pixels));
        if (xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
            ESP_LOGE(TAG, "Calibration display transfer timed out");
            abort();
        }
    }
}

void app_main(void)
{
    init_game_storage();
    init_touch();
    init_display();

    clicker_t clicker = {0};
    int top_raw;
    int bottom_raw;
    int left_raw;
    int right_raw;
    do {
        draw_calibration(false);
        top_raw = calibration_press(&clicker, false);
        draw_calibration(true);
        bottom_raw = calibration_press(&clicker, false);
        if (abs(bottom_raw - top_raw) < 1000) {
            ESP_LOGW(TAG, "Calibration points too close; tap the top and bottom bars again");
        }
    } while (abs(bottom_raw - top_raw) < 1000);
    do {
        draw_calibration_x(false);
        left_raw = calibration_press(&clicker, true);
        draw_calibration_x(true);
        right_raw = calibration_press(&clicker, true);
        if (abs(right_raw - left_raw) < 1000) {
            ESP_LOGW(TAG, "Horizontal calibration points too close; tap both side bars again");
        }
    } while (abs(right_raw - left_raw) < 1000);
    game.last_auto_ms = (uint32_t)(esp_timer_get_time() / 1000);
    draw_region(0, HEIGHT);
    bool dirty = false;
    bool menu_touch_active = false;
    bool menu_touch_dragged = false;
    bool menu_stop_only = false;
    int menu_touch_x = 0;
    int menu_touch_y = 0;
    int menu_touch_initial_scroll = 0;
    int menu_velocity = 0;
    uint32_t last_touch_sample_ms = 0;
    uint32_t last_scroll_step_ms = 0;
    uint32_t last_frame_ms = (uint32_t)(esp_timer_get_time() / 1000);

    while (true) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        bool state_changed = game_tick(&game, now_ms);
        dirty |= state_changed;
        bool full_redraw = false;
        bool was_pressed = clicker.pressed;
        bool touching = gpio_get_level(TOUCH_IRQ) == 0;
        if (menu_open && touching && !menu_touch_active && menu_velocity != 0) {
            menu_velocity = 0;
            menu_stop_only = true;
        }
        bool pressed = clicker_update(&clicker, touching, now_ms);
        if (!touching && !clicker.pressed && !menu_touch_active) {
            menu_stop_only = false;
        }
        if (pressed) {
            int screen_x = touch_screen_x(read_touch_x(), left_raw, right_raw);
            int screen_y = touch_screen_y(read_touch_y(), top_raw, bottom_raw);
            if (menu_open) {
                menu_touch_active = true;
                menu_touch_dragged = menu_stop_only;
                menu_stop_only = false;
                menu_touch_x = screen_x;
                menu_touch_y = screen_y;
                menu_touch_initial_scroll = menu_scroll;
                last_touch_sample_ms = now_ms;
            } else if (screen_x < MENU_ICON_RIGHT && screen_y < MENU_ICON_BOTTOM) {
                menu_open = true;
                full_redraw = true;
                dirty = true;
            } else if (screen_y >= RESET_TOP && screen_y < RESET_BOTTOM) {
                game_reset(&game);
                dirty = true;
                state_changed = true;
                ESP_LOGI(TAG, "All game progress reset");
            } else if (screen_y < RESET_TOP && game_manual_tap(&game)) {
                dirty = true;
                state_changed = true;
            }
        }
        if (menu_touch_active && clicker.pressed && touching &&
            menu_touch_x < MENU_WIDTH && menu_touch_y >= MENU_LIST_TOP &&
            (uint32_t)(now_ms - last_touch_sample_ms) >= 20) {
            int current_y = touch_screen_y(read_touch_y(), top_raw, bottom_raw);
            uint32_t elapsed_ms = (uint32_t)(now_ms - last_touch_sample_ms);
            last_touch_sample_ms = now_ms;
            if (menu_touch_is_drag(menu_touch_y, current_y)) {
                menu_touch_dragged = true;
            }
            if (menu_touch_dragged) {
                int scroll = menu_scroll_position(menu_touch_initial_scroll,
                                                  menu_touch_y, current_y);
                menu_velocity = (scroll - menu_scroll) * FRAME_INTERVAL_MS / (int)elapsed_ms;
                if (menu_velocity > 20) {
                    menu_velocity = 20;
                } else if (menu_velocity < -20) {
                    menu_velocity = -20;
                }
                if (scroll != menu_scroll) {
                    menu_scroll = scroll;
                    dirty = true;
                }
            }
        }
        if (menu_touch_active && was_pressed && !clicker.pressed) {
            menu_touch_active = false;
            if (!menu_touch_dragged) {
                if (menu_touch_x >= MENU_WIDTH ||
                    (menu_touch_x >= MENU_WIDTH - 40 &&
                     menu_touch_y < MENU_ICON_BOTTOM)) {
                    menu_open = false;
                    menu_velocity = 0;
                    full_redraw = true;
                    dirty = true;
                } else {
                    int item = menu_item_at(menu_touch_y, menu_scroll);
                    if (item >= 0 && buy_menu_item(item, now_ms)) {
                        dirty = true;
                        state_changed = true;
                    }
                }
            } else if ((uint32_t)(now_ms - last_touch_sample_ms) <= 100) {
                last_scroll_step_ms = now_ms;
            } else {
                menu_velocity = 0;
            }
        }
        if (menu_open && !menu_touch_active && !touching && menu_velocity != 0 &&
            (uint32_t)(now_ms - last_scroll_step_ms) >= FRAME_INTERVAL_MS) {
            int scroll = menu_scroll_clamp(menu_scroll + menu_velocity);
            if (scroll == menu_scroll) {
                menu_velocity = 0;
            } else {
                menu_scroll = scroll;
                menu_velocity = menu_scroll_decelerate(menu_velocity);
                dirty = true;
            }
            last_scroll_step_ms = now_ms;
        }
        if (state_changed) {
            save_game();
        }
        if (dirty && (full_redraw || (uint32_t)(now_ms - last_frame_ms) >= FRAME_INTERVAL_MS)) {
            draw_region(full_redraw || menu_open ? 0 : SCORE_TOP, SCORE_BOTTOM);
            last_frame_ms = now_ms;
            dirty = false;
        }
        vTaskDelay(1);
    }
}
