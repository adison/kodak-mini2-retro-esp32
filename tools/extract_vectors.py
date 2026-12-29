#!/usr/bin/env python3
"""Build tests/vectors/ (golden vectors) from the git-ignored captures.

Captured vectors are single PPVP frames or whole PPVP streams cut from
EXP-002 (iOS) and ESP32 serial logs. They hold no iAP2 bytes, no Bluetooth
addresses and no serial numbers. Synthetic vectors are written by hand
below and labelled "synthetic".

  uv run python tools/extract_vectors.py           # write tests/vectors/
  uv run python tools/extract_vectors.py --check   # compare, write nothing

Safe to re-run: output is deterministic. Exit 0 ok, 1 differs (--check),
2 captures missing.
"""
import argparse
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CAP = ROOT / "captures"
OUT = ROOT / "tests" / "vectors"
IOS_RX = CAP / "bluetooth/analysis/ios-print-001.rx.ea.bin"
IOS_TX = CAP / "bluetooth/analysis/ios-print-001.tx.ea.bin"
IOS_JOB = CAP / "bluetooth/analysis/ios-print-001.job.jpg"
LOG_011 = CAP / "esp32/esp32-probe-20261228T154536Z.log"
LOG_013A = CAP / "esp32/esp32-probe-20261228T161013Z.log"
SOURCES = [IOS_RX, IOS_TX, IOS_JOB, LOG_011, LOG_013A]
LOG_LINE = re.compile(r"P210R,\d+,(RX|TX),(\d+),([0-9a-f]+)")


def split_frames(data):
    """Independent PPVP splitter (not tools/ppvp_frames.py, which is under test)."""
    out, off = [], 0
    while off + 8 <= len(data):
        n = struct.unpack_from(">I", data, off + 4)[0]
        out.append(data[off:off + 8 + n])
        off += 8 + n
    if off != len(data):
        raise ValueError(f"stream does not split cleanly at {off}")
    return out


def header(frame):
    t, p1, p2, p3, n = struct.unpack_from(">BBBBI", frame)
    return {"type": t, "p1": p1, "p2": p2, "p3": p3, "len": n}


def nth(frames, prefix, index=0):
    hits = [f for f in frames if f.startswith(bytes.fromhex(prefix))]
    return hits[index]


def log_frame(path, direction, prefix):
    for line in path.read_text().splitlines():
        m = LOG_LINE.search(line)
        if m and m.group(1) == direction and m.group(3).startswith(prefix):
            return bytes.fromhex(m.group(3))
    raise ValueError(f"{prefix} not found in {path.name}")


def frame_vec(vid, cat, desc, frame, evidence, origin, meaning):
    return {"id": vid, "category": cat, "description": desc, "source": "captured",
            "evidence": evidence, "origin": origin, "input_hex": frame.hex(),
            "expected": {"frames": [header(frame)], "meaning": meaning}}


