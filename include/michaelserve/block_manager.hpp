#pragma once

#include <cstdint>
#include <span>

#include "michaelserve/types.hpp"

namespace michaelserve {

using BlockId = std::int32_t;

struct BlockManagerConfig {
  std::int32_t num_blocks = 1024;  // total KV memory, in blocks
  std::int32_t block_size = 16;    // tokens per block
};

// Paged KV cache bookkeeping (vLLM's PagedAttention idea). KV memory is a pool of fixed-size
// blocks; each sequence owns a *block table*: the list of block ids holding its tokens, in order.
// Blocks are allocated as a sequence grows and all returned when it finishes. No ref counts yet
// (Milestone 6 adds sharing). Not thread-safe: owned by the engine loop.
//
// Failure (out of blocks) is a normal outcome, so it's a return value. Misuse (unknown seq,
// double allocate) is a bug, so it's an assert.
class BlockManager {
 public:
  explicit BlockManager(BlockManagerConfig config);

  // Blocks needed to hold `num_tokens` tokens: ceil(num_tokens / block_size).
  [[nodiscard]] std::int32_t blocks_needed(std::int32_t num_tokens) const;

  // Start tracking `seq` with `num_tokens` tokens (its prompt). All-or-nothing: returns false and
  // changes nothing if there aren't enough free blocks. Precondition: `seq` not already tracked.
  [[nodiscard]] bool allocate(SeqId seq, std::int32_t num_tokens);

  // Make room for one more token in `seq`. Takes a new block only when the last block is full.
  // Returns false and changes nothing if that new block isn't available.
  [[nodiscard]] bool append_slot(SeqId seq);

  // Return all of `seq`'s blocks to the free pool and stop tracking it.
  void free(SeqId seq);

  // `seq`'s blocks in token order: token i lives in block_table[i / block_size].
  // Invalidated by any later call that modifies this BlockManager.
  [[nodiscard]] std::span<const BlockId> block_table(SeqId seq) const;

  [[nodiscard]] bool has_seq(SeqId seq) const;
  [[nodiscard]] std::int32_t num_free_blocks() const;
  [[nodiscard]] std::int32_t num_total_blocks() const;
  [[nodiscard]] std::int32_t block_size() const;

  // Every block is either free or in exactly one block table, never both, never neither; each
  // table has exactly blocks_needed(that seq's token count) blocks. Tests call this after every
  // operation. O(num_blocks): debug only, never on the hot path.
  [[nodiscard]] bool invariants_hold() const;

 private:
  // TODO(you): members.
};

}  // namespace michaelserve
