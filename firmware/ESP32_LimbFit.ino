/*
 * 老人復健小遊戲機台 - ESP32 四肢壓力感測與 LED/MQTT 控制主程式
 * 專案目標：4 路 HX711 壓力感測 (手/腳) + 4 路 PWM LED 漸亮 + WiFi/MQTT 數據發布
 * 特色：解決開機 Brownout 欠壓重啟、非阻塞式 HX711 歸零與 WDT 防卡死、相容 ESP32 Core v2.x / v3.x
 */

#include "config.h"
#include <WiFi.h>
#include <WiFiManager.h>   // tzapu/WiFiManager（Arduino 程式庫管理員安裝）
#include <Preferences.h>
#include <PubSubClient.h>
#include "esp_system.h"

// ================= 全域狀態 =================
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
#if USE_WIFI

// ================= 三層配網（免改程式換 Wi-Fi） =================
// 1) Preferences 記住上次成功連上的 Wi-Fi（網頁切換/配網成功時寫入，試連 10 秒）
// 2) DEFAULT_WIFI_LIST 預設清單（公開版只有 placeholder，會自動跳過）
// 3) WiFiManager 熱點 GroupC-Setup（密碼 12345678，192.168.4.1）
//    手機連上選網路輸密碼，成功後存入 Preferences；配網頁為繁體中文介面
//    （setTitle + setCustomHeadElement 注入 JS 翻譯按鈕/標籤，只注入 script
//     不注入 style，避免覆蓋 WiFiManager 原 CSS；內建語言無中文，故不用語言檔）
// 已連網時可用儀表板「Wi-Fi 設定」經 MQTT 遠端掃描/切換
// （CMD_SCAN_WIFI / CMD_SET_WIFI:ssid|pass，失敗自動退回原 Wi-Fi）。
// 長按 BOOT 鍵（GPIO0）3 秒清除所有配網紀錄並重啟。
// 注意：配網熱點開啟期間（最長 180 秒）主迴圈暫停，配網完成或逾時後恢復。
#define BOOT_PIN 0                              // BOOT 鍵，長按 3 秒重置配網
WiFiManager wifiManager;
Preferences prefs;
String currentSsid = "";   // 目前（上次成功）連上的 Wi-Fi，背景重連用
String currentPass = "";
String pendingWifiResult = "";  // 切換結果待 MQTT 重連後回報儀表板
uint32_t tNetRetry = 0;
uint32_t tBootPress = 0;

