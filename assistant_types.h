#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    STATE_BOOT = 0,
    STATE_IDLE_OFFLINE,
    STATE_WAKE_DETECTED,
    STATE_LISTENING,
    STATE_THINKING_CLOUD,
    STATE_SPEAKING,
    STATE_ERROR
} assistant_state_t;

typedef struct {
    bool wifi_connected;
    bool ota_checked;
    bool ws_connected;
    bool mqtt_connected;
    bool offline_mode;
    bool ai_vad_active;
    float ai_energy_rms;
    int last_intent_id;
    char last_reply[128];
    assistant_state_t state;
} assistant_ctx_t;
