# Kodak Mini 2 Retro（P210R）藍牙連線與列印說明書

> **摘要文件。** 權威規格是 [`SPEC/zh-TW/`](SPEC/zh-TW/README.md)（以英文 [`SPEC/`](SPEC/README.md) 為準）。
> 本文件與 SPEC 不一致時以 SPEC 為準；可信度標籤的新定義見 SPEC README。

本文件說明如何從非 Apple 主機（已用 ESP32-S31 驗證）經 Bluetooth Classic SPP 連線 P210R 並列印一張照片。
內容依據實測（Exp 009–013）與官方 App 的封包紀錄（Exp 002）；細節與出處見 `PROTOCOL_NOTES.md`、`EVIDENCE_LOG.md`。

可信度標記：**Confirmed** = 實機位元組紀錄驗證；**Likely** = 單次觀察；[INFERRED] = 推論；[UNVERIFIED] = 未驗證。

## 1. 安全規則（先讀）

| 規則 | 原因 |
|---|---|
| 只使用自己的印表機 | README 規定 |
| **絕不送 `0x10` / `0x12`** | 韌體更新指令，可能使印表機無法使用 |
| 只送本文件列出的訊框 | 其他指令的效果未知 |
| 不要把印表機完整 BD_ADDR / 序號寫進要分享的檔案 | 隱私；文件中寫成 `xx:xx:xx:xx:73:D3` |

## 2. 連線條件

| 項目 | 值 | 可信度 |
|---|---|---|
| 無線電 | Bluetooth Classic（BR/EDR），**不是 BLE** | Confirmed |
| 服務 | SDP 名稱 `SerialPort`，UUID `0x1101` | Confirmed |
| RFCOMM channel | **不固定**（看過 1 和 2，連線之間會變）→ 每次都要先查 SDP | Confirmed |
| 配對 | SSP just works；主機 IO capability = NoInputNoOutput 即可。之後每次連線都用存下的金鑰驗證；金鑰失效時 SDP 成功但 RFCOMM 立刻失敗（結果碼 5 = `HCI_ERR_AUTH_FAILURE`），刪掉配對重連即可（Exp 021） | Confirmed |
| RFCOMM 安全等級 | 主機可用 `ESP_SPP_SEC_NONE`，但**印表機仍會用存下的金鑰認證並加密連線**（Exp 007、021）；所以要能處理金鑰失效（見上一列） | Confirmed |
| 主機角色 | Master / initiator | Confirmed |
| Apple 主機 | **iPhone 官方 App 走 iAP2，可以列印。** 不能直接用 SPP：印表機看**主機位址的 OUI**，Apple OUI → 只在 iAP2 服務（UUID `00000000-deca-fade-…`）上說話，SerialPort 不回應並逾時斷線。ESP32 換成 Apple OUI 也一樣（Exp 020B）。**主機位址不可用 Apple OUI** | Confirmed（Exp 020、020B） |
| 印表機自動關機 | 閒置數分鐘後關機；呼叫會得到 HCI Page Timeout（0x04） | Confirmed |

## 3. 訊框格式（雙向相同）

```
off 0   1 B  type
off 1   1 B  p1
off 2   1 B  p2
off 3   1 B  p3   （主機送出時通常 0）
off 4   4 B  payload 長度，uint32 big-endian
off 8   N B  payload
```

- 沒有 magic、checksum、CRC。
- RFCOMM 是位元組串流：**接收端必須自行重組**（一個封包可能含多個訊框，或一個訊框被拆開）。

## 4. 連線流程（Confirmed，Exp 009–012）

| 步驟 | 方向 | 訊框（hex） | 說明 |
|---|---|---|---|
| 1 | — | — | SDP 查 `SerialPort` 的 channel → RFCOMM 連線 |
| 2 | ← | `64 00 00 00 00 00 00 00` | 印表機 hello，通道開啟後約 1 ms 送出 |
| 3 | → | `64 01 00 00 00 00 00 00` | 主機回 hello。印表機會等至少 10 s 不斷線 |
| 4 | ← | `02 06 04 34` + 32 B | info：韌體 6.4、type id 0x34 = 52（P210R）；body[1..2] = 電量原始值 BE |
| 5 | → | `02 01 03 00 00 00 00 00` | 回 info（iOS App 的值）。**每收到一個 info 都回一次** |
| 6 | ← | `04 01 BB BB 00 00 00 01` + 1 B | 狀態「待命」；BB BB = 電量原始值；1 B 約 0x0E–0x0F 閒置、0x25–0x27 剛印完 [INFERRED 為溫度] |

