#!/usr/bin/env python3
"""
CF3 Dual Runtime Coverage Gate:
  1. Parses `lazcpp.h` to extract all >=140 `laz_*` C ABI symbols.
  2. Merges all runtime `*.cov.json` files emitted under `--cov-dir` (from lazcpp_lab + P3 + P4).
  3. Enforces tiered coverage:
     - Non-blocking C APIs: 100% POS runtime execution required on all platforms, and 100% NEG
       execution for all symbols that accept invalid arguments or non-blocking negative calls.
     - Explicit NEG exemptions (5 symbols whose invocation either mutates global Application
       MainForm/loop state with 0 args or enters a modal OS dialog): `laz_app_create_form`,
       `laz_app_run`, `laz_app_terminate`, `laz_show_message`, `laz_message_dlg`.
     - Blocking dialog POS tiers:
       * `laz_show_message` / `laz_message_dlg`: POS required on Windows & Linux X11+XTest;
         POS XFAIL-exempt on headless macOS (`--platform macos`) or XTest-less Linux (`--allow-no-xtest`).
       * `laz_dialog_execute`: NEG required everywhere (native OS file picker POS exempt in headless CI).
     - All 28 core/ext/grids/shell declarative methods from `methods.json` (38 when `--preset full`):
       100% runtime execution required (optionally loaded directly from `--methods-json`).
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

REQUIRED_METHODS_LCL_ALL = [
    "Edit.SelectAll", "Edit.ClearSelection", "Edit.CopyToClipboard",
    "Edit.PasteFromClipboard", "Edit.Undo",
    "Memo.AppendLine",
    "StringGrid.AutoSizeColumns", "StringGrid.AutoSizeColumn", "StringGrid.SortColRow",
    "StringGrid.InsertRow", "StringGrid.DeleteRow",
    "StringGrid.SaveToCSVFile", "StringGrid.LoadFromCSVFile",
    "CheckListBox.SetItemChecked", "CheckListBox.IsItemChecked", "CheckListBox.CheckAll",
    "CheckGroup.SetItemChecked", "CheckGroup.IsItemChecked",
    "ProgressBar.StepIt", "ProgressBar.StepBy",
    "TreeView.FullExpand", "TreeView.FullCollapse", "TreeView.BeginUpdate", "TreeView.EndUpdate",
    "ListView.BeginUpdate", "ListView.EndUpdate", "ListView.SetItemCount",
    "ShellTreeView.GetPathFromSelected",
]

REQUIRED_METHODS_FULL_EXTRA = [
    "SynEdit.LoadFromFile", "SynEdit.SaveToFile", "SynEdit.GotoLine", "SynEdit.ClearAll",
    "Chart.AddSeries", "Chart.ClearSeries", "Chart.ZoomFull",
    "ChartSeries.AddXY", "ChartSeries.Clear", "ChartSeries.Count",
]


NEG_EXEMPT = {
    # 0-arg global Application lifecycle APIs (no invalid-arg call path; POS covered in P3)
    "laz_app_create_form",
    "laz_app_run",
    "laz_app_terminate",
    # Modal blocking OS message boxes (calling with null/empty still blocks; POS covered in P4)
    "laz_show_message",
    "laz_message_dlg",
}


def load_methods_from_spec(spec_path: Path, preset: str) -> list[str]:
    data = json.loads(spec_path.read_text(encoding="utf-8"))
    allowed_features = {"core", "ext", "grids", "shell"}
    if preset == "full":
        allowed_features.update({"synedit", "tachart"})
    out: list[str] = []
    for m in data.get("methods", []):
        if m.get("feature") not in allowed_features:
            continue
        cls = m.get("class", "")
        if cls.startswith("TCustom"):
            cls = cls[len("TCustom"):]
        elif cls.startswith("T"):
            cls = cls[1:]
        mid = m.get("id", "")
        if cls and mid:
            out.append(f"{cls}.{mid}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--header", required=True, help="Path to lazcpp.h")
    ap.add_argument("--cov-dir", required=True, help="Directory containing *.cov.json runtime outputs")
    ap.add_argument("--platform", default=sys.platform, help="Platform tag (win32, linux, darwin/macos)")
    ap.add_argument("--preset", default="lcl-all", choices=["lcl-all", "full"])
    ap.add_argument("--methods-json", default="", help="Optional path to lazcpp spec/methods.json")
    ap.add_argument("--allow-no-xtest", action="store_true",
                    help="Exempt laz_show_message/laz_message_dlg POS on Linux builds without XTest/Wayland")
    args = ap.parse_args()

    hdr = Path(args.header)
    if not hdr.is_file():
        print(f"FAIL: lazcpp.h not found: {hdr}", file=sys.stderr)
        return 2

    all_syms = re.findall(r"LAZ_CALL\s+(laz_[a-z0-9_]+)\s*\(", hdr.read_text(encoding="utf-8", errors="replace"))
    if len(all_syms) < 140:
        print(f"FAIL: expected >= 140 laz_* symbols in lazcpp.h, found {len(all_syms)}", file=sys.stderr)
        return 1

    cov_dir = Path(args.cov_dir)
    pos_hit: set[str] = set()
    neg_hit: set[str] = set()
    meth_hit: set[str] = set()

    files = sorted(cov_dir.glob("*.cov.json")) if cov_dir.is_dir() else []
    if not files:
        print(f"FAIL: no *.cov.json files found in {cov_dir}", file=sys.stderr)
        return 1

    for cf in files:
        data = json.loads(cf.read_text(encoding="utf-8"))
        pos_hit.update(data.get("pos", []))
        neg_hit.update(data.get("neg", []))
        meth_hit.update(data.get("methods", []))

    is_macos = args.platform.lower() in ("darwin", "macos", "osx")
    pos_exempt = {"laz_dialog_execute"}
    if is_macos or args.allow_no_xtest:
        pos_exempt.update({"laz_show_message", "laz_message_dlg"})

    missing_pos = [s for s in all_syms if s not in pos_hit and s not in pos_exempt]
    missing_neg = [s for s in all_syms if s not in neg_hit and s not in NEG_EXEMPT]

    if args.methods_json:
        spec_p = Path(args.methods_json)
        if not spec_p.is_file():
            print(f"FAIL: --methods-json not found: {spec_p}", file=sys.stderr)
            return 2
        req_methods = load_methods_from_spec(spec_p, args.preset)
    else:
        req_methods = list(REQUIRED_METHODS_LCL_ALL)
        if args.preset == "full":
            req_methods.extend(REQUIRED_METHODS_FULL_EXTRA)
    missing_methods = [m for m in req_methods if m not in meth_hit]

    print(
        f"CF3 Coverage Gate | files={len(files)} | C API pos={len(pos_hit & set(all_syms))}/{len(all_syms)} "
        f"(exempt={len(pos_exempt)}) neg={len(neg_hit & set(all_syms))}/{len(all_syms)} "
        f"(exempt={len(NEG_EXEMPT)}) | "
        f"methods={len(meth_hit & set(req_methods))}/{len(req_methods)}"
    )
    if missing_pos:
        print(f"FAIL: missing POS C API coverage ({len(missing_pos)}): {missing_pos}", file=sys.stderr)
    if missing_neg:
        print(f"FAIL: missing NEG C API coverage ({len(missing_neg)}): {missing_neg}", file=sys.stderr)
    if missing_methods:
        print(f"FAIL: missing methods.json coverage ({len(missing_methods)}): {missing_methods}", file=sys.stderr)

    if missing_pos or missing_neg or missing_methods:
        return 1

    print("PASS: CF3_runtime_abi_and_methods_coverage_gate")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
