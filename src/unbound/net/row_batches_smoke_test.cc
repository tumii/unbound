/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Stats rows through encodeStatsBatches, a lossy reordering delivery and a RowBatchAssembler: the
// client's table is a set's rows whenever that set completes, and otherwise every row is the
// newest of that agent's rows that arrived.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/row_batches.hpp"

namespace unbound {
namespace {

constexpr std::size_t k_agents = 64;
constexpr std::uint32_t k_sets = 10;
constexpr std::uint32_t k_reversed_set = 5;
constexpr std::int64_t k_set_stride = 1000;

/// Agent `id`'s row in set `set`; the set is recoverable from the score.
ScoreEntryData rowOf(std::uint64_t id, std::uint32_t set) {
    return {
        .agent_id = id,
        .kills = static_cast<std::int64_t>(id),
        .score = (static_cast<std::int64_t>(set) * k_set_stride) + static_cast<std::int64_t>(id),
        .name = std::string(k_max_player_name_bytes, static_cast<char>('a' + (id % 26)))};
}

TEST(RowBatchesSmokeTest, LossyReorderedStatsSetsKeepEachRowAtItsNewestArrival) {
    std::mt19937 rng(20261212);
    std::bernoulli_distribution drop(0.05);
    RowBatchAssembler<ScoreEntryData> assembler(&sameStatsRow);
    std::map<std::uint64_t, std::uint32_t> newest_arrived;  // agent -> newest set that delivered it
    int completed = 0;
    int dropped = 0;

    for (std::uint32_t set = 1; set <= k_sets; ++set) {
        SCOPED_TRACE(set);
        std::vector<ScoreEntryData> rows;
        for (std::uint64_t id = 1; id <= k_agents; ++id) rows.push_back(rowOf(id, set));
        std::vector<std::vector<std::byte>> batches = encodeStatsBatches(rows, set);
        ASSERT_GT(batches.size(), 1U) << "the smoke needs a table that spans several batches";
        if (set == k_reversed_set) std::ranges::reverse(batches);

        for (std::vector<std::byte> const& dg : batches) {
            if (drop(rng)) {
                ++dropped;
                continue;
            }
            RowBatch<ScoreEntryData> const batch = decodeStatsBatch(dg);
            RowBatchOutcome const outcome = assembler.add(batch);
            ASSERT_NE(outcome, RowBatchOutcome::k_ignored);
            for (ScoreEntryData const& r : batch.rows) newest_arrived[r.agent_id] = set;

            std::vector<ScoreEntryData> const& table = assembler.table();
            if (outcome == RowBatchOutcome::k_completed) {
                ++completed;
                // As a set by agent id: rows first seen in an earlier set keep their place.
                std::vector<ScoreEntryData> sorted = table;
                std::ranges::sort(sorted, {}, &ScoreEntryData::agent_id);
                ASSERT_EQ(sorted.size(), rows.size());
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    EXPECT_EQ(sorted[i].agent_id, rows[i].agent_id);
                    EXPECT_EQ(sorted[i].score, rows[i].score);
                }
                continue;
            }
            for (ScoreEntryData const& r : table) {
                std::uint32_t const row_set = static_cast<std::uint32_t>(r.score / k_set_stride);
                EXPECT_EQ(row_set, newest_arrived.at(r.agent_id)) << r.agent_id;
            }
        }
    }
    EXPECT_GT(completed, 0);
    EXPECT_GT(dropped, 0) << "the seeded draw should drop at least one batch";
}

}  // namespace
}  // namespace unbound
