/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/row_batches.hpp"

#include <algorithm>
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
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/match_counts.hpp"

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
    EXPECT_TRUE(a.counts == b.counts) << "the match counts differ";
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
            .present = !low,
            .counts = {v, v, v, v, v, v, v}};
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

/// One MatchCounts per value class: distinct neighbours, zero, negative, and both int64 ends (all
/// of one end, and the two ends alternating).
std::vector<MatchCounts> countsOfEveryClass() {
    constexpr std::int64_t k_lo = std::numeric_limits<std::int64_t>::min();
    constexpr std::int64_t k_hi = std::numeric_limits<std::int64_t>::max();
    return {MatchCounts{101, 202, 303, 404, 505, 606, 707},
            MatchCounts{},
            MatchCounts{-1, -2, -3, -4, -5, -6, -7},
            MatchCounts{k_hi, k_hi, k_hi, k_hi, k_hi, k_hi, k_hi},
            MatchCounts{k_lo, k_lo, k_lo, k_lo, k_lo, k_lo, k_lo},
            MatchCounts{k_hi, k_lo, k_hi, k_lo, k_hi, k_lo, k_hi}};
}

TEST(StatsBatchesTest, TheMatchCountsOfEveryValueClassRoundTrip) {
    std::vector<ScoreEntryData> rows;
    for (MatchCounts const& counts : countsOfEveryClass()) {
        rows.push_back(statsRow(rows.size() + 1, 5));
        rows.back().counts = counts;
    }
    std::vector<ScoreEntryData> const decoded = decodeAll(encodeStatsBatches(rows, 3), 3);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        expectSameRow(decoded[i], rows[i]);
    }
}

TEST(StatsBatchesTest, ARowOfAllMaximalValuesStaysWithinTheRowBound) {
    ScoreEntryData const row = extremeRow(false);
    ASSERT_EQ(row.name.size(), k_max_player_name_bytes) << "test setup: the longest name";
    Batches const batches = encodeStatsBatches(std::vector<ScoreEntryData>{row}, 0);
    ASSERT_EQ(batches.size(), 1U);
    std::size_t const rows_offset =
        readRowBatchHeader(batches[0], MessageType::k_stats_batch).rows_offset;
    EXPECT_LE(batches[0].size() - rows_offset, k_stats_row_max_bytes);
}

