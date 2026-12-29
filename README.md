# Kodak Mini 2 Retro (P210R) — Bluetooth protocol specification and reference driver

An evidence-based specification of the Bluetooth protocol of the **Kodak Mini 2 Retro (P210R)** photo
printer, and a working reference implementation on **ESP-Mosaico (ESP32-S31)**: a camera that takes a
photo, shows it on its touch screen, and prints it after you confirm, with no phone in between.

> 繁體中文：規格 [`SPEC/zh-TW/`](SPEC/zh-TW/README.md)、連線說明書 [`P210R_BLUETOOTH_GUIDE.md`](P210R_BLUETOOTH_GUIDE.md)、
> 文章 [`docs/ARTICLE_zh-TW.md`](docs/ARTICLE_zh-TW.md)、名詞表 [`docs/GLOSSARY_zh-TW.md`](docs/GLOSSARY_zh-TW.md)。

Not affiliated with Kodak or Prinics. "Kodak" is a trademark of its owner. Built for interoperability with
a printer I own; see [Scope and safety](#scope-and-safety).

## Start here

| You want to… | Read |
|---|---|
| Understand the protocol | [`SPEC/README.md`](SPEC/README.md) → [`SPEC/protocol-overview.md`](SPEC/protocol-overview.md) |
| Print from another MCU or OS | [`docs/platform-requirements.md`](docs/platform-requirements.md) → [`docs/porting-guide.md`](docs/porting-guide.md) |
| See how the code is organized and where it should go | [`docs/architecture.md`](docs/architecture.md) |
| Build the ESP32 camera printer | [`firmware/p210r-camera/README.md`](firmware/p210r-camera/README.md) |
| Check the evidence behind a claim | [`EVIDENCE/evidence-index.md`](EVIDENCE/evidence-index.md) |
| Run or add tests | [`docs/test-strategy.md`](docs/test-strategy.md), [`tests/vectors/`](tests/vectors/README.md) |
| Edit the documentation | [`docs/documentation-maintenance.md`](docs/documentation-maintenance.md) |
| Know what is wrong or missing | [`docs/repository-audit.md`](docs/repository-audit.md), [`TODO.md`](TODO.md) |

**`SPEC/` is the authority.** The firmware is a reference implementation; older notes
(`PROTOCOL_NOTES.md`, `DESIGN.md`, `RUNBOOK.md`) are kept as history.

## Status (tag v0.1)

| Part | State | Evidence |
|---|---|---|
| Transport | Bluetooth Classic SPP; RFCOMM channel read from SDP every time (1 or 2) | EXP-003, 009, 010 |
| Pairing | SSP "just works" on the first link; the printer authenticates later links with the stored key; stale key → remove bond → re-pair | EXP-009, 021 |
| Framing | PPVP: 8-byte header (type, p1, p2, p3, length u32 BE) + body, no checksum | EXP-002 |
| Handshake, keepalive, print job, status | Decoded from the official iOS app; reproduced byte for byte from the ESP32 | EXP-002, 009–013 |
| Image | Baseline JPEG 640×1024 4:4:4, zero-padded to 1 KiB; the printer pulls it in chunks it chooses and does not rotate it | EXP-002, 013, 016 |
| ESP32 camera app | Prints real photos (176 KB job, colour OK, correct orientation) | EXP-016, 021 |
| Apple hosts | Plain SPP does not work: the printer switches to iAP2 for an Apple OUI host. The iPhone app works over iAP2 + MFi | EXP-020, 020B |
| Tested units | **One** printer (firmware iAP2 1.02.0 / PPVP 6.4) | [`SPEC/compatibility.md`](SPEC/compatibility.md) |

## How a print works (short)

```text
host                                printer
  ── RFCOMM open ───────────────────▶
  ◀──────────────────────── 64 00     hello
  ── 64 01 ─────────────────────────▶
  ◀──────────────────────── 02 ..     info (fw, type id, battery)
  ── 02 01 03 00 ───────────────────▶
  ◀──────────────────────── 04 01     ready      (host sends 03 keepalives)
  ── 05 (length, token) ────────────▶
  ◀──────────────────────── 01 05 01  ack
  ── 07 ────────────────────────────▶
  ◀──────────────────────── 08 off,len  pull     (repeats; printer picks the size)
  ── 09 + JPEG bytes ───────────────▶
  ◀──────────────────────── 04 03 ..  stages: prepare, Y, M, C, overcoat
  ◀──────────────────────── 04 06     done
```

Full sequence, timings and abnormal cases: [`SPEC/handshake.md`](SPEC/handshake.md),
[`SPEC/print-job.md`](SPEC/print-job.md), [`SPEC/state-machine.md`](SPEC/state-machine.md).

## Repository layout

| Path | What |
|---|---|
| `SPEC/` | Protocol specification (English, authoritative) and `SPEC/zh-TW/` translation |
| `EVIDENCE/` | Index of experiments, traceability table, capture inventory |
| `EVIDENCE_LOG*.md` | The experiment records themselves (000–021), with capture hashes |
| `docs/` | Architecture, porting guide, platform requirements, test strategy, audit, maintenance, zh-TW article and glossary |
| `firmware/p210r-camera/` | Camera printer app (reference application) |
| `firmware/components/p210r_spp/` | PPVP session and job state machine, SPP writer, JPEG normalizer (shared) |
| `firmware/esp32s31-spp-probe/` | Minimal SPP probe used for the experiments |
| `firmware/third_party/esp-mosaico-bsp/` | Board support package (git submodule, Apache-2.0, not modified) |
| `tools/` | Capture analysis (PacketLogger extraction, PPVP / iAP2 parsers), SPP listener, JPEG compare, serial logger, vector extraction, doc checker |
| `tests/` | Host tests (Python + host-compiled C) and golden vectors in `tests/vectors/` |
| `src/kodak_p210r/` | Placeholders from the planning phase; **no protocol code** |
| `PROTOCOL_NOTES.md`, `DESIGN.md`, `RUNBOOK.md` | Historical: Android static analysis, first design, discovery runbook |
| `WORKLOG.md`, `TODO.md` | How the work went (including mistakes); open work |

Raw captures (`captures/`), the printer address and serial number are kept out of git.

## Quick start

Host tests (no hardware):

```bash
uv sync
uv run python -m unittest discover -s tests      # needs a C compiler for the host-C tests
```

Camera app (ESP-IDF with ESP32-S31 support):

```bash
git clone --recurse-submodules https://github.com/adison/kodak-mini2-retro-esp32
cd kodak-mini2-retro-esp32/firmware/p210r-camera
. ~/esp/esp-idf-master/export.sh
idf.py --preview set-target esp32s31
idf.py --preview build                            # dry run: nothing is sent to the printer
```

Printing is off by default; build with the `sdkconfig.print` overlay to print. Flashing and the overlay
are described in [`firmware/p210r-camera/README.md`](firmware/p210r-camera/README.md).

## Hardware used

- Kodak Mini 2 Retro (P210R) printer with its 53 × 86 mm cartridge paper.
- ESP-Mosaico board V1.2 (ESP32-S31, PSRAM, 480×480 touch AMOLED).
- Mosaico camera module (SC101IOT) in the **left** slot; optional Interaction module in the right slot.

## Scope and safety

- Only behaviour seen in captures is replayed. Firmware-update commands (`0x10`, `0x12`) are listed in
  `SPEC/messages.md` only as **never send**.
- Each print uses a sheet; the app asks for confirmation every time.
- Do not give the host an Apple OUI Bluetooth address: the printer then ignores SPP.
- Use your own printer. No app binaries, certificates, link keys or account data are included.

## License

MIT, see [`LICENSE`](LICENSE). The BSP submodule keeps its own Apache-2.0 license.
