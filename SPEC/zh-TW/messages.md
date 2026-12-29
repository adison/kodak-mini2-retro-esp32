# 訊息目錄

標頭記法：4 byte 的 `type p1 p2 p3`，接著 `len` 寫成 8 位十六進位（big-endian），再接 body；例如
`02 06 04 34 00000020` + 32 B。訊框格式見 [framing.md](framing.md)。標籤與來源見 [README.md](README.md)。
未特別註明的實作引用都指 `firmware/components/p210r_spp/print_job.c`。

## 總表

| Type | 方向 | 名稱 | 實際看過 | 主機可送 | 標籤 |
|---|---|---|---|---|---|
| `0x01` | ← | 主機命令的 ACK | 是 | — | CONFIRMED |
| `0x01` | → | 完成確認 | 否 | **否**（未測） | HYPOTHESIS |
| `0x02` | ← | info | 是 | — | CONFIRMED |
| `0x02` | → | info 回覆 | 是 | 是 | CONFIRMED |
| `0x03` | → | keepalive／狀態查詢 | 是 | 是 | CONFIRMED |
| `0x04` | ← | 狀態 | 是 | — | CONFIRMED |
| `0x05` | → | 開始工作 | 是 | 是 | CONFIRMED |
| `0x07` | → | 開始傳輸 | 是 | 是 | CONFIRMED |
| `0x08` | ← | 拉取（資料要求） | 是 | — | CONFIRMED |
| `0x09` | → | 資料 | 是 | 是 | CONFIRMED |
| `0x0B` | → | 取消 | 否 | **否**（未測） | HYPOTHESIS |
| `0x32` | ← | 未知（列印期間） | 是 | — | OBSERVED，意義 UNKNOWN |
| `0x64` | ← | hello | 是 | — | CONFIRMED |
| `0x64` | → | hello 回覆 | 是 | 是 | CONFIRMED |
| `0x65` | ← | 印表機放棄／bye | 一次 | — | OBSERVED |
| `0x65` | → | 主機 bye | 否 | **否**（未測） | HYPOTHESIS |
| `0x10`、`0x12` | → | 韌體更新 | 否 | **絕不** | — |

iOS App 一次完整列印只送了 `02`、`03`、`05`、`07`、`09`（EXP-002）；參考實作另外送 `64 01`。這組訊息就足以列印
（CONFIRMED，EXP-013/016/021）。

## 0x64 — hello（印表機 → 主機）

| 欄位 | 值 |
|---|---|
| 位元組 | `64 00 00 00 00000000`（無 body） |
| 時機 | RFCOMM 開啟後 1–3 ms，只對非 Apple 主機 |
| 回應 | 主機送 `64 01`（下方）。不回的話印表機不再送任何東西，但維持連線（≥ 20 秒） |
| 標籤／證據 | CONFIRMED — EXP-009、010、011、012、020B；來源 esp32-hw |
| 實作 | `on_frame` 的 `0x64` 分支，狀態 `ST_HELLO` → 回覆，`ST_INFO`（`print_job.c:188`） |

## 0x64 — hello 回覆（主機 → 印表機）

| 欄位 | 值 |
|---|---|
| 位元組 | `64 01 00 00 00000000` |
| 效果 | 16–35 ms 後印表機送 info 訊框；印表機藍燈亮起（OBSERVED，EXP-012） |
| 延遲容忍 | hello 後 10 秒才回仍被接受（CONFIRMED，EXP-012） |
| 標籤／證據 | CONFIRMED — EXP-010；位元組值來自 android-static `d((byte)100, 1, 0, 0, null)` |
| 沒看過 | iOS App 從未送過（在 iAP2 裡印表機也沒送 `64 00`） |

