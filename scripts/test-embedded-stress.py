#!/usr/bin/env python3
"""
E1-E4 Stress tests for lazcpp::sdk_embedded self-extraction engine (lazcpp_embedded.hpp):
  E1: Unwritable / invalid LAZCPP_EMBED_CACHE_DIR fallback chain
  E2: Corrupted / truncated cached binary -> CRC32 detection & atomic self-healing
  E3: 6 concurrent embedded processes cold-starting against the same empty cache dir
  E4: Unicode/CJK + spaces cache path, plus memfd & disk modes on Linux
"""

from __future__ import annotations

import argparse
import concurrent.futures
import os
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path


def run_smoke(exe: str, env_overrides: dict, timeout: int = 30) -> subprocess.CompletedProcess:
    env = os.environ.copy()
    env.update(env_overrides)
    return subprocess.run(
        [exe],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
    )


def test_e1_unwritable_fallback(exe: str, work: Path) -> tuple[bool, str]:
    # Point LAZCPP_EMBED_CACHE_DIR at a regular file (cannot be a directory on any OS, even as root!)
    blocker = work / "not_a_dir_blocker"
    blocker.write_text("blocker", encoding="utf-8")
    env = {"LAZCPP_EMBED_CACHE_DIR": str(blocker)}
    if sys.platform.startswith("linux"):
        env["LAZCPP_EMBED_MODE"] = "disk"
    r = run_smoke(exe, env)
    if r.returncode != 0:
        return False, f"rc={r.returncode} stderr={r.stderr.strip()}"
    return True, "fell back cleanly when LAZCPP_EMBED_CACHE_DIR was blocked"


def test_e2_corrupt_cache_self_heal(exe: str, work: Path) -> tuple[bool, str]:
    cache = work / "e2_heal_cache"
    cache.mkdir(parents=True, exist_ok=True)
    env = {"LAZCPP_EMBED_CACHE_DIR": str(cache)}
    if sys.platform.startswith("linux"):
        env["LAZCPP_EMBED_MODE"] = "disk"

    # First run populates cache and reveals the exact extracted library filename(s)
    r1 = run_smoke(exe, env)
    if r1.returncode != 0:
        return False, f"initial populate failed rc={r1.returncode} stderr={r1.stderr.strip()}"

    extracted = [
        p for p in cache.rglob("*")
        if p.is_file() and (p.suffix in (".dll", ".so", ".dylib") or ".so." in p.name)
    ]
    if not extracted:
        return False, f"no extracted library found under {cache}"

    orig_sizes = {p: p.stat().st_size for p in extracted}

    # Corrupt all extracted libraries with bogus bytes (triggers size/CRC32 mismatch on next launch)
    for p in extracted:
        p.write_bytes(b"CORRUPT_LAZCPP_CACHE_PAYLOAD_12345")

    r2 = run_smoke(exe, env)
    if r2.returncode != 0:
        return False, f"self-heal failed rc={r2.returncode} stderr={r2.stderr.strip()}"

    for p in extracted:
        if p.stat().st_size != orig_sizes[p]:
            return False, f"corrupted file size mismatch after heal: {p} ({p.stat().st_size} != {orig_sizes[p]})"
    return True, f"healed {len(extracted)} corrupted file(s)"


