# Errors

Two kinds of failure: errors **reported by the printer** (status frames) and **session failures** detected by
the host (transport, protocol, timeouts).

## 1. Printer status errors

### Recoverable: `04 04 <code> <sub>` (no body)

The job pauses. The printer keeps the link, keeps answering keepalives, and resumes printing on its own
when the cause is fixed, **without a new transfer** (CONFIRMED, EXP-002).

| Code (`p2`) | Meaning (android-static `G1.java:19-50`) | Seen on this printer | Label |
|---:|---|---|---|
| 4 | paper jam / paper error | no | android-static |
| 20 (0x14) | change cartridge | **yes** (13 frames, EXP-002) | code CONFIRMED; meaning from android-static, consistent with the iOS app text "請檢查墨水匣" |
| 21 | check paper | no | android-static |
| 22 (0x16) | insert cartridge | **yes** (27 frames, EXP-002) | code CONFIRMED; meaning android-static |
| 23 | paper tray not recognized | no | android-static |
| 28 | change cartridge | no | android-static |
| 40 | remove photo | no | android-static |
| 41 | low battery | no | android-static |
| 42 | temperature warning | no | android-static |
| 44 | mode error | no | android-static |
| 45 | warming up | no | android-static |
| 46 | temperature failure | no | android-static |
| 47 | low-temperature failure | no | android-static |
| 20 / 22 / 28 with `p3 = 2` | pickup fail | no (`p3` was 0) | android-static |

Whether the meanings above apply to this firmware is INFERRED: only 20 and 22 were seen, both while the
ribbon cartridge was being replaced. The reference implementation names 4, 20/28, 21, 22, 23, 40, 41, 45
(`print_job.c` `print_error_name`); other codes are shown as numbers.

### Fatal: `04 05`

android-static only; never observed. Proposed handling: stop the job and close; do not resend
automatically (the sheet state is unknown).

### Status `p1` 2 and 8

android-static names 2 "busy"; 8 is UNKNOWN. Never observed. Hosts should ignore them.

### `65 01` from the printer

OBSERVED once, ~110 s after a transfer stalled (EXP-013 attempt 1). Treat as job failure.

## 2. Session failures (host-detected)

| Failure | How it shows | Label / evidence | Recommended handling |
|---|---|---|---|
| Printer off / out of range | Page Timeout (HCI 0x04); SDP fails (`status=1`, no channel) | CONFIRMED, EXP-009, EXP-018 | "Printer unreachable"; nothing was sent, safe to retry or search |
| Stale link key | SDP OK, RFCOMM refused, `HCI_ERR_AUTH_FAILURE` | CONFIRMED, EXP-021 | Remove bond, reconnect once; if still refused report "link refused" |
| Apple-OUI host | RFCOMM never opens or opens silently | CONFIRMED, EXP-020B | Configuration error; use a non-Apple address |
| No hello after open | silence | see above | Timeout, close |
| No ACK to `05` | — | impl (10 s) | Abort; the printer has not started, safe to retry |
| Unexpected ACK bytes | ACK ≠ `01 05 01 00` | impl | Abort (audit C1: may be too strict) |
| Invalid pull | body length ≠ 8, `len = 0`, range past job end | impl | Abort; do not send out-of-range data |
| Lost bytes in transfer | printer stops pulling; no error; `65 01` ~110 s later | CONFIRMED, EXP-013 att. 1 | Prevent by re-sending partial writes; detect with a pull watchdog (android-static uses ~30 s) |
| RX framing error | body length above limit | impl (`RX DESYNC`) | Abort and close (no resync possible) |
| RX overflow | bytes dropped | impl (logged only) | Should abort; see audit C4 |
| Link lost mid-job | RFCOMM close event | impl | Abort. **Do not resend automatically** once any `09` was sent; the sheet may already be in use |
| Job timeout | 360 s without `04 06` | impl | Abort |

## 3. Retry rules (reference behaviour, recommended for all hosts)

- Retry a connection only when no PPVP job frame was sent (page timeout, SDP failure, auth failure).
- Never retry a job automatically after `05` was acknowledged: a second print would use a second sheet.
- Leave recoverable errors to the printer: keep the session up and wait for `04 03` or `04 06`.
