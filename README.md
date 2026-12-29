# Kodak Mini 2 Retro (P210R) — protocol notes and an ESP32 camera printer

Reverse-engineered Bluetooth protocol of the **Kodak Mini 2 Retro (P210R)** photo printer,
plus an **ESP-Mosaico (ESP32-S31)** camera app: take a photo, check it on the touch screen,
confirm, and print, with no phone in between.

> 繁體中文：連線說明書 [`P210R_BLUETOOTH_GUIDE.md`](P210R_BLUETOOTH_GUIDE.md)、
> 文章 [`docs/ARTICLE_zh-TW.md`](docs/ARTICLE_zh-TW.md)、名詞表 [`docs/GLOSSARY_zh-TW.md`](docs/GLOSSARY_zh-TW.md)。

Not affiliated with Kodak or Prinics. "Kodak" is a trademark of its owner. Built for
interoperability with a printer I own; see [Scope and safety](#scope-and-safety).

## Status

| Part | State |
|---|---|
| Transport | Bluetooth Classic SPP (RFCOMM channel from SDP; it changes between 1 and 2) |
| Framing | PPVP: 8-byte header (type, p1, p2, p3, length u32 BE) + payload |
| Handshake, keepalive, print job, status | Decoded from official-app captures; replayed from the ESP32 |
| Image | Baseline JPEG, 640×1024, 4:4:4, rotated 180°; the printer pulls it in chunks |
| ESP32 camera app | Prints real photos (colour OK, no stripes) |
| Printer search | Bluetooth inquiry by name, saved in NVS; re-pairs by itself if the stored key is stale (Exp 021) |
| Apple hosts | Plain SPP does not work: the printer picks iAP2 for any host with an Apple OUI (confirmed, Exp 020/020B). The iPhone app works over iAP2 |

The full evidence trail (20 experiments, with capture hashes) is in the evidence logs.

## How a print works (short)

```
host                                printer
  ── RFCOMM open ───────────────────▶
  ◀──────────────────────── 64 00     hello
  ── 64 01 ─────────────────────────▶
  ◀──────────────────────── 02 ..     info
  ── 02 01 03 ──────────────────────▶
  ◀──────────────────────── 04 01     ready      (host sends 03 keepalives)
  ── 05 (job header) ───────────────▶
  ◀──────────────────────── 01 05 01  ack
  ── 07 ────────────────────────────▶
  ◀──────────────────────── 08 off,len  pull     (repeats)
  ── 09 + JPEG chunk ───────────────▶
  ◀──────────────────────── 04 03 ..  pass Y/M/C/overcoat
  ◀──────────────────────── 04 06     done
```

Details: [`P210R_BLUETOOTH_GUIDE.md`](P210R_BLUETOOTH_GUIDE.md) (zh-TW),
[`PROTOCOL_NOTES.md`](PROTOCOL_NOTES.md), [`docs/BT_FLOW_SUMMARY.md`](docs/BT_FLOW_SUMMARY.md) (Mermaid diagram).

## Hardware

- Kodak Mini 2 Retro (P210R) printer and its 53 × 86 mm cartridge paper.
- ESP-Mosaico board (ESP32-S31, PSRAM, 480×480 touch AMOLED).
- Mosaico camera module (SC101IOT) in the **left** slot.
- Optional: Mosaico Interaction module (buttons, PIR, light sensor, LEDs) in the right slot.

## Repository layout

| Path | What |
|---|---|
| `firmware/p210r-camera/` | Camera printer app: preview → shoot → review → confirm → print |
| `firmware/esp32s31-spp-probe/` | Minimal SPP probe used for the experiments (listen, reply rules, replay) |
| `firmware/components/p210r_spp/` | PPVP framing, handshake and print-job state machine (shared) |
| `firmware/third_party/esp-mosaico-bsp/` | Board support package (git submodule, Apache-2.0) |
| `tools/` | macOS capture and analysis: PacketLogger `.pklg` extraction, PPVP / iAP2 parsers, SPP listener, JPEG compare, ESP32 serial logger |
| `src/kodak_p210r/` | Early placeholders from the planning phase (the working protocol code is in `firmware/components/p210r_spp/`) |
| `tests/` | Python and host-C tests (`uv run python -m unittest discover -s tests`) |
| `EVIDENCE_LOG*.md` | Every experiment: setup, observation, hashes, confidence |
| `WORKLOG.md` | How the work went, step by step, including mistakes |
| `TODO.md` | Open work |

Raw captures (`captures/`) and the printer address are kept out of git.

## Build and flash the camera app

Needs ESP-IDF with ESP32-S31 support (`idf.py --preview`).

```bash
git clone --recurse-submodules <this repo>
cd firmware/p210r-camera
. ~/esp/esp-idf-master/export.sh
idf.py --preview set-target esp32s31
idf.py --preview build
# Download mode: board off, hold BOOT, press POWER, release BOOT after ~2 s
cd build && python -m esptool --chip esp32s31 -p /dev/cu.usbmodemXXXX \
    --before no-reset --after watchdog-reset write-flash @flash_args
```

`CONFIG_P210R_CAM_PRINT_ENABLED` is off by default (dry run: the JPEG is built and dumped
over USB, nothing is sent). Turn it on in `menuconfig` to really print.

## Host tools

```bash
uv sync
uv run python -m unittest discover -s tests
uv run python tools/spp_listen.py --help
```

## Scope and safety

- Only the printer's own documented behaviour seen in captures is replayed. Firmware-update
  commands are never sent and are not documented here.
- Each print uses a sheet; the app asks for confirmation every time.
- Do not set the ESP32's Bluetooth address to an Apple OUI: the printer then ignores SPP.
- Use your own printer. No app binaries, certificates or account data are included.

## License

MIT, see [`LICENSE`](LICENSE). The BSP submodule keeps its own Apache-2.0 license.
