# Print job

From READY to done. Frames: [messages.md](messages.md); image rules: [image-format.md](image-format.md).

## 1. Sequence (CONFIRMED, EXP-013 attempt 2, ms since boot)

| ms | Dir | Frame |
|---:|---|---|
| 12255 | → | `05 01 00 00 00000008` + `00009000 0732e48e` (length 36864, token) |
| 12276 | ← | `01 05 01 00 00000000` (ACK) |
| 12277 | → | `07 00 00 00 00000000` (begin) |
| 12309 | ← | `08 00 00 00 00000008` + `00000000 00008000` (pull 0, 32768) |
| 12333–12720 | → | `09 00 00 00 00008000` + 32768 B |
| 12675 | ← | `08 …` + `00008000 00001000` (pull 32768, 4096; arrived while the first answer was still being sent) |
| 12720–12815 | → | `09 00 00 00 00001000` + 4096 B |
| 12805 | ← | `04 03 01 01 00000008` + `…FF` (preparing) |
| 30984 / 46286 / 61623 / 77040 | ← | `04 03 …` body[7] = 0, 1, 2, 3 (Y, M, C, overcoat) |
| 87510 | ← | `04 06 00 00 00000000` (done) |
| 88687 | ← | `04 01 …` + `27` (ready again) |
| 89585 | — | host closes |

## 2. Size terminology

Four different sizes take part in a transfer. They are independent.

| Term | Who sets it | Values seen | Notes |
|---|---|---|---|
| **Job length** | host, in `05` body[0..3] | 36 864 (iOS), 112 640, 176 128 (ESP32) | The whole padded JPEG; must equal the bytes the host can serve. |
| **Pull size** (printer-requested chunk) | **printer**, in `08` body[4..7] | 0x7800 + 0x1800 (iOS, 36 864 B); 0x8000 … + remainder (ESP32) | Host must serve exactly what is asked; it cannot choose. Why the sizes differ between hosts is UNKNOWN. |
| **Frame size** | follows the pull | `8 + pull size` (up to 32 776 B) | One `09` frame per pull. |
| **Host write size** | host / stack | reference: 990 B (`SPP_TX_CHUNK`, = `ESP_SPP_MAX_MTU`); android-static: 2048 B slices + 1 ms sleep | One frame is written as many writes; the printer sees a byte stream. |
| **Stack buffer / RFCOMM MTU** | Bluetooth stack | Bluedroid accepted 490 or 980 of 990 B under congestion | Partial acceptance must be handled ([transport.md](transport.md) §4). |

## 3. Host rules

1. Send `05` only in READY. Body: job length (padded), then a 32-bit token. Any token works (random
   token CONFIRMED, EXP-016). The info frame later echoes it (OBSERVED once).
2. On ACK `01 05 01 00`, send `07 00 00 00`.
3. For each `08`: validate (body length 8; `len > 0`; `off <= job_len`; `len <= job_len - off`), then
   send one `09` frame with `p1`/`p2` copied from the pull and exactly `len` bytes from `off`.
4. Write each frame as one uninterrupted unit. A keepalive must not be inserted inside a `09` frame.
5. Re-send every byte the stack did not accept, in order. Losing bytes makes the printer stall and, ~110 s
   later, send `65 01` (EXP-013 attempt 1).
6. Keep answering info frames and (reference) keep sending keepalives through the job.
7. Report `04 03` stages: body[7] `FF`/`05`/`06` preparation, `00` Y, `01` M, `02` C, `03` overcoat.
8. On `04 06`: the job is done; close the link (reference waits 2 s first).

## 4. Timing

| Item | Value | Label |
|---|---|---|
| `05` → ACK | 16–160 ms | CONFIRMED |
| `07` → first pull | ~30 ms | CONFIRMED |
| Transfer | 0.5 s for 36 KB, 2.2 s for 176 KB (ESP32); ~1.0 s for 36 KB (iOS, first to last data packet) | OBSERVED |
| End of transfer → first pass | ~18 s preparation | CONFIRMED |
| Each colour pass | ~15.4 s | CONFIRMED |
| End of transfer → done | ~75 s | CONFIRMED (EXP-013, 016) |
| Error pause | no limit seen: the printer kept reporting the error until the cartridge was replaced (EXP-002: 40 error statuses, about 2–3 min at the keepalive rate) | OBSERVED (duration INFERRED) |

## 5. Not specified / untested

| Item | Status |
|---|---|
| Copies > 1 (`05` p1) | UNKNOWN |
| Android 12-byte `05` body | not tested |
| Non-sequential or repeated pulls | never observed; reference accepts any in-range pull |
| Job length not a multiple of 1024 | UNKNOWN (never sent; see [image-format.md](image-format.md)) |
| Jobs > 176 128 B | UNKNOWN |
| Cancel during transfer or printing | UNKNOWN (`0B` untested) |
| Completion acknowledge `01` after done | not needed (iOS and ESP32 never sent it) |
| Host behaviour on `04 04` during transfer | never observed |

Implementation: `firmware/components/p210r_spp/print_job.c` (`on_status`, `on_pull`, `print_run`) and
`spp_tx.c`. Vectors: `PPVP-TX-START-01`, `PPVP-RX-ACK-01`, `PPVP-RX-PULL-01`, `PPVP-RX-PULL-02` in
[`../tests/vectors/manifest.json`](../tests/vectors/manifest.json).
