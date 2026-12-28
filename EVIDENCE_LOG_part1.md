# Evidence log, part 1: Experiments 000–008

Moved from `EVIDENCE_LOG.md` unchanged (2026-12-28). Static APK analysis, the iOS capture and the macOS SPP attempts.

## Experiment 000 — Static analysis of official Android app

- Date/time: 2026-12-28T09:00Z (UTC)
- Source: APKPure via `apkeep 1.1.0 -d apk-pure` (third-party mirror; signatures not verified by the source)
- App: KODAK Photo Printer 6.0.2, `com.prinics.kodak.photoprinter`, versionCode 4900087, targetSdk 36
- Printer: none involved
- Procedure:
  1. Download the XAPK and unzip it.
  2. Extract the v2 signer certificate from each split APK (script kept in a session-local scratch directory, not in this repo).
  3. Run `jadx 1.5.7 --no-res`.
  4. Do a static read of `p140s5/{g,j,m}.java`, `com/prinics/ppvp/*`, `U4/a.java`, and `libprinics_ip.so` (objdump/strings only).
- Signer check:
  - All 4 splits carry the same v2 cert: `CN=Android, OU=Android, O=Google Inc.`, validity 2021-08-03 → 2051, SHA-256 `B8:D1:65:AA:D4:F1:77:C3:B1:65:90:45:18:A9:DF:DC:70:DD:96:22:05:A7:82:32:0C:95:37:AD:3B:7D:47:8B`.
  - This is consistent with Play App Signing and with the app's August 2021 release.
  - The cert was only extracted. The signature over the digests was **not** cryptographically verified (no apksigner available).
- Capture file(s) (git-ignored, `captures/apk/`):

  | File | SHA-256 |
  |---|---|
  | `download/com.prinics.kodak.photoprinter.xapk` | `72154e66b5cbdb3f533ab62e0d135bb931ef4e48d0c068d5dbbdd5bbc18701eb` |
  | `xapk/com.prinics.kodak.photoprinter.apk` | `f86b9ea742fa702ba346a84857c87ac26aad38885dd0a442d8709bc12644ee6b` |
  | `xapk/config.arm64_v8a.apk` | `d9d18f2afb21ba67348d664ce38d8b161010980e6e0970cb872acf1c09c7235c` |

- Observations: see `PROTOCOL_NOTES.md`.
  - The app supports both SPP and BLE.
  - Payload is a 640×1024 RGB JPEG.
  - No application-layer encryption was found.
- Decompilation gaps:
  - `PrintService.n()` and `PrintService.s()` were not decompiled.
  - The dispatch switch in `m.run()` is unreliable.
  - `PrintService.n()` was re-exported with `jadx -m fallback` to a session-local scratch directory. Regenerate it if needed.
- Interpretation: strong lead for protocol structure; not evidence of P210R behavior.
- Confidence: Likely (code-derived)
- Next experiment: 001, iPhone + PacketLogger capture of discovery, connect, and one print.

## Experiment 001 — Baseline discovery

- Date/time: 2026-12-28T10:03:51Z (UTC)
- Printer model label: not photographed. The iAP2 identification reports model `P210R`.
- Printer firmware: iAP2 `1.02.0` (hardware `1.0.0`); PPVP info frame `6.4`
- Printer power state: on. The printer-off baseline was **not** captured; the printer was already on.
- Host OS: macOS 26.6.2, Apple Silicon
- Procedure: passive BLE scan, `tools/ble_scan.py --seconds 20`
- Observations:
  - 32 BLE advertisers were seen; none was the printer.
  - No `Prinics`/`Kodak` name and no `9877e0cb` service.
  - The 19 unnamed advertisers were Apple, Microsoft, Bose and Google devices.
- Capture file(s): `captures/bluetooth/ble-scan-printer-on-20261228T100351Z.txt`
- SHA-256: `6e66da5510ffe35b570b32258c92372147774c7f779dbaaf5ee738858af70b49`
- Interpretation: the printer does not advertise BLE while idle. This is consistent with a Classic-only link, which Experiment 002 confirmed.
- Confidence: Likely. A single scan cannot prove BLE is absent.
- Next experiment: 002