## 0x02 — info（印表機 → 主機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 標頭 | `02 06 04 34 00000020` | CONFIRMED（每次連線） |
| `p1`、`p2` | 韌體版本 major、minor = 6.4 | INFERRED（android-static 的欄位用法） |
| `p3` | 印表機 type id 0x34 = 52 | INFERRED（android-static）；值 CONFIRMED |
| `body[0]` | 這裡是 0；android-static 表示 1 = 相機型號 | INFERRED |
| `body[1..2]` | uint16 BE，電池原始值（觀察到 0x02E8–0x0307；android-static 門檻 708…765 ≈ 7.08–7.65 V） | INFERRED |
| `body[3]` | 每個樣本都是 1 | UNKNOWN |
| `body[4..7]` | 上一個工作的 token（還沒工作時是 0；iOS 工作後是 `0732e48e`） | OBSERVED 一次（EXP-002） |
| `body[8..31]` | 全為 0 | UNKNOWN |
| 時機 | hello 回覆之後；之後不定期、工作完成後也會送（iOS：一次連線 4 個 info 訊框） | CONFIRMED |
| 回應 | **每次**收到 info 都送 info 回覆（iOS 如此；參考實作如此） | CONFIRMED（iOS）、impl |
| 證據 | EXP-002、EXP-010、EXP-011；向量 `PPVP-RX-INFO-01` | |

## 0x02 — info 回覆（主機 → 印表機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 位元組 | `02 01 03 00 00000000` | CONFIRMED（iOS 的值，ESP32 送也有效） |
| Android 的值 | `02 01 25 00`（p2 = 0x25） | android-static，從未實際送出 |
| `p2` 的意義 | UNKNOWN（兩個 App 分別用 3 和 0x25） | UNKNOWN |
| 效果 | 約 30 ms 內印表機送狀態 ready `04 01` | CONFIRMED，EXP-011 |
| 實作 | `INFO_REPLY`，`print_job.c:23,193` | |

## 0x03 — keepalive／狀態查詢（主機 → 印表機）

| 欄位 | 值 |
|---|---|
| 位元組 | `03 00 00 00 00000000` |
| 週期 | iOS：3–5 秒；參考實作：從 READY 到工作結束每 3 秒，包含傳輸與列印期間（`print_job.c:258`） |
| 回應 | 10–60 ms 後一個狀態訊框 `04 ..`（CONFIRMED，EXP-011） |
| 是否必要 | 印表機會不會踢掉沉默的主機：UNKNOWN；印表機曾維持沉默連線 20 秒（EXP-009） |
| 標籤／證據 | CONFIRMED — EXP-002（送了 111 次）、EXP-011 |

## 0x04 — 狀態（印表機 → 主機）

| `p1` | 意義 | `p2`、`p3` | Body | 標籤 | 證據 |
|---|---|---|---|---|---|
| 1 | ready | 電池原始值 BE（例如 `02 F7`） | 1 B：列印前 `0x0E`–`0x0F`，列印後 `0x27`（可能是溫度） | 意義 CONFIRMED；body INFERRED | EXP-002、011、013 |
| 2 | busy | — | — | 只有 android-static，從未觀察到 | — |
| 3 | 列印中 | `01 01` | 8 B；`body[7]` = 階段：`FF`、`05`、`06` 準備，然後 `00` Y、`01` M、`02` C、`03` 護膜；`body[0..6]` 為 0 | CONFIRMED | EXP-002、013、016 |
| 4 | 可恢復錯誤 | `p2` = 錯誤碼，`p3` = 子碼 | 無 | CONFIRMED（錯誤碼 20、22） | EXP-002；[errors.md](errors.md) |
| 5 | 致命錯誤 | — | — | 只有 android-static，從未觀察到 | — |
| 6 | 完成 | `00 00` | 無 | CONFIRMED | EXP-002、013、016、021 |
| 8 | UNKNOWN | — | — | 只有 android-static | — |

READY 狀態下的 `04 01` 表示主機可以開始工作。參考實作在 info 回覆後的第一個 `04 01` 開始工作
（`on_status`，`print_job.c:131`）。

## 0x05 — 開始工作（主機 → 印表機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 標頭 | `05 01 00 00 00000008`（iOS） | CONFIRMED |
| `p1` | 張數 = 1（android-static）；其他值從未送過 | 值 1 CONFIRMED；意義 INFERRED |
| Body（iOS，8 B） | `[0..3]` 工作長度 uint32 BE（補齊後長度，例如 `00009000` = 36864）；`[4..7]` 工作 token uint32 BE（隨機可用） | CONFIRMED（EXP-002、EXP-016） |
| Body（Android，12 B） | 同 iOS 再加 `[8..11]` = 0 | android-static，未測 |
| 時機 | READY 中，收到 `04 01` 之後 | CONFIRMED |
| 回應 | 16–160 ms 內 ACK `01 05 01 00` | CONFIRMED |
| 逾時 | 參考實作：10 秒沒有 ACK → 中止 "NO ACK"（`print_job.c:253`） | impl |
| 證據 | EXP-002、013、016；向量 `PPVP-TX-START-01` | |

