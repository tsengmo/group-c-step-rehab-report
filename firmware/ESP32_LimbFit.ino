/*
 * 老人復健小遊戲機台 - ESP32 四肢壓力感測與 LED/MQTT 控制主程式
 * 專案目標：4 路 HX711 壓力感測 (手/腳) + 4 路 PWM LED 漸亮 + WiFi/MQTT 數據發布
 * 特色：解決開機 Brownout 欠壓重啟、非阻塞式 HX711 歸零與 WDT 防卡死、相容 ESP32 Core v2.x / v3.x
 */

#include "config.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include "esp_system.h"

// ================= 全域狀態 =================
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

bool chActive[4] = {false, false, false, false};
long chZero[4]   = {0, 0, 0, 0};
float chKg[4]    = {0, 0, 0, 0};
int chLevel[4]   = {0, 0, 0, 0};
uint32_t chLastEvtMs[4] = {0, 0, 0, 0};

int batMv = 0, batPct = 0;
bool needTare = false;
uint32_t tForce = 0, tBat = 0, tStatus = 0, tWifiRetry = 0, tMqttRetry = 0;

// ---------- LED 工具函式 (相容 ESP32 Core v2.x 與 v3.x) ----------
void setupLedPWM(int idx) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_LED[idx], LEDC_FREQ, LEDC_RESOLUTION);
  ledcWrite(PIN_LED[idx], 0);
#else
  ledcSetup(idx, (uint32_t)LEDC_FREQ, LEDC_RESOLUTION);
  ledcAttachPin(PIN_LED[idx], idx);
  ledcWrite(idx, 0);
#endif
}

void setLed(int idx, int duty) {
  duty = constrain(duty, 0, 255);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_LED[idx], duty);
#else
  ledcWrite(idx, duty);
#endif
}

void setAllLed(int duty) {
  for (int i = 0; i < 4; i++) setLed(i, duty);
}

void blinkBoot3Times() {
  for (int i = 0; i < 3; i++) {
    setAllLed(255);
    delay(200);
    setAllLed(0);
    delay(200);
  }
}

int kgToLedDuty(float kg) {
  if (kg < 0.1f) return 0;
  float ratio = constrain(kg / FULL_KG, 0.0f, 1.0f);
  return 10 + (int)(ratio * 245.0f);
}

// ---------- HX711 底層讀取 (共用 SCK 時脈) ----------
bool anyHxReady() {
  for (int i = 0; i < 4; i++) {
    if (chActive[i] && digitalRead(PIN_HX_DT[i]) == LOW) return true;
  }
  return false;
}

void readHx24Bit(long out[4]) {
  uint32_t raw[4] = {0, 0, 0, 0};

  noInterrupts();
  for (int bit = 0; bit < 24; bit++) {
    digitalWrite(PIN_HX_SCK, HIGH);
    delayMicroseconds(1);
    for (int i = 0; i < 4; i++) {
      raw[i] = (raw[i] << 1) | (uint32_t)digitalRead(PIN_HX_DT[i]);
    }
    digitalWrite(PIN_HX_SCK, LOW);
    delayMicroseconds(1);
  }
  // 第 25 個脈衝：設定通道 A、增益 128
  digitalWrite(PIN_HX_SCK, HIGH);
  delayMicroseconds(1);
  digitalWrite(PIN_HX_SCK, LOW);
  interrupts();

  for (int i = 0; i < 4; i++) {
    if (raw[i] & 0x800000UL) raw[i] |= 0xFF000000UL;
    out[i] = (long)raw[i];
  }
}

void detectHxChannels() {
  digitalWrite(PIN_HX_SCK, LOW);
  uint32_t start = millis();
  while (millis() - start < 1000) {
    for (int i = 0; i < 4; i++) {
      if (digitalRead(PIN_HX_DT[i]) == LOW) chActive[i] = true;
    }
    delay(5);
    yield();
  }

  Serial.print("HX711 偵測結果:");
  for (int i = 0; i < 4; i++) {
    Serial.printf(" %s=%s", LIMB_NAME[i], chActive[i] ? "在線" : "未連接");
  }
  Serial.println();
}

