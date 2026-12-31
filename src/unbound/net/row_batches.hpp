/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/varint.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound {

/// \brief Bytes a row batch spends before its rows, at most: type, a u32 set varint (5 bytes),
///   index, count and row count.
inline constexpr std::size_t k_row_batch_header_max_bytes = 1 + 5 + 3;
/// \brief The most rows one set carries (the u8 row cap of the whole-table messages).
inline constexpr std::size_t k_max_rows_per_set = 255;

/// \brief One decoded row batch: batch `index` of `count` of set `set`, with its rows.
template <class Row>
struct RowBatch {
    std::uint32_t set = 0;
    std::uint8_t index = 0;
    std::uint8_t count = 1;
    std::vector<Row> rows;
};

/// \brief The header fields of a row-batch datagram and where its rows start.
struct RowBatchHeader {
    std::uint32_t set = 0;
    std::uint8_t index = 0;
    std::uint8_t count = 1;
    std::uint8_t row_count = 0;
    /// Offset of the first row byte in the datagram.
    std::size_t rows_offset = 0;
};

/// \brief Cuts `encoded_rows` (each one row's bytes) into datagrams of `type`:
///   `u8 type | varint set | u8 index | u8 count | u8 row_count`, then that many rows verbatim.
/// \detail Greedy, in order: a row joins the open batch while the datagram stays within
///   `max_datagram_bytes`, else it opens the next. Every batch carries `set`, its index and the
///   total count; the rows of all batches in index order are `encoded_rows`. No rows gives
///   exactly one batch with no rows. Pure.
/// \pre encoded_rows.size() <= k_max_rows_per_set; every row is at most
///   max_datagram_bytes - k_row_batch_header_max_bytes bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> packRowBatches(
    MessageType type, std::uint32_t set, std::span<std::vector<std::byte> const> encoded_rows,
    std::size_t max_datagram_bytes);

/// \brief Reads the header packRowBatches wrote.
/// \throws std::runtime_error on a type other than `type`, a datagram that ends inside the
///   header, a malformed varint, a set above UINT32_MAX, count 0, or index >= count.
[[nodiscard]] RowBatchHeader readRowBatchHeader(std::vector<std::byte> const& datagram,
                                                MessageType type);

/// \brief What RowBatchAssembler::add did with a batch.
enum class RowBatchOutcome : std::uint8_t { k_ignored, k_merged, k_completed };

/// \brief Merges the row batches of one message kind into the table a client shows.
/// \detail Not thread-safe. Starts with an empty table and no set. A lost batch leaves its rows
///   one set old and removes none; a newer set that starts while an older one is incomplete
///   leaves the older set's merged rows in the table until a set completes.
template <class Row>
class RowBatchAssembler {
   public:
    /// \brief Whether two rows describe the same table entry.
    using SameRow = bool (*)(Row const&, Row const&);

    /// \brief An assembler with an empty table and no set.
    /// \pre same_row is not null.
    explicit RowBatchAssembler(SameRow same_row) : m_same_row(same_row) {}

    /// \brief Takes one batch.
    /// \detail batch.index >= batch.count (never true of a decoded batch; a hand-built one):
    ///   k_ignored with nothing changed. With no set yet (fresh, or after restart()), or
    ///   batch.set above the newest set seen: starts collecting batch.set with batch.count (no
    ///   index arrived yet). batch.set below the newest: k_ignored. batch.set equal to the newest
    ///   when that set already completed, or with another count, or with an index that already
    ///   arrived: k_ignored. The newest set is kept across completion; only restart() forgets
    ///   it. Otherwise each row replaces in place the first table row for which
    ///   same_row holds, or is appended after the table's rows in batch order (k_merged); when
    ///   then every index below the count has arrived, every table row for which no row of this
    ///   set satisfies same_row is removed, the others keeping their order (k_completed).
    ///   k_ignored leaves the table unchanged.
    [[nodiscard]] RowBatchOutcome add(RowBatch<Row> const& batch) {
        if (batch.index >= batch.count) return RowBatchOutcome::k_ignored;
        if (!m_has_set || batch.set > m_set) {
            m_has_set = true;
            m_complete = false;
            m_set = batch.set;
            m_count = batch.count;
            m_arrived.assign(batch.count, false);
            m_set_rows.clear();
        } else if (batch.set < m_set) {
            return RowBatchOutcome::k_ignored;
        }
        if (m_complete || batch.count != m_count || m_arrived[batch.index]) {
            return RowBatchOutcome::k_ignored;
        }
        m_arrived[batch.index] = true;
        for (Row const& row : batch.rows) {
            auto const same = [&](Row const& existing) { return m_same_row(existing, row); };
            auto const found = std::ranges::find_if(m_table, same);
            if (found != m_table.end()) {
                *found = row;
            } else {
                m_table.push_back(row);
            }
            m_set_rows.push_back(row);
        }
        if (!std::ranges::all_of(m_arrived, [](bool arrived) { return arrived; })) {
            return RowBatchOutcome::k_merged;
        }
        std::erase_if(m_table, [&](Row const& existing) {
            return std::ranges::none_of(m_set_rows,
                                        [&](Row const& row) { return m_same_row(existing, row); });
        });
        m_complete = true;
        return RowBatchOutcome::k_completed;
    }

