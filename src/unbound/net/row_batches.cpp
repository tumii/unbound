/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/row_batches.hpp"

#include <limits>
#include <stdexcept>
#include <string>

#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/player_role.hpp"

namespace unbound {

namespace {

/// \brief A batch datagram's header bytes for `index` of `count` with `row_count` rows.
std::vector<std::byte> batchHeader(MessageType type, std::uint32_t set, std::size_t index,
                                   std::size_t count, std::size_t row_count) {
    std::vector<std::byte> out{static_cast<std::byte>(type)};
    appendVarint(out, set);
    out.push_back(static_cast<std::byte>(index));
    out.push_back(static_cast<std::byte>(count));
    out.push_back(static_cast<std::byte>(row_count));
    return out;
}

/// \brief The byte at `pos`, advancing `pos`.
/// \throws std::runtime_error when `pos` is past the end.
std::uint8_t readByte(std::vector<std::byte> const& datagram, std::size_t& pos) {
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated row batch");
    return static_cast<std::uint8_t>(datagram[pos++]);
}

/// \brief The next `n` bytes at `pos` must exist.
/// \throws std::runtime_error when fewer than `n` bytes remain.
void requireBytes(std::vector<std::byte> const& datagram, std::size_t pos, std::size_t n) {
    if (datagram.size() - std::min(pos, datagram.size()) < n)
        throw std::runtime_error("net message: truncated row batch");
}

/// \brief The varint at `pos`, advancing `pos`.
/// \throws std::runtime_error ("net message: truncated row batch") when the datagram ends
///   inside it, and as readVarint on a malformed varint.
std::uint64_t readRowVarint(std::vector<std::byte> const& datagram, std::size_t& pos) {
    for (std::size_t i = 0; i < k_max_varint_bytes; ++i) {
        requireBytes(datagram, pos + i, 1);
        if ((static_cast<std::uint8_t>(datagram[pos + i]) & 0x80U) == 0) break;
    }
    return readVarint(std::span<std::byte const>{datagram}, pos);
}

/// \brief The zigzag varint at `pos` as an int32, advancing `pos`.
/// \throws std::runtime_error as readRowVarint, and on a value outside int32.
std::int32_t readRowInt32(std::vector<std::byte> const& datagram, std::size_t& pos) {
    std::int64_t const v = unzigzag(readRowVarint(datagram, pos));
    if (v < std::numeric_limits<std::int32_t>::min() ||
        v > std::numeric_limits<std::int32_t>::max())
        throw std::runtime_error("net message: row batch value outside int32");
    return static_cast<std::int32_t>(v);
}

/// \brief The zigzag varint at `pos` as a wire coordinate, advancing `pos`.
/// \throws std::runtime_error as readRowVarint, and on a magnitude above
///   k_max_wire_coordinate_mm.
std::int64_t readRowCoordinate(std::vector<std::byte> const& datagram, std::size_t& pos) {
    std::int64_t const v = unzigzag(readRowVarint(datagram, pos));
    if (v < -k_max_wire_coordinate_mm || v > k_max_wire_coordinate_mm)
        throw std::runtime_error("net message: coordinate out of range");
    return v;
}

}  // namespace

std::vector<std::vector<std::byte>> packRowBatches(
    MessageType type, std::uint32_t set, std::span<std::vector<std::byte> const> encoded_rows,
    std::size_t max_datagram_bytes) {
    std::size_t const header_bytes = batchHeader(type, set, 0, 1, 0).size();
    std::vector<std::span<std::vector<std::byte> const>> groups;
    std::size_t first = 0;
    std::size_t bytes = header_bytes;
    for (std::size_t i = 0; i < encoded_rows.size(); ++i) {
        if (i > first && bytes + encoded_rows[i].size() > max_datagram_bytes) {
            groups.push_back(encoded_rows.subspan(first, i - first));
            first = i;
            bytes = header_bytes;
        }
        bytes += encoded_rows[i].size();
    }
    groups.push_back(encoded_rows.subspan(first));
    std::vector<std::vector<std::byte>> batches;
    batches.reserve(groups.size());
    for (std::size_t index = 0; index < groups.size(); ++index) {
        std::vector<std::byte> out =
            batchHeader(type, set, index, groups.size(), groups[index].size());
        for (std::vector<std::byte> const& row : groups[index]) {
            out.insert(out.end(), row.begin(), row.end());
        }
        batches.push_back(std::move(out));
    }
    return batches;
}

RowBatchHeader readRowBatchHeader(std::vector<std::byte> const& datagram, MessageType type) {
    if (datagram.empty() || datagram[0] != static_cast<std::byte>(type))
        throw std::runtime_error("net message: row batch of another type");
    std::size_t pos = 1;
    std::uint64_t const set = readVarint(std::span<std::byte const>{datagram}, pos);
    if (set > std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("net message: row batch set above u32");
    RowBatchHeader header;
    header.set = static_cast<std::uint32_t>(set);
    header.index = readByte(datagram, pos);
    header.count = readByte(datagram, pos);
    header.row_count = readByte(datagram, pos);
    header.rows_offset = pos;
    if (header.count == 0) throw std::runtime_error("net message: row batch count 0");
    if (header.index >= header.count)
        throw std::runtime_error("net message: row batch index not below count");
    return header;
}

std::vector<std::vector<std::byte>> encodeStatsBatches(std::span<ScoreEntryData const> rows,
                                                       std::uint32_t set,
                                                       std::size_t max_datagram_bytes) {
    std::size_t const kept = std::min(rows.size(), k_max_rows_per_set);
    std::vector<std::vector<std::byte>> encoded;
    encoded.reserve(kept);
    for (ScoreEntryData const& s : rows.first(kept)) {
        std::vector<std::byte> row;
        appendVarint(row, s.agent_id);
        appendZigzagVarint(row, s.kills);
        appendZigzagVarint(row, s.deaths);
        appendZigzagVarint(row, s.damage_dealt);
        appendZigzagVarint(row, s.damage_taken);
        appendZigzagVarint(row, s.top_speed_mm_s);
        appendZigzagVarint(row, s.captures);
        appendZigzagVarint(row, s.returns);
        appendZigzagVarint(row, s.score);
        appendZigzagVarint(row, s.counts.midairs);
        appendZigzagVarint(row, s.counts.assists);
        appendZigzagVarint(row, s.counts.capture_assists);
        appendZigzagVarint(row, s.counts.grabs);
        appendZigzagVarint(row, s.counts.carrier_kills);
        appendZigzagVarint(row, s.counts.carrier_assists);
        appendZigzagVarint(row, s.counts.spotted_carriers);
        row.push_back(static_cast<std::byte>(s.team_id));
        row.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(s.role)));
        row.push_back(static_cast<std::byte>(s.present ? 1U : 0U));
        row.push_back(static_cast<std::byte>(s.name.size()));
        for (char const c : s.name) row.push_back(static_cast<std::byte>(c));
        encoded.push_back(std::move(row));
    }
    return packRowBatches(MessageType::k_stats_batch, set, encoded, max_datagram_bytes);
}

