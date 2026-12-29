# 影像格式

工作的 body 是一個 JPEG 檔。本文件區分**印表機**被證明接受的內容，與 **ESP32 編碼器**剛好產生的內容。

## 1. 印表機需求（已知部分）

| 特性 | 已接受（證據） | 未測 | 標籤 |
|---|---|---|---|
| 容器 | JFIF baseline JPEG（SOF0） | progressive、算術編碼、restart marker、EXIF/ICC | CONFIRMED |
| 尺寸 | 640 × 1024（直式） | 其他尺寸 | 只有 640 × 1024 CONFIRMED |
| 色彩分量／取樣 | 3 個分量，4:4:4（1×1） | 4:2:0、4:2:2、灰階 | CONFIRMED |
| 量化表 | iOS 的表（約 q97，值 1–2）與 S31 硬體 q85 的表 | 很低的品質 | CONFIRMED（EXP-013、EXP-016） |
| Huffman | Annex K 標準表 | 最佳化的表 | CONFIRMED |
| 區段排列 | iOS 排列 `SOI APP0 DQT SOF0 DHT SOS … EOI`（一個 DQT、一個 DHT、沒有 COM） | S31 原始排列（2 個 DQT、4 個 DHT、COM） | 只有 iOS 排列 CONFIRMED |
| 補齊 | EOI 之後補 0 到 1024 的倍數；工作長度 = 補齊後長度 | 不補齊的檔案 | 補齊可用 CONFIRMED；是否**必須**補齊 UNKNOWN |
| 檔案大小 | 36 278 B（iOS）、補齊後 112 640、176 128 B（ESP32） | > 176 128 B | 最大 176 128 B CONFIRMED |
| 方向 | 印表機照原樣印：JPEG 第 0 列印在最先出紙的那一邊。印表機**不會**旋轉。 | — | CONFIRMED（EXP-013、user-visual） |
| 色彩 | 印表機自己做色彩處理；iOS 工作解碼後是全範圍（白 255） | 色彩描述檔 | OBSERVED |

iOS 工作：`captures/bluetooth/analysis/ios-print-001.job.jpg`（git 忽略，SHA-256 `d53f64fe…b45b7`），由本 repo 的
RGBW 測試圖產生。副本以 golden vector `IMG-IOS-JOB-01` 提交。

## 2. 應用程式慣例（不是印表機需求）

| 慣例 | 說明 | 來源 |
|---|---|---|
| 旋轉 180° | 官方 iOS App 編碼前把相片轉 180°，所以把先出紙那一邊朝下拿時相片是正的。ESP32 App 也這樣做（`P210R_CAM_PRINT_ROTATE_180`）。 | ios-capture、EXP-013 |
| 5:8 裁切 | 從 1280 × 720 感光元件畫面中央裁 1024 × 640，再轉成直式。 | impl（`firmware/p210r-camera/main/cam.c`） |
| 品質 97 | 在 S31 編碼器上重現 iOS 的量化表。品質 85 也能印（EXP-016），是相機的預設值。 | EXP-014a、EXP-016 |
| Android 路徑 | 依靜態分析，Android App 透過 SPP 原樣送出影像檔（不補齊）。 | android-static，從未測試 |

## 3. ESP32-S31 編碼器與 iOS 比較（EXP-014a，只比對檔案，沒列印）

| 項目 | iOS 工作 | S31 硬體 JPEG（q97） | 相同 |
|---|---|---|---|
| Frame | SOF0，640 × 1024，4:4:4 | 相同 | 是 |
| APP0 | JFIF 1.01，1:1 | 相同 | 是 |
| DQT | 2 個表，一個區段 | 相同的表，兩個區段 | 表相同，排列不同 |
| DHT | 4 個 Annex K 表，一個區段 | 相同的表，四個區段 | 表相同，排列不同 |
| COM | 無 | 13 byte 全 0 的 COM | 否 |
| Scan 長度 | 36 278 B | 19 290 B | 否（編碼器差異） |
| 解碼後顏色 | — | 最大差 2 | 是 |

因為原始排列從未送給印表機，相機 App 會用 `jpeg_normalize()`（`firmware/components/p210r_spp/jpeg_normalize.c`）
改寫每個編碼器輸出：
- 保留第一個 APP0，把所有 DQT 內容合併成一個 DQT、所有 DHT 合併成一個 DHT，保留 SOF0 與 SOS，丟掉 COM 與 APP1–APP15；
- 拒絕其他 marker（DRI、SOF2 progressive……）；
- 輸出 `SOI APP0 DQT SOF0 DHT SOS <scan> EOI`，再由 `jpeg_pad_1k()` 補 0 到 1 KiB 的倍數。

這是**降低風險**的做法，不是已知的印表機需求（審查 C10）。主機端測試：`tests/test_jpeg_normalize.py`（4 個測試），
包含一張真實 S31 JPEG 改寫後解碼像素完全相同。

## 4. 新主機的需求

新主機可以依賴：baseline、4:4:4、640 × 1024、Annex K Huffman 表、iOS 區段排列、補 0 到 1 KiB、工作長度 = 補齊後長度；
若要和 iOS 的方向慣例一致就旋轉 180°。偏離這份清單的都沒測過，只能在每種變化用一張相紙的測試計畫下嘗試。
