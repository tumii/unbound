/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unbound/common/units.hpp"

// The replay file's data: enums, constants and the two plain structs every
// replay target names. File layout, `.replay.ubd`, little-endian:
//   header: u32 k_replay_magic | u8 version year | u8 version week | u8 version letter |
//           u8 k_snapshot_format_version | u8 role | u8 fidelity | i64 started_unix_s |
//           u8 stem_length | stem bytes
//   then records until end of file: u8 kind | i64 time_ns | u32 payload_length | payload
namespace unbound::replay {

/// \brief How densely a recording samples: `k_low` records the world every k_low_period_ticks
///   ticks; `k_high` records it every tick plus inputs (see Recorder).
enum class Fidelity : std::uint8_t { k_low = 0, k_high = 1 };
inline constexpr std::uint8_t k_fidelity_count = 2;

/// \brief Whose stream a recording holds: the authoritative host's spectator stream, or one joined
///   client's presented world and received messages.
enum class Role : std::uint8_t { k_server = 0, k_client = 1 };
inline constexpr std::uint8_t k_role_count = 2;

/// \brief One record's kind. Payloads: `k_world_key` the full `serializeWorldState(world,
///   k_full | k_loadouts | k_presentation, &presentation)` bytes (the world and its folded
///   presentation, sync/serialization.hpp), `k_world_delta` `encodeByteDelta` of those bytes
///   against the previous world record's full bytes; `k_input_key` / `k_input_delta` the same for
///   `serializeWorldInput`; `k_message` one complete wire datagram, verbatim; `k_viewer` a
///   little-endian `u64` agent id (the agent whose view the file follows). Kind byte
///   k_unassigned_record_kind is no kind: decoding rejects it.
/// \detail The viewer at a recording time is the agent of the latest k_viewer record at or before
///   it, counted from the latest k_world_key at or before it (a keyframe group restates the viewer
///   when one is known). No such k_viewer record -- a keyframe group without one, or a file with
///   none -- means no viewer: a player shows the world from a free camera. A k_viewer never
///   carries k_unspawned_agent_id; a viewer id that names no agent in the world at that time
///   (dead, or not yet spawned) likewise has nothing to follow.
enum class RecordKind : std::uint8_t {
    k_world_key = 0,
    k_world_delta = 1,
    k_input_key = 2,
    k_input_delta = 3,
    // 4 is unassigned (k_unassigned_record_kind).
    k_message = 5,
    k_viewer = 6,
};
inline constexpr std::uint8_t k_record_kind_count = 7;
/// \brief The one kind byte below k_record_kind_count that names no RecordKind.
inline constexpr std::uint8_t k_unassigned_record_kind = 4;

/// \brief "UBRP" read little-endian.
inline constexpr std::uint32_t k_replay_magic = 0x50524255;
/// \brief Low fidelity samples the world every this many ticks (20 Hz, the live snapshot cadence).
inline constexpr std::int64_t k_low_period_ticks = 5;
/// \brief Every chain writes a key at the first record at or after each multiple of this tick
///   index.
inline constexpr std::int64_t k_keyframe_period_ticks = 500;
/// \brief How much recording time the ring keeps (the "last minute").
inline constexpr std::int64_t k_ring_span_ticks = 6000;

/// \brief A file's fixed facts. `map_stem` is the catalogue stem (no path, no extension), at most
///   255 bytes; `started_unix_s` is the wall-clock second the file was opened (UTC).
struct Header {
    Role role = Role::k_server;
    Fidelity fidelity = Fidelity::k_low;
    std::string map_stem;
    std::int64_t started_unix_s = 0;
};

/// \brief One record: its kind, its recording time (ns since the recording's first tick, never the
///   world tick) and its payload bytes.
struct Record {
    RecordKind kind = RecordKind::k_message;
    NanosecondI64 time{};
    std::vector<std::byte> payload;
};

/// \brief "low" or "high".
[[nodiscard]] std::string_view fidelityName(Fidelity fidelity);

/// \brief "server" or "client".
[[nodiscard]] std::string_view roleName(Role role);

/// \brief The fidelity named `text`, ASCII case-insensitive ("LOW", "High"); nullopt for anything
///   else, including "" and names with surrounding spaces.
[[nodiscard]] std::optional<Fidelity> parseFidelity(std::string_view text);

/// \brief The record kind's name: "world_key", "world_delta", "input_key", "input_delta",
///   "message", "viewer".
[[nodiscard]] std::string_view recordKindName(RecordKind kind);

}  // namespace unbound::replay
