/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief How many records of one class a file holds, and their bytes.
struct Tally {
    std::size_t count = 0;
    std::size_t bytes = 0;  ///< record bytes including the 13-byte record header
};

/// \brief What `replay_info` prints about one file.
struct Summary {
    Header header;
    NanosecondI64 first_time{};  ///< of the first record, 0 when there is none
    NanosecondI64 last_time{};   ///< of the last record, 0 when there is none
    std::size_t file_bytes = 0;
    bool truncated = false;
    std::array<Tally, k_record_kind_count> kinds{};  ///< indexed by RecordKind
    std::map<std::uint8_t, Tally> messages;          ///< k_message records by type byte
    std::size_t decoded_chain_records = 0;           ///< key/delta records whose bytes deserialized
    std::size_t orphan_deltas = 0;
};

/// \brief Decodes `file`, runs every record through a ChainDecoder, and deserializes each rebuilt
///   world (`deserializeWorldState`) and input (`deserializeWorldInput`).
/// \detail Throws std::runtime_error with what `decodeReplay`, `ChainDecoder::feed` or a
///   deserializer throws. `file_bytes` is `file.size()`; the per-kind bytes add up to it minus the
///   header bytes (minus a dropped truncated tail). `messages` is keyed by a k_message payload's
///   first byte; an empty k_message payload counts under `kinds` only. `decoded_chain_records` +
///   `orphan_deltas` equals the number of key and delta records.
[[nodiscard]] Summary summarize(std::span<std::byte const> file);

/// \brief One `key: value` line each, in this order: `role: <server|client>`,
///   `fidelity: <low|high>`, `map: <stem>`, `duration_s: <(last_time - first_time) in s, one
///   decimal>`, `bytes: <file_bytes>`, `bytes_per_min: <file_bytes * 60 / duration in s, rounded
///   down to an integer, 0 when the duration is 0>`, `truncated: <yes|no>`,
///   `orphan_deltas: <n>`; then `kind <recordKindName>: <count> records, <bytes> bytes` for each
///   kind with count > 0 in RecordKind order; then `message <type byte>: <count> records, <bytes>
///   bytes` for each type in ascending order, the type byte in decimal. Lines end with '\n'.
[[nodiscard]] std::string formatSummary(Summary const& summary);

}  // namespace unbound::replay
