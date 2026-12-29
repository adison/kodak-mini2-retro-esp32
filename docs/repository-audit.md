# Repository audit (2026-12-29)

Scope: every tracked Markdown file, `firmware/components/p210r_spp/`, `firmware/p210r-camera/main/`,
`firmware/esp32s31-spp-probe/main/`, `tools/`, `tests/`, `src/`. Branch `refactor-for-agent`, based on
tag `v0.1` (`cc22893`). Raw captures under `captures/` were read locally; they are git-ignored.

Severity: **Critical** = a reader following the document would build something that fails or is unsafe;
**High** = wrong or missing information that a porter needs; **Medium** = outdated or inconsistent, misleads
but does not break; **Low** = cosmetic or navigation.

## 1. Current architecture (as implemented)

| Layer | Files | Platform dependencies |
|---|---|---|
| Application (camera printer) | `firmware/p210r-camera/main/app_main.c`, `cam.c`, `ui.c` | ESP-IDF, BSP, PPA, HW JPEG, LCD, touch |
| Printer link (discovery, SDP, connect, bond repair) | `firmware/p210r-camera/main/bt_link.c`, `bt_scan.c`, `printer_store.c` | Bluedroid GAP/SPP, NVS |
| Printer selection logic | `firmware/p210r-camera/main/printer_pick.c` | none (pure C, host-tested) |
| Print session + job state machine | `firmware/components/p210r_spp/print_job.c` | FreeRTOS stream buffer, `probe_log` |
| Serialized SPP writer | `firmware/components/p210r_spp/spp_tx.c` | FreeRTOS mutex/event group, `esp_spp_write`, `ESP_SPP_WRITE_EVT` semantics |
| JPEG header rewrite + padding | `firmware/components/p210r_spp/jpeg_normalize.c` | none (pure C, host-tested) |
| Logging / clock | `firmware/components/p210r_spp/probe_log.c` | `esp_timer`, `printf` |
| Experiment firmware | `firmware/esp32s31-spp-probe/` | ESP-IDF, Bluedroid |
| Host tools (capture analysis) | `tools/*.py` | macOS (PacketLogger, IOBluetooth via PyObjC) for capture; parsers are pure Python |

There is no transport abstraction: `print_job.c` calls `spp_tx_frame()` directly and receives bytes through
`print_on_rx()` from the Bluedroid callback. The protocol state machine, the RX reassembly and the keepalive
timer live in one function (`print_run()`), with module-level static state (one session at a time).

## 2. Documentation problems

| # | File / section | Problem | Severity | Recommended correction | Evidence |
|---|---|---|---|---|---|
| D1 | `P210R_BLUETOOTH_GUIDE.md` §2 row "RFCOMM 安全等級" | Says no authentication is needed (`ESP_SPP_SEC_NONE`, Confirmed). The printer authenticates and encrypts every link with the stored link key even when the host asks for no security; a stale key makes RFCOMM fail with `HCI_ERR_AUTH_FAILURE`. | High | Host-side security level may be `SEC_NONE`, but the link is authenticated by the printer; document bond handling. | EXP-007 (HCI: auth + encryption on Mac links), EXP-021 |
| D2 | `PROTOCOL_NOTES.md` "Device identity", row Firmware | `TBD`, but EXP-001/002 recorded firmware iAP2 `1.02.0`, hardware `1.0.0`, PPVP info `6.4`. | Medium | Fill in; keep the source of each value. | EXP-001, EXP-002, EXP-010 |
| D3 | `PROTOCOL_NOTES.md` header (lines 3–11) | Says status is "static analysis plus one iOS capture" and "No item here is Confirmed"; section D and later ESP32 experiments confirmed most of it. | Medium | Freeze the file as historical; point to `SPEC/`. | EXP-009…021 |
| D4 | `PROTOCOL_NOTES.md` Open items 1–2 | Item 1 ends "Next: info reply + keepalive (Exp 011)" (done). Item 2 says acceptance of a non-Prinics JPEG is untested (EXP-016 printed one). | Medium | Mark superseded in `SPEC/`; leave the historical text. | EXP-011, EXP-016 |
| D5 | `EVIDENCE_LOG.md` "Earlier experiments" | Says Experiment 019 (printer search) is "built and flashed but not run". It ran on 2026-12-29 and failed for a different reason (stale link key); EXP-021 covers it. No section with ID 019 exists. | Medium | Note that 019 was never recorded as its own experiment and is superseded by EXP-021. | EXP-021 |
| D6 | `README.md` Status table, row Image | Lists "rotated 180°" as part of the image format. The printer does not rotate; 180° is the official app's convention for which edge is "up". | Medium | Separate printer requirement (row 0 printed first) from app convention. | EXP-013 |
| D7 | `DESIGN.md` | Pre-discovery design: transport "TBD", BLE/Wi-Fi decision tree, Python async API. Superseded by the observed SPP design. | Medium | Mark historical; replace with `docs/architecture.md`. | EXP-002, EXP-009 |
| D8 | `RUNBOOK.md` A–H | Discovery runbook from day 1 (Android HCI snoop, BLE scans). Still useful as history; sections D-3/D-4 are referenced by other docs. | Low | Keep; add a header saying it is the discovery runbook, not the porting guide. | — |
| D9 | `src/kodak_p210r/` | Placeholder Python package with no protocol code; easy to mistake for a host driver. | Low | Say so in README (done in v0.1) and in the porting guide. | — |
| D10 | `firmware/p210r-camera/README.md` "Build and flash" vs root `README.md` | Camera README uses the `sdkconfig.print` overlay to enable printing; root README says to use `menuconfig`. Both work; the overlay is the reproducible one. | Low | Root README points to the camera README. | — |
| D11 | Confidence labels across files | `PROTOCOL_NOTES.md` uses Code/Inferred/Unknown; the guide uses Confirmed/Likely/[INFERRED]/[UNVERIFIED]; evidence logs use Confirmed/Likely/Inferred/Unknown. "Code" (Android static analysis) mixes a source with a confidence. | High | One label set (`SPEC/README.md`) plus a separate **source** field (`android-static`, `ios-capture`, `esp32-hw`, `mac-hci`). | — |
| D12 | Experiment IDs | Headings use "Experiment 013", text uses "Exp 013", "Exp 020B", "Exp 017–018". | Low | New documents use `EXP-NNN[a-z]`; `EVIDENCE/evidence-index.md` maps them to headings. Historical text unchanged. | — |
| D13 | Protocol facts spread over 4 files | Frame table, handshake and image rules repeated in `PROTOCOL_NOTES.md`, the guide, `docs/BT_FLOW_SUMMARY.md` and `README.md`, with small differences (D1, D6). | High | `SPEC/` becomes the single source; the others become summaries that link to it. | — |
| D14 | `firmware/components/p210r_spp/include/print_job.h` comment | Points to the guide §5 as the protocol definition. | Low | Point to `SPEC/print-job.md` (comment-only change; deferred so firmware stays untouched). | — |

