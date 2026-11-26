#include "michaelserve/sequence.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <vector>

namespace michaelserve {
namespace {

using std::chrono::milliseconds;
constexpr TokenId kEos = 2;

Sequence make_seq(std::int32_t max_tokens) {
  return Sequence(7, {10, 11, 12}, SamplingParams{.max_tokens = max_tokens}, milliseconds{1});
}

TEST(Sequence, ConstructedWaiting) {
  Sequence s = make_seq(4);
  EXPECT_EQ(s.id(), 7);
  EXPECT_EQ(s.status(), SeqStatus::kWaiting);
  EXPECT_EQ(s.finish_reason(), FinishReason::kNone);
  EXPECT_EQ(s.params().max_tokens, 4);
  EXPECT_EQ(s.arrival_time(), milliseconds{1});
  EXPECT_EQ(std::vector<TokenId>(s.prompt_tokens().begin(), s.prompt_tokens().end()),
            (std::vector<TokenId>{10, 11, 12}));
  EXPECT_TRUE(s.output_tokens().empty());
  EXPECT_EQ(s.num_tokens(), 3);
  EXPECT_FALSE(s.is_finished());
  EXPECT_FALSE(s.first_token_time().has_value());
  EXPECT_FALSE(s.finish_time().has_value());
}

TEST(Sequence, MarkRunning) {
  Sequence s = make_seq(4);
  s.mark_running();
  EXPECT_EQ(s.status(), SeqStatus::kRunning);
}

TEST(Sequence, AppendRecordsFirstTokenTimeOnce) {
  Sequence s = make_seq(4);
  s.mark_running();
  s.append_token(100, kEos, milliseconds{5});
  s.append_token(101, kEos, milliseconds{6});
  EXPECT_EQ(s.first_token_time(), milliseconds{5});
  EXPECT_EQ(std::vector<TokenId>(s.output_tokens().begin(), s.output_tokens().end()),
            (std::vector<TokenId>{100, 101}));
  EXPECT_EQ(s.num_tokens(), 5);
  EXPECT_FALSE(s.is_finished());
  EXPECT_EQ(s.status(), SeqStatus::kRunning);
}

TEST(Sequence, FinishesAtMaxTokens) {
  Sequence s = make_seq(2);
  s.mark_running();
  s.append_token(100, kEos, milliseconds{5});
  EXPECT_FALSE(s.is_finished());
  s.append_token(101, kEos, milliseconds{6});
  EXPECT_TRUE(s.is_finished());
  EXPECT_EQ(s.status(), SeqStatus::kFinished);
  EXPECT_EQ(s.finish_reason(), FinishReason::kMaxTokens);
  EXPECT_EQ(s.finish_time(), milliseconds{6});
}

TEST(Sequence, FinishesOnEosAndKeepsIt) {
  Sequence s = make_seq(10);
  s.mark_running();
  s.append_token(100, kEos, milliseconds{5});
  s.append_token(kEos, kEos, milliseconds{6});
  EXPECT_TRUE(s.is_finished());
  EXPECT_EQ(s.finish_reason(), FinishReason::kEos);
  EXPECT_EQ(s.finish_time(), milliseconds{6});
  ASSERT_EQ(s.output_tokens().size(), 2U);
  EXPECT_EQ(s.output_tokens().back(), kEos);
}

TEST(Sequence, SingleTokenOutputSetsBothTimes) {
  Sequence s = make_seq(1);
  s.mark_running();
  s.append_token(100, kEos, milliseconds{5});
  EXPECT_TRUE(s.is_finished());
  EXPECT_EQ(s.first_token_time(), milliseconds{5});
  EXPECT_EQ(s.finish_time(), milliseconds{5});
}

}  // namespace
}  // namespace michaelserve
