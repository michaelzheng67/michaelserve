#pragma once

#include <cstdint>
#include <ostream>
#include <span>

#include "michaelserve/static_engine.hpp"

namespace michaelserve {

// Latency percentiles, in milliseconds.
struct Percentiles {
  double p50 = 0, p90 = 0, p99 = 0;
};

// Aggregate metrics over a run (definitions: AGENTS.md section 7).
struct Summary {
  std::int64_t num_requests = 0;
  std::int64_t total_output_tokens = 0;
  double makespan_s = 0;  // first arrival -> last finish
  double output_tokens_per_s = 0;
  double requests_per_s = 0;
  Percentiles ttft_ms, tpot_ms, e2e_ms;
};

[[nodiscard]] Summary summarize(std::span<const RequestRecord> records);
void print_summary(const Summary& s, std::ostream& os);

// One row per request: raw timestamps + derived ttft/tpot/e2e (ms). Input to bench/analysis/.
void write_csv(std::span<const RequestRecord> records, std::ostream& os);

}  // namespace michaelserve
