idf_component_register(
    SRCS "app_main.c" "display_led.c" "audio_pipeline.c" "transport_mcp.c"
    INCLUDE_DIRS "."
    REQUIRES driver esp_http_client esp_websocket_client mqtt esp_event esp_netif esp_wifi nvs_flash json esp_timer
)
