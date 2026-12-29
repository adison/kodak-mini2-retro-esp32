# 傳輸層

PPVP 跑在 Bluetooth Classic RFCOMM 位元組串流上。本文件涵蓋 PPVP 以下的所有東西。

## 1. 無線與 profile

| 需求 | 說明 | 標籤 | 證據 |
|---|---|---|---|
| Bluetooth Classic（BR/EDR） | 從未看到印表機發 BLE 廣播；所有列印都走 BR/EDR。**主機支援 BLE 不能取代** Classic SPP。 | CONFIRMED（每次列印都走 BR/EDR）；沒有 BLE 為 OBSERVED（一次 20 秒掃描） | EXP-001（無 BLE 廣播）、EXP-002、EXP-009 |
| SPP over RFCOMM | 資料走 SDP 紀錄「Serial Port」（UUID `0x1101`，record handle `0x0001000F`；macOS 看不到名稱，Bluedroid 看到 "SerialPort"）的 RFCOMM channel。 | CONFIRMED | EXP-003、EXP-009 |
| 主機角色 | 由主機發起（master/central）：page、SDP、RFCOMM 連線。印表機從不主動連主機。 | CONFIRMED | EXP-009…021 |
| 每次連線前都做 SDP | Serial Port 的 channel 號碼**不固定**：看過 1 和 2，而且連線之間會變（Mac、ESP32 都是）。主機每次都要從 SDP 讀。 | CONFIRMED | EXP-003、EXP-005、EXP-010 |
| iAP2 紀錄 | 第二筆紀錄，UUID `00000000-deca-fade-deca-deafdecacaff`（"Apple Inc."），RFCOMM channel 15（從 macOS 看到）。只有 Apple 主機用。 | CONFIRMED | EXP-003、EXP-020 |

## 2. 建立連線

| 步驟 | 說明 | 標籤 | 證據 |
|---|---|---|---|
| Page | 印表機關機或自動休眠時，page 失敗並回 HCI Page Timeout（0x04）。閒置幾分鐘後印表機會自動關機（確切時間未測）。 | OBSERVED | EXP-009 run 1、EXP-011 嘗試 |
| SDP | page 完成後通常 0.4–0.9 秒回應。 | OBSERVED | EXP-016、EXP-021 log |
| 配對（第一次） | Secure Simple Pairing，數字比對自動接受（"just works"），主機 IO capability 為 NoInputNoOutput。沒有 PIN。 | CONFIRMED | EXP-009（第一次配對）、EXP-021（重新配對） |
| 認證（之後的連線） | 印表機每次連線都用儲存的 link key 認證並加密（金鑰長度 16），**即使主機要求 RFCOMM 不加安全**（`ESP_SPP_SEC_NONE`）。 | CONFIRMED | EXP-007/008（mac-host HCI）、EXP-021 |
| 過期的 link key | 兩邊金鑰不一致時，SDP 成功但 RFCOMM 約 35 ms 內失敗，原因 `HCI_ERR_AUTH_FAILURE`（Bluedroid `PORT_StartCnf failed result:5`）。主機刪除配對後重連會重新配對並成功。 | CONFIRMED | EXP-021 |
| 金鑰為何過期 | 失敗前，印表機曾和其他主機位址配對（EXP-020B）。是哪一邊丟了金鑰不知道。 | INFERRED | EXP-020B → EXP-021 |
| RFCOMM 開啟到第一個 PPVP byte | RFCOMM 開啟後 1–3 ms 印表機送 `64 00`（非 Apple 主機）。 | CONFIRMED | EXP-009、010、011、020B 對照組 |
| Sniff 模式 | 印表機拒絕 sniff 要求（HCI status 0x24），連線維持 active。 | OBSERVED | EXP-009、EXP-010 |
| 閒置連線 | 主機不回應時，印表機維持連線 20 秒（不會很快踢掉主機）。 | CONFIRMED | EXP-009、EXP-012（等 10 秒） |

