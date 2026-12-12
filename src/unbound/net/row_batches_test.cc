/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/row_batches.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {
namespace {

using Datagram = std::vector<std::byte>;
using Batches = std::vector<Datagram>;

constexpr MessageType k_type = MessageType::k_stats_batch;
constexpr std::size_t k_row_size = 3;

/// `n` rows of k_row_size bytes, each row distinct.
std::vector<Datagram> fixedRows(std::size_t n) {
    std::vector<Datagram> rows;
    for (std::size_t i = 0; i < n; ++i) {
        rows.push_back({static_cast<std::byte>(i), static_cast<std::byte>(i >> 8U), std::byte{7}});
    }
    return rows;
}

/// The rows of every batch, in index order, cut at k_row_size; checks the header fields agree.
std::vector<Datagram> unpackFixedRows(Batches const& batches, std::uint32_t set) {
    std::vector<Datagram> rows;
    for (std::size_t i = 0; i < batches.size(); ++i) {
        RowBatchHeader const h = readRowBatchHeader(batches[i], k_type);
        EXPECT_EQ(h.set, set);
        EXPECT_EQ(h.index, i);
        EXPECT_EQ(h.count, batches.size());
        EXPECT_EQ(batches[i].size(), h.rows_offset + (h.row_count * k_row_size));
        for (std::size_t r = 0; r < h.row_count; ++r) {
            auto const begin =
                batches[i].begin() + static_cast<std::ptrdiff_t>(h.rows_offset + (r * k_row_size));
            rows.emplace_back(begin, begin + static_cast<std::ptrdiff_t>(k_row_size));
        }
    }
    return rows;
}

/// Bytes before the rows of a batch of `set`, read from a batch with no rows.
std::size_t headerBytes(std::uint32_t set) {
    std::vector<Datagram> const none;
    return readRowBatchHeader(packRowBatches(k_type, set, none, k_max_whole_payload_bytes).at(0),
                              k_type)
        .rows_offset;
}

// --- packRowBatches ---

TEST(PackRowBatchesTest, NoRowsGiveOneBatchWithNoRows) {
    std::vector<Datagram> const none;
    Batches const batches = packRowBatches(k_type, 4, none, k_max_whole_payload_bytes);
    ASSERT_EQ(batches.size(), 1U);
    RowBatchHeader const h = readRowBatchHeader(batches[0], k_type);
    EXPECT_EQ(h.set, 4U);
    EXPECT_EQ(h.index, 0);
    EXPECT_EQ(h.count, 1);
    EXPECT_EQ(h.row_count, 0);
    EXPECT_EQ(h.rows_offset, batches[0].size());
    EXPECT_LE(h.rows_offset, k_row_batch_header_max_bytes);
}

TEST(PackRowBatchesTest, OneRowGivesOneBatchCarryingIt) {
    Batches const batches = packRowBatches(k_type, 1, fixedRows(1), k_max_whole_payload_bytes);
    ASSERT_EQ(batches.size(), 1U);
    EXPECT_EQ(unpackFixedRows(batches, 1), fixedRows(1));
}

TEST(PackRowBatchesTest, RowsThatFillTheDatagramExactlyStayInOneBatch) {
    std::size_t const exact = headerBytes(0) + (4 * k_row_size);
    Batches const batches = packRowBatches(k_type, 0, fixedRows(4), exact);
    ASSERT_EQ(batches.size(), 1U);
    EXPECT_EQ(batches[0].size(), exact);
    EXPECT_EQ(unpackFixedRows(batches, 0), fixedRows(4));
}

TEST(PackRowBatchesTest, OneByteLessSplitsTheRows) {
    std::size_t const max = headerBytes(0) + (4 * k_row_size) - 1;
    Batches const batches = packRowBatches(k_type, 0, fixedRows(4), max);
    EXPECT_EQ(batches.size(), 2U);
    for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
    EXPECT_EQ(unpackFixedRows(batches, 0), fixedRows(4));
}

TEST(PackRowBatchesTest, TheMostRowsSplitWithinTheDatagramLimitInOrder) {
    std::size_t const max = k_row_batch_header_max_bytes + (10 * k_row_size);
    for (std::uint32_t const set : {std::uint32_t{0}, UINT32_MAX}) {
        SCOPED_TRACE(set);
        Batches const batches = packRowBatches(k_type, set, fixedRows(k_max_rows_per_set), max);
        EXPECT_GT(batches.size(), 1U);
        for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
        EXPECT_EQ(unpackFixedRows(batches, set), fixedRows(k_max_rows_per_set));
    }
}

TEST(PackRowBatchesTest, SetRoundTripsAtZeroAndUint32Max) {
    for (std::uint32_t const set : {std::uint32_t{0}, UINT32_MAX}) {
        EXPECT_EQ(headerBytes(set),
                  packRowBatches(k_type, set, std::vector<Datagram>{}, k_max_whole_payload_bytes)[0]
                      .size());
        Batches const batches =
            packRowBatches(k_type, set, fixedRows(2), k_max_whole_payload_bytes);
        EXPECT_EQ(readRowBatchHeader(batches.at(0), k_type).set, set);
    }
}

// --- readRowBatchHeader rejections ---

/// A valid one-row batch of set 0 (layout: type 0, set 1, index 2, count 3, row_count 4).
Datagram validBatch() {
    return packRowBatches(k_type, 0, fixedRows(1), k_max_whole_payload_bytes).at(0);
}

TEST(ReadRowBatchHeaderTest, RejectsAnotherType) {
    EXPECT_THROW((void)readRowBatchHeader(validBatch(), MessageType::k_stats), std::runtime_error);
}

TEST(ReadRowBatchHeaderTest, RejectsADatagramEndingInsideTheHeader) {
    Datagram const dg = validBatch();
    for (std::size_t len = 0; len < headerBytes(0); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW(
            (void)readRowBatchHeader(
                Datagram(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len)), k_type),
            std::runtime_error);
    }
}

TEST(ReadRowBatchHeaderTest, RejectsAMalformedSetVarint) {
    Datagram dg = validBatch();
    dg.insert(dg.begin() + 1, 10, std::byte{0x80});
    EXPECT_THROW((void)readRowBatchHeader(dg, k_type), std::runtime_error);
}

TEST(ReadRowBatchHeaderTest, RejectsASetAboveUint32Max) {
    Datagram dg{static_cast<std::byte>(k_type)};
    appendVarint(dg, std::uint64_t{UINT32_MAX} + 1);
    Datagram const valid = validBatch();
    dg.insert(dg.end(), valid.begin() + 2, valid.end());
    EXPECT_THROW((void)readRowBatchHeader(dg, k_type), std::runtime_error);
}

TEST(ReadRowBatchHeaderTest, RejectsCountZero) {
    Datagram dg = validBatch();
    dg.at(3) = std::byte{0};
    EXPECT_THROW((void)readRowBatchHeader(dg, k_type), std::runtime_error);
}

TEST(ReadRowBatchHeaderTest, RejectsAnIndexEqualToCount) {
    Datagram dg = validBatch();
    dg.at(2) = dg.at(3);
    EXPECT_THROW((void)readRowBatchHeader(dg, k_type), std::runtime_error);
}

// --- encodeStatsBatches / decodeStatsBatch ---

ScoreEntryData statsRow(std::uint64_t id, std::int64_t score) {
    return {.agent_id = id,
            .kills = 2,
            .deaths = 1,
            .damage_dealt = 300,
            .damage_taken = 40,
            .top_speed_mm_s = 9000,
            .captures = 1,
            .returns = 0,
            .score = score,
            .team_id = 1,
            .role = PlayerRole::k_flex,
            .name = "pilot " + std::to_string(id),
            .present = true};
}

void expectSameRow(ScoreEntryData const& a, ScoreEntryData const& b) {
    EXPECT_EQ(a.agent_id, b.agent_id);
    EXPECT_EQ(a.kills, b.kills);
    EXPECT_EQ(a.deaths, b.deaths);
    EXPECT_EQ(a.damage_dealt, b.damage_dealt);
    EXPECT_EQ(a.damage_taken, b.damage_taken);
    EXPECT_EQ(a.top_speed_mm_s, b.top_speed_mm_s);
    EXPECT_EQ(a.captures, b.captures);
    EXPECT_EQ(a.returns, b.returns);
    EXPECT_EQ(a.score, b.score);
    EXPECT_EQ(a.team_id, b.team_id);
    EXPECT_EQ(a.role, b.role);
    EXPECT_EQ(a.name, b.name);
    EXPECT_EQ(a.present, b.present);
}

/// Every row of every batch, in index order, checking the batches' header fields agree.
std::vector<ScoreEntryData> decodeAll(Batches const& batches, std::uint32_t set) {
    std::vector<ScoreEntryData> rows;
    for (std::size_t i = 0; i < batches.size(); ++i) {
        RowBatch<ScoreEntryData> const b = decodeStatsBatch(batches[i]);
        EXPECT_EQ(b.set, set);
        EXPECT_EQ(b.index, i);
        EXPECT_EQ(b.count, batches.size());
        rows.insert(rows.end(), b.rows.begin(), b.rows.end());
    }
    return rows;
}

std::vector<ScoreEntryData> statsRows(std::size_t n) {
    std::vector<ScoreEntryData> rows;
    for (std::size_t i = 0; i < n; ++i)
        rows.push_back(statsRow(i + 1, static_cast<std::int64_t>(i)));
    return rows;
}

TEST(StatsBatchesTest, TheMostRowsRoundTrip) {
    std::vector<ScoreEntryData> const rows = statsRows(k_max_rows_per_set);
    std::vector<ScoreEntryData> const decoded = decodeAll(encodeStatsBatches(rows, 9), 9);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) expectSameRow(decoded[i], rows[i]);
}