## Experiment 002 — Official app print transaction

- Date/time: trace started 2026-12-28T10:10:20Z (UTC); print done at about 10:22Z
- Test image description: `captures/app_transactions/test-rgbw-640x1024.png`
  - Four horizontal bands, top to bottom: red, green, blue, white.
  - Black 64 px squares on the left edge.
  - SHA-256 `fb5894e414f0b2106dada80b16d884c1bc8d2503bfe69ef208d09aedcc8cb1d1`
- Printer model/firmware: P210R; firmware as in Experiment 001. Device name `Kodak Instant - XXXX`. The full address and the serial number are kept out of this log; they are in the git-ignored capture.
- App/version: KODAK Photo Printer for iOS 6.0.2
- Phone/OS: iPhone12,5, iOS 27.2.1, with the Apple Bluetooth logging profile (needs a reboot to take effect)
- Procedure:
  1. PacketLogger 26.0.0 → New iOS Trace, with the app already connected.
  2. Print 1 copy, no edits.
  3. The app reported "請檢查墨水匣" (check cartridge). The ribbon cartridge was replaced and the job completed.
  4. PacketLogger saved the trace under its default name in the home folder; it was copied into the repo unchanged.
- Observations: see `PROTOCOL_NOTES.md` section D.
  - Classic BR/EDR; iAP2 over RFCOMM with MFi authentication; EA protocol `com.prinics.ppvp3`.
  - The PPVP 8-byte framing is confirmed in both directions.
  - The image is a 640×1024 q≈97 4:4:4 JPEG, rotated 180°, and pulled by the printer in 30720-byte chunks.
  - Error codes 20 and 22 were observed live.
- Capture file(s), raw, git-ignored:

  | File | SHA-256 |
  |---|---|
  | `captures/bluetooth/ios-print-001.pklg` | `2b631ac50ef1cbfe799d7664d8a400d25607f067b5730bcebdb9c430546ccb18` |

- Derived files (`captures/bluetooth/analysis/`), regenerable with the `tools/` pipeline:

  | File | SHA-256 |
  |---|---|
  | `ios-print-001.h00B.dlci2.tx.bin` | `9664303d2feb206434ce65130dfe9843421396e63e0bffb3b3d2bdec2bf47657` |
  | `ios-print-001.h00B.dlci2.rx.bin` | `d0b4d72081e6461ba06a8e9f67c3b579369d7dbbfcae90a0faf55c76918ace16` |
  | `ios-print-001.tx.ea.bin` | `7ca424dce429dad0c13c13b5d3ccb5f8583488bdeaf103e12de0c242db57efe5` |
  | `ios-print-001.rx.ea.bin` (`--ea-strip 3`) | `41059f79f9fa40c5cb2cc780709e2a99117df6f0a12b4cd76a54a28f9fd22ee0` |
  | `ios-print-001.job.jpg` (tx frames 043+044) | `d53f64fe1e75bf4c1e49a3810ab93891415f8ec7b45855e1f5a577fc694b45b7` |

- Interpretation: the application protocol matches the Android static analysis. iOS differs only in its transport wrapper (iAP2) and in small details (`0x02` p2, the 8-byte `0x05` body, the 180° rotation).
- Confidence: Confirmed, for the iOS path on this unit
- Next experiment: 003. Connect from macOS (IOBluetooth RFCOMM channel 1) and check whether the printer sends the PPVP info frame without iAP2. Read-only: send nothing until the info frame arrives.

## Experiment 003 — Listen-only SPP session from macOS

