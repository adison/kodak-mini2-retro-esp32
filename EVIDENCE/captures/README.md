# Capture inventory (git-ignored files)

Raw captures live under `captures/` and are **not** in git: they contain the printer's full Bluetooth
address and serial number, link-layer data, and (iOS trace) the printer's MFi certificate. This list lets
anyone holding the files check they have the same bytes. SHA-256 values match the evidence logs.

| File (under `captures/`) | Experiment | Used by | SHA-256 |
|---|---|---|---|
| `bluetooth/ios-print-001.pklg` | EXP-002 | source of all iOS derived files | `2b631ac50ef1cbfe799d7664d8a400d25607f067b5730bcebdb9c430546ccb18` |
| `bluetooth/analysis/ios-print-001.rx.ea.bin` | EXP-002 | vectors `PPVP-RX-*` (printer→host PPVP stream, EA header stripped) | `41059f79f9fa40c5cb2cc780709e2a99117df6f0a12b4cd76a54a28f9fd22ee0` |
| `bluetooth/analysis/ios-print-001.tx.ea.bin` | EXP-002 | vectors `PPVP-TX-*` (host→printer PPVP stream) | `7ca424dce429dad0c13c13b5d3ccb5f8583488bdeaf103e12de0c242db57efe5` |
| `bluetooth/analysis/ios-print-001.job.jpg` | EXP-002 | vector `IMG-IOS-JOB-01` (committed copy) | `d53f64fe1e75bf4c1e49a3810ab93891415f8ec7b45855e1f5a577fc694b45b7` |
| `app_transactions/test-rgbw-640x1024.png` | EXP-002 | source image of the iOS job | `fb5894e414f0b2106dada80b16d884c1bc8d2503bfe69ef208d09aedcc8cb1d1` |
| `esp32/esp32-probe-20261228T154536Z.log` | EXP-011 | handshake timing, vector `PPVP-RX-READY-01` | `8f4a20f5133bff765221be6c22bde8fd3576af46d7c7005a0413b5db4d512a7e` |
| `esp32/esp32-probe-20261228T161013Z.log` | EXP-013 att. 1 | `65 01` frame, partial-write failure | `f52201174050394565193bd76ad8636913d0ca2058e1e9b5ed90179d71e6012a` |
| `esp32/esp32-probe-20261228T161346Z.log` | EXP-013 att. 2 | print sequence, pull sizes | `bae2742e05909517aa68e06183e7d5758a5c9bfe6175a3df5f6b9918cc615d9a` |
| `esp32/esp32-probe-20261228T172523Z.log` | EXP-016 | 176 KB job, timing | `62d25e8a64187d46e32d9108e43037a29b7cf719836eea4f1976229830e3dbcb` |
| `esp32/esp32-probe-20261229T035818Z.log` | EXP-021 failure | auth failure after SDP | `c08179a1eb112f91effccc03e1d77c3ba6706fe8f6d0f7e2729e0bf10888e8a4` |
| `esp32/esp32-probe-20261229T040532Z.log` | EXP-021 fix | bond removal, re-pair, print | `4a76464991b3b272c6c5e433424036c27f0810faf22143798e3b53144f5200a7` |

Other logs and their hashes are listed in each experiment record. Regenerate the derived iOS files with
the pipeline in `RUNBOOK.md` D-2; regenerate committed vectors with `tools/extract_vectors.py`.
