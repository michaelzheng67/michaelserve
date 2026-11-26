#pragma once

#include <cstdint>

#include "michaelserve/backend.hpp"
#include "michaelserve/clock.hpp"

namespace michaelserve {

// step_time = base_overhead + prefill_per_token * (total prefill tokens) + decode_per_seq * (decode
// seqs)
//
// Defaults are rough guesses for a ~1B model on one modern GPU. They are placeholders until we
// calibrate against llama.cpp in Milestone 11. What matters for now is the *shape*:
//   - base_overhead dominates small decode batches (reading the weights once per step is
//     memory-bound), so batching more decode seqs is nearly free => batching helps.
//   - prefill is compute-bound and scales with tokens => long prompts stall everyone.
struct SimCostModel {
  Nanos base_overhead = std::chrono::milliseconds{5};
  Nanos prefill_per_token = std::chrono::microseconds{50};
  Nanos decode_per_seq = std::chrono::microseconds{100};
};

struct SimConfig {
  SimCostModel cost;
  std::int32_t vocab_size = 32000;
  TokenId eos_token = 2;
  std::uint64_t seed = 42;
};

// Fake model: never emits EOS (output length is controlled by max_tokens, like vLLM's
// benchmarks with ignore_eos). Tokens are a pure function of (seed, seq_id, position), so a
// sequence's output does not depend on what else is in the batch.
class SimBackend final : public Backend {
 public:
  SimBackend(SimConfig config, Clock& clock);

  void step(std::span<const SeqInput> batch, std::vector<SeqOutput>& out) override;
  void free_sequence(SeqId seq_id) override;
  [[nodiscard]] BackendInfo info() const override;

  // Cost model alone (no clock side effects). Public so tests can check the formula.
  [[nodiscard]] Nanos step_time(std::span<const SeqInput> batch) const;

  // Deterministic fake token for position `pos` of sequence `seq_id`.
  // Must be in [0, vocab_size) and never equal eos_token.
  [[nodiscard]] TokenId fake_token(SeqId seq_id, std::int32_t pos) const;

 private:
  SimConfig config_;
  Clock* clock_;
};

}  // namespace michaelserve
