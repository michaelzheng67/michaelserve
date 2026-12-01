// Load generator: synthetic trace -> engine on SimBackend in virtual time -> CSV + summary.
//
// usage: loadgen [--engine static|continuous] [--rate 10] [--n 200] [--batch 8] [--budget 2048]
//                [--prompt 128 | 64:512] [--output 64 | 16:256] [--seed 0] [--out results.csv]
// --batch = max sequences per step (both engines). --budget = token budget (continuous only).
// Lengths: "N" = fixed, "A:B" = uniform in [A, B].
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

#include "michaelserve/clock.hpp"
#include "michaelserve/continuous_engine.hpp"
#include "michaelserve/report.hpp"
#include "michaelserve/sim_backend.hpp"
#include "michaelserve/static_engine.hpp"
#include "michaelserve/trace.hpp"

using namespace michaelserve;

namespace {

LengthDist parse_length(std::string_view s) {
  if (const auto colon = s.find(':'); colon != std::string_view::npos) {
    return Uniform{std::atoi(std::string(s.substr(0, colon)).c_str()),
                   std::atoi(std::string(s.substr(colon + 1)).c_str())};
  }
  return Fixed{std::atoi(std::string(s).c_str())};
}

std::string to_string(const LengthDist& d) {
  if (const auto* f = std::get_if<Fixed>(&d)) return std::to_string(f->value);
  const auto& u = std::get<Uniform>(d);
  return std::to_string(u.min) + ":" + std::to_string(u.max);
}

[[noreturn]] void usage_and_exit(const char* bad) {
  std::cerr << "unknown or incomplete flag: " << bad << "\n"
            << "usage: loadgen [--engine static|continuous] [--rate R] [--n N] [--batch B]"
               " [--budget T] [--prompt N|A:B] [--output N|A:B] [--seed S] [--out file.csv]\n";
  std::exit(2);
}

}  // namespace

int main(int argc, char** argv) {
  TraceConfig trace_cfg;
  std::string engine = "static";
  std::int32_t batch = 8;
  std::int32_t budget = ContinuousEngineConfig{}.max_tokens_per_step;
  std::string out_path;

  for (int i = 1; i < argc; ++i) {
    const std::string_view flag = argv[i];
    if (i + 1 >= argc) usage_and_exit(argv[i]);
    const char* val = argv[++i];
    if (flag == "--engine") engine = val;
    else if (flag == "--rate") trace_cfg.rate_rps = std::atof(val);
    else if (flag == "--n") trace_cfg.num_requests = std::atoi(val);
    else if (flag == "--batch") batch = std::atoi(val);
    else if (flag == "--budget") budget = std::atoi(val);
    else if (flag == "--prompt") trace_cfg.prompt_len = parse_length(val);
    else if (flag == "--output") trace_cfg.output_len = parse_length(val);
    else if (flag == "--seed") trace_cfg.seed = std::strtoull(val, nullptr, 10);
    else if (flag == "--out") out_path = val;
    else usage_and_exit(argv[i - 1]);
  }

  auto trace = generate_trace(trace_cfg);
  VirtualClock clock;
  SimBackend backend(SimConfig{}, clock);
  std::vector<RequestRecord> records;
  if (engine == "static") {
    StaticBatchEngine e({.max_batch_size = batch}, backend, clock);
    records = e.run(std::move(trace));
  } else if (engine == "continuous") {
    ContinuousBatchEngine e({.max_num_seqs = batch, .max_tokens_per_step = budget}, backend, clock);
    records = e.run(std::move(trace));
  } else {
    usage_and_exit(engine.c_str());
  }

  std::cout << engine << " | rate " << trace_cfg.rate_rps << " req/s | n "
            << trace_cfg.num_requests << " | batch " << batch;
  if (engine == "continuous") std::cout << " | budget " << budget;
  std::cout << " | prompt " << to_string(trace_cfg.prompt_len) << " | output "
            << to_string(trace_cfg.output_len) << " | seed " << trace_cfg.seed << "\n";
  print_summary(summarize(records), std::cout);
  if (!out_path.empty()) {
    std::ofstream f(out_path);
    write_csv(records, f);
  }
  return records.size() == static_cast<std::size_t>(trace_cfg.num_requests) ? 0 : 1;
}
