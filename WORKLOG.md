# Work log: Kodak Mini 2 Retro (P210R) reverse engineering

This log keeps the path: what was tried, what was wrong, who did what, and how long it
took. `EVIDENCE_LOG.md` keeps the proven results. Write a new entry at each step:
`time (UTC) | who | step | result → decision`.

- Who: **A** = agent (Claude Code), **H** = human. "A→H" means the agent asked and the
  human acted.
- Source: the session transcript of 2026-12-28 (backup kept locally in
  `captures/chatlog/`, git-ignored), git history, experiment logs.
- Private data left out: full printer address (written `xx:xx:xx:xx:73:D3`), serial,
  device names, account names.

## Numbers (2026-12-28, one session)

| Item | Value |
|---|---|
| Wall time | 08:49 → 18:11 UTC (9 h 22 m), including a 3 h 54 m dinner break |
| Active time | about 5 h 30 m |
| Human messages | 94, most of them short ("download mode set", "blue on now") |
| Agent tool calls | 643 |
| Experiments | 000–018 (19 numbered; 015 had 5 rounds), plus an untested 019 |
| Commits | 8 |
| Board flashes | about 20; the human entered download mode by hand 15 times |
| Sheets used | 3 (iOS capture, first ESP32 replay, first camera photo) [INFERRED: the stalled Exp 013 run 1 did not use a sheet] |
| Host tests at the end | 54 |

## Phase 1 — Static analysis of the official app (08:49–09:15, 26 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 08:49 | H | "tick, describe what you will do" | A asked about Android, board, time zone |
| 08:52 | H | No Android phone; board is ESP-Mosaico (ESP32-S31); APK analysis OK | A corrected itself: S31 has BR/EDR Classic, not only the old ESP32 |
| 08:57 | A | Installed jadx/apkeep; Google Play download failed → APKPure | Checked the APK signing certificate, since APKPure does not verify it |
| 09:03 | A | Decompiled with jadx | Native Kotlin/Java app; two transports: SPP (UUID 1101) and custom BLE GATT |
| 09:04 | A | Found the printer model table | P210R = 640×1024, 2.1×3.4 in |
| 09:05 | A | Two subagents in parallel: SPP protocol, BLE + image pipeline | A spot-checked both reports against code lines |
| 09:14 | A | Wrote `PROTOCOL_NOTES.md`, Exp 000, `RUNBOOK.md` | Plan: capture the iOS app tonight |

Lesson: the app code gave the frame format (8-byte header, no checksum) before any radio
capture. A wrong early guess (BLE) was dropped later by evidence.

## Phase 2 — Capturing the iOS app (09:19–10:28, 69 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 09:19 | H | Asked: can the iPhone Simulator do the capture? | No: the Simulator has no Bluetooth. A real iPhone + PacketLogger is needed |
| 09:22 | H | Downloaded "Additional Tools for Xcode" | A verified the DMG and Apple's signature, installed PacketLogger |
| 09:26 | H | "There is no 'Bug Reporting' menu" | A's path was out of date; gave the current profile page |
| 10:02 | H | Installed the iOS Bluetooth logging profile (Apple ID: human only) | — |
| 10:03 | A | BLE scan from the Mac | 32 devices, none is the printer → printer is not BLE-advertising |
| 10:05 | H | "It is 73d3" | A did not understand; asked; H: the app shows "…73D3" |
| 10:07 | A | Read the PacketLogger window (GUI automation) | 0 packets: the trace was not recording |
| 10:10 | H | Restarted the iPhone | The profile needs a reboot. A opened "New iOS Trace": packets flow |
| 10:13 | A | Filtered the trace for 73D3 | Name "Kodak Instant - 73D3", Classic link, handle 0xB |
| 10:14 | A | GUI filtering too slow | Decision: save the trace and parse it offline |
| 10:18 | H | Printed the RGBW test image from the iOS app | Error "check cartridge"; H replaced the ribbon; second print OK |
| 10:22 | H | Saved `ios-print-001.pklg` | — |
| 10:23 | A | Wrote `pklg_extract.py` (L2CAP, RFCOMM) | 9974 records |
| 10:24 | A | Wrote `iap2_parse.py` | iOS uses iAP2; EA protocol `com.prinics.ppvp3`; printer is P210R firmware 1.02.0 |
| 10:24 | A | Wrote `ppvp_frames.py` with the 8-byte header from Phase 1 | Frames parse; the printer adds one `00` after each EA session id |
| 10:26 | A | Rebuilt the printed JPEG from the trace | Byte-exact; 640×1024 baseline JPEG, sent turned 180° |
| 10:28 | A | Notes, tests, memory | H left for dinner |

