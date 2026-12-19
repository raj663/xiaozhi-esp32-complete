#include "board_config.h"
#include "assistant_types.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "XIAOZHI_MCP";
static esp_mqtt_client_handle_t mqtt_client = NULL;

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    (void)handler_args;
    (void)base;
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "MQTT connected");
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT disconnected");
            break;
        case MQTT_EVENT_DATA:
            ESP_LOGI(TAG, "MQTT topic: %.*s", event->topic_len, event->topic);
            break;
        default:
            break;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    (void)event_data;
    assistant_ctx_t *ctx = (assistant_ctx_t *)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ctx->wifi_connected = false;
        ctx->offline_mode = OFFLINE_FALLBACK_ENABLE;
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ctx->wifi_connected = true;
        ctx->offline_mode = false;
    }
}

void wifi_sta_init(assistant_ctx_t *ctx) {
    ESP_ERROR_CHECK(esp_netif_init());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, ctx));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, ctx));

    wifi_config_t wifi_cfg = {
        .sta = {
            .ssid = WIFI_SSID_DEFAULT,
            .password = WIFI_PASS_DEFAULT,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
}

esp_err_t ota_check_xiaozhi(assistant_ctx_t *ctx) {
    (void)ctx;
    esp_http_client_config_t cfg = {
        .url = XIAOZHI_OTA_URL,
        .timeout_ms = 4000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Device-Id", "esp32-devkit-01");
    esp_http_client_set_header(client, "Client-Id", "xiaozhi-complete");
    esp_err_t err = esp_http_client_perform(client);
    ESP_LOGI(TAG, "OTA check status: %s", esp_err_to_name(err));
    esp_http_client_cleanup(client);
    return err;
}

esp_err_t transport_mqtt_start(assistant_ctx_t *ctx) {
    if (mqtt_client != NULL) {
        return ESP_OK;
    }
#ifdef XIAOZHI_MQTT_URI
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = XIAOZHI_MQTT_URI,
    };
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (!mqtt_client) {
        return ESP_FAIL;
    }
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, ctx));
    return esp_mqtt_client_start(mqtt_client);
#else
    (void)ctx;
    ESP_LOGW(TAG, "XIAOZHI_MQTT_URI not defined; skipping MQTT start");
    return ESP_OK;
#endif
}

esp_err_t transport_ws_start(assistant_ctx_t *ctx) {
    (void)ctx;
    ESP_LOGW(TAG, "WebSocket disabled; running MQTT/HTTP transport only");
    return ESP_OK;
}

esp_err_t transport_ws_send_opus(const char *opus_data, size_t len) {
    if (!mqtt_client || !opus_data || len == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    int msg_id = esp_mqtt_client_publish(mqtt_client, "chiku/audio/opus", opus_data, (int)len, 0, 0);
    return (msg_id >= 0) ? ESP_OK : ESP_FAIL;
}
