# Message catalogue

Header notation: the 4 bytes `type p1 p2 p3`, then `len` as 8 hex digits (big-endian), then the body;
for example `02 06 04 34 00000020` + 32 B. Frame layout: [framing.md](framing.md). Labels and sources:
[README.md](README.md). Implementation references point to `firmware/components/p210r_spp/print_job.c`
unless stated.

## Summary

| Type | Direction | Name | Seen on the wire | Host may send | Label |
|---|---|---|---|---|---|
| `0x01` | ← | ACK of a host command | yes | — | CONFIRMED |
| `0x01` | → | completion acknowledge | no | **no** (untested) | HYPOTHESIS |
| `0x02` | ← | info | yes | — | CONFIRMED |
| `0x02` | → | info reply | yes | yes | CONFIRMED |
| `0x03` | → | keepalive / status poll | yes | yes | CONFIRMED |
| `0x04` | ← | status | yes | — | CONFIRMED |
| `0x05` | → | start job | yes | yes | CONFIRMED |
| `0x07` | → | begin transfer | yes | yes | CONFIRMED |
| `0x08` | ← | pull (data request) | yes | — | CONFIRMED |
| `0x09` | → | data | yes | yes | CONFIRMED |
| `0x0B` | → | cancel | no | **no** (untested) | HYPOTHESIS |
| `0x32` | ← | unknown (during printing) | yes | — | OBSERVED, meaning UNKNOWN |
| `0x64` | ← | hello | yes | — | CONFIRMED |
| `0x64` | → | hello reply | yes | yes | CONFIRMED |
| `0x65` | ← | printer gives up / bye | once | — | OBSERVED |
| `0x65` | → | host bye | no | **no** (untested) | HYPOTHESIS |
| `0x10`, `0x12` | → | firmware update | no | **NEVER** | — |

The iOS app sent only `02`, `03`, `05`, `07`, `09` in a full print (EXP-002); the reference implementation
additionally sends `64 01`. That set is sufficient to print (CONFIRMED, EXP-013/016/021).

## 0x64 — hello (printer → host)

| Field | Value |
|---|---|
| Bytes | `64 00 00 00 00000000` (no body) |
| When | 1–3 ms after RFCOMM opens, non-Apple host only |
| Response | host sends `64 01` (below). Without it the printer sends nothing more and keeps the link (≥ 20 s) |
| Label / evidence | CONFIRMED — EXP-009, 010, 011, 012, 020B; source esp32-hw |
| Implementation | `on_frame` case `0x64`, state `ST_HELLO` → reply, `ST_INFO` (`print_job.c:188`) |

## 0x64 — hello reply (host → printer)

| Field | Value |
|---|---|
| Bytes | `64 01 00 00 00000000` |
| Effect | printer sends the info frame 16–35 ms later; the printer's blue LED comes on (OBSERVED, EXP-012) |
| Delay tolerance | still accepted 10 s after the hello (CONFIRMED, EXP-012) |
| Label / evidence | CONFIRMED — EXP-010; byte values from android-static `d((byte)100, 1, 0, 0, null)` |
| Not seen | the iOS app never sent it (over iAP2 the printer sent no `64 00` either) |

## 0x02 — info (printer → host)

| Field | Value | Label |
|---|---|---|
| Header | `02 06 04 34 00000020` | CONFIRMED (every session) |
| `p1`, `p2` | firmware version major, minor = 6.4 | INFERRED (android-static field use) |
| `p3` | printer type id 0x34 = 52 | INFERRED (android-static); value CONFIRMED |
| `body[0]` | 0 here; 1 = camera model per android-static | INFERRED |
| `body[1..2]` | uint16 BE, battery raw (observed 0x02E8–0x0307; android-static thresholds 708…765 ≈ 7.08–7.65 V) | INFERRED |
| `body[3]` | 1 in every sample | UNKNOWN |
| `body[4..7]` | job token of the last job (0 before any job; `0732e48e` after the iOS job) | OBSERVED once (EXP-002) |
| `body[8..31]` | all zero | UNKNOWN |
| When | after the hello reply; again at intervals and after a job (iOS: 4 info frames in one session) | CONFIRMED |
| Response | host sends the info reply **every time** an info frame arrives (iOS did; reference does) | CONFIRMED (iOS), impl |
| Evidence | EXP-002, EXP-010, EXP-011; vector `PPVP-RX-INFO-01` | |

## 0x02 — info reply (host → printer)

| Field | Value | Label |
|---|---|---|
| Bytes | `02 01 03 00 00000000` | CONFIRMED (iOS value, works from ESP32) |
| Android value | `02 01 25 00` (p2 = 0x25) | android-static, never sent on the wire |
| Meaning of `p2` | UNKNOWN (3 and 0x25 differ between apps) | UNKNOWN |
| Effect | printer sends status ready `04 01` within ~30 ms | CONFIRMED, EXP-011 |
| Implementation | `INFO_REPLY`, `print_job.c:23,193` | |

## 0x03 — keepalive / status poll (host → printer)

| Field | Value |
|---|---|
| Bytes | `03 00 00 00 00000000` |
| Period | iOS: 3–5 s; reference: 3 s from READY to the end of the job, including transfer and printing (`print_job.c:258`) |
| Response | one status frame `04 ..` 10–60 ms later (CONFIRMED, EXP-011) |
| Required? | UNKNOWN whether the printer drops a silent host; the printer kept a silent link 20 s (EXP-009) |
| Label / evidence | CONFIRMED — EXP-002 (111 sent), EXP-011 |

## 0x04 — status (printer → host)