TEST(StatsBatchesTest, RowsPastTheMostAreDropped) {
    std::vector<ScoreEntryData> const rows = statsRows(k_max_rows_per_set + 1);
    std::vector<ScoreEntryData> const decoded = decodeAll(encodeStatsBatches(rows, 9), 9);
    ASSERT_EQ(decoded.size(), k_max_rows_per_set);
    for (std::size_t i = 0; i < decoded.size(); ++i) expectSameRow(decoded[i], rows[i]);
}

/// A row whose every field takes its longest encoding (or `low` for the minima).
ScoreEntryData extremeRow(bool low) {
    constexpr std::int64_t k_lo = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_hi = std::numeric_limits<std::int64_t>::max();
    std::int64_t const v = low ? k_lo : k_hi;
    return {.agent_id = low ? 0 : std::numeric_limits<std::uint64_t>::max(),
            .kills = v,
            .deaths = v,
            .damage_dealt = v,
            .damage_taken = v,
            .top_speed_mm_s = low ? std::numeric_limits<std::int32_t>::min()
                                  : std::numeric_limits<std::int32_t>::max(),
            .captures = v,
            .returns = v,
            .score = v,
            .team_id = low ? std::uint8_t{0} : std::uint8_t{255},
            .role = static_cast<PlayerRole>(low ? 0 : k_player_role_count - 1),
            .name = std::string(low ? 0 : k_max_player_name_bytes, 'x'),
            .present = !low};
}

