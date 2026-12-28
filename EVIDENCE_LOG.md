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
  - SPP session handshake: printer `0x64/0` → host `0x64/1` → printer `0x02` info, 16 ms later.
  - The blue LED came on during this session. Exp 012 places it at the hello reply (phase B).
  - The printer then waits; on iOS the host answered the info with `02 01 03 00` and polled with `0x03`.
- Confidence: Confirmed
- Next experiment: 011, answer the info with `02 01 03 00 00 00 00 00` (iOS, Exp 002), then send `0x03` keepalives and expect `04 01 BB BB` status. Needs approval.

## Experiment 011 — Info reply and keepalives over SPP from ESP32-S31

- Date/time: 2026-12-28T15:45:36Z (UTC). Approved by the user before the run.
- Firmware: hello reply + info reply (`02 01 03 00 00 00 00 00`, iOS value) + keepalive at 5/10/15 s; `p210r_spp_probe.bin` SHA-256 `bfdee72dc9ee8efa296c71c3f3fbef99d22025e0517baaea2e32556cd8a9ef79` (commit `88bf7b7`)
- Aborted attempts first, nothing sent to the printer in any of them:
  - `T154032Z`: Page Timeout; the printer had auto-powered off during flashing.
  - `T154050Z`, `T154209Z`: the logger attached to a finished session; the board was not restarted. The Mosaico has BOOT and POWER buttons only, no RESET.
  - `.json` SHA-256: `a4bf4b8e…0c89`, `53882d78…dfa3f70838fdf51`, `98922e68…e0aff`
- Run `esp32-probe-20261228T154536Z` (board power-cycled), ms since boot:

  | ms | Dir | Frame |
  |---|---|---|
  | 3306 | — | RFCOMM open, SDP scn 1 |
  | 3345 | ← | `64 00 00 00 00 00 00 00` |
  | 3346 | → | `64 01 00 00 00 00 00 00` |
  | 3381 | ← | `02 06 04 34` + 32 B `00 03 02 01 00…` (info; battery raw 0x0302) |
  | 3382 | → | `02 01 03 00 00 00 00 00` |
  | 3413 | ← | `04 01 03 02 00 00 00 01` + `0F` (status ready; battery 0x0302; body 0x0F) |
  | 8355 / 13355 / 18355 | → | `03 00 00 00 00 00 00 00` |
  | 8375 / 13380 / 18365 | ← | `04 01 03 02 00 00 00 01` + `0F` each time (10–25 ms later) |
  | 23355 | — | host close after 20.0 s |

- SHA-256: `.bin` (84 B) `428411857076977cc8a3e1a83e692c479f2d41daaa5a09ac66fb61299da9cfce`; `.log` `8f4a20f5133bff765221be6c22bde8fd3576af46d7c7005a0413b5db4d512a7e`; `.json` `d41a373b16240c195ab6afad46e7a60e52405b39fa4c06d0c197774d0674bc36`
- Interpretation:
  - The ESP32 reproduces the iOS pre-print state machine byte for byte: info → reply → status ready → keepalive ↔ status.
  - The printer even sends an unsolicited ready status right after the info reply.
- User observation: **no blue LED** during the 20 s session (board ms 3000–23400). This contradicts the Exp 010 reading; the LED meaning is now Unknown.
- Confidence: Confirmed
- Next experiment: 012, a print replay of the Exp 002 job. Needs approval: it consumes one sheet.

## Experiment 012 — Phased LED check with on-screen status (ESP32-S31)

