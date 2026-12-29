# Protocol Notes — P210R

> **Historical document (frozen 2026-12-29).** The authoritative protocol description is now
> [`SPEC/`](SPEC/README.md). This file keeps the Android static analysis (sections A–C) and the first
> reading of the iOS capture (section D) as recorded; later experiments (EXP-009…021) superseded parts of
> it, notably the header below ("No item here is Confirmed") and open items 1–2. See
> [`EVIDENCE/evidence-index.md`](EVIDENCE/evidence-index.md) §3.

Status: static analysis (Experiment 000) **plus one live iOS print capture (Experiment 002)**.
The capture result is in section D. Section D overrides sections A–C wherever they disagree.

Confidence labels:
- **Code** — read directly in decompiled app code. It is still *not* proof of what a real P210R does.
- **Inferred** — reasoned from code semantics.
- **Unknown** — not determined.

No item here is **Confirmed** until a capture from a real P210R matches it.

Source: KODAK Photo Printer for Android v6.0.2 (`com.prinics.kodak.photoprinter`, versionCode 4900087). Decompiled with jadx 1.5.7. Provenance is in `EVIDENCE_LOG.md`, Experiment 000. File:line references point into `captures/apk/jadx_out/sources/` (git-ignored).

## Device identity

| Field | Value | Confidence |
|---|---|---|
| Product | Kodak Mini 2 Retro | |
| App model key | `P210R`, display name "Kodak MINI 2 RETRO" (`U4/a.java:130`) | Code |
| Print size | 640 × 1024 px, aspect 1.6, "2.1 x 3.4" in (`U4/a.java:130`) | Code |
| Same geometry as | M200 (MINI 2 ERA), C210R (MINI SHOT 2 RETRO, camera variant) | Code |
| Printer type id → P210R | 22–29, 12, 52, 62 (SPP) or 102 (BLE), with camera flag off (`p015b5/e.java:60-71`) | Code |
| Firmware | TBD | |
| iOS app | KODAK Photo Printer 6.0.2, bundle `com.prinics.kodak-photoprinter` | iTunes API |

## Transport — the app supports both

| Question | Observation | Confidence |
|---|---|---|
| Classic SPP | RFCOMM, UUID `00001101-0000-1000-8000-00805F9B34FB`, insecure socket (`p140s5/j.java:89,408`) | Code |
| BLE | Service `9877e0cb-a4d5-4860-a50b-ac10d83b6967` (`p140s5/g.java:87`) | Code |
| How the app chooses BLE | Device type is LE, or its name starts with `Prinics-` (`P2PService.r()`) | Code |
| Which one a real P210R uses | **Classic**: SPP record plus iAP2 over RFCOMM. See section D. | Confirmed (Exp. 002) |
| iOS constraint | An iOS app cannot open SPP without MFi/External Accessory. If the iPhone app prints, then either P210R supports BLE or it is an MFi accessory. | Inferred |
| Wi-Fi | Wi-Fi permissions and netty are present, but no P210R link was found | Unknown |

## A. SPP framing (`p140s5/m.java`)

Both directions use the same 8-byte header (builder: `m.java:334-372`):

| Off | Len | Meaning | Confidence |
|---:|---:|---|---|
| 0 | 1 | message type | Code |
| 1 | 1 | param1 | Code |
| 2 | 1 | param2 | Code |
| 3 | 1 | always `0x00` from host; param3 from printer | Code |
| 4 | 4 | payload length, uint32 **big-endian** | Code |
| 8 | N | payload | Code |

- No magic bytes, no checksum, no CRC.
- The host writes in 2048-byte slices, with `sleep(1ms)` after each (`p103n2/b.java:128-139`).
- Only one outgoing frame can be pending at a time.

### Host → printer commands

