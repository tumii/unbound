/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/replay_codec.hpp"

#include <stdexcept>
#include <string>

#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/game_version.hpp"

namespace unbound::replay {

namespace {

constexpr std::size_t k_fixed_header_bytes = 4 + 3 + 1 + 1 + 1 + 8 + 1;

template <typename Unsigned>
void putLittleEndian(std::vector<std::byte>& out, Unsigned value) {
    for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFu));
    }
}

template <typename Unsigned>
Unsigned getLittleEndian(std::span<std::byte const> bytes, std::size_t offset) {
    Unsigned value = 0;
    for (std::size_t i = 0; i < sizeof(Unsigned); ++i) {
        value |= static_cast<Unsigned>(static_cast<Unsigned>(bytes[offset + i]) << (8 * i));
    }
    return value;
}

[[noreturn]] void fail(std::string const& what) { throw std::runtime_error("replay: " + what); }

}  // namespace

std::vector<std::byte> encodeHeader(Header const& header) {
    std::vector<std::byte> out;
    out.reserve(k_fixed_header_bytes + header.map_stem.size());
    putLittleEndian<std::uint32_t>(out, k_replay_magic);
    out.push_back(static_cast<std::byte>(k_game_version.year));
    out.push_back(static_cast<std::byte>(k_game_version.week));
    out.push_back(static_cast<std::byte>(k_game_version.letter));
    out.push_back(static_cast<std::byte>(k_snapshot_format_version));
    out.push_back(static_cast<std::byte>(header.role));
    out.push_back(static_cast<std::byte>(header.fidelity));
    putLittleEndian<std::uint64_t>(out, static_cast<std::uint64_t>(header.started_unix_s));
    out.push_back(static_cast<std::byte>(header.map_stem.size()));
    for (char const c : header.map_stem) out.push_back(static_cast<std::byte>(c));
    return out;
}

std::vector<std::byte> encodeRecord(Record const& record) {
    std::vector<std::byte> out;
    out.reserve(k_record_header_bytes + record.payload.size());
    out.push_back(static_cast<std::byte>(record.kind));
    putLittleEndian<std::uint64_t>(out, static_cast<std::uint64_t>(toNanos(record.time)));
    putLittleEndian<std::uint32_t>(out, static_cast<std::uint32_t>(record.payload.size()));
    out.insert(out.end(), record.payload.begin(), record.payload.end());
    return out;
}

namespace {

/// \brief Parses the header of `bytes` into `header`, then calls `on_record(kind, time_ns,
///   payload_offset, payload_length)` for each complete record in file order.
/// \detail Throws on the corruptions `decodeReplay` documents; returns whether an incomplete
///   trailing record was dropped.
template <typename OnRecord>
bool walkReplay(std::span<std::byte const> bytes, Header* header, OnRecord&& on_record) {
    if (bytes.size() < k_fixed_header_bytes) fail("file shorter than the header");
    if (getLittleEndian<std::uint32_t>(bytes, 0) != k_replay_magic) fail("not a replay file");
    GameVersion const file_version{static_cast<std::uint8_t>(bytes[4]),
                                   static_cast<std::uint8_t>(bytes[5]),
                                   static_cast<char>(bytes[6])};
    if (!isValidGameVersion(file_version)) {
        fail("recorded by a build without a game version, this build is " +
             formatGameVersion(k_game_version));
    }
    if (file_version != k_game_version) {
        fail("recorded with " + formatGameVersion(file_version) + ", this build is " +
             formatGameVersion(k_game_version));
    }
    if (static_cast<std::uint8_t>(bytes[7]) != k_snapshot_format_version) {
        fail("snapshot format version " + std::to_string(static_cast<unsigned>(bytes[7])) +
             ", this build reads " + std::to_string(k_snapshot_format_version));
    }
    auto const role_byte = static_cast<std::uint8_t>(bytes[8]);
    if (role_byte >= k_role_count) fail("bad role byte");
    auto const fidelity_byte = static_cast<std::uint8_t>(bytes[9]);
    if (fidelity_byte >= k_fidelity_count) fail("bad fidelity byte");
    header->role = static_cast<Role>(role_byte);
    header->fidelity = static_cast<Fidelity>(fidelity_byte);
    header->started_unix_s = static_cast<std::int64_t>(getLittleEndian<std::uint64_t>(bytes, 10));
    std::size_t const stem_length = static_cast<std::uint8_t>(bytes[18]);
    if (bytes.size() < k_fixed_header_bytes + stem_length) fail("map stem cut short");
    header->map_stem.clear();
    for (std::size_t i = 0; i < stem_length; ++i) {
        header->map_stem.push_back(static_cast<char>(bytes[k_fixed_header_bytes + i]));
    }
    std::size_t offset = k_fixed_header_bytes + stem_length;
    std::int64_t previous_time_ns = 0;
    bool first = true;
    while (offset < bytes.size()) {
        if (bytes.size() - offset < k_record_header_bytes) return true;
        auto const kind_byte = static_cast<std::uint8_t>(bytes[offset]);
        if (kind_byte >= k_record_kind_count || kind_byte == k_unassigned_record_kind) {
            fail("bad record kind byte");
        }
        auto const time_ns =
            static_cast<std::int64_t>(getLittleEndian<std::uint64_t>(bytes, offset + 1));
        if (!first && time_ns < previous_time_ns) fail("record time goes backwards");
        std::size_t const payload_length = getLittleEndian<std::uint32_t>(bytes, offset + 9);
        std::size_t const payload_offset = offset + k_record_header_bytes;
        if (bytes.size() - payload_offset < payload_length) return true;
        on_record(static_cast<RecordKind>(kind_byte), time_ns, payload_offset, payload_length);
        previous_time_ns = time_ns;
        first = false;
        offset = payload_offset + payload_length;
    }
    return false;
}

}  // namespace

