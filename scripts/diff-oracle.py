#!/usr/bin/env python3
"""Generic cross-backend differential oracle runner.

Runs the same input corpus against two or more backend commands (for example
qt5, qt6, gtk3, gtk2, or windows builds) and reports mismatches in:
  - normalized exit status (crash/signal vs ok vs nonzero)
  - parsed KEY=VALUE lines emitted on stdout (e.g. rc=0 w=16 h=16 hash=...)

Backend command template supports {input} and {name} placeholders.
Example:
  python3 scripts/diff-oracle.py --corpus ./samples \
    --backend qt5="./qt5_runner {input}" \
    --backend gtk3="./gtk3_runner {input}"
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import shlex
import subprocess
import sys
from typing import Dict, List, Tuple

KV_RE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)=([^\s]+)")


def parse_kv(stdout: str, keys: List[str] | None) -> Dict[str, str]:
    out: Dict[str, str] = {}
    for line in stdout.splitlines():
        for k, v in KV_RE.findall(line):
            if keys is None or k in keys:
                out[k] = v
    return out


def classify_exit(rc: int) -> str:
    if rc == 0:
        return "ok"
    if rc < 0:
        return f"signal({-rc})"
    return f"exit({rc})"


PLACEHOLDER_RE = re.compile(r"\{(?:input|name)\}")


def run_one(cmd_tmpl: str, inp: pathlib.Path, timeout_sec: float, keys: List[str] | None) -> Dict[str, object]:
    subs = {"{input}": str(inp), "{name}": inp.name}
    try:
        tokens = shlex.split(cmd_tmpl, posix=(sys.platform != "win32"))
        argv = []
        for tok in tokens:
            if sys.platform == "win32":
                # Strip surrounding quotes or embedded option quotes like --in="{input}"
                if len(tok) >= 2 and tok[0] == tok[-1] and tok[0] in ("'", '"'):
                    tok = tok[1:-1]
                elif '="' in tok and tok.endswith('"'):
                    tok = tok.replace('="', "=", 1)[:-1]
                elif "='" in tok and tok.endswith("'"):
                    tok = tok.replace("='", "=", 1)[:-1]
            argv.append(PLACEHOLDER_RE.sub(lambda m: subs[m.group(0)], tok))
    except ValueError as exc:
        return {
            "rc": None,
            "status": f"bad_cmd({exc})",
            "fields": {},
            "timed_out": False,
        }
    if not argv:
        return {"rc": None, "status": "bad_cmd(empty)", "fields": {}, "timed_out": False}
    try:
        proc = subprocess.run(
            argv,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout_sec,
            check=False,
        )
        return {
            "rc": proc.returncode,
            "status": classify_exit(proc.returncode),
            "fields": parse_kv(proc.stdout, keys),
            "timed_out": False,
        }
    except subprocess.TimeoutExpired:
        return {
            "rc": None,
            "status": "timeout",
            "fields": {},
            "timed_out": True,
        }
    except OSError as exc:
        return {
            "rc": None,
            "status": f"exec_error({exc.errno})",
            "fields": {},
            "timed_out": False,
        }


def compare_results(
    per_backend: Dict[str, Dict[str, object]],
    compare_keys: List[str] | None,
) -> List[str]:
    reasons: List[str] = []
    statuses = {b: str(r["status"]) for b, r in per_backend.items()}
    if len(set(statuses.values())) > 1:
        reasons.append(f"status mismatch: {statuses}")

    all_keys = sorted(
        set(compare_keys)
        if compare_keys is not None
        else {k for r in per_backend.values() for k in r["fields"].keys()}
    )
    for k in all_keys:
        vals = {b: r["fields"].get(k, "<missing>") for b, r in per_backend.items()}
        if len(set(vals.values())) > 1:
            reasons.append(f"field '{k}' mismatch: {vals}")
    return reasons


def parse_backend_spec(spec: str) -> Tuple[str, str]:
    if "=" not in spec:
        raise argparse.ArgumentTypeError(f"backend must be NAME=CMD, got: {spec}")
    name, cmd = spec.split("=", 1)
    name = name.strip()
    cmd = cmd.strip()
    if not name or not cmd:
        raise argparse.ArgumentTypeError(f"invalid backend spec: {spec}")
    return name, cmd


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Cross-backend differential oracle")
    parser.add_argument("--corpus", required=True, help="Directory of input files to test")
    parser.add_argument("--glob", default="*", help="Filename glob within --corpus (default: *)")
    parser.add_argument("--backend", action="append", type=parse_backend_spec, required=True,
                        help="Backend spec NAME=CMD (with {input} placeholder). Pass at least twice.")
    parser.add_argument("--key", action="append", dest="keys",
                        help="Specific KEY=VALUE field(s) to compare (default: all parsed keys)")
    parser.add_argument("--timeout", type=float, default=10.0, help="Per-case timeout seconds")
    parser.add_argument("--json-out", help="Write differential results JSON to this path")
    args = parser.parse_args(argv)

    if len(args.backend) < 2:
        print("error: supply at least two --backend NAME=CMD arguments", file=sys.stderr)
        return 1
    names = [n for n, _ in args.backend]
    if len(names) != len(set(names)):
        print("error: duplicate --backend names are not allowed", file=sys.stderr)
        return 1

    corpus = pathlib.Path(args.corpus).resolve()
    if not corpus.is_dir():
        print(f"error: corpus directory not found: {corpus}", file=sys.stderr)
        return 1

    inputs = sorted(p for p in corpus.glob(args.glob) if p.is_file())
    if not inputs:
        print(f"error: no files matched '{args.glob}' in {corpus}", file=sys.stderr)
        return 1

    mismatches: List[Dict[str, object]] = []
    results: List[Dict[str, object]] = []
    for inp in inputs:
        per_backend: Dict[str, Dict[str, object]] = {}
        for name, cmd in args.backend:
            per_backend[name] = run_one(cmd, inp, args.timeout, args.keys)
        reasons = compare_results(per_backend, args.keys)
        rec = {"input": inp.name, "backends": per_backend, "reasons": reasons}
        results.append(rec)
        if reasons:
            mismatches.append(rec)
            print(f"DIFF {inp.name}: {'; '.join(reasons)}")

    summary = {
        "corpus": corpus.as_posix(),
        "total": len(inputs),
        "mismatches": len(mismatches),
        "results": results,
    }
    if args.json_out:
        out_path = pathlib.Path(args.json_out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print(f"Checked {len(inputs)} cases across {len(args.backend)} backends: {len(mismatches)} mismatch(es)")
    return 1 if mismatches else 0


if __name__ == "__main__":
    raise SystemExit(main())