| Type | p1 | p2 | Payload | Purpose | Confidence |
|---|---|---|---|---|---|
| `0x05` | copies | 0 | 12 B: [0..3] image length BE, [4..7] job token (types 52/72+ only, otherwise 0), [8..11] 0 | start print | bytes: Code; purpose: Inferred |
| `0x07` | handle from ACK | 0 | — | begin transfer (after ACK of 0x05) | Inferred |
| `0x09` | echo of request p1 | echo of request p2 | `image[off : off+len]` | image data, answering a type-8 request | Code |
| `0x01` | 0 | 0 | — | acknowledge completion (after status 4/6) | Inferred |
| `0x02` | 1 | `0x25` | — | reply to the info frame | Code; meaning Unknown |
| `0x03` | 0 | 0 | — | keepalive / status poll (resume-capable types only) | Inferred |
| `0x0B` | 0 | 0 | — | cancel | Inferred |
| `0x64` / `0x65` | 1 | 0 | — | session hello / bye | Inferred |
| `0x10` / `0x12` | `0x2F` | `0xC7` | — | firmware update. **Never send.** | Code |

### Printer → host

**Info frame** (type number Inferred to be 2):
- `[3]` = printer type id
- `[1]`, `[2]` = firmware major, minor
- `body[0]==1` = camera model
- `body[1..2]` BE = battery raw value (thresholds 708…765 ≈ 7.08–7.65 V) [Inferred]

**Data request, type 8** (Code):
- `body[0..3]` = offset BE, `body[4..7]` = length BE.
- The printer drives the transfer by pulling chunks; it chooses the chunk size.
- Watchdog: about 30 s per request, 300 s for type id 12.

**Status frame** (type number Inferred to be 4). `p1` means:

| p1 | Meaning | Extra fields |
|---|---|---|
| 1 | ready → host sends `0x05` | |
| 2 | busy / transferring | |
| 3 | printing | `body[7]` = pass: 0 Y, 1 M, 2 C, 3 overcoat (4PASS) |
| 4 | recoverable error | `p2` = error code |
| 5 | fatal error | |
| 6 | done | |
| 8 | Unknown | |

**Error codes** (`p032d5/G1.java:19-50`):

| Code | Meaning |
|---|---|
| 4 | paper jam / paper error |
| 20, 28 | change cartridge |
| 21 | check paper |
| 22 | insert cartridge |
| 23 | paper tray not recognized |
| 40 | remove photo |
| 41 | low battery |
| 42 | temperature warning |
| 44 | mode error |
| 45 | warming up |
| 46 | temperature failure |
| 47 | low-temperature failure |
| 20/22/28 with p3==2 | pickup fail |

### SPP sequence (Inferred)

```text
RFCOMM connect
  ← info (type id, fw, battery)        → 0x02/1/0x25
  ← status 4/1 ready                   → 0x05 copies, len
  ← ACK(5, handle)                     → 0x07 handle
  loop: ← 8 (off, len)                 → 0x09 data
  ← 4/3 passes Y→M→C→overcoat
  ← 4/6 done                           → 0x01 ; 0x65 on close
```

Reliability caveat: the dispatch switch in `m.run()` decompiled badly. The mapping between message types 1, 2 and 4 and their handlers was cross-checked by semantics, not read directly from the code.

## B. BLE framing (`p140s5/g.java:350-404`)

**GATT layout** (Code):
- Write: characteristic index **0** of service `…e0cb`, WRITE_NO_RESPONSE. The code picks it by index, so its UUID is Unknown.
- Status: characteristic index **1**, polled with `readCharacteristic` every 600 ms. No notify, no CCCD.
- `…e0ce` and `…e0cf` are read once after connect; the values are never used.
- Connection setup: `requestMtu(512)`, connection priority HIGH, TRANSPORT_LE.

**Packets** (Code):

| Packet | Bytes |
|---|---|
| print start (10 B) | `L2 L1 L0 00 00 00 CC 00 00 00`, where L = JPEG length (24-bit BE), CC = copies |
| data chunk | `O2 O1 O0 N1 N0` + N bytes, where O = offset (24-bit BE), N = length (16-bit BE) |
| resume | `00 00 00 00 00 01 00 00 00 00` |
| firmware (type 2/3/4) | **Never send.** |

**Flow control:**
- Chunk payload = `max(20, min(200, MTU-8))` bytes.
- The next chunk is sent only after the local `onCharacteristicWrite` callback. The printer does not ACK chunks.

**Status record** (read from characteristic 1):

| Byte | Meaning | Confidence |
|---|---|---|
| [0] | model; P210R = 2 | Code |
| [1] | state: 0 idle, 1 printing | Inferred |
| [3] | error: 10 temperature wait, 12 size error → resend, 7/8 job failed | |
| [6..7] | BE value; the app waits while it is ≥ 55 (probably head temperature) | Inferred |
| [8].[9] | firmware version | Code |
| [12] | variant flag | Code |

