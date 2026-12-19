# lazcpp-lab

Internal cross-platform conformance, stress, and visual regression test harness for [`lazcpp`](https://github.com/pivcc/lazcpp).

> Not intended as a standalone end-user application; this repository exists to continuously test `lazcpp` releases across Windows, Linux (Qt5 / Qt6 / GTK3 / GTK2), and macOS (Cocoa).

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLAZCPP_LINK_MODE=import -DCMAKE_PREFIX_PATH=/path/to/lazcpp-sdk
cmake --build build --config Release
./build/lazcpp_lab --cycles 20 --artifacts build/out
```

## License

MIT