// 配網頁繁中化：WiFiManager 內建語言無中文，完整字串檔需編譯旗標（不適合
// Arduino IDE），故以官方支援的 setCustomHeadElement 注入 JS，
// 在頁面載入後把按鈕/標籤/placeholder 換成繁體中文（只注入 script）。
const char* WM_ZH_HEAD = R"WMZH(<script>
window.addEventListener('DOMContentLoaded',function(){
  var map={
    'Configure WiFi':'設定 Wi-Fi','Configure WiFi (No scan)':'設定 Wi-Fi（不掃描）',
    'Info':'裝置資訊','Setup':'設定','Close':'關閉','Restart':'重新啟動',
    'Exit':'離開','Erase':'清除設定','Update':'更新韌體','Save':'儲存',
    'Refresh':'重新掃描','Back':'返回','Erase WiFi config':'清除 Wi-Fi 設定',
    'SSID':'Wi-Fi 名稱（SSID）','Password':'密碼','Show Password':'顯示密碼',
    'WiFi':'Wi-Fi 資訊','Available pages':'可用頁面',
    'Chip rev':'晶片版本','Last reset reason':'上次重置原因',
    'Access point hostname':'配網熱點主機名稱','PSRAM Size':'PSRAM 大小',
    'Temperature':'溫度','Hall':'霍爾感測','Flash chip ID':'Flash 晶片 ID',
    'Core version':'核心版本','Boot version':'開機版本','Real flash size':'實際 Flash 大小',
    'Memory - Sketch size':'記憶體－程式大小','Memory - Free heap':'記憶體－可用堆積',
    'Uptime':'開機時間','Chip ID':'晶片 ID','Flash size':'Flash 大小',
    'SDK version':'SDK 版本','CPU frequency':'CPU 頻率',
    'Access point IP':'配網熱點 IP','Access point MAC':'配網熱點 MAC',
    'Access point SSID':'配網熱點名稱','BSSID':'BSSID',
    'Station SSID':'目前連線 Wi-Fi','Station IP':'裝置 IP',
    'Station gateway':'閘道器','Station subnet':'子網路遮罩',
    'DNS Server':'DNS 伺服器','Hostname':'主機名稱','Station MAC':'裝置 MAC',
    'Connected':'已連線','Autoconnect':'自動連線','WiFiManager':'WiFiManager 版本',
    'Arduino':'Arduino 版本','ESP-SDK/IDF':'ESP-SDK/IDF 版本','Build date':'編譯日期'
  };
  document.querySelectorAll('button,label,dt,h3,strong').forEach(function(el){
    var t=(el.textContent||'').trim();
    if(map[t]) el.textContent=map[t];
  });
  var s=document.getElementById('s'); if(s) s.placeholder='請點選上方網路，或輸入 Wi-Fi 名稱（SSID）';
  var p=document.getElementById('p'); if(p) p.placeholder='請輸入 Wi-Fi 密碼';
  var phrases=[
    ['Saving Credentials','正在儲存設定'],
    ['Trying to connect ESP to network.','正在嘗試連線到所選網路。'],
    ['If it fails reconnect to AP to try again','若失敗，請重新連上配網熱點再試一次'],
    ['Saved','已儲存'],['Not connected','尚未連線'],['Connected','已連線'],
    ['with IP','IP 位址：'],['No AP set','尚未設定 Wi-Fi'],
    ['Authentication failure','驗證失敗（密碼可能錯誤）'],
    ['AP not found','找不到該 Wi-Fi'],['Could not connect','無法連線'],
    ['Update failed!','更新失敗！'],['Reboot device and try again','請重新啟動裝置後再試一次'],
    ['Update successful.','更新成功。'],['Device rebooting now...','裝置正在重新啟動…'],
    ['Used / Total bytes','已用／總位元組'],['bytes available','位元組可用'],
    ['mins','分'],['secs','秒']
  ];
  document.querySelectorAll('.msg,dd').forEach(function(el){
    var walker=document.createTreeWalker(el,NodeFilter.SHOW_TEXT);
    var node;
    while((node=walker.nextNode())){
      var v=node.nodeValue;
      phrases.forEach(function(pair){ v=v.split(pair[0]).join(pair[1]); });
      v=v.replace(/^\s*to\s+/,'：');
      node.nodeValue=v;
    }
  });
});
</script>)WMZH";

bool tryConnectWifi(const String& ssid, const String& pass, uint32_t timeoutMs) {
  if (ssid.length() == 0) return false;
  Serial.printf("[Wi-Fi] 試連 %s ...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid.c_str(), pass.c_str());
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("[Wi-Fi] 已連上 %s，IP=%s\n", ssid.c_str(),
                    WiFi.localIP().toString().c_str());
      return true;
    }
    delay(50);
  }
  Serial.printf("[Wi-Fi] %s 連線逾時\n", ssid.c_str());
  return false;
}

