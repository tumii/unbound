#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {
/// @brief What flies: shape, ballistics and base color. What it does on impact is \ref PayloadType.
enum class ProjectileType : U8 {
    k_none = 0,
    k_bullet_light,
    k_bullet_heavy,
    k_bolt,
    k_disc,
    k_grenade_shell,
    k_mortar_shell,
    k_rail_slug,
    k_ball,
    k_flag,
    //
    k_count  ///< sentinel for size check (must stay last)
};
}  // namespace weapon
}  // namespace common
}  // namespace unbound
