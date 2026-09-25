#pragma once

#include <cstddef>
#include <cstdint>

namespace unbound {

/// \brief The motion regime of a projectile: `k_free` is ordinary flight (gravity/drag/bounce);
///   `k_stuck` is a sticky grenade after it has stuck to a surface (no motion, no gravity, counting
///   down `ProjectileState::armed_remaining_ns` to detonation); `k_hover` is a mine the tick it
///   settles (no motion, no gravity) -- transient: `stepWorld` converts any such projectile into a
///   `k_mine` deployable before the tick ends (physics/deployable_step.hpp's `mineFromProjectile`),
///   so no `k_hover` projectile ever survives a `stepWorld` call or rides the wire.
enum class ProjectileMotion : std::uint8_t {
    k_free,
    k_stuck,
    k_hover,
};

/// \brief Number of `ProjectileMotion` values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_motion_count = 3;

}  // namespace unbound
