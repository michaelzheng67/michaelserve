#include "michaelserve/block_manager.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <vector>

namespace michaelserve {
namespace {

std::vector<BlockId> table(const BlockManager& bm, SeqId s) {
  const auto t = bm.block_table(s);
  return {t.begin(), t.end()};
}

TEST(BlockManager, BlocksNeededRoundsUp) {
  BlockManager bm({.num_blocks = 8, .block_size = 16});
  EXPECT_EQ(bm.blocks_needed(0), 0);
  EXPECT_EQ(bm.blocks_needed(1), 1);
  EXPECT_EQ(bm.blocks_needed(16), 1);
  EXPECT_EQ(bm.blocks_needed(17), 2);
  EXPECT_EQ(bm.blocks_needed(32), 2);
  EXPECT_EQ(bm.blocks_needed(33), 3);
}

TEST(BlockManager, StartsAllFree) {
  BlockManager bm({.num_blocks = 8, .block_size = 4});
  EXPECT_EQ(bm.num_total_blocks(), 8);
  EXPECT_EQ(bm.num_free_blocks(), 8);
  EXPECT_EQ(bm.block_size(), 4);
  EXPECT_FALSE(bm.has_seq(0));
  EXPECT_TRUE(bm.invariants_hold());
}

TEST(BlockManager, AllocateTakesCeilBlocks) {
  BlockManager bm({.num_blocks = 8, .block_size = 16});
  ASSERT_TRUE(bm.allocate(1, 33));
  EXPECT_TRUE(bm.has_seq(1));
  EXPECT_EQ(bm.block_table(1).size(), 3U);
  EXPECT_EQ(bm.num_free_blocks(), 5);
  EXPECT_TRUE(bm.invariants_hold());
}

TEST(BlockManager, AllocateIsAllOrNothing) {
  BlockManager bm({.num_blocks = 4, .block_size = 16});
  ASSERT_TRUE(bm.allocate(1, 48));      // 3 blocks
  EXPECT_FALSE(bm.allocate(2, 32));     // needs 2, only 1 free
  EXPECT_FALSE(bm.has_seq(2));
  EXPECT_EQ(bm.num_free_blocks(), 1);   // the failed call took nothing
  EXPECT_TRUE(bm.allocate(3, 16));      // exactly 1 still fits
  EXPECT_EQ(bm.num_free_blocks(), 0);
  EXPECT_TRUE(bm.invariants_hold());
}

TEST(BlockManager, AppendSlotTakesBlockOnlyAtBoundary) {
  BlockManager bm({.num_blocks = 8, .block_size = 4});
  ASSERT_TRUE(bm.allocate(1, 4));  // last block exactly full
  EXPECT_EQ(bm.block_table(1).size(), 1U);
  ASSERT_TRUE(bm.append_slot(1));  // token 5 -> new block
  EXPECT_EQ(bm.block_table(1).size(), 2U);
  for (int i = 0; i < 3; ++i) {    // tokens 6..8 fit in block 2
    ASSERT_TRUE(bm.append_slot(1));
    EXPECT_EQ(bm.block_table(1).size(), 2U);
  }
  ASSERT_TRUE(bm.append_slot(1));  // token 9 -> new block
  EXPECT_EQ(bm.block_table(1).size(), 3U);
  EXPECT_EQ(bm.num_free_blocks(), 5);
  EXPECT_TRUE(bm.invariants_hold());
}

// Blocks never move: growing a sequence only adds to the end of its table.
TEST(BlockManager, AppendKeepsExistingBlocks) {
  BlockManager bm({.num_blocks = 16, .block_size = 2});
  ASSERT_TRUE(bm.allocate(1, 3));
  ASSERT_TRUE(bm.allocate(2, 5));
  const auto before = table(bm, 1);
  for (int i = 0; i < 6; ++i) ASSERT_TRUE(bm.append_slot(1));
  const auto after = table(bm, 1);
  ASSERT_EQ(after.size(), 5U);
  EXPECT_TRUE(std::equal(before.begin(), before.end(), after.begin()));
}

// A failed append must not count the token: otherwise the seq's token count drifts away from
// what its blocks hold.
TEST(BlockManager, FailedAppendChangesNothing) {
  BlockManager bm({.num_blocks = 3, .block_size = 4});
  ASSERT_TRUE(bm.allocate(1, 8));  // 2 blocks, full
  ASSERT_TRUE(bm.allocate(2, 4));  // 1 block -> pool empty
  EXPECT_FALSE(bm.append_slot(1));
  EXPECT_EQ(bm.block_table(1).size(), 2U);
  EXPECT_EQ(bm.num_free_blocks(), 0);
  EXPECT_TRUE(bm.invariants_hold());

  bm.free(2);
  ASSERT_TRUE(bm.append_slot(1));  // token 9 -> block 3
  for (int i = 0; i < 3; ++i) EXPECT_TRUE(bm.append_slot(1)) << "tokens 10..12 fit in block 3";
  EXPECT_FALSE(bm.append_slot(1)) << "token 13 needs a 4th block";
}

TEST(BlockManager, FreeReturnsBlocksAndForgetsSeq) {
  BlockManager bm({.num_blocks = 8, .block_size = 4});
  ASSERT_TRUE(bm.allocate(1, 10));
  ASSERT_TRUE(bm.allocate(2, 4));
  bm.free(1);
  EXPECT_FALSE(bm.has_seq(1));
  EXPECT_TRUE(bm.has_seq(2));
  EXPECT_EQ(bm.num_free_blocks(), 7);
  EXPECT_TRUE(bm.invariants_hold());
}

TEST(BlockManager, FreedBlocksAreReused) {
  BlockManager bm({.num_blocks = 2, .block_size = 4});
  ASSERT_TRUE(bm.allocate(1, 8));
  bm.free(1);
  ASSERT_TRUE(bm.allocate(2, 8));
  const auto t = table(bm, 2);
  EXPECT_EQ(std::set<BlockId>(t.begin(), t.end()), (std::set<BlockId>{0, 1}));
  EXPECT_TRUE(bm.invariants_hold());
}

TEST(BlockManager, BlockIdsInRangeAndDisjoint) {
  BlockManager bm({.num_blocks = 10, .block_size = 4});
  ASSERT_TRUE(bm.allocate(1, 9));
  ASSERT_TRUE(bm.allocate(2, 12));
  ASSERT_TRUE(bm.allocate(3, 1));
  std::set<BlockId> seen;
  for (SeqId s : {1, 2, 3}) {
    for (BlockId b : bm.block_table(s)) {
      EXPECT_GE(b, 0);
      EXPECT_LT(b, 10);
      EXPECT_TRUE(seen.insert(b).second) << "block " << b << " owned twice";
    }
  }
  EXPECT_EQ(seen.size(), 7U);
}

// Property test: thousands of random allocate / append / free calls, checked after every one
// against a trivial model (seq -> token count). Fixed seed, so a failure reproduces exactly.
TEST(BlockManager, RandomOpsMatchModel) {
  constexpr std::int32_t kBlocks = 64;
  constexpr std::int32_t kBlockSize = 4;
  BlockManager bm({.num_blocks = kBlocks, .block_size = kBlockSize});
  const auto ceil_blocks = [](std::int32_t n) { return (n + kBlockSize - 1) / kBlockSize; };

  std::map<SeqId, std::int32_t> model;  // live seq -> tokens
  std::mt19937_64 rng(0);
  SeqId next_id = 0;
  int allocs_failed = 0, appends_failed = 0;

  for (int op = 0; op < 20000; ++op) {
    const int kind = std::uniform_int_distribution<int>(0, 9)(rng);
    std::int32_t used = 0;
    for (const auto& [s, n] : model) used += ceil_blocks(n);

    if (kind < 3 || model.empty()) {  // allocate
      const std::int32_t len = std::uniform_int_distribution<std::int32_t>(1, 40)(rng);
      const bool fits = ceil_blocks(len) <= kBlocks - used;
      ASSERT_EQ(bm.allocate(next_id, len), fits) << "op " << op;
      if (fits) model[next_id] = len; else ++allocs_failed;
      ++next_id;
    } else {
      auto it = model.begin();
      std::advance(it, std::uniform_int_distribution<std::size_t>(0, model.size() - 1)(rng));
      const SeqId s = it->first;
      if (kind < 8) {  // append
        const auto before = table(bm, s);
        const bool needs_block = it->second % kBlockSize == 0;
        const bool fits = !needs_block || used < kBlocks;
        ASSERT_EQ(bm.append_slot(s), fits) << "op " << op;
        if (fits) ++it->second; else ++appends_failed;
        const auto after = table(bm, s);
        ASSERT_TRUE(std::equal(before.begin(), before.end(), after.begin())) << "op " << op;
      } else {  // free
        bm.free(s);
        model.erase(it);
      }
    }

    ASSERT_TRUE(bm.invariants_hold()) << "op " << op;
    std::int32_t expect_used = 0;
    std::set<BlockId> owned;
    for (const auto& [s, n] : model) {
      ASSERT_TRUE(bm.has_seq(s));
      const auto t = bm.block_table(s);
      ASSERT_EQ(static_cast<std::int32_t>(t.size()), ceil_blocks(n)) << "op " << op;
      for (BlockId b : t) {
        ASSERT_TRUE(b >= 0 && b < kBlocks);
        ASSERT_TRUE(owned.insert(b).second) << "op " << op << ": block " << b << " owned twice";
      }
      expect_used += ceil_blocks(n);
    }
    ASSERT_EQ(bm.num_free_blocks(), kBlocks - expect_used) << "op " << op;
  }
  // Make sure the test actually hit the out-of-memory paths.
  EXPECT_GT(allocs_failed, 0);
  EXPECT_GT(appends_failed, 0);
}

}  // namespace
}  // namespace michaelserve