| `p1` | Meaning | `p2`, `p3` | Body | Label | Evidence |
|---|---|---|---|---|---|
| 1 | ready | battery raw BE (e.g. `02 F7`) | 1 B: `0x0E`–`0x0F` before printing, `0x27` after (probably temperature) | meaning CONFIRMED; body INFERRED | EXP-002, 011, 013 |
| 2 | busy | — | — | android-static only, never observed | — |
| 3 | printing | `01 01` | 8 B; `body[7]` = stage: `FF`, `05`, `06` preparation, then `00` Y, `01` M, `02` C, `03` overcoat; `body[0..6]` zero | CONFIRMED | EXP-002, 013, 016 |
| 4 | recoverable error | `p2` = error code, `p3` = sub-code | none | CONFIRMED (codes 20, 22) | EXP-002; [errors.md](errors.md) |
| 5 | fatal error | — | — | android-static only, never observed | — |
| 6 | done | `00 00` | none | CONFIRMED | EXP-002, 013, 016, 021 |
| 8 | UNKNOWN | — | — | android-static only | — |

Status `04 01` in READY tells the host it may start a job. The reference starts the job on the first
`04 01` after the info reply (`on_status`, `print_job.c:131`).

## 0x05 — start job (host → printer)

| Field | Value | Label |
|---|---|---|
| Header | `05 01 00 00 00000008` (iOS) | CONFIRMED |
| `p1` | copies = 1 (android-static); other values never sent | value 1 CONFIRMED; meaning INFERRED |
| Body (iOS, 8 B) | `[0..3]` job length uint32 BE (padded length, e.g. `00009000` = 36864); `[4..7]` job token uint32 BE (random works) | CONFIRMED (EXP-002, EXP-016) |
| Body (Android, 12 B) | as iOS plus `[8..11]` = 0 | android-static, not tested |
| When | in READY, after a `04 01` | CONFIRMED |
| Response | ACK `01 05 01 00` in 16–160 ms | CONFIRMED |
| Timeout | reference: 10 s without ACK → abort "NO ACK" (`print_job.c:253`) | impl |
| Evidence | EXP-002, 013, 016; vector `PPVP-TX-START-01` | |

## 0x01 — ACK (printer → host)

| Field | Value | Label |
|---|---|---|
| Bytes | `01 05 01 00 00000000` | CONFIRMED (5 jobs) |
| `p1` | type being acknowledged (5) | INFERRED |
| `p2` | 1 = accepted | INFERRED |
| `p3` | 0 in every capture; android-static reads a "handle" that the host echoes in `07` p1. Which byte is the handle is UNKNOWN | UNKNOWN |
| Implementation | requires exactly `01 05 01 00`, else abort "UNEXPECTED ACK" (`print_job.c:200`). A non-zero `p3` would abort — audit C1 | impl |

## 0x07 — begin transfer (host → printer)

| Field | Value | Label |
|---|---|---|
| Bytes | `07 00 00 00 00000000` | CONFIRMED |
| `p1` | handle from the ACK (android-static); 0 in all captures | INFERRED |
| Response | first pull `08` within 30–35 ms | CONFIRMED |

## 0x08 — pull (printer → host)

| Field | Value | Label |
|---|---|---|
| Header | `08 00 00 00 00000008` | CONFIRMED |
| `body[0..3]` | offset uint32 BE | CONFIRMED |
| `body[4..7]` | length uint32 BE; printer's choice: 0x7800 then 0x1800 (iOS), 0x8000 … then the remainder (ESP32) | CONFIRMED |
| Ordering | sequential offsets in every capture; the next pull may arrive before the previous `09` is fully sent | CONFIRMED (EXP-013) |
| Response | `09` with exactly `length` bytes from `offset` | CONFIRMED |
| Timeout | android-static ~30 s watchdog per pull; reference has none (job timeout 360 s) | android-static / impl |
| Invalid | reference aborts on wrong body length, `len == 0`, or a range past the job end (`print_job.c:163-174`) | impl |

## 0x09 — data (host → printer)

| Field | Value | Label |
|---|---|---|
| Header | `09 p1 p2 00 length`, `p1`/`p2` echo the pull's `p1`/`p2` (0 in all captures) | CONFIRMED (values), echo rule from android-static |
| Body | job bytes `[offset, offset+length)` | CONFIRMED |
| Size | equals the pull length (up to 32 768 B observed) | CONFIRMED |

## 0x32 — unknown (printer → host)

`32 xx 3C 41 00000000` (`xx` = `0F`, `12`, `13` or `0E`; no body) during the preparation stage, once or twice per job. `p1` varies (15, 18,
19, 14); `p2` = 60, `p3` = 65 constant. HYPOTHESIS: temperature report. Hosts ignore it (iOS sent nothing
in response; reference ignores). Evidence: EXP-002, EXP-013, EXP-016.

## 0x65 — bye / give-up (printer → host)

`65 01 00 00 00000000` sent once, about 110 s after a transfer stalled (missing bytes; EXP-013 attempt 1).
OBSERVED once. INFERRED: the printer abandons the job. The reference ignores it (audit C5); a host should
treat it as job failure and close.

## Host frames that exist but must not be sent without a test plan

| Frame | Source | Status |
|---|---|---|
| `01 00 00 00` completion ack after done | android-static | HYPOTHESIS; iOS never sent it and printing worked |
| `0B 00 00 00` cancel | android-static | HYPOTHESIS; effect unknown |
| `65 01 00 00` host bye | android-static | HYPOTHESIS; iOS and reference just close RFCOMM |
| `10 2F C7 ..`, `12 2F C7 ..` firmware update | android-static | **NEVER SEND** |
