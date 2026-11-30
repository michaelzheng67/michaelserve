#include "michaelserve/trace.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <set>
#include <vector>

namespace michaelserve {
namespace {

double seconds(Nanos d) { return std::chrono::duration<double>(d).count(); }

TEST(Trace, IdsSortedArrivalsAndCount) {
  TraceConfig cfg;
  cfg.num_requests = 500;
  const auto trace = generate_trace(cfg);
  ASSERT_EQ(trace.size(), 500U);
  for (std::size_t i = 0; i < trace.size(); ++i) {
    EXPECT_EQ(trace[i].id, static_cast<SeqId>(i));
    if (i > 0) {
      EXPECT_GE(trace[i].arrival_time, trace[i - 1].arrival_time);
    }
  }
  EXPECT_GT(trace[0].arrival_time, Nanos{0}) << "arrival[0] = first gap, not 0";
}

TEST(Trace, FixedLengths) {
  TraceConfig cfg;
  cfg.prompt_len = Fixed{100};
  cfg.output_len = Fixed{20};
  const auto trace = generate_trace(cfg);
  ASSERT_EQ(trace.size(), 200U);
  for (const auto& r : trace) {
    EXPECT_EQ(r.prompt.size(), 100U);
    EXPECT_EQ(r.params.max_tokens, 20);
  }
}

TEST(Trace, UniformLengthsCoverInclusiveRange) {
  TraceConfig cfg;
  cfg.num_requests = 5000;
  cfg.prompt_len = Uniform{10, 14};
  cfg.output_len = Uniform{1, 3};
  std::set<std::size_t> prompts;
  std::set<std::int32_t> outputs;
  for (const auto& r : generate_trace(cfg)) {
    prompts.insert(r.prompt.size());
    outputs.insert(r.params.max_tokens);
  }
  EXPECT_EQ(prompts, (std::set<std::size_t>{10, 11, 12, 13, 14}));
  EXPECT_EQ(outputs, (std::set<std::int32_t>{1, 2, 3}));
}

// Exponential gaps have mean 1/rate AND stddev 1/rate (coefficient of variation = 1).
// The CV check is what tells Poisson traffic apart from evenly spaced traffic (CV = 0).
TEST(Trace, PoissonGapsHaveRightMeanAndVariance) {
  TraceConfig cfg;
  cfg.num_requests = 20000;
  cfg.rate_rps = 50.0;
  const auto trace = generate_trace(cfg);
  ASSERT_EQ(trace.size(), 20000U);

  std::vector<double> gaps;
  gaps.push_back(seconds(trace[0].arrival_time));
  for (std::size_t i = 1; i < trace.size(); ++i) {
    gaps.push_back(seconds(trace[i].arrival_time - trace[i - 1].arrival_time));
  }
  double mean = 0;
  for (double g : gaps) mean += g;
  mean /= static_cast<double>(gaps.size());
  double var = 0;
  for (double g : gaps) var += (g - mean) * (g - mean);
  const double stddev = std::sqrt(var / static_cast<double>(gaps.size()));

  EXPECT_NEAR(mean, 1.0 / 50.0, 0.001);    // within 5%
  EXPECT_NEAR(stddev / mean, 1.0, 0.05);  // CV ~ 1
}

TEST(Trace, DeterministicPerSeed) {
  TraceConfig cfg;
  cfg.prompt_len = Uniform{1, 1000};
  const auto a = generate_trace(cfg);
  const auto b = generate_trace(cfg);
  cfg.seed = 1;
  const auto c = generate_trace(cfg);
  ASSERT_EQ(a.size(), b.size());
  ASSERT_EQ(a.size(), c.size());
  bool any_diff = false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].arrival_time, b[i].arrival_time);
    EXPECT_EQ(a[i].prompt.size(), b[i].prompt.size());
    any_diff |= a[i].arrival_time != c[i].arrival_time;
  }
  EXPECT_TRUE(any_diff) << "a different seed should give a different trace";
}

}  // namespace
}  // namespace michaelserve
