"""Behavior tests for firmware/p210r-camera/main/uyvy_check.c (DVP byte-phase detector), built with cc."""
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import jpeg_compare as jc  # noqa: E402

SRC = ROOT / "firmware/p210r-camera/main"
GOOD_STILL = ROOT / "captures/esp32/exp015a-good-still.jpg"   # git-ignored; optional


def rgb_to_uyvy(rows, w):
    """BT.601 limited range, like the SC101IOT output."""
    out = bytearray()
    for row in rows:
        for x in range(0, w - 1, 2):
            px = [row[3 * (x + i):3 * (x + i) + 3] for i in (0, 1)]
            ys = [16 + (65.738 * r + 129.057 * g + 25.064 * b) / 256 for r, g, b in px]
            r, g, b = [(px[0][i] + px[1][i]) / 2 for i in range(3)]
            u = 128 + (-37.945 * r - 74.494 * g + 112.439 * b) / 256
            v = 128 + (112.439 * r - 94.154 * g - 18.285 * b) / 256
            out += bytes(int(max(0, min(255, round(c)))) for c in (u, ys[0], v, ys[1]))
    return bytes(out)


def synthetic_rows(w, h, seed=1):
    """Textured scene: soft colour gradients, edges and sensor-like noise."""
    rnd = random.Random(seed)
    rows = []
    for y in range(h):
        row = bytearray()
        for x in range(w):
            base = 60 + (x * 3 + y) % 140 + (40 if (x // 37 + y // 23) % 2 else 0)
            n = rnd.randint(-6, 6)
            row += bytes(max(0, min(255, c)) for c in (base + n, base // 2 + 40 + n, 200 - base // 2 + n))
        rows.append(bytes(row))
    return rows


def slip(frame, at, extra=1):
    """Simulates the DVP glitch: `extra` stray bytes captured at offset `at`, the frame keeps its size."""
    return (frame[:at] + bytes([0x80] * extra) + frame[at:])[:len(frame)]


@unittest.skipUnless(shutil.which("cc"), "needs a host C compiler")
class UyvyCheckTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "uc"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(SRC), str(SRC / "uyvy_check.c"),
                        str(ROOT / "tests/c/uyvy_check_main.c"), "-o", str(cls.exe)], check=True)
        cls.w, cls.h = 320, 180
        cls.frame = rgb_to_uyvy(synthetic_rows(cls.w, cls.h), cls.w)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def check(self, data, w, h, step=1):
        p = Path(self.tmp.name) / "f.uyvy"
        p.write_bytes(data)
        out = subprocess.run([str(self.exe), str(p), str(w), str(h), str(step)],
                             capture_output=True, text=True, check=True).stdout.split()
        good, bad, flat, ok = map(int, out)
        return good, bad, flat, bool(ok)

    def test_clean_frame_passes(self):
        good, bad, _, ok = self.check(self.frame, self.w, self.h)
        self.assertTrue(ok, (good, bad))

    def test_one_byte_slip_in_the_middle_fails(self):
        _, bad, _, ok = self.check(slip(self.frame, (self.h // 2) * self.w * 2 + 101), self.w, self.h)
        self.assertFalse(ok)
        self.assertGreater(bad, self.h // 3)

    def test_three_byte_slip_also_fails(self):
        self.assertFalse(self.check(slip(self.frame, self.w * 2 * 40, extra=3), self.w, self.h)[3])

    def test_short_band_that_recovers_fails(self):
        start = self.w * 2 * 100 + 11
        band = slip(self.frame, start)                                  # +1 byte at row 100 ...
        end = self.w * 2 * 110 + 11
        band = band[:end] + band[end + 1:] + b"\x80"                   # ... -1 byte at row 110
        good, bad, _, ok = self.check(band, self.w, self.h)
        self.assertFalse(ok)
        self.assertLess(bad, 20)                                        # only the band is swapped

    def test_one_noisy_row_is_tolerated(self):
        frame = bytearray(self.frame)
        row = self.w * 2 * 50
        frame[row:row + self.w * 2] = slip(self.frame, row)[row:row + self.w * 2]   # one swapped row
        self.assertTrue(self.check(bytes(frame), self.w, self.h)[3])

    def dark_frame(self, seed=2):
        rnd = random.Random(seed)
        out = bytearray()
        for _ in range(self.w * self.h // 2):
            out += bytes([128 + rnd.randint(-1, 1), 20 + rnd.randint(0, 1), 128 + rnd.randint(-1, 1), 20 + rnd.randint(0, 1)])
        return bytes(out)

    def test_dark_frame_passes_and_dark_slip_fails(self):
        dark = self.dark_frame()
        self.assertTrue(self.check(dark, self.w, self.h)[3])
        good, bad, flat, ok = self.check(slip(dark, self.w * 2 * 170 + 5), self.w, self.h)
        self.assertFalse(ok, (good, bad, flat))

    def test_flat_saturated_colour_is_not_rejected(self):
        red = bytes([90, 82, 240, 82] * (self.w * self.h // 2))    # flat saturated red, correct phase
        self.assertTrue(self.check(red, self.w, self.h)[3])

    def test_flat_frame_is_not_rejected(self):
        good, bad, flat, ok = self.check(bytes([128, 100] * self.w * self.h), self.w, self.h)
        self.assertEqual((good, bad, flat, ok), (0, 0, self.h, True))

    @unittest.skipUnless(GOOD_STILL.exists(), "Exp 015a still not present")
    def test_real_camera_still(self):
        w, h, rows = jc.decode_rgb(GOOD_STILL)[:3]
        rows, h = rows[::4], len(rows[::4])      # every 4th row keeps the test fast
        frame = rgb_to_uyvy(rows, w)
        good, bad, _, ok = self.check(frame, w, h)
        self.assertTrue(ok, (good, bad))
        self.assertFalse(self.check(slip(frame, (h // 3) * w * 2 + 7), w, h)[3])
        self.assertFalse(self.check(slip(frame, (h * 9 // 10) * w * 2 + 7), w, h)[3])   # late slip


if __name__ == "__main__":
    unittest.main()
