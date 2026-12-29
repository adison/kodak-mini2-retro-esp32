# 相容性

本規格描述的是**一台**印表機，不宣稱涵蓋所有 P210R 或其他 Kodak 型號。

## 1. 測試組態

| 項目 | 值 |
|---|---|
| 印表機 | Kodak Mini 2 Retro P210R，一台 |
| 印表機韌體 | iAP2 `1.02.0`、硬體 `1.0.0`、PPVP info `6.4`、type id 52。擁有者表示是 2026-12 的最新韌體（未與原廠清單核對）。 |
| 相紙／墨水匣 | Kodak 4PASS 墨水匣含相紙（產品名稱未記錄） |
| 主機 A | ESP-Mosaico V1.2，ESP32-S31NRV16 rev v0.0，ESP-IDF v6.2-dev（`--preview`），Bluedroid，Classic SPP |
| 主機 B | iPhone12,5，iOS 27.2.1，KODAK Photo Printer 6.0.2（iAP2）— 只有擷取 |
| 主機 C | macOS 26（Mac，Apple OUI）— SPP 無資料；只有 iAP2 detect |
| Android | 只有 Android App 6.0.2 的靜態分析；**沒有 Android 裝置實際列印過** |

## 2. 功能矩陣

| 功能 | ESP32-S31（SPP） | iOS App（iAP2） | macOS（SPP） |
|---|---|---|---|
| 以名稱 `Kodak Instant` 搜尋 | CONFIRMED | n/a | CONFIRMED（看到名稱） |
| SDP Serial Port channel | CONFIRMED（1 或 2，會變） | — | CONFIRMED |
| SSP just works 配對 | CONFIRMED | 系統配對 | CONFIRMED（無提示） |
| link key 過期後修復配對 | CONFIRMED（EXP-021） | n/a | 未測 |
| PPVP 握手 | CONFIRMED | CONFIRMED（在 iAP2 內） | **失敗**（沒資料；Apple OUI） |
| 列印（36 KB iOS 工作） | CONFIRMED（EXP-013） | CONFIRMED（EXP-002） | — |
| 列印（自己的 JPEG，112–176 KB） | CONFIRMED（EXP-016、EXP-021） | — | — |
| 可恢復錯誤後繼續 | 未測 | CONFIRMED（錯誤碼 20、22） | — |
| 多張、取消 | 未測 | 沒用到 | — |

## 3. 其他機台可能不同之處 [除非另註，皆為 HYPOTHESIS]

| 面向 | 風險 |
|---|---|
| 其他韌體版本 | info 回覆的期望值不同（iOS 送 `p2 = 3`、Android 送 `0x25`）；拉取大小；錯誤碼。 |
| 其他 P210R 版本 | Android App 把 type id 22–29、12、52、62（SPP）**以及 102（BLE）** 都對應到「P210R」（android-static，`p015b5/e.java:60-71`）。回報其他 type id 的機台可能不同，type 102 的機台會走 BLE，不在本規格範圍。 |
| 其他印表機型號 | 同一個 App 依 type id 支援其他 Prinics/Kodak 型號。**不涵蓋。** |
| Apple OUI 規則 | 在一台印表機上用一個 Apple OUI（`70:8C:F2`）、兩台主機驗證；規則也可能是依其他屬性。 |
| 電池／溫度欄位 | 意義 INFERRED；換算未驗證。 |
| 藍牙控制器版本 | 只看過 CSR 控制器（LMP 4.0）；其他硬體版本在 sniff、逾時或配對上可能不同。 |

## 4. 主機平台相容性

主機必須支援 Bluetooth Classic SPP。很多「藍牙」MCU 只支援 BLE，**無法**和這台印表機溝通。檢查清單見
[`../../docs/platform-requirements.md`](../../docs/platform-requirements.md)；只測過 ESP32-S31 + Bluedroid。

## 5. 回報新的機台

測試另一台印表機時，在新的實驗紀錄中記下：韌體字串（可取得的話 iAP2 identification、PPVP info `p1/p2/p3`）、
SDP 紀錄、RFCOMM 開啟後的前 3 個訊框、拉取大小、是否印完。然後在本文件 §2 加一欄。
