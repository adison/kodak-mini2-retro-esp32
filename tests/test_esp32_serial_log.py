"""Behavior tests for the ESP32 serial log parser (no hardware needed)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import esp32_serial_log as m  # noqa: E402

SESSION = [
    "I (312) boot: ESP-IDF v6.2",
    "P210R,350,BOOT,listen_s=20 sec_auth=0 keepalive3=0",
    "P210R,1200,SDP_REC,scn=1 name=SerialPort",
    "P210R,2100,OPEN,status=0 handle=129",
    "P210R,2150,RX,8,0206043400000000",
    "P210R,2300,RX,4,02f70100",
    "P210R,22100,HOST_CLOSE,after_ms=20000",
    "P210R,22200,CLOSE,status=0 by_remote=0 after_ms=20100",
    "P210R,22201,DONE,result=finished",
]


class CollectTest(unittest.TestCase):
    def test_concatenates_rx_in_order_and_records_done(self):
        r = m.collect(SESSION)
        self.assertEqual(bytes(r["rx"]), bytes.fromhex("0206043400000000") + bytes.fromhex("02f70100"))
        self.assertEqual(r["done"], "result=finished")
        self.assertIn("OPEN", [e["kind"] for e in r["events"]])

    def test_ignores_non_probe_lines(self):
        self.assertIsNone(m.parse_line("I (312) boot: ESP-IDF v6.2"))
        self.assertIsNone(m.parse_line("P210R,notanumber,RX,1,00"))

    def test_truncated_rx_line_raises(self):
        with self.assertRaises(ValueError):
            m.collect(["P210R,10,RX,4,0206"])

    def test_tx_lines_are_kept_separately(self):
        r = m.collect(["P210R,5000,TX,8,0300000000000000"])
        self.assertEqual(r["tx"], [{"ms": 5000, "hex": "0300000000000000"}])
        self.assertEqual(bytes(r["rx"]), b"")


class PortTest(unittest.TestCase):
    def test_exact_port_is_returned_unchanged(self):
        self.assertEqual(m.wait_for_port("/dev/cu.fake", 0), "/dev/cu.fake")

    def test_glob_without_match_gives_up(self):
        with self.assertRaises(SystemExit):
            m.wait_for_port("/nonexistent-dir/cu.usbmodem*", 0.3)


class MaskTest(unittest.TestCase):
    def test_masks_full_addresses_only(self):
        self.assertEqual(m.mask_macs("peer 00:11:22:33:ab:cd ok"), "peer xx:xx:xx:xx:ab:cd ok")
        self.assertEqual(m.mask_macs("peer xx:xx:xx:xx:ab:cd"), "peer xx:xx:xx:xx:ab:cd")


if __name__ == "__main__":
    unittest.main()


class WriteOutputsTest(unittest.TestCase):
    def test_cut_off_session_still_writes_bin_and_json(self):
        import json
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            log = out / "s.log"
            log.write_text("\n".join(SESSION[:6]) + "\n", encoding="utf-8")
            rc = m.write_outputs(out, "s", log, SESSION[:6], None, "p", "013")
            self.assertEqual(rc, 4)   # no DONE line
            self.assertEqual((out / "s.bin").read_bytes(), bytes.fromhex("020604340000000002f70100"))
            self.assertEqual(json.loads((out / "s.json").read_text())["experiment"], "013")

    def test_never_overwrites_existing_outputs(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            out = Path(d)
            log = out / "s.log"
            log.write_text("x\n", encoding="utf-8")
            (out / "s.bin").write_bytes(b"old")
            with self.assertRaises(FileExistsError):
                m.write_outputs(out, "s", log, SESSION, None, "p", "013")
