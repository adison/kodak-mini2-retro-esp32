"""Behavior tests for the JPEG comparison tool (no hardware, no sips needed)."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import jpeg_compare as m  # noqa: E402


def seg(marker: int, payload: bytes) -> bytes:
    return bytes([0xFF, marker]) + struct.pack(">H", len(payload) + 2) + payload


def tiny_jpeg(sampling=0x11, pad=0) -> bytes:
    app0 = b"JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00"
    dqt = bytes([0x00]) + bytes(range(1, 65))
    sof = bytes([8]) + struct.pack(">HH", 1024, 640) + bytes([3, 1, sampling, 0, 2, 0x11, 1, 3, 0x11, 1])
    counts, syms = m.STD_DHT[(0, 0)]
    dht = bytes([0x00]) + bytes(counts) + syms
    sos = bytes([3, 1, 0x00, 2, 0x11, 3, 0x11, 0, 63, 0])
    body = (b"\xff\xd8" + seg(0xE0, app0) + seg(0xDB, dqt) + seg(0xC0, sof) + seg(0xC4, dht)
            + seg(0xDA, sos) + b"\x12\x34" + b"\xff\xd9")
    return body + bytes(pad)


class SummaryTest(unittest.TestCase):
    def test_reads_baseline_444_and_standard_dc_table(self):
        s = m.summary(tiny_jpeg())
        self.assertEqual(s["markers"], ["SOI", "APP0", "DQT", "SOF0", "DHT", "SOS", "SCAN", "EOI"])
        self.assertEqual((s["sof"]["width"], s["sof"]["height"]), (640, 1024))
        self.assertTrue(all(c[1] == "1x1" for c in s["sof"]["components"]))
        self.assertEqual(s["dqt"][0]["max"], 64)
        self.assertTrue(s["dht"][(0, 0)])

    def test_reports_subsampling_and_padding(self):
        j = tiny_jpeg(sampling=0x22)
        s = m.summary(j + bytes(1024 - len(j)))
        self.assertEqual(s["sof"]["components"][0][1], "2x2")
        self.assertTrue(s["padded_1k"])
        self.assertTrue(s["tail_all_zero"])

    def test_rejects_non_jpeg_and_truncated(self):
        with self.assertRaises(ValueError):
            m.summary(b"\x89PNG....")
        with self.assertRaises(ValueError):
            m.summary(tiny_jpeg()[:-2])


class ExtractFromLogTest(unittest.TestCase):
    def test_rebuilds_contiguous_dump(self):
        log = "\n".join([
            "2026-12-29T00:00:00Z P210R,10,JPEG,0,ffd8aa",
            "2026-12-29T00:00:00Z P210R,11,JPEG,3,bbffd9",
            "2026-12-29T00:00:00Z P210R,12,JPEG_DONE,len=6 padded=6",
        ])
        self.assertEqual(m.extract_from_log(log), bytes.fromhex("ffd8aabbffd9"))

    def test_keeps_the_last_of_several_dumps(self):
        log = ("P210R,1,JPEG,0,ffd811ffd9\nP210R,2,JPEG_DONE,len=5 padded=5\n"
               "P210R,3,JPEG,0,ffd822\nP210R,4,JPEG,3,ffd9\nP210R,5,JPEG_DONE,len=5 padded=5")
        self.assertEqual(m.extract_from_log(log), bytes.fromhex("ffd822ffd9"))

    def test_gap_or_length_mismatch_raises(self):
        gap = "P210R,10,JPEG,0,ffd8\nP210R,11,JPEG,4,ffd9\nP210R,12,JPEG_DONE,len=4 padded=4"
        with self.assertRaises(ValueError):
            m.extract_from_log(gap)
        short = "P210R,10,JPEG,0,ffd8\nP210R,12,JPEG_DONE,len=4 padded=4"
        with self.assertRaises(ValueError):
            m.extract_from_log(short)


if __name__ == "__main__":
    unittest.main()