## C. Image payload (`libprinics_ip.so`, `Prepare.prepare`)

| Field | Value | Confidence |
|---|---|---|
| Payload format | baseline JPEG, 3-channel RGB | Code (native) |
| Dimensions | 640 × 1024, no rotation applied | Code (native) |
| Quality | 97 from the built-in INI (the Java argument 90 is ignored). The app lowers quality if the file is ≥ 1 MiB. | Code (native) |
| Processing | composite on white → resize/crop → sharpen (high-pass, USM) → THC | Code (native) |
| Color LUT | 33³ 3D LUT + 1D LUT, **only in mode ≥ 1, i.e. BLE**. The SPP path (mode 0) sends the image without a LUT. | Code (native) |
| Color space sent | RGB. RGB→YMC conversion is presumably done in printer firmware. | Inferred |
| BLE padding | zero-pad to 33792 B minimum; 1 MiB maximum | Code |
| SPP | sends the file bytes unchanged | Code |

## Security

No cipher, hash, XOR or CRC was found in the SPP or BLE paths (grep). The job token in `0x05` is a random int used to identify a job for resume; it is not authentication. Bluetooth link-layer pairing is still Unknown.

## D. Observed on the wire — iOS app 6.0.2, Experiment 002

Source: `captures/bluetooth/ios-print-001.pklg`. Parsed with `tools/pklg_extract.py` → `tools/iap2_parse.py` → `tools/ppvp_frames.py`. All items below are **Confirmed** for this unit unless marked otherwise.

### Transport

| Item | Observation |
|---|---|
| Link | Bluetooth Classic BR/EDR, bonded in iOS Settings. No BLE advertisement was seen from the printer. |
| Device name | `Kodak Instant - XXXX`, where XXXX = last 2 bytes of the BD_ADDR |
| SDP | Record "Serial Port" (UUID 0x1101, handle `0x0001000F`): RFCOMM channel **1** in the iOS trace, **2** when queried from macOS (Exp 003). The channel is not fixed; always read it from SDP. Apple iAP2 record (`00000000-deca-fade-deca-deafdecacaff`) on RFCOMM channel 15. |
| iOS path | iAP2 over RFCOMM DLCI 2. **MFi authentication** (certificate + challenge). EA protocol `com.prinics.ppvp3`. |
| iAP2 sessions | 10 = control, 11 = External Accessory. All checksums valid. |
| Quirk | Every printer→host EA packet carries one extra `0x00` after the 2-byte EA session id. Host→printer packets do not. |
| iAP2 identification | model `P210R`, manufacturer `Prinics`, firmware `1.02.0`, hardware `1.0.0` |
| PPVP info frame | firmware `6.4`, printer type id **52** |

Implication for ESP32 [INFERRED]:
- Use plain SPP to the "Serial Port" record (channel from SDP) and send PPVP frames directly. This is the Android path and needs no MFi.
- **Confirmed (Exp 009)**: the SPP channel speaks raw PPVP to an ESP32-S31 host. The printer sends `0x64` p1=0 first. A macOS host gets nothing on this channel. **Confirmed (Exp 020, 020B)**: the printer picks its mode from the host address OUI. Towards an Apple OUI it is silent on the Serial Port channel and the link times out; on its iAP2 record (UUID `00000000-deca-fade-deca-deafdecacaff`, RFCOMM 15 from the Mac) it sends iAP2 detect `FF 55 02 00 EE 10` once a second. An ESP32 with an Apple OUI address gets the same silence; with a new Espressif-OUI address it gets `64 00` at once.

### PPVP framing

The 8-byte header from section A is **confirmed in both directions**: type, p1, p2, p3, then length as u32 big-endian. Nothing failed to parse: 132 printer→host frames and 119 host→printer frames.

### Print transaction (one copy; a cartridge error occurred mid-job)

