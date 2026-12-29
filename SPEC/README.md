# P210R protocol specification

This directory is the **authoritative description** of how a host talks to the Kodak Mini 2 Retro (P210R)
printer over Bluetooth Classic SPP. The ESP32 firmware in `firmware/` is a reference implementation; when
the firmware and this specification disagree, the disagreement is recorded in
[`../docs/repository-audit.md`](../docs/repository-audit.md) and resolved with evidence, not by assumption.

繁體中文譯本：[`zh-TW/`](zh-TW/README.md)（以英文版為準）。

## Documents

| File | Content |
|---|---|
| [protocol-overview.md](protocol-overview.md) | Printer identity, layers, one print transaction end to end |
| [transport.md](transport.md) | Bluetooth Classic, SDP, RFCOMM, pairing, host address (Apple OUI) |
| [framing.md](framing.md) | PPVP frame format, stream reassembly, malformed input |
| [messages.md](messages.md) | Message catalogue: every known type, direction, layout, evidence |
| [handshake.md](handshake.md) | Session start, info, ready, keepalive, close |
| [state-machine.md](state-machine.md) | Host session state machine (observed and proposed transitions) |
| [print-job.md](print-job.md) | Start, ACK, printer-driven pulls, passes, done; size terminology |
| [image-format.md](image-format.md) | JPEG requirements vs encoder choices |
| [errors.md](errors.md) | Printer error codes and session failures |
| [compatibility.md](compatibility.md) | What was tested, what was not |

Evidence: [`../EVIDENCE/`](../EVIDENCE/README.md). Test vectors: [`../tests/vectors/`](../tests/vectors/README.md).

## Confidence labels

Every claim carries exactly one label.

| Label | Meaning |
|---|---|
| **CONFIRMED** | Directly verified on the real printer: byte-level capture or a hardware run, with the result checked (repeated, or unambiguous by construction). |
| **OBSERVED** | Seen directly on the real printer, but only once or not isolated from other causes. |
| **INFERRED** | Concluded from other evidence; not observed directly. |
| **HYPOTHESIS** | A proposed explanation that has not been tested. |
| **UNKNOWN** | Not enough information. |
| **SUPERSEDED** | Replaced by newer evidence; kept for history with a pointer to the replacement. |

## Evidence sources

The label says how sure we are; the **source** says where the claim comes from. Android static analysis
is never proof of printer behaviour on its own.

| Source tag | Meaning | Experiments |
|---|---|---|
| `android-static` | Decompiled official Android app 6.0.2 (jadx); not run against the printer | EXP-000 |
| `ios-capture` | PacketLogger trace of the official iOS app 6.0.2 printing | EXP-002 |
| `mac-host` | macOS host (IOBluetooth, HCI captures) | EXP-003…008, EXP-020 |
| `esp32-hw` | ESP32-S31 host on real hardware, serial logs with RX/TX bytes | EXP-009…021 |
| `user-visual` | A person looked at the printer or the print | as noted |
| `impl` | Behaviour of the reference implementation only (not a printer property) | file:line |

Experiment IDs (`EXP-NNN`) map to the historical evidence-log headings in
[`../EVIDENCE/evidence-index.md`](../EVIDENCE/evidence-index.md).

## Conventions

- Byte values are hexadecimal without prefix inside frames (`64 00 00 00`), with `0x` in prose (`0x64`).
- "Host" is the device that prints (ESP32, phone); "printer" is the P210R.
- `←` printer to host, `→` host to printer.
- Multi-byte integers in PPVP are **big-endian**.
- Header fields are named `type`, `p1`, `p2`, `p3`, `len`; the bytes after the header are the `body`.
- Offsets inside a body are written `body[i]` (0-based) or `body[i..j]` (inclusive).

## Scope and safety

- Firmware-update messages (`0x10`, `0x12`; BLE types 2/3/4) exist in the Android app. They are listed only
  so that nobody sends them. **Never send them.**
- A host should send only the frames listed as host-sent in [messages.md](messages.md). Effects of other
  frames are unknown.
- Every print consumes a sheet; test without printing where possible (see
  [`../docs/porting-guide.md`](../docs/porting-guide.md)).
- The BLE protocol described by the Android app was **never observed** on this printer; it is out of scope.
