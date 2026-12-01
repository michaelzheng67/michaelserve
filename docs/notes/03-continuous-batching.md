# 03 — Continuous batching

## The problem with static batching
A batch runs until its *longest* sequence finishes. Short requests free their slot early, but
nobody can use it, and new arrivals wait outside. Throughput caps out and TTFT explodes.

## The fix: re-form the batch every step (Orca, "iteration-level scheduling")
After every `backend.step()`, finished sequences leave and waiting ones join. Slots never sit
idle while there's work. One step can now mix **decodes** (running seqs) and **prefills**
(newly admitted seqs). Your per-sequence prefill/decode check already handles that.

## Two limits per step
- `max_num_seqs`: batch slots. In a real engine this is bounded by KV-cache memory
  (Milestone 4 makes that explicit).
- `max_tokens_per_step` (token budget): a 2000-token prompt makes its step expensive, and that
  delays the next token for *every* running sequence. The budget caps that stall.

## Policy choices made here
- **Decode first:** running sequences always get their token before anyone is admitted, so
  TPOT stays stable. (vLLM's original scheduler did prefill first, which favors TTFT.)
- **Strict FCFS:** stop admitting at the first request that doesn't fit, never skip ahead. That's
  fair, but a big prompt at the head can block small ones behind it (head-of-line blocking).
  Milestone 8 explores other policies.
- **Oversized prompts:** admitted alone if the batch would otherwise be empty, so they can't
  deadlock. Chunked prefill (Milestone 7) fixes this properly.

## What to expect in the experiment
Continuous batching should sustain much higher load before TTFT blows up. TPOT will be a bit
*worse*: prefills now share steps with decodes, making those steps slower. That trade-off is
what chunked prefill (Milestone 7) attacks.

## Trading analogy
Static batching = a matching engine that only processes orders in fixed auction rounds.
Continuous batching = a continuous limit order book: every tick, new orders enter and filled
ones leave.

## Your implementation order
1. Members + constructor (same pattern as the static engine).
2. Main loop: move arrivals into `waiting`; if idle, sleep until the next arrival.
3. Admission (decode first, then FCFS under both limits) → `-R ContinuousEngine.Single` passes.
4. Build inputs, step, append, remove finished → most tests pass.
5. `bench/run_experiment.sh continuous_vs_static`
