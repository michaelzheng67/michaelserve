#include "michaelserve/static_engine.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <set>
#include <utility>
#include <vector>

#include "michaelserve/sim_backend.hpp"

namespace michaelserve {
namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;

Request make_request(SeqId id, std::int32_t prompt_len, std::int32_t max_tokens, Nanos arrival) {
  return Request{.id = id,
                 .prompt = std::vector<TokenId>(static_cast<std::size_t>(prompt_len), 1),
                 .params = {.max_tokens = max_tokens},
                 .arrival_time = arrival};
}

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
    clock_.sleep_for(milliseconds{1});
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

// ---- Exact backend interaction --------------------------------------------------------------

TEST(StaticEngine, SendsPrefillThenDecodeInputs) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
  std::vector<Request> trace;
  trace.push_back({.id = 1, .prompt = {7, 8, 9}, .params = {.max_tokens = 3}, .arrival_time = {}});
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(backend.batches.size(), 3U);  // 1 prefill + 2 decode
  const auto& prefill = backend.batches[0].at(0);
  EXPECT_TRUE(prefill.is_prefill);
  EXPECT_EQ(prefill.tokens, (std::vector<TokenId>{7, 8, 9}));
  EXPECT_EQ(prefill.start_pos, 0);

  const auto& d1 = backend.batches[1].at(0);
  EXPECT_FALSE(d1.is_prefill);
  EXPECT_EQ(d1.tokens, (std::vector<TokenId>{103}));  // last generated token
  EXPECT_EQ(d1.start_pos, 3);

  const auto& d2 = backend.batches[2].at(0);
  EXPECT_EQ(d2.tokens, (std::vector<TokenId>{104}));
  EXPECT_EQ(d2.start_pos, 4);

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].output_len, 3);
  EXPECT_EQ(records[0].finish_reason, FinishReason::kMaxTokens);
  EXPECT_EQ(backend.freed, (std::vector<SeqId>{1}));
}

TEST(StaticEngine, StopsOnEos) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {{1, 4}});  // seq 1 emits EOS at position 4
  StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
  std::vector<Request> trace;
  trace.push_back({.id = 1, .prompt = {7, 8, 9}, .params = {.max_tokens = 10}, .arrival_time = {}});
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].output_len, 2);  // pos 3 = 103, pos 4 = EOS
  EXPECT_EQ(records[0].finish_reason, FinishReason::kEos);
  EXPECT_EQ(backend.batches.size(), 2U);
  EXPECT_EQ(backend.freed, (std::vector<SeqId>{1}));
}

TEST(StaticEngine, FinishedSequencesLeaveTheBatch) {
  VirtualClock clock;
  ScriptedBackend backend(clock, {});
  StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 3, 2, Nanos{0}));
  trace.push_back(make_request(2, 3, 4, Nanos{0}));
  engine.run(std::move(trace));

  ASSERT_EQ(backend.batches.size(), 4U);
  EXPECT_EQ(backend.batches[0].size(), 2U);  // prefill both
  EXPECT_EQ(backend.batches[1].size(), 2U);  // decode both; seq 1 finishes (2 tokens)
  EXPECT_EQ(backend.batches[2].size(), 1U);  // only seq 2
  EXPECT_EQ(backend.batches[3].size(), 1U);
  EXPECT_EQ(backend.freed, (std::vector<SeqId>{1, 2}));
}

// ---- Timing (SimBackend: base 1ms, prefill 100us/token, decode 500us/seq) -------------------

TEST(StaticEngine, SingleRequestTiming) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  const auto& r = records[0];
  EXPECT_EQ(r.prompt_len, 10);
  EXPECT_EQ(r.output_len, 3);
  EXPECT_EQ(r.arrival_time, Nanos{0});
  EXPECT_EQ(r.first_token_time, milliseconds{2});  // prefill: 1 + 10*0.1
  EXPECT_EQ(r.finish_time, milliseconds{5});       // + 2 decode steps of 1 + 0.5
}

TEST(StaticEngine, IdleEngineSleepsUntilArrival) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, milliseconds{100}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].first_token_time, milliseconds{102});
  EXPECT_EQ(records[0].finish_time, milliseconds{105});
}

TEST(StaticEngine, BatchesConcurrentArrivals) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  StaticBatchEngine engine({.max_batch_size = 2}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 3, Nanos{0}));
  trace.push_back(make_request(2, 10, 3, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 2U);
  for (const auto& r : records) {
    EXPECT_EQ(r.first_token_time, milliseconds{3});  // one prefill step: 1 + 20*0.1
    EXPECT_EQ(r.finish_time, milliseconds{7});       // + 2 decode steps of 1 + 2*0.5
  }
}

TEST(StaticEngine, RespectsMaxBatchSize) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  StaticBatchEngine engine({.max_batch_size = 2}, backend, clock);
  std::vector<Request> trace;
  for (SeqId id = 1; id <= 3; ++id) trace.push_back(make_request(id, 10, 3, Nanos{0}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 3U);
  const Nanos first_batch_done = std::max(find(records, 1).finish_time, find(records, 2).finish_time);
  EXPECT_GE(find(records, 3).first_token_time, first_batch_done);
}

// The defining weakness of static batching: a request arriving mid-batch waits for the batch's
// LONGEST sequence, even when a slot freed up long ago.
TEST(StaticEngine, LateArrivalWaitsForWholeBatch) {
  VirtualClock clock;
  SimBackend backend(test_sim_config(), clock);
  StaticBatchEngine engine({.max_batch_size = 2}, backend, clock);
  std::vector<Request> trace;
  trace.push_back(make_request(1, 10, 2, Nanos{0}));   // short: frees its slot early
  trace.push_back(make_request(2, 10, 20, Nanos{0}));  // long
  trace.push_back(make_request(3, 10, 2, milliseconds{1}));
  const auto records = engine.run(std::move(trace));

  ASSERT_EQ(records.size(), 3U);
  EXPECT_LT(find(records, 1).finish_time, find(records, 2).finish_time);
  EXPECT_GE(find(records, 3).first_token_time, find(records, 2).finish_time);
}

TEST(StaticEngine, CompletesEveryRequestDeterministically) {
  auto run_once = [] {
    VirtualClock clock;
    SimBackend backend(test_sim_config(), clock);
    StaticBatchEngine engine({.max_batch_size = 4}, backend, clock);
    std::vector<Request> trace;
    for (SeqId id = 0; id < 50; ++id) {
      trace.push_back(make_request(id, static_cast<std::int32_t>(5 + (id * 7) % 40),
                                   static_cast<std::int32_t>(1 + (id * 13) % 30),
                                   milliseconds{id * 3}));
    }
    return engine.run(std::move(trace));
  };
  const auto a = run_once();
  const auto b = run_once();
  ASSERT_EQ(a.size(), 50U);
  EXPECT_EQ(a, b);
  for (const auto& r : a) {
    EXPECT_EQ(r.output_len, static_cast<std::int32_t>(1 + (r.id * 13) % 30));
    EXPECT_LE(r.arrival_time, r.first_token_time);
    EXPECT_LE(r.first_token_time, r.finish_time);
  }
}

}  // namespace
}  // namespace michaelserve
