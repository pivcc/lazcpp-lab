#!/usr/bin/env python3
"""Build and run the pure-Pascal FPC oracle (-gh -Criot -gl -Sa).

Detects FPC heaptrc corruption, range/overflow errors, access violations,
SIGSEGV, and non-zero unfreed memory blocks (note: FPC 3.2.2 heaptrc prints
nothing when there are zero leaks).
"""

from __future__ import annotations

import argparse
import fnmatch
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from typing import List

FATAL_SIGNATURES = re.compile(
    r"(Marked memory invalid|Wrong signature|ERangeError|EIntOverflow|"
    r"EAssertionFailed|EDivByZero|EZeroDivide|EInvalidOp|EOverflow|"
    r"EInvalidPointer|EAccessViolation|"
    r"SIGSEGV|SIGABRT|SIGBUS|SIGFPE|Runtime error \d+|"
    r"\b[1-9][0-9]* unfreed memory blocks)",
    re.IGNORECASE,
)

ARCH_ALIASES = {
    "amd64": "x86_64",
    "x64": "x86_64",
    "x86-64": "x86_64",
    "arm64": "aarch64",
}


def build_oracle(
    lazarus_dir: pathlib.Path,
    ws: str,
    out_dir: pathlib.Path,
    fpc: str,
    cpu_os_override: str | None = None,
) -> pathlib.Path:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    src = repo_root / "src" / "fpc_oracle" / "oracle_runner.lpr"
    if not src.is_file():
        raise FileNotFoundError(f"missing oracle source: {src}")

    # Detect CPU-OS unit dir from Lazarus prebuilt LCL units, normalizing host arch aliases
    lcl_units = lazarus_dir / "lcl" / "units"
    candidates = sorted(p for p in lcl_units.glob(f"*/{ws}") if p.is_dir())
    if not candidates:
        raise FileNotFoundError(f"no prebuilt LCL units found under {lcl_units}/*/{ws}")
    if cpu_os_override:
        preferred = [p for p in candidates if p.parent.name.lower() == cpu_os_override.lower()]
        if not preferred:
            raise FileNotFoundError(f"no prebuilt LCL units for --cpu-os={cpu_os_override} ws={ws}")
        ws_dir = preferred[0]
    else:
        raw_mach = platform.machine().lower()
        norm_mach = ARCH_ALIASES.get(raw_mach, raw_mach)
        preferred = [
            p for p in candidates
            if p.parent.name.lower().startswith(norm_mach + "-")
            or (raw_mach and raw_mach in p.parent.name.lower())
        ]
        ws_dir = preferred[0] if preferred else candidates[0]
    target_dir = ws_dir.parent
    cpu_os = target_dir.name

    lazutils_dir = lazarus_dir / "components" / "lazutils" / "lib" / cpu_os
    build_out = out_dir / "units"
    build_out.mkdir(parents=True, exist_ok=True)
    exe_name = "oracle_runner.exe" if sys.platform == "win32" else "oracle_runner"
    exe_path = out_dir / exe_name

    cmd = [
        fpc,
        "-Mobjfpc",
        "-Sh",
        "-gh",
        "-Criot",
        "-gl",
        "-Sa",
        f"-dLCL",
        f"-dLCL{ws}",
        f"-Fu{target_dir}",
        f"-Fu{ws_dir}",
        f"-Fu{lazutils_dir}",
        f"-Fi{lazarus_dir / 'lcl' / 'include'}",
        f"-Fu{lazarus_dir / 'components' / 'freetype' / 'lib' / cpu_os}",
        f"-FU{build_out}",
        f"-FE{out_dir}",
        str(src),
    ]
    proc = subprocess.run(
        cmd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if proc.returncode != 0 or not exe_path.is_file():
        sys.stderr.write(proc.stdout)
        raise RuntimeError(f"fpc build failed (rc={proc.returncode})")
    return exe_path


def run_oracle(
    exe: pathlib.Path,
    mode: str,
    target: pathlib.Path,
    use_xvfb: bool,
    timeout_sec: float,
    excludes: List[str] | None = None,
) -> int:
    def _exec(inp: pathlib.Path) -> int:
        cmd = [str(exe), mode, str(inp)]
        if use_xvfb:
            if shutil.which("xvfb-run"):
                cmd = ["xvfb-run", "-a", "-s", "-screen 0 1280x800x24"] + cmd
            else:
                sys.stderr.write("warning: --xvfb requested but xvfb-run not found; running directly\n")

        env = os.environ.copy()
        env.pop("WAYLAND_DISPLAY", None)
        env.setdefault("GDK_BACKEND", "x11")
        env.setdefault("QT_QPA_PLATFORM", "xcb")

        try:
            proc = subprocess.run(
                cmd,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                encoding="utf-8",
                errors="replace",
                env=env,
                timeout=timeout_sec,
                check=False,
            )
        except subprocess.TimeoutExpired:
            sys.stderr.write(f"FPC ORACLE FAILURE: timeout after {timeout_sec}s on {inp.name}\n")
            return 1

        combined = proc.stdout + "\n" + proc.stderr
        sys.stdout.write(proc.stdout)
        if proc.stderr.strip():
            sys.stderr.write(proc.stderr)

        # Strip case=<name> prefix (up to ' mode=') so filenames containing spaces cannot false-positive
        scan_text = re.sub(r"\bcase=.*?(?=\s+mode=)", "case=", combined)
        matches = FATAL_SIGNATURES.findall(scan_text)
        if proc.returncode != 0 or matches:
            sys.stderr.write(
                f"FPC ORACLE FAILURE: rc={proc.returncode} signatures={sorted(set(matches))}\n"
            )
            return 1
        return 0

    if target.is_dir() and excludes:
        rc = 0
        for p in sorted(target.iterdir()):
            if not p.is_file():
                continue
            if any(fnmatch.fnmatch(p.name, pat) for pat in excludes):
                continue
            if _exec(p) != 0:
                rc = 1
        return rc
    return _exec(target)


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build & run FPC -gh -Criot -gl -Sa oracle")
    parser.add_argument("--lazarus-dir", required=True, help="Path to Lazarus source/build tree")
    parser.add_argument("--ws", default="gtk3", help="Widgetset unit dir (gtk3, qt5, qt6, gtk2, win32)")
    parser.add_argument("--cpu-os", help="Explicit Lazarus target subdir (e.g. x86_64-win64, x86_64-linux)")
    parser.add_argument("--mode", choices=["image", "lfm"], required=True)
    parser.add_argument("--input", required=True, help="Input file or directory")
    parser.add_argument("--fpc", default="fpc", help="FPC compiler executable")
    parser.add_argument("--work-dir", help="Optional persistent build directory (default: temp dir)")
    parser.add_argument("--xvfb", action="store_true", help="Wrap execution in xvfb-run when available")
    parser.add_argument("--exclude", action="append", default=[], help="Skip filename glob(s) when --input is a directory")
    parser.add_argument("--timeout", type=float, default=60.0)
    args = parser.parse_args(argv)

    lazarus_dir = pathlib.Path(args.lazarus_dir).resolve()
    target = pathlib.Path(args.input).resolve()

    if args.work_dir:
        out_dir = pathlib.Path(args.work_dir).resolve()
        out_dir.mkdir(parents=True, exist_ok=True)
        exe = build_oracle(lazarus_dir, args.ws, out_dir, args.fpc, args.cpu_os)
        return run_oracle(exe, args.mode, target, args.xvfb, args.timeout, args.exclude)

    with tempfile.TemporaryDirectory(prefix="laz_fpc_oracle_") as td:
        exe = build_oracle(lazarus_dir, args.ws, pathlib.Path(td), args.fpc, args.cpu_os)
        return run_oracle(exe, args.mode, target, args.xvfb, args.timeout, args.exclude)


if __name__ == "__main__":
    raise SystemExit(main())