TEST(StatsBatchesTest, ExtremeAndNegativeValuesRoundTripAtTheSmallestAllowedDatagram) {
    std::size_t const max = k_row_batch_header_max_bytes + k_stats_row_max_bytes;
    std::vector<ScoreEntryData> rows{extremeRow(false), extremeRow(true), extremeRow(false)};
    rows.push_back(statsRow(5, -7));
    rows.back().kills = -1;
    rows.back().top_speed_mm_s = -1;
    Batches const batches = encodeStatsBatches(rows, UINT32_MAX, max);
    for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
    std::vector<ScoreEntryData> const decoded = decodeAll(batches, UINT32_MAX);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) expectSameRow(decoded[i], rows[i]);
}

/// A one-row k_stats_batch datagram built from the documented layout, with each part overridable.
struct RawRow {
    Datagram agent_id;  // the agent id varint
    std::int64_t top_speed = 0;
    int role = 0;
    int present = 1;
    std::size_t name_length = 3;
};

Datagram rawStatsBatch(RawRow const& r) {
    Datagram dg{static_cast<std::byte>(MessageType::k_stats_batch)};
    appendVarint(dg, 1);         // set
    dg.push_back(std::byte{0});  // index
    dg.push_back(std::byte{1});  // count
    dg.push_back(std::byte{1});  // row_count
    if (r.agent_id.empty()) {
        appendVarint(dg, 42);
    } else {
        dg.insert(dg.end(), r.agent_id.begin(), r.agent_id.end());
    }
    for (int i = 0; i < 4; ++i) appendZigzagVarint(dg, i);  // kills .. damage_taken
    appendZigzagVarint(dg, r.top_speed);
    for (int i = 0; i < 3; ++i) appendZigzagVarint(dg, i);  // captures, returns, score
    dg.push_back(std::byte{2});                             // team
    dg.push_back(static_cast<std::byte>(r.role));
    dg.push_back(static_cast<std::byte>(r.present));
    dg.push_back(static_cast<std::byte>(r.name_length));
    for (std::size_t i = 0; i < r.name_length; ++i) dg.push_back(std::byte{'a'});
    return dg;
}

