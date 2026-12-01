# AGENTS.md — michaelserve: a mini LLM serving engine in C++

> Context file for AI coding agents (Claude Code, etc.) working in this repo.
> Read this fully before planning or writing code.

---

## 1. What this project is

`michaelserve` is a learning-focused, from-scratch **LLM inference serving engine** in modern C++ — a small
version of what vLLM / SGLang / TensorRT-LLM do *around* the model.

**This is an infrastructure project, not a model project.** The model is a black box behind a `Backend`
interface. The interesting work is:

- request handling and token streaming
- **continuous batching** and request scheduling
- **paged KV-cache memory management** (block tables, prefix caching, eviction, preemption)
- observability (latency/throughput metrics)
- load generation and **benchmark experiments** that show the effect of each feature

The engine is developed first against a **simulated backend** (no GPU, no real model) that models
compute cost with sleeps. A real backend (llama.cpp as a library) is plugged in later without changing
the engine.

### The owner's goals
- Learn AI infrastructure deeply by building it — the owner wants to understand every component.
- End with a portfolio piece: working engine + benchmark write-ups with graphs.
- Prefer clarity and measurability over cleverness. Every major feature should come with an experiment
  that quantifies its benefit.
- **Get deep into modern C++** — the owner also wants to use this project to build C++ skills for
  **quant / low-latency trading roles** (see below).

### C++ depth for quant (secondary goal)
Many problems in this engine overlap with low-latency trading systems: hot loops, queues between threads,
memory pools, and tail latency. Treat C++ as something to *learn*, not just a tool:
- **Teach as you go.** When you use a non-obvious idiom (move semantics, RAII, templates/concepts, CRTP,
  `std::atomic` memory orderings, alignment/false sharing), add a one- or two-line explanation of why.
- **Low-latency habits on the hot path** (the engine loop, scheduler step, block allocator, queues): no heap
  allocation in steady state (pre-allocate, use pools/arenas), cache-friendly data layouts (contiguous
  arrays over node-based containers), avoid unnecessary virtual dispatch or justify it, and minimize locks.
- **Good chances to go deeper** (offer these when they fit a milestone): a lock-free SPSC/MPSC ring buffer
  for the request queue, a custom fixed-size block pool allocator, an intrusive LRU list for the prefix
  cache, compile-time policy selection with templates vs runtime virtual interfaces (benchmark both),
  and latency histograms measured with `rdtsc`/`steady_clock`.
- **Measure, don't guess:** back performance claims with Google Benchmark, `perf`, and p99/p99.9 latency,
  not just averages.
- Occasionally point out where a pattern used here maps directly onto trading systems (e.g. the engine
  loop ≈ an event loop / matching engine, the request queue ≈ a market data feed handler queue).

---

## 2. How the agent should work in this repo

**Role:** Act as a senior C++ / systems engineer pairing with and mentoring the owner. Teach, don't
just deliver. Explain the why, review the owner's code the way you would a junior engineer's PR (be
direct about bugs, UB, perf issues and non-idiomatic C++), ask guiding questions before handing over
answers, and hold the code to a production / low-latency standard.

1. **Plan before coding.** For each milestone, propose a short plan (files, interfaces, tests, how it
   will be measured) and wait for approval before implementing anything non-trivial.
2. **One milestone at a time.** Don't jump ahead or build speculative abstractions for later milestones.
   Small, reviewable changes.
3. **Explain the "why".** This is a learning project. When implementing a core mechanism (scheduler
   policy, block allocator, prefix hashing, preemption), briefly explain the design and trade-offs in the
   PR/commit description or a short note in `docs/notes/`.
4. **The owner writes the core logic.** Learning is the point. By default, for anything with real
   learning value (scheduler, block manager, prefix cache, queues, allocators, engine loop, cost model),
   the agent designs the interface, writes the tests (and benchmarks), explains the concepts and
   trade-offs, then **stops and lets the owner implement**. The agent then reviews the owner's code.
   The agent writes pure plumbing itself (CMake, CI, CSV/plot glue, boilerplate) unless asked otherwise.
