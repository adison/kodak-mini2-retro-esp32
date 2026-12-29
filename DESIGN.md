# Design: Kodak Mini 2 Retro P210R Driver

> **Historical document.** The design before the transport was known (BLE / Wi-Fi decision tree,
> Python API sketch). Superseded by [`docs/architecture.md`](docs/architecture.md) and
> [`SPEC/transport.md`](SPEC/transport.md).

## Objective

Create a verified host-side driver for the P210R, then assess whether its transport and memory requirements can be ported to ESP-Mosaico.

## Layering

```text
Camera / UI
    |
Print Job API
    |
Image Pipeline
    |  crop, rotate, color conversion, resize, encode
Protocol Session
    |  commands, framing, sequence, ACK / retry
Transport Adapter
    |  BLE GATT / Bluetooth Classic SPP / other (TBD)
Kodak Mini 2 Retro P210R
```

The transport adapter must remain replaceable until the exact transport is observed.

## Driver API (planned)

```python
class PrinterTransport:
    async def connect(self) -> None: ...
    async def disconnect(self) -> None: ...
    async def write(self, data: bytes) -> None: ...
    async def read(self, timeout: float) -> bytes: ...

class KodakP210R:
    async def connect(self) -> None: ...
    async def get_status(self): ...
    async def print_image(self, image_path: str): ...
    async def disconnect(self) -> None: ...
```

These are design targets, not implemented protocol claims.

## Discovery decision tree

1. Does the official app use BLE?
   - If yes: capture advertisements, GATT service/characteristic UUIDs, write properties, notifications, MTU, and payloads.
   - If no: inspect Bluetooth Classic services and RFCOMM/SPP.
2. Does the official app use Wi-Fi?
   - If yes: record printer IP, TCP/UDP endpoints, and transaction boundaries.
   - If no: do not assume network support.
3. Is payload encrypted or authenticated?
   - Compare repeated sessions and known plaintext image inputs.
   - Identify handshake and key derivation before attempting payload decoding.
4. Is image conversion performed by the app?
   - Compare source image dimensions/colors with captured payload size and structure.
   - Determine whether the printer expects JPEG, RGB, YCbCr, raster, or multi-pass data.

## ESP-Mosaico constraints to evaluate later

- Available Bluetooth stack and whether the required profile is supported by the actual firmware/SDK build.
- RAM/PSRAM budget for image buffers and protocol chunks.
- Image preprocessing cost and output format.
- Printer power and connection stability.
- Retry, flow-control, and print-state handling.

Do not assume that support for Bluetooth Classic in a chip datasheet means the current Mosaico firmware exposes SPP. Verify the SDK and board software first.
