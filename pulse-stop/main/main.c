#include <inttypes.h>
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
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "pulse.h"

#define WIDTH 240
#define HEIGHT 320
#define STRIP_HEIGHT 16
#define FRAME_MS 31U
#define BACKGROUND 0x1084
#define PANEL 0x2149
#define GREEN 0x07F2
#define WHITE 0xFFFF
#define MUTED 0xA576
#define RED 0xF986
#define GOLD 0xFFE0

static const char *TAG = "pulse_stop";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *pixels;
static pulse_t game;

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
    {'F', {31, 16, 16, 30, 16, 16, 16}},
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
    {'V', {17, 17, 17, 17, 17, 10, 4}},
    {'Y', {17, 17, 10, 4, 4, 4, 4}},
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

static void text(const char *s, int y, int scale, uint16_t color,
                 int strip_y, int strip_height)
{
    int x = (WIDTH - ((int)strlen(s) * 6 - 1) * scale) / 2;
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

static void draw_region(int top, int bottom, int marker, uint32_t now_ms)
{
    char score[24];
    char clock[24];
    char detail[24];
    snprintf(score, sizeof(score), "%" PRIu32, game.score);
    snprintf(clock, sizeof(clock), "TIME %" PRIu32, pulse_seconds(&game, now_ms));
    snprintf(detail, sizeof(detail), game.phase == PULSE_PLAYING ?
             "COMBO %" PRIu32 : "BEST %" PRIu32,
             game.phase == PULSE_PLAYING ? game.combo : game.best);
    const char *message = "TAP IN GREEN";
    uint16_t message_color = WHITE;
    if (game.has_result && (uint32_t)(now_ms - game.last_tap_ms) < 800) {
        message = game.result == PULSE_PERFECT ? "PERFECT" :
                  game.result == PULSE_GOOD ? "GOOD" : "MISS";
        message_color = game.result == PULSE_MISS ? RED : GOLD;
    }

    for (int y = top; y < bottom; y += STRIP_HEIGHT) {
        int height = bottom - y < STRIP_HEIGHT ? bottom - y : STRIP_HEIGHT;
        rect(0, y, WIDTH, height, BACKGROUND, y, height);
        rect(12, 16, 216, 288, PANEL, y, height);
        rect(12, 16, 216, 4, GREEN, y, height);
        text("PULSE STOP", 42, 3, WHITE, y, height);
        if (game.phase == PULSE_READY) {
            text("30 SECOND CHALLENGE", 92, 2, MUTED, y, height);
            text("TAP IN GREEN", 126, 2, WHITE, y, height);
            text("TAP TO START", 230, 2, GREEN, y, height);
            text("HOLD COUNTS ONCE", 272, 2, MUTED, y, height);
        } else {
            text(game.phase == PULSE_OVER ? "TIME UP" : clock, 86, 2, MUTED, y, height);
            text(score, 115, 4, GREEN, y, height);
            text(game.phase == PULSE_OVER ? "ROUND OVER" : message, 214, 2,
                 message_color, y, height);
            text(detail, 244, 2, WHITE, y, height);
            text(game.phase == PULSE_OVER ? "TAP TO RESTART" : "CENTER IS PERFECT",
                 278, 2, MUTED, y, height);
        }
        rect(BAR_LEFT, 166, BAR_RIGHT - BAR_LEFT + 1, 30, BACKGROUND, y, height);
        rect(BAR_CENTER - GOOD_RADIUS, 166, GOOD_RADIUS * 2 + 1, 30,
             GREEN, y, height);
        rect(BAR_CENTER - PERFECT_RADIUS, 166, PERFECT_RADIUS * 2 + 1, 30,
             GOLD, y, height);
        if (game.phase != PULSE_OVER) {
            rect(marker - 2, 158, 5, 46, WHITE, y, height);
        }
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH, y + height, pixels));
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
    draw_region(0, HEIGHT, BAR_CENTER, 0);
    ESP_ERROR_CHECK(gpio_set_level(21, 1));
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
    spi_device_handle_t touch;
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &config, &touch));
    // Power down the ADC and enable the touchscreen's pen interrupt.
    spi_transaction_t transaction = {
        .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
        .length = 24,
        .tx_data = {0xD0, 0, 0},
    };
    ESP_ERROR_CHECK(spi_device_polling_transmit(touch, &transaction));
}

void app_main(void)
{
    init_touch();
    init_display();
    touch_edge_t touch = {0};
    int visible_marker = BAR_CENTER;
    int press_marker = BAR_CENTER;
    bool full_redraw = false;
    bool hud_dirty = false;
    bool feedback_visible = false;
    uint32_t last_frame_ms = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t last_seconds = 30;
    ESP_LOGI(TAG, "Ready: tap anywhere to start Pulse Stop");

    while (true) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        bool down = gpio_get_level(36) == 0;
        // Judge the frame visible at initial contact, not 20 ms later after debounce.
        if (down && !touch.candidate) {
            press_marker = visible_marker;
        }
        bool ended = pulse_tick(&game, now_ms);
        if (ended) {
            full_redraw = true;
            ESP_LOGI(TAG, "Round over: score=%" PRIu32 ", best=%" PRIu32,
                     game.score, game.best);
        }
        if (touch_edge_update(&touch, down, now_ms)) {
            if (game.phase != PULSE_PLAYING && !ended) {
                pulse_start(&game, now_ms);
                full_redraw = true;
            } else if (game.phase == PULSE_PLAYING && pulse_tap(&game, press_marker, now_ms)) {
                hud_dirty = true;
            }
        }
        bool feedback = game.has_result && (uint32_t)(now_ms - game.last_tap_ms) < 800;
        uint32_t seconds = game.phase == PULSE_READY ? 30 : pulse_seconds(&game, now_ms);
        if (feedback != feedback_visible || seconds != last_seconds) {
            hud_dirty = true;
        }
        if ((uint32_t)(now_ms - last_frame_ms) >= FRAME_MS &&
            (full_redraw || hud_dirty || game.phase == PULSE_PLAYING)) {
            int marker = game.phase == PULSE_PLAYING ? pulse_marker(&game, now_ms) : BAR_CENTER;
            if (full_redraw) {
                draw_region(0, HEIGHT, marker, now_ms);
            } else {
                if (hud_dirty) {
                    draw_region(80, 152, marker, now_ms);
                    draw_region(208, 304, marker, now_ms);
                }
                draw_region(152, 208, marker, now_ms);
            }
            visible_marker = marker;
            last_frame_ms = now_ms;
            last_seconds = seconds;
            feedback_visible = feedback;
            hud_dirty = false;
            full_redraw = false;
        }
        vTaskDelay(1);
    }
}
