"""Behavior tests for tools/check_docs.py on small temporary doc trees."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import check_docs  # noqa: E402


class CheckDocsTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / "SPEC/zh-TW").mkdir(parents=True)
        (self.root / "EVIDENCE").mkdir()
        (self.root / "EVIDENCE/evidence-index.md").write_text("| EXP-002 | x |\n| EXP-017–018 | y |\n")

    def tearDown(self):
        self.tmp.cleanup()

    def doc(self, rel, text):
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
        return p

    def test_broken_relative_link_is_reported_but_urls_and_code_are_not(self):
        self.doc("SPEC/ok.md", "x")
        p = self.doc("SPEC/a.md", "[ok](ok.md) [bad](missing.md) [web](https://x.y) `[c](nope.md)`\n")
        problems = check_docs.check_links(p, p.read_text(), self.root)
        self.assertEqual(len(problems), 1)
        self.assertIn("missing.md", problems[0])

    def test_unclosed_or_untyped_mermaid_is_reported(self):
        p = self.doc("a.md", "```mermaid\nsequenceDiagram\n  A->>B: hi\n```\n```mermaid\nnot a type\n```\n```mermaid\ngraph\n")
        problems = check_docs.check_mermaid(p, p.read_text(), self.root)
        self.assertEqual(len(problems), 2)
        self.assertTrue(any("no known diagram type" in x for x in problems))
        self.assertTrue(any("not closed" in x for x in problems))

    def test_unknown_experiment_id_is_reported_and_ranges_count(self):
        p = self.doc("docs/a.md", "EXP-002 EXP-018 EXP-099\n")
        problems = check_docs.check_exp_ids([p], self.root)
        self.assertEqual(len(problems), 1)
        self.assertIn("EXP-099", problems[0])

    def test_missing_translation_and_section_mismatch_are_reported(self):
        self.doc("SPEC/a.md", "## 1\n## 2\n")
        self.doc("SPEC/zh-TW/a.md", "## 1\n")
        self.doc("SPEC/b.md", "## 1\n")
        problems = check_docs.check_spec_parity(self.root)
        self.assertEqual(sorted(p.split(":")[0] for p in problems), ["SPEC/zh-TW/a.md", "SPEC/zh-TW/b.md"])


if __name__ == "__main__":
    unittest.main()
