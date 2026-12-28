# Evidence Log

Use one section per experiment. Preserve original capture files.

## Earlier experiments

Experiments 000–008 are in `EVIDENCE_LOG_part1.md`: 000 APK static analysis, 001 BLE baseline, 002 iOS print capture, 003–006 macOS SPP listen/probes, 007 Mac HCI control, 008 power-cycle retest.

## Experiment 009 — ESP32-S31 listen-only SPP session

- Date/time: 2026-12-28T15:28:52Z (run 1) and 15:30:49Z (run 2), UTC
- Host: ESP-Mosaico, ESP32-S31NRV16 rev v0.0, ESP-IDF v6.2-dev-2221-g7b9cc1ac79f (`--preview`), Bluedroid
- Firmware: `firmware/esp32s31-spp-probe/` listen-only build (`keepalive3=0`, `sec_auth=0`, iocap NoInputNoOutput); console over TinyUSB CDC (esp_tinyusb 2.4.0)
  - `p210r_spp_probe.bin` SHA-256 `6b0f82c888373497ed41e1a86b9df4ef71c28e51933c0f9585c192130ffb3938`
- Before flashing, the full 16 MB flash was backed up to `~/mosaico-backup-20261228T151635Z.bin` (outside the repo), SHA-256 `4e59cc5b27d8a9284fef81462d4d5a256a554337308b39279021976b7eda5edc`. Restore: `esptool write-flash 0 <file>`.
- iPhone Bluetooth off.
- Run 1 (`esp32-probe-20261228T152852Z`): ACL `hcif conn complete st 0x4` (Page Timeout); SDP failed; nothing sent. The printer was probably off (auto power-off).
- Run 2 (`esp32-probe-20261228T153049Z`), times in ms since boot:

  | ms | Event |
  |---|---|
  | 17610 | ACL up (status 0) |
  | 17728 | SDP: 1 record, scn **1**, name "SerialPort" |
  | 18057 | Authentication complete (SSP just works, first pairing with this ESP32) |
  | 18253 | RFCOMM open (sec none) |
  | **18254** | **RX 8 B `64 00 00 00 00 00 00 00`**: PPVP type 0x64, p1=0, no payload |
  | 23473 | Sniff request rejected by printer (HCI status 0x24); link stays active |
  | 38295 | Host closes after 20.0 s; the printer never dropped the link |

- SHA-256:

  | File | SHA-256 |
  |---|---|
  | run 2 `.bin` (8 B) | `26ab39150b6330152576e4c7fa7e0caa804b5e9db0476a3e48e6b53f1cda8279` |
  | run 2 `.log` | `7835597b114b5b7c8d24da1ec8c4073bdb68f76e782a3e7ff8e1c1854f659e5d` |
  | run 2 `.json` | `a17ad83367817571ad8004fa9cdc0e0ca72a220ea8cf4861a8d7529dd225268d` |
  | run 1 `.log` / `.json` | `abd1e9dd…18df` / `ccaecfb1…2902` |

- Interpretation:
  - **The SPP channel speaks raw PPVP to a non-Apple host.** The printer starts with a `0x64` p1=0 frame 1 ms after the channel opens. Towards the Mac it sent nothing and its radio went quiet (Exp 003–008), so the printer treats Apple hosts differently [INFERRED].
  - The Android app answers a received `0x64` with `64 01 00 00 00 00 00 00` (`d((byte)100, 1, 0, 0, null)`, `p140s5/m.java` ~1510; the jadx control flow there is damaged) [INFERRED].
  - With no reply, the printer sent nothing more for 20 s and kept the link up.
- Confidence: Confirmed (frame bytes, link stability); Inferred (meaning of 0x64 and the expected reply)
- Next experiment: 010, reply `64 01 00 00 00 00 00 00` once to the printer's `0x64` and listen for the `0x02` info frame. Needs approval: a host→printer write.

## Experiment 010 — Hello reply over SPP from ESP32-S31

- Date/time: 2026-12-28T15:34:57Z (UTC). Approved by the user before the run.
- Firmware: as Exp 009 plus `CONFIG_P210R_PROBE_HELLO_REPLY=y` (one `64 01 00 00 00 00 00 00` after a received `64 00 …`); `p210r_spp_probe.bin` SHA-256 `3e63e4d3fa92d2161f62d0fb206b5ea4ddc69f696996793f5e561782dece62dd`
- Run `esp32-probe-20261228T153457Z`, times in ms since boot:

  | ms | Dir | Bytes / event |
  |---|---|---|
  | 7392 | — | ACL up; SDP: scn **2** "SerialPort" (it was 1 in Exp 009) |
  | 7742 | — | RFCOMM open |
  | 7743 | ← | `64 00 00 00 00 00 00 00` (hello) |
  | 7744 | → | `64 01 00 00 00 00 00 00` (hello reply, write status 0) |
  | **7760** | ← | **`02 06 04 34 00 00 00 20` + 32 B `00 03 07 01 00…00`**: info frame, firmware 6.4, type id 52 |
  | 12973 | — | sniff rejected (0x24), link stays up |
  | 27785 | — | host close after 20.0 s; no more printer frames |

- User observation: **blue LED turned on** during this session (it stayed off in Exp 003–009).
- The info payload has the same layout as on iOS (Exp 002: `00 02 F7 01 00…`): byte 0 = 0, bytes 1–2 = battery raw BE (0x0307 = 775 here, 0x02F7 on iOS), byte 3 = 1.
- SHA-256:

  | File | SHA-256 |
  |---|---|
  | `.bin` (48 B) | `dbb816c252968591afdd75012b99f25f74d05a9cacaacbc677c25a1d6b0d357d` |
  | `.log` | `c5e16387d3b764d2b8b632bda33ad2591091e881193e52bb9652c9214fe906ce` |
  | `.json` | `32e566344f1e5e17214b562b0e862bca6477d901e3187b003c529dd925fef504` |

- Interpretation:
  - SPP session handshake: printer `0x64/0` → host `0x64/1` → printer `0x02` info, 16 ms later. The blue LED marks this session state [INFERRED].
  - The printer then waits; on iOS the host answered the info with `02 01 03 00` and polled with `0x03`.
- Confidence: Confirmed
- Next experiment: 011, answer the info with `02 01 03 00 00 00 00 00` (iOS, Exp 002), then send `0x03` keepalives and expect `04 01 BB BB` status. Needs approval.