- Date/time: 2026-12-28T14:31:15Z – 14:34:06Z (UTC), three runs
- Question: does the SPP endpoint send raw PPVP (info frame `02 06 04 34`) to a non-Apple host without being spoken to?
- Tool: `tools/spp_listen.py` (no write path); procedure in `RUNBOOK.md` D-3
- iPhone Bluetooth off: yes
- Mac paired with printer before run: no. The first RFCOMM open paired silently: no prompt, `isPaired` true afterwards. The Mac now holds a bond with the printer.
- SDP records seen by the Mac (identical in runs 2 and 3):
  - `0x0001000D` iAP2 `00000000-deca-fade-deca-deafdecacaff`, "Apple Inc.", RFCOMM **15**
  - `0x0001000F` Serial Port `0x1101`, no name, RFCOMM **2**
  - In the iOS trace (Exp 002) the same record `0x0001000F` said RFCOMM **1**, and iOS used it for iAP2. The channel number is not fixed [INFERRED: assigned per boot or per link].
- Runs:

  | Run | Channel | Open status | Bytes received | Link end |
  |---|---|---|---|---|
  | 1 `T143115Z` | 1 (not in SDP) | `0x00000000` | 0 | closed by printer/stack after 7.6 s |
  | 2 `T143248Z` | — (`--sdp-only`) | — | — | — |
  | 3 `T143340Z` | 2 (SDP Serial Port) | `0x00000000` | 0 | stayed open 20 s; closed by host |

- Capture file(s): `captures/bluetooth/spp-listen-20261228T143115Z.*`, `…T143248Z.*`, `…T143340Z.*`. All `.bin` are empty.
- SHA-256:

  | File | SHA-256 |
  |---|---|
  | `spp-listen-20261228T143115Z.json` | `684b6756006fa158a360b57c07ceaca81017b1400b8be2b58df2034867560a72` |
  | `spp-listen-20261228T143248Z.json` | `8ffbf3160cc44f2a7dde233fbb6ada037513c6990529768c7884af59c34ed64d` |
  | `spp-listen-20261228T143340Z.json` | `d6a84b6a53a6dbaa2ae45ee5759da1168bb9455b1229862ec956a48e1da65f76` |
  | every `.bin` (0 B) | `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855` |

- Interpretation:
  - The printer does not speak first on SPP. On iAP2 it sends info as soon as the EA session opens; on plain SPP it waits.
  - This matches the Android app (`p140s5/m.java` run loop): after connect it sends `0x64` p1=1 in one connection mode, otherwise it sends keepalive `0x03` after each 5 s read timeout, and gives up after 3 tries.
  - Whether the printer answers `0x03` on SPP with status `04 01` (as it does on iAP2) is still Unknown.
- Confidence: Confirmed (silence on channels 1 and 2 for this unit); Likely (host must speak first)
- Next experiment: 004. Open the SDP Serial Port channel and send one keepalive `03 00 00 00 00 00 00 00` (observed 100+ times from iOS in Exp 002). Listen for `04 01` status and/or a `02` info frame. Needs explicit approval: first host→printer write.

## Experiment 004 — One keepalive over SPP from macOS

- Date/time: 2026-12-28T14:38:13Z – 14:38:38Z (UTC)
- Question: does the SPP endpoint answer the PPVP keepalive `03 00 00 00 00 00 00 00` with status `04 01`?
- Tool: `tools/spp_listen.py --sdp --send-keepalive --seconds 20` (the only frame it can send). Approved by the user before the run.
- iPhone Bluetooth off: yes. Mac already bonded (from Exp 003).
- SDP: Serial Port record now on RFCOMM **1** (it was 2 at 14:33Z). iAP2 record on 15.
- Procedure: open channel 1 → wait 0.5 s → `writeSync` keepalive (status `0x00000000`) → listen.
- Observations:
  - 0 bytes received.
  - The link was closed by the printer or the stack 18.2 s after open, before the 20.5 s host timer.
- Capture file(s): `captures/bluetooth/spp-listen-20261228T143813Z.json` (+ empty `.bin`)
- SHA-256: `.json` `c9068e28f0823d22af2247a10afd71185e2a9672ba03764bc92fcf3a97f6177c`; `.bin` (0 B) `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`
- Interpretation:
  - A raw PPVP keepalive from a Mac gets no answer on the Serial Port channel.
  - The Android app uses the same UUID `00001101-…` (`p140s5/j.java:89`, insecure RFCOMM), so Android must get further than this. Possible reasons, none tested:
    1. The firmware runs only iAP2 on this channel, at least for Apple hosts. iOS ran iAP2 on this same record in Exp 002 [INFERRED].
    2. Android timing: the app sends `0x03` only after a 5 s read timeout, up to 3 times; one early keepalive may be ignored [GUESS].
    3. A hello frame `0x64` p1=1 is needed first (sent by Android in one connection mode; meaning Unknown).
