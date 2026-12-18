#include "board_config.h"
#include "assistant_types.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include <math.h>
#include <string.h>

static const char *TAG = "AUDIO_AI";
static i2s_chan_handle_t rx_chan = NULL;
static i2s_chan_handle_t tx_chan = NULL;

esp_err_t audio_i2s_init(void) {
    i2s_chan_config_t rx_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    ESP_RETURN_ON_ERROR(i2s_new_channel(&rx_cfg, NULL, &rx_chan), TAG, "rx chan failed");

    i2s_std_config_t rx_std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_MIC_SCK,
            .ws = PIN_I2S_MIC_WS,
            .dout = I2S_GPIO_UNUSED,
            .din = PIN_I2S_MIC_SD,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx_chan, &rx_std), TAG, "rx std failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(rx_chan), TAG, "rx enable failed");

    i2s_chan_config_t tx_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    ESP_RETURN_ON_ERROR(i2s_new_channel(&tx_cfg, &tx_chan, NULL), TAG, "tx chan failed");

    i2s_std_config_t tx_std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_SPK_BCLK,
            .ws = PIN_I2S_SPK_LRC,
            .dout = PIN_I2S_SPK_DIN,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx_chan, &tx_std), TAG, "tx std failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(tx_chan), TAG, "tx enable failed");
    return ESP_OK;
}

esp_err_t audio_read_mic_pcm16(int16_t *out_pcm, size_t samples, size_t *samples_read) {
    if (!rx_chan) return ESP_ERR_INVALID_STATE;
    int32_t raw32[256];
    size_t total = 0;
    while (total < samples) {
        size_t chunk = samples - total;
        if (chunk > 256) chunk = 256;
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(rx_chan, raw32, chunk * sizeof(int32_t), &bytes_read, 120);
        if (err != ESP_OK) return err;
        size_t got = bytes_read / sizeof(int32_t);
        for (size_t i = 0; i < got; i++) {
            out_pcm[total + i] = (int16_t)(raw32[i] >> 14);
        }
        total += got;
        if (got == 0) break;
    }
    if (samples_read) *samples_read = total;
    return ESP_OK;
}

esp_err_t audio_write_spk_pcm16(const int16_t *pcm, size_t samples) {
    if (!tx_chan) return ESP_ERR_INVALID_STATE;
    size_t bytes_written = 0;
    return i2s_channel_write(tx_chan, pcm, samples * sizeof(int16_t), &bytes_written, 250);
}

// Local AI VAD + RMS energy estimator (runs offline on ESP32)
float ai_compute_rms_vad(const int16_t *pcm, size_t samples, bool *vad_active) {
    if (!pcm || samples == 0) {
        if (vad_active) *vad_active = false;
        return 0.0f;
    }
    double sum_sq = 0.0;
    for (size_t i = 0; i < samples; i++) {
        double v = (double)pcm[i] / 32768.0;
        sum_sq += v * v;
    }
    float rms = (float)sqrt(sum_sq / (double)samples);
    if (vad_active) {
        *vad_active = (rms > 0.035f);
    }
    return rms;
}

// Hook for esp-sr WakeNet / MultiNet local wake-word & intent classification
int ai_wakenet_offline_detect(const int16_t *pcm, size_t samples, bool vad_active) {
    (void)pcm;
    (void)samples;
    // Returns 0 = no wake, 1 = "LED ON", 2 = "LED OFF", 3 = "STATUS", 4 = "CLOUD ASSIST"
    return vad_active ? 0 : 0;
}

// Hook for Opus encoder frame output (connect libopus / esp_audio_codec in production)
int opus_encode_frame(const int16_t *pcm, size_t samples, uint8_t *out_opus, size_t max_len) {
    (void)pcm; (void)samples; (void)out_opus; (void)max_len;
    return 0;
}

void audio_play_tone_feedback(int freq_hz, int duration_ms) {
    int total_samples = (AUDIO_SAMPLE_RATE * duration_ms) / 1000;
    int16_t buf[160];
    int pos = 0;
    double phase = 0.0;
    double step = (2.0 * M_PI * freq_hz) / AUDIO_SAMPLE_RATE;

    while (pos < total_samples) {
        int chunk = total_samples - pos;
        if (chunk > 160) chunk = 160;
        for (int i = 0; i < chunk; i++) {
            buf[i] = (int16_t)(sin(phase) * 4000.0);
            phase += step;
        }
        audio_write_spk_pcm16(buf, (size_t)chunk);
        pos += chunk;
    }
}

bool offline_ai_execute_intent(int intent_id, assistant_ctx_t *ctx) {
    ctx->last_intent_id = intent_id;
    switch (intent_id) {
        case 1:
            gpio_set_level(PIN_LED_STATUS, 1);
            snprintf(ctx->last_reply, sizeof(ctx->last_reply), "Offline AI: LED ON");
            audio_play_tone_feedback(880, 120);
            return true;
        case 2:
            gpio_set_level(PIN_LED_STATUS, 0);
            snprintf(ctx->last_reply, sizeof(ctx->last_reply), "Offline AI: LED OFF");
            audio_play_tone_feedback(440, 120);
            return true;
        case 3:
            snprintf(ctx->last_reply, sizeof(ctx->last_reply), "Offline AI: Ready");
            audio_play_tone_feedback(660, 150);
            return true;
        default:
            return false;
    }
}
