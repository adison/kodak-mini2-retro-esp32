# Evidence

This directory is an **index**. The evidence itself stays where it was recorded, so that history is not
rewritten:

| Kind | Location | Tracked in git |
|---|---|---|
| Experiment records 000–008 | [`../EVIDENCE_LOG_part1.md`](../EVIDENCE_LOG_part1.md) | yes |
| Experiment records 009–018 | [`../EVIDENCE_LOG_part2.md`](../EVIDENCE_LOG_part2.md) | yes |
| Experiment records 020 onward | [`../EVIDENCE_LOG.md`](../EVIDENCE_LOG.md) | yes |
| Raw captures (pklg, HCI, ESP32 serial logs, derived streams) | `../captures/` | **no** (git-ignored: printer address, serial, MFi certificate) |
| Golden test vectors derived from captures | [`../tests/vectors/`](../tests/vectors/README.md) | yes (redacted) |

| File | Content |
|---|---|
| [evidence-index.md](evidence-index.md) | Stable experiment IDs, what each proved, where it is recorded, and the SPEC ↔ evidence ↔ implementation traceability table |
| [captures/README.md](captures/README.md) | Inventory of the git-ignored capture files that the vectors and the SPEC depend on |
| [experiments/README.md](experiments/README.md) | Template and rules for new experiment records |
| [test-vectors/README.md](test-vectors/README.md) | Pointer to `tests/vectors/` |

## Experiment IDs

- Format `EXP-NNN` with an optional letter suffix (`EXP-014a`, `EXP-020B`), matching the heading
  "Experiment NNN" in the logs. The suffix keeps the case used in the original heading.
- IDs are never reused or renumbered. There is no record numbered 019: the printer-search build was flashed but its
  first real run failed for another reason and is recorded as `EXP-021`.
- `EXP-017–018` is one record covering two runs.

## Rules

1. Record first, interpret second: date/time (UTC), host, firmware hash, procedure, raw observations, file
   hashes, then interpretation with a confidence label.
2. Never delete or rewrite a past record. Corrections are appended ("Correction: …") or written in a new
   experiment that points back.
3. Failed experiments are evidence too (EXP-006, EXP-013 attempt 1, EXP-020B); keep them.
4. Do not commit printer addresses, serial numbers, link keys, the MFi certificate, or raw personal data.
   Write addresses as `xx:xx:xx:xx:73:D3`.
5. Every new claim in `SPEC/` needs an entry in the traceability table of
   [evidence-index.md](evidence-index.md).
