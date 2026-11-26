// TODO(you): implement. Stubs return defaults so tests fail cleanly instead of crashing.
#include "michaelserve/sequence.hpp"

namespace michaelserve {

Sequence::Sequence(SeqId /*id*/, std::vector<TokenId> /*prompt*/, SamplingParams /*params*/,
                   Nanos /*arrival_time*/) {}

SeqId Sequence::id() const { return -1; }
SeqStatus Sequence::status() const { return SeqStatus::kWaiting; }
FinishReason Sequence::finish_reason() const { return FinishReason::kNone; }
const SamplingParams& Sequence::params() const {
  static const SamplingParams kDummy{};  // delete once you store params
  return kDummy;
}

std::span<const TokenId> Sequence::prompt_tokens() const { return {}; }
std::span<const TokenId> Sequence::output_tokens() const { return {}; }
std::int32_t Sequence::num_tokens() const { return 0; }

void Sequence::mark_running() {}
void Sequence::append_token(TokenId /*token*/, TokenId /*eos_token*/, Nanos /*now*/) {}
bool Sequence::is_finished() const { return false; }

Nanos Sequence::arrival_time() const { return Nanos{0}; }
std::optional<Nanos> Sequence::first_token_time() const { return std::nullopt; }
std::optional<Nanos> Sequence::finish_time() const { return std::nullopt; }

}  // namespace michaelserve
