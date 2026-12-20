# Defect & Conformance Findings Ledger

Verified record of real defects uncovered by `lazcpp-lab` across Windows (`x64`/`x86`/MinGW-w64), Linux (`x64`/`arm64`, Qt6/Qt5/GTK3/GTK2, Wayland, openEuler 24.03), and macOS (`arm64`/`x64`, Cocoa).

- Latest baseline: [`lazcpp v1.4.2`](https://github.com/pivcc/lazcpp/releases/tag/v1.4.2) — **32/32 CI jobs passing** ([Run `50605025768`](https://github.com/pivcc/lazcpp-lab/actions/runs/50605025768))
- Summary: **21 tracked items** (`20` fixed and closed with regression coverage, `1` closed false positive, `0` open)

> Items in Section 1 were verified directly in official upstream Lazarus 4.4 / 4.8 / `main` source code and reproduce without `lazcpp`. Section 2 lists the full `LAB-*` history, clearly distinguishing upstream bugs, library/headless boundary behaviors, and `lazcpp` bridge/packaging fixes.

---

## 1. Confirmed Upstream Lazarus Bugs

| Ref | Upstream Location (verified) | Issue / Status | Summary | `lazcpp` Workaround & Regression Test |
|---|---|---|---|---|
| `LAB-21` | `lcl/interfaces/cocoa/cocoawsscrollers.pas:139-158` (4.4 / 4.8)<br>`lcl/interfaces/cocoa/cocoawsscrolling.pas:268-281` (`main`) | [lazarus#42819](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819) (reported) | Global singleton `TASyncLCLControlAdjustSizer` stores a raw `_control` pointer and queues `@doAdjustSize` against itself instead of the control. Freeing the control or parent form before `ProcessMessages` causes `EXC_BAD_ACCESS (pc=0x0)`. | Fixed in `v1.4.2` via [`scripts/fix-cocoa-wsscrollers.py`](https://github.com/pivcc/lazcpp/blob/v1.4.2/scripts/fix-cocoa-wsscrollers.py) (`FreeNotification` guard, `AppDoNotCallAsyncQueue` check, finalization cleanup).<br>Regression: [`SuiteHandleRecreate.cpp`](src/suites/SuiteHandleRecreate.cpp) (`lab21_async_scroll_adjust_destroy`) + `lab_chaos_fuzz --seed 7 --steps 200` on `macOS arm64 Clang ASan`. |
| `LAB-18` | `lcl/lresources.pp:2791, 2896-2897, 2980-2984, 3041-3045` (4.4 / 4.8)<br>`components/lazutils/projresconvert.pas:869, 976-977, 1058-1062, 1121-1125` (`main`) | [lazarus#42820](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820) (reported) | Two infinite loops in `LRSObjectTextToBinary` on malformed LFM text: `END` inside `(` ... `)` list and top-level `object end` both return without advancing the parser token. | Guarded in `v1.4.0` via `LazValidateLfmText` in [`src/laz_lfm.pas`](https://github.com/pivcc/lazcpp/blob/v1.4.2/src/laz_lfm.pas).<br>Regression: [`forms/MalformedSamples.hpp`](forms/MalformedSamples.hpp) + `libFuzzer` harness [`src/fuzz/fuzz_lfm_load.cpp`](src/fuzz/fuzz_lfm_load.cpp). |
| `LAB-12` | `lcl/interfaces/qt5/qtwscomctrls.pp:859-865, 2483-2505` (4.4 / `main`) | Follow-up to upstream `#39353` (not yet filed) | Upstream guard for `QHeaderView::sectionSize` NULL deref on `TCustomListView.ViewStyle` changes was restricted to `csDesigning in ALV.ComponentState`; runtime changes on allocated handles with columns still trigger `SIGSEGV` on Qt5/Qt6. | Workaround in `v1.3.0` (`DestroyHandle` → `SetOrdProp` → `HandleNeeded`) in [`src/laz_rtti.pas`](https://github.com/pivcc/lazcpp/blob/v1.4.2/src/laz_rtti.pas).<br>Regression: `handle_recreate/property_storm_and_fidelity`. |
| GTK3 `SpinEdit` | `lcl/interfaces/gtk3/gtk3wsfactory.pas:623` & `gtk3widgets.pas:3853-3864` (4.4 / `main`) | Not yet filed (needs `main` re-test of `LCLSpinEditNew`) | `TCustomFloatSpinEdit` is registered with `TGtk3WSCustomFloatSpinEdit`, whose `TGtk3SpinEdit.CreateWidget` casts `LCLObject` to `TCustomSpinEdit`; on Lazarus 4.x, `Increment < 1.0` leads to `Round(Increment) = 0` and a GTK3 segfault. | Clamped in [`src/laz_rtti.pas`](https://github.com/pivcc/lazcpp/blob/v1.4.2/src/laz_rtti.pas) for Lazarus `< 5` GTK3. |

---

## 2. Full `LAB-*` Ledger (21 Items)

| ID | Category | Platform / Backend | Detection Case | Resolution Summary | Status |
|---|---|---|---|---|---|
| `LAB-21` | Upstream Lazarus bug (UAF crash) | macOS `arm64`/`x64` Cocoa | `lab_chaos_fuzz --seed 7 --steps 200` (ASan) | `TASyncLCLControlAdjustSizer.doAdjustSize` dereferenced freed `_control`; fixed via `FreeNotification` watcher covering both dynamic and static archives ([`#42819`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42819)). | Closed (`v1.4.2`) |
| `LAB-20` | `lazcpp` build/link bug | Windows (`full -Static`) | `build.bat -Arch x64 -Preset full -Static` | Rewrote 5-part `_$dll$crc$<hash>$<fn>` COFF imports (`osprinters.o`) and parsed exact `-Fu` paths from `lazcpp.compiled` via `[xml]`. | Closed (`v1.4.1`) |
| `LAB-19` | `lazcpp` build script bug | Windows (`minimal -Static`) | `build.bat -Arch x64 -Preset minimal -Static` | Avoided passing empty `$pluginUnitPaths` array to `gen-static-lib.ps1` and removed hardcoded `'1.2.0'` package script fallbacks. | Closed (`v1.4.1`) |
| `LAB-18` | Upstream Lazarus bug (infinite loop) | All (repro on WSL2 Qt5) | `lab_chaos_fuzz --seed 7 --steps 0 --fuzz-iters 1000` | Added O(N) `LazValidateLfmText` precheck rejecting `END`/`.end` in `(` lists and invalid `object end` before `LRSObjectTextToBinary` ([`#42820`](https://gitlab.com/freepascal.org/lazarus/lazarus/-/work_items/42820)). | Closed (`v1.4.0`) |
| `LAB-17` | Headless/Wayland backend guard | Linux GTK3 (pure Wayland) | `abi/runtime_140_c_api_pos_and_neg_matrix` (Weston) | Added non-null display/seat guards for `laz_menu_popup`, `laz_tray_show_balloon`, and clipboard APIs on headless Weston without an active seat. | Closed (`v1.3.0`) |
| `LAB-16` | Non-bundle macOS guard | macOS 15 `arm64` | `state_edges/specialized_c_apis` | Guarded `UNUserNotificationCenter` behind `NSBundle.mainBundle.bundleIdentifier != nil` so bare CLI processes do not `SIGABRT`. | Closed (`v1.3.0`) |
| `LAB-15` | Library-mode Qt event loop leak | Linux Qt5 & Qt6 | `scale_soak/SS4_steady_state_soak_radar` | Flushed `QEventDeferredDelete` at top-level non-modal `laz_app_process_messages`; 500-round soak dropped from `600.04 KB/r` to `0.00 KB/r (R²=0.000)`. | Closed (`v1.3.0`) |
| `LAB-14` | False positive | Windows | `exhaustive_rtti/EX1` | Isolated 10-round probes confirmed `leaks=0`; initial spike was transient desktop DWM/IME GDI jitter. | Closed (false positive) |
| `LAB-13` | `lazcpp` HiDPI capture bug | Linux Qt5 / Qt6 / GTK3 | `graphics/canvas_2d*`, `blit_rgba*` | Multiplied capture window rect by backend DPR (`QPaintDevice_devicePixelRatioF` / `gtk_widget_get_scale_factor`). | Closed (`v1.3.0`) |
| `LAB-12` | Upstream Lazarus bug (`SIGSEGV`) | Linux Qt5 & Qt6 | `handle_recreate/property_storm_and_fidelity` | Destroy/recreate handle around `TCustomListView.ViewStyle` changes on allocated handles with columns. | Closed (`v1.3.0`) |
| `LAB-11` | LCL API error semantics | All | `graphics/image_formats_and_error_paths` | `TPicture.LoadFromFile` clears `Graphic` silently on 0-byte files; `laz_image_load_file` now checks `Width`/`Height` and returns `LAZ_ERR_INVALID`. | Closed (`v1.3.0`) |
| `LAB-10` | Host locale pollution | macOS & Linux | `probes/P2_locale_signal` (`de_DE.UTF-8`) | Restored `LC_NUMERIC` to `'C'` after LCL/backend init so host `snprintf("%.2f", 3.14)` stays `"3.14"`. | Closed (`v1.3.0`) |
| `LAB-09` | `lazcpp_inspect` capture bug | Windows (`x64`/`x86`) | `reftest/theme_20_cycles_and_restore_diff` | Added `RedrawWindow(..., RDW_INVALIDATE\|RDW_ERASE\|RDW_ALLCHILDREN\|RDW_UPDATENOW)` before `PrintWindow`. | Closed (`v1.3.0`) |
| `LAB-08` | `lazcpp` dark theme layout shift | Linux Qt6 | `reftest/theme_20_cycles_and_restore_diff` | Removed redundant `Realign` and simplified `QGroupBox` QSS; cloud Qt6 `restoreDiff` dropped from `5.321%` to `0.132%`. | Closed (`v1.3.0`) |
| `LAB-07` | Deployment docs | Linux GTK3 | GitHub Actions `Linux (gtk3)` | Documented `libharfbuzz-gobject0` runtime dependency for Linux GTK3. | Closed (`v1.2.0`) |
| `LAB-06` | `lazcpp` codegen gap | All | `multiform/system_dialog_wrappers` | Split reserved-identifier set per base class in `gen-widgets.ps1`, restoring accessors like `ColorDialog::color()`. | Closed (`v1.2.0`) |
| `LAB-05` | `lazcpp` layout parity bug | All | `reftest/cpp_vs_lfm_pixel_parity` | Applied `SetBounds` directly for unallocated `TCustomForm` in `laz_set_client_size` (`parityDiff=0.000%`). | Closed (`v1.2.0`) |
| `LAB-04` | Windows clipboard contention | Windows | `widgets/timer_and_clipboard` | Added 5×10 ms retry and `\r\n` normalization in `laz_clipboard_get_text` / `set_text`. | Closed (`v1.2.0`) |
| `LAB-03` | Win32 DLL-mode GDI leak | Windows (`x64`/`x86`) | `lifecycle/nested_tree_soak` & `EX1` | Prefix-matched `LCLComboBox<HInstanceHex>` in `laz_lfm.pas`; 103 classes × 10 rounds `leaks=0`. | Closed (`v1.3.0`) |
| `LAB-02` | `lazcpp` theme restore artifact | All 6 backends | `reftest/theme_20_cycles_and_restore_diff` | Fixed light-mode restoration artifacts across Cocoa, Qt5, GTK2, GTK3, Win64 (and Qt6 in `LAB-08`). | Closed (`v1.2.0`/`v1.3.0`) |
| `LAB-01` | `lazcpp` P0 deadlock | All | `abi/worker_thread_run_on_ui` | Rewrote `laz_run_on_ui` on `Application.QueueAsyncCall` + `TEventObject` + exit wake flag, with `CheckSynchronize(0)`. | Closed (`v1.2.0`) |