void saveWifiCred(const String& ssid, const String& pass) {
  prefs.begin("groupcwifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
  currentSsid = ssid;
  currentPass = pass;
}

void setup_wifi() {
  pinMode(BOOT_PIN, INPUT_PULLUP);
  WiFi.mode(WIFI_STA);
  // 第 1 層：Preferences 記住的上次成功網路（10 秒）
  prefs.begin("groupcwifi", true);
  String savedSsid = prefs.getString("ssid", "");
  String savedPass = prefs.getString("pass", "");
  prefs.end();
  if (savedSsid.length() > 0 && tryConnectWifi(savedSsid, savedPass, 10000UL)) {
    currentSsid = savedSsid;
    currentPass = savedPass;
    return;
  }
  // 第 2 層：預設清單逐組試（每組 10 秒，跳過 placeholder 與已試過的）
  for (size_t i = 0; i < sizeof(DEFAULT_WIFI_LIST) / sizeof(DEFAULT_WIFI_LIST[0]); i++) {
    String ssid = DEFAULT_WIFI_LIST[i].ssid;
    if (ssid.startsWith("YOUR_") || ssid == savedSsid) continue;
    if (tryConnectWifi(ssid, DEFAULT_WIFI_LIST[i].pass, 10000UL)) {
      saveWifiCred(ssid, DEFAULT_WIFI_LIST[i].pass);
      return;
    }
  }
  // 第 3 層：WiFiManager 配網熱點（手機連 GroupC-Setup → 192.168.4.1，繁中介面）
  Serial.println("[Wi-Fi] 進入配網模式：手機連熱點 GroupC-Setup（密碼 12345678），開 192.168.4.1 設定");
  wifiManager.setTitle("C組四肢復健 Wi-Fi 設定");
  wifiManager.setCustomHeadElement(WM_ZH_HEAD);
  wifiManager.setConfigPortalTimeout(180);
  wifiManager.setConnectTimeout(15);
  if (wifiManager.startConfigPortal(SETUP_AP_NAME, SETUP_AP_PASS)) {
    saveWifiCred(WiFi.SSID(), WiFi.psk());
    Serial.printf("[Wi-Fi] 配網完成，已儲存 %s\n", currentSsid.c_str());
  } else {
    Serial.println("[Wi-Fi] 配網逾時/失敗，離線運作；重開機或長按 BOOT 3 秒可再配網");
    WiFi.mode(WIFI_STA);
  }
}

// 遠端掃描：回傳 "WIFI_LIST:\n<ssid1>\n<ssid2>..."（依訊號強度、去重、最多 20 個）
// 發到既有狀態 topic，儀表板以 WIFI_LIST: 前綴辨識，不影響原數據流。
void handleScanWifi() {
  Serial.println("[Wi-Fi] 遠端掃描中...");
  int n = WiFi.scanNetworks();
  String out = "WIFI_LIST:";
  int added = 0;
  bool used[64] = { false };
  for (int round = 0; round < n && added < 20; round++) {
    int best = -1;
    for (int i = 0; i < n && i < 64; i++) {
      if (used[i] || WiFi.SSID(i).length() == 0) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best < 0) break;
    used[best] = true;
    String ssid = WiFi.SSID(best);
    if (out.indexOf("\n" + ssid + "\n") >= 0) continue;  // 去重（同名多 AP）
    out += "\n" + ssid;
    added++;
  }
  WiFi.scanDelete();
  mqtt.publish((String(TOPIC_STATUS)).c_str(), out.c_str());
  Serial.printf("[Wi-Fi] 掃描回傳 %d 個網路\n", added);
}

// 遠端切換：試連新 Wi-Fi 15 秒，成功寫 Preferences；失敗退回原 Wi-Fi。
// 切換期間 MQTT 會斷線，結果存 pendingWifiResult，MQTT 重連後補發
// WIFI_SWITCH_OK:<ssid> / WIFI_SWITCH_FAIL 給儀表板。
void handleSetWifi(const String& arg) {
  int sep = arg.indexOf('|');
  if (sep <= 0) { pendingWifiResult = "WIFI_SWITCH_FAIL"; return; }
  String newSsid = arg.substring(0, sep);
  String newPass = arg.substring(sep + 1);
  String oldSsid = currentSsid;
  String oldPass = currentPass;
  Serial.printf("[Wi-Fi] 遠端切換到 %s ...\n", newSsid.c_str());
  if (mqtt.connected()) mqtt.disconnect();
  if (tryConnectWifi(newSsid, newPass, 15000UL)) {
    saveWifiCred(newSsid, newPass);
    pendingWifiResult = "WIFI_SWITCH_OK:" + newSsid;
    Serial.println("[Wi-Fi] 切換成功，已儲存");
  } else {
    Serial.println("[Wi-Fi] 切換失敗，退回原 Wi-Fi");
    if (oldSsid.length() > 0) tryConnectWifi(oldSsid, oldPass, 10000UL);
    pendingWifiResult = "WIFI_SWITCH_FAIL";
  }
  tNetRetry = 0;  // 讓背景重連立刻重連 MQTT 並補發結果
}

// MQTT 指令入口：是 Wi-Fi 指令就處理並回 true，否則回 false 交給原邏輯。
bool handleWifiCmd(const String& msg) {
  if (msg == "CMD_SCAN_WIFI") { handleScanWifi(); return true; }
  if (msg.startsWith("CMD_SET_WIFI:")) { handleSetWifi(msg.substring(13)); return true; }
  return false;
}

// MQTT 重連成功後呼叫：補發 Wi-Fi 切換結果。
void publishPendingWifiResult() {
  if (pendingWifiResult.length() > 0 && mqtt.connected()) {
    mqtt.publish((String(TOPIC_STATUS)).c_str(), pendingWifiResult.c_str());
    pendingWifiResult = "";
  }
}

// BOOT 鍵（GPIO0）長按 3 秒：清除 Preferences + WiFiManager 設定並重啟進配網
void checkBootReset() {
  uint32_t now = millis();
  if (digitalRead(BOOT_PIN) == LOW) {
    if (tBootPress == 0) tBootPress = now;
    else if (now - tBootPress >= 3000UL) {
      Serial.println("[重置] BOOT 長按 3 秒，清除配網紀錄並重啟");
      prefs.begin("groupcwifi", false);
      prefs.clear();
      prefs.end();
      wifiManager.resetSettings();
      delay(300);
      ESP.restart();
    }
  } else {
    tBootPress = 0;
  }
}
// ================= 三層配網結束 =================
#endif  // USE_WIFI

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
  if (handleWifiCmd(cmd)) return;  // CMD_SCAN_WIFI / CMD_SET_WIFI:ssid|pass
  cmd.toLowerCase();
  if (cmd == "tare") needTare = true;
}

