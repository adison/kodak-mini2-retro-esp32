# PPVP framing

The same frame format is used in both directions. Source: `android-static` (EXP-000), CONFIRMED by parsing
every frame of the iOS capture (132 printer→host, 119 host→printer, no leftover bytes; EXP-002) and by
every ESP32 session (EXP-009…021).

## 1. Frame layout

| Offset | Size | Field | Type | Endianness | Valid range | Notes |
|---:|---:|---|---|---|---|---|
| 0 | 1 | `type` | uint8 | — | see [messages.md](messages.md) | Message type |
| 1 | 1 | `p1` | uint8 | — | 0–255 | Meaning depends on `type` |
| 2 | 1 | `p2` | uint8 | — | 0–255 | Meaning depends on `type` |
| 3 | 1 | `p3` | uint8 | — | 0–255 | Printer sets it per message; every host frame observed has `p3 = 0` |
| 4 | 4 | `len` | uint32 | **big-endian** | 0 … limit (§4) | Number of body bytes that follow |
| 8 | `len` | `body` | bytes | per message | — | Absent when `len = 0` |

- Header size: exactly 8 bytes. Frame size: `8 + len`.
- No magic bytes, no checksum, no CRC, no sequence number (CONFIRMED, EXP-002).
- Example, printer hello: `64 00 00 00 00 00 00 00` (type 0x64, p1 0, len 0).
- Example, info frame header: `02 06 04 34 00 00 00 20` followed by 32 body bytes.

## 2. Stream reassembly

RFCOMM is a byte stream. A receive callback may deliver part of a frame, exactly one frame, or several
frames. The receiver keeps a buffer and repeats:

1. If fewer than 8 bytes are buffered: wait for more.
2. Read `len` from bytes 4–7 (big-endian). If `len` exceeds the receiver's limit: **framing error** (§5).
3. If fewer than `8 + len` bytes are buffered: wait for more (partial frame).
4. Deliver the frame (header + body), remove `8 + len` bytes from the buffer, go to 1.

Required behaviour (a 30 720-byte frame spans many packets, EXP-002; a pull arrived while data was still being sent,
EXP-013):
- Never assume one read = one frame.
- A partial header or partial body stays buffered until the rest arrives.
- Several frames in one read are all delivered, in order.
- Frames of unknown `type` are consumed using `len` and ignored (the reference implementation does this;
  type `0x32` arrives during printing and has no defined handling).

## 3. Integer overflow protection

- Compare `len` against the limit **before** computing `8 + len` (a 32-bit `8 + 0xFFFFFFF8` wraps to 0).
- When checking a pull or data range, use `off <= total && len <= total - off`, not `off + len <= total`.
- The reference implementation follows both rules (`print_job.c:217`, `print_job.c:170`).

## 4. Payload size limits

| Direction | Largest body observed | Evidence |
|---|---|---|
| printer → host | 32 bytes (info frame) | EXP-002, EXP-010 |
| host → printer | 32 768 bytes (`09` data answering a 0x8000 pull) | EXP-013, EXP-016 |

There is no documented protocol maximum (UNKNOWN). Recommended receiver limits (proposal, not printer
behaviour):
- Printer→host body limit: at least 64 bytes; the reference implementation uses 256 (`print_job.c:19`).
- A host never needs to *receive* large bodies; large bodies only flow host→printer as `09` data, whose size
  is set by the printer's pull request.

## 5. Malformed input

| Condition | Required handling | Label |
|---|---|---|
| `len` above the receiver limit | Treat as loss of synchronization. Stop the job and close the session: without magic bytes there is no reliable way to find the next frame boundary. | INFERRED (no resync marker exists) |
| Stream ends inside a frame (disconnect) | Discard the partial frame; report the session as closed. | INFERRED |
| Body length differs from the message definition (e.g. a pull with `len != 8`) | Message-level error; the reference implementation aborts the job ("BAD PULL", `print_job.c:166`). | impl |
| Unknown `type` | Consume and ignore. | impl |
| Receive buffer overflow (host could not keep up) | Must be reported as a session error. The reference implementation drops the bytes and logs (`print_job.c:87`), which can desynchronize the stream; see audit C4. | impl (defect noted) |

## 6. Buffer ownership

- Received bytes: the transport owns its callback buffer only during the callback; the core copies bytes into
  its own reassembly buffer (reference: FreeRTOS stream buffer, 2048 bytes, `print_job.c:74`).
- Sent frames: a frame (header + body) must stay valid until the transport reports it fully written. The
  reference writer copies each chunk into a static 990-byte buffer before `esp_spp_write`
  (`spp_tx.c:103-115`); the image itself is read in place and must stay valid for the whole job
  (`print_job.h`, `print_set_job`).

## 7. Test vectors

Framing vectors, captured and synthetic, are listed in
[`../tests/vectors/manifest.json`](../tests/vectors/manifest.json) (category `framing` and `malformed`).