## 3. Code / documentation inconsistencies and implementation facts

| # | Topic | Implementation (file:line) | Documentation | Severity | Note |
|---|---|---|---|---|---|
| C1 | Begin-transfer `07` p1 | Always `07 00 00 00` (`print_job.c:27`); ACK must equal `01 05 01 00` exactly (`print_job.c:200`). | Notes: "p1 = handle from ACK" (Android), "p1 = p3 of the ACK" (iOS reading). | Medium | Which ACK byte is the handle is INFERRED (p3, value 0 in every capture). A non-zero ACK p3 would abort the ESP32 job. |
| C2 | Keepalive during transfer/printing | Sent every 3 s in every state from READY on, including transfer and printing (`print_job.c:258`). | Guide: "every 3–5 s" in idle. | Medium | Whether the iOS app keeps polling during transfer was not measured. ESP32 behaviour printed fine (EXP-013, 016, 021). |
| C3 | RX frame size limit | Body > 256 B → abort "RX DESYNC" (`print_job.c:19,217`). | Not documented. | Medium | Largest observed printer frame body: 32 B (info). Implementation limit, not a protocol limit. |
| C4 | RX overflow | 2048-byte stream buffer; overflow drops bytes and logs (`print_job.c:74,87`). | Not documented. | Medium | Dropped bytes desynchronize the parser; detected only if a bad length > 256 follows. |
| C5 | `0x65` from printer | Ignored (no case in `on_frame`). | Notes: printer sent `65 01` ~110 s after a stall (EXP-013 attempt 1). | Medium | ESP32 then waits for the 360 s job timeout. |
| C6 | `0x32` and status `p1` 2/8 | Ignored. | Notes: meanings Android-only or unknown. | Low | Harmless as observed. |
| C7 | Completion | After `04 06` waits 2 s, returns; sends no `0x01` or `0x65`. | Notes: Android sends `0x01` after done [INFERRED]; iOS sent neither. | Low | Matches iOS. |
| C8 | Timeouts | ACK 10 s, whole job 360 s, no per-pull watchdog (`print_job.c:16-18`). | Android: ~30 s per pull (static). | Medium | Document as implementation choices. |
| C9 | Job length | `print_set_job` rejects lengths not a multiple of 1024 (`print_job.c:55`). | Notes C: Android SPP sends the file unchanged; iOS pads to 1 KiB. | High | Whether padding is **required** by the printer is UNKNOWN (never tested unpadded). |
| C10 | JPEG normalization | Camera app always normalizes (`cam.c` → `jpeg_normalize`). | Guide §6: raw S31 output never tested. | High | Whether the printer needs the iOS segment layout is UNKNOWN. |
| C11 | Security on connect | Camera: `ESP_SPP_SEC_NONE` (`bt_link.c`), bond repair on `HCI_ERR_AUTH_FAILURE`; probe: optional `SEC_AUTHENTICATE`, IO cap NoInputNoOutput (`esp32s31-spp-probe/main/main.c:105,258`). | See D1. | High | Pairing is SSP just works; the printer, not the host, enforces authentication. |
| C12 | Write path | 990-byte chunks, one frame under one mutex, re-send of partially accepted writes, 50-retry cap, 10 s write-event timeout (`spp_tx.c`). | Guide §7 summarizes. | Low | Depends on Bluedroid reporting the accepted length in `ESP_SPP_WRITE_EVT`. |
| C13 | Pull validation | Rejects `len == 0` and ranges outside the job; does not require sequential offsets (`print_job.c:170`). | Not documented. | Low | Printer pulls were always sequential. |