- Confidence: Confirmed (no answer to one keepalive from macOS); the cause is Unknown
- Next experiment: to be agreed with the user (see options in the session report)

## Experiment 005 — iAP2 detect and Android-timed keepalives over SPP from macOS

- Date/time: 2026-12-28T14:42:51Z – 14:43:26Z (UTC). Approved by the user before the runs.
- Tool: `tools/spp_listen.py --sdp --probe {iap2-detect|keepalive3}` (fixed frames only)
- iPhone Bluetooth off: yes. Mac bonded.

  | Run | Probe | SDP channel | Sent (s after open, write status) | Bytes received | Link closed after |
  |---|---|---|---|---|---|
  | A `T144251Z` | `iap2-detect` | 2 | `FF 55 02 00 EE 10` @0.52 s, `0x0` | 0 | 5.2 s |
  | B `T144308Z` | `keepalive3` | 1 | `03 00…` @5.10 s and @10.10 s, `0x0`; 3rd not sent | 0 | 11.4 s |

- SHA-256: A `.json` `dc29b923c1d6fdcd4015b4e5cbb61f3d5c4940d9593cd2ad96e0d9f4fb5186af`; B `.json` `772cd1c50ba566d693f828710d0352c179ed5270e5739d886f1df0fbf9d1987e`; both `.bin` (0 B) `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`
- Other observations:
  - The SDP Serial Port channel alternates 1, 2, 1, 2, 1 across successive Mac connections (14:32–14:43Z).
  - Re-reading Exp 002: on iOS the **printer** sent `FF 55 02 00 EE 10` first, about 150 ms before the iPhone. Towards the Mac it sends nothing on open, so it treats the two hosts differently.
  - In Exp 002 only the iPhone queried SDP; the trace shows no SDP query from the printer to the iPhone.
- Interpretation:
  - From macOS, the printer answers neither iAP2 detect nor raw PPVP keepalives.
  - **The receive path of `spp_listen.py` has never been seen to work**, so "printer silent" and "receive path broken" are not yet distinguished. Open/close delegate callbacks do fire.
  - A host-side HCI trace would settle this. `packetlogger convert` needs root; the PacketLogger GUI macOS trace without admin rights recorded 0 packets.
- Confidence: Confirmed (no bytes delivered to the tool); Unknown (whether the printer transmitted anything)
- Next experiment: repeat run A while the user runs a root HCI capture on the Mac.

## Experiment 006 — Mac HCI capture during SPP runs (failed control)

- Date/time: 2026-12-28T14:47:07Z – 14:48:30Z (UTC)
- Procedure: the user ran `sudo packetlogger convert -o captures/bluetooth/mac-probe-001.pklg`; meanwhile:
  - listen-only run `T144734Z`: SDP channel 2, opened, 0 bytes in 15 s.
  - `iap2-detect` run `T144752Z`: SDP channel 2 again; RFCOMM open **timed out** (`0xE00002D6`), nothing sent.
- Capture: `mac-probe-001.pklg`, 260 B, SHA-256 `14c03adeaaa89d31e7fee42df1e19bd05c7557890a84c842110c6ff66bd025e0`. It holds one Note record ("Disconnected from OS X Device") and **no HCI packets**.
- SHA-256 (`.json`): listen `3232b3a163ad235fcdb82ca906c6a256b368947416accdecd3e3d61d14fcd8ba`; iap2-detect `e7bc1b8a02a795f430dfdbe6a16b99afeb542a3c019a5d405126c06bfb754f4d`
- Interpretation: the root capture did not record HCI traffic. Possible cause: macOS also needs Apple's Bluetooth logging profile for macOS [UNVERIFIED]. The receive-path question from Exp 005 is still open.
- Confidence: Confirmed (capture empty)
- Next experiment: install the macOS logging profile and repeat, or move the test to the ESP32.

