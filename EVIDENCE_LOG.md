# Evidence Log

Use one section per experiment. Preserve original capture files.

## Earlier experiments

- Experiments 000–008 are in `EVIDENCE_LOG_part1.md`: 000 APK static analysis, 001 BLE baseline, 002 iOS print capture, 003–006 macOS SPP listen/probes, 007 Mac HCI control, 008 power-cycle retest.
- Experiments 009–018 are in `EVIDENCE_LOG_part2.md`: 009–012 ESP32-S31 handshake and LED check, 013 print replay, 014a JPEG comparison, 015 camera DVP slips, 016 first camera print, 017–018 orientation, AI key and confirm screen.
- Experiment 019 (printer search in the camera app) is built and flashed but not run; see `WORKLOG.md`.
  - Correction (2026-12-29): the search build did run; its first run failed on a stale link key and is
    recorded as Experiment 021. No separate record 019 exists.

## Experiment 020 — The printer's iAP2 channel from macOS

- Date/time: 2026-12-29T02:07:32Z (run A) and 02:08:16Z (run A2), UTC.
- Question: towards an Apple host, the printer is silent on the Serial Port channel (Exp 003–008). Does it speak on its iAP2 record instead?
- Host: the Mac (IOBluetooth), `tools/spp_listen.py --sdp --service iap2` (new option: take the channel from the iAP2 SDP record). Printer on; no sheet used.
- SDP (both runs): Serial Port on RFCOMM 1; iAP2 record `00000000-deca-fade-deca-deafdecacaff` on RFCOMM 15.
- Run A (listen-only, 20 s): the channel opened, and the printer sent the iAP2 detect `FF 55 02 00 EE 10` about once a second, 20 times (first at 0.08 s, 120 B in all). The link stayed up for the whole 20 s; no Connection Timeout.
- Run A2 (15 s): the Mac sent one iAP2 detect `FF 55 02 00 EE 10` at 0.52 s (the same frame the iPhone sent in Exp 002; write status `0x0`). The printer did not move on to link sync: it kept sending detect once a second (15 times, 90 B).
  - In Exp 002 the printer sent its link SYN 68 ms after the iPhone's detect. Why it did not here is Unknown. No HCI capture was running, so it is not known whether the Mac's detect went over the air [UNVERIFIED].
- Files: `captures/bluetooth/spp-listen-20261229T020732Z.{bin,json}` (sha256 `0472367937b0e7a631b2eaddec952b7dbf84fb0390eedf78b7cbba061bff0f99`), `spp-listen-20261229T020816Z.{bin,json}` (sha256 `6044214858ebd4cf6bb1ce8696beda91e4e4af91ae3de84c973027db82efc6bc`).
- Interpretation:
  - Towards the Mac, the printer acts as an iAP2 accessory on its iAP2 channel and speaks first there, as it did with the iPhone. On the Serial Port channel it stays silent and the link drops (Exp 003–008).
  - The ESP32 gets raw PPVP on the Serial Port channel (Exp 009). So the printer tells hosts apart. Possible signals: the Apple OUI in the address, the Class of Device, or an Apple Device ID record [GUESS]. Not tested yet.
- Confidence: Confirmed (iAP2 detect from the printer to the Mac on the iAP2 channel, two runs); Unknown (why link sync did not start; what marks a host as Apple).
- Next: B (below). Still open: C (laptop Class of Device), D (Apple Device ID record), E (ESP32 on the iAP2 channel), A2 again with a Mac HCI capture running.

## Experiment 020B — ESP32 with an Apple OUI address (listen-only)