- Date/time: 2026-12-28T15:59:24Z (UTC). The user asked for an on-device check signal showing the expected LED state.
- Firmware: added Mosaico screen output (CO5300 QSPI AMOLED, V1.2 pins SCL GPIO42 / RST GPIO44; the user confirmed text is visible). Added `P210R_PROBE_PHASED`: replies are held back and sent at phase starts. `p210r_spp_probe.bin` SHA-256 `d03d5761359e3bc9ec967a6045336455d29560956ea224e1b745111faa2568c8` (not committed yet).
- Run `esp32-probe-20261228T155924Z`, ms since boot:

  | ms | Phase | Dir | Frame |
  |---|---|---|---|
  | 9741 | — | — | RFCOMM open, SDP scn 1 |
  | 9744 | A | ← | `64 00 00 00 00 00 00 00` (reply held back) |
  | 19815 | B | → | `64 01 00 00 00 00 00 00` (10 s late; printer still answered) |
  | 19843 | B | ← | `02 06 04 34` + 32 B `00 02 ff 01 00…` (info; battery raw 0x02FF) |
  | 29835 | C | → | `02 01 03 00 00 00 00 00` |
  | 29851 | C | ← | `04 01 02 fe 00 00 00 01` + `0F` |
  | 30790 / 35790 | C | → | `03 00 00 00 00 00 00 00` |
  | 30851 / 35811 | C | ← | `04 01 02 ff 00 00 00 01` + `0F` |
  | 39785 | — | — | host close after 30.0 s |

- SHA-256: `.bin` (75 B) `d97c5f84ddcef9d5008ca4868c2037bbd9f1631993f54768a39f30356a74fc6c`; `.log` `c03a632d8b0de5e521b67f48ffcfd0dcf1a9336b6bed3f59a1839fbf745da372`; `.json` `48520bb5d8095ce503e96c2e7f91d403a5d5d5cc000798bcf58b108fc1d8658f`
- Byte-level findings (Confirmed):
  - The printer waits at least 10 s for the hello reply without dropping the link.
  - It sends the info frame only after the hello reply.
  - Status `04 01` p2/p3 track the battery raw value: `02 fe` / `02 ff` here, `03 02` in Exp 011.
- LED observation (the user confirmed per phase): **phase A off; on from phase B (hello reply sent, info received); off at session close.**
- Interpretation:
  - The blue LED marks the PPVP session accepted by the host hello reply `64 01`. It is off while the link is up but unanswered.
  - Exp 010 agrees. Exp 011 (no LED reported) conflicts; possibly the LED was missed in a 20 s run with no on-screen cue [UNVERIFIED].
- Confidence: Likely (one phased run; repeat once to confirm)
- Next experiment: 013, print replay (Exp 002 job). Needs approval: it consumes one sheet.

## Experiment 013 — Print replay of the iOS job from ESP32-S31

- Date/time: 2026-12-28T16:10:13Z (attempt 1) and 16:13:46Z (attempt 2), UTC. Approved by the user; one sheet used.
- Firmware: `print_job.c` replays the Exp 002 iOS frames:
  - `05 01 00 00` + `00009000 0732e48e`, then `07`.
  - Each `08` pull is answered with `09` + the exact 36864-byte iOS payload (`job/job.bin`, SHA-256 `d53f64fe1e75bf4c1e49a3810ab93891415f8ec7b45855e1f5a577fc694b45b7`).
  - Keepalive every 3 s.
  - Writes go through `spp_tx.c`.
- **Attempt 1 (`T161013Z`): failed, no print.**
  - Handshake, `05` → ACK `01 05 01 00`, `07` → pull `off 0 len 32768`.
  - RFCOMM accepted only part of 12 writes while congested (`len=490/980` of 990), and the firmware did not re-send the rest. About 4 KB was lost.
  - The printer then waited for the rest, taking the keepalives as image bytes, and answered nothing.
  - At 128.6 s it sent **`65 01 00 00 00 00 00 00`** on its own (about 110 s after the stall).
  - The board was powered off. The logger crashed on the disconnect (fixed); `.bin`/`.json` were rebuilt with `--from-log`.
  - SHA-256: `.log` `f52201174050394565193bd76ad8636913d0ca2058e1e9b5ed90179d71e6012a`; `.bin` `793bdce3bbb31ab1568c1c5bbd2dd09bdd23315af55c9a84ad67f2fd6fa55caf`; `.json` `1479b3c9cd88fb75e84ee52a4ecc7c80b9928ed433bfe013b95de53a9b84c600`
