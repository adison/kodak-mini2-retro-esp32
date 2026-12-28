"""Behavior tests for the capture parsers, using synthetic byte streams."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import iap2_parse  # noqa: E402
import pklg_extract  # noqa: E402
import ppvp_frames  # noqa: E402


def ppvp(typ, p1=0, p2=0, p3=0, payload=b""):
    return struct.pack(">BBBBI", typ, p1, p2, p3, len(payload)) + payload


def iap2_packet(session, payload, ctrl=0x40, seq=1, ack=1):
    total = 9 + (len(payload) + 1 if payload else 0)
    hdr = struct.pack(">BBHBBBB", 0xFF, 0x5A, total, ctrl, seq, ack, session)
    hdr += bytes([(-sum(hdr)) & 0xFF])
    if not payload:
        return hdr
    return hdr + payload + bytes([(-sum(payload)) & 0xFF])


class PpvpFramesTest(unittest.TestCase):
    def test_splits_consecutive_frames(self):
        stream = ppvp(0x05, 1, payload=b"\x00\x00\x90\x00token") + ppvp(0x07) + ppvp(0x09, payload=b"\xff\xd8")
        got = [(f[0], f[1], f[4]) for _off, f in ppvp_frames.frames(stream)]
        self.assertEqual(got, [(0x05, 1, b"\x00\x00\x90\x00token"), (0x07, 0, b""), (0x09, 0, b"\xff\xd8")])

    def test_reports_break_on_truncated_frame(self):
        stream = ppvp(0x03) + ppvp(0x09, payload=b"abcdef")[:-2]
        results = list(ppvp_frames.frames(stream))
        self.assertIsNone(results[-1][1])
        self.assertEqual(results[-1][0], 8)


class Iap2Test(unittest.TestCase):
    def test_valid_checksums_and_payload(self):
        stream = b"\xff\x55\x02\x00\xee\x10" + iap2_packet(11, b"\x00\x01" + ppvp(0x03))
        pkts = [p for _o, kind, p in iap2_parse.link_packets(stream) if kind == "PKT"]
        self.assertEqual(len(pkts), 1)
        self.assertTrue(pkts[0]["ok"])
        self.assertEqual(pkts[0]["session"], 11)
        self.assertEqual(pkts[0]["payload"][2:], ppvp(0x03))

    def test_detects_corrupted_payload(self):
        pkt = bytearray(iap2_packet(11, b"\x00\x01hello"))
        pkt[12] ^= 0xFF
        pkts = [p for _o, kind, p in iap2_parse.link_packets(bytes(pkt)) if kind == "PKT"]
        self.assertFalse(pkts[0]["ok"])

    def test_control_message_params(self):
        param = struct.pack(">HH", 4 + 6, 1) + b"P210R\x00"
        msg = b"\x40\x40" + struct.pack(">HH", 6 + len(param), 0x1D01) + param
        self.assertEqual(list(iap2_parse.control_messages(msg)), [(0x1D01, [(1, b"P210R\x00")])])


class RfcommTest(unittest.TestCase):
    def test_uih_payload_with_and_without_credit(self):
        body = b"\xff\x55\x02\x00\xee\x10"
        plain = bytes([0x09, 0xEF, (len(body) << 1) | 1]) + body + b"\x40"
        credit = bytes([0x0B, 0xFF, (len(body) << 1) | 1, 0x05]) + body + b"\x9a"
        self.assertEqual(pklg_extract.rfcomm_payload(plain), (2, 0xEF, body))
        self.assertEqual(pklg_extract.rfcomm_payload(credit), (2, 0xEF, body))


if __name__ == "__main__":
    unittest.main()
