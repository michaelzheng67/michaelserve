// Load generator. Replays synthetic traffic and writes per-request latency CSVs (Milestone 2).
#include <cstdio>

#include "michaelserve/version.hpp"

int main() {
  std::printf("loadgen %.*s (not implemented yet)\n",
              static_cast<int>(michaelserve::version().size()), michaelserve::version().data());
  return 0;
}