- Fix: `spp_tx.c` reads the accepted length from `ESP_SPP_WRITE_EVT` and re-sends the remainder after congestion clears. Firmware SHA-256 `0d97bf3ed2d25e01ad169802796a91e4356db9f23b9481dd053a73de79a79c2f`.
- **Attempt 2 (`T161346Z`): printed. The user confirmed the photo came out.** Printer power-cycled first. ms since boot:

  | ms | Dir | Frame |
  |---|---|---|
  | 12255 / 12276 | → / ← | `05` start / ACK `01 05 01 00` |
  | 12277 / 12309 | → / ← | `07` / pull `off 0 len 0x8000` (iOS got 0x7800: the pull size is the printer's choice) |
  | 12333–12720 | → | `09` + 32768 B (1 partial write, re-sent) |
  | 12675 | ← | pull `off 0x8000 len 0x1000` (sent while the first answer was still in flight) |
  | 12720–12815 | → | `09` + 4096 B; 36864 B total in about 0.5 s |
  | 12805–21287 | ← | `04 03 01 01` body[7] = FF, 05, 06 (pre-pass) and `32 12 3c 41` |
  | 30984 / 46286 / 61623 / 77040 | ← | body[7] = 0 Y, 1 M, 2 C, 3 overcoat (about 15.4 s per pass) |
  | 87510 | ← | `04 06 00 00` done (about 75 s after the transfer) |
  | 88687 | ← | `04 01 02 ea …` + `27` (ready; body 0x27 after printing, as on iOS) |
  | 89585 | — | host close |

  - SHA-256: `.log` `bae2742e05909517aa68e06183e7d5758a5c9bfe6175a3df5f6b9918cc615d9a`; `.bin` (570 B) `841806b7927f8a25dbb1e973f90db694abbae190ed7e2e550d87b65e6c73785f`; `.json` `e0573fe5a2225266553cc162b6e22a8aac8027c9cd1b2f1094fc16ba772271e9`
- Interpretation:
  - **The ESP32-S31 prints on the P210R over plain SPP**, with no iAP2, no MFi and no authentication beyond SSP just-works.
  - The iOS job token, image and frames work unchanged.
- Print orientation (user check): with the edge that exits first as "top", the photo shows white at the top and the black squares on the right. That is the sent JPEG as is, so the printer does not rotate.
- Print quality (user check): colors normal, no banding or stripes.
- Confidence: Confirmed (one print)
- Next experiment: 014, print our own JPEG (not the iOS bytes), for example with a fresh token and our own encoder. Needs approval: it consumes one sheet.

## Experiment 014a — ESP32-S31 hardware JPEG vs the iOS job (file comparison only, no printing)

- Date/time: 2026-12-28T16:35:24Z (UTC). The user asked for a format comparison without a print.
- Firmware: `CONFIG_P210R_JPEG_SELFTEST` (overlay `sdkconfig.selftest`); Bluetooth not started.
  - The source RGBW pattern is generated on the device and rotated 180°.
  - Encoded by the S31 hardware encoder (`esp_driver_jpeg`): RGB888 input, 4:4:4, quality 97.
  - Zero-padded to 1 KiB and dumped as hex.
  - Encode time 22 ms.
- Tool: `tools/jpeg_compare.py captures/bluetooth/analysis/ios-print-001.job.jpg captures/esp32/esp32-probe-20261228T163524Z.log`
- Result:

  | Item | iOS job | ESP32 HW encoder | Same |
  |---|---|---|---|
  | Frame | SOF0 baseline, 640 × 1024, 4:4:4 | same | yes |
  | APP0 | JFIF 1.01, aspect 1:1 | same | yes |
  | Quantization tables | 2 tables in one DQT segment | **byte-identical tables**, split into 2 DQT segments | tables yes, layout no |
  | Huffman tables | 4 Annex K standard tables in one DHT segment | the same 4 standard tables in 4 DHT segments | tables yes, layout no |
  | COM | none | 13-byte COM of zeros | no |
  | JPEG length | 36 278 B (padded 36 864) | 19 290 B (padded 19 456) | no |
  | Decoded colors (`sips`) | white 255, R/G/B 253–255 | max difference 2 | yes (≤ 2) |

- SHA-256: `.log` `81364287ce03222dc9fafb8beb9b6a118200d408b3e4190bfe4c0078837fbce6`; rebuilt JPEG `exp014a-esp32-hwjpeg-q97.jpg` `92f2936ec849c51374ce009365aa2ed0597e97d052e32a570fa344b6a22b7a27`
- Interpretation:
  - The coding parameters are identical. Only the marker layout (segment split, extra COM) and the scan length differ.
  - Both images decode flat (no noise), so the scan-length difference comes from the encoders; cause Unknown.
  - Print acceptance of the ESP32 file is **not verified** (no print by request).
  - Low-risk mitigation: rewrite the header to the iOS layout (one DQT, one DHT, no COM) before sending.
- Correction: decoded with `sips`, the iOS job is full scale (white 255). The earlier note "full scale became about 233–235" has no recorded evidence and is contradicted.
- Confidence: Confirmed (file comparison)

## Experiment 015 — Camera app dry run and DVP byte-phase errors (no print)

- Date/time: 2026-12-28T16:51Z–17:03Z (UTC). Firmware `firmware/p210r-camera`, dry run (`P210R_CAM_PRINT_ENABLED=n`); the printer was not contacted.
- Hardware: Mosaico V1.2, camera module V1.4 (SC101IOT, pid 0xda4a) in the left slot, 1280x720 UYVY at 15.6 fps (measured).
- 015a (log `esp32-probe-20261228T165148Z.log`, SHA-256 prefix `53dddd07b6ceadf4`):
  - Touch: SHOOT, RETAKE and PRINT all registered.
  - Three print jobs dumped: 470016, 353280 and 429056 B. All have the iOS header layout (SOI APP0 DQT SOF0 DHT SOS EOI), 640x1024 4:4:4, and are padded to 1 KiB.
  - 2 of the 3 stills turn green/magenta with fine horizontal lines from a point on (about 60% and 42% across the upright print). The user saw the same rainbow stripes on the left half of the preview.
  - Reading [INFERRED]: a one-byte UYVY phase slip in the DVP capture.
  - Both BSP patches (SC101IOT PCLK delay step 0, IDF DVP frame stability) were applied by the BSP CMake; the IDF patch edits `$IDF_PATH/components/esp_driver_cam/dvp/` (3 files).
- 015b (log `esp32-probe-20261228T170038Z.log`, SHA-256 prefix `0dc8525dcee4eb53`), with the new `uyvy_check` detector (every 4th row):
  - 240 of 2805 frames had a phase slip (8.6%), spread evenly over both capture buffers (113 / 124).
  - First bad row (sensor rows, 72-row buckets): 0–143: 0; 144–359: 38; 360–575: 12; 576–647: 38; 648–719: 149. The slips cluster at the end of the frame and never start in the first 144 rows.
  - Broken frames are now dropped in preview, and SHOOT retries until it gets a clean frame.
- 015c (log `esp32-probe-20261228T171437Z.log`): mirroring off (the user confirmed left/right is now correct), visible rows only, 2 or more swapped rows reject a frame.
  - 229 of 2100 frames were bad (10.9%). Slip starts moved to rows 440–679; with mirroring on they had been at rows 648–719.
  - The user still saw stripes at the far left. Those are slips that start in the last visible rows, so only 1 sampled row is swapped and the frame passes.
  - Fix: check the whole frame. A slip runs on into the 40 cropped rows.
- 015d (log `esp32-probe-20261228T171847Z.log`): whole-frame check.
  - 250 of 1200 frames were bad (21%). The user saw stripes at the far left when the scene darkened quickly.
  - Some bad frames had 70–103 of 180 rows marked flat. Dark rows were skipped as too flat, so slips there went undetected.
  - Fix: decide flat rows by level. A dark row has low Y and U/V near 128, and a slip swaps them.
- 015e (log `esp32-probe-20261228T172229Z.log`, SHA-256 prefix `f5f7ada109447450`): with the level test, 263 of 2400 frames were dropped (11%). The user saw no stripes and no stalls, including when the lens was covered and uncovered.
- Changing the mirroring (PPA read order) or the scene brightness changes both the slip rate and where slips start. The cause is more likely PSRAM bandwidth contention or exposure timing than a fixed hardware fault [INFERRED].
- Print job size: 350–470 KB, vs 36 KB from the iOS app. Printer acceptance of jobs this large is **not verified**.
- Confidence: Confirmed (rates and positions); cause Unknown (PCLK timing vs PSRAM contention not yet separated).
- Next: A/B test with the display paused, and try PCLK delay steps 1–3.

## Experiment 016 — First print of a camera photo from the ESP32-S31

- Date/time: 2026-12-28T17:25:37Z (UTC). Approved by the user ("commit，然後試印一張相機照片"). One sheet used.
- Firmware `firmware/p210r-camera` with `P210R_CAM_PRINT_ENABLED=y`, JPEG quality 85, mirroring off, main task stack 8192.
- Log `captures/esp32/esp32-probe-20261228T172523Z.log` (SHA-256 prefix `62d25e8a64187d46`).
- Job: hardware JPEG 175931 B → normalized to 175898 B → padded to 176128 B (0x2B000). Token from `esp_random()`: 0x4bf140be. Encode took 71 ms.
- Bluetooth started only after PRINT was tapped: SDP 0.46 s (scn 1), then the link was open 0.28 s later.
- Timeline from OPEN:
  - 0.157 s: ACK `01 05 01 00`.
  - 0.19–2.21 s: six pulls, five of 0x8000 and a last one of 0x3000. 176128 B in about 2.2 s (about 80 KB/s). There were 159 partial RFCOMM writes, all re-sent.
  - 2.35 s: pre-pass status ff, then 05 at 6.2 s and 06 at 9.3 s.
  - Passes: Y at 18.8 s, M at 34.1 s, C at 49.5 s, overcoat at 64.8 s.
  - 75.2 s: done `04 06`. The link closed at 77.3 s (`PRINT_RESULT done=1`).
- No printer error (`04 04` / `04 05`) was seen.
- User check: print done, colours normal, but **upside down**.
  - The user then saw that **the preview itself is upside down** (left/right correct), i.e. flipped vertically.
  - Then, with PPA `mirror_x` added, the preview was **still upside down**. The user also confirmed that the AI key works.
  - Reading [INFERRED]: per the PPA doc (`mirror_x` mirrors in x, `mirror_y` in y), the observations fit one model: rotation 270 with no mirror shows the scene **turned 180°**. Then `mirror_y` gives a left-right reversed image (Exp 015), `mirror_x` gives an upside-down image, and the Exp 016 print came out upside down. The earlier user note "left/right correct" with no mirror does not fit this model; I take it as a misjudgment on an upside-down image.
  - Fix: PPA rotation 90 (`P210R_CAM_ROTATION`), no mirror. `P210R_CAM_PRINT_ROTATE_180` stays on, following the iOS convention (Exp 013).
  - Retracted: two earlier fixes (turning the 180° print rotation off; a vertical flip) were based on wrong readings.
- Findings:
  - The printer accepts a 176 KB job (4.8 times the iOS 36 KB job) and quantization tables at quality 85, which differ from the iOS tables. The pull size is still 0x8000, with a shorter last pull.
  - A random job token works. The iOS token is not required.
- Confidence: Confirmed

## Experiment 017–018 — Orientation, AI key, print confirmation (no print)

- 2026-12-28T17:35Z–17:56Z (UTC). Firmware `firmware/p210r-camera`.
- Orientation: PPA rotation 90 with no mirror gives a correct preview (user check).
- Exp 017 (log `esp32-probe-20261228T173515Z.log`): one tap on PRINT skipped the confirm screen; the user saw only a flash of the confirm text, then print preparation started.
  - Reading [INFERRED]: the touch controller missed one read while the finger was still down, so the next read counted as a new tap. That tap landed on CONFIRM, which sat where PRINT is.
- Fix (`tap_filter.c`, 5 host tests):
  - a 90 ms release debounce;
  - after a screen change, the finger must be lifted before a new tap counts;
  - the confirm screen ignores taps for its first 0.5 s;
  - CANCEL moved to the bottom left and CONFIRM to the bottom right (the screen is square, user check), and only taps on the buttons count.
- AI key (GPIO7) shoots in the preview and retakes in the photo review. It does nothing on the confirm screen (user spec).
- Exp 018 (log `esp32-probe-20261228T175320Z.log`). User check: confirm screen and AI key work.
  - The log shows AI clicks as shoot and retake, one CANCEL (x=102 y=432) and one CONFIRM (x=376 y=421).
  - After CONFIRM, the printer was off. SDP failed (`status=1 scn_num=0`) after 5.3 s, the app showed PRINT FAILED, and no sheet was used. The not-reachable path works.
- Confidence: Confirmed (user checks + log)