// Every count takes several bytes here, so the cuts fall inside varints as well as between them.
TEST(StatsBatchesTest, ARowWithLongCountsCutAnywhereIsRejected) {
    Datagram const dg = encodeStatsBatches(std::vector<ScoreEntryData>{extremeRow(false)}, 0).at(0);
    std::size_t const rows_offset = readRowBatchHeader(dg, MessageType::k_stats_batch).rows_offset;
    for (std::size_t len = rows_offset; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeStatsBatch(
                         Datagram(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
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
    for (int i = 0; i < 3; ++i) appendZigzagVarint(dg, i);       // captures, returns, score
    for (int i = 0; i < 7; ++i) appendZigzagVarint(dg, 11 + i);  // midairs .. spotted_carriers
    dg.push_back(std::byte{2});                                  // team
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
    EXPECT_EQ(b.rows[0].counts.midairs, 11);
    EXPECT_EQ(b.rows[0].counts.assists, 12);
    EXPECT_EQ(b.rows[0].counts.capture_assists, 13);
    EXPECT_EQ(b.rows[0].counts.grabs, 14);
    EXPECT_EQ(b.rows[0].counts.carrier_kills, 15);
    EXPECT_EQ(b.rows[0].counts.carrier_assists, 16);
    EXPECT_EQ(b.rows[0].counts.spotted_carriers, 17);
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

// --- encodeRosterBatches / decodeRosterBatch ---

AgentIdentity rosterRow(std::uint64_t id, std::string name) {
    return {.agent_id = id,
            .name = std::move(name),
            .body_color = {10, 20, 30, 255},
            .effect_color = {40, 50, 60, 255}};
}

/// Every roster row of every batch, in index order, checking the batches' header fields agree.
std::vector<AgentIdentity> decodeAllRoster(Batches const& batches, std::uint32_t set) {
    std::vector<AgentIdentity> rows;
    for (std::size_t i = 0; i < batches.size(); ++i) {
        RowBatch<AgentIdentity> const b = decodeRosterBatch(batches[i]);
        EXPECT_EQ(b.set, set);
        EXPECT_EQ(b.index, i);
        EXPECT_EQ(b.count, batches.size());
        rows.insert(rows.end(), b.rows.begin(), b.rows.end());
    }
    return rows;
}

TEST(RosterBatchesTest, ExtremeRowsRoundTripAtTheSmallestAllowedDatagram) {
    std::size_t const max = k_row_batch_header_max_bytes + k_roster_row_max_bytes;
    std::vector<AgentIdentity> rows{
        {.agent_id = 1, .name = "", .body_color = {0, 0, 0, 7}, .effect_color = {0, 0, 0, 0}},
        {.agent_id = std::numeric_limits<std::uint64_t>::max(),
         .name = std::string(k_max_player_name_bytes, 'z'),
         .body_color = {255, 255, 255, 255},
         .effect_color = {255, 0, 255, 3},
         .uid = 77},
        {.agent_id = 0, .name = "mid", .body_color = {1, 128, 254, 0}, .uid = 1}};
    Batches const batches = encodeRosterBatches(rows, UINT32_MAX, max);
    for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
    std::vector<AgentIdentity> const decoded = decodeAllRoster(batches, UINT32_MAX);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(decoded[i].agent_id, rows[i].agent_id);
        EXPECT_EQ(decoded[i].name, rows[i].name);
        Color body = rows[i].body_color;
        Color effect = rows[i].effect_color;
        body.a = 255;
        effect.a = 255;
        EXPECT_EQ(decoded[i].body_color, body) << "colours as sent, alpha 255";
        EXPECT_EQ(decoded[i].effect_color, effect) << "colours as sent, alpha 255";
        EXPECT_EQ(decoded[i].uid, 0U) << "the uid is never carried";
    }
}

TEST(RosterBatchesTest, ALongerNameComesBackTruncated) {
    std::string const longer(k_max_player_name_bytes + 5, 'q');
    std::vector<AgentIdentity> const rows{rosterRow(3, longer)};
    std::vector<AgentIdentity> const decoded = decodeAllRoster(encodeRosterBatches(rows, 1), 1);
    ASSERT_EQ(decoded.size(), 1U);
    EXPECT_EQ(decoded[0].name, longer.substr(0, k_max_player_name_bytes));
}

std::vector<AgentIdentity> rosterRows(std::size_t n) {
    std::vector<AgentIdentity> rows;
    for (std::size_t i = 0; i < n; ++i) rows.push_back(rosterRow(i + 1, "p" + std::to_string(i)));
    return rows;
}

TEST(RosterBatchesTest, TheMostRowsRoundTripAndOneMoreIsDropped) {
    for (std::size_t const n : {k_max_rows_per_set, k_max_rows_per_set + 1}) {
        SCOPED_TRACE(n);
        std::vector<AgentIdentity> const rows = rosterRows(n);
        std::vector<AgentIdentity> const decoded = decodeAllRoster(encodeRosterBatches(rows, 2), 2);
        ASSERT_EQ(decoded.size(), k_max_rows_per_set);
        for (std::size_t i = 0; i < decoded.size(); ++i) {
            EXPECT_EQ(decoded[i].agent_id, rows[i].agent_id);
            EXPECT_EQ(decoded[i].name, rows[i].name);
        }
    }
}

/// A one-row k_roster_batch datagram built from the documented layout.
Datagram rawRosterBatch(Datagram const& agent_id, std::size_t name_length) {
    Datagram dg{static_cast<std::byte>(MessageType::k_roster_batch)};
    appendVarint(dg, 1);         // set
    dg.push_back(std::byte{0});  // index
    dg.push_back(std::byte{1});  // count
    dg.push_back(std::byte{1});  // row_count
    dg.insert(dg.end(), agent_id.begin(), agent_id.end());
    for (int c = 1; c <= 6; ++c) dg.push_back(static_cast<std::byte>(c));  // body, effect rgb
    dg.push_back(static_cast<std::byte>(name_length));
    for (std::size_t i = 0; i < name_length; ++i) dg.push_back(std::byte{'n'});
    dg.push_back(std::byte{0});  // gender
    return dg;
}

Datagram varintOf(std::uint64_t v) {
    Datagram out;
    appendVarint(out, v);
    return out;
}

TEST(DecodeRosterBatchTest, ReadsARowBuiltFromTheDocumentedLayoutAndIgnoresTrailingBytes) {
    Datagram dg = rawRosterBatch(varintOf(9), 2);
    dg.push_back(std::byte{0xAB});
    RowBatch<AgentIdentity> const b = decodeRosterBatch(dg);
    ASSERT_EQ(b.rows.size(), 1U);
    EXPECT_EQ(b.rows[0].agent_id, 9U);
    EXPECT_EQ(b.rows[0].body_color, (Color{1, 2, 3, 255}));
    EXPECT_EQ(b.rows[0].effect_color, (Color{4, 5, 6, 255}));
    EXPECT_EQ(b.rows[0].name, "nn");
}

TEST(DecodeRosterBatchTest, RejectsABadHeader) {
    Datagram dg = rawRosterBatch(varintOf(9), 2);
    dg.at(0) = static_cast<std::byte>(MessageType::k_roster);
    EXPECT_THROW((void)decodeRosterBatch(dg), std::runtime_error);
    Datagram zero_count = rawRosterBatch(varintOf(9), 2);
    zero_count.at(3) = std::byte{0};
    EXPECT_THROW((void)decodeRosterBatch(zero_count), std::runtime_error);
}

TEST(DecodeRosterBatchTest, RejectsTruncationInsideARow) {
    Datagram const dg = rawRosterBatch(varintOf(300), 3);
    std::size_t const rows_offset = readRowBatchHeader(dg, MessageType::k_roster_batch).rows_offset;
    for (std::size_t len = rows_offset; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeRosterBatch(
                         Datagram(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

TEST(DecodeRosterBatchTest, RejectsAMalformedVarint) {
    Datagram eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});
    EXPECT_THROW((void)decodeRosterBatch(rawRosterBatch(eleven, 1)), std::runtime_error);
}

TEST(DecodeRosterBatchTest, RejectsANameLongerThanTheMaximum) {
    EXPECT_NO_THROW((void)decodeRosterBatch(rawRosterBatch(varintOf(1), k_max_player_name_bytes)));
    EXPECT_THROW((void)decodeRosterBatch(rawRosterBatch(varintOf(1), k_max_player_name_bytes + 1)),
                 std::runtime_error);
}

AgentIdentity genderedRow(std::uint64_t id, std::string name, Gender gender) {
    AgentIdentity row = rosterRow(id, std::move(name));
    row.gender = gender;
    return row;
}

TEST(RosterBatchesTest, RowsOfBothGendersRoundTrip) {
    std::vector<AgentIdentity> const rows{
        genderedRow(1, "a", Gender::k_female), genderedRow(2, "b", Gender::k_male),
        genderedRow(7, "c", Gender::k_male), genderedRow(8, "d", Gender::k_female)};
    std::vector<AgentIdentity> const decoded = decodeAllRoster(encodeRosterBatches(rows, 4), 4);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(decoded[i].agent_id, rows[i].agent_id);
        EXPECT_EQ(decoded[i].name, rows[i].name);
        EXPECT_EQ(decoded[i].body_color, rows[i].body_color);
        EXPECT_EQ(decoded[i].effect_color, rows[i].effect_color);
        EXPECT_EQ(decoded[i].gender, rows[i].gender);
    }
}

TEST(RosterBatchesTest, MaxNameRowsOfEitherGenderFitOnePerDatagramAtTheBoundary) {
    std::size_t const max = k_row_batch_header_max_bytes + k_roster_row_max_bytes;
    std::vector<AgentIdentity> const rows{
        genderedRow(std::numeric_limits<std::uint64_t>::max(),
                    std::string(k_max_player_name_bytes, 'f'), Gender::k_female),
        genderedRow(std::numeric_limits<std::uint64_t>::max() - 1,
                    std::string(k_max_player_name_bytes, 'm'), Gender::k_male)};
    Batches const batches = encodeRosterBatches(rows, 5, max);
    ASSERT_EQ(batches.size(), rows.size());
    for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
    std::vector<AgentIdentity> const decoded = decodeAllRoster(batches, 5);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(decoded[i].agent_id, rows[i].agent_id);
        EXPECT_EQ(decoded[i].name, rows[i].name);
        EXPECT_EQ(decoded[i].gender, rows[i].gender);
    }
}

TEST(DecodeRosterBatchTest, ReadsTheGenderByteAtTheEndOfTheRow) {
    Datagram dg = rawRosterBatch(varintOf(4), 1);
    dg.back() = static_cast<std::byte>(Gender::k_female);
    RowBatch<AgentIdentity> const b = decodeRosterBatch(dg);
    ASSERT_EQ(b.rows.size(), 1U);
    EXPECT_EQ(b.rows[0].gender, Gender::k_female);
}

TEST(DecodeRosterBatchTest, RejectsAGenderByteOutOfRange) {
    for (std::size_t const bad : {k_gender_count, std::size_t{255}}) {
        Datagram dg = rawRosterBatch(varintOf(4), 1);
        dg.back() = static_cast<std::byte>(bad);
        EXPECT_THROW((void)decodeRosterBatch(dg), std::runtime_error) << bad;
    }
}

TEST(DecodeRosterBatchTest, RejectsABatchCutBeforeTheLastRowsGenderByte) {
    std::vector<AgentIdentity> const rows{genderedRow(1, "a", Gender::k_female),
                                          genderedRow(2, "b", Gender::k_female)};
    Batches const batches = encodeRosterBatches(rows, 6);
    ASSERT_EQ(batches.size(), 1U);
    Datagram cut = batches[0];
    cut.pop_back();
    EXPECT_THROW((void)decodeRosterBatch(cut), std::runtime_error);
}

TEST(SameRosterRowTest, ComparesOnlyTheAgentId) {
    EXPECT_TRUE(sameRosterRow(rosterRow(3, "a"), rosterRow(3, "b")));
    EXPECT_FALSE(sameRosterRow(rosterRow(3, "a"), rosterRow(4, "a")));
}

// --- encodeSpawnMarkerBatches / decodeSpawnMarkerBatch ---

SpawnMarkerEntryData markerRow(std::uint64_t id, std::int64_t x, std::int64_t y,
                               std::uint8_t team = 0,
                               suit::SuitType suit = suit::SuitType::k_light) {
    return {.agent_id = id,
            .team_id = team,
            .marker = {.x_mm = x, .y_mm = y, .dir_x_milli = 0, .dir_y_milli = 1000, .suit = suit}};
}

bool sameFields(SpawnMarkerEntryData const& a, SpawnMarkerEntryData const& b) {
    return a.agent_id == b.agent_id && a.team_id == b.team_id && a.marker.x_mm == b.marker.x_mm &&
           a.marker.y_mm == b.marker.y_mm && a.marker.dir_x_milli == b.marker.dir_x_milli &&
           a.marker.dir_y_milli == b.marker.dir_y_milli && a.marker.suit == b.marker.suit;
}

std::vector<SpawnMarkerEntryData> decodeAllMarkers(Batches const& batches, std::uint32_t set) {
    std::vector<SpawnMarkerEntryData> rows;
    for (std::size_t i = 0; i < batches.size(); ++i) {
        RowBatch<SpawnMarkerEntryData> const b = decodeSpawnMarkerBatch(batches[i]);
        EXPECT_EQ(b.set, set);
        EXPECT_EQ(b.index, i);
        EXPECT_EQ(b.count, batches.size());
        rows.insert(rows.end(), b.rows.begin(), b.rows.end());
    }
    return rows;
}

TEST(SpawnMarkerBatchesTest, ExtremeRowsOfEverySuitRoundTripAtTheSmallestAllowedDatagram) {
    constexpr std::int64_t k_bound = k_max_wire_coordinate_mm;
    constexpr std::int32_t k_lo = std::numeric_limits<std::int32_t>::min();
    constexpr std::int32_t k_hi = std::numeric_limits<std::int32_t>::max();
    std::vector<SpawnMarkerEntryData> rows;
    for (int s = 0; s < static_cast<int>(suit::SuitType::k_count); ++s) {
        auto const suit = static_cast<suit::SuitType>(s);
        rows.push_back({.agent_id = k_unspawned_agent_id,
                        .team_id = 255,
                        .marker = {k_bound, -k_bound, k_lo, k_hi, suit}});
        rows.push_back(
            {.agent_id = 0, .team_id = 0, .marker = {-k_bound, k_bound, k_hi, k_lo, suit}});
        rows.push_back({.agent_id = 5, .team_id = 2, .marker = {0, -1, -1, 0, suit}});
    }
    std::size_t const max = k_row_batch_header_max_bytes + k_spawn_marker_row_max_bytes;
    Batches const batches = encodeSpawnMarkerBatches(rows, UINT32_MAX, max);
    for (Datagram const& dg : batches) EXPECT_LE(dg.size(), max);
    std::vector<SpawnMarkerEntryData> const decoded = decodeAllMarkers(batches, UINT32_MAX);
    ASSERT_EQ(decoded.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) EXPECT_TRUE(sameFields(decoded[i], rows[i])) << i;
}

TEST(SpawnMarkerBatchesTest, TheMostRowsRoundTripAndOneMoreIsDropped) {
    std::vector<SpawnMarkerEntryData> rows;
    for (std::size_t i = 0; i <= k_max_rows_per_set; ++i) {
        rows.push_back(markerRow(i + 1, static_cast<std::int64_t>(i), 0));
    }
    std::vector<SpawnMarkerEntryData> const decoded =
        decodeAllMarkers(encodeSpawnMarkerBatches(rows, 4), 4);
    ASSERT_EQ(decoded.size(), k_max_rows_per_set);
    for (std::size_t i = 0; i < decoded.size(); ++i) EXPECT_TRUE(sameFields(decoded[i], rows[i]));
}

/// A one-row k_spawn_markers_batch datagram built from the documented layout.
struct RawMarker {
    Datagram agent_id = varintOf(3);
    std::int64_t x = 0;
    std::int64_t y = 0;
    std::int64_t dir_x = 1000;
    std::int64_t dir_y = 0;
    int suit = 0;
};

Datagram rawMarkerBatch(RawMarker const& r) {
    Datagram dg{static_cast<std::byte>(MessageType::k_spawn_markers_batch)};
    appendVarint(dg, 1);         // set
    dg.push_back(std::byte{0});  // index
    dg.push_back(std::byte{1});  // count
    dg.push_back(std::byte{1});  // row_count
    dg.insert(dg.end(), r.agent_id.begin(), r.agent_id.end());
    dg.push_back(std::byte{2});  // team
    appendZigzagVarint(dg, r.x);
    appendZigzagVarint(dg, r.y);
    appendZigzagVarint(dg, r.dir_x);
    appendZigzagVarint(dg, r.dir_y);
    dg.push_back(static_cast<std::byte>(r.suit));
    return dg;
}

TEST(DecodeSpawnMarkerBatchTest, ReadsARowBuiltFromTheDocumentedLayoutAndIgnoresTrailingBytes) {
    Datagram dg = rawMarkerBatch({.x = -12, .y = 34, .dir_x = -1000, .dir_y = 5, .suit = 2});
    dg.push_back(std::byte{0xAB});
    RowBatch<SpawnMarkerEntryData> const b = decodeSpawnMarkerBatch(dg);
    ASSERT_EQ(b.rows.size(), 1U);
    SpawnMarkerEntryData const want{
        .agent_id = 3, .team_id = 2, .marker = {-12, 34, -1000, 5, suit::SuitType::k_heavy}};
    EXPECT_TRUE(sameFields(b.rows[0], want));
}

TEST(DecodeSpawnMarkerBatchTest, RejectsACoordinateOneBeyondTheBound) {
    constexpr std::int64_t k_bound = k_max_wire_coordinate_mm;
    EXPECT_NO_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.x = k_bound, .y = -k_bound})));
    for (std::int64_t const bad : {k_bound + 1, -k_bound - 1}) {
        SCOPED_TRACE(bad);
        EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.x = bad})), std::runtime_error);
        EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.y = bad})), std::runtime_error);
    }
}

