#include "michaelserve/report.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <sstream>
#include <vector>

namespace michaelserve {
namespace {

using std::chrono::milliseconds;

TEST(Report, SummarizeComputesLatenciesAndThroughput) {
  const std::vector<RequestRecord> rs = {
      {1, 10, 5, milliseconds{0}, milliseconds{10}, milliseconds{50}, FinishReason::kMaxTokens},
      {2, 10, 1, milliseconds{100}, milliseconds{120}, milliseconds{120}, FinishReason::kEos},
  };
  const Summary s = summarize(rs);
  EXPECT_EQ(s.num_requests, 2);
  EXPECT_EQ(s.total_output_tokens, 6);
  EXPECT_DOUBLE_EQ(s.makespan_s, 0.12);
  EXPECT_DOUBLE_EQ(s.output_tokens_per_s, 50.0);
  EXPECT_DOUBLE_EQ(s.ttft_ms.p50, 10.0);
  EXPECT_DOUBLE_EQ(s.ttft_ms.p99, 20.0);
  EXPECT_DOUBLE_EQ(s.tpot_ms.p50, 10.0);  // (50-10)/(5-1); request 2 has no TPOT
  EXPECT_DOUBLE_EQ(s.e2e_ms.p99, 50.0);
}

TEST(Report, CsvHasHeaderAndOneRowPerRecord) {
  const std::vector<RequestRecord> rs = {
      {1, 10, 5, milliseconds{0}, milliseconds{10}, milliseconds{50}, FinishReason::kMaxTokens},
  };
  std::ostringstream os;
  write_csv(rs, os);
  EXPECT_EQ(os.str(),
            "id,prompt_len,output_len,arrival_ms,first_token_ms,finish_ms,ttft_ms,tpot_ms,e2e_ms,"
            "finish_reason\n"
            "1,10,5,0.000,10.000,50.000,10.000,10.000,50.000,max_tokens\n");
}

}  // namespace
}  // namespace michaelserve
