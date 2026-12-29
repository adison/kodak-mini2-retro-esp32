# Runbook: P210R Protocol Discovery

> **Discovery runbook (historical).** How the protocol was found (2026-12-28/29). For porting to a new
> host, use [`docs/porting-guide.md`](docs/porting-guide.md); for the protocol, [`SPEC/`](SPEC/README.md).

## A. Record the hardware and app

Fill in `EVIDENCE_LOG.md`:
- Printer model from underside label (photo recommended; redact serial number before sharing).
- Printer firmware/version if the app exposes it.
- Official app exact name and version.
- Phone model and OS version.
- Whether the phone pairs in system Bluetooth settings or only inside the app.
- Whether the printer appears in Wi-Fi settings during a print session.

## B. macOS inventory

```bash
bash tools/macos_inventory.sh
```

This records macOS version and visible Bluetooth device/service information. macOS may not expose all profile details.

## C. BLE discovery

```bash
uv sync
uv run python tools/ble_scan.py --seconds 30
```

Run once with printer off and once with printer on. Compare:
- address / identifier
- advertised name
- service UUIDs
- manufacturer data
- RSSI

If the printer is not found, proceed to Bluetooth Classic discovery. BLE scan absence is inconclusive.

## D. Official-app transaction capture

Preferred method if an Android device is available:
1. Enable Developer options.
2. Enable **Bluetooth HCI snoop log**.
3. Turn Bluetooth off/on if the OS requests it.
4. Open Kodak's official app.
5. Connect to the P210R.
6. Print a small, distinctive test image (e.g. solid red/green/blue blocks with labels).
7. Export the Bluetooth HCI snoop log using the Android bug report workflow or the device's supported method.
8. Preserve the original capture and record its SHA-256.

Note: HCI snoop captures link-layer traffic. If the protocol is encrypted above the link layer, the application payload may remain opaque.

On macOS, Apple's PacketLogger (from the Additional Tools for Xcode package) may help capture Bluetooth traffic, depending on OS/hardware support. Do not assume it captures every relevant payload.

## D-iOS. iPhone + Mac PacketLogger capture (no Android available)

Exact menu names below are [UNVERIFIED]; adjust them to your Xcode tools version.

1. On the Mac, install **Additional Tools for Xcode** (developer.apple.com → Downloads). It contains PacketLogger.
2. On the iPhone, install Apple's **Bluetooth logging profile** (developer.apple.com → Bug Reporting → Profiles and Logs → Bluetooth for iOS). Then enable it in Settings and reboot if prompted.
3. Connect the iPhone to the Mac by USB and trust the Mac. In PacketLogger, choose File → New iOS Trace.
4. **Before opening the Kodak app**, start a host BLE scan with the printer **off**, then again with it **on**:
   `uv run python tools/ble_scan.py --seconds 30`
   Look for a name starting with `Prinics-` and service `9877e0cb-a4d5-4860-a50b-ac10d83b6967`.
5. Record each stage as a separate PacketLogger trace: app open → connect → status → print one distinctive test image → done.
6. Save each `.pklg` file under `captures/bluetooth/`, compute its SHA-256, and log it in `EVIDENCE_LOG.md` Experiment 001.

What to identify in the trace:
- **BLE:** ATT Write Command to the e0cb service. The first write should be 10 bytes; after that come writes with a 5-byte header plus up to 200 bytes. The app should read char[1] about every 600 ms.
- **SPP:** RFCOMM frames with an 8-byte header and a big-endian length. Look for type `0x05` (start), `0x08`/`0x09` pull/data pairs, and a JPEG start marker `FF D8 FF` in the first data chunk.
- **MFi (iAP2):** if neither of the above appears, look for an iAP2 link over RFCOMM. That would mean the iOS app path differs from the Android one.

Optional extra: check whether the Mac App Store lists KODAK Photo Printer under "iPhone & iPad Apps" for Apple Silicon. If it does, PacketLogger can capture the Mac's own Bluetooth traffic directly.

Lessons from Experiment 002:
- The logging profile shows **0 packets until the iPhone is rebooted**.
- PacketLogger's Save As defaults to the home folder with a timestamp name. Copy the file into `captures/bluetooth/`.
- The RFCOMM channel is usually opened before the trace starts. `pklg_extract.py` then guesses the channel from the frame structure.

## D-2. Analysis pipeline (stdlib only, read-only)