RowBatch<ScoreEntryData> decodeStatsBatch(std::vector<std::byte> const& datagram) {
    RowBatchHeader const header = readRowBatchHeader(datagram, MessageType::k_stats_batch);
    RowBatch<ScoreEntryData> batch{.set = header.set, .index = header.index, .count = header.count};
    std::span<std::byte const> const bytes{datagram};
    std::size_t pos = header.rows_offset;
    batch.rows.reserve(header.row_count);
    for (std::uint8_t i = 0; i < header.row_count; ++i) {
        ScoreEntryData s;
        s.agent_id = readVarint(bytes, pos);
        s.kills = readZigzagVarint(bytes, pos);
        s.deaths = readZigzagVarint(bytes, pos);
        s.damage_dealt = readZigzagVarint(bytes, pos);
        s.damage_taken = readZigzagVarint(bytes, pos);
        std::int64_t const top_speed = readZigzagVarint(bytes, pos);
        if (top_speed < std::numeric_limits<std::int32_t>::min() ||
            top_speed > std::numeric_limits<std::int32_t>::max())
            throw std::runtime_error("net message: stats batch: top speed outside int32");
        s.top_speed_mm_s = static_cast<std::int32_t>(top_speed);
        s.captures = readZigzagVarint(bytes, pos);
        s.returns = readZigzagVarint(bytes, pos);
        s.score = readZigzagVarint(bytes, pos);
        s.counts.midairs = readZigzagVarint(bytes, pos);
        s.counts.assists = readZigzagVarint(bytes, pos);
        s.counts.capture_assists = readZigzagVarint(bytes, pos);
        s.counts.grabs = readZigzagVarint(bytes, pos);
        s.counts.carrier_kills = readZigzagVarint(bytes, pos);
        s.counts.carrier_assists = readZigzagVarint(bytes, pos);
        s.counts.spotted_carriers = readZigzagVarint(bytes, pos);
        s.team_id = readByte(datagram, pos);
        std::uint8_t const role = readByte(datagram, pos);
        if (role >= k_player_role_count)
            throw std::runtime_error("net message: stats batch: bad role");
        s.role = static_cast<PlayerRole>(role);
        std::uint8_t const present = readByte(datagram, pos);
        if (present > 1) throw std::runtime_error("net message: stats batch: bad present flag");
        s.present = present != 0;
        std::uint8_t const name_len = readByte(datagram, pos);
        if (name_len > k_max_player_name_bytes)
            throw std::runtime_error("net message: stats batch: name too long");
        if (datagram.size() - pos < name_len)
            throw std::runtime_error("net message: truncated row batch");
        for (std::uint8_t c = 0; c < name_len; ++c) {
            s.name.push_back(static_cast<char>(datagram[pos++]));
        }
        batch.rows.push_back(std::move(s));
    }
    return batch;
}

