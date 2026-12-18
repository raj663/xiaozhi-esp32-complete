#include "board_config.h"
#include "assistant_types.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "APP_MAIN";

esp_err_t display_led_init(void);
void display_render_animation(const assistant_ctx_t *ctx, uint32_t frame);
esp_err_t audio_i2s_init(void);
esp_err_t audio_read_mic_pcm16(int16_t *out_pcm, size_t samples, size_t *samples_read);
float ai_compute_rms_vad(const int16_t *pcm, size_t samples, bool *vad_active);
int ai_wakenet_offline_detect(const int16_t *pcm, size_t samples, bool vad_active);
int opus_encode_frame(const int16_t *pcm, size_t samples, uint8_t *out_opus, size_t max_len);
bool offline_ai_execute_intent(int intent_id, assistant_ctx_t *ctx);
void wifi_sta_init(assistant_ctx_t *ctx);
esp_err_t ota_check_xiaozhi(assistant_ctx_t *ctx);
void transport_mqtt_start(assistant_ctx_t *ctx);
void transport_ws_start(assistant_ctx_t *ctx);
void transport_ws_send_opus(const uint8_t *opus_data, int len);

static void assistant_task(void *arg) {
    assistant_ctx_t *ctx = (assistant_ctx_t *)arg;
    uint32_t frame = 0;
    int16_t pcm[OPUS_FRAME_SAMPLES];
    uint8_t opus_buf[256];

    ctx->state = STATE_BOOT;
    display_led_init();
    audio_i2s_init();

    wifi_sta_init(ctx);
    vTaskDelay(pdMS_TO_TICKS(2500));

    if (ctx->wifi_connected) {
        ota_check_xiaozhi(ctx);
        transport_mqtt_start(ctx);
        transport_ws_start(ctx);
        ctx->offline_mode = false;
    } else {
        ctx->offline_mode = OFFLINE_FALLBACK_ENABLE;
    }

    ctx->state = STATE_IDLE_OFFLINE;

    while (1) {
        size_t got = 0;
        if (audio_read_mic_pcm16(pcm, OPUS_FRAME_SAMPLES, &got) == ESP_OK && got > 0) {
            bool vad = false;
            ctx->ai_energy_rms = ai_compute_rms_vad(pcm, got, &vad);
            ctx->ai_vad_active = vad;

            int intent = ai_wakenet_offline_detect(pcm, got, vad);
            if (intent > 0) {
                ctx->state = STATE_WAKE_DETECTED;
                display_render_animation(ctx, frame++);
                vTaskDelay(pdMS_TO_TICKS(200));

                ctx->state = STATE_LISTENING;
                offline_ai_execute_intent(intent, ctx);
                ctx->state = STATE_SPEAKING;
                display_render_animation(ctx, frame++);
                vTaskDelay(pdMS_TO_TICKS(500));
                ctx->state = STATE_IDLE_OFFLINE;
            } else if (ctx->ws_connected && vad) {
                ctx->state = STATE_LISTENING;
                int opus_len = opus_encode_frame(pcm, got, opus_buf, sizeof(opus_buf));
                if (opus_len > 0) {
                    transport_ws_send_opus(opus_buf, opus_len);
                }
            } else if (!ctx->ws_connected) {
                ctx->offline_mode = OFFLINE_FALLBACK_ENABLE;
                ctx->state = STATE_IDLE_OFFLINE;
            }
        }

        display_render_animation(ctx, frame++);
        vTaskDelay(pdMS_TO_TICKS(60));
    }
}

void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    static assistant_ctx_t ctx = {
        .wifi_connected = false,
        .offline_mode = true,
        .state = STATE_BOOT,
    };

    ESP_LOGI(TAG, "Starting Xiaozhi ESP32 Complete Firmware");
    xTaskCreate(assistant_task, "assistant_task", 12288, &ctx, 5, NULL);
}
