#!/usr/bin/env python3
"""Extract RFCOMM payload streams from an Apple PacketLogger (.pklg) trace.

Read-only. Stdlib only. Output: a per-frame timeline (TSV) and one raw byte
stream per (handle, DLCI, direction), written next to --out.

Record format (big-endian): u32 len | u64 ts (sec<<32 | usec) | u8 type | data
Types: 0 HCI cmd, 1 HCI evt, 2 ACL host->ctrl (sent), 3 ACL ctrl->host (recv).
"""
import argparse
import struct
import sys
from collections import defaultdict
from pathlib import Path

PSM_RFCOMM = 0x0003


def records(data: bytes):
    off = 0
    while off + 13 <= len(data):
        n = struct.unpack_from(">I", data, off)[0]
        if n < 9 or off + 4 + n > len(data):
            raise ValueError(f"corrupt record at offset {off}")
        ts = struct.unpack_from(">Q", data, off + 4)[0]
        yield (ts >> 32) + (ts & 0xFFFFFFFF) / 1e6, data[off + 12], data[off + 13:off + 4 + n]
        off += 4 + n


def l2cap_frames(recs):
    """Reassemble ACL fragments into L2CAP frames: (ts, dir, handle, cid, payload)."""
    pending = {}
    for ts, typ, pkt in recs:
        if typ not in (2, 3) or len(pkt) < 4:
            continue
        hdr, alen = struct.unpack_from("<HH", pkt, 0)
        handle, pb = hdr & 0x0FFF, (hdr >> 12) & 0x3
        frag = pkt[4:4 + alen]
        key = (typ, handle)
        if pb in (0b00, 0b10):
            if len(frag) < 4:
                continue
            pending[key] = [ts, bytearray(frag)]
        elif key in pending:
            pending[key][1] += frag
        else:
            continue
        start_ts, buf = pending[key]
        if len(buf) >= 4:
            llen, cid = struct.unpack_from("<HH", buf, 0)
            if len(buf) >= 4 + llen:
                yield start_ts, "tx" if typ == 2 else "rx", handle, cid, bytes(buf[4:4 + llen])
                del pending[key]


def rfcomm_cids(frames):
    """Map (handle, cid) of RFCOMM channels from L2CAP signaling (CID 1)."""
    req = {}
    found = set()
    for _ts, d, handle, cid, p in frames:
        if cid != 1:
            continue
        off = 0
        while off + 4 <= len(p):
            code, ident, ln = p[off], p[off + 1], struct.unpack_from("<H", p, off + 2)[0]
            body = p[off + 4:off + 4 + ln]
            if code == 0x02 and len(body) >= 4:  # Connection Request: PSM, SCID
                psm, scid = struct.unpack_from("<HH", body, 0)
                req[(handle, ident)] = (psm, scid, d)
            elif code == 0x03 and len(body) >= 8:  # Connection Response: DCID, SCID, result
                dcid, scid, result = struct.unpack_from("<HHH", body, 0)
                r = req.get((handle, ident))
                if r and r[0] == PSM_RFCOMM and result == 0:
                    found.update({(handle, dcid), (handle, scid)})
            off += 4 + ln
    return found


def guess_rfcomm_cids(frames):
    """Fallback when the channel was opened before the trace: look for RFCOMM framing."""
    stats = defaultdict(lambda: [0, 0])
    for _ts, _d, h, c, p in frames:
        if c < 0x40 or len(p) < 4:
            continue
        s = stats[(h, c)]
        s[0] += 1
        s[1] += bool(p[0] & 1) and (p[1] & 0xEF) in (0xEF, 0x2F, 0x63, 0x43, 0x0F)
    return {k for k, (n, ok) in stats.items() if n >= 4 and ok / n > 0.9}


def rfcomm_payload(p: bytes):
    """Return (dlci, frame_type, payload) for an RFCOMM frame, or None."""
    if len(p) < 4:
        return None
    addr, ctrl = p[0], p[1]
    dlci, ftype, pf = addr >> 2, ctrl & 0xEF, bool(ctrl & 0x10)
    if p[2] & 1:
        ln, off = p[2] >> 1, 3
    else:
        ln, off = (p[2] >> 1) | (p[3] << 7), 4
    if ftype == 0xEF and pf and dlci != 0:  # UIH with credit byte
        off += 1
    return dlci, ftype, p[off:off + ln]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("pklg")
    ap.add_argument("--out", required=True, help="output prefix, e.g. captures/bluetooth/analysis/ios-print-001")
    a = ap.parse_args()
    frames = list(l2cap_frames(records(Path(a.pklg).read_bytes())))
    cids = rfcomm_cids(frames)
    if not cids:
        cids = guess_rfcomm_cids(frames)
        print("No RFCOMM L2CAP setup in trace; channels guessed from frame structure.")
    cid_count = defaultdict(int)
    for _ts, d, h, c, _p in frames:
        cid_count[(h, c, d)] += 1
    print("L2CAP frames per (handle, cid, dir):")
    for k, v in sorted(cid_count.items()):
        print(f"  handle=0x{k[0]:03X} cid=0x{k[1]:04X} {k[2]}: {v}")
    print(f"RFCOMM channels (handle, cid): {sorted(cids)}")

    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    streams = defaultdict(bytearray)
    with open(f"{out}.timeline.tsv", "w") as tl:
        tl.write("ts\tdir\thandle\tdlci\tlen\tstream_off\thead_hex\n")
        for ts, d, h, c, p in frames:
            if (h, c) not in cids:
                continue
            r = rfcomm_payload(p)
            if not r or r[1] != 0xEF or r[0] == 0 or not r[2]:
                continue
            dlci, _ft, pay = r
            key = (h, dlci, d)
            tl.write(f"{ts:.6f}\t{d}\t0x{h:03X}\t{dlci}\t{len(pay)}\t{len(streams[key])}\t{pay[:24].hex()}\n")
            streams[key] += pay
    for (h, dlci, d), buf in sorted(streams.items()):
        path = f"{out}.h{h:03X}.dlci{dlci}.{d}.bin"
        Path(path).write_bytes(buf)
        print(f"stream {path}: {len(buf)} bytes")
    if not streams:
        print("No RFCOMM UIH payload found (link may be BLE or iAP2 over another PSM).", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
