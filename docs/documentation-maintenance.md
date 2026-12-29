# Documentation maintenance

How to keep the specification, the evidence and the code consistent.

## 1. Document roles

| Document | Role | Who wins on conflict |
|---|---|---|
| `SPEC/*.md` (English) | Authoritative protocol description | **wins** |
| `SPEC/zh-TW/*.md` | Translation of `SPEC/` | English wins; fix the translation |
| `EVIDENCE_LOG*.md` | Immutable experiment records | Facts in a record win over any interpretation elsewhere |
| `EVIDENCE/evidence-index.md` | Index + traceability | Must match the logs and `SPEC/` |
| `docs/architecture.md`, `porting-guide.md`, `platform-requirements.md`, `test-strategy.md` | Engineering guidance | Must not contradict `SPEC/` |
| `docs/repository-audit.md` | Snapshot of known problems (dated) | Update or add a dated section; do not rewrite history |
| `P210R_BLUETOOTH_GUIDE.md`, `docs/BT_FLOW_SUMMARY.md`, `README.md` | Summaries | `SPEC/` wins |
| `PROTOCOL_NOTES.md`, `DESIGN.md`, `RUNBOOK.md`, `WORKLOG.md` | History | Frozen (WORKLOG is append-only) |
| Code comments | Describe the code | If a comment states protocol behaviour, it must match `SPEC/` |

## 2. When something new is learned

1. Write the experiment record first (`EVIDENCE_LOG.md`, template in `EVIDENCE/experiments/README.md`).
2. Add the row to `EVIDENCE/evidence-index.md` §1.
3. Update the affected `SPEC/` section in English, with the label and the `EXP-NNN` reference.
4. Update the same section in `SPEC/zh-TW/` in the same commit.
5. Update the traceability table (`EVIDENCE/evidence-index.md` §2). If the change contradicts an older
   statement, add it to §3 "Superseded statements" — do not delete the old text where it was recorded.
6. If a summary (README, guide, BT_FLOW_SUMMARY) states the changed fact, update it or point it to SPEC.
7. If the reference implementation now disagrees with `SPEC/`, add a dated finding to
   `docs/repository-audit.md` instead of silently changing either side.
8. If new capture bytes are useful as vectors, add them in `tools/extract_vectors.py` and regenerate.

## 3. Labels

Use exactly the six labels of `SPEC/README.md` (CONFIRMED, OBSERVED, INFERRED, HYPOTHESIS, UNKNOWN,
SUPERSEDED) plus a source tag (`android-static`, `ios-capture`, `mac-host`, `esp32-hw`, `user-visual`,
`impl`). Promote a label only with new evidence:

| From → To | Requires |
|---|---|
| HYPOTHESIS → OBSERVED | One direct observation on the printer |
| OBSERVED → CONFIRMED | A repeat, or a byte-level capture that leaves no other reading |
| android-static anything → OBSERVED/CONFIRMED | A printer observation; static analysis alone never promotes |
| anything → SUPERSEDED | A newer record that contradicts it; link to it |

## 4. Rules for every change

- No protocol detail without evidence or an explicit HYPOTHESIS/UNKNOWN label.
- Never document firmware-update commands as usable.
- Do not write printer addresses, serial numbers, link keys, the MFi certificate or personal data; use
  `xx:xx:xx:xx:73:D3`. Before committing, scan staged files for the full address and serial.
- Keep each Markdown file under 300 lines; split by topic if needed.
- In tables, do not put `|` inside code spans (GitHub splits the cell).
- Keep experiment IDs stable (`EXP-NNN[suffix]`); never renumber.

## 5. Validation checklist (before a documentation commit)

| Check | How |
|---|---|
| Relative links resolve | `uv run python tools/check_docs.py` |
| Mermaid blocks are well-formed | same script (fenced, known diagram type, balanced); render on GitHub to be sure |
| Every `EXP-NNN` used exists in the index | same script |
| English and zh-TW SPEC have the same files and section count | same script |
| Host tests pass | `uv run python -m unittest discover -s tests` |
| Vectors still match captures (if captures are present) | `uv run python tools/extract_vectors.py --check` |
| No private identifiers staged | grep the staged diff for the full printer address and serial |
