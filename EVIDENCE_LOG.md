# Evidence Log

Use one section per experiment. Preserve original capture files.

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
