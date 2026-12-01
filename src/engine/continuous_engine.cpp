// TODO(you): implement. Stub returns nothing so tests fail cleanly instead of crashing.
//
// Things to decide:
//   - Containers for `waiting` and `running`. What operations does each need? (pop front,
//     append, remove finished from the middle while keeping order)
//   - Pointer/span stability: SeqInput spans point into Sequences. If admitting a sequence can
//     reallocate `running` while `inputs` already holds spans into it, those spans dangle.
//     Either finish admitting before building inputs, or make sure no reallocation happens.
//   - Removing finished sequences: std::erase_if keeps the order of the rest.
#include "michaelserve/continuous_engine.hpp"

namespace michaelserve {

ContinuousBatchEngine::ContinuousBatchEngine(ContinuousEngineConfig /*config*/,
                                             Backend& /*backend*/, Clock& /*clock*/) {}

std::vector<RequestRecord> ContinuousBatchEngine::run(std::vector<Request> /*trace*/) {
  return {};
}

}  // namespace michaelserve
