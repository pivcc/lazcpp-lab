# lazcpp-lab

Cross-platform conformance, fuzzing, sanitizer, and visual regression harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not an end-user library; this repository continuously torture-tests `lazcpp` releases across Windows (`x64` / `x86` / MinGW-w64), Linux (`x64` / `arm64`, Qt6 / Qt5 / GTK3 / GTK2, headless Wayland, openEuler 24.03), and macOS (`arm64` / `x64`, Cocoa), including ASan / UBSan / TSan / `libFuzzer`, ABI v1 backward compatibility (4 platforms), static/embedded/import/dynamic link modes, and 140/140 C API runtime coverage.

- Latest verified target: [`lazcpp v1.5.0`](https://github.com/pivcc/lazcpp/releases/tag/v1.5.0) — `deep` Runs [`50761187194`](https://github.com/pivcc/lazcpp-lab/actions/runs/50761187194) (**31/32**), [`50763224882`](https://github.com/pivcc/lazcpp-lab/actions/runs/50763224882) (**29/32**; `Linux TSan` passes without `scripts/tsan.supp`; `lab_extreme_chaos` & `fuzz_image_codecs` surfaced `LAB-27` & `LAB-28`), and [`50765692077`](https://github.com/pivcc/lazcpp-lab/actions/runs/50765692077) (**31/32**; `fuzz_rtti_props` surfaced a 6-byte crash `JVRQCUYw`, pending triage)

## Defects Found

This harness tracks **28 items** (**24 fixed and closed**, `1` closed false positive `LAB-14`, `3` open: `LAB-22`, `LAB-27`, `LAB-28`), including findings in upstream Lazarus 4.4 / 4.8 / `main` and FPC `3.2.2`. See [FINDINGS.md](FINDINGS.md) for the complete ledger and honest sanitizer/validation boundaries (`TSan` removes `scripts/tsan.supp` in `v1.5.0` while keeping `ignore_noninstrumented_modules=1` for FPC `.so`; ASan runs with `detect_leaks=0`; Linux Qt5 `libFuzzer` and `deep-linux-torture` ASan/UBSan set `new_delete_type_mismatch=0`).

### Upstream Lazarus / FPC Findings (distinguished by verification level)

**Standalone-verified without `lazcpp`:**

| Ref | Upstream Issue / MR | Verification Level | Area |
|---|---|---|---|
| `LAB-21` | [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) (closed) / [MR `!880`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/880) (**merged**, `db2e922c`) | Pure-Pascal Lazarus `main` CI ([`50645976141`](https://github.com/pivcc/lazcpp-lab/actions/runs/50645976141) / [`50732300960`](https://github.com/pivcc/lazcpp-lab/actions/runs/50732300960)) | Cocoa `TASyncLCLControlAdjustSizer.doAdjustSize` use-after-free (`cocoawsscrollers.pas` / `cocoawsscrolling.pas`) |
| `LAB-28` | Fixed/rewritten in FPC `main` | Standalone pure-FPC `3.2.2` `SIGSEGV` (`RC=139`); FPC `main` source verified rewritten | FPC `3.2.2` `TFPReaderPNM.ReadInteger` stack overflow (`fpreadpnm.pp`) |
| `LAB-18` | [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) | Pure-Pascal Lazarus 4.4 local repro; `main` source verified (`projresconvert.pas`), `main` CI pending | `LRSObjectTextToBinary` two infinite loops on malformed LFM text |

**Caught in `lazcpp-lab` & source-verified on Lazarus `main` (`0bc6d8ef`), standalone pure-Pascal repro pending (see [upstream-repros/](upstream-repros/README.md)):**

| Ref | Upstream Status | Area |
|---|---|---|
| `LAB-12` | Follow-up to `#39353` (unfixed on `main`) | Qt5/Qt6 runtime `TCustomListView.ViewStyle` switch crash (`qtwscomctrls.pp`) |
| `LAB-24` (BMP) | Unfixed on `main` (not yet filed) | `TLazReaderDIB` `INT32_MIN` height / `biClrUsed` truncation (`intfgraphics.pas`); guarded in `lazcpp v1.5.0` |
| `LAB-27` | Unfixed on `main` (needs `ReleaseComponent` check) | `TQtLineEdit.setText` UAF (`qtwidgets.pas`) caught by `lab_extreme_chaos` `H5` |

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release
./build/lazcpp_lab --cycles 20 --artifacts build/out
```

`lab_extreme_chaos` builds by default alongside the main suites; `libFuzzer` targets (`fuzz_lfm_load`, `fuzz_image_codecs`, `fuzz_rtti_props`) require Clang with `-DLAZCPP_LAB_ENABLE_LIBFUZZER=ON` and are seeded via `scripts/seed_fuzz_corpora.py`.

## License

MIT
