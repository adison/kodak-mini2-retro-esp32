# P210R 協定規格（繁體中文譯本）

本目錄是 [`../README.md`](../README.md) 英文規格的翻譯。**兩者不一致時以英文版為準**；修改時兩份要一起改
（見 [`../../docs/documentation-maintenance.md`](../../docs/documentation-maintenance.md)）。

這份規格描述主機如何透過 Bluetooth Classic SPP 與 Kodak Mini 2 Retro（P210R）印表機溝通，是本專案的
**權威文件**。`firmware/` 裡的 ESP32 韌體是參考實作；韌體與規格不一致時，記錄在
[`../../docs/repository-audit.md`](../../docs/repository-audit.md)，用證據解決，不用猜的。

## 文件

| 檔案 | 內容 |
|---|---|
| [protocol-overview.md](protocol-overview.md) | 印表機身分、分層、一次列印的完整流程 |
| [transport.md](transport.md) | Bluetooth Classic、SDP、RFCOMM、配對、主機位址（Apple OUI） |
| [framing.md](framing.md) | PPVP 訊框格式、串流重組、異常輸入 |
| [messages.md](messages.md) | 訊息目錄：每種類型的方向、格式、證據 |
| [handshake.md](handshake.md) | 連線開始、info、ready、keepalive、結束 |
| [state-machine.md](state-machine.md) | 主機端狀態機（已觀察與提議的轉換） |
| [print-job.md](print-job.md) | 開始、ACK、印表機主導的拉取、色彩階段、完成；各種「大小」的定義 |
| [image-format.md](image-format.md) | JPEG 的印表機需求與編碼器選擇 |
| [errors.md](errors.md) | 印表機錯誤碼與連線失敗 |
| [compatibility.md](compatibility.md) | 測過什麼、沒測過什麼 |

## 可信度標籤

每個陳述只帶一個標籤（保留英文以便對照）。

| 標籤 | 意義 |
|---|---|
| **CONFIRMED** | 在實機上直接驗證：位元組層級的擷取或硬體實驗，結果經過確認（重複過，或結構上不會有歧義）。 |
| **OBSERVED** | 在實機上直接看到，但只有一次，或沒有和其他原因分開。 |
| **INFERRED** | 從其他證據推論，沒有直接觀察到。 |
| **HYPOTHESIS** | 提出但未測試的解釋。 |
| **UNKNOWN** | 資訊不足。 |
| **SUPERSEDED** | 已被新證據取代；保留作為歷史並指向取代它的內容。 |

## 證據來源

標籤表示多確定；**來源**表示從哪裡來。Android 靜態分析本身不能證明印表機的行為。

| 來源 | 意義 | 實驗 |
|---|---|---|
| `android-static` | 反編譯官方 Android App 6.0.2（jadx），沒有實際對印表機執行 | EXP-000 |
| `ios-capture` | 官方 iOS App 6.0.2 列印時的 PacketLogger 紀錄 | EXP-002 |
| `mac-host` | macOS 主機（IOBluetooth、HCI 擷取） | EXP-003…008、EXP-020 |
| `esp32-hw` | ESP32-S31 實機主機，序列 log 含收發位元組 | EXP-009…021 |
| `user-visual` | 人眼觀察印表機或相片 | 個別註明 |
| `impl` | 只是參考實作的行為（不是印表機特性） | 檔案:行號 |

實驗編號（`EXP-NNN`）與歷史實驗紀錄標題的對照在 [`../../EVIDENCE/evidence-index.md`](../../EVIDENCE/evidence-index.md)。

## 慣例

- 訊框內的位元組用不加前綴的十六進位（`64 00 00 00`），內文用 `0x`（`0x64`）。
- 「主機」是發動列印的裝置（ESP32、手機），「印表機」是 P210R。
- `←` 印表機到主機，`→` 主機到印表機。
- PPVP 的多位元組整數一律 **big-endian**。
- 標頭欄位叫 `type`、`p1`、`p2`、`p3`、`len`；標頭後面的位元組叫 `body`。
- body 內的位移寫成 `body[i]`（從 0 起算）或 `body[i..j]`（含兩端）。

## 範圍與安全

- 韌體更新訊息（`0x10`、`0x12`；BLE type 2/3/4）存在於 Android App 中，列出來只是為了讓人不要送。**絕對不要送。**
- 主機只應送 [messages.md](messages.md) 列為主機可送的訊框，其他訊框的效果未知。
- 每次列印用掉一張相紙；能不印就不印（見 [`../../docs/porting-guide.md`](../../docs/porting-guide.md)）。
- Android App 描述的 BLE 協定**從未在這台印表機上觀察到**，不在本規格範圍內。
