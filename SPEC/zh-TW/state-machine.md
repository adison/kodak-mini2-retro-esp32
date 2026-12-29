# 主機端狀態機

這是一次列印連線的**主機端**狀態機。標為 *observed* 的轉換在實機上看過；*proposed* 的轉換是穩健主機需要、
但從未實際發生過的。

## 1. 狀態

| 狀態 | 意義 | 參考實作（`print_job.c`） |
|---|---|---|
| DISCONNECTED | 沒有連線 | `print_run()` 之前／返回之後 |
| CONNECTING | Page、SDP、RFCOMM 連線（含配對修復） | `bt_link.c`（相機 App），在 `print_job.c` 之外 |
| HANDSHAKE | RFCOMM 已開啟；等待 hello、info、ready | `ST_HELLO`、`ST_INFO` |
| READY | 收到 ready 狀態；keepalive 進行中 | `ST_READY` |
| TRANSFERRING | 已送開始、等 ACK，然後回應拉取 | `ST_ACK`、`ST_XFER` |
| PRINTING | 印表機回報 `04 03` 階段 | `ST_XFER`（沒有獨立狀態；透過 callback 回報階段） |
| COMPLETED | 收到 `04 06` | `ST_DONE` |
| RECOVERABLE_ERROR | 收到 `04 04 <code>`；工作暫停 | 沒有狀態；透過 callback 回報，停在 `ST_XFER` |
| FATAL_ERROR | 無法恢復：`04 05`、協定違規、逾時、斷線 | `ST_ABORT` |

## 2. 狀態圖

```mermaid
stateDiagram-v2
    [*] --> DISCONNECTED
    DISCONNECTED --> CONNECTING: 要求列印
    CONNECTING --> HANDSHAKE: RFCOMM 開啟
    CONNECTING --> CONNECTING: SDP 後認證失敗 / 刪除配對，重試一次
    CONNECTING --> FATAL_ERROR: page timeout / SDP 失敗 / 重試失敗
    HANDSHAKE --> HANDSHAKE: 收 64 00 / 送 64 01
    HANDSHAKE --> READY: 收 02 / 送 02 01 03 00，再收 04 01
    READY --> TRANSFERRING: 送 05，收 01 05 01 00，送 07
    TRANSFERRING --> TRANSFERRING: 收 08 / 送 09
    TRANSFERRING --> PRINTING: 收 04 03
    TRANSFERRING --> RECOVERABLE_ERROR: 收 04 04
    PRINTING --> RECOVERABLE_ERROR: 收 04 04
    RECOVERABLE_ERROR --> PRINTING: 收 04 03（印表機繼續）
    PRINTING --> COMPLETED: 收 04 06
    COMPLETED --> DISCONNECTED: 關閉 RFCOMM
    HANDSHAKE --> FATAL_ERROR: 逾時（proposed）
    TRANSFERRING --> FATAL_ERROR: 無 ACK、ACK 錯、拉取錯、收 65、斷線
    PRINTING --> FATAL_ERROR: 收 04 05（proposed）、斷線、逾時
    RECOVERABLE_ERROR --> FATAL_ERROR: 逾時 / 使用者取消（proposed）
    FATAL_ERROR --> DISCONNECTED: 關閉 RFCOMM
```

## 3. 轉換表

| 從 | 事件 | 動作 | 到 | 證據 | 標籤 |
|---|---|---|---|---|---|
| DISCONNECTED | 要求列印 | page、SDP、連線 | CONNECTING | — | impl |
| CONNECTING | RFCOMM 開啟 | — | HANDSHAKE | EXP-009… | CONFIRMED |
| CONNECTING | SDP 成功但 RFCOMM 被拒 | 刪除配對，等 1.5 秒，再連一次 | CONNECTING | EXP-021 | CONFIRMED |
| CONNECTING | page timeout／SDP 失敗 | 回報找不到 | FATAL_ERROR | EXP-009 run 1、EXP-018 | CONFIRMED |
| HANDSHAKE | 收 `64 00` | 送 `64 01` | HANDSHAKE | EXP-010 | CONFIRMED |
| HANDSHAKE | 收 `02`（info） | 送 `02 01 03 00` | HANDSHAKE（等 ready） | EXP-011 | CONFIRMED |
| HANDSHAKE | info 回覆後收 `04 01` | 開始 keepalive | READY | EXP-011 | CONFIRMED |
| READY | 有工作 | 送 `05` + 8 B | TRANSFERRING（等 ACK） | EXP-013 | CONFIRMED |
| TRANSFERRING | 收 `01 05 01 00` | 送 `07` | TRANSFERRING（拉取中） | EXP-013 | CONFIRMED |
| TRANSFERRING | 收有效的 `08` | 送 `09` + 資料 | TRANSFERRING | EXP-013、016 | CONFIRMED |
| TRANSFERRING | 收 `04 03` | 回報階段 | PRINTING | EXP-013 | CONFIRMED |
| TRANSFERRING／PRINTING | 收 `04 04 <code>` | 回報錯誤，維持連線與 keepalive | RECOVERABLE_ERROR | EXP-002（iOS） | CONFIRMED |
| RECOVERABLE_ERROR | 收 `04 03` | 回報階段 | PRINTING | EXP-002：換好墨水匣後不重傳就繼續 | CONFIRMED |
| PRINTING | 收 `04 06` | 等約 2 秒，關閉 | COMPLETED | EXP-013、016、021 | CONFIRMED |
| 任一已連線狀態 | 其他狀態下收到 `04 01`／`02`／`32` | `02`：回覆；其他忽略 | 不變 | EXP-002 | CONFIRMED（iOS 行為） |
| TRANSFERRING | 10 秒沒有 ACK | 中止 | FATAL_ERROR | — | impl |
| TRANSFERRING | ACK ≠ `01 05 01 00` | 中止 | FATAL_ERROR | — | impl |
| TRANSFERRING | 拉取超出範圍／大小錯 | 中止 | FATAL_ERROR | — | impl |
| TRANSFERRING | 收 `65 01` | 中止 | FATAL_ERROR | EXP-013 第 1 次（印表機送過） | proposed（參考實作忽略） |
| PRINTING | 收 `04 05` | 中止 | FATAL_ERROR | android-static | proposed（從未觀察到） |
| 任一 | 斷線 | 中止 | FATAL_ERROR | — | impl |
| 任一已連線狀態 | 工作逾時 360 秒 | 中止 | FATAL_ERROR | — | impl |
| HANDSHAKE | 逾時內沒有 hello／info／ready | 關閉 | FATAL_ERROR | — | proposed |
| RECOVERABLE_ERROR | 使用者取消 | 送 `0B`？關閉？ | FATAL_ERROR | — | proposed；取消訊框未測 |

## 4. 備註

- 傳輸何時結束由印表機決定，不是主機：主機只有在拉取的位元組達到工作長度，或印表機開始回報 `04 03` 時，才知道
  資料階段結束。`04 03` 可能在最後一個 `09` 送完前就到（EXP-013：第一個 `04 03` 在 12 805 ms，最後資料在 12 815 ms）。
- 傳輸階段的錯誤從未觀察到；EXP-002 的錯誤是在整張影像傳完後、準備階段才出現。
- 斷線後重送工作可能印兩次。參考實作只在還沒送任何訊框時才重試連線（相機 `bt_link.c`）；可攜主機應保留這條規則。
- 參考實作沒有 PRINTING 和 RECOVERABLE_ERROR 狀態，而是透過 `print_status_cb_t` 回報。可攜核心應明確定義它們
  （見 [`../../docs/architecture.md`](../../docs/architecture.md)）。
