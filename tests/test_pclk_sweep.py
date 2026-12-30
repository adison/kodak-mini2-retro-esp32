"""Behavior tests for firmware/p210r-camera/main/pclk_sweep.c (PCLK edge/delay test run), built with cc."""
import random
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "firmware/p210r-camera/main"


@unittest.skipUnless(shutil.which("cc"), "needs a host C compiler")
class PclkSweepTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "ps"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(SRC), str(SRC / "pclk_sweep.c"),
                        str(ROOT / "tests/c/pclk_sweep_main.c"), "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_lines(self, lines):
        out = subprocess.run([str(self.exe)], input="\n".join(lines) + "\n", capture_output=True, text=True,
                             check=True).stdout
        return [ln.split() for ln in out.splitlines()]

    def ends(self, out):
        return [[int(x) for x in ln[1:]] for ln in out if ln[0] == "end"]

    def test_decode_maps_edge_and_delay(self):
        out = self.run_lines([f"d {i}" for i in range(8)])
        self.assertEqual([(int(a), int(b)) for _, a, b in out],
                         [(0, 0), (0, 1), (0, 2), (0, 3), (1, 0), (1, 1), (1, 2), (1, 3)])

    def test_settle_frames_are_not_counted(self):
        # 2 settle frames are slips; the 3 counted ones are clean.
        out = self.ends(self.run_lines(["i 3 2 1", "f 1", "f 1", "f 0", "f 0", "f 0"]))
        self.assertEqual(out, [[0, 0, 3, 0, 0, 1, 0]])

    def test_counts_slips_and_swaps_separately(self):
        out = self.ends(self.run_lines(["i 4 0 1", "f 0", "f 1", "f 2", "f 1"]))
        self.assertEqual(out[0][2:5], [4, 2, 1])

    def test_odd_rounds_run_backwards(self):
        lines = ["i 1 0 2"] + ["f 0"] * 16
        order = [e[0] for e in self.ends(self.run_lines(lines))]
        self.assertEqual(order, list(range(8)) + list(range(7, -1, -1)))

    def test_done_after_last_round_and_later_frames_ignored(self):
        lines = ["i 2 1 1"] + ["f 0"] * (8 * 3) + ["f 1"] * 10 + ["t"]
        out = self.run_lines(lines)
        ends = self.ends(out)
        self.assertEqual(len(ends), 8)
        self.assertEqual([e[6] for e in ends], [0] * 7 + [1])
        totals = [[int(x) for x in ln[2:]] for ln in out if ln[0] == "tot"]
        self.assertEqual(totals, [[2, 0, 0]] * 8)

    def test_random_feed_totals_match_feed(self):
        """Every counted frame lands in exactly one setting's total; settle frames in none."""
        rng = random.Random(15)
        per, settle, rounds = 7, 3, 3
        feed = [rng.choice([0, 0, 0, 1, 2]) for _ in range(8 * rounds * (per + settle) + 20)]
        out = self.run_lines([f"i {per} {settle} {rounds}"] + [f"f {v}" for v in feed] + ["t"])
        expect = [[0, 0, 0] for _ in range(8)]
        i = 0
        for step in range(8 * rounds):
            r, k = divmod(step, 8)
            s = 7 - k if r & 1 else k
            chunk = feed[i + settle:i + settle + per]
            i += settle + per
            expect[s][0] += len(chunk)
            expect[s][1] += chunk.count(1)
            expect[s][2] += chunk.count(2)
        totals = [[int(x) for x in ln[2:]] for ln in out if ln[0] == "tot"]
        self.assertEqual(totals, expect)


if __name__ == "__main__":
    unittest.main()
