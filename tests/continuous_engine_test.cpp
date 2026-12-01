#include "michaelserve/continuous_engine.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <vector>

#include "michaelserve/report.hpp"
#include "michaelserve/sim_backend.hpp"
#include "michaelserve/trace.hpp"
#include "scripted_backend.hpp"

namespace michaelserve {
namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;
using test_util::ScriptedBackend;

Request make_request(SeqId id, std::int32_t prompt_len, std::int32_t max_tokens, Nanos arrival) {
  return Request{.id = id,
                 .prompt = std::vector<TokenId>(static_cast<std::size_t>(prompt_len), 1),
                 .params = {.max_tokens = max_tokens},
                 .arrival_time = arrival};
}

// base 1ms, prefill 100us/token, decode 500us/seq
SimConfig test_sim_config() {
  SimConfig c;
  c.cost = {.base_overhead = milliseconds{1},
            .prefill_per_token = microseconds{100},
            .decode_per_seq = microseconds{500}};
  return c;
}

const RequestRecord& find(const std::vector<RequestRecord>& rs, SeqId id) {
  auto it = std::ranges::find(rs, id, &RequestRecord::id);
  if (it == rs.end()) throw std::runtime_error("missing record");
  return *it;
}

std::size_t count_prefill(const std::vector<ScriptedBackend::Input>& batch) {
  return static_cast<std::size_t>(std::ranges::count_if(batch, &ScriptedBackend::Input::is_prefill));
}

// ---- Basics ---------------------------------------------------------------------------------

TEST(ContinuousEngine, SingleRequestTiming) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  ContinuousBatchEngine engine({}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].output_len, 3);
  EXPECT_EQ(records[0].first_token_time, milliseconds{2});  // 1 + 10*0.1
  EXPECT_EQ(records[0].finish_time, milliseconds{5});       // + 2 x (1 + 0.5)
}

TEST(ContinuousEngine, IdleEngineSleepsUntilArrival) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  ContinuousBatchEngine engine({}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, milliseconds{100}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].first_token_time, milliseconds{102});
}

TEST(ContinuousEngine, SendsPrefillThenDecodeAndStopsOnEos) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {{1, 5}});  // EOS at position 5
  ContinuousBatchEngine engine({}, backend, clock);
  std::vector<Request> trace;
  trace.push_back({.id = 1, .prompt = {7, 8, 9}, .params = {.max_tokens = 10}, .arrival_time = {}});
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(backend.batches.size(), 3U);
  EXPECT_TRUE(backend.batches[0][0].is_prefill);
  EXPECT_EQ(backend.batches[0][0].tokens, (std::vector<TokenId>{7, 8, 9}));
  EXPECT_FALSE(backend.batches[1][0].is_prefill);
  EXPECT_EQ(backend.batches[1][0].tokens, (std::vector<TokenId>{103}));
  EXPECT_EQ(backend.batches[1][0].start_pos, 3);
  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].output_len, 3);
  EXPECT_EQ(records[0].finish_reason, FinishReason::kEos);
  EXPECT_EQ(backend.freed, (std::vector<SeqId>{1}));
}

// ---- The point of continuous batching -------------------------------------------------------

// A frees its slot after step 2; C (arrived at 1ms) joins in step 3 alongside B's decode.
TEST(ContinuousEngine, FreedSlotIsRefilledNextStep) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  ContinuousBatchEngine engine({.max_num_seqs = 2}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 2, Nanos{0}));   // A: short
  trace.push_back(make_request(2, 10, 20, Nanos{0}));  // B: long
  trace.push_back(make_request(3, 10, 2, milliseconds{1}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 3U);
  // step 1: prefill A,B  = 1 + 2.0       -> 3ms
  // step 2: decode A,B   = 1 + 1.0       -> 5ms   (A finishes)
  // step 3: decode B + prefill C = 1 + 0.5 + 1.0 -> 7.5ms
  EXPECT_EQ(find(records, 1).finish_time, milliseconds{5});
  EXPECT_EQ(find(records, 3).first_token_time, microseconds{7500});
  EXPECT_LT(find(records, 3).finish_time, find(records, 2).finish_time);
}

TEST(ContinuousEngine, MixesDecodeAndPrefillInOneStepDecodeFirst) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});  // 1ms per step
  ContinuousBatchEngine engine({.max_num_seqs = 2}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 3, 2, Nanos{0}));
  trace.push_back(make_request(2, 3, 5, Nanos{0}));
  trace.push_back(make_request(3, 3, 2, milliseconds{1}));
  engine.run(std::move(trace));

  ASSERT_GE(backend.batches.size(), 3U);
  const auto& step3 = backend.batches[2];
  ASSERT_EQ(step3.size(), 2U);
  EXPECT_EQ(step3[0].seq_id, 2);
  EXPECT_FALSE(step3[0].is_prefill);  // running seqs first
  EXPECT_EQ(step3[1].seq_id, 3);
  EXPECT_TRUE(step3[1].is_prefill);   // then newly admitted
}

