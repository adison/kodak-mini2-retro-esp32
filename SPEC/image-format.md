# Image format

The job body is a JPEG file. This document separates what the **printer** was shown to accept from what
the **ESP32 encoder** happens to produce.

## 1. Printer requirements (what is known)

| Property | Accepted (evidence) | Not tested | Label |
|---|---|---|---|
| Container | JFIF baseline JPEG (SOF0) | progressive, arithmetic, restart markers, EXIF/ICC | CONFIRMED |
| Size | 640 × 1024 (portrait) | other sizes | CONFIRMED for 640 × 1024 only |
| Components / sampling | 3 components, 4:4:4 (1×1) | 4:2:0, 4:2:2, grayscale | CONFIRMED |
| Quantization | iOS tables (≈ q97, values 1–2) and S31 HW q85 tables | very low quality | CONFIRMED (EXP-013, EXP-016) |
| Huffman | Annex K standard tables | optimized tables | CONFIRMED |
| Segment layout | iOS layout `SOI APP0 DQT SOF0 DHT SOS … EOI` (one DQT, one DHT, no COM) | the raw S31 layout (2 DQT, 4 DHT, COM) | CONFIRMED for the iOS layout only |
| Padding | zero bytes after EOI up to a multiple of 1024; job length = padded length | unpadded file | CONFIRMED padded works; whether padding is **required** is UNKNOWN |
| File size | 36 278 B (iOS), 112 640, 176 128 B padded (ESP32) | > 176 128 B | CONFIRMED up to 176 128 B |
| Orientation | Printer prints the JPEG as given: row 0 is printed at the edge that leaves the printer first. The printer does **not** rotate. | — | CONFIRMED (EXP-013, user-visual) |
| Colour | Printer applies its own colour handling; decoded iOS job is full-range (white 255) | colour profiles | OBSERVED |

The iOS job: `captures/bluetooth/analysis/ios-print-001.job.jpg` (git-ignored, SHA-256 `d53f64fe…b45b7`),
made from the repo's RGBW test pattern. A copy is committed as the golden vector `IMG-IOS-JOB-01`.

## 2. Application conventions (not printer requirements)

| Convention | Detail | Source |
|---|---|---|
| 180° rotation | The official iOS app rotates the photo 180° before encoding, so a print held with the first-out edge at the bottom shows the photo upright. The ESP32 app does the same (`P210R_CAM_PRINT_ROTATE_180`). | ios-capture, EXP-013 |
| 5:8 crop | 1024 × 640 centre crop of the 1280 × 720 sensor frame, then rotated to portrait. | impl (`firmware/p210r-camera/main/cam.c`) |
| Quality 97 | Reproduces the iOS quantization tables on the S31 encoder. Quality 85 also prints (EXP-016) and is the camera default. | EXP-014a, EXP-016 |
| Android path | Android app sends the image file unchanged over SPP (no padding) per static analysis. | android-static, never tested |

## 3. ESP32-S31 encoder vs iOS (EXP-014a, file comparison, no print)

| Item | iOS job | S31 hardware JPEG (q97) | Same |
|---|---|---|---|
| Frame | SOF0, 640 × 1024, 4:4:4 | same | yes |
| APP0 | JFIF 1.01, 1:1 | same | yes |
| DQT | 2 tables, one segment | same tables, two segments | tables yes, layout no |
| DHT | 4 Annex K tables, one segment | same tables, four segments | tables yes, layout no |
| COM | none | 13-byte COM of zeros | no |
| Scan length | 36 278 B | 19 290 B | no (encoder difference) |
| Decoded colours | — | max difference 2 | yes |

Because the raw layout was never sent to the printer, the camera app rewrites every encoder output with
`jpeg_normalize()` (`firmware/components/p210r_spp/jpeg_normalize.c`):
- keeps the first APP0, merges all DQT payloads into one DQT and all DHT payloads into one DHT, keeps SOF0
  and SOS, drops COM and APP1–APP15;
- rejects other markers (DRI, SOF2 progressive, …);
- writes `SOI APP0 DQT SOF0 DHT SOS <scan> EOI`, then `jpeg_pad_1k()` appends zeros to a 1 KiB multiple.

This is a **risk reduction**, not a known printer requirement (audit C10). Host-tested:
`tests/test_jpeg_normalize.py` (4 tests), including a real S31 JPEG decoding pixel-identical after rewrite.

## 4. Requirements for a new host

A new host can rely on: baseline, 4:4:4, 640 × 1024, Annex K Huffman tables, iOS segment layout, zero-pad
to 1 KiB, job length = padded length, rotate 180° if the iOS orientation convention is wanted. Any
deviation from this list is untested and should be tried only with a test plan that uses one sheet per
variant.
