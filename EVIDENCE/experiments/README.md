# Experiment records

Records stay in `../../EVIDENCE_LOG*.md` (see [`../evidence-index.md`](../evidence-index.md)). New
experiments go at the end of `EVIDENCE_LOG.md`. Use this template:

```markdown
## Experiment NNN — <short title>

- Date/time: <UTC>. Approved by the user: <yes/no; sheets used>
- Question: <one sentence>
- Host / firmware: <board, SDK, commit, firmware SHA-256>
- Procedure: <steps; what is sent to the printer>
- Observations: <raw facts, frames, timings; no interpretation>
- Files: <capture paths> with SHA-256
- Interpretation: <with [INFERRED] / [HYPOTHESIS] marks>
- Confidence: <CONFIRMED / OBSERVED / INFERRED / HYPOTHESIS / UNKNOWN> and why
- Next: <next question>
```

After writing it: add a row to `../evidence-index.md` §1, update the traceability table §2 for any SPEC
change, and update both `SPEC/` and `SPEC/zh-TW/`.
