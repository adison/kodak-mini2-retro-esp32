# Architecture

Three parts, kept apart on purpose: **what exists today** (§1), **the proposed portable architecture**
(§2–§4), and **the refactoring needed to get there** (§5). Nothing in §2–§4 is implemented yet.

Protocol behaviour is defined in [`../SPEC/`](../SPEC/README.md); this document only describes code structure.

## 1. Current implementation (tag v0.1)

```text
firmware/p210r-camera/main/          application (ESP-IDF, ESP-Mosaico BSP)
  app_main.c   UI state machine, USB console
  cam.c        camera, PPA rotate, HW JPEG  -> jpeg_normalize()
  bt_link.c    Bluedroid init, GAP/SPP callbacks, SDP, connect, bond repair, print_run()
  bt_scan.c    inquiry + name filter          -> printer_pick.c (pure C)
  printer_store.c  NVS: saved printer

firmware/components/p210r_spp/       shared by the camera app and the probe
  print_job.c       PPVP session + job state machine, RX reassembly, keepalive timer
  spp_tx.c          serialized writer over esp_spp_write, partial-write re-send
  jpeg_normalize.c  JPEG header rewrite + 1 KiB padding (pure C)
  probe_log.c       timestamped log lines (esp_timer, printf)
```

Data flow in one print (camera app):

```mermaid
flowchart LR
    A[app_main: CONFIRM] --> B[cam: JPEG + normalize + pad]
    B --> C[bt_link_print]
    C --> D[SDP + esp_spp_connect]
    D -->|ESP_SPP_DATA_IND_EVT| E[print_on_rx]
    E --> F[(stream buffer 2 KiB)]
    F --> G[print_run loop: parse, on_frame]
    G --> H[spp_tx_frame]
    H -->|esp_spp_write / WRITE_EVT / CONG_EVT| D
    G -->|print_status_cb_t| A
```

### Platform dependencies by file

| File | Platform-independent logic | ESP-IDF / FreeRTOS / Bluedroid dependencies |
|---|---|---|
| `jpeg_normalize.c` | all | none (`string.h` only); static scratch state → not re-entrant |
| `printer_pick.c` | all | none |
| `print_job.c` | frame parsing, state machine, pull validation, frame constants | `xStreamBuffer*` (RX queue), `pdMS_TO_TICKS`, `sdkconfig.h`, `now_ms()`/`log_line()` from `probe_log` |
| `spp_tx.c` | chunking a frame, re-sending the unaccepted tail | `esp_spp_write`, `ESP_SPP_WRITE_EVT`/`CONG_EVT` semantics, FreeRTOS mutex + event group |
| `probe_log.c` | line format | `esp_timer_get_time`, `printf` to the USB console |
| `bt_link.c` | retry policy (refused → remove bond → retry once; unreachable → search again) | Bluedroid GAP/SPP API, `esp_bt_gap_remove_bond_device`, controller init |
| `bt_scan.c` | — | Bluedroid inquiry events |
| `printer_store.c` | — | NVS |

### Current limitations (see audit §6–§7)

- No transport interface: `print_job.c` calls `spp_tx_frame()` directly and is fed by the Bluedroid callback.
- Module-level static state: one session and one job at a time.
- PRINTING and RECOVERABLE_ERROR are not states, only callback notifications.
- RX overflow drops bytes; `0x65` from the printer is ignored; no per-pull watchdog.

## 2. Proposed layers

```text
+--------------------------------------------------------------+
| Application         UI, camera, image pipeline, printer list |
+--------------------------------------------------------------+
| p210r_core          PPVP framing, session/job state machine, |
|  (pure C99)         keepalive scheduling, error mapping,     |
|                     JPEG normalize/pad helpers               |
+--------------------------------------------------------------+
| p210r_port API      transport + time + log + memory          |
|  (this document §3) callbacks, explicit buffer ownership     |
+--------------------------------------------------------------+
| Platform adapter    ESP-IDF Bluedroid | BTstack | BlueZ | ... |
|                     discovery, SDP, RFCOMM, bonds, writes    |
+--------------------------------------------------------------+
```

Rules for the core:
- No OS calls, no heap allocation inside the core (caller supplies buffers), no global state (all state in a
  `p210r_session_t` the caller owns).
- Event-driven: the core never blocks. The adapter calls `p210r_on_rx()`, `p210r_on_write_done()`,
  `p210r_on_link_closed()` and `p210r_tick(now_ms)`; the core calls back through the port struct.
- The core does not know about SDP, pairing, or bonds; those are adapter duties
  ([`../SPEC/transport.md`](../SPEC/transport.md)).

## 3. Proposed platform adapter API (proposal, C)