TEST(DecodeStatsBatchTest, ReadsARowBuiltFromTheDocumentedLayout) {
    RowBatch<ScoreEntryData> const b = decodeStatsBatch(rawStatsBatch({.top_speed = -5}));
    EXPECT_EQ(b.set, 1U);
    ASSERT_EQ(b.rows.size(), 1U);
    EXPECT_EQ(b.rows[0].agent_id, 42U);
    EXPECT_EQ(b.rows[0].top_speed_mm_s, -5);
    EXPECT_EQ(b.rows[0].score, 2);
    EXPECT_EQ(b.rows[0].team_id, 2);
    EXPECT_EQ(b.rows[0].name, "aaa");
}

TEST(DecodeStatsBatchTest, IgnoresBytesAfterTheLastRow) {
    Datagram dg = rawStatsBatch({});
    dg.push_back(std::byte{0xAB});
    EXPECT_EQ(decodeStatsBatch(dg).rows.size(), 1U);
}

TEST(DecodeStatsBatchTest, RejectsABadHeader) {
    Datagram dg = rawStatsBatch({});
    dg.at(0) = static_cast<std::byte>(MessageType::k_stats);
    EXPECT_THROW((void)decodeStatsBatch(dg), std::runtime_error);
}

TEST(DecodeStatsBatchTest, RejectsTruncationInsideARow) {
    Datagram const dg = rawStatsBatch({});
    std::size_t const rows_offset = readRowBatchHeader(dg, MessageType::k_stats_batch).rows_offset;
    for (std::size_t len = rows_offset; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeStatsBatch(
                         Datagram(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

TEST(DecodeStatsBatchTest, RejectsAMalformedVarint) {
    Datagram eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});
    EXPECT_THROW((void)decodeStatsBatch(rawStatsBatch({.agent_id = eleven})), std::runtime_error);
}

TEST(DecodeStatsBatchTest, RejectsARoleOutsideTheRoles) {
    EXPECT_NO_THROW((void)decodeStatsBatch(rawStatsBatch({.role = k_player_role_count - 1})));
    EXPECT_THROW((void)decodeStatsBatch(rawStatsBatch({.role = k_player_role_count})),
                 std::runtime_error);
}

TEST(DecodeStatsBatchTest, RejectsAPresentByteAboveOne) {
    EXPECT_FALSE(decodeStatsBatch(rawStatsBatch({.present = 0})).rows.at(0).present);
    EXPECT_THROW((void)decodeStatsBatch(rawStatsBatch({.present = 2})), std::runtime_error);
}

TEST(DecodeStatsBatchTest, RejectsANameLongerThanTheMaximum) {
    EXPECT_NO_THROW(
        (void)decodeStatsBatch(rawStatsBatch({.name_length = k_max_player_name_bytes})));
    EXPECT_THROW(
        (void)decodeStatsBatch(rawStatsBatch({.name_length = k_max_player_name_bytes + 1})),
        std::runtime_error);
}

TEST(DecodeStatsBatchTest, RejectsATopSpeedOutsideInt32) {
    constexpr std::int64_t k_min = std::numeric_limits<std::int32_t>::min();
    constexpr std::int64_t k_max = std::numeric_limits<std::int32_t>::max();
    EXPECT_THROW((void)decodeStatsBatch(rawStatsBatch({.top_speed = k_max + 1})),
                 std::runtime_error);
    EXPECT_THROW((void)decodeStatsBatch(rawStatsBatch({.top_speed = k_min - 1})),
                 std::runtime_error);
}

TEST(SameStatsRowTest, ComparesOnlyTheAgentId) {
    EXPECT_TRUE(sameStatsRow(statsRow(3, 1), statsRow(3, 99)));
    EXPECT_FALSE(sameStatsRow(statsRow(3, 1), statsRow(4, 1)));
}

// --- RowBatchAssembler ---

using Assembler = RowBatchAssembler<ScoreEntryData>;

RowBatch<ScoreEntryData> batch(std::uint32_t set, int index, int count,
                               std::vector<ScoreEntryData> rows) {
    return {.set = set,
            .index = static_cast<std::uint8_t>(index),
            .count = static_cast<std::uint8_t>(count),
            .rows = std::move(rows)};
}

/// The table as (agent id, score) pairs, in table order.
std::vector<std::pair<std::uint64_t, std::int64_t>> ids(Assembler const& a) {
    std::vector<std::pair<std::uint64_t, std::int64_t>> out;
    for (ScoreEntryData const& r : a.table()) out.emplace_back(r.agent_id, r.score);
    return out;
}

using Ids = std::vector<std::pair<std::uint64_t, std::int64_t>>;

/// Feeds set `set` as batches {1,2}, {3} (and the indices `skip` left out).
void feedThreeRowSet(Assembler& a, std::uint32_t set, std::int64_t score, int skip = -1) {
    if (skip != 0) {
        (void)a.add(batch(set, 0, 2, {statsRow(1, score), statsRow(2, score)}));
    }
    if (skip != 1) (void)a.add(batch(set, 1, 2, {statsRow(3, score)}));
}

TEST(RowBatchAssemblerTest, StartsEmpty) {
    Assembler const a(&sameStatsRow);
    EXPECT_TRUE(a.table().empty());
}

TEST(RowBatchAssemblerTest, ACompleteSetInOrderGivesItsRows) {
    Assembler a(&sameStatsRow);
    EXPECT_EQ(a.add(batch(1, 0, 2, {statsRow(1, 10), statsRow(2, 10)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(3, 10)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {2, 10}, {3, 10}}));
}

TEST(RowBatchAssemblerTest, ACompleteSetReversedGivesItsRowsInOrderOfFirstAppearance) {
    Assembler a(&sameStatsRow);
    EXPECT_EQ(a.add(batch(1, 2, 3, {statsRow(5, 10)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(1, 1, 3, {statsRow(3, 10)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(1, 0, 3, {statsRow(1, 10)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{5, 10}, {3, 10}, {1, 10}}));
}

TEST(RowBatchAssemblerTest, ALostBatchKeepsThePreviousRowsOfThatBatchAndPrunesNothing) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 1, 10);
    feedThreeRowSet(a, 2, 20, /*skip=*/1);
    EXPECT_EQ(ids(a), (Ids{{1, 20}, {2, 20}, {3, 10}}));
}

TEST(RowBatchAssemblerTest, TheNextCompleteSetPrunesAnAgentThatLeft) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 1, 10);
    (void)a.add(batch(2, 0, 2, {statsRow(1, 20)}));
    EXPECT_EQ(a.add(batch(2, 1, 2, {statsRow(3, 20)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 20}, {3, 20}}));
}

TEST(RowBatchAssemblerTest, ADuplicateIndexIsIgnoredWithTheTableUnchanged) {
    Assembler a(&sameStatsRow);
    (void)a.add(batch(1, 0, 2, {statsRow(1, 10)}));
    EXPECT_EQ(a.add(batch(1, 0, 2, {statsRow(1, 99), statsRow(7, 99)})),
              RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 10}}));
}

TEST(RowBatchAssemblerTest, AMismatchedCountIsIgnoredWithTheTableUnchanged) {
    Assembler a(&sameStatsRow);
    (void)a.add(batch(1, 0, 2, {statsRow(1, 10)}));
    EXPECT_EQ(a.add(batch(1, 1, 3, {statsRow(1, 99), statsRow(7, 99)})),
              RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 10}}));
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(2, 10)})), RowBatchOutcome::k_completed);
}

