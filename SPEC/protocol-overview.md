# Protocol overview

## Printer identity

| Item | Value | Label | Source |
|---|---|---|---|
| Product | Kodak Mini 2 Retro, 4PASS dye-sublimation, 53 × 86 mm paper | CONFIRMED | product, user |
| Model reported over iAP2 | `P210R`, manufacturer `Prinics` | CONFIRMED | ios-capture, EXP-002 |
| Firmware reported over iAP2 | `1.02.0`, hardware `1.0.0` | CONFIRMED | ios-capture, EXP-001/002 |
| Firmware reported in PPVP info | `6.4` (`p1`.`p2` of the info frame) | CONFIRMED | ios-capture, esp32-hw, EXP-002/010 |
| PPVP printer type id | `0x34` = 52 (`p3` of the info frame) | CONFIRMED | EXP-002, EXP-010 |
| Bluetooth name | `Kodak Instant - XXXX`, XXXX = last 2 bytes of the BD_ADDR in hex | CONFIRMED | EXP-002, EXP-021 |
| Bluetooth controller | CSR (manufacturer 0x000A), LMP 0x06 (Bluetooth 4.0), subversion 0x0810 | CONFIRMED | mac-host HCI, EXP-008 |
| Firmware currency | The owner reports this unit runs the newest firmware available in 2026-12; not checked against a vendor list | OBSERVED | user statement |
| Units tested | **One** printer | — | — |

## Layers

```text
+-------------------------------------------------------------+
| Application: photo -> 640x1024 baseline JPEG (image-format)  |
+-------------------------------------------------------------+
| PPVP session: hello, info, ready, keepalive (handshake)      |
| PPVP job: start, ACK, begin, printer pulls, data, passes     |
|           (print-job, state-machine, errors)                 |
+-------------------------------------------------------------+
| PPVP framing: 8-byte header + body, big-endian (framing)     |
+-------------------------------------------------------------+
| Byte stream: RFCOMM channel of the SDP "Serial Port" record  |
|   (no extra wrapper for non-Apple hosts)                     |
+-------------------------------------------------------------+
| Bluetooth Classic BR/EDR: SDP, L2CAP, RFCOMM, SSP pairing    |
|   (transport)                                                |
+-------------------------------------------------------------+
```

Apple hosts reach the same PPVP frames only inside iAP2 (External Accessory protocol `com.prinics.ppvp3`,
MFi authentication). That path is documented in [transport.md](transport.md) for completeness and is not
needed by other hosts.

## One print, end to end (CONFIRMED, EXP-013, EXP-016, EXP-021)

```mermaid
sequenceDiagram
    participant H as Host
    participant P as P210R
    H->>P: SDP query "Serial Port" (UUID 0x1101) -> RFCOMM channel
    H->>P: RFCOMM connect (SSP just-works pairing on first link)
    P->>H: 64 00 (hello)
    H->>P: 64 01 (hello reply)
    P->>H: 02 06 04 34 + 32 B (info)
    H->>P: 02 01 03 00 (info reply)
    P->>H: 04 01 .. + 1 B (status: ready)
    loop every 3-5 s while connected
        H->>P: 03 (keepalive)
        P->>H: 04 .. (status)
    end
    H->>P: 05 01 00 00 + 8 B (start job: length, token)
    P->>H: 01 05 01 00 (ACK of 05)
    H->>P: 07 00 00 00 (begin transfer)
    loop until the whole job is pulled
        P->>H: 08 + offset, length (pull)
        H->>P: 09 + length job bytes starting at offset
    end
    P->>H: 04 03 01 01 + 8 B (printing, body[7] = stage/pass)
    P->>H: 04 06 00 00 (done)
    H->>P: close RFCOMM
```

Key properties:
- The **printer drives the data transfer**: it asks for each chunk (`08`) and chooses the chunk size.
- There is **no checksum, magic number or encryption** in PPVP (CONFIRMED by parsing every frame of
  EXP-002; `android-static` found no cipher). Link security comes from Bluetooth pairing.
- Recoverable printer errors (`04 04 <code>`) pause the job; it resumes **without re-transfer** once the
  problem is fixed (CONFIRMED, EXP-002: cartridge errors 20 and 22).
- A print takes about 75 s after the transfer (four passes of about 15 s plus preparation;
  CONFIRMED, EXP-013, EXP-016).

## Supported and unsupported behaviour

| Behaviour | Status |
|---|---|
| Single copy print over SPP from a non-Apple host | CONFIRMED (EXP-013, 016, 021) |
| Host-generated JPEG (not from the official app), random job token | CONFIRMED (EXP-016) |
| Jobs up to 176 128 bytes | CONFIRMED (EXP-016); larger: UNKNOWN |
| Multiple copies (`05` p1 > 1) | UNKNOWN (never sent) |
| Cancel (`0x0B`), resume after power loss, BLE path | UNKNOWN (never sent / never observed) |
| Plain SPP from a host with an Apple OUI | Not possible: printer stays silent (CONFIRMED, EXP-020B) |
| Reading battery level | INFERRED from info/status fields (see [messages.md](messages.md)) |
