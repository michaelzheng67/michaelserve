// TODO(you): implement. Stub returns nothing so tests fail cleanly instead of crashing.
//
// Things to decide:
//   - Where do Sequences live while a batch runs? (They must not move while a SeqInput's span
//     points into them -- a std::vector<Sequence> that reallocates would leave dangling spans.)
//   - Which buffers can be allocated once and reused every step?
#include "michaelserve/static_engine.hpp"

namespace michaelserve {

StaticBatchEngine::StaticBatchEngine(StaticEngineConfig /*config*/, Backend& /*backend*/,
                                     Clock& /*clock*/) {}

std::vector<RequestRecord> StaticBatchEngine::run(std::vector<Request> /*trace*/) { return {}; }

}  // namespace michaelserve
