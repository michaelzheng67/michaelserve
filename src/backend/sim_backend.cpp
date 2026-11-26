// TODO(you): implement. Stubs return defaults so tests fail cleanly instead of crashing.
//
// Hint for fake_token: hash (seed, seq_id, pos) with a cheap integer mixer (look up
// "splitmix64"), then map into [0, vocab_size) while skipping eos_token. No per-sequence RNG
// state needed, so free_sequence() can be a no-op.
#include "michaelserve/sim_backend.hpp"

namespace michaelserve {

SimBackend::SimBackend(SimConfig /*config*/, Clock& /*clock*/) {}

void SimBackend::step(std::span<const SeqInput> /*batch*/, std::vector<SeqOutput>& /*out*/) {}
void SimBackend::free_sequence(SeqId /*seq_id*/) {}
BackendInfo SimBackend::info() const { return {}; }

Nanos SimBackend::step_time(std::span<const SeqInput> /*batch*/) const { return Nanos{0}; }
TokenId SimBackend::fake_token(SeqId /*seq_id*/, std::int32_t /*pos*/) const { return 0; }

}  // namespace michaelserve