def captured():
    rx, tx = split_frames(IOS_RX.read_bytes()), split_frames(IOS_TX.read_bytes())
    ios = "captures/bluetooth/analysis/ios-print-001.{}.ea.bin"
    v = [
        frame_vec("PPVP-RX-HELLO-01", "protocol", "Printer hello after RFCOMM open",
                  log_frame(LOG_011, "RX", "6400"), "EXP-011", LOG_011.name, "hello"),
        frame_vec("PPVP-TX-HELLO-REPLY-01", "protocol", "Host hello reply",
                  log_frame(LOG_011, "TX", "6401"), "EXP-011", LOG_011.name, "hello reply"),
        frame_vec("PPVP-RX-INFO-01", "protocol", "Info frame before any job: fw 6.4, type id 52, battery 0x02F7",
                  nth(rx, "02060434"), "EXP-002", ios.format("rx"), "info"),
        frame_vec("PPVP-RX-INFO-02", "protocol", "Info frame after the job: body[4..7] echoes token 0732e48e",
                  nth(rx, "02060434", -1), "EXP-002", ios.format("rx"), "info with job token"),
        frame_vec("PPVP-TX-INFO-REPLY-01", "protocol", "Host info reply (iOS value p2=3)",
                  nth(tx, "02010300"), "EXP-002", ios.format("tx"), "info reply"),
        frame_vec("PPVP-RX-READY-01", "protocol", "Status ready, battery 0x02F7, body 0x0E",
                  nth(rx, "040102f7"), "EXP-002", ios.format("rx"), "status ready"),
        frame_vec("PPVP-TX-KEEPALIVE-01", "protocol", "Keepalive", nth(tx, "03000000"),
                  "EXP-002", ios.format("tx"), "keepalive"),
        frame_vec("PPVP-TX-START-01", "protocol", "Start job: length 0x9000, token 0732e48e",
                  nth(tx, "05010000"), "EXP-002", ios.format("tx"), "start job"),
        frame_vec("PPVP-RX-ACK-01", "protocol", "ACK of start", nth(rx, "01050100"),
                  "EXP-002", ios.format("rx"), "ack"),
        frame_vec("PPVP-TX-BEGIN-01", "protocol", "Begin transfer", nth(tx, "07000000"),
                  "EXP-002", ios.format("tx"), "begin transfer"),
        frame_vec("PPVP-RX-PULL-01", "protocol", "Pull offset 0 length 0x7800", nth(rx, "08000000"),
                  "EXP-002", ios.format("rx"), "pull"),
        frame_vec("PPVP-RX-PULL-02", "protocol", "Pull offset 0x7800 length 0x1800", nth(rx, "08000000", 1),
                  "EXP-002", ios.format("rx"), "pull"),
        frame_vec("PPVP-RX-PRINTING-01", "protocol", "Printing, stage FF (preparation)",
                  nth(rx, "040301010000000800000000000000ff"), "EXP-002", ios.format("rx"), "printing stage FF"),
        frame_vec("PPVP-RX-PRINTING-02", "protocol", "Printing, pass 3 (overcoat)",
                  nth(rx, "04030101000000080000000000000003"), "EXP-002", ios.format("rx"), "printing pass 3"),
        frame_vec("PPVP-RX-ERROR-20", "protocol", "Recoverable error 20 (change cartridge)", nth(rx, "04041400"),
                  "EXP-002", ios.format("rx"), "error 20"),
        frame_vec("PPVP-RX-ERROR-22", "protocol", "Recoverable error 22 (insert cartridge)", nth(rx, "04041600"),
                  "EXP-002", ios.format("rx"), "error 22"),
        frame_vec("PPVP-RX-DONE-01", "protocol", "Done", nth(rx, "04060000"), "EXP-002", ios.format("rx"), "done"),
        frame_vec("PPVP-RX-0x32-01", "protocol", "Unknown type 0x32 during preparation", nth(rx, "32"),
                  "EXP-002", ios.format("rx"), "unknown (ignore)"),
        frame_vec("PPVP-RX-BYE-01", "protocol", "Printer 65 01 about 110 s after a stalled transfer",
                  log_frame(LOG_013A, "RX", "6501"), "EXP-013", LOG_013A.name, "printer gives up"),
    ]
    files = {
        "PPVP-RX-STREAM-01": (IOS_RX, "Whole printer-to-host PPVP stream of one iOS print", len(rx)),
        "PPVP-TX-STREAM-01": (IOS_TX, "Whole host-to-printer PPVP stream of one iOS print (includes the JPEG)", len(tx)),
    }
    for vid, (src, desc, count) in files.items():
        v.append({"id": vid, "category": "stream", "description": desc, "source": "captured",
                  "evidence": "EXP-002", "origin": str(src.relative_to(ROOT)), "input_file": f"data/{vid}.bin",
                  "expected": {"frame_count": count, "consumed": src.stat().st_size}})
    v.append({"id": "IMG-IOS-JOB-01", "category": "image", "source": "captured", "evidence": "EXP-002, EXP-013",
              "description": "iOS job JPEG (RGBW test pattern, rotated 180, padded to 1 KiB); printed in EXP-002 and EXP-013",
              "origin": str(IOS_JOB.relative_to(ROOT)), "input_file": "data/IMG-IOS-JOB-01.jpg",
              "expected": {"size": IOS_JOB.stat().st_size, "multiple_of_1024": True, "sof": "SOF0",
                           "width": 640, "height": 1024, "sampling": "4:4:4",
                           "segments": ["SOI", "APP0", "DQT", "SOF0", "DHT", "SOS", "EOI"]}})
    return v, {"PPVP-RX-STREAM-01": IOS_RX.read_bytes(), "PPVP-TX-STREAM-01": IOS_TX.read_bytes(),
               "IMG-IOS-JOB-01": IOS_JOB.read_bytes()}