```bash
A=captures/bluetooth/analysis
uv run python tools/pklg_extract.py captures/bluetooth/ios-print-001.pklg --out $A/ios-print-001
uv run python tools/iap2_parse.py $A/ios-print-001.h00B.dlci2.tx.bin --out $A/ios-print-001.tx
uv run python tools/iap2_parse.py $A/ios-print-001.h00B.dlci2.rx.bin --out $A/ios-print-001.rx --ea-strip 3
uv run python tools/ppvp_frames.py $A/ios-print-001.tx.ea.bin --dump-payloads $A/ios-print-001.tx.frames
uv run python tools/ppvp_frames.py $A/ios-print-001.rx.ea.bin
```

The handle (`h00B`) and DLCI in the filenames come from the first command's output.

## D-3. Experiment 003: listen-only SPP from macOS

Question: does the SPP channel speak raw PPVP to a non-Apple host?
`tools/spp_listen.py` has no write path; it only records what the printer sends.

1. Turn **off Bluetooth on the iPhone**; the printer probably accepts one link at a time [INFERRED].
2. Power-cycle the printer and wait until it is idle.
3. Run (the address comes from the git-ignored trace; do not commit it):
   ```bash
   uv run python tools/spp_listen.py --address <BD_ADDR> --sdp-only      # read the Serial Port channel
   uv run python tools/spp_listen.py --address <BD_ADDR> --sdp --channel <N> --seconds 20
   ```
4. The first open may pair silently (Exp 003: no prompt). Note it in the log.
5. Result, exit code:
   - `0` with `raw PPVP: True` and `info: {'firmware': '6.4', 'type_id': 52}` → the channel speaks PPVP directly.
   - `0` with `raw PPVP: False` → something else, e.g. iAP2 `FF 55`; analyse the `.bin`.
   - `3` → opened but silent. The printer may wait for the host. Do not send guessed frames; record and discuss.
   - `2` → open failed; see the message.
6. Record the `.bin`/`.json` SHA-256 in EVIDENCE_LOG Experiment 003.

## D-4. Experiment 009: ESP32-S31 SPP probe

Firmware: `firmware/esp32s31-spp-probe/` (based on IDF `bt_spp_initiator`). Listen-only by default.

1. Put the address in `firmware/esp32s31-spp-probe/sdkconfig.printer` (git-ignored):
   `CONFIG_P210R_PRINTER_BDADDR="aa:bb:cc:dd:ee:ff"`
2. Build. S31 is a preview target; `sdkconfig.defaults` only applies when `sdkconfig` is absent:
   ```bash
   cd firmware/esp32s31-spp-probe && rm -f sdkconfig
   . ~/esp/esp-idf-master/export.sh
   idf.py --preview -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.printer" build
   idf.py --preview -p <PORT> flash
   ```
3. iPhone Bluetooth off; printer on; watch the LED.
4. Record (from the repo root), then press the board's reset button if `--reset` does not reboot it:
   ```bash
   uv run python tools/esp32_serial_log.py --port <PORT> --reset
   ```
5. Exit codes: `0` RX bytes seen, `3` finished with no RX, `4` no `DONE` line before the timeout.
6. Keepalive variant (needs approval): add `CONFIG_P210R_PROBE_KEEPALIVE3=y` to `sdkconfig.printer`, `rm sdkconfig`, rebuild.

## E. Isolate transaction stages

Capture separate sessions where possible:
1. App opens, printer idle.
2. Printer discovery.
3. Connect / authentication.
4. Status query.
5. Send image.
6. Print start.
7. Print complete / eject.
8. Disconnect.

Use a unique test image per session so payloads can be correlated.

## F. First analysis questions

- BLE or Classic SPP?
- Which service/characteristic or RFCOMM channel?
- Which side initiates the connection?
- Is there a handshake?
- Is there a device-specific token/key?
- What is the packet header?
- Are there sequence numbers, lengths, checksums?
- Does the app send a whole image or strips/chunks?
- Are ACKs or flow-control messages present?
- Are there separate commands for each 4PASS color layer?

## G. Host PoC gate

Do not write a print implementation until all of the following are known:
- transport and endpoint
- connection/handshake sequence
- minimum command set
- image payload format
- packet framing and flow control
- successful capture of one complete print job

## H. ESP-Mosaico port gate

Only after the host PoC prints successfully:
- identify exact Mosaico SDK / ESP-IDF version
- verify required Bluetooth profile is available in that build
- measure peak memory
- port the transport adapter
- retain the same protocol state machine and test vectors
