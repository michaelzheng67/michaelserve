# 02 — loadgen + analysis pipeline

## Poisson arrivals
Real users act independently, so arrivals are a **Poisson process**: the gap between requests is
exponentially distributed with mean `1/rate`. Key property: stddev = mean (coefficient of
variation 1). Requests come in **bursts** with lulls between them, unlike the evenly spaced trace
from Milestone 1. Bursts are what cause queueing, and queueing is what drives tail latency (p99).

## `std::variant` for length distributions
`LengthDist = std::variant<Fixed, Uniform>` holds exactly one alternative, inline (no heap).
`std::visit` calls the right lambda for whichever alternative it holds. The common trick:
```cpp
template <class... Ts> struct overloaded : Ts... { using Ts::operator()...; };
std::visit(overloaded{[](Fixed f) {...}, [&](Uniform u) {...}}, dist);
```
Compared to a virtual `Distribution` base class: no allocation, and the set of types is closed,
so the compiler checks that every case is handled.

## Reproducibility caveat
`std::mt19937_64` is exactly specified by the standard, but **distributions are not**:
`exponential_distribution` can give different numbers on libc++ (macOS) vs libstdc++ (Linux).
Same seed = same trace *on the same standard library*. Fine for us; worth knowing.

## Running an experiment
```bash
bench/run_experiment.sh static_baseline   # config: bench/experiments/static_baseline.sh
```
Raw CSVs go to `bench/results/<name>/` (gitignored). `sweep.png`, `summary.csv` and `meta.txt`
(commit, args) go to `docs/results/<name>/`, which is committed.
