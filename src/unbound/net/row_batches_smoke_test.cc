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
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {
namespace {

constexpr std::size_t k_agents = 64;
constexpr std::uint32_t k_sets = 10;
constexpr std::uint32_t k_reversed_set = 5;
constexpr std::uint32_t k_late_set = 3;
constexpr std::int64_t k_set_stride = 1000;

/// Agent `id`'s row in set `set`; the set is recoverable from the score.
ScoreEntryData rowOf(std::uint64_t id, std::uint32_t set) {
    return {
        .agent_id = id,
        .kills = static_cast<std::int64_t>(id),
        .score = (static_cast<std::int64_t>(set) * k_set_stride) + static_cast<std::int64_t>(id),
        .name = std::string(k_max_player_name_bytes, static_cast<char>('a' + (id % 26)))};
}

void expectSameTable(std::vector<ScoreEntryData> const& a, std::vector<ScoreEntryData> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].agent_id, b[i].agent_id);
        EXPECT_EQ(a[i].score, b[i].score);
    }
}

TEST(RowBatchesSmokeTest, LossyReorderedStatsSetsKeepEachRowAtItsNewestArrival) {
    std::mt19937 rng(20261212);
    std::bernoulli_distribution drop(0.05);
    RowBatchAssembler<ScoreEntryData> assembler(&sameStatsRow);
    std::map<std::uint64_t, std::uint32_t> newest_arrived;  // agent -> newest set that delivered it
    std::vector<std::byte> late_batch;  // the first batch of set k_late_set, replayed later
    bool replayed = false;
    int completed = 0;
    int dropped = 0;

    for (std::uint32_t set = 1; set <= k_sets; ++set) {
        SCOPED_TRACE(set);
        std::vector<ScoreEntryData> rows;
        for (std::uint64_t id = 1; id <= k_agents; ++id) rows.push_back(rowOf(id, set));
        std::vector<std::vector<std::byte>> batches = encodeStatsBatches(rows, set);
        ASSERT_GT(batches.size(), 1U) << "the smoke needs a table that spans several batches";
        if (set == k_reversed_set) std::ranges::reverse(batches);
        if (set == k_late_set) late_batch = batches.front();

        for (std::vector<std::byte> const& dg : batches) {
            if (drop(rng)) {
                ++dropped;
                continue;
            }
            RowBatch<ScoreEntryData> const batch = decodeStatsBatch(dg);
            RowBatchOutcome const outcome = assembler.add(batch);
            ASSERT_NE(outcome, RowBatchOutcome::k_ignored);
            for (ScoreEntryData const& r : batch.rows) newest_arrived[r.agent_id] = set;
            if (set == k_late_set + 1 && !replayed) {
                // A batch of the previous set arrives after this set started: changes nothing.
                replayed = true;
                std::vector<ScoreEntryData> const before = assembler.table();
                EXPECT_EQ(assembler.add(decodeStatsBatch(late_batch)), RowBatchOutcome::k_ignored);
                expectSameTable(assembler.table(), before);
            }

            std::vector<ScoreEntryData> const& table = assembler.table();
            if (outcome == RowBatchOutcome::k_completed) {
                ++completed;
                // The completed set's batches again, and an earlier set's: nothing changes.
                std::vector<ScoreEntryData> const done = table;
                for (std::vector<std::byte> const& again : batches) {
                    EXPECT_EQ(assembler.add(decodeStatsBatch(again)), RowBatchOutcome::k_ignored);
                }
                if (!late_batch.empty() && set > k_late_set) {
                    EXPECT_EQ(assembler.add(decodeStatsBatch(late_batch)),
                              RowBatchOutcome::k_ignored);
                }
                expectSameTable(assembler.table(), done);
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
    EXPECT_TRUE(replayed);
    EXPECT_GT(completed, 0);
    EXPECT_GT(dropped, 0) << "the seeded draw should drop at least one batch";
}

// Roster and spawn-marker rows through their codecs, a lossy delivery (one set reversed) and one
// assembler each, while one agent leaves, one renames and one joiner without an agent id moves.

constexpr std::uint64_t k_leaver = 10;
constexpr std::uint32_t k_leave_set = 4;
constexpr std::uint64_t k_renamer = 20;
constexpr std::uint32_t k_rename_set = 6;
constexpr std::size_t k_sentinel_rows = 3;

/// The roster of `set`: agents 1..k_agents (k_leaver gone from k_leave_set on), each colour
/// naming the set; k_renamer's name changes at k_rename_set.
std::vector<AgentIdentity> rosterOf(std::uint32_t set) {
    std::vector<AgentIdentity> rows;
    for (std::uint64_t id = 1; id <= k_agents; ++id) {
        if (id == k_leaver && set >= k_leave_set) continue;
        std::string name(k_max_player_name_bytes, static_cast<char>('a' + (id % 26)));
        if (id == k_renamer && set >= k_rename_set) name = "renamed";
        rows.push_back({.agent_id = id,
                        .name = std::move(name),
                        .body_color = {static_cast<std::uint8_t>(set), 1, 2, 255},
                        .effect_color = {3, 4, static_cast<std::uint8_t>(id), 255}});
    }
    return rows;
}

/// The markers of `set`: k_agents rows, the first k_sentinel_rows without an agent id (the last
/// of them moving every set), the others' x naming the set; k_leaver gone from k_leave_set on.
std::vector<SpawnMarkerEntryData> markersOf(std::uint32_t set) {
    std::vector<SpawnMarkerEntryData> rows;
    for (std::uint64_t i = 1; i <= k_agents; ++i) {
        bool const sentinel = i <= k_sentinel_rows;
        if (i == k_leaver && set >= k_leave_set) continue;
        std::int64_t x =
            (static_cast<std::int64_t>(set) * k_set_stride) + static_cast<std::int64_t>(i);
        if (sentinel)
            x = i == k_sentinel_rows ? -static_cast<std::int64_t>(set)
                                     : -100 * static_cast<std::int64_t>(i);
        rows.push_back({.agent_id = sentinel ? k_unspawned_agent_id : i,
                        .team_id = static_cast<std::uint8_t>(i % 3),
                        .marker = {.x_mm = x, .y_mm = static_cast<std::int64_t>(i)}});
    }
    return rows;
}

bool sameRoster(AgentIdentity const& a, AgentIdentity const& b) {
    return a.agent_id == b.agent_id && a.name == b.name && a.body_color == b.body_color &&
           a.effect_color == b.effect_color;
}

bool sameMarker(SpawnMarkerEntryData const& a, SpawnMarkerEntryData const& b) {
    return a.agent_id == b.agent_id && a.team_id == b.team_id && a.marker.x_mm == b.marker.x_mm &&
           a.marker.y_mm == b.marker.y_mm && a.marker.dir_x_milli == b.marker.dir_x_milli &&
           a.marker.dir_y_milli == b.marker.dir_y_milli && a.marker.suit == b.marker.suit;
}

/// Delivers sets 1..k_sets of one kind and checks the assembler's table after every batch.
/// `rows_of(set)` gives a set's rows, `encode`/`decode` the codec, `same_row` the kind's
/// same...Row and `equal` field equality. On completion the table holds exactly the set's rows
/// (each matched once by same_row and equal in every field); otherwise a row whose entry arrived
/// since the last completed set equals that entry's newest arrival, and every other row is the
/// last completed set's (so at most one completed set old).
template <class Row, class RowsOf, class Encode, class Decode>
void deliverSets(RowsOf rows_of, Encode encode, Decode decode,
                 bool (*same_row)(Row const&, Row const&), bool (*equal)(Row const&, Row const&),
                 std::size_t max_datagram_bytes) {
    std::mt19937 rng(20261213);
    std::bernoulli_distribution drop(0.05);
    RowBatchAssembler<Row> assembler(same_row);
    std::vector<Row> since_completion;  // every row delivered since the last completed set
    std::vector<Row> last_completed;    // the rows of the last completed set
    int completed = 0;
    int dropped = 0;
    for (std::uint32_t set = 1; set <= k_sets; ++set) {
        SCOPED_TRACE(set);
        std::vector<Row> const rows = rows_of(set);
        std::vector<std::vector<std::byte>> batches = encode(rows, set, max_datagram_bytes);
        ASSERT_GE(batches.size(), 3U) << "each set must span at least three batches";
        if (set == k_reversed_set) std::ranges::reverse(batches);
        for (std::vector<std::byte> const& dg : batches) {
            if (drop(rng)) {
                ++dropped;
                continue;
            }
            RowBatch<Row> const batch = decode(dg);
            RowBatchOutcome const outcome = assembler.add(batch);
            ASSERT_NE(outcome, RowBatchOutcome::k_ignored);
            std::vector<Row> const& table = assembler.table();
            if (outcome == RowBatchOutcome::k_completed) {
                ++completed;
                ASSERT_EQ(table.size(), rows.size());
                for (Row const& want : rows) {
                    EXPECT_EQ(std::ranges::count_if(
                                  table, [&](Row const& r) { return same_row(r, want); }),
                              1);
                    EXPECT_EQ(
                        std::ranges::count_if(table, [&](Row const& r) { return equal(r, want); }),
                        1);
                }
                since_completion.clear();
                last_completed = rows;
                continue;
            }
            since_completion.insert(since_completion.end(), batch.rows.begin(), batch.rows.end());
            for (Row const& r : table) {
                // The newest delivered row of the same entry, if any arrived since completion.
                auto const newest =
                    std::ranges::find_if(since_completion.rbegin(), since_completion.rend(),
                                         [&](Row const& d) { return same_row(d, r); });
                if (newest != since_completion.rend()) {
                    EXPECT_TRUE(equal(r, *newest)) << "a merged row is its entry's newest arrival";
                } else {
                    EXPECT_TRUE(std::ranges::any_of(last_completed, [&](Row const& p) {
                        return equal(p, r);
                    })) << "a row not merged since is the last completed set's";
                }
            }
        }
    }
    EXPECT_GT(completed, 0);
    EXPECT_GT(dropped, 0) << "the seeded draw should drop at least one batch";
}

/// A datagram size that holds `rows` of the largest rows (the smoke asserts it cuts each set
/// into at least three batches).
constexpr std::size_t datagramFor(std::size_t row_max_bytes, std::size_t rows) {
    return k_row_batch_header_max_bytes + (rows * row_max_bytes);
}

TEST(RowBatchesSmokeTest, LossyRosterSetsWithALeaverAndARenameConverge) {
    deliverSets<AgentIdentity>(
        rosterOf,
        [](std::vector<AgentIdentity> const& rows, std::uint32_t set, std::size_t max) {
            return encodeRosterBatches(rows, set, max);
        },
        [](std::vector<std::byte> const& dg) { return decodeRosterBatch(dg); }, &sameRosterRow,
        &sameRoster, datagramFor(k_roster_row_max_bytes, 20));
}

TEST(RowBatchesSmokeTest, LossyMarkerSetsWithALeaverAndAMovingJoinerWithoutAnIdConverge) {
    deliverSets<SpawnMarkerEntryData>(
        markersOf,
        [](std::vector<SpawnMarkerEntryData> const& rows, std::uint32_t set, std::size_t max) {
            return encodeSpawnMarkerBatches(rows, set, max);
        },
        [](std::vector<std::byte> const& dg) { return decodeSpawnMarkerBatch(dg); },
        &sameSpawnMarkerRow, &sameMarker, datagramFor(k_spawn_marker_row_max_bytes, 2));
}

}  // namespace
}  // namespace unbound
