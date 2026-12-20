# lazcpp-lab

Cross-platform conformance, fuzzing, sanitizer, and visual regression harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not an end-user library; this repository continuously torture-tests `lazcpp` releases across Windows (`x64` / `x86` / MinGW-w64), Linux (`x64` / `arm64`, Qt6 / Qt5 / GTK3 / GTK2, headless Wayland, openEuler 24.03), and macOS (`arm64` / `x64`, Cocoa), including ASan / UBSan / TSan / `libFuzzer`, ABI v1 backward compatibility (4 platforms), static/embedded/import/dynamic link modes, and 140/140 C API runtime coverage.

- Latest verified run: [`lazcpp v1.4.2`](https://github.com/pivcc/lazcpp/releases/tag/v1.4.2) — **32/32 CI jobs passing** ([Run `50605025768`](https://github.com/pivcc/lazcpp-lab/actions/runs/50605025768))

## Defects Found

This harness has uncovered and locked regression tests for **20 real defects** (`1` false positive closed, `0` open), including confirmed bugs in upstream Lazarus 4.4 / 4.8 / `main`. See [FINDINGS.md](FINDINGS.md) for the complete ledger.

Confirmed upstream Lazarus bugs (reproducible without `lazcpp`):

| Ref | Upstream Issue | Area |
|---|---|---|
| `LAB-21` | [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) | Cocoa `TASyncLCLControlAdjustSizer.doAdjustSize` use-after-free (`cocoawsscrollers.pas` / `cocoawsscrolling.pas`) |
| `LAB-18` | [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) | `LRSObjectTextToBinary` two infinite loops on malformed LFM text (`lresources.pp` / `projresconvert.pas`) |
| `LAB-12` | Follow-up to `#39353` | Qt5/Qt6 runtime `TCustomListView.ViewStyle` switch crash (`qtwscomctrls.pp`) |
| GTK3 `SpinEdit` | Pending `main` re-test | `TGtk3SpinEdit.CreateWidget` casts `TCustomFloatSpinEdit` to `TCustomSpinEdit` (`gtk3widgets.pas`) |

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release
./build/lazcpp_lab --cycles 20 --artifacts build/out
```

## License

MIT