def synthetic():
    hello, ready = "6400000000000000", "040102f7000000010e"
    info = "0206043400000020" + "0002f701" + "00" * 28
    s = lambda vid, cat, desc, hx, exp, ev: {"id": vid, "category": cat, "description": desc,
                                             "source": "synthetic", "evidence": ev, "input_hex": hx, "expected": exp}
    return [
        s("SYN-FRAMING-CONCAT-01", "framing", "Hello, info and ready in one read", hello + info + ready,
          {"frame_types": [0x64, 0x02, 0x04], "consumed": 57}, "SPEC/framing.md §2"),
        s("SYN-FRAMING-SPLIT-01", "framing", "Info frame delivered in two parts, split at every offset 1..39",
          info, {"split_every_offset": True, "frame_types": [0x02]}, "SPEC/framing.md §2"),
        s("SYN-FRAMING-UNKNOWN-01", "framing", "Unknown type 0x77 with 2-byte body is consumed, then hello",
          "77000000000000025a5a" + hello, {"frame_types": [0x77, 0x64], "consumed": 18}, "SPEC/framing.md §2"),
        s("SYN-MALFORMED-HUGE-LEN-01", "malformed", "Length 0xFFFFFFF8 (would wrap 8+len in 32 bits)",
          "04010000fffffff8", {"error": "framing", "offset": 0}, "SPEC/framing.md §3, §5"),
        s("SYN-MALFORMED-TRUNCATED-01", "malformed", "Stream ends inside the info body (10 of 32 bytes)",
          info[:2 * 18], {"error": "incomplete", "offset": 0}, "SPEC/framing.md §5"),
        s("SYN-MALFORMED-SHORT-HEADER-01", "malformed", "Only 5 header bytes", "0206043400",
          {"error": "incomplete", "offset": 0}, "SPEC/framing.md §2"),
        s("SYN-PROTO-PULL-RANGE-01", "protocol", "Pull past the end: job 0x9000, offset 0x8C00 length 0x800",
          "080000000000000800008c0000000800", {"job_len": 0x9000, "valid": False, "consumer": "p210r_core (planned)"},
          "SPEC/print-job.md §3"),
        s("SYN-PROTO-PULL-ZERO-01", "protocol", "Pull of length 0", "08000000000000080000000000000000",
          {"job_len": 0x9000, "valid": False, "consumer": "p210r_core (planned)"}, "SPEC/print-job.md §3"),
        s("SYN-PROTO-PULL-BADLEN-01", "protocol", "Pull with a 4-byte body", "080000000000000400000000",
          {"job_len": 0x9000, "valid": False, "consumer": "p210r_core (planned)"}, "SPEC/messages.md 0x08"),
        s("SYN-PROTO-ACK-P3-01", "protocol", "ACK with p3=1 (never observed; reference aborts, audit C1)",
          "0105010100000000", {"valid": "UNKNOWN", "reference_behaviour": "abort UNEXPECTED ACK",
                               "consumer": "p210r_core (planned)"}, "SPEC/messages.md 0x01"),
    ]


def build():
    missing = [str(p.relative_to(ROOT)) for p in SOURCES if not p.exists()]
    if missing:
        print("Capture files not found: " + ", ".join(missing))
        print("(They are git-ignored and exist only on the machine that recorded them.)")
        print("Run this on that machine, or use the committed tests/vectors/ as they are.")
        sys.exit(2)
    vecs, blobs = captured()
    vecs += synthetic()
    for v in vecs:
        if "input_file" in v:
            v["sha256"] = hashlib.sha256(blobs[v["id"]]).hexdigest()
    manifest = {"schema": 1, "generated_by": "tools/extract_vectors.py", "vectors": vecs}
    files = {OUT / v["input_file"]: blobs[v["id"]] for v in vecs if "input_file" in v}
    files[OUT / "manifest.json"] = (json.dumps(manifest, indent=1, sort_keys=True) + "\n").encode()
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="compare with tests/vectors/, write nothing")
    a = ap.parse_args()
    files = build()
    if a.check:
        bad = [str(p.relative_to(ROOT)) for p, b in files.items() if not p.exists() or p.read_bytes() != b]
        print("vectors match the captures" if not bad else "differs: " + ", ".join(bad))
        return 1 if bad else 0
    for p, b in files.items():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b)
    print(f"wrote {len(files)} files to {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
