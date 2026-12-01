# 04 — Paged KV block manager

## The problem
Every token a sequence has seen leaves behind K and V vectors (the KV cache) that later steps
reuse. Pre-vLLM servers reserved one contiguous slab per request sized for `max_tokens`. Most
requests stop early, so 60–80% of KV memory sat reserved but unused, which capped batch size.

## The fix: pages (vLLM, "PagedAttention")
Same idea as OS virtual memory. KV memory is a pool of fixed-size **blocks** (16 tokens each).
Each sequence has a **block table**: the list of block ids holding its tokens, in order.
Token `i` lives in `block_table[i / block_size]` at slot `i % block_size`.
- Blocks don't need to be contiguous, so there's no external fragmentation.
- The only waste is the unused tail of each sequence's last block (< 1 block per sequence).
- A sequence takes a new block only when its last one fills up.

## Operations
| Call | When the engine calls it | Cost |
|---|---|---|
| `allocate(seq, prompt_len)` | admitting a request | ceil(prompt_len / 16) blocks, all-or-nothing |
| `append_slot(seq)` | before each decode token | a new block every 16th call, otherwise nothing |
| `free(seq)` | sequence finished | returns all its blocks |

Running out of blocks is a normal outcome (return `false`), not an error. Milestone 5 decides
what to do about it (preemption).

## Design questions for you
- Free pool: you need O(1) take and give-back. Does it matter *which* free block you hand out?
- Per-sequence state: what do you need beyond the table to know when the last block is full?
- Invariant: every block is free XOR owned by exactly one sequence. How do you check that?

## Trading-systems parallel
This is a fixed-size object pool: the same thing as an order-book node pool or a message
buffer pool. Preallocate everything, recycle through a free list, never call `malloc` on the
hot path.