- 藍燈：回完 hello（步驟 3）後亮起，連線關閉時熄滅。可信度 Likely（Exp 012）。
- 印表機**只在收到 hello 回覆後**才送 info。

### 待命 keepalive

| 方向 | 訊框 | 說明 |
|---|---|---|
| → | `03 00 00 00 00 00 00 00` | 每 3–5 s 一次 |
| ← | `04 01 BB BB 00 00 00 01` + 1 B | 10–60 ms 內回覆 |

## 5. 列印流程（Confirmed，Exp 013，一次成功列印）

| 步驟 | 方向 | 訊框 | 說明 |
|---|---|---|---|
| 1 | ← | `04 01 …` | 必須先處於待命 |
| 2 | → | `05 01 00 00 00 00 00 08` + `LL LL LL LL TT TT TT TT` | 開始列印：p1 = 張數 1；body = 影像長度 BE + job token |
| 3 | ← | `01 05 01 00 00 00 00 00` | ACK。內容不符就中止 |
| 4 | → | `07 00 00 00 00 00 00 00` | 開始傳輸 |
| 5 | ← | `08 00 00 00 00 00 00 08` + `OFF(4) LEN(4)` | 印表機**拉資料**：offset、長度（BE） |
| 6 | → | `09 p1 p2 00 LEN(4)` + `image[OFF : OFF+LEN]` | p1/p2 回填請求的 p1/p2 |
| 7 | — | — | 重複 5–6 直到整張送完 |
| 8 | ← | `04 03 01 01` + 8 B | 列印中：body[7] = FF/05/06 準備，0 Y、1 M、2 C、3 保護層（每道約 15 s） |
| 9 | ← | `04 06 00 00 …` | 完成（傳完後約 75 s） |
| 10 | — | — | 主機可關閉連線 |

重要細節：

- **每段長度由印表機決定**：ESP32 收到 0x8000 + 0x1000，iOS 收到 0x7800 + 0x1800。不可寫死。
- 第一段還沒送完，第二個 `08` 請求就可能到達 → 依序處理即可。
- job token：iOS 用 `0732e48e`；Android 用亂數。重開機後 info 中的「上一張 token」為 0。
- 傳輸卡住約 110 s 後，印表機會送 `65 01 00 00 …` 放棄這張 [INFERRED]。

### 狀態與錯誤碼

| 狀態 `04 p1` | 意義 |
|---|---|
| `04 01` | 待命 |
| `04 03` | 列印中（body[7] = 道次） |
| `04 04 EE` | 可恢復錯誤，EE = 錯誤碼（見下表）；排除後**不需重傳**即繼續列印 |
| `04 05` | 致命錯誤 |
| `04 06` | 完成 |

| 錯誤碼 | 意義 |
|---|---|
| 4 | 卡紙 / 紙張錯誤 |
| 20、28 | 更換墨水匣（實測：色帶用完） |
| 21 | 檢查相紙 |
| 22 | 放入墨水匣 |
| 23 | 無法辨識紙匣 |
| 40 | 取出照片 |
| 41 | 電量不足 |
| 45 | 暖機中 |

## 6. 影像格式

| 項目 | 需求 | 可信度 |
|---|---|---|
| 編碼 | Baseline JPEG（SOF0）、JFIF、無 ICC / EXIF | Confirmed（官方檔可印） |
| 尺寸 | 640 × 1024 直式 | Confirmed |
| 色度取樣 | 4:4:4 | Confirmed（官方檔）；其他取樣未驗證 |
| 品質 | 官方約 97（量化表最大值 7）；品質 85 的量化表與官方不同，也能印 | Confirmed（官方檔、Exp 016） |
| 方向 | **印表機不旋轉**：JPEG 第一列印在最先出紙的一端。官方 App 先轉 180° | Confirmed（Exp 013 目視） |
| 長度 | 補零到 1 KiB 的倍數；`05` 中的長度 = 補零後長度 | Confirmed（官方檔） |
| 非官方編碼器的 JPEG | S31 硬體編碼器輸出，經 `jpeg_normalize()` 改成官方檔頭排列（一個 DQT、一個 DHT、無 COM）後，可正常列印，顏色正常（Exp 016）；未經改寫的原始輸出沒有測過 | Confirmed（Exp 016） |
| 檔案大小 | 176 KB（官方檔的 4.8 倍）可以印，印表機仍每次拉 0x8000，最後一次拉較短；上限不明 | Confirmed（176 KB）；上限 Unknown |
| Job token | `05` 主體後 4 bytes。用隨機值也可以印，不需要用官方的值 | Confirmed（Exp 016） |

## 7. 實作陷阱（踩過的坑）