藍牙名稱：inquiry 結果（或 remote name request）回傳 `Kodak Instant - XXXX`。主機可用前綴 `Kodak Instant`
（不分大小寫）篩選；其他 Kodak "Instant" 型號可能共用這個前綴 [INFERRED：名稱是產品系列名，其他型號未測]。

## 3. 主機藍牙位址：Apple OUI 規則

| 主機 | OUI | Serial Port channel | iAP2 紀錄 | 證據 |
|---|---|---|---|---|
| ESP32-S31，出廠位址 | Espressif | 立刻送 `64 00` | 未測 | EXP-009 |
| ESP32-S31，新位址 | Espressif `24:0A:C4` | 開啟後 3 ms 送 `64 00` | 未測 | EXP-020B 對照組 |
| ESP32-S31，偽造位址 | Apple `70:8C:F2` | 配對成功，RFCOMM 永遠打不開，約 20 秒後 supervision timeout（0x08） | 未測 | EXP-020B |
| Mac（macOS 26） | Apple | RFCOMM 開啟但 0 byte，5–8 秒後斷線 | 印表機每秒送 iAP2 detect `FF 55 02 00 EE 10` | EXP-003…008、EXP-020 |

- **這台印表機 CONFIRMED：** 印表機依主機位址的 OUI 決定走一般 PPVP 還是 iAP2。要走一般 SPP 的主機**不能用 Apple OUI**。
- 實驗範圍：一個 Apple OUI（`70:8C:F2`，就是 Mac 自己的），兩台主機（Mac 與 ESP32），一台印表機。印表機是用 Apple OUI 清單還是其他條件
  （Class of Device、Device ID 紀錄）判斷，UNKNOWN。
- Apple 主機（iPhone App）透過 iAP2 列印：detect → link sync → MFi 認證（印表機提供憑證並簽署 challenge）→
  identification → External Accessory session `com.prinics.ppvp3`，裡面是同樣的 PPVP 訊框。印表機→主機的每個 EA 封包
  在 2 byte 的 EA session id 後面多一個 `00`（CONFIRMED，EXP-002）。macOS 主機回應一次 detect **沒有**得到 link sync
  （OBSERVED，EXP-020 A2）。實作 iAP2 主機端不在範圍內。

## 4. 位元組串流特性

| 特性 | 說明 | 標籤 | 證據 |
|---|---|---|---|
| 是串流不是訊息 | RFCOMM 的投遞邊界和 PPVP 訊框邊界無關，接收端必須重組（見 [framing.md](framing.md)）。 | CONFIRMED 一個訊框跨多個封包（EXP-002 中 30 720 byte 的 `09` 訊框）；多個訊框合併在一次讀取中是 RFCOMM 允許的，必須處理 | EXP-002 |
| 部分寫入 | 壅塞時 Bluedroid 只接受部分寫入（例如 990 中的 490），並回報接受長度；沒重送的位元組就遺失了，印表機之後把後面的訊框當成影像資料。**每個沒被接受的位元組都要依序重送。** | CONFIRMED | EXP-013 第 1 次（失敗）、第 2 次（修正） |
| 傳輸速度 | 影像資料約 30 KB/s（iOS，iAP2）、約 80 KB/s（ESP32，990 byte 寫入）。 | OBSERVED | EXP-002、EXP-016 |
| 訊框不可分割 | 一個訊框的位元組不能和其他訊框交錯（例如 keepalive 插在影像資料中間）。寫入端必須整個訊框序列化。 | INFERRED（沒做交錯測試；由於訊框沒有重新同步機制而推得） | EXP-013 分析 |
| 斷線 | 收到 `04 06` 後主機關閉 RFCOMM；印表機不需要 PPVP 結束訊息。 | CONFIRMED | EXP-013、016、021 |

## 5. 主機需求摘要

主機平台必須提供：BR/EDR inquiry 或已知位址、SDP client（讀 UUID `0x1101` 的 RFCOMM channel）、RFCOMM client、
SSP just works 配對與 link key 儲存，**以及刪除配對的能力**、可靠且依序的寫入並處理部分寫入、非 Apple 的 OUI。
見 [`../../docs/platform-requirements.md`](../../docs/platform-requirements.md)。
