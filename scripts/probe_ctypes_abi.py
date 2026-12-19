#!/usr/bin/env python3
"""
BC3 Cross-language C ABI probe: loads lazcpp shared library directly via Python ctypes
(WinDLL on Windows to enforce __stdcall stack balance; CDLL on Linux/macOS) and verifies
struct layout, RTTI property roundtrip, and JSON export without any C++ wrapper.
"""

from __future__ import annotations

import argparse
import ctypes
import json
import os
import struct
import sys


def detect_lib_bits(path: str) -> int | None:
    try:
        with open(path, "rb") as f:
            hdr = f.read(64)
        if len(hdr) >= 64 and hdr[:2] == b"MZ":
            pe_off = struct.unpack_from("<I", hdr, 60)[0]
            with open(path, "rb") as f:
                f.seek(pe_off)
                pe = f.read(6)
            if len(pe) == 6 and pe[:4] == b"PE\x00\x00":
                mach = struct.unpack_from("<H", pe, 4)[0]
                if mach == 0x8664 or mach == 0xAA64:
                    return 64
                if mach == 0x014C:
                    return 32
        elif len(hdr) >= 5 and hdr[:4] == b"\x7fELF":
            return 64 if hdr[4] == 2 else 32
        elif len(hdr) >= 4:
            magic = struct.unpack_from("<I", hdr, 0)[0]
            if magic in (0xFEEDFACF, 0xCFFAEDFE):
                return 64
            if magic in (0xFEEDFACE, 0xCEFAEDFE):
                return 32
    except Exception:
        pass
    return None


class LazAbiInfo(ctypes.Structure):
    _pack_ = 1
    _fields_ = [
        ("struct_size", ctypes.c_uint32),
        ("abi_version", ctypes.c_uint32),
        ("pointer_size", ctypes.c_uint32),
        ("flags", ctypes.c_uint32),
        ("version_str", ctypes.c_char_p),
    ]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dll", required=True, help="Path to lazcpp.dll / liblazcpp.so / liblazcpp.dylib")
    args = ap.parse_args()

    if not os.path.isfile(args.dll):
        print(f"FAIL: shared library not found: {args.dll}", file=sys.stderr)
        return 2

    py_bits = struct.calcsize("P") * 8
    lib_bits = detect_lib_bits(args.dll)
    if lib_bits is not None and lib_bits != py_bits:
        print(f"XFAIL: probe_ctypes_abi -> host Python is {py_bits}-bit but library is {lib_bits}-bit ({args.dll})")
        return 3

    if sys.platform == "win32":
        # WinDLL enforces __stdcall; stack imbalance on x86 raises ValueError immediately
        lib = ctypes.WinDLL(args.dll)
    else:
        lib = ctypes.CDLL(args.dll)

    lib.laz_abi_version.argtypes = []
    lib.laz_abi_version.restype = ctypes.c_uint32
    lib.laz_get_abi_info.argtypes = []
    lib.laz_get_abi_info.restype = ctypes.POINTER(LazAbiInfo)
    lib.laz_app_init.argtypes = []
    lib.laz_app_init.restype = None
    lib.laz_create.argtypes = [ctypes.c_char_p, ctypes.c_void_p]
    lib.laz_create.restype = ctypes.c_void_p
    lib.laz_free.argtypes = [ctypes.c_void_p]
    lib.laz_free.restype = None
    lib.laz_prop_set_str.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p]
    lib.laz_prop_set_str.restype = ctypes.c_int32
    lib.laz_prop_get_str.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
    lib.laz_prop_get_str.restype = ctypes.c_char_p
    lib.laz_prop_set_int.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int64]
    lib.laz_prop_set_int.restype = ctypes.c_int32
    lib.laz_prop_get_int.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.POINTER(ctypes.c_int64)]
    lib.laz_prop_get_int.restype = ctypes.c_int32
    lib.laz_export_rtti_json.argtypes = []
    lib.laz_export_rtti_json.restype = ctypes.c_char_p

    ver = lib.laz_abi_version()
    if ver != 1:
        print(f"FAIL: unexpected ABI version {ver}", file=sys.stderr)
        return 1

    info_ptr = lib.laz_get_abi_info()
    if not info_ptr:
        print("FAIL: laz_get_abi_info returned NULL", file=sys.stderr)
        return 1
    info = info_ptr.contents
    ptr_sz = ctypes.sizeof(ctypes.c_void_p)
    if info.struct_size != ctypes.sizeof(LazAbiInfo) or info.pointer_size != ptr_sz:
        print(
            f"FAIL: LazAbiInfo mismatch struct_size={info.struct_size} (expect {ctypes.sizeof(LazAbiInfo)}), "
            f"ptr={info.pointer_size} (expect {ptr_sz})",
            file=sys.stderr,
        )
        return 1

    lib.laz_app_init()
    form = lib.laz_create(b"TForm", None)
    if not form:
        print("FAIL: laz_create(TForm) returned NULL", file=sys.stderr)
        return 1

    try:
        rc = lib.laz_prop_set_str(form, b"Caption", "Python ctypes \u4e2d\u6587".encode("utf-8"))
        if rc != 0:
            print(f"FAIL: laz_prop_set_str rc={rc}", file=sys.stderr)
            return 1
        raw_cap = lib.laz_prop_get_str(form, b"Caption")
        got = raw_cap.decode("utf-8") if raw_cap else ""
        if got != "Python ctypes \u4e2d\u6587":
            print(f"FAIL: Caption roundtrip mismatch: {got!r}", file=sys.stderr)
            return 1

        rc = lib.laz_prop_set_int(form, b"Tag", 987654321)
        out_tag = ctypes.c_int64(0)
        rc2 = lib.laz_prop_get_int(form, b"Tag", ctypes.byref(out_tag))
        if rc != 0 or rc2 != 0 or out_tag.value != 987654321:
            print(f"FAIL: Tag roundtrip rc={rc}/{rc2} val={out_tag.value}", file=sys.stderr)
            return 1

        raw_json = lib.laz_export_rtti_json()
        if not raw_json:
            print("FAIL: laz_export_rtti_json returned NULL", file=sys.stderr)
            return 1
        meta = json.loads(raw_json.decode("utf-8"))
        cls_cnt = int(meta.get("class_count", 0))
        if cls_cnt < 20:
            print(f"FAIL: RTTI JSON class_count too low: {cls_cnt}", file=sys.stderr)
            return 1
    finally:
        lib.laz_free(form)
        if sys.platform != "win32":
            lib.laz_prop_set_str(None, b"__laz_teardown", b"1")

    ver_str = info.version_str.decode("utf-8", errors="replace") if info.version_str else ""
    print(f"PASS: probe_ctypes_abi ({ver_str}, ptr_size={ptr_sz}, classes={cls_cnt})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
