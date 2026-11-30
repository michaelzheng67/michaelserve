// TODO(you): implement. Stub returns nothing so tests fail cleanly instead of crashing.
//
// Tools from <random>:
//   - std::mt19937_64 rng(seed)                       the random engine (seeded => reproducible)
//   - std::exponential_distribution<double>(rate)     gap in seconds between arrivals
//   - std::uniform_int_distribution<int32_t>(lo, hi)  inclusive range
//   - std::visit(visitor, dist)                       run code for whichever alternative it holds
#include "michaelserve/trace.hpp"

#include <chrono>
#include <random>

namespace michaelserve {

std::vector<Request> generate_trace(const TraceConfig& config) {
  std::vector<Request> ret;
  ret.reserve(config.num_requests);
  std::mt19937_64 rng(config.seed);
  std::exponential_distribution<double> gap(config.rate_rps);

  auto sample = [&rng](const LengthDist& dist) -> std::int32_t {
    if (const Fixed* f = std::get_if<Fixed>(&dist)) {
      return f->value;
    }
    const Uniform& u = std::get<Uniform>(dist);
    return std::uniform_int_distribution<std::int32_t>(u.min, u.max)(rng);
  };

  double t{0};
  for (int i = 0; i < config.num_requests; ++i) {
    t += gap(rng);
    std::int32_t prompt_len = sample(config.prompt_len);
    std::int32_t output_len = sample(config.output_len);
    ret.push_back({i,
                   std::vector<TokenId>(prompt_len, 1),
                   {output_len},
                   std::chrono::duration_cast<Nanos>(std::chrono::duration<double>(t))});
  }

  return ret;
}
}  // namespace michaelserve
