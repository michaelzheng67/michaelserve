// Cost of the block manager's hot operations. The engine calls append_slot once per running
// sequence per step and allocate/free once per request, so these should be tens of ns.
#include <benchmark/benchmark.h>

#include "michaelserve/block_manager.hpp"

namespace {

using michaelserve::BlockManager;

// One request lifetime: allocate a 512-token prompt, decode 256 tokens, free.
void BM_RequestLifetime(benchmark::State& state) {
  BlockManager bm({.num_blocks = 4096, .block_size = 16});
  michaelserve::SeqId id = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(bm.allocate(id, 512));
    for (int i = 0; i < 256; ++i) benchmark::DoNotOptimize(bm.append_slot(id));
    bm.free(id);
    ++id;
  }
  state.SetItemsProcessed(state.iterations() * 258);  // ops per lifetime
}
BENCHMARK(BM_RequestLifetime);

// One decode step for a full batch: append_slot on each of N live sequences.
void BM_AppendStep(benchmark::State& state) {
  const auto n = static_cast<michaelserve::SeqId>(state.range(0));
  BlockManager bm({.num_blocks = 1 << 17, .block_size = 16});
  const auto reset = [&] {
    for (michaelserve::SeqId s = 0; s < n; ++s) {
      if (bm.has_seq(s)) bm.free(s);
      benchmark::DoNotOptimize(bm.allocate(s, 128));
    }
  };
  reset();
  std::int64_t steps = 0;
  for (auto _ : state) {
    if (++steps % 4096 == 0) {  // sequences grow every step; reset before the pool runs dry
      state.PauseTiming();
      reset();
      state.ResumeTiming();
    }
    for (michaelserve::SeqId s = 0; s < n; ++s) benchmark::DoNotOptimize(bm.append_slot(s));
  }
  state.SetItemsProcessed(state.iterations() * n);
}
BENCHMARK(BM_AppendStep)->Arg(8)->Arg(64)->Arg(256);

}  // namespace
