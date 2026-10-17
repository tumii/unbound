#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/game/flag.hpp"

// One flag as pure data.
namespace unbound {

/// \brief What a flag is for the whole session: its team and its stand.
struct FlagSpawn {
    std::uint8_t team_id = 1;
    Vec3Point<ExactLength> stand;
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
    /// The tick of this flag's last grab (`resolveFlagTouches` GRAB); `nullopt` until the first.
    /// Presentation only (the utility arm's pull-in); no sim rule reads it. Rides the wire.
    std::optional<TickPoint> grabbed_at;
    /// Where the flag stood or lay (`position`) the tick it was last grabbed; meaningful only
    /// while `grabbed_at` is set. Presentation only; rides the wire.
    Vec3Point<ExactLength> grabbed_from;
};

/// \brief One flag: the element type of `WorldState::flags`, one per `ObjectiveKind::k_flag_stand`
///   objective of the map, in objective order (`initialFlags`).
/// \detail Fixed-point like `PlayerState`. `position` is the pole base: equals `stand` while
///   `k_home`, the holder's `position` while `k_carried`, its flag projectile's centre minus the
///   flag body radius in z while `k_flying` (mirrored by `physics/flag_step.hpp`'s `advanceFlags`),
///   the point it landed on while `k_dropped`. A `k_dropped` flag's `position` never changes on
///   its own; only an unearthing blast or a grapple pull makes it `k_flying` again (a new flag
///   projectile). `holder` is meaningful only while `k_carried` (0 is a valid id: the host's own
///   ego); `velocity` while `k_flying` (its projectile's); a `k_dropped` flag's `velocity` is zero;
///   `return_remaining_ns` only while `k_flying`/`k_dropped`.
/// \todo ISSUE 26-09-13-07 Flag physics header docs and include hygiene
struct FlagState {
    FlagSpawn spawn;
    FlagLive live;
};

}  // namespace unbound