5. **Tests and benchmarks are part of "done".** A feature isn't finished until it has unit tests and,
   where relevant, a benchmark/experiment result.
6. **Raise open decisions (Section 9) instead of silently picking.** Propose a recommendation, then ask.
7. **Don't add dependencies casually.** Ask before adding any third-party library not listed in Section 4.
8. **Keep this file current.** When a decision is made or a milestone completes, update the relevant
   section (decisions log, milestone status).
9. **Be concise.** Short replies, plans, and notes. Lead with the answer; skip filler, recaps, and
   option lists you won't pursue. Explanations should be tight — a couple of lines per idea.

---

## 3. Architecture

```
  clients ──HTTP / SSE──▶ API server (async)
                              │  creates Sequence objects
                              ▼
                        Request queue (thread-safe)
                              │
                ┌────────── SCHEDULER (engine loop) ──────────┐
                │  each step: pick sequences, respect token   │
                │  budget, mix prefill/decode, preempt if OOM │
                │                                             │
         KV BlockManager                              Batch builder
         (paged KV memory,                                   │
          ref counts, prefix cache)                          │
                └──────────────── EXECUTOR ──────────────────┘
                              │  Backend::step(batch)
                              ▼
                 Backend (SimBackend → LlamaCppBackend)
                              │
                     tokens streamed back to clients

  Cross-cutting: Metrics registry (/metrics, Prometheus format), structured logging, tracing per request.
```

### Engine loop (single thread owns scheduling state)
The engine loop is the heart of the system. One thread owns scheduler + block manager state, so most
core logic is single-threaded and deterministic (easy to test). Concurrency lives at the edges:
API threads push requests into a queue; the engine loop pushes generated tokens into per-request
output channels.

Each iteration ("step"):
1. Drain newly arrived requests from the queue into `waiting`.
2. Scheduler decides the batch for this step (which running seqs decode, which waiting seqs prefill /
   chunk-prefill), within the token budget and KV memory limits; preempt if needed.
3. BlockManager allocates blocks for new tokens.
4. Executor calls `Backend::step(batch)`.
5. Append output tokens, stream them to clients, finish sequences (EOS / max_tokens), free blocks.
6. Update metrics.

### Core components

| Component | Responsibility |
|---|---|
| `Sequence` | One request's state: id, prompt tokens, generated tokens, status (`WAITING`, `RUNNING`, `PREEMPTED`, `FINISHED`), block table, sampling params, timestamps for metrics. |
| `RequestQueue` | Thread-safe MPSC handoff from API threads to the engine loop. |
| `Scheduler` | Continuous batching. Token budget per step, prefill vs decode mixing, chunked prefill, pluggable policy (FCFS, shortest-prompt-first, priority). Decides preemption victims. |
| `BlockManager` | Paged KV cache: fixed-size blocks (e.g. 16 tokens), free list, per-sequence block tables, ref counts, prefix caching via block content hashes, LRU eviction of unreferenced cached blocks, copy-on-write. Tracks a simulated (or real) memory budget. |
| `Executor` | Turns the scheduler's decision into a `Batch` and calls the backend. |
| `Backend` | Interface. `SimBackend` (cost-model sleeps, deterministic fake tokens) first; `LlamaCppBackend` later. |
| `ApiServer` | OpenAI-style `POST /v1/completions` with `stream: true` via Server-Sent Events. `GET /metrics`, `GET /health`. |
| `Metrics` | Counters/gauges/histograms; Prometheus text exposition. |
| `loadgen` | Separate binary: replays synthetic traffic, records per-request latencies, outputs CSV. |

