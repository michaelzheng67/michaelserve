# 01 — SimBackend + static batching

## Prefill vs decode
- **Prefill:** process the whole prompt in one forward pass → produces the first token. Many tokens,
  so it's **compute-bound**: cost scales with prompt length.
- **Decode:** one token per sequence per step. The GPU reads *all the weights* to produce one token
  per sequence, so it's **memory-bandwidth-bound**: cost is mostly fixed per step.

## Why batching helps
Decoding 1 or 16 sequences reads the weights once either way. The cost model captures this:
`base_overhead` (weights read) is paid once per step; `decode_per_seq` is small. Batching amortizes
the base cost → throughput rises almost linearly with batch size until compute saturates.

## Why static batching is a bad baseline (on purpose)
A batch runs until its *longest* sequence finishes; nobody joins mid-batch. So:
- Slots freed by short requests sit idle.
- New arrivals wait for the whole batch → TTFT explodes under load (head-of-line blocking).
Continuous batching (Milestone 3) fixes both. This milestone produces the "before" numbers.

## Design choices
- **Virtual time:** SimBackend calls `clock.sleep_for(step_time)`. VirtualClock jumps; RealClock
  sleeps. The engine can't tell → same code for 1000-request experiments (milliseconds) and HTTP e2e.
- **Stateless fake tokens:** `token = hash(seed, seq_id, pos)`. Output is independent of batch
  composition and scheduling order, so changing the scheduler never changes the tokens. That makes
  correctness easy to check.
- **Output length via `max_tokens`:** the sim never emits EOS (like vLLM's `ignore_eos` benchmarks).
  loadgen controls lengths directly. EOS handling is tested with a scripted backend.
- **`step(batch, out&)` reuses the output buffer:** `clear()` keeps capacity, so steady state does no
  heap allocation. Same reason `SeqInput::tokens` is a `span` (view), not a `vector` (copy).
  Trading analogue: pre-allocated order/event buffers on the hot path.

## Your implementation order
1. `src/util/clock.cpp` → `ctest --preset debug -R Clock`
2. `src/engine/sequence.cpp` → `-R Sequence`
3. `src/backend/sim_backend.cpp` → `-R SimBackend`
4. `src/engine/static_engine.cpp` → `-R StaticEngine`
5. `./build/debug/loadgen 20 8 200 out.csv`. Try different rates and batch sizes and see where TTFT blows up.

Add your private members in the headers where marked `TODO(you)`.