TEST(ContinuousEngine, RespectsMaxNumSeqs) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  ContinuousBatchEngine engine({.max_num_seqs = 2}, backend, clock);
  std::vector<Request> trace;
  for (SeqId id = 1; id <= 5; ++id) trace.push_back(make_request(id, 3, 4, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  EXPECT_EQ(records.size(), 5U);
  for (const auto& b : backend.batches) EXPECT_LE(b.size(), 2U);
}

// ---- Token budget ---------------------------------------------------------------------------

TEST(ContinuousEngine, TokenBudgetLimitsAdmission) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  ContinuousBatchEngine engine({.max_num_seqs = 8, .max_tokens_per_step = 25}, backend, clock);
  std::vector<Request> trace;
  for (SeqId id = 1; id <= 3; ++id) trace.push_back(make_request(id, 10, 4, Nanos{0}));
  engine.run(std::move(trace));

  ASSERT_GE(backend.batches.size(), 2U);
  EXPECT_EQ(backend.batches[0].size(), 2U);  // 10 + 10; a third prompt would make 30 > 25
  EXPECT_EQ(backend.batches[1].size(), 3U);  // 2 decodes + 10 prefill = 12 <= 25
  EXPECT_EQ(count_prefill(backend.batches[1]), 1U);
}

TEST(ContinuousEngine, DecodeTokensCountAgainstBudget) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  ContinuousBatchEngine engine({.max_num_seqs = 8, .max_tokens_per_step = 10}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 4, Nanos{0}));
  trace.push_back(make_request(2, 10, 4, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  // B's 10-token prompt never fits next to A's 1 decode token (11 > 10), so B waits for A.
  ASSERT_EQ(records.size(), 2U);
  EXPECT_GE(find(records, 2).first_token_time, find(records, 1).finish_time);
  for (const auto& b : backend.batches) EXPECT_EQ(b.size(), 1U);
}

TEST(ContinuousEngine, StrictFcfsNeverSkipsAhead) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  ContinuousBatchEngine engine({.max_num_seqs = 8, .max_tokens_per_step = 15}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, Nanos{0}));
  trace.push_back(make_request(2, 12, 3, Nanos{0}));  // doesn't fit next to A's prompt
  trace.push_back(make_request(3, 2, 3, Nanos{0}));   // would fit, but must not jump the queue
  engine.run(std::move(trace));

  ASSERT_GE(backend.batches.size(), 2U);
  EXPECT_EQ(backend.batches[0].size(), 1U);
  EXPECT_EQ(backend.batches[1].size(), 3U);  // A decode (1) + B (12) + C (2) = 15
}

TEST(ContinuousEngine, OversizedPromptStillRuns) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  ContinuousBatchEngine engine({.max_num_seqs = 8, .max_tokens_per_step = 8}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 20, 3, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].output_len, 3);
}

// ---- Whole-trace properties -----------------------------------------------------------------

TEST(ContinuousEngine, CompletesRandomTraceDeterministically) {
  TraceConfig tc;
  tc.num_requests = 300;
  tc.rate_rps = 8;
  tc.prompt_len = Uniform{16, 256};
  tc.output_len = Uniform{1, 64};
  auto run_once = [&] {
    VirtualClock clock;
    SimBackend backend(test_sim_config(), clock);
    ContinuousBatchEngine engine({.max_num_seqs = 8, .max_tokens_per_step = 512}, backend, clock);
    return engine.run(generate_trace(tc));
  };
  const auto a = run_once();
  const auto b = run_once();
  ASSERT_EQ(a.size(), 300U);
  EXPECT_EQ(a, b);
  for (const auto& r : a) {
    EXPECT_LE(r.arrival_time, r.first_token_time);
    EXPECT_LE(r.first_token_time, r.finish_time);
  }
}

TEST(ContinuousEngine, BeatsStaticBatchingUnderLoad) {
  TraceConfig tc;
  tc.num_requests = 500;
  tc.rate_rps = 6;
  tc.prompt_len = Uniform{64, 512};
  tc.output_len = Uniform{16, 256};

  VirtualClock c1;
  SimBackend b1(SimConfig{}, c1);
  StaticBatchEngine static_engine({.max_batch_size = 8}, b1, c1);
  const Summary s = summarize(static_engine.run(generate_trace(tc)));

  VirtualClock c2;
  SimBackend b2(SimConfig{}, c2);
  ContinuousBatchEngine cont_engine({.max_num_seqs = 8}, b2, c2);
  const Summary c = summarize(cont_engine.run(generate_trace(tc)));

  ASSERT_EQ(c.num_requests, 500);
  EXPECT_LT(c.ttft_ms.p50, s.ttft_ms.p50);
  EXPECT_LT(c.e2e_ms.p99, s.e2e_ms.p99);
}

}  // namespace
}  // namespace michaelserve
