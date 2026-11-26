#include "michaelserve/sim_backend.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <set>
#include <vector>

namespace michaelserve {
namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;

SimConfig test_config() {
  SimConfig c;
  c.cost = {.base_overhead = milliseconds{1},
            .prefill_per_token = microseconds{100},
            .decode_per_seq = microseconds{500}};
  return c;
}

TEST(SimBackend, InfoReflectsConfig) {
  VirtualClock clock;
  SimConfig cfg = test_config();
  cfg.vocab_size = 1234;
  cfg.eos_token = 7;
  SimBackend b(cfg, clock);
  EXPECT_EQ(b.info().vocab_size, 1234);
  EXPECT_EQ(b.info().eos_token, 7);
}

TEST(SimBackend, StepTimeFollowsCostModel) {
  VirtualClock clock;
  SimBackend b(test_config(), clock);
  const std::vector<TokenId> p10(10, 1), p20(20, 1), one(1, 1);
  const std::vector<SeqInput> batch = {
      {.seq_id = 0, .tokens = p10, .start_pos = 0, .is_prefill = true},
      {.seq_id = 1, .tokens = p20, .start_pos = 0, .is_prefill = true},
      {.seq_id = 2, .tokens = one, .start_pos = 5, .is_prefill = false},
      {.seq_id = 3, .tokens = one, .start_pos = 9, .is_prefill = false},
      {.seq_id = 4, .tokens = one, .start_pos = 2, .is_prefill = false},
  };
  // 1ms + 30 * 100us + 3 * 500us = 5.5ms
  EXPECT_EQ(b.step_time(batch), microseconds{5500});
}

TEST(SimBackend, StepAdvancesClockByStepTime) {
  VirtualClock clock;
  SimBackend b(test_config(), clock);
  const std::vector<TokenId> p10(10, 1);
  const std::vector<SeqInput> batch = {
      {.seq_id = 0, .tokens = p10, .start_pos = 0, .is_prefill = true}};
  std::vector<SeqOutput> out;
  b.step(batch, out);
  EXPECT_EQ(clock.now(), milliseconds{2});
  b.step(batch, out);
  EXPECT_EQ(clock.now(), milliseconds{4});
}

TEST(SimBackend, OneOutputPerInputInOrderAndClearsOut) {
  VirtualClock clock;
  SimBackend b(test_config(), clock);
  const std::vector<TokenId> p3(3, 1), one(1, 1);
  const std::vector<SeqInput> batch = {
      {.seq_id = 42, .tokens = p3, .start_pos = 0, .is_prefill = true},
      {.seq_id = 7, .tokens = one, .start_pos = 8, .is_prefill = false},
  };
  std::vector<SeqOutput> out = {{99, 99}, {99, 99}, {99, 99}};  // stale junk must be cleared
  b.step(batch, out);
  ASSERT_EQ(out.size(), 2U);
  EXPECT_EQ(out[0].seq_id, 42);
  EXPECT_EQ(out[0].token, b.fake_token(42, 3));  // next position = start_pos + tokens.size()
  EXPECT_EQ(out[1].seq_id, 7);
  EXPECT_EQ(out[1].token, b.fake_token(7, 9));
}

TEST(SimBackend, TokensDoNotDependOnBatchComposition) {
  VirtualClock clock;
  SimBackend b(test_config(), clock);
  const std::vector<TokenId> one(1, 1);
  const SeqInput target{.seq_id = 5, .tokens = one, .start_pos = 10, .is_prefill = false};
  std::vector<SeqOutput> alone, crowded;
  b.step(std::vector<SeqInput>{target}, alone);
  b.step(std::vector<SeqInput>{{.seq_id = 1, .tokens = one, .start_pos = 3, .is_prefill = false},
                               target,
                               {.seq_id = 9, .tokens = one, .start_pos = 4, .is_prefill = false}},
         crowded);
  ASSERT_EQ(alone.size(), 1U);
  ASSERT_EQ(crowded.size(), 3U);
  EXPECT_EQ(alone[0].token, crowded[1].token);
}

TEST(SimBackend, FakeTokensDeterministicPerSeed) {
  VirtualClock clock;
  SimConfig cfg = test_config();
  SimBackend a(cfg, clock), b(cfg, clock);
  cfg.seed += 1;
  SimBackend c(cfg, clock);
  int differ = 0, total = 0;
  for (SeqId s = 0; s < 50; ++s) {
    for (std::int32_t p = 0; p < 50; ++p) {
      ASSERT_EQ(a.fake_token(s, p), b.fake_token(s, p));
      differ += a.fake_token(s, p) != c.fake_token(s, p) ? 1 : 0;
      ++total;
    }
  }
  EXPECT_GT(differ, total * 9 / 10) << "a different seed should give a different stream";
}

TEST(SimBackend, FakeTokensInRangeAndNeverEos) {
  VirtualClock clock;
  SimConfig cfg = test_config();
  cfg.vocab_size = 4;  // tiny vocab so EOS-avoidance is exercised constantly
  cfg.eos_token = 2;
  SimBackend b(cfg, clock);
  std::set<TokenId> seen;
  for (SeqId s = 0; s < 100; ++s) {
    for (std::int32_t p = 0; p < 100; ++p) {
      const TokenId t = b.fake_token(s, p);
      ASSERT_GE(t, 0);
      ASSERT_LT(t, 4);
      ASSERT_NE(t, 2);
      seen.insert(t);
    }
  }
  EXPECT_EQ(seen, (std::set<TokenId>{0, 1, 3})) << "every non-EOS token should show up";
}

}  // namespace
}  // namespace michaelserve
