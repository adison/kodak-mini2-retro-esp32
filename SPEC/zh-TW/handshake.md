# 連線握手

從 RFCOMM 開啟到「可以列印」。訊框見 [messages.md](messages.md)。

## 1. 正常流程（CONFIRMED，EXP-011；時間取自 `esp32-probe-20261228T154536Z`）

| t（從開啟起算 ms） | 方向 | 訊框 | 說明 |
|---:|---|---|---|
| 0 | — | RFCOMM 開啟 | SDP 回傳 channel 1 或 2 |
| +39 | ← | `64 00 00 00 00000000` | hello |
| +40 | → | `64 01 00 00 00000000` | hello 回覆（主機可以立刻回） |
| +75 | ← | `02 06 04 34 00000020` + 32 B | info |
| +76 | → | `02 01 03 00 00000000` | info 回覆 |
| +107 | ← | `04 01 03 02 00000001` + `0F` | 狀態 ready（主動送出） |
| +5000 … | → | `03 00 00 00 00000000` | keepalive，每 3–5 秒 |
| 每次之後 +10–25 ms | ← | `04 01 .. .. 00000001` + 1 B | 狀態 |

```mermaid
sequenceDiagram
    participant H as 主機
    participant P as P210R
    Note over H,P: RFCOMM 開啟
    P->>H: 64 00 hello
    H->>P: 64 01 hello 回覆
    P->>H: 02 06 04 34 info（32 B）
    H->>P: 02 01 03 00 info 回覆
    P->>H: 04 01 狀態 ready
    loop keepalive
        H->>P: 03
        P->>H: 04 狀態
    end
```

主機在 info 回覆之後收到第一個 `04 01` 時進入 READY。

## 2. 主機規則

1. 收到 `64 00` 之前什麼都不送。（主機先送的情況從未測試；UNKNOWN。）
2. 對 `64 00` 回一次 `64 01`。
3. **每個** `02` info 訊框都回 `02 01 03 00`（印表機在連線中會重複送 info；iOS 四次都有回）。
4. 進入 READY 後開始 keepalive。3 秒週期可用（參考實作）；iOS 用 3–5 秒。
5. 忽略未知的訊框類型（依 `len` 消耗）。

## 3. 異常流程

| 情況 | 會發生什麼 | 標籤 | 證據 | 主機動作 |
|---|---|---|---|---|
| 主機一直不回 `64 00` | 印表機不再送任何東西；連線維持 ≥ 20 秒；藍燈不亮 | CONFIRMED | EXP-009、EXP-012 phase A | 逾時（提議：5 秒）後關閉 |
| hello 回覆晚到（10 秒） | 印表機仍回 info | CONFIRMED | EXP-012 | — |
| info 回覆晚到（10 秒） | 印表機仍送 ready | CONFIRMED | EXP-012 | — |
| 開啟後沒有 `64 00` | 只在 Apple OUI 主機上看過（沉默） | CONFIRMED | EXP-003…008、EXP-020B | 檢查主機位址 OUI（[transport.md](transport.md)）；逾時後關閉（參考：probe 有分段逾時；相機 App 只有 360 秒工作逾時 — 審查 C8） |
| `64 00` 但 `p1 ≠ 0` | 從未觀察到 | UNKNOWN | — | 忽略（參考實作只比對 p1 = 0） |
| hello 回覆後 info 一直沒來 | 從未觀察到 | UNKNOWN | — | 逾時後關閉（提議） |
| info 回覆後 ready 一直沒來 | 從未觀察到；每次都在 30 ms 內收到 ready | UNKNOWN | — | 逾時（提議：5 秒） |
| SDP 成功後 RFCOMM 被拒 | link key 過期（`HCI_ERR_AUTH_FAILURE`） | CONFIRMED | EXP-021 | 刪除配對，重連一次 |
| Page timeout | 印表機關機或自動休眠 | CONFIRMED | EXP-009 run 1 | 回報「找不到印表機」；什麼都還沒送 |
| READY 中收到 `04 04` | 印表機在工作前回報錯誤（例如沒裝墨水匣） | 由 EXP-002 INFERRED（該次錯誤在開始工作後才出現） | EXP-002 | 回報；收到 `04 01` 前不開始工作 |

## 4. 握手提供的資訊

- 韌體版本（info 的 `p1.p2`）、印表機 type id（`p3`）、電池原始值（`body[1..2]`）、上一個工作 token（`body[4..7]`）。
  除了 type id 的值以外，欄位意義都是 INFERRED；見 [messages.md](messages.md)。
- 印表機藍燈表示 PPVP 連線被接受（hello 回覆後亮、關閉時熄；EXP-010 與 EXP-012 OBSERVED，EXP-011 沒有回報看到）。

## 5. 連線結束

- 正常：工作完成後主機關閉 RFCOMM（參考實作：`04 06` 後 2 秒）。不需要 PPVP bye（CONFIRMED：iOS 和 ESP32 都是直接關）。
- 工作卡住後印表機可能送 `65 01`（OBSERVED 一次，EXP-013 第 1 次）。
- 已接受的閒置連線，印表機 30 秒內沒有關閉（EXP-012）。更長時間的閒置行為 UNKNOWN。
