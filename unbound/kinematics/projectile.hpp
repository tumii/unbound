#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/projectile.hpp"

// Pure queries over the projectile datum that the sim and presentation both read: its body,
// behaviour and payload, and the out-of-map fade.
namespace unbound {

/// \brief How long a round keeps flying after its centre left the map rectangle before it
///   expires silently.
inline constexpr NanosecondI64 k_out_of_map_fade = std::int64_t{1'000'000'000} * ns;

/// \brief Opacity factor for drawing `p` at `now`: 1 while `p.live.left_map_at` is empty, else
///   `1 - (now - *p.live.left_map_at) / k_out_of_map_fade` clamped to [0, 1]. Pure.
/// \detail An earlier `now` than `*p.live.left_map_at` yields 1 through the clamp.
[[nodiscard]] inline double outOfMapFade(ProjectileState const& p, TickPoint now) {
    if (!p.live.left_map_at.has_value()) return 1.0;
    double const elapsed = static_cast<double>((now - *p.live.left_map_at).numerical_value_in(ns));
    double const fade = static_cast<double>(k_out_of_map_fade.numerical_value_in(ns));
    return std::clamp(1.0 - elapsed / fade, 0.0, 1.0);
}

/// \brief The body `p` flies as: `weapon::projectile(p.spawn.weapon)`.
/// \pre `p.spawn.weapon != weapon::WeaponType::k_none` (every spawn path sets it; the default is
///   `k_ball_launcher`). Violated: asserts in debug, returns `k_none` in release.
[[nodiscard]] constexpr weapon::ProjectileType projectileBody(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::projectile(p.spawn.weapon);
}

/// \brief How `p` reacts to contact: `weapon::behavior(p.spawn.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::ImpactBehavior projectileBehavior(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::behavior(p.spawn.weapon);
}

/// \brief What `p`'s hit does: `weapon::payload(p.spawn.weapon)`.
/// \pre as `projectileBody` (violated: asserts in debug, returns `k_none` in release).
[[nodiscard]] constexpr weapon::PayloadType projectilePayload(ProjectileState const& p) {
    assert(p.spawn.weapon != weapon::WeaponType::k_none);
    return weapon::payload(p.spawn.weapon);
}

}  // namespace unbound