- Date/time: 2026-12-29T02:15:30Z (B) and 02:24:57Z (control), UTC. Printer on; nothing sent; no sheet used.
- Firmware: `firmware/esp32s31-spp-probe`, new option `P210R_HOST_BDADDR` (set with `esp_iface_mac_addr_set(ESP_MAC_BT)` before the controller starts; the S31 controller reads its address with `esp_read_mac(ESP_MAC_BT)`). Overlays `sdkconfig.exp020b` and `sdkconfig.exp020b-ctrl`; hello/info/keepalive/print all off.
- Both addresses were new to the printer (never paired). Only the OUI differs:

  | Run | Host OUI | SDP | Pairing | RFCOMM open | Printer sent | End |
  |---|---|---|---|---|---|---|
  | B | `70:8C:F2` (Apple; the Mac's OUI) | scn 1 SerialPort | `AUTH stat=0` | **never** | 0 B | supervision timeout after ~20 s, `ACL_DOWN reason=0x108` (Connection Timeout), `open_failed` |
  | Control | `24:0A:C4` (Espressif) | scn 1 SerialPort | `AUTH stat=0` | yes, 230 ms after AUTH | `64 00 00 00 00 00 00 00` 3 ms after open | host closed at 20 s, `finished` |

- Logs: `captures/esp32/esp32-probe-20261229T021530Z.log` (B, sha256 `6af02f32dc0bb668f761a6a9898aef6e9c94a1f68d6ca721181c22049fc9c5fa`), `esp32-probe-20261229T022457Z.log` (control, sha256 `c2942e328a0b835a3943b825ac1693df94da18cb1088566d562d47dc764171a4`).
- Interpretation:
  - With an Apple OUI, the ESP32 gets the same treatment as the Mac: pairing works, then the printer stops answering and the link times out. With a non-Apple new address it gets the hello at once.
  - So the printer picks its mode from the host address OUI. A brand-new address is not the cause (the control was new too).
  - Difference from the Mac: here RFCOMM never opened; on the Mac it opened and then went quiet. The printer is silent towards both.
- Confidence: Confirmed for this unit (one run each, clear contrast). Unknown: whether the printer has a list of Apple OUIs or another rule; whether Class of Device or Device ID would also trigger it (C, D).
- Practical rule: a host must not use an Apple OUI. Never set `P210R_HOST_BDADDR` to an Apple address in normal builds.

## Experiment 021 — Stale link key after Exp 020B; bond removal and re-pairing

- Date/time: 2026-12-29T03:59Z (failure) and 04:05Z (fix), UTC. Camera app from `main` (printer search,
  commit 2588fdf onward), then the same app with the re-pair fix. Printer on; user approved one print.
- Failure (`esp32-probe-20261229T035818Z.log`): saved printer → SDP answered (scn 1) → RFCOMM failed
  33 ms later with `PORT_StartCnf failed result:5`, remote close. The app treated it as "not reachable",
  searched, **found** `Kodak Instant - 73D3`, and failed the same way. The screen said the printer was
  not found, but the search worked.
- Cause: result 5 is `HCI_ERR_AUTH_FAILURE`. Bluedroid `l2c_csm.c` passes it to RFCOMM on
  `L2CEVT_SEC_COMP_NEG` (security failed). The printer authenticates the link even though the ESP32
  connects with `ESP_SPP_SEC_NONE`, and the stored link key no longer matched. Likely trigger: Exp 020B
  paired the printer with two other host addresses from the probe firmware, which shares the NVS
  partition with the camera app [INFERRED: which side lost the key is not known].
- Fix (`bt_link.c`): SDP answered but no RFCOMM open → remove the bond (`esp_bt_gap_remove_bond_device`)
  → wait 1.5 s → retry once. New result `BT_PRINT_REFUSED` when that also fails (no search then).
- Result (`esp32-probe-20261229T040532Z.log`): refused → `BOND remove: ESP_OK` → SDP → `AUTH stat=0`
  (pairing again) → `OPEN` → 112640-byte job sent → print done. User: "print done, colors ok", orientation correct. First print after the orientation fix (d3a6107 / b5e6250): confirmed upright.
- Confidence: Confirmed (code path and log match the prediction).
- Lessons:
  - Pairing does happen: the first link pairs (SSP, auto-accepted) and later links authenticate with
    the stored key. "No pairing needed" was wrong; it only looked that way because the key was reused.
  - A link failure right after a good SDP answer means "in range but refused", not "not found".
  - Experiments that change the host address can break the saved bond of the normal app.
  - The search itself only needed a listen-only check (inquiry + connect), not a print.

## Experiment 022 — DVP byte-phase slips: PCLK edge and delay sweep

- Date/time: 2026-12-30T10:07Z–10:13Z (sweep) and 10:24Z–10:26Z (check), UTC. Camera app
  `firmware/p210r-camera` with `pclk_tune.c` / `pclk_sweep.c`; no print, the printer was not contacted.
- Method: one build cycles 8 receive settings (PCLK input edge × SC101IOT 0x3640 delay step 0–3), with
  150 counted frames per setting per round, 3 rounds, odd rounds in reverse order, and 3 frames skipped
  after each switch. Frames are judged by `uyvy_check` (Exp 015). PCLK edge: GPIO-matrix inversion of
  `CAM_PCLK_PAD_IN_IDX` on GPIO 17.
- Sweep (log `esp32-probe-20261230T100741Z.log`, SHA-256 prefix `21714775d3765e1d`):

  | PCLK edge | Frames | Slips | Rate |
  |---|---|---|---|
  | normal (delay 0–3 combined) | 1800 | 318 (+3 whole-frame swaps) | 17.7% |
  | inverted (delay 0–3 combined) | 1800 | 0 | 0% |

  - Every round matched: normal 23–31 slips per 150 frames, inverted 0. After the sweep the build went
    back to normal and the slips came back (about 17%).
  - The delay knob did nothing: every write to 0x3640 read back `0x00`, so delays 1–3 were really
    delay 0. The BSP patch writes the same register, and it may never have taken effect either
    [INFERRED]. Cause unknown (address or page?) [UNKNOWN]; no SC101IOT datasheet available.
  - Slip start rows were early this time (mean row 44; Exp 015b had none before row 144). This was the
    same before, during and after the sweep, so the sweep did not cause it. Cause unknown.
- Check with inverted PCLK as the build default (log `esp32-probe-20261230T102439Z.log`, SHA-256
  prefix `289b3e1b89039e69`; the user stopped it after about 100 s): 9 bad frames in 1329 (0.7%). The
  first 650 frames had none. The user was moving the camera (bright, dark, lens covered) during the run.
  The logger opened after boot, so the `PCLK apply` line is not in this log [INFERRED from the rate:
  the inverted edge was active]. User check: "很完美" (looks perfect).
- Reading [INFERRED]: the normal edge samples too close to the sensor's data transitions (PCLK 37.5 MHz;
  the driver's own table marks 720p at 20 MHz XCLK as "warning"). The inverted edge samples mid-bit.
  The remaining 0.7% has not been explained; `uyvy_check` stays on to drop those frames.
- Not tried: lower PCLK (needs an undocumented PLL register or another oscillator), drive strength
  (no datasheet), scope and series resistor (no instrument).
- Confidence: Confirmed (normal vs inverted rate, 3 interleaved rounds); Inferred (mechanism).
- Change: `CONFIG_P210R_CAM_PCLK_INVERT` now defaults to `y`; `CONFIG_P210R_CAM_PCLK_SWEEP` (off) keeps
  the sweep available.

