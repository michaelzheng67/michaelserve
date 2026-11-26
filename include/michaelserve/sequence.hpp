#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "michaelserve/types.hpp"

namespace michaelserve {

// Milestone 5 adds kPreempted.
enum class SeqStatus : std::uint8_t { kWaiting, kRunning, kFinished };
enum class FinishReason : std::uint8_t { kNone, kEos, kMaxTokens };

struct SamplingParams {
  std::int32_t max_tokens = 16;  // max output tokens (EOS included)
};

// One request's state as it moves through the engine.
//
// Lifecycle: kWaiting --mark_running()--> kRunning --append_token() hits EOS/max_tokens-->
// kFinished
//
// Rules (the tests enforce these):
//   - The EOS token IS appended to the output and counts toward max_tokens (vLLM does the same).
//   - The first append_token() records first_token_time; the finishing one records finish_time.
//   - Calling mark_running() / append_token() in the wrong state is a bug: assert() on it.
class Sequence {
 public:
  // `prompt` is taken by value and should be std::move'd into a member: the "sink parameter"
  // idiom. Callers passing a temporary or std::move(vec) pay zero copies; callers passing an
  // lvalue pay exactly one copy, which they would have paid anyway.
  Sequence(SeqId id, std::vector<TokenId> prompt, SamplingParams params, Nanos arrival_time);

  [[nodiscard]] SeqId id() const;
  [[nodiscard]] SeqStatus status() const;
  [[nodiscard]] FinishReason finish_reason() const;
  [[nodiscard]] const SamplingParams& params() const;

  // std::span = non-owning view (pointer + length). Lets callers read tokens without copying
  // and without knowing how you store them.
  [[nodiscard]] std::span<const TokenId> prompt_tokens() const;
  [[nodiscard]] std::span<const TokenId> output_tokens() const;
  [[nodiscard]] std::int32_t num_tokens() const;  // prompt + output

  void mark_running();
  void append_token(TokenId token, TokenId eos_token, Nanos now);
  [[nodiscard]] bool is_finished() const;

  [[nodiscard]] Nanos arrival_time() const;
  [[nodiscard]] std::optional<Nanos> first_token_time() const;
  [[nodiscard]] std::optional<Nanos> finish_time() const;

 private:
  SeqId id_{0};
  std::vector<TokenId> prompt_tokens_;
  std::vector<TokenId> output_tokens_;
  SamplingParams params_;
  SeqStatus status_{SeqStatus::kWaiting};
  FinishReason finish_reason_{FinishReason::kNone};
  Nanos arrival_time_{0};
  std::optional<Nanos> first_token_time_;
  std::optional<Nanos> finish_time_;
};

}  // namespace michaelserve
