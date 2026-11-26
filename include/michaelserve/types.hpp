#pragma once

#include <chrono>
#include <cstdint>

namespace michaelserve {

using SeqId = std::int64_t;
using TokenId = std::int32_t;

// All engine time is nanoseconds since the clock's epoch (t = 0 at engine start).
// A plain duration (not a std::chrono::time_point) lets virtual and real clocks share one type.
using Nanos = std::chrono::nanoseconds;

}  // namespace michaelserve
