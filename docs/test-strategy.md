# Test strategy

## 1. Layers

| Layer | What is tested | How | Hardware |
|---|---|---|---|
| Golden vectors | PPVP framing, captured frames, streams, the golden JPEG | `tests/test_vectors.py` + `tests/vectors/` | no |
| Pure C firmware modules | `jpeg_normalize.c`, `printer_pick.c`, `tap_filter.c`, `uyvy_check.c`, `pclk_sweep.c` | compiled with host `cc`, driven from Python (`tests/c/*_main.c`) | no |
| Host tools | capture parsers, serial-log parser, `spp_listen` offline parts, JPEG compare | Python `unittest` | no |
| Live, no paper | handshake + keepalive, discovery, bond repair | [`platform-requirements.md`](platform-requirements.md) §4 | printer, no sheet |
| Live print | full job | evidence-log experiment, user approval per sheet | printer, 1 sheet |

Run everything on the host: `uv run python -m unittest discover -s tests` (needs `cc` for the C tests).

## 2. Golden vector plan

Inventory: [`../tests/vectors/manifest.json`](../tests/vectors/manifest.json) (format in
[`../tests/vectors/README.md`](../tests/vectors/README.md)).

| Category | Captured | Synthetic | Consumer today |
|---|---|---|---|
| framing | (streams below) | concat, split at every offset, unknown type | `tools/ppvp_frames.py` |
| malformed | — | huge length, truncated body, short header | `tools/ppvp_frames.py` |
| protocol | 19 single frames: hello, hello reply, info ×2, info reply, ready, keepalive, start, ACK, begin, pull ×2, printing ×2, error 20/22, done, 0x32, printer 65 01 | pull past end, pull length 0, pull with bad body, ACK with p3=1 | header fields only; semantic checks wait for the portable core |
| stream | iOS rx stream (132 frames), iOS tx stream (119 frames, includes the JPEG) | — | `tools/ppvp_frames.py` |
| image | iOS job JPEG | — | `tools/jpeg_compare.py` |
| transport | — | — | none (needs a simulated stack, §4) |

## 3. Coverage assessment

| Area | Covered | Not covered |
|---|---|---|
| Framing | header layout, big-endian length, concatenated and split delivery, unknown types, length overflow, truncation | receiver buffer limit / overflow in firmware |
| Handshake | captured frames exist | **no state-machine test**: `print_job.c` cannot build on the host (FreeRTOS) |
| Print job | captured frames, start length = pulled bytes, tx stream carries the JPEG | pull handling, ACK checking, keepalive timing, timeouts in `print_job.c` |
| Errors | captured 04 04 frames for codes 20, 22 | reaction to errors, 04 05, 65 01 |
| Transport | — | partial writes, congestion, close during write (`spp_tx.c`), bond repair (`bt_link.c`) |
| Image | golden JPEG structure; `jpeg_normalize.c` on synthetic and a real S31 JPEG | raw (un-normalized) S31 JPEG on paper; sizes above 176 KB |
| Discovery | `printer_pick.c` filtering | inquiry itself (`bt_scan.c`) |

Existing firmware-related tests verify behaviour of pure-C modules only. The protocol state machine,
the SPP writer and the bond repair were verified **on hardware only** (EXP-013, 016, 021).

## 4. Missing coverage (ordered by risk)

1. `print_job.c` session/job state machine — extract a host-buildable core
   ([`architecture.md`](architecture.md) §5), then replay `PPVP-RX-*` vectors and check the frames it sends
   against `PPVP-TX-*`.
2. `spp_tx.c` partial-write handling — a fake write function that accepts random prefixes; assert the
   printer-side byte stream equals the frame sequence.
3. Abnormal sequences in [`../SPEC/handshake.md`](../SPEC/handshake.md) §3 and
   [`../SPEC/errors.md`](../SPEC/errors.md) §2 — scripted sessions with timeouts (needs the core's
   injectable clock).
4. Bond repair decision (`bt_link.c`) — table test of (SDP result, open result) → action, once the policy
   is pulled out of the Bluedroid callbacks.
5. Live no-paper connection test mode in the camera app (TODO), so hardware checks do not use sheets.

## 5. Rules

- Captured vectors come only from `tools/extract_vectors.py`; never hand-edit `manifest.json`.
- A synthetic vector names the SPEC section that defines its expected result.
- Tests assert behaviour visible at the interface (frames in, frames out, results), not internal state.
- A test that needs hardware is not a unit test; record it as an experiment instead.
