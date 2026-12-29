# Porting guide

How to make another host print on the P210R. Read in this order: [`../SPEC/README.md`](../SPEC/README.md) →
[`platform-requirements.md`](platform-requirements.md) → this guide → [`architecture.md`](architecture.md).

The ESP32 code is a **reference**, not the definition. When it and `SPEC/` disagree, `SPEC/` and the audit
([`repository-audit.md`](repository-audit.md)) say which is right and why.

## 1. Before writing code

| Question | Where to answer it |
|---|---|
| Does my platform have Bluetooth Classic SPP (not only BLE)? | [`platform-requirements.md`](platform-requirements.md) §1, vendor docs |
| Can I set a non-Apple BD_ADDR and delete bonds? | same, items 6–7 |
| Where will the padded JPEG live, and how big can it be? | §2 there; [`../SPEC/image-format.md`](../SPEC/image-format.md) |
| What runs the protocol: a task, an event loop, an RTOS timer? | [`architecture.md`](architecture.md) §3 (serialized context) |

## 2. Steps

Each step has a check that does not use paper, except step 7.

| Step | Work | Check |
|---|---|---|
| 1 | Discovery: inquiry, keep names starting with `Kodak Instant` (case-insensitive) | Your printer appears with its 4-hex suffix |
| 2 | SDP: read the RFCOMM channel of UUID `0x1101` every time | Channel is 1 or 2 and changes between connects |
| 3 | RFCOMM connect with SSP just-works pairing | First connect pairs without a prompt |
| 4 | Framing and reassembly ([`../SPEC/framing.md`](../SPEC/framing.md)) | Pass the framing vectors in `tests/vectors/` |
| 5 | Handshake ([`../SPEC/handshake.md`](../SPEC/handshake.md)) | Live: `64 00` → `64 01` → info → `02 01 03 00` → `04 01`; keepalive 20 s |
| 6 | Job + pulls ([`../SPEC/print-job.md`](../SPEC/print-job.md)) with partial-write handling | Replay the `PPVP-RX-*` vectors against your session; check the `09` you would send |
| 7 | First print with the golden JPEG `IMG-IOS-JOB-01` (one sheet, approval) | `04 03` stages then `04 06`; print matches the RGBW pattern |
| 8 | Bond repair ([`../SPEC/transport.md`](../SPEC/transport.md) §2) | Stale key → delete bond → reconnect works |
| 9 | Your own image pipeline ([`../SPEC/image-format.md`](../SPEC/image-format.md)) | `tools/jpeg_compare.py` against the iOS job; then one print |

## 3. Reusing the reference code

| Want | Take | Notes |
|---|---|---|
| JPEG header rewrite + padding | `firmware/components/p210r_spp/jpeg_normalize.{c,h}` | Pure C, host-tested; not re-entrant (static scratch) |
| Printer list filtering | `firmware/p210r-camera/main/printer_pick.{c,h}` | Pure C, host-tested |
| PPVP session logic | `firmware/components/p210r_spp/print_job.c` | Needs FreeRTOS today; replace the stream buffer and ticks, or wait for the core extraction ([`architecture.md`](architecture.md) §5) |
| Partial-write handling | `firmware/components/p210r_spp/spp_tx.c` | Bluedroid-specific; copy the idea: keep a cursor, re-send the unaccepted tail, never interleave frames |
| Bond repair policy | `firmware/p210r-camera/main/bt_link.c` (`open_link`, `bt_link_print`) | Bluedroid-specific API; the policy is in [`../SPEC/errors.md`](../SPEC/errors.md) §3 |

## 4. Pitfalls already found

| Pitfall | Symptom | Reference |
|---|---|---|
| Using a BLE-only chip | Printer never found | [`../SPEC/transport.md`](../SPEC/transport.md) §1 |
| Hard-coding RFCOMM channel 1 | Every second connect fails | EXP-003/010 |
| Host with an Apple OUI | Pairs, then silence or supervision timeout | EXP-020B |
| Dropping partially accepted bytes | Printer stalls; `65 01` after ~110 s | EXP-013 |
| Interleaving a keepalive inside `09` data | Corrupt stream [INFERRED] | [`../SPEC/print-job.md`](../SPEC/print-job.md) §3 |
| Stale link key | SDP works, RFCOMM refused (auth failure) | EXP-021 |
| Assuming the printer rotates | Upside-down prints | EXP-013, EXP-016 |
| Treating a "search failed" message at face value | The search worked; the link was refused | EXP-021 |
| Auto-retrying a job after link loss | Possible second print | [`../SPEC/errors.md`](../SPEC/errors.md) §3 |

## 5. Recording results

Add a new experiment to `EVIDENCE_LOG.md` (template in `EVIDENCE/README.md`), register its ID in
`EVIDENCE/evidence-index.md`, and update [`../SPEC/compatibility.md`](../SPEC/compatibility.md) §2.