DecodedReplay decodeReplay(std::span<std::byte const> bytes) {
    DecodedReplay decoded;
    decoded.truncated = walkReplay(
        bytes, &decoded.header,
        [&](RecordKind kind, std::int64_t time_ns, std::size_t payload_offset,
            std::size_t payload_length) {
            Record record;
            record.kind = kind;
            record.time = time_ns * ns;
            record.payload.assign(
                bytes.begin() + static_cast<std::ptrdiff_t>(payload_offset),
                bytes.begin() + static_cast<std::ptrdiff_t>(payload_offset + payload_length));
            decoded.records.push_back(std::move(record));
        });
    return decoded;
}

ReplayScan scanReplay(std::span<std::byte const> bytes) {
    ReplayScan scan;
    bool any = false;
    bool any_key = false;
    scan.truncated = walkReplay(
        bytes, &scan.header, [&](RecordKind kind, std::int64_t time_ns, std::size_t, std::size_t) {
            if (!any) scan.first_time = time_ns * ns;
            any = true;
            scan.last_time = time_ns * ns;
            if (kind == RecordKind::k_world_key || kind == RecordKind::k_world_delta) {
                ++scan.world_records;
            }
            if (kind == RecordKind::k_world_key && !any_key) {
                any_key = true;
                scan.world_start = time_ns * ns;
            }
            if (any_key && (kind == RecordKind::k_world_key || kind == RecordKind::k_world_delta)) {
                scan.world_end = time_ns * ns;
            }
        });
    return scan;
}

std::optional<std::vector<std::byte>> ChainDecoder::feed(Record const& record) {
    bool is_world = false;
    bool is_key = false;
    switch (record.kind) {
        case RecordKind::k_world_key:
            is_world = true;
            is_key = true;
            break;
        case RecordKind::k_world_delta:
            is_world = true;
            break;
        case RecordKind::k_input_key:
            is_key = true;
            break;
        case RecordKind::k_input_delta:
            break;
        case RecordKind::k_message:
        case RecordKind::k_viewer:
            return std::nullopt;
    }
    std::optional<std::vector<std::byte>>& base = is_world ? m_world_base : m_input_base;
    if (is_key) {
        base = record.payload;
        return record.payload;
    }
    if (!base.has_value()) {
        ++m_orphan_deltas;
        return std::nullopt;
    }
    std::vector<std::byte> full = decodeByteDelta(*base, record.payload);
    base = full;
    return full;
}

}  // namespace unbound::replay