Lesson: two independent sources (decompiled code, radio capture) agreed on the frame
format. That turned a guess into a fact.

## Phase 3 — Talking to the printer from the Mac (14:23–15:05, 42 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 14:23 | H | "commit" | First commit `7d226d1` (after a scan for private data) |
| 14:31 | A | Exp 003: listen-only SPP from macOS (IOBluetooth) | 0 bytes; the RFCOMM channel alternates 1 ↔ 2 → always read SDP |
| 14:38 | A | Exp 004: one keepalive `03` | No reply |
| 14:42 | A | Exp 005: iAP2 detect `FF 55 02 00 EE 10`; three keepalives | No reply; link dropped |
| 14:44 | A | PacketLogger CLI needs root | Used the GUI "New macOS Trace" instead |
| 14:48 | A | Exp 006: Mac HCI capture | Empty: macOS needs its own logging profile |
| 14:54 | H | Installed the macOS profile | Exp 007: capture works |
| 14:55 | A | Read the HCI trace | Link, encryption and RFCOMM all OK; the printer sends no data, then goes silent (Connection Timeout) |
| 14:58 | H | "No. The app has to find and connect; a blue LED lights when connecting" | Gave the blue LED as a session sign. A retested with timestamps |
| 15:03 | H | Rebooted the printer | Exp 008: same result → not a stuck state |
| 15:04 | A | Printer chip is CSR; ESP-IDF has an SPP example for S31 | Decision: use the ESP32 as a non-Apple host |

Dead end: 4 experiments on the Mac. [INFERRED] The printer treats an Apple host as an
iAP2 accessory host and ignores plain SPP. The HCI capture was what made this clear: no
data came over the air, so the receiver code was not at fault.

## Phase 4 — ESP32-S31 handshake (15:09–16:03, 54 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 15:09 | A | Probe firmware from the `bt_spp_initiator` example | Builds with no warnings |
| 15:14 | H | "Back up, then flash; board connected" | The Mac saw no USB device |
| 15:16 | A→H | Download mode by hand; 16 MB flash backup (307 s) | Backup kept outside the repo |
| 15:23 | A | USB is OTG; logs went to UART | H: "wait, I will set download mode". A asked; H chose a TinyUSB CDC console |
| 15:28 | A | Flashed; CDC port appears | S31 Classic BT starts (BREDR, SPP init OK) |
| 15:31 | A | **Exp 009** listen-only | **The printer sends raw PPVP `64 00` (hello) to the ESP32**: no iAP2, no MFi |
| 15:33 | A | Exp 010: answer hello with `64 01` | Printer sends info (firmware, battery, model 0x34); H: "blue LED on" |
| 15:40 | A | Exp 011 run 1 | Page Timeout: the printer had powered itself off while waiting |
| 15:44 | H | "There is no RESET on the Mosaico, only BOOT and POWER" | A had asked for RESET several times; two logs were empty; corrected |
| 15:47 | A | Exp 011: info reply + keepalives | Handshake OK, but H saw no blue LED → A withdrew "blue LED = session" |
| 15:48 | H | "Add a check signal on the screen that shows the LED you expect" | A built screen output (CO5300 AMOLED, 5×7 font) |
| 15:59 | A | **Exp 012**: 3 phases × 10 s with colored screens | H: LED turns ON in phase B (after hello reply), OFF at close |

Lesson: a human eye on an LED plus a screen showing the expected state gave a clean
yes/no for each phase. The human's idea fixed an inference that was too strong.

