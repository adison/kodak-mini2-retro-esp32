# Kodak Mini 2 Retro (P210R) Reverse-Engineering Project

Goal: determine how the Kodak Mini 2 Retro communicates with its official app, then build a reproducible host-side proof of concept before considering an ESP-Mosaico / ESP-IDF port.

**Do not assume this printer uses the same protocol as other Kodak/Prinics models.** Transport, framing, authentication, image encoding, and command IDs are all marked unknown until captured from the P210R itself.

## Current facts vs. hypotheses

### Known from product information
- Product: Kodak Mini 2 Retro, model commonly identified as P210R.
- Printing technology: 4PASS dye-sublimation.
- Media: 53 × 86 mm class photo media.

### Not yet verified for this exact unit
- Bluetooth transport: BLE vs Bluetooth Classic SPP.
- Whether Wi-Fi is supported or used by the app.
- Pairing/authentication mechanism.
- Image payload format and compression.
- Printer command framing, chunk size, checksums, and acknowledgements.

A separate reverse-engineering note for some Prinics/Kodak printers mentions SPP and Wi-Fi TCP ports. Treat that only as a lead, **not as P210R evidence**.

## Project phases

1. **Identify the exact device**: record model label, firmware, app version, OS, and connection behavior.
2. **Observe transport**: check BLE advertisements and Bluetooth Classic pairing/service information independently.
3. **Capture an official-app print**: record the complete connection and print transaction.
4. **Decode protocol**: identify framing, state transitions, image format, chunking, and responses.
5. **Build host PoC**: only after transport and protocol are established.
6. **Port to ESP-Mosaico**: implement a transport-independent printer driver and then the verified transport.

## Quick start

Requirements:
- macOS 13+ recommended for host investigation.
- Python 3.11+.
- `uv` installed.
- Kodak Mini 2 Retro and its supported official app.
- Ideally an Android phone for Bluetooth HCI snoop capture; macOS alone may not expose all application-level Bluetooth traffic.

```bash
cd kodak-mini2-retro-re
uv sync
uv run python tools/ble_scan.py --seconds 20
```

This BLE scan is only one discovery step. **No BLE scan result does not prove the printer is not Bluetooth-enabled**; it may use Bluetooth Classic SPP.

Collect system details:

```bash
bash tools/macos_inventory.sh
```

Save output under `captures/inventory/` (the script creates a timestamped file).

## Evidence discipline

For every observation, record:
- source (official app, OS scan, packet capture, printer label, repository)
- exact printer model and firmware
- app version and phone/OS version
- timestamp
- raw capture filename and SHA-256
- interpretation confidence: confirmed / likely / unknown

Never copy protocol details from another Kodak model into the P210R driver without a capture that confirms them.

## Repository layout

```text
.
├── README.md
├── DESIGN.md
├── RUNBOOK.md
├── PROTOCOL_NOTES.md
├── EVIDENCE_LOG.md
├── pyproject.toml
├── tools/
│   ├── ble_scan.py
│   └── macos_inventory.sh
├── captures/
│   ├── inventory/
│   ├── bluetooth/
│   └── app_transactions/
└── src/kodak_p210r/
    ├── __init__.py
    ├── transport.py
    ├── protocol.py
    └── image_pipeline.py
```

## Safety / scope
- Use only your own printer and your own app/account.
- Do not attempt firmware modification or undocumented service writes during discovery.
- Keep raw captures unchanged; analyze copies.
- Do not include private keys, account credentials, or personal data in shared logs.
