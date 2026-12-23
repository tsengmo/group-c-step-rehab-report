# C 組：踏階復健遊戲（Muscle Training Game）＋ T13 成效報告

## 簡介

本專案為 115 智慧雨林人才培育計畫 C 組整合成果，以 **Muscle Training Game 踏階復健遊戲**為主體，結合 **T13 統計分析與白話成效報告**：長輩以四肢（左/右手、左/右腳）力感測爬階遊戲進行復健訓練，遊戲成績回饋成效追蹤；硬體端 ESP32 四路 HX711 壓力感測＋PWM LED 回饋，經 MQTT 上傳施力與事件；軟體端彙整遊戲數據，計算四肢平均施力、左右平衡度與反應間隔，並以前後測統計產出白話說明與評鑑佐證摘要（B17）。

- **C 組頁（遊戲嵌入＋成效報告）**：https://tsengmo.github.io/group-c-step-rehab-report/ —— 頁面最上方即嵌入遊戲（iframe 連 T11 單一來源，不複製分叉），下方為即時彙整、T13 前後測白話報告與互動試算。
- **遊戲本體（T11 repo 根目錄）**：https://tsengmo.github.io/t11-step-rehab-game/ —— Light/Medium/Heavy Force 模式、30 秒挑戰、Demo pads／鍵盤 A S Z X 無硬體試玩。
- **成績回饋**：遊戲成績（各模式最近 10 次）存 localStorage `limbFitHistory_v2`，與 C 組頁同網域，玩完按「重新讀取成績」即顯示，作為 T13 前後測／參與度原始紀錄。
- **感測介面**：MQTT `DL/limbfit/event`（如 `LH1`、`RF3`）、`DL/limbfit/force`、`DL/limbfit/status`、`DL/limbfit/cmd`，與 `firmware/ESP32_LimbFit.ino` 對應。

> ⚠️ **非診斷聲明**：本成效報告為運動數據統計與 AI 白話轉譯草稿，僅供復健追蹤與評鑑佐證參考，**不構成醫療診斷**；須由護理師／社工／物理治療師審閱確認。

## 檔案說明

| 檔案 | 說明 |
|---|---|
| `index.html` | 瀏覽器版儀表板（根目錄）。將 `src/cGroupRehabPipeline.js` 的分析邏輯改寫為瀏覽器可執行的內嵌 JS，並內嵌 `data/exports/` 的成效數據；可直接用瀏覽器開啟互動試算。改編自 `data/exports/c_group_rehab_dashboard.html` 的版面與數據。 |
| `src/cGroupRehabPipeline.js` | 核心管線：`analyzeRehabSession()`（四肢平衡度、踏階反應間隔）、`generateCGroupPlainReport()`（前後測平均／標準差／變化率、白話報告）、`buildCGroupDashboardHtml()`（產出靜態儀表板 HTML）。 |
| `scripts/runDemo.js` | Node.js 展示腳本：以模擬數據跑完整管線，輸出 JSON 與 HTML 到 `data/exports/`。 |
| `package.json` | 專案資訊（ES Module，`"type": "module"`），指令 `npm run demo`。 |
| `firmware/ESP32_LimbFit.ino` | 四肢復健機台韌體：4 路 HX711 讀取、LED PWM 漸亮、門檻事件、電池偵測、Wi-Fi／MQTT 上傳、Brownout／WDT 處理。 |
| `firmware/config.h` | 韌體設定：Wi-Fi／MQTT、腳位、PWM、校正與門檻參數。 |
| `data/exports/2026-12-09_C組T11+T13成效報告.json` | 2026-12-09 匯出的成效報告（Case_A01：總踏階 42 次、上肢平衡度 92%、下肢平衡度 96%、前後測 +46.7%）。 |
| `data/exports/c_group_rehab_dashboard.html` | 由 `runDemo.js` 產出的靜態儀表板（原始匯出檔，保留備查）。 |
| `docs/程式及步驟.md` | 程式與操作步驟說明文件（原文檔移至 `docs/`）。 |

## 使用方式 / 安裝步驟

### JS 部分（Node.js 展示）

