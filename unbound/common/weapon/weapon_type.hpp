/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Every weapon; one enumerator per fixed combination of projectile, behavior and payload
enum class WeaponType : U8 {
    k_none = 0,
    k_sword,
    k_shock_baton,
    k_speed_lance,
    k_buckler,
    k_pistol,
    k_revolver,  ///< the heavy side arm: six heavy rounds, swapped whole on reload
    k_shotgun,
    k_thumper,
    k_ball_launcher,
    k_impaler_xs,
    k_imploder_xs,
    k_chaingun_s,
    k_chaingun_m,
    k_chaingun_l,
    k_disc_launcher_s,
    k_disc_launcher_m,
    k_disc_launcher_l,
    k_shuriken_launcher_s,
    k_shuriken_launcher_m,
    k_shuriken_launcher_l,
    k_impaler_s,
    k_impaler_m,
    k_impaler_l,
    k_imploder_s,
    k_imploder_m,
    k_imploder_l,
    k_grenade_launcher_s,
    k_grenade_launcher_m,
    k_grenade_launcher_l,
    k_mortar,
    k_boom_blaster,
    k_railgun,
    k_grapple,
    k_protector,
    k_marker,
    k_grenade_impact_explosive,
    k_grenade_impact_impulse,
    k_grenade_impact_shock,
    k_grenade_impact_rubber,
    k_grenade_bouncy_explosive,
    k_grenade_bouncy_impulse,
    k_grenade_bouncy_shock,
    k_grenade_bouncy_rubber,
    k_grenade_sticky_explosive,
    k_grenade_sticky_impulse,
    k_grenade_sticky_shock,
    k_grenade_sticky_rubber,
    k_mine_explosive,
    k_mine_impulse,
    k_mine_shock,
    k_mine_rubber,
    k_ground_mine_explosive,
    k_ground_mine_impulse,
    k_ground_mine_shock,
    k_ground_mine_rubber,
    k_flag_throw,
    //
    k_count  ///< sentinel for size check (must stay last)
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
