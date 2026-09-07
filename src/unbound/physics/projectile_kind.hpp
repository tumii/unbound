#pragma once

#include <cstddef>

#include "src/unbound/world/projectile_palette.hpp"

namespace unbound {

// DATA, not algorithm: the projectile taxonomy on its own, with no dependency
// on the step/collision functions that operate over it. Split out of
// projectile.hpp so neutral consumers -- events.hpp's FireEvent/ExplosionEvent,
// the wire (de)serializer, the render layer -- can name a ProjectileKind
// without pulling in (or cycling through) the physics algorithms. projectile.hpp
// includes this and adds the entity classes / step functions on top.

/// \brief The physical body a fired weapon becomes.
/// \detail Numbers sourced from "csvs/unbound - numbers - weapons.csv" where it gives one (muzzle
///   velocity), and otherwise an invented, clearly-flagged assumption. Named after the body, not
///   the weapon that fires it -- weapon.hpp's Chaingun/DiscLauncher/GrenadeLauncher reference
///   these, since multiple weapons can fire the same physical projectile.
enum class ProjectileKind {
    k_test_ball,
    k_chaingun_round,
    k_disc,
    k_grenade,
    k_mortar,
    /// PLAN-arm-alternatives: the railgun's slug -- a 5000 m/s, 100ms-lifetime, no-gravity/no-drag
    /// bullet (isSmall, projectile.hpp).
    k_rail_slug,
};

/// \brief Number of ProjectileKind values -- the wire-decode range check (sync/serialization)
///   rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_kind_count = 6;
static_assert(k_projectile_kind_count == k_projectile_hue_count,
              "world/projectile_palette.hpp's palette must cover every ProjectileKind");

}  // namespace unbound
