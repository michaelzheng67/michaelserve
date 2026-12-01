// TODO(you): implement. Stubs return "empty" values so tests fail instead of crashing.
//
// Things to decide:
//   - The free pool: which container gives O(1) take and O(1) give-back? Does it matter
//     *which* free block you hand out?
//   - Per-sequence state: the block table, plus whatever you need to know when the last
//     block is full.
//   - Lookup by SeqId: which map, and what does each lookup cost?
//   - invariants_hold(): how do you prove no block is both free and owned, or lost?
#include "michaelserve/block_manager.hpp"

namespace michaelserve {

BlockManager::BlockManager(BlockManagerConfig /*config*/) {}

std::int32_t BlockManager::blocks_needed(std::int32_t /*num_tokens*/) const { return 0; }

bool BlockManager::allocate(SeqId /*seq*/, std::int32_t /*num_tokens*/) { return false; }

bool BlockManager::append_slot(SeqId /*seq*/) { return false; }

void BlockManager::free(SeqId /*seq*/) {}

std::span<const BlockId> BlockManager::block_table(SeqId /*seq*/) const { return {}; }

bool BlockManager::has_seq(SeqId /*seq*/) const { return false; }

std::int32_t BlockManager::num_free_blocks() const { return 0; }

std::int32_t BlockManager::num_total_blocks() const { return 0; }

std::int32_t BlockManager::block_size() const { return 0; }

bool BlockManager::invariants_hold() const { return false; }

}  // namespace michaelserve