需求：Node.js 18 以上（本機驗證為 Node v24），無需安裝額外套件。

```bash
node scripts/runDemo.js
# 或
npm run demo
```

執行後會在終端印出總踏階、反應間隔、平衡度與白話說明，並重新產生 `data/exports/2026-12-09_C組T11+T13成效報告.json` 與 `data/exports/c_group_rehab_dashboard.html`。

### 瀏覽器版（無需安裝）

開啟 https://tsengmo.github.io/group-c-step-rehab-report/ ：最上方嵌入 Muscle Training Game 可直接遊玩（成績同網域讀取），下方顯示內嵌的 Case_A01 成效數據，並可修改「前測／後測每週踏階次數」後按「重新計算」即時產生新的白話報告。**韌體（ESP32）無法在瀏覽器中執行**，瀏覽器版僅涵蓋 JS 資料分析與報告部分。

### 韌體部分（ESP32，Arduino IDE）

1. 以 Arduino IDE 開啟 `firmware/ESP32_LimbFit.ino`（同目錄的 `config.h` 會一併載入）。
2. 安裝 ESP32 開發板支援（ESP32 Core v2.x 或 v3.x 皆可，程式已相容兩版 LEDC API）與函式庫：**PubSubClient**（MQTT）、**WiFiManager**（作者 tzapu，三層配網用）、內建的 `WiFi.h`／`Preferences.h`。
3. Wi-Fi 不用改程式：燒錄後裝置走三層配網（記憶上次網路 → `config.h` 的 `DEFAULT_WIFI_LIST` 預設清單 → 熱點 `GroupC-Setup` 繁中配網頁，見下節）。**僅支援 2.4 GHz Wi-Fi**，5 GHz 無法連線。預設清單目前僅為佔位符（`YOUR_WIFI_SSID`／`YOUR_WIFI_PASSWORD`，會自動跳過），請勿將真實密碼提交至公開儲存庫。
4. 依下表接線後上傳；開機時 LED 會閃爍 3 次表示啟動，序列埠（115200 baud）可看偵測結果、電池電量與重開機原因。序列埠指令：`t` 重新歸零（tare）、`d` 印出即時重量與電池。

## 硬體接線

四肢順序皆為 **LH（左手）、RH（右手）、LF（左腳）、RF（右腳）**。

| 功能 | 腳位（ESP32 GPIO） | 說明 |
|---|---|---|
| HX711 共用時脈 SCK | **4** | 四路 HX711 共用一根 SCK |
| HX711 資料 DT | **16（LH）、15（RH）、18（LF）、17（RF）** | 各路獨立 DT，開機自動偵測在線通道 |
| PWM LED | **25（LH）、26（RH）、27（LF）、33（RF）** | LEDC 5000 Hz、8-bit 解析度；施力越大越亮（滿量程 2.0 kg） |
| 電池偵測 | **32（ADC1）** | 18650 經 100k + 100k 分壓後量測，12-bit ADC、11 dB 衰減；3.30–4.20 V 對應 0–100%（查表內插） |

其他關鍵參數（`config.h`）：

- 校正：`COUNTS_PER_KG` 四路皆 22800 counts/kg（需依實際荷重元校正）
- 門檻事件：`LEVEL_KG = {0.5, 1.0, 1.5} kg`，釋放門檻 `RELEASE_KG = 0.15 kg`，事件最小間隔 400 ms；事件以 `LH1`、`RF2` 等格式發布
- Wi-Fi 安全啟動：延遲 1500 ms 後才啟動 Wi-Fi，並將發射功率降至 8.5 dBm，避免弱電源瞬間壓降觸發 Brownout 重啟；另有重開機原因印出（Brownout / WDT / Panic）便於排錯
- MQTT：`broker.emqx.io:1883`（公開測試 broker）；主題 `DL/limbfit/force`（每 200 ms，LH/RH/LF/RF 百分比 JSON）、`DL/limbfit/event`（門檻事件）、`DL/limbfit/status`（每 10 s， retained，含電池 % 與 mV）、`DL/limbfit/cmd`（訂閱，收到 `tare` 即重新歸零，另收 Wi-Fi 遠端切換指令 `CMD_SCAN_WIFI`／`CMD_SET_WIFI:`）；T11 踏階遊戲另用主題 `t11/step`