TEST(RowBatchAssemblerTest, ABatchOfAnOlderSetAfterANewerStartedIsIgnored) {
    Assembler a(&sameStatsRow);
    (void)a.add(batch(2, 0, 2, {statsRow(1, 20)}));
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(3, 10)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 20}}));
}

TEST(RowBatchAssemblerTest, ANewerSetStartingKeepsTheIncompleteOlderRowsUntilItCompletes) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 1, 10, /*skip=*/1);  // set 1 incomplete: rows 1, 2
    EXPECT_EQ(a.add(batch(2, 1, 2, {statsRow(3, 20)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {2, 10}, {3, 20}}));
    EXPECT_EQ(a.add(batch(2, 0, 2, {statsRow(1, 20)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 20}, {3, 20}}));
}

TEST(RowBatchAssemblerTest, AfterRestartALowerSetIsCollected) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 50, 10);
    a.restart();
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {2, 10}, {3, 10}}));
    EXPECT_EQ(a.add(batch(1, 0, 1, {statsRow(2, 1)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{2, 1}}));
}

TEST(RowBatchAssemblerTest, AfterRestartTheCompletedSetIsCollectedAgain) {
    Assembler a(&sameStatsRow);
    EXPECT_EQ(a.add(batch(3, 0, 1, {statsRow(1, 30)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(a.add(batch(3, 0, 1, {statsRow(2, 30)})), RowBatchOutcome::k_ignored);
    a.restart();
    EXPECT_EQ(a.add(batch(3, 0, 1, {statsRow(2, 30)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{2, 30}}));
}

TEST(RowBatchAssemblerTest, AnEmptySingleBatchCompletesAndEmptiesTheTable) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 1, 10);
    EXPECT_EQ(a.add(batch(2, 0, 1, {})), RowBatchOutcome::k_completed);
    EXPECT_TRUE(a.table().empty());
}

TEST(RowBatchAssemblerTest, AfterACompletedSetAnOlderSingleBatchSetIsIgnored) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 5, 50);
    EXPECT_EQ(a.add(batch(4, 0, 1, {statsRow(1, 40), statsRow(9, 40)})),
              RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 50}, {2, 50}, {3, 50}}));
}

