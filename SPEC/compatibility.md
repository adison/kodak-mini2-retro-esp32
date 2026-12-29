# Compatibility

This specification describes **one** printer. It does not claim to cover every P210R or other Kodak models.

## 1. Tested configuration

| Item | Value |
|---|---|
| Printer | Kodak Mini 2 Retro P210R, one unit |
| Printer firmware | iAP2 `1.02.0`, hardware `1.0.0`, PPVP info `6.4`, type id 52. Owner reports it is the newest firmware as of 2026-12 (not verified against a vendor list). |
| Paper / cartridge | Kodak 4PASS cartridge with paper (product name not recorded) |
| Host A | ESP-Mosaico V1.2, ESP32-S31NRV16 rev v0.0, ESP-IDF v6.2-dev (`--preview`), Bluedroid, Classic SPP |
| Host B | iPhone12,5, iOS 27.2.1, KODAK Photo Printer 6.0.2 (iAP2) — capture only |
| Host C | macOS 26 (Mac, Apple OUI) — SPP silent; iAP2 detect only |
| Android | static analysis of the Android app 6.0.2 only; **no Android device ran a print** |

## 2. Feature matrix

| Feature | ESP32-S31 (SPP) | iOS app (iAP2) | macOS (SPP) |
|---|---|---|---|
| Discovery by name `Kodak Instant` | CONFIRMED | n/a | CONFIRMED (name seen) |
| SDP Serial Port channel | CONFIRMED (1 or 2, changes) | — | CONFIRMED |
| SSP just-works pairing | CONFIRMED | system pairing | CONFIRMED (silent) |
| Bond repair after stale key | CONFIRMED (EXP-021) | n/a | not tested |
| PPVP handshake | CONFIRMED | CONFIRMED (inside iAP2) | **fails** (no data; Apple OUI) |
| Print (36 KB iOS job) | CONFIRMED (EXP-013) | CONFIRMED (EXP-002) | — |
| Print (own JPEG, 112–176 KB) | CONFIRMED (EXP-016, EXP-021) | — | — |
| Recoverable error resume | not tested | CONFIRMED (codes 20, 22) | — |
| Copies > 1, cancel | not tested | not used | — |

## 3. What may differ on other units [HYPOTHESIS unless stated]

| Area | Risk |
|---|---|
| Other firmware versions | Different info reply expectations (iOS sends `p2 = 3`, Android `0x25`); pull sizes; error codes. |
| Other P210R revisions | The Android app maps type ids 22–29, 12, 52, 62 (SPP) **and 102 (BLE)** to "P210R" (android-static, `p015b5/e.java:60-71`). Units reporting another type id may differ, and a type-102 unit would use BLE, which this specification does not cover. |
| Other printer models | The same app supports other Prinics/Kodak models by type id. **Not covered.** |
| Apple OUI rule | Verified with one Apple OUI (`70:8C:F2`) from two hosts on one unit; the rule could be based on another attribute. |
| Battery / temperature fields | Meanings INFERRED; scaling unverified. |
| Bluetooth controller variants | Only a CSR controller (LMP 4.0) was seen; other hardware revisions may behave differently on sniff, timeouts or pairing. |

## 4. Host platform compatibility

Hosts must support Bluetooth Classic SPP. Many "Bluetooth" MCUs support only BLE and **cannot** talk to
this printer. See [`../docs/platform-requirements.md`](../docs/platform-requirements.md) for the checklist;
only ESP32-S31 + Bluedroid was tested.

## 5. Reporting a new unit

When testing another printer, record in a new evidence-log entry: firmware strings (iAP2 identification if
available, PPVP info `p1/p2/p3`), the SDP records, the first 3 frames after RFCOMM open, the pull sizes, and
whether a print completes. Then add a column to §2 here.
