#include "michaelserve/sequence.hpp"

#include <cassert>
#include <utility>

namespace michaelserve {

Sequence::Sequence(SeqId id, std::vector<TokenId> prompt, SamplingParams params, Nanos arrival_time)
    : id_(id), prompt_tokens_(std::move(prompt)), params_(params), arrival_time_(arrival_time) {}

SeqId Sequence::id() const { return id_; }
SeqStatus Sequence::status() const { return status_; }
FinishReason Sequence::finish_reason() const { return finish_reason_; }
const SamplingParams& Sequence::params() const { return params_; }

std::span<const TokenId> Sequence::prompt_tokens() const { return prompt_tokens_; }
std::span<const TokenId> Sequence::output_tokens() const { return output_tokens_; }
std::int32_t Sequence::num_tokens() const {
  return static_cast<std::int32_t>(prompt_tokens_.size() + output_tokens_.size());
}

void Sequence::mark_running() {
  assert(status_ == SeqStatus::kWaiting);
  status_ = SeqStatus::kRunning;
}
void Sequence::append_token(TokenId token, TokenId eos_token, Nanos now) {
  assert(status_ == SeqStatus::kRunning);

  output_tokens_.push_back(token);

  if (output_tokens_.size() == 1) {
    first_token_time_ = now;
  }

  if (token == eos_token) {
    status_ = SeqStatus::kFinished;
    finish_reason_ = FinishReason::kEos;
    finish_time_ = now;
  } else if (static_cast<std::int32_t>(output_tokens_.size()) == params_.max_tokens) {
    status_ = SeqStatus::kFinished;
    finish_reason_ = FinishReason::kMaxTokens;
    finish_time_ = now;
  }
}
bool Sequence::is_finished() const { return status_ == SeqStatus::kFinished; }

Nanos Sequence::arrival_time() const { return arrival_time_; }
std::optional<Nanos> Sequence::first_token_time() const { return first_token_time_; }
std::optional<Nanos> Sequence::finish_time() const { return finish_time_; }

}  // namespace michaelserve
