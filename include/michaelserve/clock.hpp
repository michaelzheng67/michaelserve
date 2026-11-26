#pragma once

#include <chrono>

#include "michaelserve/types.hpp"

namespace michaelserve {

// Time source for the engine. SimBackend "spends" compute time by calling sleep_for():
//   - VirtualClock jumps forward instantly  -> huge experiments run in milliseconds, deterministic.
//   - RealClock actually sleeps             -> end-to-end tests with the HTTP server (Milestone 9).
// Engine code never knows which one it has.
class Clock {
 public:
  virtual ~Clock() = default;

  // Current time since this clock's epoch. Monotonic: never goes backwards.
  [[nodiscard]] virtual Nanos now() const = 0;

  // Block (real) or jump (virtual) until now() >= t. No-op if t <= now().
  virtual void sleep_until(Nanos t) = 0;

  void sleep_for(Nanos d) { sleep_until(now() + d); }
};

// `final` tells the compiler no subclass can override, so calls through a VirtualClock&
// (not a Clock&) can be devirtualized and inlined.
class VirtualClock final : public Clock {
 public:
  [[nodiscard]] Nanos now() const override;
  void sleep_until(Nanos t) override;

 private:
  Nanos current_time_{0};
};

// Wall time from std::chrono::steady_clock (monotonic; system_clock can jump on NTP updates).
// Epoch = construction time.
class RealClock final : public Clock {
 public:
  RealClock();
  [[nodiscard]] Nanos now() const override;
  void sleep_until(Nanos t) override;

 private:
  std::chrono::steady_clock::time_point start_{std::chrono::steady_clock::now()};
};

}  // namespace michaelserve
