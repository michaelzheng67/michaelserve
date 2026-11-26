# 00 — Build system

## Commands
```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug   # dev loop
cmake --preset release && cmake --build --preset release                       # perf / experiments
./build/release/bench/micro/michaelserve_bench                                 # micro-benchmarks
```

## Layout of the build
- `michaelserve_core` (static lib) holds **all** logic. `michaelserve_server`, `loadgen`, tests and
  benchmarks are thin `main()`s that link it. That way you never test code different from what you ship.
- Deps come from `cmake/Dependencies.cmake` (FetchContent, pinned tags → same build on every machine).

## Presets
| Preset | Why |
|---|---|
| `debug` | `-O0 -g` + **ASan** (out-of-bounds, use-after-free, leaks) + **UBSan** (signed overflow, misaligned access, ...). UBSan is set to *abort*, so UB fails the test instead of printing a warning. Expect ~2–3x slowdown; never benchmark this build. |
| `release` | `-O3 -DNDEBUG`, benchmarks enabled. `NDEBUG` disables `assert`, so the debug-only invariant checks cost nothing here. |
| `release-native` | adds `-march=native` (AVX2/AVX-512 etc. for *this* CPU). Faster, but the binary may not run on other machines. Trading shops do this too: build for the exact production box. |

## Warnings are errors
`-Wconversion -Wsign-conversion` will be annoying at first and pay off: the engine mixes `int64_t`
sequence IDs, `int32_t` token IDs/positions and `size_t` container sizes. A silent narrowing there
can become a wrong block index. Fix these with explicit `static_cast`, which makes the intent visible.
