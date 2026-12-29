# Host session state machine

This is the **host-side** state machine for one print session. Transitions marked *observed* were seen on the
real printer; *proposed* transitions are required for a robust host but were never exercised.

## 1. States

| State | Meaning | Reference implementation (`print_job.c`) |
|---|---|---|
| DISCONNECTED | No link | before `print_run()` / after return |
| CONNECTING | Page, SDP, RFCOMM connect (with bond repair) | `bt_link.c` (camera app), outside `print_job.c` |
| HANDSHAKE | RFCOMM open; waiting for hello, info, ready | `ST_HELLO`, `ST_INFO` |
| READY | Ready status received; keepalives running | `ST_READY` |
| TRANSFERRING | Start sent, ACK awaited, then answering pulls | `ST_ACK`, `ST_XFER` |
| PRINTING | Printer reports `04 03` passes | `ST_XFER` (no separate state; stage reported by callback) |
| COMPLETED | `04 06` received | `ST_DONE` |
| RECOVERABLE_ERROR | `04 04 <code>` received; job paused | no state; reported by callback, stays in `ST_XFER` |
| FATAL_ERROR | Unrecoverable: `04 05`, protocol violation, timeout, link loss | `ST_ABORT` |

## 2. Diagram

```mermaid
stateDiagram-v2
    [*] --> DISCONNECTED
    DISCONNECTED --> CONNECTING: print requested
    CONNECTING --> HANDSHAKE: RFCOMM open
    CONNECTING --> CONNECTING: auth failure after SDP / remove bond, retry once
    CONNECTING --> FATAL_ERROR: page timeout / SDP fail / retry failed
    HANDSHAKE --> HANDSHAKE: rx 64 00 / tx 64 01
    HANDSHAKE --> READY: rx 02 / tx 02 01 03 00, then rx 04 01
    READY --> TRANSFERRING: tx 05, rx 01 05 01 00, tx 07
    TRANSFERRING --> TRANSFERRING: rx 08 / tx 09
    TRANSFERRING --> PRINTING: rx 04 03
    TRANSFERRING --> RECOVERABLE_ERROR: rx 04 04
    PRINTING --> RECOVERABLE_ERROR: rx 04 04
    RECOVERABLE_ERROR --> PRINTING: rx 04 03 (printer resumes)
    PRINTING --> COMPLETED: rx 04 06
    COMPLETED --> DISCONNECTED: close RFCOMM
    HANDSHAKE --> FATAL_ERROR: timeout (proposed)
    TRANSFERRING --> FATAL_ERROR: no ACK, bad ACK, bad pull, rx 65, link lost
    PRINTING --> FATAL_ERROR: rx 04 05 (proposed), link lost, timeout
    RECOVERABLE_ERROR --> FATAL_ERROR: timeout / user cancel (proposed)
    FATAL_ERROR --> DISCONNECTED: close RFCOMM
```

## 3. Transition table

| From | Event | Action | To | Evidence | Label |
|---|---|---|---|---|---|
| DISCONNECTED | print requested | page, SDP, connect | CONNECTING | — | impl |
| CONNECTING | RFCOMM open | — | HANDSHAKE | EXP-009… | CONFIRMED |
| CONNECTING | RFCOMM refused after SDP OK | remove bond, wait 1.5 s, connect once more | CONNECTING | EXP-021 | CONFIRMED |
| CONNECTING | page timeout / SDP failure | report unreachable | FATAL_ERROR | EXP-009 run 1, EXP-018 | CONFIRMED |
| HANDSHAKE | rx `64 00` | tx `64 01` | HANDSHAKE | EXP-010 | CONFIRMED |
| HANDSHAKE | rx `02` (info) | tx `02 01 03 00` | HANDSHAKE (waiting for ready) | EXP-011 | CONFIRMED |
| HANDSHAKE | rx `04 01` after info reply | start keepalive | READY | EXP-011 | CONFIRMED |
| READY | job available | tx `05` + 8 B | TRANSFERRING (await ACK) | EXP-013 | CONFIRMED |
| TRANSFERRING | rx `01 05 01 00` | tx `07` | TRANSFERRING (pulling) | EXP-013 | CONFIRMED |
| TRANSFERRING | rx `08` valid | tx `09` + data | TRANSFERRING | EXP-013, 016 | CONFIRMED |
| TRANSFERRING | rx `04 03` | report stage | PRINTING | EXP-013 | CONFIRMED |
| TRANSFERRING / PRINTING | rx `04 04 <code>` | report error, keep link and keepalives | RECOVERABLE_ERROR | EXP-002 (iOS) | CONFIRMED |
| RECOVERABLE_ERROR | rx `04 03` | report stage | PRINTING | EXP-002: resumed without re-transfer after the cartridge was fixed | CONFIRMED |
| PRINTING | rx `04 06` | wait ~2 s, close | COMPLETED | EXP-013, 016, 021 | CONFIRMED |
| any connected | rx `04 01` / `02` / `32` in other states | `02`: answer; others ignored | same | EXP-002 | CONFIRMED (iOS behaviour) |
| TRANSFERRING | no ACK in 10 s | abort | FATAL_ERROR | — | impl |
| TRANSFERRING | ACK ≠ `01 05 01 00` | abort | FATAL_ERROR | — | impl |
| TRANSFERRING | pull out of range / wrong size | abort | FATAL_ERROR | — | impl |
| TRANSFERRING | rx `65 01` | abort | FATAL_ERROR | EXP-013 att. 1 (printer sent it) | proposed (reference ignores it) |
| PRINTING | rx `04 05` | abort | FATAL_ERROR | android-static | proposed (never observed) |
| any | link lost | abort | FATAL_ERROR | — | impl |
| any connected | job timeout 360 s | abort | FATAL_ERROR | — | impl |
| HANDSHAKE | no hello / info / ready within a timeout | close | FATAL_ERROR | — | proposed |
| RECOVERABLE_ERROR | user cancels | send `0B`? close? | FATAL_ERROR | — | proposed; cancel frame untested |

## 4. Notes

- The printer, not the host, decides when transfer ends: the host knows the data phase is over only when
  the pulled bytes reach the job length or the printer starts reporting `04 03`. Status `04 03` can arrive
  before the last `09` finishes sending (EXP-013: first `04 03` at 12 805 ms, last data at 12 815 ms).
- Errors during the transfer phase were not observed; in EXP-002 the errors arrived after the full image
  was transferred, during preparation.
- Re-sending a job after a link loss could print twice. The reference retries a connection only when no
  frame was sent (camera `bt_link.c`); a portable host should keep that rule.
- The reference has no states for PRINTING and RECOVERABLE_ERROR; it reports them through
  `print_status_cb_t`. A portable core should make them explicit (see
  [`../docs/architecture.md`](../docs/architecture.md)).
