#pragma once

// ================= 網路與 MQTT 設定 =================
#define USE_WIFI 1
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
const char* MQTT_HOST = "broker.emqx.io";
const int   MQTT_PORT = 1883;
const uint32_t WIFI_START_DELAY_MS = 1500;

const char* TOPIC_FORCE  = "DL/limbfit/force";
const char* TOPIC_EVENT  = "DL/limbfit/event";
const char* TOPIC_STATUS = "DL/limbfit/status";
const char* TOPIC_CMD    = "DL/limbfit/cmd";

// ================= 硬體腳位配置 =================
const int PIN_HX_SCK   = 4;
const int PIN_HX_DT[4] = {16, 15, 18, 17}; // LH, RH, LF, RF
const int PIN_LED[4]   = {25, 26, 27, 33}; // LH, RH, LF, RF PWM LED
const int PIN_BAT      = 32;               // 100k+100k 分壓電池電壓

const char* LIMB_NAME[4] = {"LH", "RH", "LF", "RF"};

// ================= PWM 與校正參數 =================
const int LEDC_FREQ       = 5000;
const int LEDC_RESOLUTION = 8;

const float COUNTS_PER_KG[4] = {22800.0f, 22800.0f, 22800.0f, 22800.0f};
const float LEVEL_KG[3]      = {0.5f, 1.0f, 1.5f};
const float FULL_KG          = 2.0f;
const float RELEASE_KG       = 0.15f;
const uint32_t EVENT_MIN_GAP_MS = 400;