## Phase 5 — Printing from the ESP32 (16:03–16:18, 15 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 16:03 | H | "commit, then implement print replay" | A embedded the iOS job and built the 05/07/08/09 flow |
| 16:07 | A | Status line written in Simplified Chinese | Rule broken (should be Traditional Chinese); not caught at the time |
| 16:10 | A | **Exp 013 run 1** | Stalled after the first 32 KB pull. Cause: RFCOMM accepted only part of some writes, and the rest was dropped |
| 16:11 | A | `spp_tx.c`: re-send partial writes; one mutex per frame | Logger also fixed to survive a board power-off |
| 16:13 | A | **Exp 013 run 2** | **Printed.** Passes Y/M/C/overcoat; done after ~75 s |
| 16:17 | H | "White on top, black blocks on the right" | Printer does not rotate; the iOS app turns the image 180° |
| 16:18 | H | "Colors normal, no stripes. Commit" | `012f43d` |

## Phase 6 — Camera printer app (16:19–17:56, 97 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 16:19 | H | "Take a photo with the camera, show it, decide whether to print" | A said "no onboard camera" (from factory firmware text) |
| 16:23 | H | Showed the SC101IOT camera module; connect only at print time; use touch | A planned the app |
| 16:28 | H | "First write the Bluetooth guide; compare files without printing" | `P210R_BLUETOOTH_GUIDE.md` (ZH-TW) |
| 16:32 | A | `jpeg_compare.py` | Hand-typed Huffman tables were wrong → copied from ESP-IDF |
| 16:35 | A | Exp 014a: S31 hardware JPEG vs iOS JPEG | Same Huffman tables, same layout after `jpeg_normalize` |
| 16:37 | A | Shared component `p210r_spp`, BSP submodule, camera app | 35 tests pass |
| 16:49 | H | "in zhtw" | A had written English replies again |
| 16:51 | H | Flashed; camera in the left slot | Preview + touch work |
| 16:52 | H | "Rainbow stripes on the left half" | A: DVP byte-phase slips; wrote `uyvy_check` (host-tested) |
| 16:59 | H | "in zhtw, why do you forget?" | A: not a context limit; its own lapse |
| 17:11 | H | "Stills are clean; preview stripes ~1/10 screen; mirrored" | Short slip bands → reject at ≥ 2 bad rows; mirror off |
| 17:16 | H | "Stripes at the far left" | Sampling skipped the last rows → check the whole frame |
| 17:19 | H | "Still there, when the scene gets dark fast" | Flat dark rows were skipped → added a brightness-level test |
| 17:22 | H | "Stripes gone, no stutter" | About 11% of frames are dropped; root cause still open |
| 17:27 | H | **Exp 016**: first camera photo printed, colors normal | 176 KB JPEG at quality 85, random token: accepted |
| 17:29 | H | "Upside down" | A removed the 180° turn (wrong) |
| 17:38 | H | "Preview is upside down too" | A added a vertical flip (wrong again) → PPA rotation 90° instead of 270° |
| 17:42 | H | "Orientation correct, AI key works, but no confirm button" | One tap counted twice (touch bounce) |
| 17:47 | H | "CONFIRM bottom-right, CANCEL bottom-left" | `tap_filter` (host-tested) + new layout |
| 17:55 | H | "Confirm screen and AI key OK. Commit" | `d3a6107` |

Lesson: each human report ("1/10 of the screen", "far left", "when it gets dark")
pointed at one blind spot in the detector. The agent could not see the screen.

## Phase 7 — Printer search (17:57–18:11, 14 min)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 17:57 | H | "What is the connection logic? Is pairing needed?" | No pairing events in the Exp 013/016 logs; address was fixed at build time |
| 17:59 | H | "Pick on screen; if only one, don't ask" | A asked 3 questions; H took the recommended answers |
| 18:06 | A | Inquiry for "Kodak Instant*", NVS storage, list screen | 54 tests pass; flashed |
| 18:09 | A | Logger attached to the stale download port | Empty log; A's mistake |
| 18:10 | A | Log on the right port | Camera gives no frames (DQBUF timeouts); cause unknown |
| 18:10 | H | "Stop; continue tomorrow; commit" | `75b0d84`, not yet tested on hardware |

