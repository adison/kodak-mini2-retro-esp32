# P210R 藍牙流程摘要（一頁版）

> **摘要文件。** 權威規格是 [`../SPEC/zh-TW/`](../SPEC/zh-TW/README.md)（以英文 [`../SPEC/`](../SPEC/README.md) 為準）。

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

- **更正（Exp 021，Confirmed）：配對確實存在。** 第一次連線會用 SSP just works 自動配對，雙方存下
  金鑰；之後每次連線，印表機都用這把金鑰驗證，即使 ESP32 用 `SEC_NONE`。金鑰對不上時，SDP 會成功，
  但 RFCOMM 立刻失敗（`HCI_ERR_AUTH_FAILURE`，結果碼 5）。相機 App 會刪掉舊配對、重連一次，就會重新配對。
- 以下是更正前的紀錄：用 `SEC_NONE` 連線，不要求驗證。Exp 013 和 Exp 016 的 log 裡都沒有配對或
  驗證事件。
- 如果印表機要求配對，SSP just works（NoInputNoOutput）就能通過，Exp 009 遇過一次。
- 已確認（Exp 021）：NVS 裡確實存著金鑰，而且會被使用。改過主機位址的實驗（Exp 020B）可能讓金鑰失效。

## Apple 裝置：要走 iAP2，不能直接用 SPP（Confirmed，Exp 002、020、020B）

**iPhone 可以印**，官方 App 走的是 iAP2（Exp 002 就是這樣錄到的）。不行的是「從 Apple 裝置
直接用 SPP 送 PPVP」。

| 主機 | SPP（SerialPort） | iAP2（印表機的 iAP2 服務） |
|---|---|---|
| iPhone + 官方 App | 不使用 | **可以列印**（Exp 002） |
| Mac | 印表機不說話，連線逾時（Exp 003–008） | 印表機每秒送 detect；我們的工具還沒做完 iAP2 握手（Exp 020） |
| ESP32，非 Apple OUI | **可以列印**（Exp 013、016） | 沒測過 |
| ESP32，Apple OUI | 印表機不說話，連線逾時（Exp 020B） | 沒測過 |

- **原因**：印表機看主機藍牙位址的 OUI。只要是 Apple 的 OUI，SerialPort 就不回應，只在 iAP2 服務上
  說話。同一塊 ESP32 換成 Apple OUI 就被冷落，換成非 Apple 的新位址就馬上收到 `64 00`。
- **對 ESP32 的意思**：主機位址**不要**設成 Apple OUI。
- **自己寫 Apple 端程式的可能性**（都還沒驗證）：
  - iOS：要用 ExternalAccessory 框架，在 App 裡宣告 `com.prinics.ppvp3`。上架需要配件廠商授權；
    自己裝在手機上用，也許可行 [UNVERIFIED]。
  - macOS：沒有給藍牙配件用的 ExternalAccessory，得自己在 RFCOMM 上實作 iAP2 的主機端
    （detect、link sync、向印表機要 MFi 憑證、開 EA session）[INFERRED]。Exp 020 A2 只做到
    detect，印表機還沒進入 link sync。
- 詳見說明書第 9 節。
