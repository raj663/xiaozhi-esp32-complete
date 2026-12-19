#include "board_config.h"
#include "assistant_types.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "XIAOZHI_MCP";
static esp_mqtt_client_handle_t mqtt_client = NULL;
static esp_websocket_client_handle_t ws_client = NULL;

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    assistant_ctx_t *ctx = (assistant_ctx_t *)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ctx->wifi_connected = false;
        ctx->offline_mode = OFFLINE_FALLBACK_ENABLE;
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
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
    esp_http_client_config_t cfg = {
        .url = XIAOZHI_OTA_URL,
        .timeout_ms = 4000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return ESP_FAIL;

    esp_http_client_set_header(client, "Device-Id", "esp32-devkit-01");
    esp_http_client_set_header(client, "Client-Id", "xiaozhi-complete");

    esp_err_t err = esp_http_client_perform(client);
    ctx->ota_checked = (err == ESP_OK && esp_http_client_get_status_code(client) == 200);
    esp_http_client_cleanup(client);
    return err;
}

void mcp_handle_json_rpc(const char *req, char *out, size_t out_len, assistant_ctx_t *ctx) {
    if (strstr(req, ""tools/list"")) {
        snprintf(out, out_len,
                 "{"jsonrpc":"2.0","result":{"tools":["
                 "{"name":"led_set","description":"Control GPIO23 LED"},"
                 "{"name":"offline_ai_mode","description":"Toggle offline fallback"}"
                 "]}}");
        return;
    }
    if (strstr(req, ""led_set"")) {
        bool on = strstr(req, ""on":true") != NULL;
        gpio_set_level(PIN_LED_STATUS, on ? 1 : 0);
        snprintf(out, out_len, "{"jsonrpc":"2.0","result":{"ok":true,"led":%s}}", on ? "true" : "false");
        return;
    }
    if (strstr(req, ""offline_ai_mode"")) {
        bool off = strstr(req, ""offline":true") != NULL;
        ctx->offline_mode = off;
        snprintf(out, out_len, "{"jsonrpc":"2.0","result":{"ok":true,"offline":%s}}", off ? "true" : "false");
        return;
    }
    snprintf(out, out_len, "{"jsonrpc":"2.0","result":{"ok":true}}");
}

static void mqtt_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)base;
    assistant_ctx_t *ctx = (assistant_ctx_t *)arg;
    esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
    if (id == MQTT_EVENT_CONNECTED) {
        ctx->mqtt_connected = true;
        esp_mqtt_client_subscribe(mqtt_client, MQTT_TOPIC_CMD, 0);
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        ctx->mqtt_connected = false;
    } else if (id == MQTT_EVENT_DATA) {
        char req[256];
        char resp[256];
        int n = ev->data_len < (int)sizeof(req) - 1 ? ev->data_len : (int)sizeof(req) - 1;
        memcpy(req, ev->data, (size_t)n);
        req[n] = '\0';
        mcp_handle_json_rpc(req, resp, sizeof(resp), ctx);
        esp_mqtt_client_publish(mqtt_client, MQTT_TOPIC_STATE, resp, 0, 0, 0);
    }
}

void transport_mqtt_start(assistant_ctx_t *ctx) {
    esp_mqtt_client_config_t cfg = { .broker.address.uri = MQTT_BROKER_URI };
    mqtt_client = esp_mqtt_client_init(&cfg);
    if (mqtt_client) {
        esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, ctx);
        esp_mqtt_client_start(mqtt_client);
    }
}

static void ws_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)base; (void)data;
    assistant_ctx_t *ctx = (assistant_ctx_t *)arg;
    if (id == WEBSOCKET_EVENT_CONNECTED) {
        ctx->ws_connected = true;
    } else if (id == WEBSOCKET_EVENT_DISCONNECTED) {
        ctx->ws_connected = false;
    }
}

void transport_ws_start(assistant_ctx_t *ctx) {
    esp_websocket_client_config_t cfg = { .uri = XIAOZHI_WS_URI };
    ws_client = esp_websocket_client_init(&cfg);
    if (ws_client) {
        esp_websocket_register_events(ws_client, WEBSOCKET_EVENT_ANY, ws_event_handler, ctx);
        esp_websocket_client_start(ws_client);
    }
}

void transport_ws_send_opus(const uint8_t *opus_data, int len) {
    if (ws_client && esp_websocket_client_is_connected(ws_client) && len > 0) {
        esp_websocket_client_send_bin(ws_client, (const char *)opus_data, len, portMAX_DELAY);
    }
}
