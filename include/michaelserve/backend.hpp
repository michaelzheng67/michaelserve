#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "michaelserve/types.hpp"

namespace michaelserve {

// One sequence's work in a forward pass.
struct SeqInput {
  SeqId seq_id;
  // Prefill: the whole prompt. Decode: just the last generated token.
  // Non-owning: points into the Sequence, so building a batch copies no token data.
  std::span<const TokenId> tokens;
  std::int32_t start_pos;  // position of tokens[0] within the sequence
  bool is_prefill;
  // Milestone 5 adds the block table (with preemption).
};

struct SeqOutput {
  SeqId seq_id;
  TokenId token;  // the token at position start_pos + tokens.size()
};

struct BackendInfo {
  std::int32_t vocab_size;
  TokenId eos_token;
};

// The model, as a black box. Virtual dispatch costs ~1-2 ns per call; step() runs once per
// engine step (milliseconds), so that cost doesn't matter here. Per-token hot paths are where
// templates (static dispatch) would win.
class Backend {
 public:
  virtual ~Backend() = default;

  // Run one forward pass. Every input produces exactly one next token (no chunked prefill until
  // Milestone 7). `out` is cleared, then filled in batch order. The caller reuses one vector
  // across steps, so its capacity is retained: steady state does zero heap allocation.
  virtual void step(std::span<const SeqInput> batch, std::vector<SeqOutput>& out) = 0;

  // The engine is done with this sequence; release any per-sequence state.
  virtual void free_sequence(SeqId seq_id) = 0;

  [[nodiscard]] virtual BackendInfo info() const = 0;
};

}  // namespace michaelserve
