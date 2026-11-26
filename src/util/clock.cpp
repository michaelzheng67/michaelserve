#include "michaelserve/clock.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

namespace michaelserve {

Nanos VirtualClock::now() const { return current_time_; }
void VirtualClock::sleep_until(Nanos t) { current_time_ = std::max(current_time_, t); }

RealClock::RealClock() = default;
Nanos RealClock::now() const { return std::chrono::steady_clock::now() - start_; }
void RealClock::sleep_until(Nanos t) { std::this_thread::sleep_until(t + start_); }

}  // namespace michaelserve