### Backend interface (sketch — refine during Milestone 1)
```cpp
struct SeqInput {
    int64_t seq_id;
    std::vector<int32_t> tokens;        // new tokens to process this step (prompt chunk or 1 decode token)
    int32_t start_pos;                  // position of tokens[0] in the sequence
    std::span<const int32_t> block_table;
    bool is_prefill;
};

struct StepResult {
    std::vector<std::pair<int64_t, int32_t>> next_tokens; // (seq_id, token) for seqs that produce output
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual StepResult step(const std::vector<SeqInput>& batch) = 0;
    virtual void free_sequence(int64_t seq_id) = 0;
    virtual BackendInfo info() const = 0;   // vocab size, eos id, num KV blocks, block size, etc.
};
```

### SimBackend cost model
Configurable, deterministic, so experiments are reproducible:
- `step_time = base_overhead + prefill_cost_per_token * total_prefill_tokens + decode_cost_per_seq * num_decode_seqs`
- Defaults should roughly mimic a small model on one GPU (values in a config file; document the source of
  any numbers).
- Fake tokens: deterministic from a seeded RNG; EOS emitted according to each request's target output length
  so loadgen controls output lengths.
- Option to run in "virtual time" (no real sleeping, simulated clock) for fast large-scale experiments,
  and "real time" for end-to-end tests with the HTTP server.

---

## 4. Tech stack & conventions

- **Language:** C++23 (for `std::expected`; Apple Clang only exposes it in C++23 mode). Use `std::span`, `std::optional`, `std::variant`, concepts where they help. No raw
  `new`/`delete`; RAII everywhere.
- **Build:** CMake (≥ 3.20), out-of-source builds. Presets for `debug` (with ASan/UBSan) and `release`
  (`-O3`, plus `-march=native` optional).
- **Testing:** GoogleTest. Benchmarks: Google Benchmark for micro-benchmarks (allocator, queue, scheduler step).
- **Dependencies:** fetched via CMake `FetchContent` (or vcpkg — see open decisions). Allowed without asking:
  GoogleTest, Google Benchmark, nlohmann/json, fmt/spdlog, an HTTP library chosen in Section 9.
- **Analysis scripts:** Python (pandas + matplotlib) in `bench/analysis/` for turning loadgen CSVs into graphs.
- **Formatting:** clang-format (Google or LLVM style based, 100-col). clang-tidy for common checks.
- **Naming:** `snake_case` files, `PascalCase` types, `snake_case` functions/variables, `kConstant`, members
  with trailing underscore `member_`.
- **Errors:** exceptions only at the API boundary; core engine uses return values / `std::expected`-style
  results or asserts for invariants.
- **Invariants:** BlockManager must check its invariants in debug builds (ref counts ≥ 0, no block both free
  and referenced, free + used == total).
- **Determinism:** the engine core + SimBackend in virtual-time mode must be fully deterministic given a seed.
  This makes scheduler and allocator bugs reproducible.
- **Commits:** small, descriptive, one concern per commit.

---

## 5. Repository layout (target)

```
michaelserve/
├── AGENTS.md
├── README.md
├── CMakeLists.txt
├── CMakePresets.json
├── configs/                 # engine + sim cost-model configs (JSON)
├── include/michaelserve/       # public headers
├── src/
│   ├── engine/              # engine loop, scheduler, sequence
│   ├── memory/              # block manager, prefix cache
│   ├── backend/             # backend interface, sim_backend, llama_cpp_backend (later)
│   ├── server/              # HTTP API, SSE streaming
│   ├── metrics/             # metrics registry, prometheus exposition
│   └── util/                # queues, clocks, logging
├── apps/
│   ├── michaelserve_server.cpp # main server binary
│   └── loadgen.cpp          # load generator binary
├── tests/                   # gtest unit + integration tests
├── bench/
│   ├── micro/               # google benchmark
│   ├── experiments/         # experiment configs (traffic profiles)
│   └── analysis/            # python plotting scripts
├── docs/
│   ├── notes/               # design notes per mechanism
│   └── results/             # experiment write-ups + graphs
└── deploy/                  # (later) docker-compose: server + prometheus + grafana
```

---

## 6. Milestones