bool sameStatsRow(ScoreEntryData const& a, ScoreEntryData const& b) {
    return a.agent_id == b.agent_id;
}

std::vector<std::vector<std::byte>> encodeRosterBatches(std::span<AgentIdentity const> rows,
                                                        std::uint32_t set,
                                                        std::size_t max_datagram_bytes) {
    std::size_t const kept = std::min(rows.size(), k_max_rows_per_set);
    std::vector<std::vector<std::byte>> encoded;
    encoded.reserve(kept);
    for (AgentIdentity const& identity : rows.first(kept)) {
        std::vector<std::byte> row;
        appendVarint(row, identity.agent_id);
        for (Color const& color : {identity.body_color, identity.effect_color}) {
            row.push_back(static_cast<std::byte>(color.r));
            row.push_back(static_cast<std::byte>(color.g));
            row.push_back(static_cast<std::byte>(color.b));
        }
        std::size_t const name_len = std::min(identity.name.size(), k_max_player_name_bytes);
        row.push_back(static_cast<std::byte>(name_len));
        for (std::size_t c = 0; c < name_len; ++c) {
            row.push_back(static_cast<std::byte>(identity.name[c]));
        }
        row.push_back(static_cast<std::byte>(toUnderlying(identity.gender)));
        encoded.push_back(std::move(row));
    }
    return packRowBatches(MessageType::k_roster_batch, set, encoded, max_datagram_bytes);
}