## 4. Missing specifications

| # | Missing | Severity | Where it goes |
|---|---|---|---|
| M1 | One formal message catalogue with direction, layout, state, evidence, confidence | High | `SPEC/messages.md` |
| M2 | Formal state machine (normal and abnormal transitions) | High | `SPEC/state-machine.md` |
| M3 | Stream reassembly rules and malformed-input behaviour | High | `SPEC/framing.md` |
| M4 | Difference between pull size, frame size, write size and stack buffer | High | `SPEC/print-job.md` |
| M5 | Printer requirement vs encoder choice for the image | High | `SPEC/image-format.md` |
| M6 | Transport requirements independent of ESP-IDF (pairing, OUI, SDP channel) | High | `SPEC/transport.md` |
| M7 | Error catalogue separating observed codes from Android-only codes | Medium | `SPEC/errors.md` |
| M8 | Compatibility matrix (what was tested, what was not) | Medium | `SPEC/compatibility.md` |
| M9 | Evidence index with stable IDs and file locations | High | `EVIDENCE/evidence-index.md` |

## 5. Missing tests

| # | Gap | Severity |
|---|---|---|
| T1 | `print_job.c` (handshake, job state machine, reassembly, pull handling, timeouts) has **no test**. It needs FreeRTOS and `spp_tx`, so it cannot be built on the host as is. | High |
| T2 | `spp_tx.c` (partial writes, congestion, close during write) has no test; it is Bluedroid-specific. | High |
| T3 | No golden vectors: tests use synthetic streams only (`tests/test_parsers.py`). | High |
| T4 | `bt_link.c` bond-repair path verified once on hardware (EXP-021), no test. | Medium |
| T5 | What the existing tests verify: capture parsers (PPVP split, iAP2 checksums, RFCOMM UIH), serial-log parser, `spp_listen` offline helpers, JPEG compare tool, `jpeg_normalize.c`, `printer_pick.c`, `tap_filter.c`, `uyvy_check.c` — 55 tests on `main`. | — |

## 6. Portability limitations

| # | Limitation | Severity |
|---|---|---|
| P1 | `print_job.c` mixes protocol logic with FreeRTOS (stream buffer, ticks) and logging. | High |
| P2 | `spp_tx.c` encodes Bluedroid write semantics (partial acceptance reported in the write event). | High |
| P3 | Module-level static state: one session, one job, not re-entrant. | Medium |
| P4 | Status reporting goes through a single global callback. | Low |
| P5 | Bond repair, discovery and SDP live in the camera app (`bt_link.c`), not in a reusable layer. | Medium |
| P6 | `jpeg_normalize.c` and `printer_pick.c` are already portable (pure C, host-tested). | — |

## 7. Potential architectural problems

| # | Problem | Severity |
|---|---|---|
| A1 | RX overflow (C4) silently corrupts the stream; a portable core should report overflow as a session error. | Medium |
| A2 | `0x65` (printer gives up) is not surfaced (C5), so a stalled job waits up to 360 s. | Medium |
| A3 | Keepalive timer and frame handling share one loop; a long `09` write blocks keepalives (acceptable today because the printer pulls). | Low |
| A4 | The job buffer must stay valid for the whole session (documented in `print_job.h`), with no ownership type. | Low |

## 8. Recommended changes (this branch)

Documentation only, no firmware changes:
1. Add `SPEC/` (English, plus `SPEC/zh-TW/` translation), `EVIDENCE/`, `docs/architecture.md`,
   `docs/porting-guide.md`, `docs/platform-requirements.md`, `docs/test-strategy.md`,
   `docs/documentation-maintenance.md`.
2. Add golden vectors under `tests/vectors/` (not `TESTS/`: the volume is case-insensitive APFS, where
   `TESTS/` and `tests/` are the same directory). Captured vectors come from git-ignored captures through a
   reproducible script; synthetic vectors are labelled.
3. Add short "historical / summary — see SPEC" headers to `PROTOCOL_NOTES.md`, `DESIGN.md`, `RUNBOOK.md`,
   the guide and `docs/BT_FLOW_SUMMARY.md`; correct D1, D5, D6 where the evidence is clear.
4. Rewrite `README.md` as the entry point.

Next phase (not on this branch without approval): extract a host-buildable protocol core from `print_job.c`
behind the adapter proposed in `docs/architecture.md`, and test it with the vectors (T1).
