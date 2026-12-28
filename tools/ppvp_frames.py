#!/usr/bin/env python3
"""Split a Prinics PPVP byte stream into frames (hypothesis from APK static analysis).

Frame: type u8 | p1 u8 | p2 u8 | p3 u8 | len u32 BE | payload[len]
Read-only, stdlib only. Prints one line per frame; with --dump-payloads DIR,
writes each payload as <dir>/<index>_<type>.bin.
Stops (and reports the offset) at the first position where the hypothesis fails.
"""
import argparse
import struct
import sys
from pathlib import Path

MAX_LEN = 4 * 1024 * 1024


def frames(data: bytes):
    off = 0
    while off + 8 <= len(data):
        typ, p1, p2, p3, ln = struct.unpack_from(">BBBBI", data, off)
        if ln > MAX_LEN or off + 8 + ln > len(data):
            yield off, None
            return
        yield off, (typ, p1, p2, p3, data[off + 8:off + 8 + ln])
        off += 8 + ln
    if off != len(data):
        yield off, None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("stream")
    ap.add_argument("--dump-payloads")
    a = ap.parse_args()
    data = Path(a.stream).read_bytes()
    out = Path(a.dump_payloads) if a.dump_payloads else None
    if out:
        out.mkdir(parents=True, exist_ok=True)
    n = 0
    for off, fr in frames(data):
        if fr is None:
            print(f"framing breaks at offset {off} of {len(data)}: {data[off:off + 16].hex()}")
            return 1
        typ, p1, p2, p3, pay = fr
        print(f"#{n:03d} off={off:6d} type=0x{typ:02X} p1=0x{p1:02X} p2=0x{p2:02X} p3=0x{p3:02X} "
              f"len={len(pay):6d} head={pay[:16].hex()}")
        if out:
            (out / f"{n:03d}_{typ:02X}.bin").write_bytes(pay)
        n += 1
    print(f"{n} frames, all {len(data)} bytes consumed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