void tareHx() {
  long sum[4] = {0, 0, 0, 0};
  int samples = 0;

  for (int k = 0; k < 8; k++) {
    uint32_t waitStart = millis();
    while (!anyHxReady() && (millis() - waitStart < 150)) {
      delay(2);
      yield();
    }
    if (!anyHxReady()) break;

    long v[4];
    readHx24Bit(v);
    for (int i = 0; i < 4; i++) sum[i] += v[i];
    samples++;
  }

  if (samples == 0) {
    Serial.println("Tare 略過 (未偵測到就緒的 HX711)");
    return;
  }

  for (int i = 0; i < 4; i++) {
    chZero[i] = sum[i] / samples;
    chLevel[i] = 0;
  }
  Serial.println("感測器歸零完成 (Tare OK)");
}

// ---------- 電池電量量測 ----------
int mvToPercent(int mv) {
  const int vTable[] = {3300, 3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
  const int pTable[] = {   0,    5,   15,   30,   50,   65,   80,   92,  100};
  if (mv <= vTable[0]) return 0;
  if (mv >= vTable[8]) return 100;
  for (int i = 1; i < 9; i++) {
    if (mv <= vTable[i]) {
      return pTable[i - 1] + (pTable[i] - pTable[i - 1]) * (mv - vTable[i - 1]) / (vTable[i] - vTable[i - 1]);
    }
  }
  return 100;
}

void updateBattery() {
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) {
    sum += analogReadMilliVolts(PIN_BAT);
    delay(1);
  }
  batMv = (sum / 8) * 2;  // 100k + 100k 分壓電阻還原真實電壓
  batPct = mvToPercent(batMv);
}

// ---------- 力量更新、LED 控制與門檻事件判定 ----------
void updateForceAndLed() {
  if (!anyHxReady()) return;

  long v[4];
  readHx24Bit(v);

  uint32_t now = millis();
  for (int i = 0; i < 4; i++) {
    if (!chActive[i]) {
      chKg[i] = 0;
      setLed(i, 0);
      continue;
    }

    float kg = (float)(v[i] - chZero[i]) / COUNTS_PER_KG[i];
    if (kg < 0) kg = 0;
    chKg[i] = 0.6f * chKg[i] + 0.4f * kg; // 一階低通濾波
    setLed(i, kgToLedDuty(chKg[i]));

    int targetLv = 0;
    for (int k = 0; k < 3; k++) {
      if (chKg[i] >= LEVEL_KG[k]) targetLv = k + 1;
    }

    if (chKg[i] < RELEASE_KG) {
      chLevel[i] = 0;
    } else if (targetLv > chLevel[i] && (now - chLastEvtMs[i] >= EVENT_MIN_GAP_MS || chLevel[i] > 0)) {
      for (int k = chLevel[i] + 1; k <= targetLv; k++) {
        char msg[8];
        snprintf(msg, sizeof(msg), "%s%d", LIMB_NAME[i], k);
        Serial.printf("EVENT: %s (施力: %.2f kg)
", msg, chKg[i]);
#if USE_WIFI
        if (mqtt.connected()) mqtt.publish(TOPIC_EVENT, msg);
#endif
      }
      chLevel[i] = targetLv;
      chLastEvtMs[i] = now;
    }
  }
}

// ---------- WiFi & MQTT 網路傳輸 (安全防止 Brownout 重啟) ----------
#if USE_WIFI
void onMqttMsg(char* topic, byte* payload, unsigned int len) {
  String cmd;
  for (unsigned int i = 0; i < len; i++) cmd += (char)payload[i];
  cmd.trim();
  cmd.toLowerCase();
  if (cmd == "tare") needTare = true;
}

void pubStatus() {
  if (!mqtt.connected()) return;
  char buf[80];
  snprintf(buf, sizeof(buf), "{"online":1,"bat":%d,"mv":%d}", batPct, batMv);
  mqtt.publish(TOPIC_STATUS, buf, true);
}

void pubForce() {
  if (!mqtt.connected()) return;
  int p[4];
  for (int i = 0; i < 4; i++) {
    p[i] = constrain((int)(chKg[i] / FULL_KG * 100.0f), 0, 100);
  }
  char buf[80];
  snprintf(buf, sizeof(buf), "{"LH":%d,"RH":%d,"LF":%d,"RF":%d}", p[0], p[1], p[2], p[3]);
  mqtt.publish(TOPIC_FORCE, buf);
}

void startWiFiSafely() {
  delay(WIFI_START_DELAY_MS);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // 降低峰值電流，避免弱電源壓降觸發重啟
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMsg);
  mqtt.setKeepAlive(20);
  mqtt.setSocketTimeout(3);
  Serial.println("WiFi 安全啟動完成");
}

