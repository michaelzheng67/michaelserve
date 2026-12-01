#pragma once

#include <chrono>
#include <set>
#include <utility>
#include <vector>

#include "michaelserve/backend.hpp"
#include "michaelserve/clock.hpp"

namespace michaelserve::test_util {

// Test double: records every batch and free_sequence() call, emits token 100 + position
// (or EOS at scripted positions), and takes exactly 1ms per step.
class ScriptedBackend final : public Backend {
 public:
  struct Input {
    SeqId seq_id;
    std::vector<TokenId> tokens;
    std::int32_t start_pos;
    bool is_prefill;
  };

  ScriptedBackend(Clock& clock, std::set<std::pair<SeqId, std::int32_t>> eos_at)
      : clock_(clock), eos_at_(std::move(eos_at)) {}

  void step(std::span<const SeqInput> batch, std::vector<SeqOutput>& out) override {
    out.clear();
    auto& rec = batches.emplace_back();
    for (const auto& in : batch) {
      rec.push_back({in.seq_id, {in.tokens.begin(), in.tokens.end()}, in.start_pos, in.is_prefill});
      const auto pos = in.start_pos + static_cast<std::int32_t>(in.tokens.size());
      const TokenId tok = eos_at_.contains({in.seq_id, pos}) ? kEos : 100 + pos;
      out.push_back({in.seq_id, tok});
    }
    clock_.sleep_for(std::chrono::milliseconds{1});
  }
  void free_sequence(SeqId seq_id) override { freed.push_back(seq_id); }
  [[nodiscard]] BackendInfo info() const override { return {.vocab_size = 1000, .eos_token = kEos}; }

  static constexpr TokenId kEos = 2;
  std::vector<std::vector<Input>> batches;
  std::vector<SeqId> freed;

 private:
  Clock& clock_;
  std::set<std::pair<SeqId, std::int32_t>> eos_at_;
};

}  // namespace michaelserve::test_util
