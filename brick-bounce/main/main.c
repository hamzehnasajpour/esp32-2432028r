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

#include "breakout.h"
#include "../../common/touch.h"
#include "../../common/font.h"

#define WIDTH 240
#define HEIGHT 320
#define STRIP_HEIGHT 16
#define FRAME_MS 31U
#define BLACK 0x0000
#define WHITE 0xFFFF
#define CYAN 0x07FF
#define GOLD 0xFFE0
#define MUTED 0x8410

static const char *TAG = "brick_bounce";
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint16_t *pixels;
static spi_device_handle_t touch_device;
static bounce_t game;
static int calibration;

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

static void draw_region(int top, int bottom)
{
    if (top < 0) top = 0;
    if (bottom > HEIGHT) bottom = HEIGHT;
    char score[24];
    char status[40];
    snprintf(score, sizeof(score), "SCORE %" PRIu32, game.score);
    snprintf(status, sizeof(status), "LIVES %u  LEVEL %" PRIu32, game.lives, game.level);
    static const uint16_t colors[BRICK_ROWS] = {0xF986, 0xFD20, GOLD, 0x07E0};
    for (int y = top; y < bottom; y += STRIP_HEIGHT) {
        int height = bottom - y < STRIP_HEIGHT ? bottom - y : STRIP_HEIGHT;
        rect(0, y, WIDTH, height, BLACK, y, height);
        text("BRICK BOUNCE", 10, 2, CYAN, y, height);
        if (calibration) {
            text("TAP THE TARGET", 130, 2, WHITE, y, height);
            text(calibration == 1 ? "LEFT" : "RIGHT", 160, 2, GOLD, y, height);
            int x = calibration == 1 ? 32 : 208;
            rect(x - 10, 278, 21, 21, GOLD, y, height);
            rect(x - 2, 284, 5, 9, BLACK, y, height);
        } else {
            text(score, 34, strlen(score) > 20 ? 1 : 2, WHITE, y, height);
            text(status, 54, 1, MUTED, y, height);
            rect(0, 66, WIDTH, 2, MUTED, y, height);
            rect(0, 68, 4, 220, MUTED, y, height);
            rect(236, 68, 4, 220, MUTED, y, height);
            for (int i = 0; i < BRICK_COUNT; ++i) {
                if (game.bricks & (1UL << i)) {
                    rect(brick_x(i), brick_y(i), BRICK_WIDTH, BRICK_HEIGHT,
                         colors[i / BRICK_COLS], y, height);
                    rect(brick_x(i), brick_y(i), BRICK_WIDTH, 2, WHITE, y, height);
                }
            }
            rect((int)game.paddle_x, PADDLE_Y, PADDLE_WIDTH, 8, CYAN, y, height);
            if (game.phase != BOUNCE_OVER) {
                rect((int)game.ball_x - BALL_RADIUS, (int)game.ball_y - BALL_RADIUS,
                     BALL_RADIUS * 2 + 1, BALL_RADIUS * 2 + 1, WHITE, y, height);
            }
            if (game.phase != BOUNCE_PLAY) {
                text(game.phase == BOUNCE_OVER ? "GAME OVER" : "TAP TO LAUNCH",
                     212, 2, GOLD, y, height);
                text(game.phase == BOUNCE_OVER ? "TAP TO RESTART" : "DRAG TO MOVE",
                     236, 2, WHITE, y, height);
            }
            text("RETRO BRICK BREAKER", 304, 1, MUTED, y, height);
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
    draw_region(0, HEIGHT);
    ESP_ERROR_CHECK(gpio_set_level(21, 1));
}

static int read_axis(uint8_t command)
{
    unsigned int sum = 0;
    for (int i = 0; i < 4; ++i) {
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
    return (int)(sum / 3);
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

static void calibration_press(touch_edge_t *touch, int *x, int *y)
{
    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        if (touch_edge_update(touch, gpio_get_level(36) == 0, now)) {
            *x = read_axis(0xD0);
            *y = read_axis(0x90);
            while (touch->pressed) {
                now = (uint32_t)(esp_timer_get_time() / 1000);
                touch_edge_update(touch, gpio_get_level(36) == 0, now);
                vTaskDelay(1);
            }
            return;
        }
        vTaskDelay(1);
    }
}

void app_main(void)
{
    bounce_start(&game);
    calibration = 1;
    init_touch();
    init_display();
    touch_edge_t touch = {0};
    int left_x, left_y, right_x, right_y;
    do {
        calibration = 1;
        draw_region(0, HEIGHT);
        calibration_press(&touch, &left_x, &left_y);
        calibration = 2;
        draw_region(0, HEIGHT);
        calibration_press(&touch, &right_x, &right_y);
        if (abs(right_x - left_x) < 1000 && abs(right_y - left_y) < 1000) {
            ESP_LOGW(TAG, "Calibration points too close; tap left and right targets again");
        }
    } while (abs(right_x - left_x) < 1000 && abs(right_y - left_y) < 1000);
    bool use_x = abs(right_x - left_x) >= abs(right_y - left_y);
    int left_raw = use_x ? left_x : left_y;
    int right_raw = use_x ? right_x : right_y;
    calibration = 0;
    draw_region(0, HEIGHT);
    bounce_t rendered = game;
    uint32_t last_frame = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t last_step = last_frame;
    uint32_t last_touch = last_frame;
    uint32_t accumulator = 0;
    ESP_LOGI(TAG, "Ready: touch calibration complete; tap to launch");

    while (true) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        uint32_t elapsed = (uint32_t)(now - last_step);
        last_step = now;
        if (elapsed > 100) {
            ESP_LOGW(TAG, "Game loop delayed %" PRIu32 " ms; limiting physics catch-up", elapsed);
            elapsed = 100;
        }
        accumulator += elapsed;
        while (accumulator >= 10) {
            bounce_step(&game);
            accumulator -= 10;
        }
        bool down = gpio_get_level(36) == 0;
        if (touch_edge_update(&touch, down, now)) {
            if (game.phase == BOUNCE_OVER) {
                bounce_start(&game);
            } else {
                bounce_launch(&game);
            }
        }
        if (down && touch.pressed && (uint32_t)(now - last_touch) >= 10) {
            int raw = read_axis(use_x ? 0xD0 : 0x90);
            bounce_paddle(&game, bounce_touch_x(raw, left_raw, right_raw));
            last_touch = now;
        }
        if ((uint32_t)(now - last_frame) >= FRAME_MS) {
            if (game.phase != rendered.phase || game.level != rendered.level) {
                draw_region(24, 288);
            } else {
                if (game.score != rendered.score || game.lives != rendered.lives) {
                    draw_region(24, 66);
                }
                uint32_t changed_bricks = game.bricks ^ rendered.bricks;
                for (int row = 0; row < BRICK_ROWS; ++row) {
                    if (changed_bricks & (31UL << (row * BRICK_COLS))) {
                        draw_region(84 + row * 18, 84 + row * 18 + BRICK_HEIGHT);
                    }
                }
                if (game.ball_x != rendered.ball_x || game.ball_y != rendered.ball_y) {
                    int top = (int)(game.ball_y < rendered.ball_y ? game.ball_y : rendered.ball_y) - 4;
                    int bottom = (int)(game.ball_y > rendered.ball_y ? game.ball_y : rendered.ball_y) + 5;
                    draw_region(top, bottom);
                }
                if (game.paddle_x != rendered.paddle_x) {
                    draw_region(PADDLE_Y, PADDLE_Y + 8);
                }
            }
            if (game.phase != rendered.phase) {
                ESP_LOGI(TAG, "State=%d, lives=%u, score=%" PRIu32,
                         game.phase, game.lives, game.score);
            }
            rendered = game;
            last_frame = now;
        }
        vTaskDelay(1);
    }
}
