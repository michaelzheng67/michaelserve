#pragma once

#include <string_view>

namespace michaelserve {

// Returns the project version baked in at configure time (from CMake's project()).
std::string_view version() noexcept;

}  // namespace michaelserve
