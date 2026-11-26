#include "michaelserve/clock.hpp"

#include <gtest/gtest.h>

#include <chrono>

namespace michaelserve {
namespace {

using std::chrono::milliseconds;

TEST(VirtualClock, StartsAtZero) {
  VirtualClock c;
  EXPECT_EQ(c.now(), Nanos{0});
}

TEST(VirtualClock, SleepUntilJumpsForward) {
  VirtualClock c;
  c.sleep_until(milliseconds{5});
  EXPECT_EQ(c.now(), milliseconds{5});
}

TEST(VirtualClock, SleepUntilPastIsNoOp) {
  VirtualClock c;
  c.sleep_until(milliseconds{5});
  c.sleep_until(milliseconds{3});
  EXPECT_EQ(c.now(), milliseconds{5});
}

TEST(VirtualClock, SleepForAccumulates) {
  VirtualClock c;
  c.sleep_for(milliseconds{2});
  c.sleep_for(milliseconds{3});
  EXPECT_EQ(c.now(), milliseconds{5});
}

TEST(RealClock, SleepForAdvancesWallTime) {
  RealClock c;
  const Nanos before = c.now();
  c.sleep_for(milliseconds{2});
  EXPECT_GE(c.now() - before, milliseconds{2});
}

// sleep_until takes an absolute time since the clock's epoch, so a deadline that already passed
// must return immediately (not sleep for `t` from now).
TEST(RealClock, SleepUntilPastDeadlineReturnsImmediately) {
  RealClock c;
  c.sleep_for(milliseconds{20});
  const Nanos before = c.now();
  c.sleep_until(milliseconds{10});  // 10ms after epoch: already in the past
  EXPECT_LT(c.now() - before, milliseconds{5});
}

TEST(RealClock, IsMonotonic) {
  RealClock c;
  Nanos prev = c.now();
  for (int i = 0; i < 1000; ++i) {
    const Nanos t = c.now();
    ASSERT_GE(t, prev);
    prev = t;
  }
}

}  // namespace
}  // namespace michaelserve
