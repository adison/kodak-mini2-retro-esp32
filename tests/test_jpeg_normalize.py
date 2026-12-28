"""Behavior tests for firmware/components/p210r_spp/jpeg_normalize.c, compiled for the host with cc."""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import jpeg_compare as jc  # noqa: E402
from test_jpeg_compare import seg  # noqa: E402

COMP = ROOT / "firmware/components/p210r_spp"
IOS_LAYOUT = ["SOI", "APP0", "DQT", "SOF0", "DHT", "SOS", "SCAN", "EOI"]
ESP_JPEG = ROOT / "captures/esp32/exp014a-esp32-hwjpeg-q97.jpg"   # git-ignored; optional


def esp_style_jpeg(pad=0) -> bytes:
    """Same layout as the S31 encoder output: 2 DQT, 4 DHT, a COM segment."""
    app0 = b"JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00"
    dqts = [bytes([t]) + bytes(range(1 + t, 65 + t)) for t in (0, 1)]
    sof = bytes([8, 0x04, 0x00, 0x02, 0x80, 3, 1, 0x11, 0, 2, 0x11, 1, 3, 0x11, 1])
    dhts = [bytes([(c << 4) | t]) + bytes(jc.STD_DHT[(c, t)][0]) + jc.STD_DHT[(c, t)][1]
            for (c, t) in ((0, 0), (1, 0), (0, 1), (1, 1))]
    sos = bytes([3, 1, 0x00, 2, 0x11, 3, 0x11, 0, 63, 0])
    scan = b"\x12\xff\x00\x34\x56"          # includes a stuffed FF00
    body = (b"\xff\xd8" + seg(0xE0, app0) + b"".join(seg(0xDB, d) for d in dqts) + seg(0xC0, sof)
            + b"".join(seg(0xC4, d) for d in dhts) + seg(0xFE, bytes(13)) + seg(0xDA, sos) + scan + b"\xff\xd9")
    return body + bytes(pad)


@unittest.skipUnless(shutil.which("cc"), "needs a host C compiler")
class JpegNormalizeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "jn"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(COMP / "include"),
                        str(COMP / "jpeg_normalize.c"), str(ROOT / "tests/c/jpeg_normalize_main.c"),
                        "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_jn(self, data: bytes, pad=False):
        src, dst = Path(self.tmp.name) / "in.jpg", Path(self.tmp.name) / "out.jpg"
        src.write_bytes(data)
        r = subprocess.run([str(self.exe), str(src), str(dst)] + (["pad"] if pad else []), capture_output=True)
        return r.returncode, dst.read_bytes() if r.returncode == 0 else b""

    def test_rewrites_to_ios_layout_keeping_tables_and_scan(self):
        src = esp_style_jpeg(pad=300)
        rc, out = self.run_jn(src)
        self.assertEqual(rc, 0)
        a, b = jc.summary(src), jc.summary(out)
        self.assertEqual(b["markers"], IOS_LAYOUT)
        self.assertEqual((a["dqt"], a["dht"], a["sof"]), (b["dqt"], b["dht"], b["sof"]))
        scan = lambda d: [p for n, _, p in jc.segments(d) if n == "SCAN"][0]  # noqa: E731
        self.assertEqual(scan(src), scan(out))
        self.assertIsNone(b["com"])

    def test_pads_to_1k_with_zeros(self):
        rc, out = self.run_jn(esp_style_jpeg(), pad=True)
        self.assertEqual(rc, 0)
        s = jc.summary(out)
        self.assertTrue(s["padded_1k"] and s["tail_all_zero"])

    def test_rejects_unsupported_input(self):
        self.assertEqual(self.run_jn(b"\x89PNG\r\n\x1a\n" + bytes(64))[0], 1)
        dri = esp_style_jpeg().replace(b"\xff\xfe", b"\xff\xdd", 1)   # COM -> DRI marker
        self.assertEqual(self.run_jn(dri)[0], 1)

    @unittest.skipUnless(ESP_JPEG.exists(), "Exp 014a capture not present")
    def test_real_esp32_jpeg_decodes_identically(self):
        rc, out = self.run_jn(ESP_JPEG.read_bytes(), pad=True)
        self.assertEqual(rc, 0)
        self.assertEqual(jc.summary(out)["markers"], IOS_LAYOUT)
        p = Path(self.tmp.name) / "norm.jpg"
        p.write_bytes(out)
        ra, rb = jc.decode_rgb(ESP_JPEG), jc.decode_rgb(p)
        self.assertEqual(ra[2], rb[2])   # pixel-identical


if __name__ == "__main__":
    unittest.main()
