#!/usr/bin/env python3
"""Split an iAP2 byte stream (one direction of an RFCOMM link) into sessions.

Read-only, stdlib only. Input: a .bin stream from tools/pklg_extract.py.
Output:
  <out>.packets.tsv    one line per iAP2 link packet
  <out>.control.tsv    control-session messages (msg id + parameter ids)
  <out>.ea.bin         concatenated External Accessory session data
                       (2-byte EA session id stripped)

iAP2 link packet: FF 5A | len u16 BE (whole packet) | ctrl | seq | ack | session | hdr_cksum
                  [payload ... | payload_cksum]  (checksum = two's complement of byte sum)
Control message:  40 40 | len u16 | msg_id u16 | params: (len u16 | id u16 | data)*
"""
import argparse
import struct
import sys
from pathlib import Path

CTRL_FLAGS = {0x80: "SYN", 0x40: "ACK", 0x20: "EAK", 0x10: "RST", 0x08: "SLP"}


def cksum_ok(buf: bytes, ck: int) -> bool:
    return (sum(buf) + ck) & 0xFF == 0


def link_packets(stream: bytes):
    off = 0
    while off < len(stream):
        if stream.startswith(b"\xff\x55\x02\x00\xee\x10", off):
            yield off, "DETECT", None
            off += 6
            continue
        if stream[off:off + 2] != b"\xff\x5a" or off + 9 > len(stream):
            nxt = stream.find(b"\xff\x5a", off + 1)
            yield off, "JUNK", stream[off:nxt if nxt > 0 else len(stream)]
            if nxt < 0:
                return
            off = nxt
            continue
        plen, ctrl, seq, ack, sess, hck = struct.unpack_from(">HBBBBB", stream, off + 2)
        hdr_ok = cksum_ok(stream[off:off + 8], hck)
        payload = stream[off + 9:off + plen - 1] if plen > 9 else b""
        pay_ok = plen <= 9 or cksum_ok(payload, stream[off + plen - 1])
        flags = "|".join(n for b, n in CTRL_FLAGS.items() if ctrl & b) or f"0x{ctrl:02X}"
        yield off, "PKT", dict(len=plen, flags=flags, seq=seq, ack=ack, session=sess,
                               ok=hdr_ok and pay_ok, payload=payload)
        off += max(plen, 9)


def control_messages(payload: bytes):
    off = 0
    while off + 6 <= len(payload) and payload[off:off + 2] == b"\x40\x40":
        mlen, mid = struct.unpack_from(">HH", payload, off + 2)
        params, p = [], off + 6
        while p + 4 <= off + mlen:
            ln, pid = struct.unpack_from(">HH", payload, p)
            params.append((pid, payload[p + 4:p + ln]))
            p += max(ln, 4)
        yield mid, params
        off += max(mlen, 6)


def printable(b: bytes) -> str:
    s = b.rstrip(b"\x00")
    return s.decode() if s and all(32 <= c < 127 for c in s) else b[:16].hex()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stream")
    ap.add_argument("--out", required=True)
    ap.add_argument("--ea-session", type=int, default=None, help="iAP2 session id carrying EA data")
    ap.add_argument("--ea-strip", type=int, default=2,
                    help="bytes to drop from each EA packet (2 = EA session id; the P210R adds one 0x00 → use 3 for printer->host)")
    a = ap.parse_args()
    data = Path(a.stream).read_bytes()
    ea = bytearray()
    sessions, bad = {}, 0
    with open(f"{a.out}.packets.tsv", "w") as pt, open(f"{a.out}.control.tsv", "w") as ct:
        pt.write("off\tflags\tseq\tack\tsession\tlen\tok\thead_hex\n")
        ct.write("off\tmsg_id\tparam_id\tvalue\n")
        for off, kind, pk in link_packets(data):
            if kind != "PKT":
                pt.write(f"{off}\t{kind}\t\t\t\t{len(pk or b'')}\t\t{(pk or b'')[:16].hex()}\n")
                continue
            bad += not pk["ok"]
            pay = pk["payload"]
            pt.write(f"{off}\t{pk['flags']}\t{pk['seq']}\t{pk['ack']}\t{pk['session']}\t{pk['len']}\t{pk['ok']}\t{pay[:16].hex()}\n")
            if not pay:
                continue
            if "SYN" in pk["flags"]:
                # Session definitions are the trailing (id, type, version) triplets.
                for i in range(10, len(pay) - 2, 3):
                    sessions[pay[i]] = pay[i + 1]
                continue
            stype = sessions.get(pk["session"])
            if stype == 0 or pay.startswith(b"\x40\x40"):
                for mid, params in control_messages(pay):
                    for pid, val in params or [(None, b"")]:
                        ct.write(f"{off}\t0x{mid:04X}\t{'' if pid is None else pid}\t{printable(val)}\n")
            elif stype == 2 or pk["session"] == a.ea_session:
                ea += pay[a.ea_strip:]
    Path(f"{a.out}.ea.bin").write_bytes(ea)
    print(f"sessions (id->type): {sessions}; bad checksums: {bad}; EA bytes: {len(ea)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
