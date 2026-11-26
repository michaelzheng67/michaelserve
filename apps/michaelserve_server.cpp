// michaelserve server binary. Becomes the HTTP/SSE front end + engine loop (Milestone 9).
#include <cstdio>

#include "michaelserve/version.hpp"

int main() {
  std::printf("michaelserve server %.*s (not implemented yet)\n",
              static_cast<int>(michaelserve::version().size()), michaelserve::version().data());
  return 0;
}