TEST(DecodeSpawnMarkerBatchTest, RejectsADirectionOneBeyondInt32) {
    constexpr std::int64_t k_lo = std::numeric_limits<std::int32_t>::min();
    constexpr std::int64_t k_hi = std::numeric_limits<std::int32_t>::max();
    EXPECT_NO_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.dir_x = k_lo, .dir_y = k_hi})));
    for (std::int64_t const bad : {k_hi + 1, k_lo - 1}) {
        SCOPED_TRACE(bad);
        EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.dir_x = bad})),
                     std::runtime_error);
        EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.dir_y = bad})),
                     std::runtime_error);
    }
}

TEST(DecodeSpawnMarkerBatchTest, RejectsASuitByteAtTheSuitCount) {
    int const count = static_cast<int>(suit::SuitType::k_count);
    EXPECT_NO_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.suit = count - 1})));
    EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.suit = count})), std::runtime_error);
}

TEST(DecodeSpawnMarkerBatchTest, RejectsTruncationInsideARow) {
    Datagram const dg = rawMarkerBatch({.agent_id = varintOf(k_unspawned_agent_id), .x = -5000});
    std::size_t const rows_offset =
        readRowBatchHeader(dg, MessageType::k_spawn_markers_batch).rows_offset;
    for (std::size_t len = rows_offset; len < dg.size(); ++len) {
        SCOPED_TRACE(len);
        EXPECT_THROW((void)decodeSpawnMarkerBatch(
                         Datagram(dg.begin(), dg.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

TEST(DecodeSpawnMarkerBatchTest, RejectsHeaderErrors) {
    Datagram const valid = rawMarkerBatch({});
    Datagram wrong_type = valid;
    wrong_type.at(0) = static_cast<std::byte>(MessageType::k_spawn_markers);
    EXPECT_THROW((void)decodeSpawnMarkerBatch(wrong_type), std::runtime_error);
    Datagram index_at_count = valid;
    index_at_count.at(2) = index_at_count.at(3);
    EXPECT_THROW((void)decodeSpawnMarkerBatch(index_at_count), std::runtime_error);
    Datagram zero_count = valid;
    zero_count.at(3) = std::byte{0};
    EXPECT_THROW((void)decodeSpawnMarkerBatch(zero_count), std::runtime_error);
    for (std::size_t len = 0; len < 5; ++len) {
        EXPECT_THROW((void)decodeSpawnMarkerBatch(
                         Datagram(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(len))),
                     std::runtime_error);
    }
}

TEST(DecodeSpawnMarkerBatchTest, RejectsAMalformedVarint) {
    Datagram eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});
    EXPECT_THROW((void)decodeSpawnMarkerBatch(rawMarkerBatch({.agent_id = eleven})),
                 std::runtime_error);
}

TEST(SameSpawnMarkerRowTest, RealIdsCompareByIdOnly) {
    EXPECT_TRUE(sameSpawnMarkerRow(markerRow(3, 0, 0), markerRow(3, 900, -900, 2)));
    EXPECT_FALSE(sameSpawnMarkerRow(markerRow(3, 0, 0), markerRow(4, 0, 0)));
}

TEST(SameSpawnMarkerRowTest, SentinelIdsCompareByEveryField) {
    SpawnMarkerEntryData const base = markerRow(k_unspawned_agent_id, 100, 200, 1);
    EXPECT_TRUE(sameSpawnMarkerRow(base, base));
    SpawnMarkerEntryData moved_x = base;
    moved_x.marker.x_mm += 1;
    SpawnMarkerEntryData moved_y = base;
    moved_y.marker.y_mm += 1;
    SpawnMarkerEntryData turned_x = base;
    turned_x.marker.dir_x_milli += 1;
    SpawnMarkerEntryData turned_y = base;
    turned_y.marker.dir_y_milli += 1;
    SpawnMarkerEntryData other_team = base;
    other_team.team_id = 2;
    SpawnMarkerEntryData other_suit = base;
    other_suit.marker.suit = suit::SuitType::k_heavy;
    for (SpawnMarkerEntryData const& other :
         {moved_x, moved_y, turned_x, turned_y, other_team, other_suit}) {
        EXPECT_FALSE(sameSpawnMarkerRow(base, other));
    }
}

// --- RowBatchAssembler with spawn-marker rows ---

using MarkerAssembler = RowBatchAssembler<SpawnMarkerEntryData>;

RowBatch<SpawnMarkerEntryData> markerBatch(std::uint32_t set, int index, int count,
                                           std::vector<SpawnMarkerEntryData> rows) {
    return {.set = set,
            .index = static_cast<std::uint8_t>(index),
            .count = static_cast<std::uint8_t>(count),
            .rows = std::move(rows)};
}

int countFields(MarkerAssembler const& a, SpawnMarkerEntryData const& row) {
    return static_cast<int>(std::ranges::count_if(
        a.table(), [&](SpawnMarkerEntryData const& r) { return sameFields(r, row); }));
}

TEST(MarkerAssemblerTest, TwoJoinersWithoutAnIdKeepTwoRowsThroughMergesAndCompletion) {
    MarkerAssembler a(&sameSpawnMarkerRow);
    SpawnMarkerEntryData const one = markerRow(k_unspawned_agent_id, -100, 0);
    SpawnMarkerEntryData const two = markerRow(k_unspawned_agent_id, 100, 0);
    for (std::uint32_t const set : {1U, 2U}) {
        SCOPED_TRACE(set);
        EXPECT_EQ(a.add(markerBatch(set, 0, 2, {one})), RowBatchOutcome::k_merged);
        EXPECT_EQ(a.add(markerBatch(set, 1, 2, {two})), RowBatchOutcome::k_completed);
        EXPECT_EQ(a.table().size(), 2U);
        EXPECT_EQ(countFields(a, one), 1);
        EXPECT_EQ(countFields(a, two), 1);
    }
}

TEST(MarkerAssemblerTest, AnUnspawnedJoinersMovedMarkerKeepsOnlyTheNewPositionAfterTheNextSet) {
    MarkerAssembler a(&sameSpawnMarkerRow);
    SpawnMarkerEntryData const host = markerRow(0, 0, 0);
    SpawnMarkerEntryData const before = markerRow(k_unspawned_agent_id, -100, 0);
    SpawnMarkerEntryData const after = markerRow(k_unspawned_agent_id, 300, 0);
    ASSERT_EQ(a.add(markerBatch(1, 0, 1, {host, before})), RowBatchOutcome::k_completed);
    EXPECT_EQ(a.add(markerBatch(2, 1, 2, {after})), RowBatchOutcome::k_merged);
    EXPECT_EQ(countFields(a, after), 1);
    EXPECT_EQ(a.add(markerBatch(2, 0, 2, {host})), RowBatchOutcome::k_completed);
    EXPECT_EQ(a.table().size(), 2U);
    EXPECT_EQ(countFields(a, before), 0);
    EXPECT_EQ(countFields(a, after), 1);
    EXPECT_EQ(countFields(a, host), 1);
}

TEST(MarkerAssemblerTest, ASpawnedJoinersMovedMarkerIsReplacedInPlaceAtOnce) {
    MarkerAssembler a(&sameSpawnMarkerRow);
    SpawnMarkerEntryData const host = markerRow(0, 0, 0);
    SpawnMarkerEntryData const before = markerRow(7, -100, 0);
    SpawnMarkerEntryData const after = markerRow(7, 300, 0);
    SpawnMarkerEntryData const last = markerRow(9, 1, 1);
    ASSERT_EQ(a.add(markerBatch(1, 0, 1, {host, before, last})), RowBatchOutcome::k_completed);
    EXPECT_EQ(a.add(markerBatch(2, 1, 2, {after})), RowBatchOutcome::k_merged);
    ASSERT_EQ(a.table().size(), 3U);
    EXPECT_TRUE(sameFields(a.table()[0], host));
    EXPECT_TRUE(sameFields(a.table()[1], after)) << "replaced where the old row stood";
    EXPECT_TRUE(sameFields(a.table()[2], last));
}

}  // namespace
}  // namespace unbound
