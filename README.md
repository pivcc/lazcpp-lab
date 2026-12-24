# lazcpp-lab

[![Conformance CI](https://github.com/pivcc/lazcpp-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/pivcc/lazcpp-lab/actions/workflows/ci.yml)

Cross-platform conformance, fuzzing, sanitizer, and visual regression harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not an end-user library; this repository continuously torture-tests `lazcpp` releases across Windows (`x64` / `x86` / MinGW-w64), Linux (`x64` / `arm64`, Qt6 / Qt5 / GTK3 / GTK2, headless Wayland, openEuler 24.03), and macOS (`arm64` / `x64`, Cocoa), including ASan / UBSan / TSan / `libFuzzer`, ABI v1 backward compatibility (4 platforms), static/embedded/import/dynamic link modes, and 140/140 C API runtime coverage.

- Latest target: [`lazcpp v1.6.4`](https://github.com/pivcc/lazcpp/releases/tag/v1.6.4) (Release CI [`51557361366`](https://github.com/pivcc/lazcpp/actions/runs/51557361366), 12/12 green, 1 skipped, 22 assets) · Previous Conformance CI [`51512837971`](https://github.com/pivcc/lazcpp-lab/actions/runs/51512837971) (`v1.6.2`, green) · Previous `deep` Run [`50965223119`](https://github.com/pivcc/lazcpp-lab/actions/runs/50965223119) (`v1.5.4`, **32/32 green**)

## Documentation

- [FINDINGS.md](FINDINGS.md) — defect & conformance ledger, upstream issue status, and sanitizer/validation boundaries
- [upstream-repros/README.md](upstream-repros/README.md) — standalone pure-Pascal reproducers and CI verification workflows
- [CONTRIBUTING.md](CONTRIBUTING.md) — test registration and upstream-repro conventions

## License

MIT *(covers this test harness and scripts only; downloaded `lazcpp`, FPC, LCL, Qt, and GTK binaries remain under their respective upstream licenses).*
