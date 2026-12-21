# lazcpp-lab

Cross-platform conformance, fuzzing, sanitizer, and visual regression harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not an end-user library; this repository continuously torture-tests `lazcpp` releases across Windows (`x64` / `x86` / MinGW-w64), Linux (`x64` / `arm64`, Qt6 / Qt5 / GTK3 / GTK2, headless Wayland, openEuler 24.03), and macOS (`arm64` / `x64`, Cocoa), including ASan / UBSan / TSan / `libFuzzer`, ABI v1 backward compatibility (4 platforms), static/embedded/import/dynamic link modes, and 140/140 C API runtime coverage.

- Latest verified target: [`lazcpp v1.5.0`](https://github.com/pivcc/lazcpp/releases/tag/v1.5.0) — `deep` Runs [`50761187194`](https://github.com/pivcc/lazcpp-lab/actions/runs/50761187194) (**31/32 passing**) & [`50763224882`](https://github.com/pivcc/lazcpp-lab/actions/runs/50763224882) (**29/32 passing**; `Linux TSan` passes without `scripts/tsan.supp`; experimental `lab_extreme_chaos` & `fuzz_image_codecs` surfaced open upstream findings `LAB-27` & `LAB-28`)

## Defects Found

This harness tracks **28 items** (**24 fixed and closed**, `1` closed false positive `LAB-14`, `3` open: `LAB-22`, `LAB-27`, `LAB-28`), including confirmed bugs in upstream Lazarus 4.4 / 4.8 / `main` and FPC `3.2.2`. See [FINDINGS.md](FINDINGS.md) for the complete ledger and honest sanitizer/validation boundaries (`TSan` removes `scripts/tsan.supp` in `v1.5.0` while keeping `ignore_noninstrumented_modules=1` for FPC `.so`; ASan runs with `detect_leaks=0`; Linux Qt5 `libFuzzer` and `deep-linux-torture` ASan/UBSan set `new_delete_type_mismatch=0`).

Confirmed upstream Lazarus bugs (reproducible without `lazcpp`, see [upstream-repros/](upstream-repros/README.md)):

| Ref | Upstream Issue / MR | Area |
|---|---|---|
| `LAB-21` | [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) / [MR `!880`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/880) | Cocoa `TASyncLCLControlAdjustSizer.doAdjustSize` use-after-free (`cocoawsscrollers.pas` / `cocoawsscrolling.pas`) |
| `LAB-18` | [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) | `LRSObjectTextToBinary` two infinite loops on malformed LFM text (`lresources.pp` / `projresconvert.pas`) |
| `LAB-12` | Follow-up to `#39353` (unfixed on `main`) | Qt5/Qt6 runtime `TCustomListView.ViewStyle` switch crash (`qtwscomctrls.pp`) |
| `LAB-24` (BMP) | Unfixed on `main` (not yet filed) | `TLazReaderDIB` `INT32_MIN` height / `biClrUsed` truncation (`intfgraphics.pas`); guarded in `lazcpp v1.5.0` |
| `LAB-27` | Unfixed on `main` (needs `ReleaseComponent` check) | `TQtLineEdit.setText` UAF (`qtwidgets.pas`) caught by `lab_extreme_chaos` `H5` |
| `LAB-28` | Fixed/rewritten in FPC `main` | FPC `3.2.2` `TFPReaderPNM.ReadInteger` stack overflow caught by `fuzz_image_codecs` |

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release
./build/lazcpp_lab --cycles 20 --artifacts build/out
```

Extreme chaos & `libFuzzer` targets (`lab_extreme_chaos`, `fuzz_image_codecs`, `fuzz_rtti_props`) are built with `-DLAZCPP_LAB_ENABLE_LIBFUZZER=ON` (Clang) and seeded via `scripts/seed_fuzz_corpora.py`.

## License

MIT