RowBatch<AgentIdentity> decodeRosterBatch(std::vector<std::byte> const& datagram) {
    RowBatchHeader const header = readRowBatchHeader(datagram, MessageType::k_roster_batch);
    RowBatch<AgentIdentity> batch{.set = header.set, .index = header.index, .count = header.count};
    std::size_t pos = header.rows_offset;
    batch.rows.reserve(header.row_count);
    for (std::uint8_t i = 0; i < header.row_count; ++i) {
        AgentIdentity identity;
        identity.agent_id = readRowVarint(datagram, pos);
        for (Color* color : {&identity.body_color, &identity.effect_color}) {
            color->r = readByte(datagram, pos);
            color->g = readByte(datagram, pos);
            color->b = readByte(datagram, pos);
            color->a = 255;
        }
        std::uint8_t const name_len = readByte(datagram, pos);
        if (name_len > k_max_player_name_bytes)
            throw std::runtime_error("net message: roster batch: name too long");
        requireBytes(datagram, pos, name_len);
        for (std::uint8_t c = 0; c < name_len; ++c) {
            identity.name.push_back(static_cast<char>(datagram[pos++]));
        }
        std::uint8_t const gender = readByte(datagram, pos);
        if (gender >= k_gender_count)
            throw std::runtime_error("net message: roster batch: bad gender byte");
        identity.gender = static_cast<Gender>(gender);
        batch.rows.push_back(std::move(identity));
    }
    return batch;
}

bool sameRosterRow(AgentIdentity const& a, AgentIdentity const& b) {
    return a.agent_id == b.agent_id;
}

std::vector<std::vector<std::byte>> encodeSpawnMarkerBatches(
    std::span<SpawnMarkerEntryData const> rows, std::uint32_t set, std::size_t max_datagram_bytes) {
    std::size_t const kept = std::min(rows.size(), k_max_rows_per_set);
    std::vector<std::vector<std::byte>> encoded;
    encoded.reserve(kept);
    for (SpawnMarkerEntryData const& entry : rows.first(kept)) {
        std::vector<std::byte> row;
        appendVarint(row, entry.agent_id);
        row.push_back(static_cast<std::byte>(entry.team_id));
        appendZigzagVarint(row, entry.marker.x_mm);
        appendZigzagVarint(row, entry.marker.y_mm);
        appendZigzagVarint(row, entry.marker.dir_x_milli);
        appendZigzagVarint(row, entry.marker.dir_y_milli);
        row.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(entry.marker.suit)));
        encoded.push_back(std::move(row));
    }
    return packRowBatches(MessageType::k_spawn_markers_batch, set, encoded, max_datagram_bytes);
}

RowBatch<SpawnMarkerEntryData> decodeSpawnMarkerBatch(std::vector<std::byte> const& datagram) {
    RowBatchHeader const header = readRowBatchHeader(datagram, MessageType::k_spawn_markers_batch);
    RowBatch<SpawnMarkerEntryData> batch{
        .set = header.set, .index = header.index, .count = header.count};
    std::size_t pos = header.rows_offset;
    batch.rows.reserve(header.row_count);
    for (std::uint8_t i = 0; i < header.row_count; ++i) {
        SpawnMarkerEntryData entry;
        entry.agent_id = readRowVarint(datagram, pos);
        entry.team_id = readByte(datagram, pos);
        entry.marker.x_mm = readRowCoordinate(datagram, pos);
        entry.marker.y_mm = readRowCoordinate(datagram, pos);
        entry.marker.dir_x_milli = readRowInt32(datagram, pos);
        entry.marker.dir_y_milli = readRowInt32(datagram, pos);
        std::uint8_t const suit_byte = readByte(datagram, pos);
        if (suit_byte >= static_cast<std::uint8_t>(suit::SuitType::k_count))
            throw std::runtime_error("net message: bad suit");
        entry.marker.suit = static_cast<suit::SuitType>(suit_byte);
        batch.rows.push_back(entry);
    }
    return batch;
}

bool sameSpawnMarkerRow(SpawnMarkerEntryData const& a, SpawnMarkerEntryData const& b) {
    if (a.agent_id != b.agent_id) return false;
    if (a.agent_id != k_unspawned_agent_id) return true;
    return a.team_id == b.team_id && a.marker.x_mm == b.marker.x_mm &&
           a.marker.y_mm == b.marker.y_mm && a.marker.dir_x_milli == b.marker.dir_x_milli &&
           a.marker.dir_y_milli == b.marker.dir_y_milli && a.marker.suit == b.marker.suit;
}

}  // namespace unbound
