# Transport

PPVP runs over a Bluetooth Classic RFCOMM byte stream. This document covers everything below PPVP.

## 1. Radio and profile

| Requirement | Detail | Label | Evidence |
|---|---|---|---|
| Bluetooth Classic (BR/EDR) | The printer was never seen advertising BLE; all printing used BR/EDR. **BLE support on a host is not a substitute** for Classic SPP. | CONFIRMED (BR/EDR used for every print); BLE absence OBSERVED (one 20 s scan) | EXP-001 (no BLE adverts), EXP-002, EXP-009 |
| SPP over RFCOMM | Data travels on the RFCOMM channel of the SDP record "Serial Port" (UUID `0x1101`, record handle `0x0001000F`, no service name over macOS; "SerialPort" over Bluedroid). | CONFIRMED | EXP-003, EXP-009 |
| Host role | Host initiates (master/central): page, SDP, RFCOMM connect. The printer never connected to a host on its own. | CONFIRMED | EXP-009…021 |
| SDP before every connect | The Serial Port channel number is **not fixed**: channels 1 and 2 were both seen and it changed between connections (Mac, ESP32). A host must read it from SDP each time. | CONFIRMED | EXP-003, EXP-005, EXP-010 |
| iAP2 record | A second record, UUID `00000000-deca-fade-deca-deafdecacaff` ("Apple Inc."), on RFCOMM channel 15 (seen from macOS). Only used by Apple hosts. | CONFIRMED | EXP-003, EXP-020 |

## 2. Connection establishment

| Step | Detail | Label | Evidence |
|---|---|---|---|
| Page | If the printer is off or has powered itself down, paging fails with HCI Page Timeout (0x04). The printer powers off after some minutes idle (exact time not measured). | OBSERVED | EXP-009 run 1, EXP-011 attempts |
| SDP | Typically answers in 0.4–0.9 s after the page completes. | OBSERVED | EXP-016, EXP-021 logs |
| Pairing (first link) | Secure Simple Pairing, numeric comparison auto-accepted ("just works"), host IO capability NoInputNoOutput. No PIN. | CONFIRMED | EXP-009 (first pairing), EXP-021 (re-pairing) |
| Authentication (later links) | The printer authenticates and encrypts every link with the stored link key (encryption key size 16), **even when the host requests no RFCOMM security** (`ESP_SPP_SEC_NONE`). | CONFIRMED | EXP-007/008 (mac-host HCI), EXP-021 |
| Stale link key | If the keys no longer match, SDP succeeds but the RFCOMM connection fails within ~35 ms with `HCI_ERR_AUTH_FAILURE` (Bluedroid `PORT_StartCnf failed result:5`). Removing the bond on the host and reconnecting pairs again and works. | CONFIRMED | EXP-021 |
| What makes keys stale | Pairing the printer with other host addresses (EXP-020B) preceded the failure. Which side lost the key is not known. | INFERRED | EXP-020B → EXP-021 |
| RFCOMM open → first PPVP byte | The printer sends `64 00` 1–3 ms after RFCOMM opens (non-Apple host). | CONFIRMED | EXP-009, 010, 011, 020B control |
| Sniff mode | The printer rejects sniff requests (HCI status 0x24); the link stays active. | OBSERVED | EXP-009, EXP-010 |
| Link idle | With no host reply the printer kept the link up for 20 s (it does not time out the host quickly). | CONFIRMED | EXP-009, EXP-012 (10 s wait) |

Bluetooth names: inquiry returns `Kodak Instant - XXXX` (complete local name in the inquiry result or by
remote name request). A host may filter on the prefix `Kodak Instant` (case-insensitive); this prefix is
shared by other Kodak "Instant" models [INFERRED: name is a product family name; other models not tested].

## 3. Host Bluetooth address: the Apple OUI rule

| Host | OUI | Serial Port channel | iAP2 record | Evidence |
|---|---|---|---|---|
| ESP32-S31, factory address | Espressif | sends `64 00` at once | not tested | EXP-009 |
| ESP32-S31, new address | Espressif `24:0A:C4` | sends `64 00` 3 ms after open | not tested | EXP-020B control |
| ESP32-S31, spoofed address | Apple `70:8C:F2` | pairing works, RFCOMM never opens, supervision timeout (0x08) after ~20 s | not tested | EXP-020B |
| Mac (macOS 26) | Apple | RFCOMM opens, 0 bytes, link lost after 5–8 s | printer sends iAP2 detect `FF 55 02 00 EE 10` once per second | EXP-003…008, EXP-020 |

- **CONFIRMED for this unit:** the printer chooses between plain PPVP and iAP2 from the host address OUI.
  A host that must use plain SPP **must not use an Apple OUI**.
- Scope of the experiment: one Apple OUI (`70:8C:F2`, the Mac's own) from two hosts (the Mac and the ESP32), one printer. Whether the printer
  uses a list of Apple OUIs or another rule (Class of Device, Device ID record) is UNKNOWN.
- Apple hosts (iPhone app) print through iAP2: detect → link sync → MFi authentication (the printer supplies
  a certificate and signs a challenge) → identification → External Accessory session `com.prinics.ppvp3`
  carrying the same PPVP frames. Every printer→host EA packet carries one extra `00` after the 2-byte EA
  session id (CONFIRMED, EXP-002). A macOS host answering one detect did **not** get link sync (OBSERVED,
  EXP-020 A2). Implementing the iAP2 host side is out of scope.

## 4. Byte stream behaviour

| Property | Detail | Label | Evidence |
|---|---|---|---|
| Stream, not messages | RFCOMM delivery boundaries do not follow PPVP frame boundaries. A receiver must reassemble (see [framing.md](framing.md)). | CONFIRMED that one frame spans many packets (a 30 720-byte `09` frame in EXP-002); merging of frames into one read is allowed by RFCOMM and must be handled | EXP-002 |
| Partial writes | Under congestion, Bluedroid accepted only part of a write (e.g. 490 of 990 bytes) and reported the accepted length; bytes not re-sent were lost and the printer then misread later frames as image data. **Every unaccepted byte must be re-sent in order.** | CONFIRMED | EXP-013 attempt 1 (failure), attempt 2 (fix) |
| Throughput | About 30 KB/s (iOS, iAP2) and about 80 KB/s (ESP32, 990-byte writes) for image data. | OBSERVED | EXP-002, EXP-016 |
| Frame atomicity | A frame's bytes must not be interleaved with another frame (e.g. a keepalive inside image data). Writers must serialize whole frames. | INFERRED (no interleaving test; follows from framing having no resync) | EXP-013 analysis |
| Disconnect | Host closes the RFCOMM channel after `04 06`; the printer does not require a closing PPVP message. | CONFIRMED | EXP-013, 016, 021 |

## 5. Host requirements summary

A host platform must provide: BR/EDR inquiry or a known address, SDP client (read the RFCOMM channel of UUID
`0x1101`), RFCOMM client, SSP just-works pairing with link-key storage and **the ability to delete a bond**,
reliable in-order writes with partial-write handling, and a non-Apple OUI. See
[`../docs/platform-requirements.md`](../docs/platform-requirements.md).