def test_e3_concurrent_cold_start(exe: str, work: Path, workers: int = 6) -> tuple[bool, str]:
    cache = work / "e3_concurrent_cache"
    cache.mkdir(parents=True, exist_ok=True)
    env = {"LAZCPP_EMBED_CACHE_DIR": str(cache)}
    if sys.platform.startswith("linux"):
        env["LAZCPP_EMBED_MODE"] = "disk"

    def _run_one() -> subprocess.CompletedProcess:
        r = run_smoke(exe, env, 45)
        # On headless Linux CI, 6 simultaneous Qt6 xcb clients can transiently saturate Xvfb's socket backlog.
        # Retry once ONLY for explicit X11 display-connect refusal (never mask extraction/CRC/dlopen races).
        if (
            sys.platform.startswith("linux")
            and r.returncode != 0
            and "could not connect to display" in (r.stderr or "").lower()
        ):
            r = run_smoke(exe, env, 45)
        return r

    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
        futs = [ex.submit(_run_one) for _ in range(workers)]
        results = [f.result() for f in futs]

    failures = [(i, r.returncode, r.stderr.strip()) for i, r in enumerate(results) if r.returncode != 0]
    if failures:
        return False, f"{len(failures)}/{workers} concurrent startups failed: {failures[0]}"
    leftover_tmps = [str(p.name) for p in cache.rglob("*.tmp")]
    if leftover_tmps:
        return False, f"leftover temp file(s) after concurrent startup: {leftover_tmps}"
    return True, f"{workers}/{workers} concurrent cold-starts succeeded"


def test_e4_unicode_and_modes(exe: str, work: Path) -> tuple[bool, str]:
    ucache = work / "e4_\u6d4b\u8bd5 \u7f13\u5b58"
    ucache.mkdir(parents=True, exist_ok=True)
    env = {"LAZCPP_EMBED_CACHE_DIR": str(ucache)}
    if sys.platform.startswith("linux"):
        env["LAZCPP_EMBED_MODE"] = "disk"
    r_disk = run_smoke(exe, env)
    if r_disk.returncode != 0:
        return False, f"unicode disk cache failed rc={r_disk.returncode} stderr={r_disk.stderr.strip()}"

    if sys.platform.startswith("linux"):
        mem_cache = work / "e4_memfd_must_stay_empty"
        mem_cache.mkdir(parents=True, exist_ok=True)
        r_mem = run_smoke(exe, {"LAZCPP_EMBED_MODE": "memfd", "LAZCPP_EMBED_CACHE_DIR": str(mem_cache)})
        if r_mem.returncode != 0:
            return False, f"linux memfd mode failed rc={r_mem.returncode} stderr={r_mem.stderr.strip()}"
        if any(mem_cache.rglob("*")):
            return False, f"linux memfd mode unexpectedly fell back to disk under {mem_cache}"
        return True, "unicode disk cache + linux memfd (verified zero disk writes) both passed"
    return True, "unicode/CJK cache path passed"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True, help="Path to embedded-mode lab_bundle_smoke executable")
    args = ap.parse_args()

    exe = os.path.abspath(args.exe)
    if not os.path.isfile(exe):
        print(f"FAIL: executable not found: {exe}", file=sys.stderr)
        return 2

    work = Path(tempfile.mkdtemp(prefix="lazcpp_emb_stress_"))
    tests = [
        ("embedded/E1_unwritable_fallback", test_e1_unwritable_fallback),
        ("embedded/E2_corrupt_cache_self_heal", test_e2_corrupt_cache_self_heal),
        ("embedded/E3_concurrent_cold_start", test_e3_concurrent_cold_start),
        ("embedded/E4_unicode_and_modes", test_e4_unicode_and_modes),
    ]
    failed = 0
    try:
        for name, fn in tests:
            try:
                ok, msg = fn(exe, work)
            except Exception as ex:
                ok, msg = False, f"exception: {ex}"
            tag = "PASS " if ok else "FAIL "
            print(f"[{tag}] {name} | {msg}", flush=True)
            if not ok:
                failed += 1
    finally:
        # Clear read-only attributes if any before cleanup
        def _on_rm_err(func, path, _exc):
            try:
                os.chmod(path, stat.S_IWRITE | stat.S_IREAD)
                func(path)
            except Exception:
                pass
        if sys.version_info >= (3, 12):
            shutil.rmtree(work, onexc=_on_rm_err)
        else:
            shutil.rmtree(work, onerror=_on_rm_err)

    print(f"=== Embedded Stress Summary: {len(tests) - failed} passed, {failed} failed ===")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