| 現象 | 原因 | 解法 |
|---|---|---|
| 傳到一半印表機不再回應，keepalive 也沒反應 | 藍牙壅塞時 RFCOMM 只收下部分資料，其餘被丟棄；印表機把後續 keepalive 當影像資料吃掉 | 每次寫入檢查「實際寫入長度」，未寫入部分等壅塞解除後重送（`spp_tx.c`） |
| keepalive 插進影像資料中 | 多個 task 同時寫入 | 整個訊框（含 payload）在同一把 mutex 下寫完 |
| 在 SPP callback 裡傳大資料卡死 | 等待的寫入事件由同一個 callback 執行緒送出 | 傳輸放在獨立 task |
| 連不上 | 印表機已自動關機（Page Timeout） | 重新開機印表機後再試 |
| macOS 連得上但沒資料 | 印表機看到 Apple OUI，就只走 iAP2（需要 MFi 認證） | 改用非 Apple 主機（ESP32）；ESP32 不要改成 Apple OUI 的位址 |
| channel 寫死就失敗 | SPP channel 每次可能不同 | 每次先查 SDP |

## 8. 參考實作（ESP32-S31）

| 檔案 | 作用 |
|---|---|
| `firmware/components/p210r_spp/spp_tx.c` | 序列化寫入、分段、壅塞與部分寫入重送 |
| `firmware/components/p210r_spp/print_job.c` | 接收重組、握手與列印狀態機；`print_set_job()` 收任意 JPEG 與 token，`print_set_status_cb()` 回報進度 |
| `firmware/components/p210r_spp/jpeg_normalize.c` | 把 JPEG 檔頭改寫成 iOS 的排列（一個 DQT、一個 DHT、無 COM），再補零到 1 KiB 倍數 |
| `firmware/p210r-camera/main/bt_link.c` | 列印時才啟動：Bluedroid、SDP、SPP 連線、列印、斷線 |
| `firmware/esp32s31-spp-probe/main/main.c` | 實驗用 probe：Bluedroid 初始化、SDP、SPP 連線、事件 log |
| `tools/esp32_serial_log.py` | 在 Mac 端記錄 USB CDC log，輸出 `.log/.bin/.json` |

建置與燒錄步驟：probe 見 `RUNBOOK.md` D-4，相機印表機見 `firmware/p210r-camera/README.md`。

## 9. iAP2 與 SPP 的差別（Exp 002、020、020B）

兩條路裡面的 PPVP 訊框完全相同，差別在外面多包幾層，以及印表機怎麼選路。

```
SPP（非 Apple 主機）：RFCOMM 資料 = [PPVP 標頭 8 B][payload]
iAP2（Apple 主機）： RFCOMM 資料 = [FF 5A][長度 2][控制][seq][ack][session][標頭校驗]
                                    [payload…][payload 校驗]
  session 10（控制）：[40 40][長度 2][訊息 ID 2][參數…]
  session 11（EA）  ：[EA session id 2][00，只有印表機送的有][PPVP 標頭 8][payload]
```

| 項目 | SPP | iAP2 |
|---|---|---|
| 服務 | SerialPort（UUID 0x1101） | iAP2 紀錄（UUID `00000000-deca-fade-deca-deafdecacaff`） |
| 誰先開口 | 印表機送 PPVP `64 00` | 印表機每秒送 iAP2 detect `FF 55 02 00 EE 10` |
| 傳 PPVP 前 | 沒有其他步驟 | detect → link sync → MFi 認證 → 身分識別 → 開 EA session（`com.prinics.ppvp3`） |
| 每個封包的額外開銷 | 0 | 9 B 標頭 + 1 B 校驗 + 2 B EA id |
| 需要 MFi | 不需要 | 需要（印表機提供憑證並簽名） |

**印表機怎麼選路：** 看主機藍牙位址的 OUI。

| 主機 | OUI | SerialPort 上 | iAP2 紀錄上 |
|---|---|---|---|
| ESP32 原廠位址 | Espressif | 送 `64 00` | 沒測過 |
| ESP32 新位址（對照組） | Espressif `24:0A:C4` | 送 `64 00` | 沒測過 |
| ESP32 新位址（020B） | Apple `70:8C:F2` | RFCOMM 沒打開，約 20 s 後逾時 | 沒測過 |
| Mac | Apple | 0 byte，逾時斷線 | 每秒送 detect，連線不斷 |

- Mac 在 iAP2 紀錄上回送一次 detect，印表機**沒有**進到 link sync，原因不明（Exp 020 A2）。
- 還沒測：裝置類別（Class of Device）和 Device ID 會不會也有影響；印表機是比對 OUI 清單還是用別的規則。
