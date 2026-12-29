# Session handshake

From RFCOMM open to "ready to print". Frames: [messages.md](messages.md).

## 1. Normal sequence (CONFIRMED, EXP-011; timings from `esp32-probe-20261228T154536Z`)

| t (ms from open) | Dir | Frame | Note |
|---:|---|---|---|
| 0 | — | RFCOMM open | SDP returned channel 1 or 2 |
| +39 | ← | `64 00 00 00 00000000` | hello |
| +40 | → | `64 01 00 00 00000000` | hello reply (host may answer at once) |
| +75 | ← | `02 06 04 34 00000020` + 32 B | info |
| +76 | → | `02 01 03 00 00000000` | info reply |
| +107 | ← | `04 01 03 02 00000001` + `0F` | status ready (unsolicited) |
| +5000 … | → | `03 00 00 00 00000000` | keepalive, every 3–5 s |
| +10–25 ms after each | ← | `04 01 .. .. 00000001` + 1 B | status |

```mermaid
sequenceDiagram
    participant H as Host
    participant P as P210R
    Note over H,P: RFCOMM open
    P->>H: 64 00 hello
    H->>P: 64 01 hello reply
    P->>H: 02 06 04 34 info (32 B)
    H->>P: 02 01 03 00 info reply
    P->>H: 04 01 status ready
    loop keepalive
        H->>P: 03
        P->>H: 04 status
    end
```

The host is READY after the first `04 01` that follows its info reply.

## 2. Host rules

1. Wait for `64 00` before sending anything. (Sending first was never tested; UNKNOWN.)
2. Answer `64 00` with `64 01` once.
3. Answer **every** `02` info frame with `02 01 03 00` (the printer repeats info during a session; iOS
   answered all four).
4. Start keepalives once READY. Period 3 s works (reference); iOS used 3–5 s.
5. Ignore unknown frame types (consume by `len`).

## 3. Abnormal sequences

| Case | What happens | Label | Evidence | Host action |
|---|---|---|---|---|
| Host never answers `64 00` | Printer sends nothing more; link stays up ≥ 20 s; blue LED stays off | CONFIRMED | EXP-009, EXP-012 phase A | Time out (proposal: 5 s) and close |
| Hello reply late (10 s) | Printer still answers with info | CONFIRMED | EXP-012 | — |
| Info reply late (10 s) | Printer still sends ready | CONFIRMED | EXP-012 | — |
| No `64 00` after open | Seen only with Apple-OUI hosts (silence) | CONFIRMED | EXP-003…008, EXP-020B | Check the host address OUI ([transport.md](transport.md)); close after a timeout (reference: phase timeouts in the probe; camera: 360 s job timeout — audit C8) |
| `64 00` with `p1 ≠ 0` | Never observed | UNKNOWN | — | Ignore (reference only matches p1 = 0) |
| Info never arrives after hello reply | Never observed | UNKNOWN | — | Time out and close (proposal) |
| Ready never arrives after info reply | Never observed; ready came within 30 ms in every run | UNKNOWN | — | Time out (proposal: 5 s) |
| RFCOMM refused after SDP succeeds | Stale link key (`HCI_ERR_AUTH_FAILURE`) | CONFIRMED | EXP-021 | Delete the bond, reconnect once |
| Page timeout | Printer off or auto powered-off | CONFIRMED | EXP-009 run 1 | Report "printer unreachable"; nothing was sent |
| Status `04 04` during READY | Printer reports an error before the job (e.g. no cartridge) | INFERRED from EXP-002, where errors arrived after the start | EXP-002 | Report; do not start the job until `04 01` |

## 4. What the handshake tells the host

- Firmware version (`p1.p2` of info), printer type id (`p3`), battery raw (`body[1..2]`), last job token
  (`body[4..7]`). Field meanings except the type id value are INFERRED; see [messages.md](messages.md).
- The blue LED on the printer marks an accepted PPVP session (on after the hello reply, off at close;
  OBSERVED in EXP-010 and EXP-012, not reported in EXP-011).

## 5. Session end

- Normal: host closes RFCOMM after the job (reference: 2 s after `04 06`). No PPVP bye is needed
  (CONFIRMED: iOS and ESP32 both just closed).
- The printer may send `65 01` after a stalled job (OBSERVED once, EXP-013 attempt 1).
- The printer did not close an idle accepted session within 30 s (EXP-012). Longer idle behaviour UNKNOWN.
