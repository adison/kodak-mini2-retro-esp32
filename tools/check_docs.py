#!/usr/bin/env python3
"""Check the tracked Markdown documentation (read-only).

- relative links point to files that exist (anchors are not checked);
- Mermaid blocks are closed, start with a known diagram type and have
  balanced brackets;
- every EXP-NNN id used in SPEC/, docs/ and EVIDENCE/ is listed in
  EVIDENCE/evidence-index.md;
- SPEC/ and SPEC/zh-TW/ have the same files and the same number of
  '##' sections per file;
- no file exceeds 300 lines.

Exit 0 when clean, 1 when problems were found (each printed on one line).
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"\[[^\]]*\]\(([^)\s]+)\)")
EXP = re.compile(r"\bEXP-(\d{3}[A-Za-z]?)")
MERMAID_TYPES = ("sequenceDiagram", "stateDiagram-v2", "stateDiagram", "flowchart", "graph", "classDiagram")
MAX_LINES = 300


def tracked_markdown(root=ROOT):
    out = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "*.md"], cwd=root,
                         capture_output=True, text=True, check=True).stdout.split()
    return [root / p for p in out if not p.startswith("firmware/third_party/")]


def check_links(path, text, root=ROOT):
    problems = []
    in_code = False
    for n, line in enumerate(text.splitlines(), 1):
        if line.lstrip().startswith("```"):
            in_code = not in_code
            continue
        if in_code:
            continue
        for target in LINK.findall(re.sub(r"`[^`]*`", "", line)):
            if re.match(r"^[a-z]+:", target) or target.startswith("#"):
                continue
            dest = (path.parent / target.split("#")[0]).resolve()
            if not dest.exists():
                problems.append(f"{path.relative_to(root)}:{n}: broken link {target}")
    return problems


def check_mermaid(path, text, root=ROOT):
    problems, block, start = [], None, 0
    for n, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if block is None and s == "```mermaid":
            block, start = [], n
        elif block is not None and s == "```":
            body = [b for b in block if b.strip()]
            where = f"{path.relative_to(root)}:{start}"
            if not body or not body[0].strip().startswith(MERMAID_TYPES):
                problems.append(f"{where}: mermaid block has no known diagram type")
            joined = "\n".join(body)
            for o, c in ("()", "[]", "{}"):
                if joined.count(o) != joined.count(c):
                    problems.append(f"{where}: mermaid brackets {o}{c} unbalanced")
            block = None
        elif block is not None:
            block.append(line)
    if block is not None:
        problems.append(f"{path.relative_to(root)}:{start}: mermaid block not closed")
    return problems


def known_exp_ids(root=ROOT):
    index = (root / "EVIDENCE/evidence-index.md").read_text()
    ids = set()
    for m in re.finditer(r"^\| EXP-(\d{3}[A-Za-z]?)(?:–(\d{3}))? ", index, re.M):
        ids.add(m.group(1).lower())
        if m.group(2):
            ids.update(str(i).zfill(3) for i in range(int(m.group(1)[:3]), int(m.group(2)) + 1))
    return ids


def check_exp_ids(files, root=ROOT):
    known, problems = known_exp_ids(root), []
    for path in files:
        rel = path.relative_to(root).as_posix()
        if not rel.startswith(("SPEC/", "docs/", "EVIDENCE/", "tests/")):
            continue
        for n, line in enumerate(path.read_text().splitlines(), 1):
            for exp_id in EXP.findall(line):
                if exp_id.lower() not in known:
                    problems.append(f"{rel}:{n}: EXP-{exp_id} not in EVIDENCE/evidence-index.md")
    return problems


def check_spec_parity(root=ROOT):
    en = {p.name: p for p in (root / "SPEC").glob("*.md")}
    zh = {p.name: p for p in (root / "SPEC/zh-TW").glob("*.md")}
    problems = [f"SPEC/zh-TW/{n}: missing translation" for n in sorted(en.keys() - zh.keys())]
    problems += [f"SPEC/zh-TW/{n}: no English original" for n in sorted(zh.keys() - en.keys())]
    for name in sorted(en.keys() & zh.keys()):
        count = [sum(1 for ln in p.read_text().splitlines() if ln.startswith("## ")) for p in (en[name], zh[name])]
        if count[0] != count[1]:
            problems.append(f"SPEC/zh-TW/{name}: {count[1]} sections, English has {count[0]}")
    return problems


def main():
    files = tracked_markdown()
    problems = []
    for path in files:
        text = path.read_text()
        problems += check_links(path, text) + check_mermaid(path, text)
        if len(text.splitlines()) > MAX_LINES:
            problems.append(f"{path.relative_to(ROOT)}: {len(text.splitlines())} lines (max {MAX_LINES})")
    problems += check_exp_ids(files) + check_spec_parity()
    for p in problems:
        print(p)
    print(f"checked {len(files)} Markdown files: {len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
