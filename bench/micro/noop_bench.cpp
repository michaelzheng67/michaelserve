// Placeholder so the benchmark target builds. Real benchmarks (queue, block allocator,
// scheduler step) arrive with their milestones.
#include <benchmark/benchmark.h>

#include "michaelserve/version.hpp"

static void BM_Version(benchmark::State& state) {
  for (auto _ : state) {
    // DoNotOptimize stops the compiler from deleting the "unused" call entirely --
    // the #1 way micro-benchmarks lie.
    benchmark::DoNotOptimize(michaelserve::version());
  }
}
BENCHMARK(BM_Version);
