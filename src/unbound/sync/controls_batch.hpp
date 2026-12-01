/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "unbound/state/controls.hpp"

// A batch of stamped controls encoded as per-control deltas (the k_inputs payload).
namespace unbound {

/// \brief The most bytes one batch entry takes for a control whose view_pitch lies within
///   +-k_pitch_quarter_turn_units and whose aim components lie within +-k_max_wire_coordinate_mm.
inline constexpr std::size_t k_max_controls_entry_bytes = 34;

/// \brief Encodes stamped controls (oldest first, any order and any ticks) as a batch of
///   per-control deltas, each against the control before it.
/// \detail Layout: `u8 k_snapshot_format_version`, unsigned varint n = controls.size(), then n
///   entries (varints are sync/varint LEB128; "zigzag" is zigzag then LEB128). Entry i is written
///   against its predecessor p (controls[i-1]; PlayerControls{} for i = 0: tick 0, every level
///   false, thrust_z 0, yaw 0, pitch 0, no aim target):
///   `u8 flags`, then in this order and only when its flag bit is set:
///   0x01 tick: zigzag d = tick - p.tick in wrapping 64-bit arithmetic (decode adds it back the
///        same way); when clear, tick is p.tick + k_physics_tick_ns, also wrapping. Set exactly
///        when d != k_physics_tick_ns.
///   0x02 levels: varint L, bits 0..9 = move_left, move_right, move_forward, move_back, jet_held,
///        ski_held, attach_held, laser_held, fire_held, melee_held; bits 10..11 = thrust_z
///        (0 for 0, 1 for +1, 2 for -1); bit 12 = aim_target present. When clear, as p's. Set
///        exactly when they differ from p's.
///   0x04 view: zigzag of (view_yaw - p.view_yaw) mod 2^16 read as i16, then zigzag of
///        view_pitch - p.view_pitch. When clear, both as p's. Set exactly when either differs.
///   0x08 aim: with base b = p.aim_target or (0,0,0) when p has none, zigzag of x - b.x, y - b.y,
///        z - b.z in mm (wrapping 64-bit arithmetic). Only with the aim present; when clear and
///        the aim is present, the aim is b. Set exactly when the aim is present and differs from b.
///   Bits 0x10..0x80 are 0.
///   So an entry whose control equals its predecessor except a tick k_physics_tick_ns later is
///   exactly 1 byte, an entry is at most k_max_controls_entry_bytes for a control within the
///   ranges that constant names, and the whole batch is
///   1 + (varint length of n) + the sum of its entries' lengths. Deterministic.
/// \pre thrust_z of every control lies in {-1, 0, 1} (otherwise the bytes are unspecified, but
///   memory-safe). A view_pitch outside +-k_pitch_quarter_turn_units or an aim component outside
///   +-k_max_wire_coordinate_mm is no precondition violation: it encodes into bytes
///   decodeControlsBatch rejects.
[[nodiscard]] std::vector<std::byte> encodeControlsBatch(std::span<PlayerControls const> controls);

/// \brief Decodes encodeControlsBatch: for every batch of controls whose thrust_z lies in
///   {-1, 0, 1}, view_pitch within +-k_pitch_quarter_turn_units and aim components within
///   +-k_max_wire_coordinate_mm, returns controls equal to the input field by field (any i64
///   tick, any yaw, aim present or absent), in order.
/// \detail Hostile input is expected; n is checked against the remaining bytes before anything
///   is allocated. Accepts non-canonical entries (a flag bit set with a zero difference) and
///   rebuilds them by the same rules.
/// \throws std::runtime_error when `bytes` is empty; its first byte is not
///   k_snapshot_format_version; n exceeds the bytes left after it; an entry has a flag bit in
///   0x10..0x80; L has a bit above bit 12, or thrust code 3; flag 0x08 is set while the entry's
///   aim is absent; the yaw difference lies outside [-32768, 32767]; the pitch p.view_pitch + d
///   (exact) lies outside +-k_pitch_quarter_turn_units; an aim component lies outside
///   +-k_max_wire_coordinate_mm; a varint runs past the end or is malformed (readVarint); bytes
///   remain after the n-th entry.
[[nodiscard]] std::vector<PlayerControls> decodeControlsBatch(std::span<std::byte const> bytes);

}  // namespace unbound
