"""Behavior tests for spp_listen's offline parts (no Bluetooth needed)."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import spp_listen  # noqa: E402


def ppvp(typ, p1=0, p2=0, p3=0, payload=b""):
    return struct.pack(">BBBBI", typ, p1, p2, p3, len(payload)) + payload


class SummarizeTest(unittest.TestCase):
    def test_decodes_info_frame(self):
        s = spp_listen.summarize(ppvp(0x02, 6, 4, 0x34, bytes(32)) + ppvp(0x04, 1, 2, 0xF7, b"\x0e"))
        self.assertTrue(s["is_raw_ppvp"])
        self.assertEqual(s["info"], {"firmware": "6.4", "type_id": 52})
        self.assertEqual([f["type"] for f in s["frames"]], [0x02, 0x04])

    def test_iap2_bytes_are_not_ppvp(self):
        s = spp_listen.summarize(b"\xff\x55\x02\x00\xee\x10")
        self.assertFalse(s["is_raw_ppvp"])
        self.assertIsNone(s["info"])

    def test_empty_stream(self):
        s = spp_listen.summarize(b"")
        self.assertEqual(s["frames"], [])
        self.assertFalse(s["is_raw_ppvp"])


class HelpersTest(unittest.TestCase):
    def test_address_suffix_hides_prefix(self):
        self.assertEqual(spp_listen.address_suffix("00-11-22-33-ab-cd"), "xx:xx:xx:xx:AB:CD")

    def test_safe_name_masks_address_used_as_name(self):
        self.assertEqual(spp_listen.safe_name("00:11:22:33:AB:CD", "00-11-22-33-ab-cd"), "xx:xx:xx:xx:AB:CD")
        self.assertEqual(spp_listen.safe_name("Kodak Instant - ABCD", "00-11-22-33-ab-cd"), "Kodak Instant - ABCD")

    def test_rfcomm_channel_from_protocol_list(self):
        self.assertEqual(spp_listen.rfcomm_channel([["0100"], ["0003", 15]]), 15)
        self.assertIsNone(spp_listen.rfcomm_channel([["0100", 25]]))
        self.assertIsNone(spp_listen.rfcomm_channel(None))

    def test_serial_port_channel_from_sdp(self):
        recs = [{"service_classes": "00000000decafadedecadeafdecacaff", "rfcomm_channel": 15},
                {"service_classes": "00001101", "rfcomm_channel": 2}]
        self.assertEqual(spp_listen.serial_port_channel(recs), 2)
        self.assertIsNone(spp_listen.serial_port_channel(recs[:1]))

    def test_iap2_service_picks_the_iap2_record(self):
        recs = [{"service_classes": "00001101", "rfcomm_channel": 2},
                {"service_classes": "00000000decafadedecadeafdecacaff", "rfcomm_channel": 15}]
        self.assertEqual(spp_listen.service_channel(recs, spp_listen.SERVICES["iap2"]), 15)
        self.assertIsNone(spp_listen.service_channel(recs[:1], spp_listen.SERVICES["iap2"]))

    def test_probes_send_only_observed_frames(self):
        allowed = {bytes([3, 0, 0, 0, 0, 0, 0, 0]), bytes.fromhex("ff550200ee10")}
        for name, schedule in spp_listen.PROBES.items():
            times = [at for at, _f in schedule]
            self.assertEqual(times, sorted(times), name)
            self.assertTrue(all(f in allowed for _at, f in schedule), name)
        self.assertEqual([at for at, _f in spp_listen.PROBES["keepalive3"]], [5.0, 10.0, 15.0])

    def test_to_bytes_accepts_bytes_and_int_sequences(self):
        self.assertEqual(spp_listen.to_bytes(b"abcdef", 3), b"abc")
        self.assertEqual(spp_listen.to_bytes((1, 2, 3, 4), 2), b"\x01\x02")


class WriteOutputsTest(unittest.TestCase):
    def test_writes_raw_and_metadata_and_refuses_overwrite(self):
        raw = ppvp(0x02, 6, 4, 0x34, bytes(32))
        with tempfile.TemporaryDirectory() as d:
            b, j = spp_listen.write_outputs(Path(d), "20260101T000000Z", raw, {"experiment": "003"})
            self.assertEqual(b.read_bytes(), raw)
            meta = json.loads(j.read_text())
            self.assertEqual(meta["bytes"], len(raw))
            self.assertEqual(meta["ppvp"]["info"]["type_id"], 52)
            with self.assertRaises(FileExistsError):
                spp_listen.write_outputs(Path(d), "20260101T000000Z", raw, {})


if __name__ == "__main__":
    unittest.main()