## Wi-Fi 三層配網（免改程式換 Wi-Fi）

韌體（`firmware/ESP32_LimbFit.ino`＋`firmware/config.h`）已套三層配網，換 Wi-Fi 不用改程式重燒：

1. **記憶上次網路**：Preferences 記住上次成功連上的 Wi-Fi，開機先試連 10 秒。
2. **預設清單**：`DEFAULT_WIFI_LIST` 逐組試連（公開版只有 placeholder `YOUR_WIFI_SSID`／`YOUR_WIFI_PASSWORD`，會自動跳過；自己燒錄版可填常用熱點，但真密碼切勿推上公開 repo）。
3. **配網熱點**：都連不上時裝置開熱點 `GroupC-Setup`（密碼 `12345678`），手機連上後開 `192.168.4.1` 選網路輸密碼，成功後存入 Preferences。配網頁為繁體中文介面（WiFiManager 內建語言無中文，故以 `setTitle`＋`setCustomHeadElement` 注入 JS 翻譯按鈕／標籤／placeholder，只注入 script 不注入 style 以免覆蓋原 CSS；裝置資訊頁少數技術名詞保留英文）。

- **遠端切換**：裝置已連網時，儀表板「Wi-Fi 設定」區塊經 MQTT 指令 topic `DL/limbfit/cmd` 送 `CMD_SCAN_WIFI`（裝置以 `WIFI_LIST:` 清單回狀態 topic `DL/limbfit/status`）與 `CMD_SET_WIFI:<ssid>|<password>`（試連 15 秒，成功寫入 Preferences 並回 `WIFI_SWITCH_OK:<ssid>`，失敗自動退回原 Wi-Fi 並回 `WIFI_SWITCH_FAIL`）。既有狀態 topic 與 payload 格式不變。
- **重置配網**：長按 BOOT 鍵（GPIO0）3 秒清除配網紀錄並重啟，重新進入配網。
- **需安裝函式庫**：Arduino Library Manager 安裝 **WiFiManager**（作者 tzapu）與 **PubSubClient**；`WiFi.h`、`Preferences.h` 為 ESP32 核心內建。
- **注意**：配網熱點開啟期間（最長 180 秒）主迴圈暫停；遠端切換的密碼經公開 MQTT broker 傳輸，展示／家用可接受，客戶正式部署建議改私有 broker。儀表板 `index.html` 遊戲 iframe 下方含「Wi-Fi 設定」區塊。配網期間 LED/HX711 主迴圈暫停最長 180 秒；Wi-Fi 啟動仍保留低發射功率（8.5 dBm）防 Brownout。

## 技術棧

- **韌體**：ESP32（Arduino Core v2.x / v3.x）、HX711 壓力感測（24-bit、手動位元讀取、共用 SCK）、LEDC PWM、PubSubClient MQTT、Wi-Fi 2.4 GHz
- **資料分析**：Node.js（ES Module）、純 JavaScript 統計（平均、樣本標準差、變化率、左右對稱度）
- **前端**：原生 HTML / CSS / JavaScript（瀏覽器版 `index.html`，無框架、無建置步驟）
- **資料格式**：JSON 成效報告、MQTT JSON 訊息、靜態 HTML 儀表板



## 踏階計數整合（v1.2.1 四肢模擬）

`index.html` 遊戲 iframe 下方整合 T11 踏階計數即時面板（`js/step-counter.js`，與 T11 遊戲抽屜共用同一邏輯）：總踏階次數、上次間隔（反應時間）、換算節奏、最近一次肢體（模擬示意）、模擬四肢（左手/右手/左腳/右腳）演示；真實資料經 MQTT `t11/step`，收到後自動切回真實資料。踏階次數/節奏作為 T13 成效指標與下方前後測報告銜接。APK/EXE v1.2.2 遊戲＋面板本地包入，離線可玩（模擬模式離線可用，MQTT 需網路）。

## 展示與下載

- 下載最新版（APK／EXE）：https://github.com/tsengmo/group-c-step-rehab-report/releases/latest
