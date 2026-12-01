#pragma once

#include <cstdint>
#include <vector>

#include "michaelserve/backend.hpp"
#include "michaelserve/clock.hpp"
#include "michaelserve/sequence.hpp"
#include "michaelserve/static_engine.hpp"  // Request, RequestRecord

namespace michaelserve {

struct ContinuousEngineConfig {
  std::int32_t max_num_seqs = 8;            // batch slots: max sequences running at once
  std::int32_t max_tokens_per_step = 2048;  // token budget: prefill tokens + decode tokens per step
};

// Continuous (iteration-level) batching, FCFS. The batch is re-formed EVERY step:
//
//   1. Move every request with arrival_time <= now from the trace into `waiting` (FCFS order).
//   2. If nothing is running or waiting: sleep until the next arrival, go to 1.
//   3. Decode first: every running sequence gets 1 decode token. Each costs 1 token of budget.
//   4. Admit from the FRONT of `waiting` while
//        running < max_num_seqs  AND  prompt_len <= remaining budget.
//      Stop at the first request that doesn't fit: strict FCFS, never skip ahead.
//      Exception (avoids deadlock): if the batch would otherwise be empty, admit the head even if
//      its prompt exceeds the budget. Chunked prefill (Milestone 7) removes the need for this.
//   5. backend.step(); append tokens at clock.now(); finished sequences are freed, recorded, and
//      leave `running`. Their slots are free for the very next step.
//
// Input order within a step: running sequences first (in admission order), then newly admitted.
class ContinuousBatchEngine {
 public:
  ContinuousBatchEngine(ContinuousEngineConfig config, Backend& backend, Clock& clock);

  // `trace` must be sorted by arrival_time. Returns one record per request, in finish order.
  std::vector<RequestRecord> run(std::vector<Request> trace);

 private:
  ContinuousEngineConfig config_;
  Backend* backend_;
  Clock* clock_;
};

}  // namespace michaelserve
