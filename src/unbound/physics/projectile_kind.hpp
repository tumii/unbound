#pragma once

#include <cstddef>

#include "unbound/common/enum.hpp"
#include "unbound/common/weapon/projectiles.hpp"

namespace unbound {

// The projectile taxonomy itself is unbound/common/weapon/projectile_type.hpp (weapon::
// ProjectileType): the body that flies. What it does on impact is the firing weapon's payload,
// how it reacts to contact the weapon's behavior -- so everything that differs between two
// weapons firing the same body (a disc and a shuriken, a bolt and an ex-tip bolt) is read from
// the weapon (`ProjectileState::weapon`), never from the body.

/// \brief Number of `weapon::ProjectileType` values -- the wire-decode range check
///   (sync/serialization) rejects any raw byte at/past this.
inline constexpr std::size_t k_projectile_kind_count =
    toUnderlying(weapon::ProjectileType::k_count);

}  // namespace unbound
