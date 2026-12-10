/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief The bytes of one record's fixed part (`u8 kind | i64 time | u32 payload length`).
inline constexpr std::size_t k_record_header_bytes = 13;

/// \brief The header bytes: `u32 k_replay_magic | u8 k_game_version.year |
///   u8 k_game_version.week | u8 k_game_version.letter (ASCII) | u8 k_snapshot_format_version |
///   u8 role | u8 fidelity | i64 started_unix_s | u8 stem length | stem bytes`, little-endian.
/// \pre `header.map_stem.size() <= 255`.
[[nodiscard]] std::vector<std::byte> encodeHeader(Header const& header);

/// \brief One record's bytes: `u8 kind | i64 time in ns | u32 payload length | payload`,
///   little-endian.
/// \pre `record.payload.size() <= UINT32_MAX`.
[[nodiscard]] std::vector<std::byte> encodeRecord(Record const& record);

/// \brief A whole file: its header, its complete records in file order, and whether an incomplete
///   trailing record was dropped.
struct DecodedReplay {
    Header header;
    std::vector<Record> records;
    bool truncated = false;
};

/// \brief Decodes `encodeHeader` followed by any number of `encodeRecord`s.
/// \detail Throws std::runtime_error on, checked in this order: fewer bytes than the fixed header
///   part (19 bytes: everything up to and including the stem length byte); a wrong magic; version
///   bytes (offsets 4, 5, 6) that are not a valid GameVersion, with what() ==
///   "replay: recorded by a build without a game version, this build is " +
///   formatGameVersion(k_game_version); a valid version other than k_game_version, with what() ==
///   "replay: recorded with " + formatGameVersion(file's) + ", this build is " +
///   formatGameVersion(k_game_version); a snapshot version (offset 7) other than
///   k_snapshot_format_version; then a role byte >= k_role_count, a fidelity byte >=
///   k_fidelity_count, a stem cut short, a record kind byte >= k_record_kind_count or equal to
///   k_unassigned_record_kind, or a record time smaller than the previous record's (equal times
///   are accepted). A trailing record with fewer than k_record_header_bytes bytes, or with fewer
///   payload bytes than its length says, is dropped and sets `truncated`; everything before it is
///   returned. A header with no records decodes to an empty `records`, `truncated == false`. The
///   kind and time of a record whose 13-byte fixed part is complete are checked before its payload
///   length is.
[[nodiscard]] DecodedReplay decodeReplay(std::span<std::byte const> bytes);

/// \brief A file's header and time range, found without copying any payload.
struct ReplayScan {
    Header header;
    /// \brief The time of the first complete record; 0 when there is none.
    NanosecondI64 first_time{};
    /// \brief The time of the last complete record; 0 when there is none.
    NanosecondI64 last_time{};
    /// \brief How many complete k_world_key and k_world_delta records the file holds.
    std::size_t world_records = 0;
    /// \brief The time of the first k_world_key (ReplayReader::start); 0 when there is none.
    NanosecondI64 world_start{};
    /// \brief The time of the last world record at or after the first k_world_key in file order
    ///   (ReplayReader::end); 0 when there is no k_world_key.
    NanosecondI64 world_end{};
    /// \brief Whether an incomplete trailing record was dropped (decodeReplay's rule).
    bool truncated = false;
};

/// \brief Reads the header and walks the record headers only.
/// \detail The same errors and truncation rule as `decodeReplay`: it throws std::runtime_error on
///   exactly the bytes `decodeReplay` throws on, and otherwise yields `decodeReplay`'s header,
///   its `truncated`, the times of its first and last record as `first_time` and `last_time`
///   (both 0 when it has no record), the count of its k_world_key plus k_world_delta
///   records as `world_records`, and the span a ReplayReader over it would have as `world_start`
///   and `world_end` (both 0 when it has no k_world_key). Payloads are skipped by their length,
///   never copied or decoded.
[[nodiscard]] ReplayScan scanReplay(std::span<std::byte const> bytes);

/// \brief Which delta chain a key or delta record belongs to.
enum class Chain : std::uint8_t { k_world = 0, k_input = 1 };

/// \brief Rebuilds the full serialized bytes of the world and input chains, fed the records of
///   one file in file order.
class ChainDecoder {
   public:
    /// \brief For a `k_*_key` record: its payload, which becomes that chain's base. For a
    ///   `k_*_delta` record: `decodeByteDelta` of the payload against the last full bytes of the
    ///   same chain; the result becomes that chain's new base. `nullopt` for every other kind (no
    ///   state change), and for a delta whose chain has had no key yet (an orphan -- a ring file
    ///   may start with one; counted in orphanDeltas(), never an error). A key after orphans
    ///   starts its chain normally.
    /// \throws std::runtime_error when a delta does not decode against its base (decodeByteDelta);
    ///   the chain's base is then unchanged. A delta that decodes against a base other than the
    ///   one it was encoded against yields meaningless bytes but never reads out of bounds.
    [[nodiscard]] std::optional<std::vector<std::byte>> feed(Record const& record);

    /// \brief Deltas skipped as orphans so far.
    [[nodiscard]] std::size_t orphanDeltas() const { return m_orphan_deltas; }

   private:
    std::optional<std::vector<std::byte>> m_world_base;
    std::optional<std::vector<std::byte>> m_input_base;
    std::size_t m_orphan_deltas = 0;
};

}  // namespace unbound::replay
