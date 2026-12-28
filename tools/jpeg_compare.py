#!/usr/bin/env python3
"""Compare two JPEG files for P210R printing (Exp 014a, no printing involved).

Usage:
  jpeg_compare.py REFERENCE.jpg CANDIDATE.(jpg|log) [--out-jpg PATH]

REFERENCE is normally the iOS job (captures/bluetooth/analysis/ios-print-001.job.jpg).
CANDIDATE may be a JPEG or an esp32_serial_log.py .log holding `P210R,<ms>,JPEG,<off>,<hex>`
lines from the firmware self-test (CONFIG_P210R_JPEG_SELFTEST); the JPEG is then rebuilt.
Pixels are decoded with macOS `sips` (no third-party Python packages needed).
"""
import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

NAMES = {0xD8: "SOI", 0xE0: "APP0", 0xE1: "APP1", 0xE2: "APP2", 0xDB: "DQT", 0xC0: "SOF0",
         0xC2: "SOF2", 0xC4: "DHT", 0xDD: "DRI", 0xDA: "SOS", 0xFE: "COM", 0xD9: "EOI"}

# JPEG Annex K.3 standard Huffman tables (copied from ESP-IDF esp_driver_jpeg/jpeg_param.c):
# (class, id) -> (counts[16], symbols)
_AC_LUMA = bytes.fromhex(
    "01020300041105122131410613516107227114328191a1082342b1c11552d1f02433627282090a161718191a25262728"
    "292a3435363738393a434445464748494a535455565758595a636465666768696a737475767778797a83848586878889"
    "8a92939495969798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae1e2"
    "e3e4e5e6e7e8e9eaf1f2f3f4f5f6f7f8f9fa")
_AC_CHROMA = bytes.fromhex(
    "000102031104052131061241510761711322328108144291a1b1c109233352f0156272d10a162434e125f11718191a26"
    "2728292a35363738393a434445464748494a535455565758595a636465666768696a737475767778797a828384858687"
    "88898a92939495969798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5c6c7c8c9cad2d3d4d5d6d7d8d9da"
    "e2e3e4e5e6e7e8e9eaf2f3f4f5f6f7f8f9fa")
STD_DHT = {
    (0, 0): ([0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0], bytes.fromhex("000102030405060708090a0b")),
    (1, 0): ([0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 125], _AC_LUMA),
    (0, 1): ([0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0], bytes.fromhex("000102030405060708090a0b")),
    (1, 1): ([0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 119], _AC_CHROMA),
}


def segments(data: bytes):
    """Yields (name, offset, payload) for every marker up to EOI; the scan is one 'SCAN' entry."""
    if data[:2] != b"\xff\xd8":
        raise ValueError("not a JPEG: missing SOI")
    yield "SOI", 0, b""
    o = 2
    while o + 2 <= len(data):
        if data[o] != 0xFF:
            raise ValueError(f"expected a marker at offset {o}")
        m = data[o + 1]
        if m == 0xD9:
            yield "EOI", o, b""
            return
        if o + 4 > len(data):
            break
        seg_len = struct.unpack(">H", data[o + 2:o + 4])[0]
        yield NAMES.get(m, f"0x{m:02X}"), o, data[o + 4:o + 2 + seg_len]
        o += 2 + seg_len
        if m == 0xDA:
            eoi = data.find(b"\xff\xd9", o)
            if eoi < 0:
                raise ValueError("no EOI after the scan")
            yield "SCAN", o, data[o:eoi]
            o = eoi
    raise ValueError("truncated JPEG: no EOI")


def summary(data: bytes) -> dict:
    s = {"markers": [], "dqt": {}, "dht": {}, "com": None, "app0": None, "sof": None}
    eoi = None
    for name, off, p in segments(data):
        s["markers"].append(name)
        if name == "APP0" and p[:5] == b"JFIF\x00":
            s["app0"] = {"version": f"{p[5]}.{p[6]:02d}", "units": p[7], "density": struct.unpack(">HH", p[8:12])}
        elif name == "SOF0" or name == "SOF2":
            h, w = struct.unpack(">HH", p[1:5])
            comps = [(p[6 + 3 * i], f"{p[7 + 3 * i] >> 4}x{p[7 + 3 * i] & 15}", p[8 + 3 * i]) for i in range(p[5])]
            s["sof"] = {"type": name, "width": w, "height": h, "components": comps}
        elif name == "DQT":
            i = 0
            while i < len(p):
                prec, tid = p[i] >> 4, p[i] & 15
                n = 128 if prec else 64
                vals = p[i + 1:i + 1 + n] if not prec else struct.unpack(f">{64}H", p[i + 1:i + 129])
                s["dqt"][tid] = {"min": min(vals), "max": max(vals), "sum": sum(vals)}
                i += 1 + n
        elif name == "DHT":
            i = 0
            while i < len(p):
                cls, tid = p[i] >> 4, p[i] & 15
                counts = list(p[i + 1:i + 17])
                syms = p[i + 17:i + 17 + sum(counts)]
                s["dht"][(cls, tid)] = (counts, syms) == (STD_DHT.get((cls, tid), (None, None))[0],
                                                          STD_DHT.get((cls, tid), (None, b""))[1])
                i += 17 + sum(counts)
        elif name == "COM":
            s["com"] = p.decode("latin-1")
        elif name == "EOI":
            eoi = off
    s["jpeg_len"] = eoi + 2
    tail = data[eoi + 2:]
    s["file_len"] = len(data)
    s["tail_all_zero"] = not any(tail)
    s["padded_1k"] = len(data) % 1024 == 0
    return s


