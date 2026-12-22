#!/usr/bin/env python3
"""Generic static hotspot scanner for Pascal / Lazarus / FPC source trees.

Flags common binary-deserialization and memory-allocation patterns for manual
white-box review:
  1. define_binary_prop   - DefineBinaryProperty / DefineProperties hooks
  2. readbuffer_dynamic   - Stream.ReadBuffer(..., non-constant length)
  3. stream_alloc         - GetMem / AllocMem / ReAllocMem / SetLength with
                            dynamic or stream-derived sizes
  4. unchecked_stream_read - Stream.Read(...) calls without obvious return check
  5. mul_size_math        - Width/Height * BPP or 32-bit size multiplication

Supports JSON snapshot export and diffing against a prior baseline JSON so
new Lazarus/FPC releases immediately surface newly introduced hotspots.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys
from collections import Counter
from typing import Dict, List, Tuple

PAS_EXTS = {".pas", ".pp", ".inc", ".lpr"}

PATTERNS: List[Tuple[str, str, re.Pattern[str]]] = [
    (
        "define_binary_prop",
        "Custom binary/property reader registration",
        re.compile(r"\bDefine(?:Binary)?Propert(?:y|ies)\s*\(", re.IGNORECASE),
    ),
    (
        "readbuffer_dynamic",
        "ReadBuffer with variable/expression count",
        re.compile(
            r"\.ReadBuffer\s*\([^,]+,\s*(?!SizeOf\s*\([^)]+\)\s*\)|\d+\s*\))[^)]+\)",
            re.IGNORECASE,
        ),
    ),
    (
        "stream_alloc",
        "Dynamic allocation near size/length/count variable",
        re.compile(
            r"\b(?:GetMem|AllocMem|ReAllocMem|SetLength)\s*\([^)]*"
            r"\b(?:size|len|length|count|datasize|bufsize|alloc|num|bytes|width|height)\w*",
            re.IGNORECASE,
        ),
    ),
    (
        "unchecked_stream_read",
        "Standalone Stream.Read(...) call (verify return value and bounds)",
        re.compile(r"^\s*(?:[A-Za-z_]\w*\.)*Read\s*\([^;]+;\s*(?://.*)?$", re.IGNORECASE),
    ),
    (
        "mul_size_math",
        "Dimension/stride multiplication (check 32-bit overflow)",
        re.compile(
            r"(?:\b(?:width|height|cols?|rows?|scanline|stride|pitch|len|length|count|size|bpp|bits(?:perpixel)?)\w*"
            r"\s*\*\s*"
            r"(?:width|height|cols?|rows?|bpp|bits(?:perpixel)?|bytes(?:perpixel)?|sizeof\s*\([^)]+\)|channels?|planes?|4|8|3|2)\b|"
            r"\b(?:4|8|3|2|sizeof\s*\([^)]+\))\s*\*\s*"
            r"(?:width|height|cols?|rows?|scanline|stride|pitch|len|length|count|size)\w*\b)",
            re.IGNORECASE,
        ),
    ),
]


def strip_comments(line: str, block_end: str | None) -> Tuple[str, str | None]:
    """Strip Pascal //, {...} (preserving {$...} directives), and (*...*) comments."""
    out: List[str] = []
    in_str = False
    i = 0
    n = len(line)
    while i < n:
        if block_end is not None:
            end_pos = line.find(block_end, i)
            if end_pos < 0:
                return "".join(out), block_end
            i = end_pos + len(block_end)
            block_end = None
            continue
        ch = line[i]
        if in_str:
            out.append(ch)
            if ch == "'":
                if i + 1 < n and line[i + 1] == "'":
                    out.append("'")
                    i += 2
                    continue
                in_str = False
            i += 1
            continue
        if ch == "'":
            in_str = True
            out.append(ch)
            i += 1
            continue
        if ch == "/" and i + 1 < n and line[i + 1] == "/":
            break
        if ch == "{" and (i + 1 >= n or line[i + 1] != "$"):
            block_end = "}"
            i += 1
            continue
        if ch == "(" and i + 1 < n and line[i + 1] == "*":
            block_end = "*)"
            i += 2
            continue
        out.append(ch)
        i += 1
    return "".join(out), block_end


def scan_file(path: pathlib.Path, root: pathlib.Path, rules: List[Tuple[str, str, re.Pattern[str]]]) -> List[Dict[str, object]]:
    hits: List[Dict[str, object]] = []
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return hits

    rel = path.relative_to(root).as_posix()
    block_end: str | None = None
    for lineno, raw in enumerate(text.splitlines(), start=1):
        stripped = raw.strip()
        if not stripped:
            continue
        code, block_end = strip_comments(raw, block_end)
        if not code.strip():
            continue

        for rule_id, _desc, regex in rules:
            if regex.search(code):
                hits.append(
                    {
                        "rule": rule_id,
                        "file": rel,
                        "line": lineno,
                        "snippet": stripped[:180],
                    }
                )
    return hits