## Phase 8 — Docs, then why Apple hosts get silence (2026-12-29, 01:32–02:27 UTC)

| Time | Who | Step | Result → decision |
|---|---|---|---|
| 01:32 | H | Recorded to-dos #1–#6 | `TODO.md` |
| 01:41 | H | "backup chat log"; 01:43 "do #6 and #1" | Transcript backed up; WORKLOG, article, flow summary written |
| 01:55 | H | Article: add "learn from this" for beginners; explain every term | Section added; `GLOSSARY_zh-TW.md` |
| 02:02 | H | "Explain iAP2 vs SPP; guess why the printer goes quiet" | A: best guess "the printer spots an Apple host and turns SPP off"; proposed tests A–E |
| 02:06 | H | "If I power on the printer now, can you run the tests?" | A added `--service iap2` to `spp_listen.py` (1 new test) |
| 02:07 | A | **Exp 020 A**: Mac on the printer's iAP2 record (RFCOMM 15), listen-only | Printer sends iAP2 detect once a second, link stays up → it speaks iAP2 to the Mac |
| 02:08 | A | Exp 020 A2: Mac answers one detect | No link sync; reason unknown (no HCI capture) |
| 02:11 | H→A | "ESP32 is ready"; probe option `P210R_HOST_BDADDR` (`esp_iface_mac_addr_set`) | Built a listen-only probe with the Mac's Apple OUI |
| 02:15 | A | Flashed (board was in download mode); **Exp 020B** | Pairing OK, RFCOMM never opens, link times out: same as the Mac |
| 02:16 | A | Needed a control: a new address with a non-Apple OUI | Built and waited for download mode |
| 02:21 | H→A | Download mode again. First flash broke off (USB dropped); second flash OK, but the logger got a wrong port (`nullglob` bug in A's script) | A attached the logger by hand; no data lost |
| 02:25 | A | **Control** (Espressif OUI, also new) | `64 00` 3 ms after open → the trigger is the OUI, not "new address" |
| 02:33 | H | "Can the module go in the right slot?" | A read the BSP: Interaction works on both slots, the camera only on the left |
| 02:45 | H | Module on the right slot: "no reaction; add an LED blink at startup" | A copied the BSP demo to the scratchpad, added a startup blink and a USB log |
| 02:56 | A | Log | Right slot never detected; only the camera on the left |
| 03:05 | H→A | Power-off, re-seat, download mode; A added an I2C scan | 0x50 and 0x51 answer; right slot = Interaction (0x16), touch buttons, 6 LEDs |
| 03:08 | H | "LEDs blink, buttons and PIR work" | Interaction module verified |

Lesson: one change at a time, plus a control that differs only in that change. Two
runs answered a question that four Mac experiments could not.

## Agent mistakes (for the next project)

| Mistake | Found by | Cost |
|---|---|---|
| "Only the original ESP32 has Classic BT" (out of date) | Agent, on search | Minutes |
| Out-of-date "Bug Reporting" menu path | Human | One round trip |
| Asked for a RESET button the board does not have | Human | Two empty runs |
| "Blue LED = session" stated too strongly | Human observation | Redesign as Exp 012 |
| "No onboard camera" | Human (photo of the module) | One round trip |
| Hand-typed Huffman tables | Agent's own self-check | Minutes |
| Two wrong orientation fixes | Human, looking at the screen | Two flashes |
| Replies in English, once in Simplified Chinese | Human (twice) | Trust |
| Logger grabbed the stale download port | Agent, reading the empty log | One test lost |
| `nullglob` in a watcher script turned `ls /dev/cu.usbmodem*` into `ls` of the build folder | Agent, reading the traceback | One retry |

## What only the human could do

- Physical actions: power the printer, replace the ribbon, enter download mode, swap
  the camera slot, restart the iPhone.
- Senses: blue LED, stripes on the screen, print orientation and color.
- Accounts: Apple ID downloads and logging profiles.
- Judgment: which features to build, button placement, when to stop, every sheet used.
- Hints that changed direction: "blue light when connecting", "I have a camera module",
  "show the expected LED on the screen".
