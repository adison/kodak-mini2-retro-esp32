"""Behavior tests for firmware/p210r-camera/main/tap_filter.c (touch debounce), built with cc."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "firmware/p210r-camera/main"
POLL = 30   # ms between touch reads in the app


def reads(start, end, touching):
    return [("t", t, int(touching)) for t in range(start, end, POLL)]


@unittest.skipUnless(shutil.which("cc"), "needs a host C compiler")
class TapFilterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "tf"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(SRC), str(SRC / "tap_filter.c"),
                        str(ROOT / "tests/c/tap_filter_main.c"), "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def taps(self, script):
        text = "\n".join(f"{op} {t} {v}" for op, t, v in script)
        out = subprocess.run([str(self.exe)], input=text, capture_output=True, text=True, check=True).stdout
        return [int(x) for x in out.split()]

    def test_clean_tap_after_idle(self):
        s = [("r", 0, 0)] + reads(0, 300, False) + reads(300, 450, True) + reads(450, 600, False)
        self.assertEqual(self.taps(s), [300])

    def test_missed_read_inside_a_press_is_not_a_second_tap(self):
        """The Exp 017 failure: one press, one dropped read, must stay one tap."""
        s = ([("r", 0, 0)] + reads(0, 300, False) + reads(300, 390, True) + [("t", 390, 0)]
             + reads(420, 600, True) + reads(600, 800, False))
        self.assertEqual(self.taps(s), [300])

    def test_finger_still_down_after_screen_change_does_not_tap(self):
        """PRINT pressed, screen switches to CONFIRM while the finger is down."""
        s = ([("r", 0, 0)] + reads(0, 300, False) + reads(300, 360, True)
             + [("r", 360, 500)] + reads(360, 700, True) + reads(700, 900, False))
        self.assertEqual(self.taps(s), [300])

    def test_dwell_blocks_an_early_second_tap(self):
        s = ([("r", 0, 500)] + reads(0, 150, False) + reads(150, 240, True)     # too early
             + reads(240, 600, False) + reads(600, 700, True))                  # after the dwell
        self.assertEqual(self.taps(s), [600])

    def test_two_real_taps_both_count(self):
        s = ([("r", 0, 0)] + reads(0, 150, False) + reads(150, 240, True) + reads(240, 450, False)
             + reads(450, 540, True) + reads(540, 700, False))
        self.assertEqual(self.taps(s), [150, 450])


if __name__ == "__main__":
    unittest.main()
