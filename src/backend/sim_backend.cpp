#include "michaelserve/sim_backend.hpp"

namespace {
std::uint64_t splitmix64(std::uint64_t x) {
  x += 0x9e3779b97f4a7c15ULL;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}
}  // namespace

namespace michaelserve {

SimBackend::SimBackend(SimConfig config, Clock& clock) : config_(config), clock_(&clock) {}

void SimBackend::step(std::span<const SeqInput> batch, std::vector<SeqOutput>& out) {
  out.clear();
  for (const auto& input : batch) {
    out.push_back({input.seq_id, fake_token(input.seq_id, input.start_pos + input.tokens.size())});
  }
  clock_->sleep_for(step_time(batch));
}
void SimBackend::free_sequence(SeqId /*seq_id*/) {}
BackendInfo SimBackend::info() const { return {config_.vocab_size, config_.eos_token}; }

Nanos SimBackend::step_time(std::span<const SeqInput> batch) const {
  const auto& cost_model = config_.cost;
  Nanos ret{cost_model.base_overhead};

  for (const auto& input : batch) {
    if (input.is_prefill) {
      ret += static_cast<std::int64_t>(input.tokens.size()) * cost_model.prefill_per_token;
    } else {
      ret += cost_model.decode_per_seq;
    }
  }

  return ret;
}

TokenId SimBackend::fake_token(SeqId seq_id, std::int32_t pos) const {
  std::uint64_t val = splitmix64(config_.seed ^ splitmix64(seq_id ^ splitmix64(pos)));
  val = val % (config_.vocab_size - 1);
  if (val >= config_.eos_token) {
    val++;
  }

  return val;
}

}  // namespace michaelserve