    /// \brief The current table.
    [[nodiscard]] std::vector<Row> const& table() const { return m_table; }

    /// \brief Forgets the newest set and its arrived indices; the table stays. The next batch of
    ///   any set starts collecting.
    void restart() {
        m_has_set = false;
        m_complete = false;
        m_arrived.clear();
        m_set_rows.clear();
    }

   private:
    SameRow m_same_row;
    std::vector<Row> m_table;
    bool m_has_set = false;
    bool m_complete = false;
    std::uint32_t m_set = 0;
    std::uint8_t m_count = 0;
    std::vector<bool> m_arrived;
    std::vector<Row> m_set_rows;
};

/// \brief The most bytes one stats row takes: a 10-byte agent id varint, fifteen 10-byte
///   zigzag varints, team, role, present, name length and k_max_player_name_bytes.
inline constexpr std::size_t k_stats_row_max_bytes =
    16 * k_max_varint_bytes + 4 + k_max_player_name_bytes;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_stats_batch datagrams
///   (packRowBatches). A row: `varint agent_id`, zigzag varints of kills, deaths, damage_dealt,
///   damage_taken, top_speed_mm_s, captures, returns, score, midairs, assists,
///   capture_assists, grabs, carrier_kills, carrier_assists, spotted_carriers, then `u8 team_id`,
///   `u8 role`, `u8 present (0/1)`, `u8 name length` and the name bytes. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_stats_row_max_bytes; every
///   row's name is at most k_max_player_name_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeStatsBatches(
    std::span<ScoreEntryData const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);

/// \brief The batch encodeStatsBatches wrote: every field of every row equals the encoded one.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row (its
///   counts included), a malformed varint, a role byte >= k_player_role_count, a present byte
///   above 1, a name longer than k_max_player_name_bytes, or a top_speed_mm_s outside int32.
///   Every i64 value of a count decodes. Bytes after the last row are ignored.
[[nodiscard]] RowBatch<ScoreEntryData> decodeStatsBatch(std::vector<std::byte> const& datagram);

/// \brief Stats rows name the same entry when their agent_id is equal. Pure.
[[nodiscard]] bool sameStatsRow(ScoreEntryData const& a, ScoreEntryData const& b);

/// \brief The most bytes one roster row takes: a 10-byte agent id varint, six colour bytes,
///   the name length, k_max_player_name_bytes and the gender byte.
inline constexpr std::size_t k_roster_row_max_bytes =
    k_max_varint_bytes + 8 + k_max_player_name_bytes;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_roster_batch datagrams
///   (packRowBatches). A row: `varint agent_id`, body r, g, b, effect r, g, b (u8 each),
///   `u8 name length`, the name truncated to k_max_player_name_bytes, `u8 gender`
///   (`toUnderlying`). uid and alpha are not carried. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_roster_row_max_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRosterBatches(
    std::span<AgentIdentity const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);

/// \brief The batch encodeRosterBatches wrote: agent ids, colours, names (truncated) and genders
///   as encoded, alpha 255, uid 0.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row (a row that
///   ends before its gender byte included), a malformed varint, a name length above
///   k_max_player_name_bytes, or a gender byte `>= k_gender_count`. Bytes after the last row are
///   ignored.
[[nodiscard]] RowBatch<AgentIdentity> decodeRosterBatch(std::vector<std::byte> const& datagram);

/// \brief Roster rows name the same entry when their agent_id is equal. Pure.
[[nodiscard]] bool sameRosterRow(AgentIdentity const& a, AgentIdentity const& b);

/// \brief The most bytes one spawn-marker row takes: three 10-byte varints (agent id, x, y),
///   two 5-byte varints (the directions; 5 is the most a 32-bit value's varint takes), team and
///   suit.
inline constexpr std::size_t k_spawn_marker_row_max_bytes = 3 * k_max_varint_bytes + 2 * 5 + 2;

/// \brief The first k_max_rows_per_set of `rows`, in order, as k_spawn_markers_batch datagrams
///   (packRowBatches). A row: `varint agent_id | u8 team_id | zigzag x_mm | zigzag y_mm |
///   zigzag dir_x_milli | zigzag dir_y_milli | u8 suit`. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_spawn_marker_row_max_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeSpawnMarkerBatches(
    std::span<SpawnMarkerEntryData const> rows, std::uint32_t set,
    std::size_t max_datagram_bytes = k_max_whole_payload_bytes);

/// \brief The batch encodeSpawnMarkerBatches wrote: every field of every row as encoded.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row, a
///   malformed varint, an x_mm or y_mm magnitude above k_max_wire_coordinate_mm, a direction
///   outside int32, or a suit byte >= SuitType::k_count. Bytes after the last row are ignored.
[[nodiscard]] RowBatch<SpawnMarkerEntryData> decodeSpawnMarkerBatch(
    std::vector<std::byte> const& datagram);

/// \brief Spawn-marker rows name the same entry when their agent_id is equal and, when that id
///   is k_unspawned_agent_id (several joiners without an id share it), also their team_id,
///   x_mm, y_mm, dir_x_milli, dir_y_milli and suit are. Pure.
[[nodiscard]] bool sameSpawnMarkerRow(SpawnMarkerEntryData const& a, SpawnMarkerEntryData const& b);

}  // namespace unbound