def extract_from_log(text: str) -> bytes:
    """Rebuilds the last JPEG dumped in the log (offset 0 starts a new one); checks offsets and length."""
    out, expect, done = bytearray(), 0, None
    for line in text.splitlines():
        body = line[line.find("P210R,"):] if "P210R," in line else line   # with or without timestamp
        parts = body.split(",")
        if len(parts) >= 5 and parts[0] == "P210R" and parts[2] == "JPEG":
            off = int(parts[3])
            if off == 0:
                out, expect, done = bytearray(), 0, None
            if off != expect:
                raise ValueError(f"JPEG dump gap: expected offset {expect}, got {off}")
            chunk = bytes.fromhex(parts[4])
            out += chunk
            expect += len(chunk)
        elif len(parts) >= 4 and parts[0] == "P210R" and parts[2] == "JPEG_DONE":
            done = dict(kv.split("=") for kv in parts[3].split())
    if done is None:
        raise ValueError("no JPEG_DONE line in the log")
    if int(done["padded"]) != len(out):
        raise ValueError(f"JPEG_DONE says {done['padded']} bytes, log holds {len(out)}")
    return bytes(out)


def decode_rgb(path: Path):
    """Decodes with macOS sips to BMP; returns (width, height, rows of (r,g,b) bytes, top-down)."""
    with tempfile.TemporaryDirectory() as d:
        bmp = Path(d) / "x.bmp"
        subprocess.run(["sips", "-s", "format", "bmp", str(path), "--out", str(bmp)],
                       check=True, capture_output=True)
        b = bmp.read_bytes()
    off = struct.unpack("<I", b[10:14])[0]
    w, h = struct.unpack("<ii", b[18:26])
    bpp = struct.unpack("<H", b[28:30])[0]
    step = bpp // 8
    stride = (w * step + 3) & ~3
    rows = []
    for y in range(abs(h)):
        src = y if h < 0 else abs(h) - 1 - y
        r = b[off + src * stride: off + src * stride + w * step]
        rows.append(bytes(c for x in range(w) for c in (r[x * step + 2], r[x * step + 1], r[x * step])))
    return w, abs(h), rows


def region_mean(rows, x0, x1, y0, y1):
    acc = [0, 0, 0]
    n = 0
    for y in range(y0, y1):
        r = rows[y]
        for x in range(x0, x1):
            for c in range(3):
                acc[c] += r[3 * x + c]
            n += 1
    return tuple(round(v / n) for v in acc)


# Regions of the rotated pattern (iOS job): bands top->bottom white, blue, green, red; black squares at right.
REGIONS = [("white band", 32, 544, 8, 248), ("blue band", 32, 544, 264, 504), ("green band", 32, 544, 520, 760),
           ("red band", 32, 544, 776, 1016), ("black square", 584, 632, 72, 120)]


def report(ref: bytes, cand: bytes, ref_path: Path, cand_path: Path) -> int:
    a, b = summary(ref), summary(cand)
    rows = [
        ("markers", " ".join(a["markers"]), " ".join(b["markers"])),
        ("SOF", a["sof"], b["sof"]),
        ("APP0 JFIF", a["app0"], b["app0"]),
        ("DQT max per table", {k: v["max"] for k, v in a["dqt"].items()}, {k: v["max"] for k, v in b["dqt"].items()}),
        ("DHT standard (Annex K)", a["dht"], b["dht"]),
        ("COM", a["com"], b["com"]),
        ("JPEG length", a["jpeg_len"], b["jpeg_len"]),
        ("file length / 1 KiB padded", (a["file_len"], a["padded_1k"]), (b["file_len"], b["padded_1k"])),
        ("tail all zero", a["tail_all_zero"], b["tail_all_zero"]),
    ]
    print(f"| Item | Reference ({ref_path.name}) | Candidate ({cand_path.name}) | Same |\n|---|---|---|---|")
    for name, x, y in rows:
        print(f"| {name} | {x} | {y} | {'yes' if x == y else 'NO'} |")
    ra, rb = decode_rgb(ref_path), decode_rgb(cand_path)
    print(f"\n| Region | Reference RGB | Candidate RGB | max abs diff |\n|---|---|---|---|")
    worst = 0
    for name, *box in REGIONS:
        ma, mb = region_mean(ra[2], *box), region_mean(rb[2], *box)
        d = max(abs(p - q) for p, q in zip(ma, mb))
        worst = max(worst, d)
        print(f"| {name} | {ma} | {mb} | {d} |")
    sof_ok = b["sof"] and b["sof"]["type"] == "SOF0" and (b["sof"]["width"], b["sof"]["height"]) == (640, 1024)
    sub_ok = b["sof"] and all(c[1] == "1x1" for c in b["sof"]["components"])
    print(f"\nBaseline 640x1024: {bool(sof_ok)}; 4:4:4: {bool(sub_ok)}; padded to 1 KiB: {b['padded_1k']}; "
          f"worst region color difference vs reference: {worst}")
    return 0 if sof_ok and sub_ok and b["padded_1k"] else 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("reference")
    ap.add_argument("candidate")
    ap.add_argument("--out-jpg", help="where to write the JPEG rebuilt from a .log (default: next to the log)")
    a = ap.parse_args()
    ref_path, cand_path = Path(a.reference), Path(a.candidate)
    cand = cand_path.read_bytes()
    if cand_path.suffix == ".log":
        cand = extract_from_log(cand_path.read_text(encoding="utf-8"))
        cand_path = Path(a.out_jpg) if a.out_jpg else cand_path.with_suffix(".jpg")
        with open(cand_path, "xb") as f:
            f.write(cand)
        print(f"wrote {cand_path} ({len(cand)} B)")
    return report(ref_path.read_bytes(), cand, ref_path, cand_path)


if __name__ == "__main__":
    sys.exit(main())
