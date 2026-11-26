// Minimal Milestone 1 load generator: fixed-rate synthetic trace -> StaticBatchEngine on
// SimBackend in virtual time -> CSV + summary. Milestone 2 replaces the trace with Poisson
// arrivals and length distributions.
//
// usage: loadgen [rate_rps=20] [max_batch=8] [num_requests=200] [out.csv]
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "michaelserve/clock.hpp"
#include "michaelserve/report.hpp"
#include "michaelserve/sim_backend.hpp"
#include "michaelserve/static_engine.hpp"

using namespace michaelserve;

int main(int argc, char** argv) {
  const double rate = argc > 1 ? std::atof(argv[1]) : 20.0;
  const int max_batch = argc > 2 ? std::atoi(argv[2]) : 8;
  const int n = argc > 3 ? std::atoi(argv[3]) : 200;
  const std::string out_path = argc > 4 ? argv[4] : "";
  constexpr std::int32_t kPromptLen = 128;
  constexpr std::int32_t kMaxTokens = 64;

  std::vector<Request> trace;
  trace.reserve(static_cast<std::size_t>(n));
  const auto gap = std::chrono::duration_cast<Nanos>(std::chrono::duration<double>(1.0 / rate));
  for (int i = 0; i < n; ++i) {
    trace.push_back({.id = i,
                     .prompt = std::vector<TokenId>(kPromptLen, 1),
                     .params = {.max_tokens = kMaxTokens},
                     .arrival_time = gap * i});
  }

  VirtualClock clock;
  SimBackend backend(SimConfig{}, clock);
  StaticBatchEngine engine({.max_batch_size = max_batch}, backend, clock);
  const auto records = engine.run(std::move(trace));

  std::cout << "static batching | rate " << rate << " req/s | max_batch " << max_batch
            << " | prompt " << kPromptLen << " | max_tokens " << kMaxTokens << "\n";
  print_summary(summarize(records), std::cout);
  if (!out_path.empty()) {
    std::ofstream f(out_path);
    write_csv(records, f);
    std::cout << "wrote " << out_path << "\n";
  }
  return records.size() == static_cast<std::size_t>(n) ? 0 : 1;
}
