#!/usr/bin/env python3
"""
Unified cross-platform orchestrator for lazcpp-lab (Phase 4A+):
- Runs the main C++ lazcpp_lab test suite + isolated subprocess probes (P1-P4) +
  compat_checks (BC1-BC3) + Python ctypes ABI probe + embedded stress (E1-E4).
- Enforces per-subprocess timeout watchdog, captures crash signals / exit codes,
  checks GTK2 post-exit temp file cleanup, and writes merged JSON + JUnit XML reports.
"""

from __future__ import annotations

import argparse
import json
import os
import signal
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path


def exe_name(base: str) -> str:
    return f"{base}.exe" if sys.platform == "win32" else base


def find_binary(bin_dir: Path, base: str) -> Path | None:
    p = bin_dir / exe_name(base)
    return p if p.is_file() else None


def decode_exit(rc: int) -> str:
    if rc == 0:
        return "ok"
    if rc == 3:
        return "xfail"
    if sys.platform != "win32" and rc < 0:
        sig = -rc
        try:
            sname = signal.Signals(sig).name
        except ValueError:
            sname = f"SIG{sig}"
        return f"CRASH({sname}, rc={rc})"
    if sys.platform == "win32" and (rc < 0 or rc >= 0x80000000):
        return f"CRASH(0x{rc & 0xFFFFFFFF:08X})"
    return f"rc={rc}"


def run_step(name: str, cmd: list[str], timeout_s: int, env_extra: dict | None = None) -> dict:
    env = os.environ.copy()
    if env_extra:
        env.update(env_extra)
    t0 = time.monotonic()
    try:
        proc = subprocess.run(
            cmd,
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout_s,
        )
        elapsed_ms = (time.monotonic() - t0) * 1000.0
        out = (proc.stdout or "").strip()
        err = (proc.stderr or "").strip()
        if proc.returncode == 0:
            status = "PASS"
            msg = out.splitlines()[-1] if out else "ok"
        elif proc.returncode == 3:
            status = "XFAIL"
            msg = out.splitlines()[-1] if out else (err or "xfail")
        else:
            status = "FAIL"
            fail_lines = [ln for ln in out.splitlines() if "[FAIL" in ln or "FAIL:" in ln]
            if fail_lines:
                tail = " | ".join(fail_lines[:3])
            elif err:
                tail = err
            else:
                tail = out.splitlines()[-1] if out else ""
            msg = f"{decode_exit(proc.returncode)}: {tail}"
        return {
            "name": name,
            "status": status,
            "elapsed_ms": round(elapsed_ms, 2),
            "message": msg,
            "stdout": out,
            "stderr": err,
        }
    except subprocess.TimeoutExpired as te:
        elapsed_ms = (time.monotonic() - t0) * 1000.0
        return {
            "name": name,
            "status": "FAIL",
            "elapsed_ms": round(elapsed_ms, 2),
            "message": f"TIMEOUT after {timeout_s}s",
            "stdout": (te.stdout.decode("utf-8", errors="replace") if isinstance(te.stdout, bytes) else (te.stdout or "")),
            "stderr": (te.stderr.decode("utf-8", errors="replace") if isinstance(te.stderr, bytes) else (te.stderr or "")),
        }


