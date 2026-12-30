# Evidence index

## 1. Experiments

| ID | Date (UTC) | Host | Question / result | Prints | Record |
|---|---|---|---|---|---|
| EXP-000 | 2026-12-28 | — | Static analysis of the Android app 6.0.2: PPVP framing, commands, error codes, BLE path | 0 | part1 §Experiment 000 |
| EXP-001 | 2026-12-28 | Mac | BLE scan: printer not advertising (one scan) | 0 | part1 §001 |
| EXP-002 | 2026-12-28 | iPhone | Official iOS app print captured: iAP2 + PPVP, image, pulls, errors 20/22, resume | 1 | part1 §002 |
| EXP-003 | 2026-12-28 | Mac | SPP listen-only: SDP records, channel 2, zero bytes | 0 | part1 §003 |
| EXP-004 | 2026-12-28 | Mac | One keepalive: no answer | 0 | part1 §004 |
| EXP-005 | 2026-12-28 | Mac | iAP2 detect + keepalives over SPP: no answer; channel number changed | 0 | part1 §005 |
| EXP-006 | 2026-12-28 | Mac | HCI capture failed (0 packets) — failed control | 0 | part1 §006 |
| EXP-007 | 2026-12-28 | Mac | HCI capture: auth with stored key + encryption, no RFCOMM data, connection timeout | 0 | part1 §007 |
| EXP-008 | 2026-12-28 | Mac | Same after printer power-cycle; CSR controller identified | 0 | part1 §008 |
| EXP-009 | 2026-12-28 | ESP32-S31 | SPP listen-only: printer sends `64 00` at once (non-Apple host) | 0 | part2 §009 |
| EXP-010 | 2026-12-28 | ESP32-S31 | Hello reply → info frame `02 06 04 34` | 0 | part2 §010 |
| EXP-011 | 2026-12-28 | ESP32-S31 | Info reply + keepalives → status ready, poll/answer | 0 | part2 §011 |
| EXP-012 | 2026-12-28 | ESP32-S31 | Phased replies: late replies accepted; LED marks accepted session | 0 | part2 §012 |
| EXP-013 | 2026-12-28 | ESP32-S31 | Print replay of the iOS job: attempt 1 failed (lost bytes, `65 01`), attempt 2 printed | 1 | part2 §013 |
| EXP-014a | 2026-12-28 | ESP32-S31 | HW JPEG vs iOS JPEG, file comparison only | 0 | part2 §014a |
| EXP-015 | 2026-12-28 | ESP32-S31 | Camera dry run; DVP byte-phase slips and detector | 0 | part2 §015 |
| EXP-016 | 2026-12-28 | ESP32-S31 | First camera print: 176 KB, q85, random token | 1 | part2 §016 |
| EXP-017–018 | 2026-12-28 | ESP32-S31 | Orientation, AI key, confirm screen; printer-off path | 0 | part2 §017–018 |
| EXP-020 | 2026-12-29 | Mac | iAP2 channel from macOS: printer sends detect `FF 55 02 00 EE 10` | 0 | EVIDENCE_LOG §020 |
| EXP-020B | 2026-12-29 | ESP32-S31 | Apple OUI address → no PPVP; Espressif OUI control → `64 00` | 0 | EVIDENCE_LOG §020B |
| EXP-021 | 2026-12-29 | ESP32-S31 | Stale link key → auth failure; bond removal and re-pair → print | 1 | EVIDENCE_LOG §021 |
| EXP-022 | 2026-12-30 | ESP32-S31 | DVP slips: inverted PCLK edge 17.7% → 0% (sweep), 0.7% (check); 0x3640 delay ineffective | 0 | EVIDENCE_LOG §022 |

"part1" = `EVIDENCE_LOG_part1.md`, "part2" = `EVIDENCE_LOG_part2.md`, "EVIDENCE_LOG" = `EVIDENCE_LOG.md`.
Sheets used by recorded prints: 4 (EXP-002, 013, 016, 021).

## 2. Traceability

