# Upstream Reproducers

Standalone, pure-Pascal minimal reproducers for verified upstream Lazarus / FPC bugs discovered by `lazcpp-lab`.

## Permanent Historical Branches (frozen, externally linked)

- [`repro/lazarus-42819`](https://github.com/pivcc/lazcpp-lab/tree/repro/lazarus-42819) — BEFORE-fix crash evidence for [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) ([Run `50645976141`](https://github.com/pivcc/lazcpp-lab/actions/runs/50645976141))
- [`verify/lazarus-42819-fix`](https://github.com/pivcc/lazcpp-lab/tree/verify/lazarus-42819-fix) — BEFORE+AFTER verification for [MR `!880`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/880) ([Run `50732300960`](https://github.com/pivcc/lazcpp-lab/actions/runs/50732300960))

## Current Reproducers under `upstream-repros/`

- `lazarus-42820/repro_42820.lpr` — [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) (`LRSObjectTextToBinary`, [`upstream-verify-main.yml`](../.github/workflows/upstream-verify-main.yml))
- `lazarus-bmp-dib/repro_bmp_dib.lpr` — [lazarus#42823](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42823) (`TLazReaderDIB`, [`upstream-verify-main.yml`](../.github/workflows/upstream-verify-main.yml))
- `lazarus-qt-checks/repro_qt_checks.lpr` — Qt5 `TListView.ViewStyle` (`LAB-12`) & `TQtLineEdit.setText` UAF (`LAB-27`) ([`upstream-verify-main.yml`](../.github/workflows/upstream-verify-main.yml))
- `fpc-gif-lzw/repro_gif_lzw.lpr` — [fpc#42244](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42244) (**fixed** in [`72905f10`](https://gitlab.com/freepascal.org/fpc/source/-/commit/72905f102950215681b5dd634e2a81d321a6b160)) pure-FPC `TFPReaderGif` 57B LZW heap corruption & 24B/34B `SkipBlock` hangs ([`upstream-verify-fpc.yml`](../.github/workflows/upstream-verify-fpc.yml), [Run `50799974387`](https://github.com/pivcc/lazcpp-lab/actions/runs/50799974387))
- `lazarus-label-bounds/repro_label_bounds.lpr` — [lazarus#42825](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42825) (**fixed** in `e136c513` & `fixes_5` `9e3d76f7`) `TLabel.AutoSize` → `TControl.DoSetBounds` `EDivByZero` / `RAISEGDBEXCEPTION` on Qt5 & GTK2 ([`upstream-verify-label-bounds.yml`](../.github/workflows/upstream-verify-label-bounds.yml), [Run `50825097297`](https://github.com/pivcc/lazcpp-lab/actions/runs/50825097297))
- `lazarus-qtthemes-mismatch/repro_qtthemes.lpr` — [lazarus#42826](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42826) / [MR `!881`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/881) (**merged** into `main` `520c44ad`, `fixes_5` `fd679a9e`, `fixes_4` `efd3c824`; follow-up to `#41627`) Qt5/Qt6 `QStyleOptionComplex` / `QStyleOption_Destroy` Valgrind size mismatch ([`upstream-verify-qtthemes.yml`](../.github/workflows/upstream-verify-qtthemes.yml), [Run `50838298063`](https://github.com/pivcc/lazcpp-lab/actions/runs/50838298063))
- `lazarus-bmp-rle/repro_bmp_rle.lpr` — [lazarus#42827](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42827) / [MR `!882`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/merge_requests/882) `TLazReaderDIB` `DoRLE4`/`DoRLE8` heap buffer overflow & unchecked `Read` infinite loops on 64–76B BMPs ([`upstream-verify-bmp-rle.yml`](../.github/workflows/upstream-verify-bmp-rle.yml), [Run `50960097880`](https://github.com/pivcc/lazcpp-lab/actions/runs/50960097880))
- `lazarus-xpm-bounds/repro_xpm_bounds.lpr` — [lazarus#42842](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42842) (`TLazReaderXPM`, `lcl/intfgraphics.pas`) unvalidated `FCharsPerPixel` (`EAccessViolation` / ~8 GB alloc stall / `ReadPos` wrap), `ReadNumber` 32-bit overflow (`ERangeError`), `FColorCount <= 0` nil deref (`EAccessViolation`), and duplicate palette key leak ([`upstream-verify-xpm-bounds.yml`](../.github/workflows/upstream-verify-xpm-bounds.yml), [Run `51552156469`](https://github.com/pivcc/lazcpp-lab/actions/runs/51552156469))
- `fpc-hdr-prealloc/repro_hdr_prealloc.lpr` — [fpc#42271](https://gitlab.com/freepascal.org/fpc/source/-/work_items/42271) (`TFPReaderHDR.InternalRead`, `packages/fcl-image/src/fpreadhdr.pas`) pre-allocates 512 MiB–3 GiB before checking remaining stream bytes for declared scanlines (60 B → 512 MiB / 182–288 ms, caught by `fuzz_fcl_image_criot.lpr` `HDR:ORACLE_SLOW`; [`upstream-verify-fpc-hdr-prealloc.yml`](../.github/workflows/upstream-verify-fpc-hdr-prealloc.yml), [Run `51555909399`](https://github.com/pivcc/lazcpp-lab/actions/runs/51555909399))

## Convention for New Upstream Repros

To avoid branch sprawl, new upstream reproducers live under `upstream-repros/<name>/`:

- Pure Pascal (`repro.lpr`), zero `lazcpp` dependency, reproducible against upstream `main`.
- Matching workflow lives at `.github/workflows/upstream-<name>.yml`, triggered on `paths: ['upstream-repros/<name>/**']` and `workflow_dispatch`.
- Each workflow verifies both `BEFORE` (reproduces crash/hang/ASan error) and `AFTER` (passes cleanly with minimal patch, 0 new warnings/hints) in a single CI run.
- Do **not** commit raw malformed binary image payloads (e.g., 70-byte OOM BMPs); generate them dynamically in code.
- Main `.github/workflows/ci.yml` sets `paths-ignore: ['upstream-repros/**']` on `push`/`pull_request` so repro-only commits do not re-run the full 32-job `lazcpp` conformance matrix.
