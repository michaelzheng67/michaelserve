#include "michaelserve/continuous_engine.hpp"

#include <deque>

namespace michaelserve {

ContinuousBatchEngine::ContinuousBatchEngine(ContinuousEngineConfig config, Backend& backend,
                                             Clock& clock)
    : config_(config), backend_(&backend), clock_(&clock) {}

std::vector<RequestRecord> ContinuousBatchEngine::run(std::vector<Request> trace) {
  std::vector<RequestRecord> records;
  std::deque<Request> waiting;
  std::vector<Sequence> running;
  running.reserve(config_.max_num_seqs);
  std::size_t next = 0;

  const TokenId eos = backend_->info().eos_token;
  std::vector<SeqInput> inputs;
  std::vector<SeqOutput> out;

  while (next < trace.size() || !waiting.empty() || !running.empty()) {
    while (next < trace.size() && trace[next].arrival_time <= clock_->now()) {
      waiting.push_back(std::move(trace[next++]));
    }

    if (running.empty() && waiting.empty()) {
      clock_->sleep_until(trace[next].arrival_time);
      continue;
    }

    std::int32_t budget = config_.max_tokens_per_step - static_cast<std::int32_t>(running.size());
    while (!waiting.empty() && running.size() < config_.max_num_seqs) {
      Request& r = waiting.front();
      auto len = static_cast<std::int32_t>(r.prompt.size());
      if (len > budget && !running.empty()) break;
      running.emplace_back(r.id, std::move(r.prompt), r.params, r.arrival_time);
      running.back().mark_running();
      budget -= len;
      waiting.pop_front();
    }

    inputs.clear();
    for (Sequence& s : running) {
      if (s.output_tokens().empty()) {
        inputs.push_back({s.id(), s.prompt_tokens(), 0, true});
      } else {
        inputs.push_back({s.id(), s.output_tokens().last(1), s.num_tokens() - 1, false});
      }
    }

    backend_->step(inputs, out);
    const Nanos now = clock_->now();

    for (std::size_t i = 0; i < out.size(); ++i) {
      Sequence& s = running[i];
      s.append_token(out[i].token, eos, now);
      if (s.is_finished()) {
        backend_->free_sequence(s.id());
        records.push_back({s.id(), static_cast<std::int32_t>(s.prompt_tokens().size()),
                           static_cast<std::int32_t>(s.output_tokens().size()), s.arrival_time(),
                           *s.first_token_time(), *s.finish_time(), s.finish_reason()});
      }
    }

    std::erase_if(running, [](const Sequence& s) { return s.is_finished(); });
  }

  return records;
}

}  // namespace michaelserve