Status legend: ⬜ not started · 🟨 in progress · ✅ done

| # | Milestone | Done when | Status |
|---|---|---|---|
| 0 | **Skeleton** — CMake, presets, gtest, CI-able build, clang-format, empty binaries | `cmake --preset debug && ctest` passes | ✅ |
| 1 | **SimBackend + static batching baseline** — `Sequence`, `Backend` interface, `SimBackend` (virtual + real time), engine loop with static batching (collect N, run all to completion) | Unit tests; loadgen (virtual time) produces CSV of TTFT / latency / throughput | ✅ |
| 2 | **loadgen + analysis pipeline** — Poisson arrivals, configurable prompt/output length distributions, shared-prefix fraction, CSV output, plotting script | One command produces graphs for a traffic profile | ✅ |
| 3 | **Continuous batching** — sequences join/leave every step, token budget, FCFS policy | Experiment: throughput & latency vs static batching at several request rates | ✅ |
| 4 | **Paged KV BlockManager** — fixed-size blocks, block tables, memory budget, allocation on growth, free on finish | Invariant tests, fuzz/property test of random alloc/free sequences | 🟨 scaffolded, owner implementing |
| 5 | **Preemption** — when out of blocks, evict victims (policy: latest-arrived first); recompute mode, then swap-to-CPU mode (simulated cost) | Experiment: load at which preemption starts; recompute vs swap cost | ⬜ |
| 6 | **Prefix caching** — hash full blocks (hash chains include parent hash), ref counts, reuse across sequences, LRU eviction of unreferenced cached blocks, copy-on-write | Experiment: TTFT and throughput vs shared-prefix fraction | ⬜ |
| 7 | **Chunked prefill** — split long prompts across steps under the token budget | Experiment: p99 time-per-output-token with long-prompt arrivals, with vs without chunking | ⬜ |
| 8 | **Scheduling policies** — pluggable policy interface: FCFS, shortest-prompt-first, priority classes | Experiment: tail latency under mixed chat + long-doc traffic | ⬜ |
| 9 | **HTTP API + streaming** — `/v1/completions` (SSE streaming), `/health`, real-time mode end-to-end | Integration test: curl streams tokens; loadgen in HTTP mode | ⬜ |
| 10 | **Metrics & dashboards** — `/metrics` (TTFT, TPOT, queue depth, running seqs, KV utilization, prefix hit rate, preemptions); docker-compose with Prometheus + Grafana | Dashboard screenshot during a load test | ⬜ |
| 11 | **Real backend** — `LlamaCppBackend` using llama.cpp as a library (multi-sequence batched decode), small model (e.g. SmolLM2-135M or TinyLlama GGUF) | Same engine serves real text; compare real vs simulated behavior | ⬜ |
| 12 | **Write-up** — README with architecture diagram, results, graphs, lessons learned | Published | ⬜ |

### Stretch goals (only after 0–12)
- **Cache-aware router:** multiple engine replicas behind a router that routes by prefix-cache affinity vs
  round-robin / least-loaded. Experiment comparing them.
- **Disaggregated prefill/decode:** separate prefill and decode processes; transfer KV blocks over the network.
- **Multi-tenant fairness:** per-tenant rate limits and fair-share scheduling.
- **Speculative decoding hooks** in the scheduler (draft + verify steps).

---

## 7. Metrics definitions (use consistently everywhere)

- **TTFT** (time to first token): request arrival → first output token produced.
- **TPOT** (time per output token): (last token time − first token time) / (output tokens − 1).
- **E2E latency:** arrival → last token.
- **Throughput:** output tokens/sec across all requests (also report requests/sec).
- **Goodput:** requests/sec that meet an SLO (e.g. TTFT < X ms and TPOT < Y ms), with the SLO stated.
- **KV utilization:** used blocks / total blocks.
- **Prefix cache hit rate:** prompt tokens served from cached blocks / total prompt tokens.
- Always report **p50, p90, p99**, not just means. Always state the traffic profile and config used.

