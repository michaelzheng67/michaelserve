#pragma once

#include <cstdint>
#include <variant>
#include <vector>

#include "michaelserve/static_engine.hpp"

namespace michaelserve {

// Length distributions. std::variant = a type-safe union: a LengthDist holds exactly one of
// these, and std::visit dispatches on which one at runtime (no inheritance, no heap).
struct Fixed {
  std::int32_t value;
};
struct Uniform {
  std::int32_t min;  // inclusive
  std::int32_t max;  // inclusive
};
using LengthDist = std::variant<Fixed, Uniform>;

struct TraceConfig {
  std::int32_t num_requests = 200;
  double rate_rps = 10.0;  // mean arrival rate; arrivals are a Poisson process
  LengthDist prompt_len = Fixed{128};
  LengthDist output_len = Fixed{64};  // becomes SamplingParams::max_tokens
  std::uint64_t seed = 0;
};

// Synthetic workload:
//   - ids 0..num_requests-1, sorted by arrival_time.
//   - Poisson arrivals: gaps between consecutive requests are i.i.d. exponential with mean
//     1/rate_rps. arrival[0] = gap[0], arrival[i] = arrival[i-1] + gap[i].
//   - prompt length and max_tokens sampled per request. Prompt token values don't matter yet.
//   - Same config + seed => identical trace.
[[nodiscard]] std::vector<Request> generate_trace(const TraceConfig& config);

}  // namespace michaelserve