| t (s) | Dir | Frame | Meaning |
|---:|---|---|---|
| — | ← | `02 06 04 34` + 32 B | info: fw 6.4, type id 0x34 = 52; body[1..2] = battery |
| — | → | `02 01 03 00` | info reply. **iOS uses p2 = 0x03** (Android static analysis showed 0x25). |
| — | → / ← | `03 00 00 00` / `04 01 BB BB` + 1 B | keepalive ↔ status *ready*. BB BB = battery raw BE (0x02F7 ≈ 759). The 1-byte body is 0x0E–0x0F idle and 0x25 after printing, probably head temperature in °C [INFERRED]. |
| 0.00 | → | `05 01 00 00` + 8 B | start print, copies = 1. Body = image length BE (0x9000) + job token. **8 bytes on iOS**, not 12. |
| 0.00 | ← | `01 05 01 00` | ACK of command 5 |
| 0.11 | → | `07 00 00 00` | begin transfer (p1 = p3 of the ACK) |
| 0.14 | ← | `08` body `00000000 00007800` | pull offset 0, length 30720 |
| | → | `09` + 30720 B | data |
| | ← | `08` body `00007800 00001800` | pull offset 30720, length 6144 |
| 1.24 | → | `09` + 6144 B | data; transfer complete (~30 KB/s) |
| 1.27 | ← | `04 03 01 01` body[7] = FF, 05, 06 | printing, pre-pass stages |
| 23.6 | ← | `04 04 14 00` | **error 20 = change cartridge** ("請檢查墨水匣") |
| 62.5 | ← | `04 04 16 00` | **error 22 = insert cartridge** (cartridge removed) |
| ~172 | ← | `04 03 01 01` body[7] = 0, 1, 2, 3 | resumed **without re-transfer**: passes Y → M → C → overcoat |
| 250.7 | ← | `04 06 00 00` | done (about 79 s after the cartridge was reinserted) |
| | ← | `02 …` body[4..7] = job token | info echoes the last job token |

Other observations:
- Type `0x32` frames: p1 = 15 or 19, p2 = 60, p3 = 65. Probably a temperature reading with two thresholds [GUESS].
- The iOS app did **not** send `0x01`, `0x0B`, `0x64` or `0x65` in this capture.
- ESP32 replay (Exp 013) **printed**. The pull size is the printer's choice: 0x8000 + 0x1000 to the ESP32, 0x7800 + 0x1800 to iOS. A second `08` can arrive before the first answer is complete.
- When the transfer stalled (Exp 013 attempt 1), the printer sent `65 01 00 00` about 110 s later; this is probably giving up on the job [INFERRED].

### Image payload

| Field | Observed |
|---|---|
| Format | Baseline JPEG (SOF0), JFIF, no ICC profile, 4:4:4, DQT values 1–2 (quality ≈ 97) |
| Size | 640 × 1024, 36 276 B. Zero-padded to 36 864 B (0x9000), which is a 1 KiB multiple. The length in `0x05` is the padded length. |
| Orientation | **Rotated 180°** compared with the source image (iOS app). The printer does not rotate: JPEG row 0 is printed at the edge that leaves the printer first (Exp 013, user check) |
| Levels | Decoded with `sips`, full scale stays 255 (Exp 014a). The earlier "233–235 / tone processing" note had no recorded evidence and is withdrawn. |

## Open items

1. SPP from a non-Apple host: **raw PPVP confirmed** (Exp 009, ESP32-S31). The printer opens with `64 00 00 00 00 00 00 00` 1 ms after RFCOMM open; the Android app answers `64 01 …` [INFERRED]. From macOS the printer stays silent and its radio drops (Exp 003–008); the cause is the Apple OUI of the host address (Exp 020B, Confirmed). Exp 010: host reply `64 01 …` makes the printer send the `0x02` info frame (fw 6.4, type 52) 16 ms later. Blue LED turns on at the hello reply and off at close (Exp 012, Likely). Next: info reply + keepalive (Exp 011).
2. Does the printer accept a JPEG from a non-Prinics encoder? Exp 014a: the S31 hardware encoder at quality 97 gives the **same tables** as the iOS file; only the segment layout and an extra COM differ. Print acceptance is still untested.
3. ~~Is the 180° rotation required?~~ Answered (Exp 013): the printer prints the JPEG as sent, with row 0 at the edge that exits first. The app pre-rotates 180°, so the source image reads upright when the exit edge is held at the bottom [INFERRED]. Our encoder must also rotate 180° to match the app.
4. What do status body[0] (1 byte), body[7] values 5 and 6, and the type `0x32` fields mean?
5. BLE path (section B) was not observed on this unit; it is probably used by other models only.
