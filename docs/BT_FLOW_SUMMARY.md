# P210R 藍牙流程摘要（一頁版）

完整細節、錯誤碼和實作陷阱請看 `P210R_BLUETOOTH_GUIDE.md`。這一頁只寫流程。
可信度：除非另外標註，以下都是 Confirmed（Exp 009–016，ESP32-S31 實測）。

## 一句話

Bluetooth Classic SPP，加上 8-byte 標頭的 PPVP 訊框。印表機先打招呼，主機回應後交換
info，進入待命；列印時主機宣告影像長度，再由**印表機拉資料**；最後回報 4 道列印進度，
完成後斷線。

## 時序圖

```mermaid
sequenceDiagram
    participant H as 主機（ESP32）
    participant P as 印表機 P210R

    Note over H,P: 0. 找印表機（只在需要時）
    H->>P: Inquiry（約 8 s），找名稱 "Kodak Instant - XXXX"
    H->>P: SDP 查 SerialPort（UUID 0x1101）→ RFCOMM channel（1 或 2，每次可能不同）
    H->>P: RFCOMM 連線（master，SEC_NONE）

    Note over H,P: 1. 握手
    P->>H: 64 00 hello（通道開啟後約 1 ms）
    H->>P: 64 01 hello 回覆（藍燈亮起）
    P->>H: 02 … info（韌體、電量、型號 0x34）
    H->>P: 02 01 03 info 回覆
    P->>H: 04 01 待命

    loop 待命中每 3–5 s
        H->>P: 03 keepalive
        P->>H: 04 01 待命
    end

    Note over H,P: 2. 列印
    H->>P: 05 01 開始列印（body：長度 BE + job token）
    P->>H: 01 05 01 ACK
    H->>P: 07 開始傳輸
    loop 直到整張送完
        P->>H: 08 拉資料（offset, length）
        H->>P: 09 + image[offset : offset+length]
    end
    P->>H: 04 03 列印中（準備 → Y → M → C → 保護層，每道約 15 s）
    P->>H: 04 06 完成（傳完後約 75 s）
    H->>P: 斷線（藍燈熄滅）
```

## 五個階段

| # | 階段 | 主機要做的事 | 常見失敗 |
|---|---|---|---|
| 0 | 找印表機 | Inquiry 找 `Kodak Instant` 開頭的名稱；SDP 查 channel | 印表機自動關機 → Page Timeout（0x04） |
| 1 | 握手 | 收到 `64 00` 就回 `64 01`；每收到一個 info 就回 `02 01 03` | 不回 hello，印表機就不送 info |
| 2 | 待命 | 每 3–5 s 送 `03`（官方 App 的間隔） | 停送多久會被斷線還沒測過 [UNVERIFIED] |
| 3 | 傳圖 | 依 `08` 請求送 `09`；**每段長度照印表機要的**，不可寫死 | RFCOMM 只寫進一部分 → 要補送，否則卡住 |
| 4 | 列印 | 等 `04 03` 道次到 3，再等 `04 06` | `04 04 EE` 可恢復錯誤（例如色帶用完），排除後會自己繼續 |

## 訊框

```
type(1) p1(1) p2(1) p3(1) length(4, big-endian) payload(length)
```

沒有 magic，也沒有 checksum。RFCOMM 是位元組串流，接收端要自己切訊框。

## 影像

Baseline JPEG、640×1024 直式、4:4:4，補零到 1 KiB 的倍數。印表機不會旋轉影像；官方 App
會先把影像轉 180° 再送。

## 配對

- ESP32 的作法：用 `SEC_NONE` 連線，不要求驗證。Exp 013 和 Exp 016 的 log 裡都沒有配對或
  驗證事件。
- 如果印表機要求配對，SSP just works（NoInputNoOutput）就能通過，Exp 009 遇過一次。
- 還沒確認：ESP32 的 NVS 裡可能還留著 Exp 009 配對時存的金鑰 [UNVERIFIED]。要確認
  「完全不需配對」，得清掉 NVS 後再測一次。

## Apple 主機為什麼不行（Confirmed，Exp 020、020B）

- **看到的狀況**：macOS 開 SerialPort 可以連上，鑑權和加密也都完成，但印表機一個 byte 都不送，
  幾秒後就停止回應。
- **原因**：印表機看主機藍牙位址的 OUI。看到 Apple 的 OUI，就只在自己的 iAP2 服務上說話：
  Mac 連那個服務時，印表機每秒送一次 iAP2 detect。ESP32 把位址換成 Apple OUI 之後，也一樣
  被冷落；換成非 Apple 的新位址，就馬上收到 `64 00`。
- **怎麼做**：用非 Apple 的主機，例如 ESP32，而且**不要把主機位址設成 Apple OUI**。iPhone 只能
  透過官方 App（iAP2 + MFi）列印。詳見說明書第 9 節。
