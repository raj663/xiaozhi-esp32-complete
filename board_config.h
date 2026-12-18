#pragma once
#include "driver/gpio.h"

// --- Wi-Fi & AI Endpoints ---
#define WIFI_SSID_DEFAULT        "Hello"
#define WIFI_PASS_DEFAULT        "123456789"

#define XIAOZHI_OTA_URL          "https://api.tenclass.net/xiaozhi/ota/"
#define XIAOZHI_WS_URI           "wss://api.tenclass.net/xiaozhi/v1/"
#define MQTT_BROKER_URI          "mqtt://broker.hivemq.com:1883"
#define MQTT_TOPIC_CMD           "raj663-xiaozhi-esp32/cmd"
#define MQTT_TOPIC_STATE         "raj663-xiaozhi-esp32/state"

// --- OLED Selection: 1 = SSD1306, 2 = SH1106 ---
#define OLED_DRIVER_TYPE         1
#define OLED_WIDTH               128
#define OLED_HEIGHT              64
#define OLED_I2C_ADDR            0x3C

// --- Exact Diagram Pins (ESP32 DevKit) ---
#define PIN_I2C_SDA              GPIO_NUM_21
#define PIN_I2C_SCL              GPIO_NUM_22
#define PIN_LED_STATUS           GPIO_NUM_23

// INMP441 I2S Microphone (I2S_NUM_0 RX)
#define PIN_I2S_MIC_SD           GPIO_NUM_32
#define PIN_I2S_MIC_SCK          GPIO_NUM_33
#define PIN_I2S_MIC_WS           GPIO_NUM_25

// MAX98357A I2S Amplifier (I2S_NUM_1 TX)
#define PIN_I2S_SPK_DIN          GPIO_NUM_27
#define PIN_I2S_SPK_BCLK         GPIO_NUM_26
#define PIN_I2S_SPK_LRC          GPIO_NUM_14

// Audio / AI Parameters
#define AUDIO_SAMPLE_RATE        16000
#define OPUS_FRAME_MS            60
#define OPUS_FRAME_SAMPLES       ((AUDIO_SAMPLE_RATE * OPUS_FRAME_MS) / 1000)
#define OFFLINE_FALLBACK_ENABLE  1
