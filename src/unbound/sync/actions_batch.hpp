/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "unbound/state/controls.hpp"

// The compact list of authored actions a k_inputs datagram carries.
namespace unbound {

/// \brief The most actions one k_inputs datagram carries (decodeActionsBatch rejects more).
inline constexpr std::size_t k_max_actions_per_inputs = 255;

/// \brief Whether every field of `action` is representable on the wire: kind below
///   k_action_kind_count, seq above 0, slot below k_inventory_slot_count, each thrust component in
///   {-1, 0, 1}, basis pitch within +-k_pitch_quarter_turn_units, every origin and aim_target
///   component within +-k_max_wire_coordinate_mm and every shooter_velocity component within
///   +-k_max_wire_speed_mm_s (bounds inclusive). The tick is not checked. Pure.
[[nodiscard]] bool wireActionFieldsValid(AgentAction const& action);

/// \brief Encodes `actions` (oldest first) and the sender's map generation as the action part
///   of a k_inputs datagram.
/// \pre `actions.size() <= k_max_actions_per_inputs`; seqs strictly increase; ticks never
///   decrease; every tick is a non-negative whole multiple of k_physics_tick_ns; every action
///   satisfies wireActionFieldsValid. A violation gives unspecified (memory-safe) bytes.
/// \detail Layout (varints are sync/varint LEB128, "zigzag" is zigzag then LEB128): `varint
///   map_generation`, `varint n`, then n entries against the predecessor p (entry 0: tick count 0,
///   seq 0); `last_pid` is the newest earlier non-zero first_projectile_id, else 0:
///   `u8 kind`; `varint dt` (entry 0: toNanos(tick) / k_physics_tick_ns; later: that count minus
///   p's); `varint ds` = seq - p.seq; `u8 slot`; `u8 fields` (bit 0: first_projectile_id != 0,
///   bit 1: basis != LaunchBasis{}, bit 2: thrust != {0,0,0}); with bit 0 the zigzag of
///   first_projectile_id - last_pid (wrapping 64-bit); with bit 1 origin x, y, z (zigzag mm),
///   aim_target - origin x, y, z (zigzag mm, wrapping), shooter_velocity x, y, z (zigzag mm/s),
///   `varint yaw`, zigzag pitch; with bit 2 one byte of thrust codes (x bits 0-1, y bits 2-3,
///   z bits 4-5; 0 for 0, 1 for +1, 2 for -1). An entry with fields 0, dt 0 and ds 1 is exactly
///   5 bytes. Deterministic.
[[nodiscard]] std::vector<std::byte> encodeActionsBatch(std::span<AgentAction const> actions,
                                                        std::uint32_t map_generation);

/// \brief The decoded action part of a k_inputs datagram.
struct ActionsBatch {
    std::uint32_t map_generation = 0;
    std::vector<AgentAction> actions;
};

/// \brief Decodes encodeActionsBatch: for every input meeting its precondition, returns the
///   same generation and actions equal field by field, in order.
/// \detail Hostile input is expected: n is checked against the bytes left (5 per entry) before
///   anything is allocated.
/// \throws std::runtime_error when the bytes are empty or end inside a field; a varint is
///   malformed (readVarint); map_generation exceeds 2^32 - 1; n exceeds k_max_actions_per_inputs
///   or the bytes left / 5; a kind byte is at/past k_action_kind_count; a tick count exceeds
///   INT64_MAX / k_physics_tick_ns; ds is 0 or the seq would exceed 2^64 - 1; a slot is at/past
///   k_inventory_slot_count; fields has a bit in 3..7; bit 0 decodes a first_projectile_id of 0;
///   a decoded action fails wireActionFieldsValid; yaw exceeds 65535; a thrust byte has code 3
///   or a bit in 6..7; bytes remain after the n-th entry.
[[nodiscard]] ActionsBatch decodeActionsBatch(std::span<std::byte const> bytes);

/// \brief `actions` cut into maximal runs of consecutive actions with equal tick, in order. An
///   empty list gives no runs; every run is non-empty; the runs' concatenation is `actions`. Pure.
[[nodiscard]] std::vector<std::span<AgentAction const>> tickRuns(
    std::span<AgentAction const> actions);

}  // namespace unbound
