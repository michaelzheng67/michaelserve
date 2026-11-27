#include "michaelserve/static_engine.hpp"

#include <algorithm>
#include <utility>

namespace michaelserve {

StaticBatchEngine::StaticBatchEngine(StaticEngineConfig config, Backend& backend, Clock& clock)
    : config_(config), backend_(&backend), clock_(&clock) {}

std::vector<RequestRecord> StaticBatchEngine::run(std::vector<Request> trace) {
  std::vector<RequestRecord> records;
  records.reserve(trace.size());
  const TokenId eos = backend_->info().eos_token;

  std::vector<SeqInput> inputs;
  std::vector<SeqOutput> out;
  std::vector<Sequence*> live;

  std::size_t next = 0;
  while (next < trace.size()) {
    if (trace[next].arrival_time > clock_->now()) clock_->sleep_until(trace[next].arrival_time);

    std::vector<Sequence> batch;
    batch.reserve(config_.max_batch_size);
    while (next < trace.size() && batch.size() < config_.max_batch_size &&
           trace[next].arrival_time <= clock_->now()) {
      Request& r = trace[next++];
      batch.emplace_back(r.id, std::move(r.prompt), r.params, r.arrival_time);
      batch.back().mark_running();
    }

    while (std::ranges::any_of(batch, [](const Sequence& s) { return !s.is_finished(); })) {
      inputs.clear();
      live.clear();
      for (Sequence& s : batch) {
        if (s.is_finished()) continue;
        live.push_back(&s);
        if (s.output_tokens().empty()) {
          inputs.push_back({s.id(), s.prompt_tokens(), 0, true});
        } else {
          inputs.push_back({s.id(), s.output_tokens().last(1), s.num_tokens() - 1, false});
        }
      }

      backend_->step(inputs, out);
      const Nanos now = clock_->now();

      for (std::size_t i = 0; i < out.size(); ++i) {
        Sequence& s = *live[i];
        s.append_token(out[i].token, eos, now);
        if (s.is_finished()) {
          backend_->free_sequence(s.id());
          records.push_back({s.id(), static_cast<std::int32_t>(s.prompt_tokens().size()),
                             static_cast<std::int32_t>(s.output_tokens().size()), s.arrival_time(),
                             *s.first_token_time(), *s.finish_time(), s.finish_reason()});
        }
      }
    }
  }
  return records;
}

}
