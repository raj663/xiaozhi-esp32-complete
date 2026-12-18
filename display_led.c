#include "board_config.h"
#include "assistant_types.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "DISPLAY_LED";
static uint8_t fb[OLED_WIDTH * (OLED_HEIGHT / 8)];
static i2c_master_bus_handle_t i2c_bus = NULL;
static i2c_master_dev_handle_t oled_dev = NULL;

static void oled_write_cmd(uint8_t cmd) {
    if (!oled_dev) return;
    uint8_t pkt[2] = { 0x00, cmd };
    i2c_master_transmit(oled_dev, pkt, sizeof(pkt), 100);
}

static void fb_clear(void) {
    memset(fb, 0, sizeof(fb));
}

static void fb_draw_rect(int x0, int y0, int w, int h, bool fill) {
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= OLED_HEIGHT) continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= OLED_WIDTH) continue;
            if (fill || x == x0 || x == x0 + w - 1 || y == y0 || y == y0 + h - 1) {
                fb[(y / 8) * OLED_WIDTH + x] |= (uint8_t)(1U << (y % 8));
            }
        }
    }
}

static void oled_present(void) {
    if (!oled_dev) return;
    for (uint8_t page = 0; page < (OLED_HEIGHT / 8); page++) {
        oled_write_cmd((uint8_t)(0xB0 + page));
#if (OLED_DRIVER_TYPE == 2)
        oled_write_cmd(0x02);
        oled_write_cmd(0x10);
#else
        oled_write_cmd(0x00);
        oled_write_cmd(0x10);
#endif
        uint8_t buf[1 + OLED_WIDTH];
        buf[0] = 0x40;
        memcpy(&buf[1], &fb[page * OLED_WIDTH], OLED_WIDTH);
        i2c_master_transmit(oled_dev, buf, sizeof(buf), 100);
    }
}

esp_err_t display_led_init(void) {
    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << PIN_LED_STATUS),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&led_cfg);
    if (err != ESP_OK) return err;
    gpio_set_level(PIN_LED_STATUS, 0);

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    err = i2c_new_master_bus(&bus_cfg, &i2c_bus);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "I2C bus init warning: %s", esp_err_to_name(err));
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = OLED_I2C_ADDR,
        .scl_speed_hz = 400000,
    };
    err = i2c_master_bus_add_device(i2c_bus, &dev_cfg, &oled_dev);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "OLED add device warning: %s", esp_err_to_name(err));
        return err;
    }

    oled_write_cmd(0xAE);
    oled_write_cmd(0x20); oled_write_cmd(0x00);
    oled_write_cmd(0x8D); oled_write_cmd(0x14);
    oled_write_cmd(0xAF);
    fb_clear();
    oled_present();
    return ESP_OK;
}

void display_render_animation(const assistant_ctx_t *ctx, uint32_t frame) {
    fb_clear();

    // Status bar (AI mode + link indicators)
    fb_draw_rect(0, 0, OLED_WIDTH, 10, false);
    if (ctx->offline_mode) {
        fb_draw_rect(4, 2, 18, 6, true);   // OFFLINE badge
    }
    if (ctx->ws_connected) {
        fb_draw_rect(104, 2, 8, 6, true); // WS
    }
    if (ctx->mqtt_connected) {
        fb_draw_rect(116, 2, 8, 6, true); // MQTT
    }

    // Animated eyes / AI state face
    int sway = (int)((frame * 3) % 13) - 6;
    int eye_h = 8;
    if (ctx->state == STATE_LISTENING) eye_h = 16;
    else if (ctx->state == STATE_THINKING_CLOUD) eye_h = 4;
    else if (ctx->state == STATE_SPEAKING) eye_h = 6 + (int)(frame % 12);
    else if (ctx->state == STATE_ERROR) eye_h = 3;

    fb_draw_rect(28 + sway, 24 - (eye_h / 2) + 8, 18, eye_h, true);
    fb_draw_rect(82 + sway, 24 - (eye_h / 2) + 8, 18, eye_h, true);

    // Bottom audio/AI energy visualizer bar
    int bar_w = (int)(ctx->ai_energy_rms * 120.0f);
    if (bar_w < 4) bar_w = 4;
    if (bar_w > 120) bar_w = 120;
    fb_draw_rect(4, 54, bar_w, 6, true);

    oled_present();

    // LED state control (GPIO23)
    switch (ctx->state) {
        case STATE_WAKE_DETECTED:
        case STATE_LISTENING:
            gpio_set_level(PIN_LED_STATUS, 1);
            break;
        case STATE_THINKING_CLOUD:
            gpio_set_level(PIN_LED_STATUS, (frame % 4) < 2 ? 1 : 0);
            break;
        case STATE_SPEAKING:
            gpio_set_level(PIN_LED_STATUS, (frame % 2) == 0 ? 1 : 0);
            break;
        case STATE_ERROR:
            gpio_set_level(PIN_LED_STATUS, (frame % 6) == 0 ? 1 : 0);
            break;
        default:
            gpio_set_level(PIN_LED_STATUS, (frame % 24) == 0 ? 1 : 0);
            break;
    }
}
