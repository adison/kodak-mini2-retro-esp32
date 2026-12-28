"""Behavior tests for firmware/p210r-camera/main/printer_pick.c (printer search results), built with cc."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "firmware/p210r-camera/main"


@unittest.skipUnless(shutil.which("cc"), "needs a host C compiler")
class PrinterPickTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "pp"
        subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(SRC), str(SRC / "printer_pick.c"),
                        str(ROOT / "tests/c/printer_pick_main.c"), "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def pick(self, *devices):
        text = "\n".join(f"{a} {n}" for a, n in devices) + "\n"
        out = subprocess.run([str(self.exe)], input=text, capture_output=True, text=True, check=True).stdout
        lines = out.splitlines()
        return int(lines[0][2:]), [tuple(x.split("|", 1)) for x in lines[1:]]

    def test_keeps_only_kodak_printers(self):
        n, items = self.pick(("aabbccdd73d3", "Kodak Instant - 73D3"), ("112233445566", "iPhone"),
                             ("0a0b0c0d0e0f", "Kodak"), ("010203040506", ""))
        self.assertEqual((n, items), (1, [("73D3", "Kodak Instant - 73D3")]))

    def test_name_match_ignores_case(self):
        self.assertEqual(self.pick(("aabbccdd0001", "KODAK INSTANT-0001"))[1], [("0001", "KODAK INSTANT-0001")])

    def test_same_address_is_listed_once(self):
        self.assertEqual(self.pick(("aabbccdd73d3", "Kodak Instant - 73D3"),
                                   ("aabbccdd73d3", "Kodak Instant - 73D3"))[0], 1)

    def test_list_is_capped_for_the_screen(self):
        devs = [(f"aabbccdd00{i:02x}", f"Kodak Instant - 00{i:02X}") for i in range(5)]
        self.assertEqual(self.pick(*devs)[0], 3)

    def test_label_falls_back_to_the_address(self):
        self.assertEqual(self.pick(("aabbccdd9a7f", "Kodak Instant"))[1], [("9A7F", "Kodak Instant")])


if __name__ == "__main__":
    unittest.main()