## 0x01 — ACK（印表機 → 主機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 位元組 | `01 05 01 00 00000000` | CONFIRMED（5 個工作） |
| `p1` | 被確認的 type（5） | INFERRED |
| `p2` | 1 = 接受 | INFERRED |
| `p3` | 所有擷取都是 0；android-static 讀出一個「handle」，主機在 `07` 的 p1 回傳。到底哪個 byte 是 handle：UNKNOWN | UNKNOWN |
| 實作 | 要求完全等於 `01 05 01 00`，否則中止 "UNEXPECTED ACK"（`print_job.c:200`）。`p3` 不為 0 就會中止 — 審查 C1 | impl |

## 0x07 — 開始傳輸（主機 → 印表機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 位元組 | `07 00 00 00 00000000` | CONFIRMED |
| `p1` | ACK 中的 handle（android-static）；所有擷取都是 0 | INFERRED |
| 回應 | 30–35 ms 內第一個拉取 `08` | CONFIRMED |

## 0x08 — 拉取（印表機 → 主機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 標頭 | `08 00 00 00 00000008` | CONFIRMED |
| `body[0..3]` | offset uint32 BE | CONFIRMED |
| `body[4..7]` | length uint32 BE；由印表機決定：0x7800 再 0x1800（iOS），0x8000 … 再剩餘部分（ESP32） | CONFIRMED |
| 順序 | 所有擷取中 offset 都是連續的；下一個拉取可能在前一個 `09` 還沒送完時就到 | CONFIRMED（EXP-013） |
| 回應 | `09`，內容正好是從 `offset` 開始的 `length` byte | CONFIRMED |
| 逾時 | android-static 每次拉取約 30 秒 watchdog；參考實作沒有（整個工作 360 秒逾時） | android-static／impl |
| 無效 | body 長度錯、`len == 0`、範圍超出工作尾端時參考實作中止（`print_job.c:163-174`） | impl |

## 0x09 — 資料（主機 → 印表機）

| 欄位 | 值 | 標籤 |
|---|---|---|
| 標頭 | `09 p1 p2 00 length`，`p1`/`p2` 照抄拉取的 `p1`/`p2`（所有擷取都是 0） | CONFIRMED（值），照抄規則來自 android-static |
| Body | 工作位元組 `[offset, offset+length)` | CONFIRMED |
| 大小 | 等於拉取長度（觀察到最大 32 768 B） | CONFIRMED |

## 0x32 — 未知（印表機 → 主機）

準備階段出現 `32 xx 3C 41 00000000`（`xx` = `0F`、`12`、`13` 或 `0E`；無 body），每個工作一兩次。`p1` 會變
（15、18、19、14）；`p2` = 60、`p3` = 65 固定。HYPOTHESIS：溫度回報。主機忽略即可（iOS 沒有回應；參考實作忽略）。
證據：EXP-002、EXP-013、EXP-016。

## 0x65 — bye／放棄（印表機 → 主機）

傳輸卡住（位元組遺失）約 110 秒後送了一次 `65 01 00 00 00000000`（EXP-013 第 1 次）。OBSERVED 一次。
INFERRED：印表機放棄這個工作。參考實作忽略它（審查 C5）；主機應視為工作失敗並關閉連線。

## 存在但沒有測試計畫前不可送的主機訊框

| 訊框 | 來源 | 狀態 |
|---|---|---|
| `01 00 00 00` 完成後確認 | android-static | HYPOTHESIS；iOS 從未送，列印照常完成 |
| `0B 00 00 00` 取消 | android-static | HYPOTHESIS；效果未知 |
| `65 01 00 00` 主機 bye | android-static | HYPOTHESIS；iOS 與參考實作都直接關 RFCOMM |
| `10 2F C7 ..`、`12 2F C7 ..` 韌體更新 | android-static | **絕對不要送** |
