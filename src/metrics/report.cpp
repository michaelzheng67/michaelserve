#include "michaelserve/report.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

namespace michaelserve {
namespace {

double to_ms(Nanos d) { return std::chrono::duration<double, std::milli>(d).count(); }

double ttft_ms(const RequestRecord& r) { return to_ms(r.first_token_time - r.arrival_time); }
double e2e_ms(const RequestRecord& r) { return to_ms(r.finish_time - r.arrival_time); }
// TPOT is undefined for single-token outputs (division by zero); callers skip those.
double tpot_ms(const RequestRecord& r) {
  return to_ms(r.finish_time - r.first_token_time) / static_cast<double>(r.output_len - 1);
}

// Nearest-rank percentile. Sorts in place.
Percentiles percentiles(std::vector<double>& v) {
  if (v.empty()) return {};
  std::ranges::sort(v);
  auto at = [&](double p) {
    const auto rank = static_cast<std::size_t>(std::ceil(p / 100.0 * static_cast<double>(v.size())));
    return v[std::max<std::size_t>(rank, 1) - 1];
  };
  return {at(50), at(90), at(99)};
}

const char* reason_str(FinishReason r) {
  switch (r) {
    case FinishReason::kEos: return "eos";
    case FinishReason::kMaxTokens: return "max_tokens";
    case FinishReason::kNone: break;
  }
  return "none";
}

}  // namespace

Summary summarize(std::span<const RequestRecord> records) {
  Summary s;
  if (records.empty()) return s;

  std::vector<double> ttft, tpot, e2e;
  Nanos first_arrival = Nanos::max();
  Nanos last_finish = Nanos::min();
  for (const auto& r : records) {
    s.total_output_tokens += r.output_len;
    first_arrival = std::min(first_arrival, r.arrival_time);
    last_finish = std::max(last_finish, r.finish_time);
    ttft.push_back(ttft_ms(r));
    e2e.push_back(e2e_ms(r));
    if (r.output_len > 1) tpot.push_back(tpot_ms(r));
  }
  s.num_requests = static_cast<std::int64_t>(records.size());
  s.makespan_s = to_ms(last_finish - first_arrival) / 1000.0;
  if (s.makespan_s > 0) {
    s.output_tokens_per_s = static_cast<double>(s.total_output_tokens) / s.makespan_s;
    s.requests_per_s = static_cast<double>(s.num_requests) / s.makespan_s;
  }
  s.ttft_ms = percentiles(ttft);
  s.tpot_ms = percentiles(tpot);
  s.e2e_ms = percentiles(e2e);
  return s;
}

void print_summary(const Summary& s, std::ostream& os) {
  auto row = [&](const char* name, const Percentiles& p) {
    os << std::format("  {:<5} ms  p50 {:>9.2f}  p90 {:>9.2f}  p99 {:>9.2f}\n", name, p.p50, p.p90,
                      p.p99);
  };
  os << std::format("requests {}  output tokens {}  makespan {:.2f}s\n", s.num_requests,
                    s.total_output_tokens, s.makespan_s);
  os << std::format("throughput {:.1f} tok/s  {:.2f} req/s\n", s.output_tokens_per_s,
                    s.requests_per_s);
  row("TTFT", s.ttft_ms);
  row("TPOT", s.tpot_ms);
  row("E2E", s.e2e_ms);
}

void write_csv(std::span<const RequestRecord> records, std::ostream& os) {
  os << "id,prompt_len,output_len,arrival_ms,first_token_ms,finish_ms,ttft_ms,tpot_ms,e2e_ms,"
        "finish_reason\n";
  for (const auto& r : records) {
    const std::string tpot = r.output_len > 1 ? std::format("{:.3f}", tpot_ms(r)) : "";
    os << std::format("{},{},{},{:.3f},{:.3f},{:.3f},{:.3f},{},{:.3f},{}\n", r.id, r.prompt_len,
                      r.output_len, to_ms(r.arrival_time), to_ms(r.first_token_time),
                      to_ms(r.finish_time), ttft_ms(r), tpot, e2e_ms(r),
                      reason_str(r.finish_reason));
  }
}

}  // namespace michaelserve
