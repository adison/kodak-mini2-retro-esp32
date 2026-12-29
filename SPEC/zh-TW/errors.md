# 錯誤

兩種失敗：**印表機回報**的錯誤（狀態訊框），以及主機偵測到的**連線失敗**（傳輸、協定、逾時）。

## 1. 印表機狀態錯誤

### 可恢復：`04 04 <code> <sub>`（無 body）

工作暫停。印表機維持連線、持續回應 keepalive，原因排除後自己繼續列印，**不需要重新傳輸**（CONFIRMED，EXP-002）。

| 錯誤碼（`p2`） | 意義（android-static `G1.java:19-50`） | 這台看過 | 標籤 |
|---:|---|---|---|
| 4 | 卡紙／紙張錯誤 | 否 | android-static |
| 20（0x14） | 更換墨水匣 | **是**（13 個訊框，EXP-002） | 錯誤碼 CONFIRMED；意義來自 android-static，與 iOS App 顯示的「請檢查墨水匣」一致 |
| 21 | 檢查相紙 | 否 | android-static |
| 22（0x16） | 插入墨水匣 | **是**（27 個訊框，EXP-002） | 錯誤碼 CONFIRMED；意義 android-static |
| 23 | 無法辨識紙匣 | 否 | android-static |
| 28 | 更換墨水匣 | 否 | android-static |
| 40 | 取出相片 | 否 | android-static |
| 41 | 電量低 | 否 | android-static |
| 42 | 溫度警告 | 否 | android-static |
| 44 | 模式錯誤 | 否 | android-static |
| 45 | 暖機中 | 否 | android-static |
| 46 | 溫度故障 | 否 | android-static |
| 47 | 低溫故障 | 否 | android-static |
| 20／22／28 且 `p3 = 2` | 取紙失敗 | 否（`p3` 是 0） | android-static |

以上意義是否適用於這版韌體是 INFERRED：只看過 20 和 22，都在更換色帶墨水匣時出現。參考實作有命名 4、20/28、21、22、
23、40、41、45（`print_job.c` 的 `print_error_name`）；其他錯誤碼顯示為數字。

### 致命：`04 05`

只有 android-static；從未觀察到。提議處理：停止工作並關閉；不要自動重送（相紙狀態未知）。

### 狀態 `p1` 2 與 8

android-static 把 2 叫做「busy」；8 UNKNOWN。從未觀察到。主機應忽略。

### 印表機送的 `65 01`

傳輸卡住約 110 秒後 OBSERVED 一次（EXP-013 第 1 次）。視為工作失敗。

## 2. 連線失敗（主機偵測）

| 失敗 | 表現 | 標籤／證據 | 建議處理 |
|---|---|---|---|
| 印表機關機／超出範圍 | Page Timeout（HCI 0x04）；SDP 失敗（`status=1`，沒有 channel） | CONFIRMED，EXP-009、EXP-018 | 「找不到印表機」；什麼都還沒送，可以安全重試或重新搜尋 |
| link key 過期 | SDP 成功、RFCOMM 被拒、`HCI_ERR_AUTH_FAILURE` | CONFIRMED，EXP-021 | 刪除配對、重連一次；仍被拒就回報「連線被拒」 |
| Apple OUI 主機 | RFCOMM 打不開，或打開了但沒資料 | CONFIRMED，EXP-020B | 設定錯誤；改用非 Apple 位址 |
| 開啟後沒有 hello | 沒資料 | 同上 | 逾時、關閉 |
| `05` 沒有 ACK | — | impl（10 秒） | 中止；印表機還沒開始，可以安全重試 |
| ACK 位元組不符 | ACK ≠ `01 05 01 00` | impl | 中止（審查 C1：可能太嚴格） |
| 無效拉取 | body 長度 ≠ 8、`len = 0`、範圍超出工作尾端 | impl | 中止；不送超出範圍的資料 |
| 傳輸中位元組遺失 | 印表機停止拉取；沒有錯誤；約 110 秒後 `65 01` | CONFIRMED，EXP-013 第 1 次 | 用重送部分寫入來預防；用拉取 watchdog 偵測（android-static 約 30 秒） |
| 接收訊框錯誤 | body 長度超過上限 | impl（`RX DESYNC`） | 中止並關閉（無法重新同步） |
| 接收溢位 | 位元組被丟棄 | impl（只記 log） | 應該中止；見審查 C4 |
| 工作中斷線 | RFCOMM 關閉事件 | impl | 中止。只要送過任何 `09` 就**不要自動重送**；相紙可能已經在用 |
| 工作逾時 | 360 秒沒有 `04 06` | impl | 中止 |

## 3. 重試規則（參考實作的行為，建議所有主機採用）

- 只在還沒送任何 PPVP 工作訊框時重試連線（page timeout、SDP 失敗、認證失敗）。
- `05` 被確認後絕不自動重試工作：第二次列印會用掉第二張相紙。
- 可恢復錯誤交給印表機處理：維持連線，等 `04 03` 或 `04 06`。