## Experiment 007 — Mac HCI capture of SPP sessions (working control)

- Date/time: 2026-12-28T14:54:46Z – 15:02Z (UTC). The macOS Bluetooth logging profile was installed and the Mac rebooted first.
- Capture: `mac-probe-002.pklg` (to 14:58:57Z), SHA-256 `def8db99a69bb7597b6d53c4674f5edc557c4efac2dfea1033636f29c3971db7`; `mac-probe-003.pklg` (from 14:59Z, still recording at the time of writing)
- Runs: `T145452Z` listen (auth timed out), `T145504Z` iap2-detect on ch 1, `T145900Z` listen on ch 2, `T145917Z` iap2-detect (open timed out)
- HCI observations (Mac is Central; LSTO set by macOS to 5000 ms):
  - Baseband, SDP, authentication with the stored link key, encryption (key size 16), L2CAP PSM 3, RFCOMM SABM/UA, parameter negotiation and MSC all completed normally on the successful runs.
  - **No RFCOMM data frame ever came from the printer.** The Mac sent the 6-byte `FF 55 02 00 EE 10` and a 255-credit frame; nothing else was sent.
  - Every session ended with `Disconnection Complete — Connection Timeout` (0x08), 7.7 s after RFCOMM open (listen) or 4.7 s after the detect frame. The printer stopped answering at the baseband level; it never sent a detach.
  - After that, pages got `Connection Complete — LMP Response Timeout` (0x22). macOS kept paging every ~30 s after the tool exited (14:59:48Z, 15:00:18Z, 15:00:49Z), until `closeConnection()` was called at about 15:00:44Z.
  - The user saw **no blue LED** during the Mac sessions. The blue LED shows when the iOS app connects.
- Interpretation:
  - `spp_listen.py`'s receive path is not at fault: there were no bytes on the air.
  - The link is up but the printer never starts an application session with the Mac, and its radio stops answering a few seconds later. The blue LED probably marks the application session, not the baseband link [INFERRED].
- Confidence: Confirmed (HCI facts); Inferred (LED meaning)
- Next experiment: power-cycle the printer, then a single listen-only session under capture, with the user watching the LED.

## Experiment 008 — Listen-only SPP after a printer power-cycle

- Date/time: 2026-12-28T15:03:48Z – 15:04:00Z (UTC); printer power-cycled by the user just before
- Run: `spp-listen-20261228T150349Z` (listen-only, SDP channel 1), captured in `mac-probe-003.pklg`
- SHA-256 (`.json`): `3daa794a2fa4dd7f1db60ccf60de9ef9f6ecb9c3ed696d4d3e1170b63933898f`
- HCI observations:
  - Same sequence as Exp 007: link, SDP, auth, encryption, RFCOMM ch 1 open at 15:03:55.206Z.
  - Encryption Key Refresh Complete at 55.299; **no RFCOMM data** from the printer.
  - `Connection Timeout` at 15:04:00.432Z, 5.2 s after RFCOMM open. With LSTO 5 s, the printer stopped answering about 0.2 s after the channel opened.
  - Printer controller: Read Remote Version reports **CSR** (manufacturer 0x000A), LMP version 0x06 (Bluetooth 4.0), subversion 0x0810.
- User observation: no blue LED.
- Interpretation:
  - A power-cycle does not change the behaviour, so it is not leftover state from earlier tests.
  - Not yet separable: (a) the printer rejects non-iOS hosts at the application layer and its radio goes quiet; (b) a link-level incompatibility between macOS and this CSR controller. A non-Apple host (ESP32) separates them.
  - ESP-IDF `master` (v6.2, `7b9cc1ac79f`) lists ESP32-S31 as a supported target of `examples/bluetooth/bluedroid/classic_bt/bt_spp_initiator`; `SOC_BT_CLASSIC_SUPPORTED` is 1 for esp32s31.
- Confidence: Confirmed (observations); cause Unknown
- Next experiment: 009, an ESP32-S31 SPP initiator, listen-only first.