void handleNetwork() {
  uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (now - tWifiRetry >= 15000) {
      tWifiRetry = now;
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    return;
  }

  if (!mqtt.connected()) {
    if (now - tMqttRetry >= 3000) {
      tMqttRetry = now;
      String cid = "limbfit_" + String((uint32_t)ESP.getEfuseMac(), HEX);
      if (mqtt.connect(cid.c_str(), nullptr, nullptr, TOPIC_STATUS, 1, true, "{"online":0}")) {
        mqtt.subscribe(TOPIC_CMD);
        pubStatus();
        Serial.println("MQTT 連線成功！");
      }
    }
    return;
  }

  mqtt.loop();
}
#endif

// ---------- 印出重開機原因 (方便硬體排錯) ----------
const char* getResetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "POWERON (正常通電開機)";
    case ESP_RST_SW:       return "SW (軟體重啟)";
    case ESP_RST_PANIC:    return "PANIC (程式崩潰)";
    case ESP_RST_INT_WDT:  return "INT_WDT (中斷看門狗逾時)";
    case ESP_RST_TASK_WDT: return "TASK_WDT (任務看門狗逾時)";
    case ESP_RST_BROWNOUT: return "BROWNOUT (電源壓降拉垮！請檢查電池/供電)";
    default:               return "OTHER";
  }
}

// ================= Setup 初始化 =================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n重置原因: %s\n", getResetReason());

  // 1) LED PWM 初始化與開機閃爍 3 次
  for (int i = 0; i < 4; i++) {
    setupLedPWM(i);
  }
  blinkBoot3Times();

  // 2) 電池 ADC 與 HX711 腳位初始化
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BAT, ADC_11db);
  pinMode(PIN_HX_SCK, OUTPUT);
  digitalWrite(PIN_HX_SCK, LOW);
  for (int i = 0; i < 4; i++) pinMode(PIN_HX_DT[i], INPUT);

  updateBattery();
  Serial.printf("電池電量: %d mV (%d%%)\n", batMv, batPct);

  // 3) HX711 偵測與自動歸零
  detectHxChannels();
  tareHx();

  // 4) 安全啟動 WiFi (放在最後避免瞬間拉垮電源)
#if USE_WIFI
  startWiFiSafely();
#endif

  Serial.println("系統就緒 (Ready)！");
}

// ================= Loop 主迴圈 =================
void loop() {
#if USE_WIFI
  handleNetwork();
#endif

  if (needTare) {
    needTare = false;
    tareHx();
  }

  updateForceAndLed();

  uint32_t now = millis();
#if USE_WIFI
  if (now - tForce >= 200)   { tForce = now; pubForce(); }
  if (now - tStatus >= 10000) { tStatus = now; pubStatus(); }
#endif
  if (now - tBat >= 5000)     { tBat = now; updateBattery(); }

  // 序列埠除錯指令
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 't') needTare = true;
    if (c == 'd') {
      Serial.printf("即時重量 LH=%.2f RH=%.2f LF=%.2f RF=%.2f kg | 電池=%dmV (%d%%)\n",
                    chKg[0], chKg[1], chKg[2], chKg[3], batMv, batPct);
    }
  }
}