---

## 8. Experiment discipline

Every experiment in `docs/results/` must include:
1. The question being answered.
2. Exact config (engine config, sim cost model, traffic profile, seed, git commit).
3. Graphs (generated by scripts in `bench/analysis/`, never hand-made).
4. A short interpretation — what happened and why, in terms of the mechanism.

Experiments should be reproducible with a single command (e.g. `bench/run_experiment.sh <name>`).

---

## 9. Open decisions (agent: propose a recommendation and ask)

| Decision | Options | Notes |
|---|---|---|
| HTTP library | cpp-httplib (simple, thread-per-connection, supports chunked streaming) · Boost.Beast (async, more code) · Drogon | Learning value vs simplicity. |
| Block size | 16 tokens default, configurable | Affects fragmentation vs table overhead — could be its own experiment. |
| Preemption victim policy | Latest-arrived first (vLLM-style) · least progress · lowest priority | |
| Token IDs in sim mode | Fake IDs only · integrate a real tokenizer early | Real tokenizer not needed until Milestone 11. |
| llama.cpp integration | Git submodule · FetchContent · system install | Decide at Milestone 11; check the current llama.cpp API at that time (it changes often). |

### Decisions log
_(Record decisions here as they're made: date — decision — reason.)_

- 2026-11-26 — Project name `michaelserve` (namespace `michaelserve`). — Owner's preference.
- 2026-11-26 — Dependencies via CMake FetchContent, pinned tags (gtest v1.15.2, benchmark v1.9.1). — Simplest; few deps.
- 2026-11-26 — C++23 instead of C++20. — `std::expected` for engine-core errors; Apple Clang 21 supports it only under `-std=c++23`.
- 2026-11-26 — SimBackend never emits EOS; output length set by `max_tokens` (vLLM `ignore_eos` style). Fake tokens = hash(seed, seq_id, pos). — Deterministic, batch-independent.
- 2026-11-26 — Backend::step(span<const SeqInput>, vector<SeqOutput>& out) with reused out buffer; block table deferred to M4. — No steady-state allocation.
- 2026-11-26 — Sim config as a C++ struct for M1; JSON config files deferred to M2. — Keep M1 small.
- 2026-11-26 — Dropped -Wconversion / -Wsign-conversion / -Wsign-compare. — Cast noise added friction without learning value.
- 2026-11-27 — Shared-prefix fraction in loadgen deferred to Milestone 6. — Not useful until prefix caching exists.
- 2026-11-29 — Continuous batching: decode-first, strict FCFS, oversized prompt admitted only into an empty batch. — Stable TPOT, simple fairness; chunked prefill (M7) replaces the escape hatch.
- 2026-11-30 — BlockManager is standalone in M4 (alloc / append_slot / free + invariants + fuzz); engine wiring and SeqInput block table land in M5 with preemption. — Without preemption, running out of blocks mid-decode has no correct response.
- 2026-11-26 — Owner implements core mechanisms; agent scaffolds interfaces + tests and reviews. — Learning is the primary goal.

---

## 10. Non-goals

- Implementing model math (attention, matmuls, kernels) — that's the backend's job.
- Training anything.
- Production hardening (auth, TLS, multi-node deployment) beyond what's needed for experiments.
- Supporting many model architectures; one real backend is enough.

---

## 11. Reference material

- vLLM paper: *Efficient Memory Management for Large Language Model Serving with PagedAttention* (Kwon et al., 2023).
- Orca paper: *Orca: A Distributed Serving System for Transformer-Based Generative Models* (iteration-level scheduling / continuous batching).
- SGLang paper (RadixAttention prefix caching).
- Sarathi-Serve paper (chunked prefill, stall-free scheduling).
- DistServe / Splitwise papers (disaggregated prefill and decode) — for stretch goals.
- vLLM source code (scheduler and block manager) — read for ideas, don't copy.
- llama.cpp examples for batched decoding — for Milestone 11.