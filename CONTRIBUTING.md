# Contributing to `lazcpp-lab`

Thanks for helping expand conformance, fuzzing, and upstream-repro coverage for [`lazcpp`](https://github.com/pivcc/lazcpp).

## Test Registration & Naming

- Register C++ tests with `LAB_TEST("suite/case_name", ctx) { ... }` under `src/suites/`.
- Keep names lowercase `snake_case` grouped by suite (`contracts/`, `lifecycle/`, `abi/`, `lfm/`, `graphics/`, `widgets/`, `multiform/`, `handle_recreate/`, `reftest/`, `state_edges/`, `runtime_hazards/`, `interaction/`, `feature_packs/`).
- Do not change or break the 140 frozen `laz_*` C ABI v1 signatures; new checks should exercise existing public APIs or additive tests only.

## Local Build & Debugging

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release

# List or run a single suite / comma-separated filter list
./build/lazcpp_lab --list
./build/lazcpp_lab --filter "graphics/*,lfm/*" --cycles 5 --artifacts out \
  --report-json out/report.json --junit out/junit.xml

# Full orchestrator (probes P1-P4 + compat BC1-BC4 + main suite + optional ctypes/embedded)
python3 scripts/run-lab.py --bin-dir build --link-mode import --skip-main \
  --report-json out/probes_report.json --junit out/probes_junit.xml
```

- Generate all 3 fuzz seed directories (`corpus-lfm-seeded`, `corpus-img-seeded`, `corpus-rtti-seeded`) via `python3 scripts/seed_fuzz_corpora.py <out_dir>`.
- `libFuzzer` targets (`fuzz_lfm_load`, `fuzz_image_codecs`, `fuzz_rtti_props`) require Clang and `-DLAZCPP_LAB_ENABLE_LIBFUZZER=ON`.

## Upstream Reproducers (`upstream-repros/`)

- Keep every reproducer pure Pascal (`repro.lpr`) with **zero `lazcpp` dependency**, runnable directly against upstream Lazarus / FPC `main`.
- **Do not** commit raw malformed binary image payloads (generate them dynamically in code).
- Place matching workflows at `.github/workflows/upstream-<name>.yml` with `paths: ['upstream-repros/<name>/**']` and `workflow_dispatch`, and include `permissions: { contents: read }` + `timeout-minutes`.
- Never modify frozen historical branches (`repro/lazarus-42819`, `verify/lazarus-42819-fix`) or existing externally linked `upstream-repros/` source files.

## Pull Request Hygiene

- Local scratch docs `DESIGN.md` and `BACKLOG.md` are `.gitignore`d — never force-add or commit them.
- Keep `FINDINGS.md` and `README.md` strictly factual and linked to verified CI runs or upstream issues/MRs.
- Validate any workflow or composite action edit with YAML parsing before pushing.