void pubStatus() {
  if (!mqtt.connected()) return;
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"online\":1,\"bat\":%d,\"mv\":%d}", batPct, batMv);
  mqtt.publish(TOPIC_STATUS, buf, true);
}

void pubForce() {
  if (!mqtt.connected()) return;
  int p[4];
  for (int i = 0; i < 4; i++) {
    p[i] = constrain((int)(chKg[i] / FULL_KG * 100.0f), 0, 100);
  }
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"LH\":%d,\"RH\":%d,\"LF\":%d,\"RF\":%d}", p[0], p[1], p[2], p[3]);
  mqtt.publish(TOPIC_FORCE, buf);
}

void startWiFiSafely() {
  delay(WIFI_START_DELAY_MS);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // 降低峰值電流，避免弱電源壓降觸發重啟
  WiFi.setAutoReconnect(true);
  setup_wifi();  // 三層配網：記憶 → 預設清單 → 熱點 GroupC-Setup（繁中介面）
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // 配網後再套一次低功率，避免 Brownout

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqttMsg);
  mqtt.setKeepAlive(20);
  mqtt.setSocketTimeout(3);
  mqtt.setBufferSize(1024);  // WIFI_LIST 清單較長，預設 256 不夠
  Serial.println("WiFi 安全啟動完成");
}

void handleNetwork() {
  uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (currentSsid.length() > 0 && now - tWifiRetry >= 15000) {
      tWifiRetry = now;
      WiFi.disconnect();
      WiFi.begin(currentSsid.c_str(), currentPass.c_str());
    }
    return;
  }

  if (!mqtt.connected()) {
    if (now - tMqttRetry >= 3000) {
      tMqttRetry = now;
      String cid = "limbfit_" + String((uint32_t)ESP.getEfuseMac(), HEX);
      if (mqtt.connect(cid.c_str(), nullptr, nullptr, TOPIC_STATUS, 1, true, "{\"online\":0}")) {
        mqtt.subscribe(TOPIC_CMD);
        publishPendingWifiResult();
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
  checkBootReset();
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
