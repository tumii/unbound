/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "src/unbound/replay/replay_codec.hpp"

namespace unbound::replay {

/// \brief The longest fire-to-anchor span, in ticks, that `backfillRounds` fills (500 ms).
inline constexpr std::int64_t k_backfill_max_span_ticks = 50;

/// \brief What one `backfillRounds` call changed. `seen_rounds` and `unseen_rounds` count
///   projectile ids: each id has at most one anchor (its first `k_fire`).
struct BackfillStats {
    std::size_t seen_rounds = 0;        ///< ids anchored on a later first sighting, >= 1 insert
    std::size_t unseen_rounds = 0;      ///< ids anchored on an end event, >= 1 insert
    std::size_t insertions = 0;         ///< projectile copies appended over all world records
    std::size_t records_rewritten = 0;  ///< world records whose world gained a round
};

/// \brief A back-filled replay and what changed.
struct BackfillResult {
    DecodedReplay replay;
    BackfillStats stats;
};

/// \brief Inserts every late or never-recorded round into the world records between its recorded
///   `k_fire` and its first sighting (or its end event), flying straight from the muzzle. Pure.
/// \detail Fires and ends: every `k_message` whose payload is a `k_game_events` datagram that
///   `decodeGameEvents` accepts contributes its events; others are skipped without error. Per
///   projectile id the first `k_fire` in file order counts; a fire whose weapon is a beam kind
///   (`isBeamProjectile(weapon::projectile(weapon))`) or `k_none` is never back-filled.
///   Worlds: the rebuildable world records (a `k_world_key`, or a `k_world_delta` after one, in
///   file order through one ChainDecoder); orphan deltas and input records take no part.
///   With T0 = fire tick and p0 = fire position, a fire is anchored:
///   - seen: when some world record holds a projectile with its id, on the first such record in
///     file order (tick Ta, the projectile R1 there); only when R1's `spawn_timestamp == T0`;
///   - unseen: when no world record holds its id, on the first `k_despawn` or `k_explosion` in
///     file order with that id, tick >= T0 and an `endPosition` for that fire (tick Ta, that
///     position); no such event: no anchor.
///   An anchor with Ta - T0 <= 0 or Ta - T0 > k_backfill_max_span_ticks ticks inserts nothing.
///   Every rebuildable world record W with T0 <= W.tick < Ta whose world holds no projectile with
///   that id gets one copy appended (after its existing projectiles, ascending id among the
///   copies W receives): the seen anchor's R1, or for an unseen anchor a projectile with id,
///   owner, weapon and spawn_timestamp = T0 from the fire, origin = p0, and owner_team = the owner
///   agent's team in W (0 when W lacks the owner); in both cases position = lerpPoint(p0, pa,
///   (W.tick - T0) / (Ta - T0)), prev_position = the same at max(W.tick - 1 tick, T0), velocity per
///   axis round((pa - p0) / (Ta - T0)) in mm/s clamped to +-k_max_wire_speed_mm_s, motion k_free,
///   should_despawn false, armed_remaining_ns 0, attached_agent 0, attach_offset zero,
///   left_map_at empty, shockwave_hits empty, scratch default. pa is R1's position (seen) or the
///   end event's `endPosition` for the fire (unseen).
///   Output: same header, `truncated`, record count, kinds, times and order. A changed world is
///   re-serialized with `k_full | k_loadouts | k_presentation` and its decoded presentation; the
///   world chain is re-encoded so every key holds its world's full bytes and every delta is
///   `encodeByteDelta` against the previous world record's full bytes; a world record whose world
///   and predecessor are unchanged, and every other record, keeps its payload byte for byte.
///   A replay with nothing to fill comes back equal to the input with all stats 0. Applying it
///   to its own result inserts nothing (stats all 0).
/// \throws std::runtime_error when a world delta does not decode against its base or a world
///   does not deserialize (the ChainDecoder / deserializeWorldState errors), as ReplayReader does.
[[nodiscard]] BackfillResult backfillRounds(DecodedReplay replay);

}  // namespace unbound::replay
