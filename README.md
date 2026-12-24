# lazcpp-lab

[![Conformance CI](https://github.com/pivcc/lazcpp-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/pivcc/lazcpp-lab/actions/workflows/ci.yml)
[![Upstream Lazarus main](https://github.com/pivcc/lazcpp-lab/actions/workflows/upstream-verify-main.yml/badge.svg)](https://github.com/pivcc/lazcpp-lab/actions/workflows/upstream-verify-main.yml)
[![Upstream FPC GIF](https://github.com/pivcc/lazcpp-lab/actions/workflows/upstream-verify-fpc.yml/badge.svg)](https://github.com/pivcc/lazcpp-lab/actions/workflows/upstream-verify-fpc.yml)

Cross-platform conformance, fuzzing, sanitizer, and visual regression harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not an end-user library; this repository continuously torture-tests `lazcpp` releases across Windows (`x64` / `x86` / MinGW-w64), Linux (`x64` / `arm64`, Qt6 / Qt5 / GTK3 / GTK2, headless Wayland, openEuler 24.03), and macOS (`arm64` / `x64`, Cocoa), including ASan / UBSan / TSan / `libFuzzer`, ABI v1 backward compatibility (4 platforms), static/embedded/import/dynamic link modes, and 140/140 C API runtime coverage.

- Latest target: [`lazcpp v1.6.2`](https://github.com/pivcc/lazcpp/releases/tag/v1.6.2) (Release CI [`51507071427`](https://github.com/pivcc/lazcpp/actions/runs/51507071427), 12/12 green, 1 skipped, 22 assets) · Conformance CI [`51512837971`](https://github.com/pivcc/lazcpp-lab/actions/runs/51512837971) (`v1.6.2`, green) · Previous `deep` Run [`50965223119`](https://github.com/pivcc/lazcpp-lab/actions/runs/50965223119) (`v1.5.4`, **32/32 green**)

## Defects Found

This harness tracks **33 `LAB-*` items** (**31 fixed and closed**, `1` closed false positive `LAB-14`, `1` open: `LAB-27`) and **21 upstream issues filed** (**13 merged/applied**, `1` Lazarus MR pending, `7` FPC issues open), plus **4 newly verified unfiled `lazcpp-lab` FPC `fcl-image` findings** caught by [`fuzz_fcl_image_criot.lpr`](src/fpc_criot/fuzz_fcl_image_criot.lpr) / Valgrind Memcheck ([`51536273529`](https://github.com/pivcc/lazcpp-lab/actions/runs/51536273529)). See [FINDINGS.md](FINDINGS.md) for the complete ledger and honest sanitizer/validation boundaries (`TSan` removes `scripts/tsan.supp` in `v1.5.0` while keeping `ignore_noninstrumented_modules=1` for FPC `.so`; ASan runs with `detect_leaks=0`; Linux Qt5 `libFuzzer` and `deep-linux-torture` ASan/UBSan set `new_delete_type_mismatch=0`).

### Upstream Lazarus / FPC Findings (verified on official `main` CI where applicable)

All pure-Pascal Lazarus `main` checks below were executed on **`db2e922cf2dfc122eb20e77c06324d0dca64cec0`** (FPC `3.2.2`, zero `lazcpp` dependency) in [Run `50770030954`](https://github.com/pivcc/lazcpp-lab/actions/runs/50770030954); pure-FPC `TFPReaderGif` checks ran against FPC `3.2.2` and `2f94bf26` (identical LZW block to FPC `main` `534b9904`) in [Run `50799974387`](https://github.com/pivcc/lazcpp-lab/actions/runs/50799974387) (sources in [upstream-repros/](upstream-repros/README.md)):

| Ref | Upstream Issue / MR | Standalone CI Result | Area |
|---|---|---|---|
| `LAB-21` | [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) (closed) / [MR `!880`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/880) (**merged**, `db2e922c`) | **Confirmed & merged** ([`50645976141`](https://github.com/pivcc/lazcpp-lab/actions/runs/50645976141) / [`50732300960`](https://github.com/pivcc/lazcpp-lab/actions/runs/50732300960)) | Cocoa `TASyncLCLControlAdjustSizer.doAdjustSize` use-after-free |
| `LAB-18` | [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) (**applied & backported to `fixes_5`**, `a0e59473` / `8c94234e`) | **Reproduced on `main` & patch verified in full IDE** (`end_in_list` hang; `bigide` GTK2 `Ctrl+V` 100% CPU → clean `EParserError`, [`50770030954`](https://github.com/pivcc/lazcpp-lab/actions/runs/50770030954)) | `LRSObjectTextToBinary` infinite loop on `END` inside `(` ... `)` list |
| `LAB-24` (BMP) | [lazarus#42823](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42823) (**applied to `main`**, `19e6ac1f`) | **Reproduced on `main` & patch applied** (`clrused=99999`, `BI_BITFIELDS` `$FFFFFFFF` mask hang) | `TLazReaderDIB` `biClrUsed` `Word` truncation, unchecked `Read`, and full-width mask hang; guarded in `lazcpp v1.5.0` / `v1.5.6` |
| `LAB-30` (GIF) | [fpc#42244](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42244) (**fixed** in [`72905f10`](https://gitlab.com/freepascal.org/fpc/source/-/commit/72905f102950215681b5dd634e2a81d321a6b160), `3.3.1`) | **Heap corruption on `3.2.2` & `2f94bf26`** ([`50799974387`](https://github.com/pivcc/lazcpp-lab/actions/runs/50799974387)); fixed upstream 62 min after report | `TFPReaderGif` uninitialized `Prefix`/`Suffix` + `FScanLine` overflow; guarded in `lazcpp v1.5.2` |
| `LAB-32` (`TLabel`) | [lazarus#42825](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42825) (**fixed** in `e136c513` & `fixes_5` `9e3d76f7`) | **`EDivByZero` / `RAISEGDBEXCEPTION` on Qt5 & GTK2** ([`50825097297`](https://github.com/pivcc/lazcpp-lab/actions/runs/50825097297)); 2-line clamp survives (`W=10000 H=82`) | `TCustomLabel.CalculateSize` does not clamp `DrawText` output before `TControl.DoSetBounds` `>100000` `RaiseGDBException`; guarded in `lazcpp v1.5.3` |
| `qtthemes` mismatch | [lazarus#42826](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42826) / [MR `!881`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/881) (**merged**, `520c44ad`; `fixes_5` `fd679a9e`, `fixes_4` `efd3c824`) | **Valgrind `Mismatched new/delete size value: 64`** on `main` `7a13aa18` ([`50838298063`](https://github.com/pivcc/lazcpp-lab/actions/runs/50838298063)); 1-line fix `AFTER_MISMATCH_COUNT=0` | Follow-up to `#41627`: `qt5/qtthemes.pas:333,370` & `qt6/qtthemes.pas:337,374` destroy `QStyleOptionComplex` with `QStyleOption_Destroy` |
| `LAB-33` (BMP RLE) | [lazarus#42827](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42827) (closed) / [MR `!882`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/882) (**merged**, `6f1135a0`) | **4× `SIGSEGV (RC=139)`, 3× `HANG (RC=124)`** on 64–76B BMPs ([`50960097880`](https://github.com/pivcc/lazcpp-lab/actions/runs/50960097880)); 11/11 `AFTER` clean (`-gh -Criot`) | `TLazReaderDIB` `DoRLE4`/`DoRLE8` heap buffer overflow & unchecked `Read`; guarded in `lazcpp v1.5.4` |
| `ReadDelphiData` | [lazarus#42829](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42829) (**applied to `main`**, `66ef3781`) | **Stack buffer overflow** (`gdb` `0x4141414141414141` + Form Designer `Ctrl+V` crash); patch applied upstream | `TTreeNode.ReadDelphiData` unbounded `Stream.ReadBuffer` |
| `TLazReaderIcnsPart` | [lazarus#42830](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42830) (**applied to `main`**, `e9c0c96b`) | **Heap OOB / negative `FDataSize`** (Form Designer recursive AV); 11/11 `AFTER` clean | `TLazReaderIcnsPart` / `TIcnsIcon` bounds & `try..finally` |
| `ImageList.ReadData` | [lazarus#42832](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42832) (**applied to `main`**, `713623d1`) | **`i386-win32` heap overwrite (`0x42424242`)** + nil deref + div-by-zero + `1,021×` zlib; 13/13 `AFTER` clean | `TCustomImageListResolution.ReadData` (`SIG_LAZ2`/`3`/`4`, `SIG_D3`) & FPC `dynarr.inc:185` |
| FPC `fpreadpng.pp` | [fpc#42249](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42249) (closed) / [MR `!2006`](https://gitlab.com/freepascal.org/fpc/source/-/merge_requests/2006) (**merged**, `0b73ae75`) | **OOB read / `EAccessViolation` & uninit `ChunkHeader`** ([`51104246582`](https://github.com/pivcc/lazcpp-lab/actions/runs/51104246582)) | `Decode` scanline overflow & unchecked `ReadChunk` reads |
| FPC `fpreadgif.pas` | [fpc#42250](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42250) (closed) / [MR `!2007`](https://gitlab.com/freepascal.org/fpc/source/-/merge_requests/2007) (**merged**, `cd8bf5a8`) | **Short-read hang (`RC=124`) & silent truncation** ([`51104246582`](https://github.com/pivcc/lazcpp-lab/actions/runs/51104246582)) | Unchecked `Stream.Read` calls in `fpreadgif.pas` |
| `GraphType` overflow | [lazarus#42836](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42836) (closed) / [MR `!885`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/885) (**merged**) | **`i386` `DataSize=4` / `x86_64` `DataSize=0`** ([`51104246719`](https://github.com/pivcc/lazcpp-lab/actions/runs/51104246719)) | `GetBitsPerLine` & `TRawImage.CreateData` integer overflow |
| `TCustomIcon.ReadStream` | [lazarus#42837](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42837) / [MR `!886`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/886) (open, awaiting `@JuhaManninen` review) | **Unchecked `Read` & missing bounds** ([`51104246719`](https://github.com/pivcc/lazcpp-lab/actions/runs/51104246719)) | Mis-routes truncated/corrupt ICOs to `TLazReaderIconDIB` |
| FPC `fpreadpng.pp` | [fpc#42264](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42264) (open) | **UAF / double-free (`RC=204`) & 2.13 GB OOM** on `main` `5ea298ec` ([`51504856140`](https://github.com/pivcc/lazcpp-lab/actions/runs/51504856140)) | `ReadChunk` frees `data` before `GetMem` & skips stream length check (`fuzz_fcl_image_criot.lpr`) |
| FPC `fpreadbmp.pp` | [fpc#42265](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42265) (open) | **`9 × 2,048 B` leak (`763,904 B` in 1.5k fuzz)** on `main` `5ea298ec` ([`51504856140`](https://github.com/pivcc/lazcpp-lab/actions/runs/51504856140)) | `SetupRead` omits `FreeBufs` when reader is reused after failed read (`fuzz_fcl_image_criot.lpr`) |
| FPC `fpreadtiff.pas` | [fpc#42266](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42266) (open) | **`Runtime error 204` / `EAccessViolation` / `SIGABRT`** on `main` `5ea298ec` ([`51527656171`](https://github.com/pivcc/lazcpp-lab/actions/runs/51527656171)) | `PaletteValues` not initialized before `try..finally` in `LoadImageFromStream` |
| FPC `fpreadtiff.pas` | [fpc#42267](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42267) (open) | **176 B → 65,534 B uninit heap string** on `main` `5ea298ec` ([`51527656171`](https://github.com/pivcc/lazcpp-lab/actions/runs/51527656171)) | `ReadEntryString` omits stream-length & `s.Read` checks |
| FPC `fpreadpcx.pas` | [fpc#42268](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42268) (open) | **`EAccessViolation` / `nonzero_row0=2896`** on `main` `5ea298ec` ([`51527656171`](https://github.com/pivcc/lazcpp-lab/actions/runs/51527656171)) | `AnalyzeHeader` omits `BytesPerLine` vs `Width` check (heap OOB read) |
| FPC `fpreadtiff.pas` | [fpc#42269](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42269) (open) | **`ERangeError` (`2 * $8000000000000003 = 6`)** on `main` `5ea298ec` ([`51527656171`](https://github.com/pivcc/lazcpp-lab/actions/runs/51527656171)) | `ReadValues` 64-bit `EntryCount * ElemSize` wrap & unchecked `s.Read` |
| FPC `fpreadpsd.pas` | [fpc#42270](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42270) (open) | **81 B → 1.477 GB alloc (~762 ms / 17 s Valgrind)** on `main` `5ea298ec` ([`51527656171`](https://github.com/pivcc/lazcpp-lab/actions/runs/51527656171), [`51526864489`](https://github.com/pivcc/lazcpp-lab/actions/runs/51526864489)) | `AnalyzeHeader` allocates `FScanLine` before compression & stream-size checks |
| FPC `fpreadtga.pp` | Verified unfiled | **Valgrind `Invalid read of size 1`** (`0`/`1 B` past 16 B block, [`51536273529`](https://github.com/pivcc/lazcpp-lab/actions/runs/51536273529)) | 8bpp `TARGA_TRUECOLOR_IMAGE` allocates 1 B/px and reads 2 B/px |
| FPC `fpreadtiff.pas` | Verified unfiled | **`EInvalidOp` at `iter=32`** (`5ea298ec`, [`51536273529`](https://github.com/pivcc/lazcpp-lab/actions/runs/51536273529)) | `IEEEFloat + Palette + 32bpp` wraps `1 shl 32` past palette check |
| FPC `fpreadtiff.pas` | Verified unfiled | **48 unfreed blocks (1,536 B)** in 3k fuzz post-`#42266` (`LoadImageFromStream:2219`) | `DecompressLZW` omits freeing `NewBuffer` on exception |
| FPC `fpreadpsd.pas` | Verified unfiled | **Valgrind `Invalid read of size 16`** (`17 B` inside 32 B block, [`51536273529`](https://github.com/pivcc/lazcpp-lab/actions/runs/51536273529)) | `ReadResourceBlocks` assigns single-char `curBlock^.Name` to `ShortString` (`IndexByte` OOB) & uninit `curBlockData` on non-`8BIM` |
| `LAB-27` | Unfixed on `main` (`Free` vs `ReleaseComponent` caveat) | **`Free` crashes (`SIGSEGV` at `qtwidgets.pas:10372 → 10364 → 10328`); `ReleaseComponent` survives** ([`50770030954`](https://github.com/pivcc/lazcpp-lab/actions/runs/50770030954)) | `TQtLineEdit.setText` calls `SetSelection(0, 0)` after `OnChange` |
| `LAB-28` | Fixed/rewritten in FPC `main`; guarded in `lazcpp v1.5.1` | **Standalone pure-FPC `3.2.2` `SIGSEGV` (`RC=139`)**; FPC `main` rewritten | FPC `3.2.2` `TFPReaderPNM.ReadInteger` stack overflow (`fpreadpnm.pp`) |
| `LAB-12` | Follow-up to `#39353` (`qtwscomctrls.pp:863` still `csDesigning`-gated) | **Survived** in standalone Qt5 repro on 4.4 & `main` ([`50770030954`](https://github.com/pivcc/lazcpp-lab/actions/runs/50770030954)) | Needs exact Qt/Lazarus 2.2–3.0 or `QHeaderView` trigger before filing |

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release

# Full suite
./build/lazcpp_lab --cycles 20 --artifacts build/out

# Single suite / comma-separated filter list
./build/lazcpp_lab --list
./build/lazcpp_lab --filter "graphics/*,lfm/*" --cycles 5 --artifacts build/out

# Cross-platform orchestrator (probes P1-P4 + compat BC1-BC4 + optional main/ctypes/embedded)
python3 scripts/run-lab.py --bin-dir build --link-mode import --skip-main \
  --report-json build/out/probes_report.json --junit build/out/probes_junit.xml
```

`lab_extreme_chaos` builds by default alongside the main suites; `libFuzzer` targets (`fuzz_lfm_load`, `fuzz_image_codecs`, `fuzz_rtti_props`) require Clang with `-DLAZCPP_LAB_ENABLE_LIBFUZZER=ON` and are seeded via `scripts/seed_fuzz_corpora.py`. See [CONTRIBUTING.md](CONTRIBUTING.md) for test registration and upstream-repro guidelines.

## License

MIT *(covers this test harness and scripts only; downloaded `lazcpp`, FPC, LCL, Qt, and GTK binaries remain under their respective upstream licenses).*
