/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"

// One flag as pure data.
namespace unbound {

/// \brief What a flag is for the whole session: its team, its stand and the zone it captures.
struct FlagSpawn {
    std::uint8_t team_id = 1;
    Vec3Point<ExactLength> stand;
    /// Index into `GameMap::zones` of the zone this flag captures (`MapObjective::zone_index`), or
    /// `k_flag_no_zone`. A flag with a zone (a zone flag) has `team_id` 0. Rides the wire.
    std::int32_t zone_index = k_flag_no_zone;
};

/// \brief What the step advances for a flag every tick.
struct FlagLive {
    FlagPhase phase = FlagPhase::k_home;
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    std::uint64_t holder = 0;
    NanosecondI64 return_remaining_ns = 0 * ns;
    /// Launches of this flag so far; while `k_flying` its projectile is
    /// `flagProjectileId(index, launches)`. Only `launchFlagProjectile` changes it (+1, wrapping
    /// at 2^32). Rides the wire.
    std::uint32_t launches = 0;
    /// The outward unit normal of the surface this flag last came to rest on, each component on
    /// the `k_attach_normal_scale` grid (state/agent.hpp; the grid of `AgentBody::ski_normal`).
    /// `(0, 0, 1)` until its first plant. Written only by `advanceFlags` when the flag becomes
    /// `k_dropped`; meaningful only while `k_dropped`. Rides the wire.
    Vec3<double> plant_normal{0.0, 0.0, 1.0};
    /// The team that owns a zone flag: 0 = nobody, else the numbered team that captured it last.
    /// Always 0 for every other flag. Written only by the CAPTURE of `resolveFlagTouches`. Rides
    /// the wire.
    std::uint8_t owner_team = 0;
};

/// \brief One flag: the element type of `WorldState::flags`, one per `ObjectiveKind::k_flag_stand`
///   objective the running mode seeds, in objective order (`seededFlags`); a mode that seeds no
///   flags (duel, tdm, ffa) leaves `WorldState::flags` empty.
/// \detail Fixed-point like `PlayerState`. `position` is the pole base: equals `stand` while
///   `k_home`, the holder's `position` while `k_carried`, its flag projectile's centre minus the
///   flag body radius in z while `k_flying` (mirrored by `physics/flag_step.hpp`'s `advanceFlags`),
///   the point it landed on while `k_dropped`. A `k_dropped` flag's `position` never changes on
///   its own; only an unearthing blast or a grapple pull makes it `k_flying` again (a new flag
///   projectile). `holder` is meaningful only while `k_carried` (0 is a valid id: the host's own
///   ego); `velocity` while `k_flying` (its projectile's); a `k_dropped` flag's `velocity` is zero;
///   `return_remaining_ns` only while `k_flying`/`k_dropped`.
struct FlagState {
    FlagSpawn spawn;
    FlagLive live;
};

}  // namespace unbound
