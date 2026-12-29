"""Golden-vector tests: the committed vectors are intact, and the host-side
PPVP splitter (tools/ppvp_frames.py) and JPEG reader (tools/jpeg_compare.py)
agree with them. Protocol vectors for the planned portable core are checked
for completeness only (no consumer exists yet)."""
import hashlib
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VEC = ROOT / "tests" / "vectors"
sys.path.insert(0, str(ROOT / "tools"))

import jpeg_compare  # noqa: E402
import ppvp_frames  # noqa: E402

MANIFEST = json.loads((VEC / "manifest.json").read_text())
VECTORS = {v["id"]: v for v in MANIFEST["vectors"]}


def data(v):
    return (VEC / v["input_file"]).read_bytes() if "input_file" in v else bytes.fromhex(v["input_hex"])


def split(stream):
    """Returns (frames, error) where error is (kind, offset) or None."""
    frames = []
    for off, fr in ppvp_frames.frames(stream):
        if fr is None:
            return frames, ("framing" if len(stream) - off >= 8 and _len_at(stream, off) > ppvp_frames.MAX_LEN
                            else "incomplete", off)
        frames.append(fr)
    return frames, None


def _len_at(stream, off):
    return int.from_bytes(stream[off + 4:off + 8], "big")


class ManifestTest(unittest.TestCase):
    def test_every_vector_has_provenance_and_expectation(self):
        for v in MANIFEST["vectors"]:
            with self.subTest(v["id"]):
                for key in ("id", "category", "description", "source", "evidence", "expected"):
                    self.assertIn(key, v)
                self.assertIn(v["source"], ("captured", "synthetic"))
                self.assertIn(v["category"], ("framing", "malformed", "protocol", "stream", "image"))
                self.assertTrue(("input_hex" in v) ^ ("input_file" in v))
                if v["source"] == "captured":
                    self.assertIn("origin", v)

    def test_ids_are_unique(self):
        self.assertEqual(len(VECTORS), len(MANIFEST["vectors"]))

    def test_files_match_their_hashes(self):
        for v in MANIFEST["vectors"]:
            if "input_file" in v:
                with self.subTest(v["id"]):
                    self.assertEqual(hashlib.sha256(data(v)).hexdigest(), v["sha256"])


class CapturedFrameTest(unittest.TestCase):
    def test_single_frames_parse_to_the_recorded_header(self):
        for v in MANIFEST["vectors"]:
            if v["source"] == "captured" and "frames" in v["expected"]:
                with self.subTest(v["id"]):
                    frames, err = split(data(v))
                    self.assertIsNone(err)
                    got = [{"type": f[0], "p1": f[1], "p2": f[2], "p3": f[3], "len": len(f[4])} for f in frames]
                    self.assertEqual(got, v["expected"]["frames"])

    def test_whole_streams_split_without_leftover(self):
        for vid in ("PPVP-RX-STREAM-01", "PPVP-TX-STREAM-01"):
            with self.subTest(vid):
                v = VECTORS[vid]
                frames, err = split(data(v))
                self.assertIsNone(err)
                self.assertEqual(len(frames), v["expected"]["frame_count"])
                self.assertEqual(sum(8 + len(f[4]) for f in frames), v["expected"]["consumed"])

    def test_tx_stream_carries_the_golden_jpeg(self):
        frames, _ = split(data(VECTORS["PPVP-TX-STREAM-01"]))
        image = b"".join(f[4] for f in frames if f[0] == 0x09)
        self.assertEqual(image, data(VECTORS["IMG-IOS-JOB-01"]))

    def test_start_job_length_equals_the_pulled_bytes(self):
        start = split(data(VECTORS["PPVP-TX-START-01"]))[0][0][4]
        pulls = [split(data(VECTORS[i]))[0][0][4] for i in ("PPVP-RX-PULL-01", "PPVP-RX-PULL-02")]
        job_len = int.from_bytes(start[0:4], "big")
        self.assertEqual(sum(int.from_bytes(p[4:8], "big") for p in pulls), job_len)
        self.assertEqual(int.from_bytes(pulls[1][0:4], "big"), int.from_bytes(pulls[0][4:8], "big"))


class SyntheticFramingTest(unittest.TestCase):
    def test_concatenated_frames_are_all_delivered(self):
        for vid in ("SYN-FRAMING-CONCAT-01", "SYN-FRAMING-UNKNOWN-01"):
            with self.subTest(vid):
                v = VECTORS[vid]
                frames, err = split(data(v))
                self.assertIsNone(err)
                self.assertEqual([f[0] for f in frames], v["expected"]["frame_types"])

    def test_frame_split_at_any_offset_reassembles(self):
        stream = data(VECTORS["SYN-FRAMING-SPLIT-01"])
        for cut in range(1, len(stream)):
            with self.subTest(cut=cut):
                first, err = split(stream[:cut])
                self.assertEqual(first, [])
                self.assertEqual(err, ("incomplete", 0))
                frames, err = split(stream[:cut] + stream[cut:])
                self.assertEqual([f[0] for f in frames], [0x02])

    def test_malformed_input_reports_the_error_kind_and_offset(self):
        for v in MANIFEST["vectors"]:
            if v["category"] == "malformed":
                with self.subTest(v["id"]):
                    _frames, err = split(data(v))
                    self.assertEqual(err, (v["expected"]["error"], v["expected"]["offset"]))


class ImageVectorTest(unittest.TestCase):
    def test_golden_jpeg_matches_the_printer_requirements(self):
        v = VECTORS["IMG-IOS-JOB-01"]
        jpg = data(v)
        s = jpeg_compare.summary(jpg)
        exp = v["expected"]
        self.assertEqual(len(jpg), exp["size"])
        self.assertEqual(len(jpg) % 1024 == 0, exp["multiple_of_1024"])
        self.assertEqual((s["sof"]["width"], s["sof"]["height"]), (exp["width"], exp["height"]))
        self.assertTrue(all(c[1] == "1x1" for c in s["sof"]["components"]))
        self.assertEqual([m for m in s["markers"] if m != "SCAN"], exp["segments"])


if __name__ == "__main__":
    unittest.main()
