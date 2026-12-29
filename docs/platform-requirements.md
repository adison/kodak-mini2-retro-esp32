# Platform requirements

What a host platform needs to print on the P210R. Derived from [`../SPEC/transport.md`](../SPEC/transport.md)
and the measurements in the evidence logs.

## 1. Capability checklist

| # | Capability | Required | Why (evidence) |
|---|---|---|---|
| 1 | **Bluetooth Classic BR/EDR** radio and host stack | **Yes** | Printer speaks only BR/EDR SPP (EXP-001/002/009). BLE alone is not enough. |
| 2 | SDP client: query UUID `0x1101`, read the RFCOMM channel | Yes | Channel is 1 or 2 and changes (EXP-003/010) |
| 3 | RFCOMM client (initiator) | Yes | Host connects; printer never connects out |
| 4 | Secure Simple Pairing, IO capability NoInputNoOutput, auto-accept | Yes | First link pairs "just works" (EXP-009, 021) |
| 5 | Persistent link-key storage | Yes | Later links are authenticated with the key (EXP-007, 021) |
| 6 | **Delete a bond** programmatically | Yes | Recovery from a stale key (EXP-021) |
| 7 | Settable or non-Apple BD_ADDR | Yes | Apple-OUI hosts get no PPVP (EXP-020B) |
| 8 | Write API that reports partial acceptance or blocks until all bytes are taken | Yes | Lost bytes stall the job (EXP-013) |
| 9 | Congestion / flow-control notification | Recommended | Avoid busy retry loops (`spp_tx.c`) |
| 10 | Inquiry with names, or remote name request | Recommended | Find `Kodak Instant - XXXX` |
| 11 | Monotonic millisecond clock | Yes | Keepalive 3 s, ACK 10 s, job timeout |
| 12 | Serialized execution context (task, loop, or lock) | Yes | Stack callbacks must not run core code concurrently |

## 2. Resource budget

| Resource | Minimum | Reference (ESP32-S31) | Notes |
|---|---|---|---|
| Job buffer | size of the padded JPEG | 112–470 KB in PSRAM | iOS job 36 KB; camera q85 jobs 112–176 KB printed; q97 camera jobs 350–470 KB were built but **not printed** (EXP-015) |
| RX reassembly | 8 + 256 B (+ slack) | 2 KiB stream buffer | Largest printer frame body 32 B |
| TX scratch | one write chunk | 990 B static | Image data is read in place from the job buffer |
| Session state | < 100 B | static globals | |
| Image pipeline | encoder-dependent | HW JPEG + PPA, 640×1024×3 RGB888 = 1.9 MB | Not needed if the JPEG comes from elsewhere |
| Throughput | ≥ 30 KB/s worked (iOS) | ~80 KB/s | Lower rates are untested; the printer waits for pulls (no timeout seen within 0.5 s) |

## 3. Platform status

Only one platform is **verified**. Everything else is a candidate whose Bluetooth Classic support must be
checked against the vendor's current documentation and SDK before any work starts.

| Platform | BR/EDR SPP | Status in this project |
|---|---|---|
| ESP32-S31 + ESP-IDF Bluedroid | yes | **Verified** (EXP-009…021) |
| Original ESP32 (ESP32-D0WD etc.) + ESP-IDF Bluedroid | vendor documents Classic BT | UNVERIFIED here; same API as the reference, likely the shortest port |
| ESP32-S3 / C3 / C6 / H2 | vendor documents BLE only [UNVERIFIED here] | Expected **unusable** for this printer; check the datasheet |
| Raspberry Pi Pico W / Pico 2 W (CYW43439) + BTstack | Classic support depends on SDK and BTstack version [UNVERIFIED] | Candidate; verify SPP client and bond deletion |
| Linux + BlueZ (RFCOMM socket) | yes [UNVERIFIED here] | Candidate for a host-side reference / test bench |
| Android | yes | Official app path; not tested by this project |
| macOS / iOS | n/a for plain SPP | Apple OUI → no PPVP (EXP-020B); iOS needs iAP2 + MFi |
| nRF52 / nRF53 / most BLE-only MCUs | no Classic radio [UNVERIFIED per part] | Unusable without an external BR/EDR module |

An external BR/EDR module (UART SPP modules) could work if it supports items 2–8 above; in particular,
many modules hide pairing and bond management, which would block recovery from a stale key (item 6).

## 4. How to verify a new platform without using paper

1. Connect, read the first 8 bytes: expect `64 00 00 00 00 00 00 00` within a few ms of RFCOMM open.
2. Reply `64 01`, expect the info frame `02 06 04 34` + 32 B; reply `02 01 03 00`; expect `04 01` ready.
3. Send `03` keepalives for 20 s; expect one `04` status per keepalive.
4. Close. No sheet is used. Only then plan a print test (one sheet, user approval).
5. Bond repair: pair, then make the key stale (e.g. pair the printer with another host) and check that the
   platform recovers by deleting its bond.