TEST(RowBatchAssemblerTest, AfterACompletedSetAnOlderMultiBatchSetIsIgnored) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 5, 50);
    EXPECT_EQ(a.add(batch(4, 1, 2, {statsRow(3, 40)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(a.add(batch(4, 0, 2, {statsRow(1, 40)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 50}, {2, 50}, {3, 50}}));
}

TEST(RowBatchAssemblerTest, ADuplicateOfTheCompletedSetIsIgnoredAndCompletesNoSecondTime) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 5, 50);
    EXPECT_EQ(a.add(batch(5, 1, 2, {statsRow(3, 50)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(a.add(batch(5, 0, 2, {statsRow(1, 50), statsRow(2, 50)})),
              RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 50}, {2, 50}, {3, 50}}));
}

TEST(RowBatchAssemblerTest, TheSetAfterACompletedOneIsCollected) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 5, 50);
    (void)a.add(batch(5, 0, 2, {statsRow(1, 50)}));  // a duplicate in between
    EXPECT_EQ(a.add(batch(6, 0, 2, {statsRow(1, 60), statsRow(2, 60)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(6, 1, 2, {statsRow(3, 60)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 60}, {2, 60}, {3, 60}}));
}

TEST(RowBatchAssemblerTest, AnIndexAtOrAboveCountStartingANewSetChangesNothing) {
    Assembler a(&sameStatsRow);
    feedThreeRowSet(a, 1, 10, /*skip=*/1);  // set 1 in progress
    EXPECT_EQ(a.add(batch(2, 2, 2, {statsRow(7, 20)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(a.add(batch(2, 5, 2, {statsRow(7, 20)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {2, 10}}));
    // Set 1 is still the one in progress.
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(3, 10)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {2, 10}, {3, 10}}));
}

TEST(RowBatchAssemblerTest, AnIndexAtOrAboveCountOnAFreshAssemblerChangesNothing) {
    Assembler a(&sameStatsRow);
    EXPECT_EQ(a.add(batch(9, 1, 1, {statsRow(7, 90)})), RowBatchOutcome::k_ignored);
    EXPECT_TRUE(a.table().empty());
    EXPECT_EQ(a.add(batch(1, 0, 1, {statsRow(1, 10)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 10}}));
}

TEST(RowBatchAssemblerTest, AnIndexAtOrAboveCountInTheMiddleOfASetChangesNothing) {
    Assembler a(&sameStatsRow);
    EXPECT_EQ(a.add(batch(1, 0, 2, {statsRow(1, 10)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(1, 2, 2, {statsRow(7, 10)})), RowBatchOutcome::k_ignored);
    EXPECT_EQ(ids(a), (Ids{{1, 10}}));
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(3, 10)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {3, 10}}));
}

bool sameIdAndScore(ScoreEntryData const& a, ScoreEntryData const& b) {
    return a.agent_id == b.agent_id && a.score == b.score;
}

TEST(RowBatchAssemblerTest, RowsTheSameRowCallsDifferentBothStay) {
    Assembler a(&sameIdAndScore);
    EXPECT_EQ(a.add(batch(1, 0, 2, {statsRow(1, 10)})), RowBatchOutcome::k_merged);
    EXPECT_EQ(a.add(batch(1, 1, 2, {statsRow(1, 20)})), RowBatchOutcome::k_completed);
    EXPECT_EQ(ids(a), (Ids{{1, 10}, {1, 20}}));
}

}  // namespace
}  // namespace unbound
