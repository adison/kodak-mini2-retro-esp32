# P210R camera printer (ESP-Mosaico + SC101IOT)

Takes a photo with the Mosaico camera module, shows it on the touch screen,
and prints it on the Kodak Mini 2 Retro (P210R) when you tap PRINT. Bluetooth
is used only while printing: tapping PRINT opens SPP, prints, and closes it.

## Hardware
- ESP-Mosaico board V1.2 (ESP32-S31, 16 MB PSRAM), 2.16" 480x480 touch AMOLED.
- Mosaico camera module V1.4 (SC101IOT, 1280x720 UYVY) in the **left** slot.
- The camera uses GPIO33, so USB Serial/JTAG is off. Logs go to the TinyUSB
  CDC port on the Type-C connector (`/dev/cu.usbmodem*`).

## Screen
| State | Left bar | Right bar |
|---|---|---|
| Live preview | `READY` | `SHOOT` (the AI key also shoots) |
| Photo review | `RETAKE` (the AI key also retakes) | `PRINT` |
| Confirm print | `CANCEL` button bottom-left (back to review) | `CONFIRM` button bottom-right (prints; uses 1 sheet). The AI key does nothing here. |
| Printing | stage banner (HANDSHAKE, SENDING n%, PRINTING Y/M/C, OVERCOAT, DONE) | none |
| Result | result text | `OK` |

The preview shows exactly the printed area (5:8, 280x448 on screen).

## Image pipeline (`main/cam.c`)
1. Centre crop of 1024x640 from the 1280x720 sensor frame.
2. PPA rotates it 90° counter-clockwise (`P210R_CAM_ROTATION`) into 640x1024 RGB888,
   with no scaling. 270° (the BSP example's value) showed the scene turned 180°.
   `P210R_CAM_MIRROR` (off) would flip left/right.
3. Rotate 180° (`P210R_CAM_PRINT_ROTATE_180`, on), as the iOS app does, so the print
   held the usual way is upright.
4. Hardware JPEG encode: 4:4:4, quality from `P210R_CAM_JPEG_QUALITY` (97 gives the
   iOS quantization tables, Exp 014a; 85 printed fine in Exp 016).
5. `jpeg_normalize()` rewrites the header to the iOS layout (one DQT, one DHT,
   no COM). Then the file is zero-padded to a multiple of 1 KiB.

## DVP receive timing (Exp 022)
The app samples the camera data on the **inverted** PCLK edge (`CONFIG_P210R_CAM_PCLK_INVERT=y`,
`pclk_tune.c`). On the normal edge, 17.7% of frames had a one-byte phase slip (rainbow stripes). Inverted,
the sweep had 0% and a later check 0.7%. `uyvy_check` still drops the frames that slip anyway.
To measure again, set `CONFIG_P210R_CAM_PCLK_SWEEP=y`: the log gets `SWEEP` lines per setting and a
`SWEEP_SUM` table. The SC101IOT delay register 0x3640 reads back 0 after a write, so
`CONFIG_P210R_CAM_PCLK_DELAY` has had no effect so far.

## Build and flash
```sh
. ~/esp/esp-idf-master/export.sh
idf.py --preview reconfigure build                                      # dry run
idf.py --preview -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.print" reconfigure build   # prints
# board in ROM download mode: board off, hold BOOT, press POWER, release BOOT after ~2 s
cd build && python -m esptool --chip esp32s31 -p /dev/cu.usbmodem2101 \
  --before no-reset --after watchdog-reset write-flash @flash_args
```

## Dry run first
`CONFIG_P210R_CAM_PRINT_ENABLED` is **off** by default. In that mode, tapping
PRINT builds the job and dumps it as `JPEG` lines on the USB console, and
nothing goes to the printer. Check the job on the Mac:
```sh
uv run python tools/esp32_serial_log.py --port '/dev/cu.usbmodem*' --timeout 120 --experiment 015a
uv run python tools/jpeg_compare.py captures/bluetooth/analysis/ios-print-001.job.jpg \
  captures/esp32/<that log>.log --out-jpg captures/esp32/exp015a-camera-job.jpg
```
The app never prints a `DONE` line, so the logger exits with code 4 when its
timeout ends. That is expected; the outputs are still written.

To really print, build with the `sdkconfig.print` overlay. Each CONFIRM uses one sheet.

## Printer connection
- Pairing is automatic: the first link pairs with SSP "just works" (no PIN) and both sides
  keep the key. If the printer refuses the link right after SDP (stale key, Exp 021), the app
  removes the bond and retries once, which pairs again. No printer address is built in.
- At CONFIRM the app uses the printer saved in NVS. If none is saved, it runs a Bluetooth
  search (~8 s) for names starting with "Kodak Instant":
  - one found: it is used and saved, with no question;
  - several found: a list (up to 3, labelled by the name suffix such as `73D3`);
  - none found: `NO PRINTER / TURN PRINTER ON`, and no sheet is used.
- If the saved printer cannot be reached (no SPP link, so nothing was sent), the app
  searches again and retries once. If the link opened and the job then failed, it does
  not retry, so a photo is never printed twice by accident.

## Code
- `main/app_main.c`: state machine and USB console.
- `main/cam.c`: camera, PPA and JPEG encoding.
- `main/ui.c`: screen drawing and touch input.
- `main/bt_link.c`: Bluedroid SPP. It runs SDP, connects, runs `print_run()`
  and disconnects. The Bluetooth stack starts at the first print.
- `../components/p210r_spp/`: shared with the probe firmware. It holds the SPP
  writer, the print state machine, the JPEG normalizer and the logging helpers.
- BSP: `../third_party/esp-mosaico-bsp`, a git submodule pinned at `1179a07`.