def scan_tree(root: pathlib.Path, selected_rules: List[str] | None, max_files: int) -> Dict[str, object]:
    rules = [r for r in PATTERNS if not selected_rules or r[0] in selected_rules]
    files: List[pathlib.Path] = []
    for p in sorted(root.rglob("*")):
        if p.is_file() and p.suffix.lower() in PAS_EXTS:
            files.append(p)
            if max_files > 0 and len(files) >= max_files:
                break

    all_hits: List[Dict[str, object]] = []
    for f in files:
        all_hits.extend(scan_file(f, root, rules))

    counts = Counter(str(h["rule"]) for h in all_hits)
    return {
        "root": root.as_posix(),
        "files_scanned": len(files),
        "total_hits": len(all_hits),
        "counts": dict(sorted(counts.items())),
        "hits": all_hits,
    }


def hit_key(h: Dict[str, object]) -> Tuple[str, str, str]:
    return (str(h["rule"]), str(h["file"]), re.sub(r"\s+", " ", str(h["snippet"])))


def diff_reports(current: Dict[str, object], baseline: Dict[str, object]) -> Dict[str, object]:
    base_keys = Counter(hit_key(h) for h in baseline.get("hits", []))
    cur_hits = list(current.get("hits", []))
    cur_keys = Counter(hit_key(h) for h in cur_hits)

    added: List[Dict[str, object]] = []
    seen_added: Counter[Tuple[str, str, str]] = Counter()
    for h in cur_hits:
        k = hit_key(h)
        if seen_added[k] < (cur_keys[k] - base_keys[k]):
            added.append(h)
            seen_added[k] += 1

    removed_count = sum(max(0, v - cur_keys[k]) for k, v in base_keys.items())
    return {
        "baseline_total": baseline.get("total_hits", 0),
        "current_total": current.get("total_hits", 0),
        "added_count": len(added),
        "removed_count": removed_count,
        "added": added,
    }


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generic Pascal/Lazarus static hotspot scanner")
    parser.add_argument("source_dir", help="Root directory of Pascal/Lazarus sources to scan")
    parser.add_argument("--rule", action="append", choices=[p[0] for p in PATTERNS], help="Filter to specific rule(s)")
    parser.add_argument("--max-files", type=int, default=0, help="Limit number of files scanned (0 = unlimited)")
    parser.add_argument("--top", type=int, default=20, help="Max sample hits to print per summary")
    parser.add_argument("--json-out", help="Write full JSON report to this path")
    parser.add_argument("--baseline", help="Compare against a previous JSON report and show only new hits")
    parser.add_argument("--fail-on-new", action="store_true", help="Exit 2 when --baseline detects newly added hits")
    args = parser.parse_args(argv)

    root = pathlib.Path(args.source_dir).resolve()
    if not root.is_dir():
        print(f"error: source directory not found: {root}", file=sys.stderr)
        return 1

    report = scan_tree(root, args.rule, args.max_files)

    if args.json_out:
        out_path = pathlib.Path(args.json_out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print(f"Scanned {report['files_scanned']} Pascal files under {root}")
    print(f"Total hits: {report['total_hits']}")
    for rule_id, desc, _ in PATTERNS:
        cnt = report["counts"].get(rule_id, 0)
        if cnt or not args.rule or rule_id in args.rule:
            print(f"  {rule_id:24s} {cnt:6d}  ({desc})")

    if args.baseline:
        base_path = pathlib.Path(args.baseline)
        if not base_path.is_file():
            print(f"error: baseline JSON not found: {base_path}", file=sys.stderr)
            return 1
        try:
            baseline = json.loads(base_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            print(f"error: failed to read baseline JSON {base_path}: {exc}", file=sys.stderr)
            return 1
        diff = diff_reports(report, baseline)
        print(
            f"\nBaseline diff: added={diff['added_count']} removed={diff['removed_count']} "
            f"(baseline={diff['baseline_total']} current={diff['current_total']})"
        )
        for h in diff["added"][: max(0, args.top)]:
            print(f"  + [{h['rule']}] {h['file']}:{h['line']}  {h['snippet']}")
        if args.fail_on_new and diff["added_count"] > 0:
            return 2
    elif args.top > 0 and report["hits"]:
        print(f"\nTop {min(args.top, len(report['hits']))} hits:")
        for h in report["hits"][: args.top]:
            print(f"  [{h['rule']}] {h['file']}:{h['line']}  {h['snippet']}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