```c
/* p210r_port.h — PROPOSAL, not implemented. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct p210r_event;                        /* stage, error code, reason; defined by the core */
typedef struct p210r_session p210r_session_t; /* opaque size known to the caller; no heap */

typedef enum {
    P210R_LINK_OK = 0,
    P210R_LINK_BUSY,        /* write accepted 0 bytes now; retry after on_write_ready */
    P210R_LINK_CLOSED,
    P210R_LINK_ERROR,
} p210r_link_status_t;

typedef struct p210r_port {
    void *ctx;                                     /* adapter-owned */
    /* Write up to len bytes. Returns bytes accepted (0..len) via *accepted.
     * Buffer is borrowed only for the duration of the call (adapter copies
     * if it needs the bytes later). Partial acceptance is normal. */
    p210r_link_status_t (*write)(void *ctx, const uint8_t *buf, size_t len, size_t *accepted);
    void (*close)(void *ctx);                      /* async; adapter later calls p210r_on_link_closed */
    uint32_t (*now_ms)(void *ctx);                 /* monotonic, wraps at 2^32 */
    void (*log)(void *ctx, int level, const char *fmt, ...);   /* may be NULL */
    void (*on_event)(void *ctx, const struct p210r_event *ev); /* status to the app */
} p210r_port_t;

typedef struct p210r_job {
    const uint8_t *data;   /* padded JPEG; must stay valid until COMPLETED/FATAL_ERROR */
    uint32_t len;          /* multiple of 1024 (SPEC/image-format.md) */
    uint32_t token;
} p210r_job_t;

/* Core entry points, called by the adapter (any context that is not
 * re-entered; the adapter serializes calls, e.g. one task or one loop). */
void p210r_session_init(p210r_session_t *s, const p210r_port_t *port,
                        uint8_t *rx_buf, size_t rx_cap);          /* rx_cap >= 8 + 256 */
void p210r_on_link_open(p210r_session_t *s);
void p210r_on_rx(p210r_session_t *s, const uint8_t *data, size_t len);  /* copies */
void p210r_on_write_ready(p210r_session_t *s);                   /* congestion cleared */
void p210r_on_link_closed(p210r_session_t *s);
void p210r_tick(p210r_session_t *s);                              /* every <= 100 ms */
bool p210r_start_job(p210r_session_t *s, const p210r_job_t *job); /* in READY only */
```

| Concern | How the proposal handles it |
|---|---|
| connect / disconnect | Adapter-side (discovery, SDP, RFCOMM, bond repair). Core sees `on_link_open` / `on_link_closed`; asks for `close`. |
| read | Push model: `p210r_on_rx` with any number of bytes; core reassembles ([`../SPEC/framing.md`](../SPEC/framing.md)). |
| write, partial writes | `write` returns accepted count; core keeps a cursor into the current frame and continues on `on_write_ready` or the next `tick`. Frames are never interleaved. |
| async callbacks | All core entry points must be called from one serialized context; the adapter posts stack callbacks into it. |
| time / timeouts | `now_ms` + `p210r_tick`; core owns keepalive (3 s), ACK (10 s), pull watchdog, job timeout. |
| synchronization | None inside the core; the serialized-context rule replaces locks. |
| memory | Caller-provided RX buffer and session struct; the job buffer is borrowed (lifetime in `p210r_job_t`). No `malloc`. |
| logging | Optional `log` callback; core never prints. |
| connection loss | `on_link_closed` in any state → FATAL_ERROR event with reason; never auto-resend after a `09` was sent. |
| buffer lifetime | `write` buffer borrowed for the call only; `on_rx` data copied before return; job data borrowed until a terminal event. |

## 4. Mapping the current code to the proposal

| Proposal | Comes from |
|---|---|
| `p210r_core` framing + state machine | `print_job.c` (`parse_rx`, `on_frame`, `on_status`, `on_pull`, constants) without FreeRTOS |
| partial-write cursor | the re-send loop in `spp_tx.c:write_chunk` |
| ESP-IDF adapter | `bt_link.c` + the Bluedroid half of `spp_tx.c` + a task that calls `p210r_tick` |
| JPEG helpers | `jpeg_normalize.c` unchanged (later: pass scratch state in to make it re-entrant) |
| printer list | `printer_pick.c` unchanged |

## 5. Required refactoring (not done; needs approval)

1. Extract `p210r_core.{h,c}` from `print_job.c`; keep `print_job.c` as a thin ESP-IDF wrapper so the
   camera app and probe build unchanged.
2. Build the core on the host and run it against `tests/vectors/` (see
   [`test-strategy.md`](test-strategy.md)).
3. Add the missing behaviour behind tests: handle `0x65`, RX overflow as an error, pull watchdog, explicit
   PRINTING / RECOVERABLE_ERROR states, tolerant ACK `p3` (audit C1) — each change needs its own decision
   because it alters behaviour that is proven on hardware.
4. Move discovery / SDP / bond repair into `ports/esp-idf/`; keep the retry policy documented in
   [`../SPEC/errors.md`](../SPEC/errors.md) §3.
5. Re-verify on hardware: one connection test (no sheet) and one print.
