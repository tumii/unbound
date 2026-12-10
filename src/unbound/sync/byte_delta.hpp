/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <vector>

namespace unbound {

// A generic byte-level delta codec for replay world and input records: encodes
// `target` as edits against `base` so a replay stores "what changed since the
// previous record" instead of the full world every time (the network snapshot
// channel uses sync/record_delta instead).
//
// Deliberately schema-agnostic (it never knows what a WorldState is): two
// consecutive serialized worlds share long identical byte runs (ids, suit
// data, cooldown tables, the whole slice) with small scattered changes
// (positions, velocities), which is exactly what a run-based diff compresses
// -- and it keeps working unchanged however the serialization format evolves.
// The model is ALIGNED: both streams are walked in lockstep, so an insertion
// mid-stream (an agent/projectile joining) degrades the tail to literals --
// correctness always holds, only the savings shrink for that record.
//
// Format: u32 target length, then (u16 equal_run, u16 literal_run,
// literal bytes) ops until the target is complete. Little-endian, like
// sync/serialization.

/// Encodes `target` as a run-based delta against `base`.
std::vector<std::byte> encodeByteDelta(std::vector<std::byte> const& base,
                                       std::vector<std::byte> const& target);

/// Reconstructs the target exactly from `delta`.
/// @pre `base` is the same buffer `delta` was encoded against; decoding
/// against a different base is still memory-safe (bounds-checked) but the
/// result is meaningless, not the original target.
/// @throws std::runtime_error on any malformed delta (truncation, equal-run
/// past the base, wrong final length) -- hostile input must never read out
/// of bounds or loop forever.
std::vector<std::byte> decodeByteDelta(std::vector<std::byte> const& base,
                                       std::vector<std::byte> const& delta);

}  // namespace unbound