def write_junit(path: Path, results: list[dict]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    failures = sum(1 for r in results if r["status"] == "FAIL")
    skipped = sum(1 for r in results if r["status"] == "XFAIL")
    suite = ET.Element(
        "testsuite",
        name="lazcpp-lab-orchestrator",
        tests=str(len(results)),
        failures=str(failures),
        skipped=str(skipped),
    )
    for r in results:
        tc = ET.SubElement(
            suite,
            "testcase",
            classname="lazcpp_lab",
            name=r["name"],
            time=f"{r['elapsed_ms'] / 1000.0:.4f}",
        )
        if r["status"] == "FAIL":
            f = ET.SubElement(tc, "failure", message=r["message"][:500])
            parts = []
            if r.get("stdout"):
                parts.append(r["stdout"])
            if r.get("stderr"):
                parts.append("--- stderr ---\n" + r["stderr"])
            f.text = ("\n".join(parts) if parts else r["message"])[:8000]
        elif r["status"] == "XFAIL":
            ET.SubElement(tc, "skipped", message=r["message"][:500])
    ET.ElementTree(suite).write(path, encoding="utf-8", xml_declaration=True)


def main() -> int:
    ap = argparse.ArgumentParser(description="Unified cross-platform orchestrator for lazcpp-lab")
    ap.add_argument("--bin-dir", required=True, help="Directory containing built lazcpp_lab & probe binaries")
    ap.add_argument("--dll", default="", help="Optional shared library path (required for dynamic mode & ctypes probe)")
    ap.add_argument("--link-mode", default="import", choices=["import", "embedded", "dynamic", "static"])
    ap.add_argument("--cycles", type=int, default=20)
    ap.add_argument("--timeout", type=int, default=60, help="Per-probe timeout in seconds")
    ap.add_argument("--main-timeout", type=int, default=180, help="Timeout for main lazcpp_lab binary in seconds")
    ap.add_argument("--artifacts", default="", help="Artifacts output directory")
    ap.add_argument("--report-json", default="", help="Merged JSON report path")
    ap.add_argument("--junit", default="", help="Merged JUnit XML report path")
    ap.add_argument("--skip-main", action="store_true", help="Skip main lazcpp_lab suite (run probes/compat only)")
    ap.add_argument("--profile", default="standard", choices=["standard", "deep"],
                    help="Execution profile: standard (Suites 1-13 + probes/compat) or deep (+ Suites 14-16)")
    ap.add_argument("--cov-dir", default="", help="Directory to collect runtime CF3 *.cov.json files")
    ap.add_argument("--header", default="", help="Path to lazcpp.h for CF3 140/140 ABI coverage gate")
    ap.add_argument("--preset", default="lcl-all", choices=["lcl-all", "full"],
                    help="lazcpp feature preset for CF3 methods.json gate")
    ap.add_argument("--methods-json", default="", help="Optional path to lazcpp spec/methods.json")
    ap.add_argument("--seed", type=int, default=42, help="Deterministic seed for CF1/CF2 chaos & fuzz")
    ap.add_argument("--soak-rounds", type=int, default=0, help="Override SS4 soak rounds (default 200 in deep profile)")
    ap.add_argument("--include-unicode-dll-probe", action="store_true",
                    help="Also run P3 unicode_dll_path probe in dynamic mode")
    args = ap.parse_args()

    bin_dir = Path(args.bin_dir).resolve()
    scripts_dir = Path(__file__).resolve().parent
    dll_args = ["--dll", args.dll] if (args.link_mode == "dynamic" and args.dll) else []
    cov_env = {"LAZCPP_LAB_COV_DIR": str(Path(args.cov_dir).resolve())} if args.cov_dir else None
    if cov_env:
        cov_p = Path(args.cov_dir)
        cov_p.mkdir(parents=True, exist_ok=True)
        # Clear stale *.cov.json from previous runs to prevent false-pass coverage reuse
        for old_cov in cov_p.glob("*.cov.json"):
            old_cov.unlink(missing_ok=True)

    results: list[dict] = []

    def record(res: dict) -> None:
        results.append(res)
        print(f"[{res['status']:5s}] {res['name']} ({res['elapsed_ms']:.1f} ms) | {res['message']}", flush=True)

    # 1. Main C++ conformance binary (unless --skip-main)
    if not args.skip_main:
        main_bin = find_binary(bin_dir, "lazcpp_lab")
        if main_bin:
            cmd = [str(main_bin), "--cycles", str(args.cycles)]
            if args.artifacts:
                cmd += ["--artifacts", args.artifacts]
                cmd += ["--report-json", str(Path(args.artifacts) / "main_suite.json")]
                cmd += ["--junit", str(Path(args.artifacts) / "main_suite.xml")]
            cmd += dll_args
            res = run_step("suite/lazcpp_lab_main", cmd, args.main_timeout, env_extra=cov_env)
            # Echo detailed main suite stdout for CI readability
            if res["stdout"]:
                print(res["stdout"], flush=True)
            record(res)
        else:
            record({"name": "suite/lazcpp_lab_main", "status": "FAIL", "elapsed_ms": 0.0,
                    "message": f"binary not found in {bin_dir}", "stdout": "", "stderr": ""})

    # 2. Subprocess probes (P1-P4)
    if p1 := find_binary(bin_dir, "probe_fpu_mxcsr"):
        record(run_step("probes/P1_fpu_mxcsr", [str(p1)] + dll_args, args.timeout))

    if p2 := find_binary(bin_dir, "probe_locale_signal"):
        # Inject comma-decimal locale into environment BEFORE child starts to detect silent LC_NUMERIC hijack
        env_loc = {"LC_ALL": "de_DE.UTF-8", "LC_NUMERIC": "de_DE.UTF-8"} if sys.platform != "win32" else {}
        record(run_step("probes/P2_locale_signal", [str(p2)] + dll_args, args.timeout, env_extra=env_loc))

    if p3 := find_binary(bin_dir, "probe_exit_order"):
        modes = ["no_run", "run_timer_term", "close_on_show", "double_runtime", "bad_dll_path"]
        if args.include_unicode_dll_probe and args.link_mode == "dynamic" and args.dll:
            modes.append("unicode_dll_path")
        for m in modes:
            res = run_step(f"probes/P3_exit_order_{m}", [str(p3), "--mode", m] + dll_args, args.timeout, env_extra=cov_env)
            if m == "no_run" and res["status"] == "PASS" and sys.platform.startswith("linux"):
                # Verify GTK2 temp dark gtkrc cleanup after child process exit
                leftovers = []
                for d in filter(None, [os.environ.get("XDG_RUNTIME_DIR"), "/tmp"]):
                    dp = Path(d)
                    if dp.is_dir():
                        leftovers.extend(str(p) for p in dp.glob("lazcpp_dark_*.gtkrc"))
                if leftovers:
                    res["status"] = "FAIL"
                    res["message"] = f"stale GTK2 dark rc file(s) left after exit: {leftovers}"
            record(res)

    p4_no_xtest = False
    if p4 := find_binary(bin_dir, "probe_blocking_dlgs"):
        p4_res = run_step("probes/P4_blocking_dlgs", [str(p4)] + dll_args, args.timeout, env_extra=cov_env)
        if p4_res["status"] == "XFAIL" and "XTest not available" in p4_res["message"]:
            p4_no_xtest = True
        record(p4_res)

    # 3. Compile-time & runtime hygiene checks (BC1-BC3, EX3)
    for cname, label in [
        ("compat_multi_tu", "compat/BC1_multi_tu_odr"),
        ("compat_strict_warnings", "compat/BC2_strict_warnings"),
        ("compat_cpp11_consumer", "compat/BC3_cpp11_consumer"),
        ("compat_cpp20_consumer", "compat/BC3_cpp20_consumer"),
        ("compat_ex3_all_widgets", "exhaustive_rtti/EX3_all_widgets_compile"),
    ]:
        if cb := find_binary(bin_dir, cname):
            record(run_step(label, [str(cb)] + dll_args, args.timeout))
        elif cname == "compat_ex3_all_widgets":
            record({"name": label, "status": "FAIL", "elapsed_ms": 0.0,
                    "message": f"binary {cname} not found in {bin_dir}", "stdout": "", "stderr": ""})

    if c11 := find_binary(bin_dir, "compat_c11_consumer"):
        record(run_step("compat/BC3_BC4_c11_and_abi_layout", [str(c11)], args.timeout))

    # 4. Python ctypes cross-language C ABI probe (whenever a shared library path is available)
    if args.dll and os.path.isfile(args.dll):
        ctypes_script = scripts_dir / "probe_ctypes_abi.py"
        record(run_step("compat/BC3_python_ctypes_abi",
                        [sys.executable, str(ctypes_script), "--dll", args.dll], args.timeout))

    # 5. Embedded extraction stress (E1-E4) when built in embedded mode
    if args.link_mode == "embedded":
        if smoke := find_binary(bin_dir, "lab_bundle_smoke"):
            emb_script = scripts_dir / "test-embedded-stress.py"
            record(run_step("embedded/E1_E4_stress",
                            [sys.executable, str(emb_script), "--exe", str(smoke)], max(args.timeout, 120)))

    # 6. Phase 5 Deep Torture Binaries (when --profile deep)
    if args.profile == "deep":
        soak_r = args.soak_rounds if args.soak_rounds > 0 else 200
        wal_args = ["--wal", str(Path(args.artifacts) / "chaos_replay.log")] if args.artifacts else []
        deep_specs = [
            ("lab_exhaustive_rtti", "deep/EX1_EX2_exhaustive_rtti", ["--rounds", "8"] + dll_args),
            ("lab_chaos_fuzz", "deep/CF1_CF2_chaos_and_fuzzer",
             ["--seed", str(args.seed), "--steps", "3000", "--fuzz-iters", "1000"] + wal_args + dll_args),
            ("lab_scale_soak", "deep/SS1_SS4_scale_and_soak", ["--soak-rounds", str(soak_r)] + dll_args),
        ]
        for dbin, dlabel, dargs in deep_specs:
            if p := find_binary(bin_dir, dbin):
                dres = run_step(dlabel, [str(p)] + dargs, max(args.main_timeout, 300))
                if dres["stdout"]:
                    print(dres["stdout"], flush=True)
                record(dres)
            else:
                record({"name": dlabel, "status": "FAIL", "elapsed_ms": 0.0,
                        "message": f"deep binary {dbin} not found in {bin_dir}", "stdout": "", "stderr": ""})

    # 7. CF3 Runtime 140/140 C API + methods.json Dual Coverage Gate (when --cov-dir & --header supplied)
    if args.cov_dir and args.header:
        cov_script = scripts_dir / "check-abi-coverage.py"
        cov_cmd = [
            sys.executable, str(cov_script),
            "--header", args.header,
            "--cov-dir", args.cov_dir,
            "--platform", sys.platform,
            "--preset", args.preset,
        ]
        if args.methods_json:
            cov_cmd += ["--methods-json", args.methods_json]
        if p4_no_xtest:
            cov_cmd.append("--allow-no-xtest")
        record(run_step("coverage/CF3_140_c_abi_and_methods_gate", cov_cmd, args.timeout))

    passed = sum(1 for r in results if r["status"] == "PASS")
    failed = sum(1 for r in results if r["status"] == "FAIL")
    xfailed = sum(1 for r in results if r["status"] == "XFAIL")

    if args.report_json:
        rp = Path(args.report_json)
        rp.parent.mkdir(parents=True, exist_ok=True)
        rp.write_text(json.dumps({
            "summary": {"passed": passed, "failed": failed, "xfail": xfailed, "total": len(results)},
            "results": [{k: v for k, v in r.items() if k not in ("stdout", "stderr")} for r in results],
        }, indent=2), encoding="utf-8")

    if args.junit:
        write_junit(Path(args.junit), results)

    print(f"=== Orchestrator Summary: {passed} passed, {failed} failed, {xfailed} xfail (total {len(results)}) ===",
          flush=True)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