| Specification | Evidence | Implementation | Confidence |
|---|---|---|---|
| framing.md §1 header layout, big-endian length, no checksum | EXP-000, EXP-002 (all frames parse), EXP-009…021 | `print_job.c` `parse_rx`; `tools/ppvp_frames.py` | CONFIRMED |
| framing.md §2 reassembly | EXP-002 (frame spans packets), EXP-013 (pull during send) | `print_job.c` stream buffer + `parse_rx` | CONFIRMED need; impl untested on host |
| framing.md §4 limits | EXP-002, EXP-010 (32 B max rx body) | `MAX_RX_BODY 256` | impl choice |
| transport.md §1 BR/EDR SPP, SDP 0x1101 | EXP-001, EXP-003, EXP-009 | `bt_link.c` SDP + `esp_spp_connect` | CONFIRMED |
| transport.md §1 channel not fixed (1 or 2) | EXP-003, EXP-005, EXP-010, EXP-011 | `bt_link.c` reads SDP each time | CONFIRMED |
| transport.md §2 SSP just works | EXP-009, EXP-021 | probe `main.c:258` IO cap NONE; `bt_link.c` auto-confirm | CONFIRMED |
| transport.md §2 printer authenticates later links | EXP-007, EXP-021 | — | CONFIRMED |
| transport.md §2 stale key → auth failure → remove bond | EXP-021 | `bt_link.c` `open_link`, `bt_link_print` | CONFIRMED |
| transport.md §3 Apple OUI rule | EXP-003…008, EXP-020, EXP-020B | — (never use an Apple OUI) | CONFIRMED for one unit |
| transport.md §4 partial writes must be re-sent | EXP-013 attempts 1 and 2 | `spp_tx.c` `write_chunk` | CONFIRMED |
| handshake.md §1 `64 00`→`64 01`→info→`02 01 03 00`→`04 01` | EXP-009, 010, 011 | `print_job.c` `on_frame` | CONFIRMED |
| handshake.md §3 late replies tolerated | EXP-012 | probe `phases.c` | CONFIRMED |
| messages.md 0x02 info fields | EXP-000 (field use), EXP-002, EXP-010 | — (not parsed) | value CONFIRMED, meanings INFERRED |
| messages.md 0x03 keepalive ↔ 0x04 | EXP-002, EXP-011 | `print_job.c` keepalive in `print_run` | CONFIRMED |
| messages.md 0x04 status p1 1/3/4/6 | EXP-002, EXP-013, EXP-016 | `on_status` | CONFIRMED |
| messages.md 0x04 status p1 2/5/8 | EXP-000 only | 5 → abort; 2/8 ignored | android-static |
| messages.md 0x05 start (8-byte body) | EXP-002, EXP-013, EXP-016 | `START_HDR`, `print_set_job` | CONFIRMED |
| messages.md 0x01 ACK `01 05 01 00` | EXP-002, EXP-013, EXP-016, EXP-021 | exact match in `on_frame` | CONFIRMED (p3 meaning UNKNOWN) |
| messages.md 0x08 pull / 0x09 data | EXP-002, EXP-013, EXP-016 | `on_pull` | CONFIRMED |
| messages.md 0x32 | EXP-002, EXP-013, EXP-016 | ignored | OBSERVED, meaning HYPOTHESIS |
| messages.md 0x65 from printer | EXP-013 attempt 1 | ignored (audit C5) | OBSERVED |
| messages.md 0x0B, host 0x01/0x65, 0x10/0x12 | EXP-000 only | never sent | HYPOTHESIS / never send |
| print-job.md pull size chosen by printer | EXP-002 (0x7800), EXP-013/016 (0x8000) | `on_pull` serves any size | CONFIRMED |
| print-job.md passes and timing | EXP-013, EXP-016 | stage callback | CONFIRMED |
| print-job.md random token | EXP-016 | `esp_random()` in camera app | CONFIRMED |
| image-format.md baseline 640×1024 4:4:4 | EXP-002, EXP-013, EXP-016 | `cam.c`, HW JPEG | CONFIRMED |
| image-format.md iOS segment layout | EXP-002, EXP-014a | `jpeg_normalize.c` | CONFIRMED accepted; required UNKNOWN |
| image-format.md 1 KiB padding | EXP-002, EXP-013, EXP-016 | `jpeg_pad_1k`, `print_set_job` check | CONFIRMED accepted; required UNKNOWN |
| image-format.md printer does not rotate | EXP-013 (user-visual), EXP-016 | `P210R_CAM_PRINT_ROTATE_180` (app convention) | CONFIRMED |
| errors.md recoverable error resume | EXP-002 | callback only | CONFIRMED (iOS) |
| errors.md codes 20, 22 | EXP-002 | `print_error_name` | CONFIRMED codes; meanings android-static |
| errors.md other codes | EXP-000 | partial name table | android-static |
| state-machine.md transitions marked CONFIRMED | EXP-002, 009–013, 016, 021 | `print_job.c` states | CONFIRMED |
| compatibility.md firmware strings | EXP-001, EXP-002, EXP-010; user statement (latest as of 2026-12) | — | CONFIRMED / OBSERVED |

## 3. Superseded statements

| Statement | Where | Superseded by |
|---|---|---|
| "No item here is Confirmed"; print acceptance untested | `PROTOCOL_NOTES.md` header and open items | EXP-009…016; `SPEC/` |
| "RFCOMM security: no authentication needed (SEC_NONE)" | `P210R_BLUETOOTH_GUIDE.md` §2 (before this branch) | EXP-021; `SPEC/transport.md` §2 |
| "Experiment 019 built but not run" | `EVIDENCE_LOG.md` header | EXP-021 |
| Blue LED meaning Unknown (EXP-011) | part2 §011 | EXP-012 (LED marks accepted session; OBSERVED) |
| "Full scale became about 233–235" | earlier note, corrected in part2 §014a | EXP-014a correction |
| Two orientation fixes in EXP-016 | part2 §016 | Retracted in the same record; rotation 90 fix |
