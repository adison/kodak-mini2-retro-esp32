# Golden test vectors

`manifest.json` lists every vector. Small inputs are inline (`input_hex`); larger ones are files under
`data/` with a SHA-256 in the manifest. Loaded by `tests/test_vectors.py`.

| Field | Meaning |
|---|---|
| `id` | Stable ID. `PPVP-RX-*` printer→host, `PPVP-TX-*` host→printer, `IMG-*` image, `SYN-*` synthetic |
| `category` | `framing`, `malformed`, `protocol`, `stream`, `image` |
| `source` | `captured` (bytes from a real session) or `synthetic` (written by hand) |
| `evidence` | Experiment ID (`EXP-NNN`) for captured vectors, SPEC section for synthetic ones |
| `origin` | Capture file the bytes came from (git-ignored; see `EVIDENCE/captures/README.md`) |
| `input_hex` / `input_file` | The bytes |
| `expected` | Parsed header fields, frame counts, error kind and offset, or validity for the planned core |

## Provenance and privacy

- Captured vectors are whole PPVP frames or whole PPVP streams from EXP-002 (iOS app, iAP2 wrapper
  removed), EXP-011 and EXP-013 (ESP32 logs). They contain no iAP2 bytes (so no MFi certificate), no
  Bluetooth address and no serial number; `tools/extract_vectors.py` cuts only PPVP data, and the committed
  files were scanned for the printer address (both byte orders) and serial before commit.
- `IMG-IOS-JOB-01` is the official app's encoding of the repo's RGBW test pattern (no personal content).
- Synthetic vectors exist where no capture shows the case (malformed input, out-of-range pulls). Their
  expected results come from `SPEC/`, not from a printer.

## Regenerating

```sh
uv run python tools/extract_vectors.py --check   # needs the git-ignored captures; exit 0 = identical
uv run python tools/extract_vectors.py           # rewrite tests/vectors/ (deterministic)
```

Do not edit `manifest.json` by hand; change `tools/extract_vectors.py` and regenerate, so captured and
synthetic vectors stay reproducible.
