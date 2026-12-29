# 協定概覽

## 印表機身分

| 項目 | 值 | 標籤 | 來源 |
|---|---|---|---|
| 產品 | Kodak Mini 2 Retro，4PASS 熱昇華，53 × 86 mm 相紙 | CONFIRMED | 產品、使用者 |
| iAP2 回報的型號 | `P210R`，製造商 `Prinics` | CONFIRMED | ios-capture，EXP-002 |
| iAP2 回報的韌體 | `1.02.0`，硬體 `1.0.0` | CONFIRMED | ios-capture，EXP-001/002 |
| PPVP info 回報的韌體 | `6.4`（info 訊框的 `p1`.`p2`） | CONFIRMED | ios-capture、esp32-hw，EXP-002/010 |
| PPVP 印表機 type id | `0x34` = 52（info 訊框的 `p3`） | CONFIRMED | EXP-002、EXP-010 |
| 藍牙名稱 | `Kodak Instant - XXXX`，XXXX 是 BD_ADDR 最後 2 byte 的十六進位 | CONFIRMED | EXP-002、EXP-021 |
| 藍牙控制器 | CSR（manufacturer 0x000A），LMP 0x06（Bluetooth 4.0），subversion 0x0810 | CONFIRMED | mac-host HCI，EXP-008 |
| 韌體是否最新 | 擁有者表示這台是 2026-12 可取得的最新韌體；未與原廠清單核對 | OBSERVED | 使用者陳述 |
| 測試台數 | **一台** | — | — |

## 分層

```text
+-------------------------------------------------------------+
| 應用：相片 -> 640x1024 baseline JPEG（image-format）          |
+-------------------------------------------------------------+
| PPVP 連線：hello、info、ready、keepalive（handshake）         |
| PPVP 工作：start、ACK、begin、印表機拉取、資料、色彩階段       |
|            （print-job、state-machine、errors）              |
+-------------------------------------------------------------+
| PPVP 訊框：8 byte 標頭 + body，big-endian（framing）          |
+-------------------------------------------------------------+
| 位元組串流：SDP「Serial Port」紀錄的 RFCOMM channel           |
|   （非 Apple 主機沒有額外包裝）                               |
+-------------------------------------------------------------+
| Bluetooth Classic BR/EDR：SDP、L2CAP、RFCOMM、SSP 配對        |
|   （transport）                                              |
+-------------------------------------------------------------+
```

Apple 主機只能在 iAP2 裡面送同樣的 PPVP 訊框（External Accessory 協定 `com.prinics.ppvp3`，需要 MFi 認證）。
這條路徑在 [transport.md](transport.md) 中記錄以求完整，其他主機不需要。

## 一次列印的完整流程（CONFIRMED，EXP-013、EXP-016、EXP-021）

```mermaid
sequenceDiagram
    participant H as 主機
    participant P as P210R
    H->>P: SDP 查詢 "Serial Port"（UUID 0x1101）-> RFCOMM channel
    H->>P: RFCOMM 連線（第一次連線時 SSP just works 配對）
    P->>H: 64 00（hello）
    H->>P: 64 01（hello 回覆）
    P->>H: 02 06 04 34 + 32 B（info）
    H->>P: 02 01 03 00（info 回覆）
    P->>H: 04 01 .. + 1 B（狀態：ready）
    loop 連線期間每 3-5 秒
        H->>P: 03（keepalive）
        P->>H: 04 ..（狀態）
    end
    H->>P: 05 01 00 00 + 8 B（開始工作：長度、token）
    P->>H: 01 05 01 00（05 的 ACK）
    H->>P: 07 00 00 00（開始傳輸）
    loop 直到整份工作被拉完
        P->>H: 08 + offset、length（拉取）
        H->>P: 09 + 工作位元組 [offset, offset+length)
    end
    P->>H: 04 03 01 01 + 8 B（列印中，body[7] = 階段）
    P->>H: 04 06 00 00（完成）
    H->>P: 關閉 RFCOMM
```

重點：
- **資料傳輸由印表機主導**：每一塊都由印表機用 `08` 要求，大小也由印表機決定。
- PPVP **沒有 checksum、magic number 或加密**（解析 EXP-002 每個訊框 CONFIRMED；`android-static` 沒找到加密）。
  連線安全來自藍牙配對。
- 可恢復錯誤（`04 04 <code>`）會暫停工作；問題排除後**不需重傳**就繼續（CONFIRMED，EXP-002：墨水匣錯誤 20、22）。
- 傳輸結束後約 75 秒印完（準備加上四個約 15 秒的色彩階段；CONFIRMED，EXP-013、EXP-016）。

## 支援與不支援

| 行為 | 狀態 |
|---|---|
| 非 Apple 主機透過 SPP 印單張 | CONFIRMED（EXP-013、016、021） |
| 主機自己產生的 JPEG（非官方 App）、隨機 token | CONFIRMED（EXP-016） |
| 最大 176 128 byte 的工作 | CONFIRMED（EXP-016）；更大：UNKNOWN |
| 多張（`05` p1 > 1） | UNKNOWN（從未送過） |
| 取消（`0x0B`）、斷電後續印、BLE 路徑 | UNKNOWN（從未送過／從未觀察到） |
| Apple OUI 主機走一般 SPP | 不可行：印表機不出聲（CONFIRMED，EXP-020B） |
| 讀取電量 | 從 info/status 欄位 INFERRED（見 [messages.md](messages.md)） |
