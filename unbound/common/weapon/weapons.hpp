/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array, to_array
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                      // for Color, mix
#include "unbound/common/enum.hpp"                       // for toUnderlying, isKeyedByIndex
#include "unbound/common/units.hpp"                      // for ns, mm, s, percent
#include "unbound/common/weapon/payloads.hpp"            // for describe(PayloadType)
#include "unbound/common/weapon/projectiles.hpp"         // for describe(ProjectileType)
#include "unbound/common/weapon/weapon_description.hpp"  // for WeaponDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// \brief Cooldown between two throws of the arm: every arm throwable row (grenades and mines) and
///   the flag throw share it.
inline constexpr NanosecondI64 k_arm_throw_cooldown = 300'000'000 * ns;

/// \brief Launch speed of every thrown arm row (grenades and hover mines; ground mines are
///   placed and have none): 52'500 mm/s, one speed for all, so every grenade flies the same
///   trajectory. The flag throw's speed derives from it (kinematics/flag.hpp flagThrowSpeed).
inline constexpr MilliMeterPerSecondI32 k_arm_throw_speed = 52'500 * mm / s;

/// @brief Container for all weapons and their properties, indexed by \ref WeaponType
/// @details per-concern data lives in the extension tables (melee.hpp, explosion.hpp,
///          magazine.hpp, fuse.hpp)
inline constexpr std::array k_weapons = std::to_array<WeaponDescription>(  //
    {
        {//
         // an empty slot, never fired
         .type = WeaponType::k_none,
         .name = "none",
         .display_name = "(empty)",
         .family = "",
         .category = WeaponCategoryType::k_none,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_none,
         .payload = PayloadType::k_none,
         .cooldown = 0 * ns,
         .lifetime = 0 * ns,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_sword,
         .name = "sword",
         .display_name = "Sword",
         .family = "sword",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_none,
         .payload = PayloadType::k_kinetic,
         .cooldown = 700'000'000 * ns,
         .lifetime = 0 * ns,
         .firing = {.pellets = 0},
         .color = Color{200, 200, 200, 255}},
        {//
         // knockback is the blade's at the shock payload's push (50%)
         .type = WeaponType::k_shock_baton,
         .name = "shock_baton",
         .display_name = "Shock Baton",
         .family = "shock_baton",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_none,
         .payload = PayloadType::k_shock,
         .cooldown = 700'000'000 * ns,
         .lifetime = 0 * ns,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_speed_lance,
         .name = "speed_lance",
         .display_name = "Speed Lance",
         .family = "speed_lance",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_none,
         .payload = PayloadType::k_kinetic,
         .cooldown = 700'000'000 * ns,
         .lifetime = 0 * ns,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_buckler,
         .name = "buckler",
         .display_name = "Buckler",
         .family = "buckler",
         .category = WeaponCategoryType::k_melee,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_none,
         .payload = PayloadType::k_kinetic,
         .cooldown = 700'000'000 * ns,
         .lifetime = 0 * ns,
         .firing = {.pellets = 0},
         .color = Color{120, 140, 255, 255}},
        {//
         .type = WeaponType::k_pistol,
         .name = "pistol",
         .display_name = "Pistol",
         .family = "pistol",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 66'666'667 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 28.0, .profile = DamageProfile::k_sustained}},
        {//
         .type = WeaponType::k_revolver,
         .name = "revolver",
         .display_name = "Revolver",
         .family = "revolver",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bullet_heavy,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.hit_yield = 60.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_shotgun,
         .name = "shotgun",
         .display_name = "Shotgun",
         .family = "shotgun",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 900'000'000 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.pellets = 8, .hit_yield = 28.0, .profile = DamageProfile::k_alpha}},
        {//
         .type = WeaponType::k_thumper,
         .name = "thumper",
         .display_name = "Thumper",
         .family = "thumper",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_launcher_grenade,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_impulse,
         .cooldown = 800'000'000 * ns,
         .launch_speed = 69'444 * mm / s,
         .lifetime = 6'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_ball_launcher,
         .name = "ball_launcher",
         .display_name = "Ball Launcher",
         .family = "ball_launcher",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_ball,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_none,
         .cooldown = 1'000'000'000 * ns,
         .launch_speed = 30'000 * mm / s,
         .lifetime = 3'000'000'000 * ns,
         .firing = {}},
        {//
         .type = WeaponType::k_impaler_xs,
         .name = "impaler_xs",
         .display_name = "Impaler XS",
         .family = "impaler",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 1'000'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.hit_yield = 400.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_imploder_xs,
         .name = "imploder_xs",
         .display_name = "Imploder XS",
         .family = "imploder",
         .category = WeaponCategoryType::k_side_arm,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_explosive,
         .cooldown = 1'000'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.hit_yield = 50.0, .profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_chaingun_s,
         .name = "chaingun_s",
         .display_name = "Chaingun S",
         .family = "chaingun",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 66'666'667 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 28.0, .profile = DamageProfile::k_sustained}},
        {//
         .type = WeaponType::k_chaingun_m,
         .name = "chaingun_m",
         .display_name = "Chaingun M",
         .family = "chaingun",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 50'000'000 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 28.0, .profile = DamageProfile::k_sustained}},
        {//
         .type = WeaponType::k_chaingun_l,
         .name = "chaingun_l",
         .display_name = "Chaingun L",
         .family = "chaingun",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_bullet_light,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_none,
         .cooldown = 40'000'000 * ns,
         .launch_speed = 833'333 * mm / s,
         .lifetime = 1'500'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 28.0, .profile = DamageProfile::k_sustained}},
        {//
         .type = WeaponType::k_disc_launcher_s,
         .name = "disc_launcher_s",
         .display_name = "Disc Launcher S",
         .family = "disc_launcher",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_explosive,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_disc_launcher_m,
         .name = "disc_launcher_m",
         .display_name = "Disc Launcher M",
         .family = "disc_launcher",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_explosive,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_disc_launcher_l,
         .name = "disc_launcher_l",
         .display_name = "Disc Launcher L",
         .family = "disc_launcher",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_explosive,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_shuriken_launcher_s,
         .name = "shuriken_launcher_s",
         .display_name = "Shuriken Launcher S",
         .family = "shuriken_launcher",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.hit_yield = 635.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_shuriken_launcher_m,
         .name = "shuriken_launcher_m",
         .display_name = "Shuriken Launcher M",
         .family = "shuriken_launcher",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.hit_yield = 795.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_shuriken_launcher_l,
         .name = "shuriken_launcher_l",
         .display_name = "Shuriken Launcher L",
         .family = "shuriken_launcher",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_disc,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 666'666'667 * ns,
         .launch_speed = 138'889 * mm / s,
         .lifetime = 5'000'000'000 * ns,
         .firing = {.hit_yield = 950.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_impaler_s,
         .name = "impaler_s",
         .display_name = "Impaler S",
         .family = "impaler",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true,
                    .hit_yield = 400.0,
                    .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_impaler_m,
         .name = "impaler_m",
         .display_name = "Impaler M",
         .family = "impaler",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true,
                    .hit_yield = 400.0,
                    .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_impaler_l,
         .name = "impaler_l",
         .display_name = "Impaler L",
         .family = "impaler",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true,
                    .hit_yield = 400.0,
                    .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_imploder_s,
         .name = "imploder_s",
         .display_name = "Imploder S",
         .family = "imploder",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_explosive,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 50.0, .profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_imploder_m,
         .name = "imploder_m",
         .display_name = "Imploder M",
         .family = "imploder",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_explosive,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 50.0, .profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_imploder_l,
         .name = "imploder_l",
         .display_name = "Imploder L",
         .family = "imploder",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_bolt,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_explosive,
         .cooldown = 150'000'000 * ns,
         .launch_speed = 104'167 * mm / s,
         .lifetime = 4'000'000'000 * ns,
         .firing = {.automatic = true, .hit_yield = 50.0, .profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_grenade_launcher_s,
         .name = "grenade_launcher_s",
         .display_name = "Grenade Launcher S",
         .family = "grenade_launcher",
         .category = WeaponCategoryType::k_small,
         .projectile = ProjectileType::k_launcher_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_impulse,
         .cooldown = 400'000'000 * ns,
         .launch_speed = 69'444 * mm / s,
         .lifetime = 3'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_grenade_launcher_m,
         .name = "grenade_launcher_m",
         .display_name = "Grenade Launcher M",
         .family = "grenade_launcher",
         .category = WeaponCategoryType::k_medium,
         .projectile = ProjectileType::k_launcher_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_impulse,
         .cooldown = 400'000'000 * ns,
         .launch_speed = 69'444 * mm / s,
         .lifetime = 3'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_grenade_launcher_l,
         .name = "grenade_launcher_l",
         .display_name = "Grenade Launcher L",
         .family = "grenade_launcher",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_launcher_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_impulse,
         .cooldown = 400'000'000 * ns,
         .launch_speed = 69'444 * mm / s,
         .lifetime = 3'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_explosive}},
        {//
         .type = WeaponType::k_mortar,
         .name = "mortar",
         .display_name = "Mortar",
         .family = "mortar",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_mortar_shell,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_explosive,
         .cooldown = 1'800'000'000 * ns,
         .launch_speed = 100'000 * mm / s,
         .lifetime = 21'000'000'000 * ns,
         .firing = {.profile = DamageProfile::k_alpha}},
        {//
         .type = WeaponType::k_boom_blaster,
         .name = "boom_blaster",
         .display_name = "Boom Blaster",
         .family = "boom_blaster",
         .category = WeaponCategoryType::k_large,
         .projectile = ProjectileType::k_shockwave,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_shockwave,
         .cooldown = 1'200'000'000 * ns,
         .launch_speed = 69'444 * mm / s,
         .lifetime = 504'000'000 * ns,
         .firing = {.pellets = 7, .profile = DamageProfile::k_none}},
        {//
         .type = WeaponType::k_railgun,
         .name = "railgun",
         .display_name = "Railgun",
         .family = "railgun",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_rail_slug,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_kinetic,
         .cooldown = 1'500'000'000 * ns,
         .launch_speed = 5'000'000 * mm / s,
         .lifetime = 100'000'000 * ns,
         .firing = {.hit_yield = 250.0, .profile = DamageProfile::k_direct_impact}},
        {//
         .type = WeaponType::k_grapple,
         .name = "grapple",
         .display_name = "Grapple",
         .family = "grapple",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grapple_hook,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_none,
         .cooldown = 1'500'000'000 * ns,
         .launch_speed = 80'000 * mm / s,
         .lifetime = 1'000'000'000 * ns},
        {//
         .type = WeaponType::k_protector,
         .name = "protector",
         .display_name = "Protector",
         .family = "protector",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_deployable_protector,
         .cooldown = 0 * ns,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_marker,
         .name = "marker",
         .display_name = "Marker Turret",
         .family = "marker",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_none,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_deployable_marker,
         .cooldown = 0 * ns,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         // arm throwables: one weapon per behavior x payload; mines explode like grenades
         .type = WeaponType::k_grenade_impact_explosive,
         .name = "grenade_impact_explosive",
         .display_name = "Impact Grenade (Explosive)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_explosive,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_impact_impulse,
         .name = "grenade_impact_impulse",
         .display_name = "Impact Grenade (Impulse)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_impulse,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns,
         .firing = {}},
        {//
         .type = WeaponType::k_grenade_impact_shock,
         .name = "grenade_impact_shock",
         .display_name = "Impact Grenade (Shock)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_shock,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_impact_rubber,
         .name = "grenade_impact_rubber",
         .display_name = "Impact Grenade (Rubber)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_impact,
         .payload = PayloadType::k_rubber,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_bouncy_explosive,
         .name = "grenade_bouncy_explosive",
         .display_name = "Bouncy Grenade (Explosive)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_explosive,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 3'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_bouncy_impulse,
         .name = "grenade_bouncy_impulse",
         .display_name = "Bouncy Grenade (Impulse)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_impulse,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 3'000'000'000 * ns,
         .firing = {}},
        {//
         .type = WeaponType::k_grenade_bouncy_shock,
         .name = "grenade_bouncy_shock",
         .display_name = "Bouncy Grenade (Shock)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_shock,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 3'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_bouncy_rubber,
         .name = "grenade_bouncy_rubber",
         .display_name = "Bouncy Grenade (Rubber)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_bouncy,
         .payload = PayloadType::k_rubber,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 3'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_sticky_explosive,
         .name = "grenade_sticky_explosive",
         .display_name = "Sticky Grenade (Explosive)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_explosive,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_sticky_impulse,
         .name = "grenade_sticky_impulse",
         .display_name = "Sticky Grenade (Impulse)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_impulse,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns,
         .firing = {}},
        {//
         .type = WeaponType::k_grenade_sticky_shock,
         .name = "grenade_sticky_shock",
         .display_name = "Sticky Grenade (Shock)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_shock,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_grenade_sticky_rubber,
         .name = "grenade_sticky_rubber",
         .display_name = "Sticky Grenade (Rubber)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_grenade,
         .behavior = ImpactBehavior::k_sticky,
         .payload = PayloadType::k_rubber,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = 6'000'000'000 * ns},
        {//
         .type = WeaponType::k_mine_explosive,
         .name = "mine_explosive",
         .display_name = "Mine (Explosive)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_hover,
         .payload = PayloadType::k_explosive,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = k_infinite_lifetime},
        {//
         .type = WeaponType::k_mine_impulse,
         .name = "mine_impulse",
         .display_name = "Mine (Impulse)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_hover,
         .payload = PayloadType::k_impulse,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = k_infinite_lifetime,
         .firing = {}},
        {//
         .type = WeaponType::k_mine_shock,
         .name = "mine_shock",
         .display_name = "Mine (Shock)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_hover,
         .payload = PayloadType::k_shock,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = k_infinite_lifetime},
        {//
         .type = WeaponType::k_mine_rubber,
         .name = "mine_rubber",
         .display_name = "Mine (Rubber)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_hover,
         .payload = PayloadType::k_rubber,
         .cooldown = k_arm_throw_cooldown,
         .launch_speed = k_arm_throw_speed,
         .lifetime = k_infinite_lifetime},
        {//
         .type = WeaponType::k_ground_mine_explosive,
         .name = "ground_mine_explosive",
         .display_name = "Ground Mine (Explosive)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_explosive,
         .cooldown = k_arm_throw_cooldown,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_ground_mine_impulse,
         .name = "ground_mine_impulse",
         .display_name = "Ground Mine (Impulse)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_impulse,
         .cooldown = k_arm_throw_cooldown,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_ground_mine_shock,
         .name = "ground_mine_shock",
         .display_name = "Ground Mine (Shock)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_shock,
         .cooldown = k_arm_throw_cooldown,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         .type = WeaponType::k_ground_mine_rubber,
         .name = "ground_mine_rubber",
         .display_name = "Ground Mine (Rubber)",
         .family = "arm",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_mine,
         .behavior = ImpactBehavior::k_placed,
         .payload = PayloadType::k_rubber,
         .cooldown = k_arm_throw_cooldown,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
        {//
         // the free flag: launched by the flag pass, never equipped; its throw speed is derived
         // from the arm's throw energy
         .type = WeaponType::k_flag_throw,
         .name = "flag_throw",
         .display_name = "Flag",
         .family = "flag",
         .category = WeaponCategoryType::k_arm,
         .projectile = ProjectileType::k_flag,
         .behavior = ImpactBehavior::k_landing,
         .payload = PayloadType::k_none,
         .cooldown = k_arm_throw_cooldown,
         .lifetime = k_infinite_lifetime,
         .firing = {.pellets = 0}},
    });

static_assert(k_weapons.size() == toUnderlying(WeaponType::k_count), "one entry per WeaponType");
static_assert(isKeyedByIndex(k_weapons), "k_weapons must be ordered like WeaponType");

namespace detail {
consteval bool everyHitYieldRowLaunchesRounds() {
    for (auto const& w : k_weapons) {
        if (w.firing.hit_yield > 0.0 && (w.launch_speed <= 0 * mm / s || w.firing.pellets == 0)) {
            return false;
        }
    }
    return true;
}
consteval bool everyHitYieldIsNonNegative() {
    for (auto const& w : k_weapons) {
        if (w.firing.hit_yield < 0.0) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyHitYieldRowLaunchesRounds(),
              "every row with hit_yield > 0 has launch_speed > 0 and pellets > 0");
static_assert(detail::everyHitYieldIsNonNegative(), "hit_yield >= 0 on every row");

/// @brief all static properties of \ref WeaponType \p w
[[nodiscard]] constexpr WeaponDescription const& describe(WeaponType w) {  //
    return k_weapons[toUnderlying(w)];
}

[[nodiscard]] constexpr std::string_view name(WeaponType w) { return describe(w).name; }
[[nodiscard]] constexpr std::string_view displayName(WeaponType w) {
    return describe(w).display_name;
}
[[nodiscard]] constexpr WeaponCategoryType category(WeaponType w) { return describe(w).category; }

/// @brief Whether \p t is a melee-category weapon (`category(t) == WeaponCategoryType::k_melee`):
///        true for the sword, the shock baton and the speed lance, false for \ref
///        WeaponType::k_none and every other row
/// @pre `t` is a row of \ref k_weapons (`toUnderlying(t) < toUnderlying(WeaponType::k_count)`);
///      undefined otherwise (callers holding a raw byte check the range first)
[[nodiscard]] constexpr bool isMeleeWeapon(WeaponType t) {
    return category(t) == WeaponCategoryType::k_melee;
}
[[nodiscard]] constexpr ProjectileType projectile(WeaponType w) { return describe(w).projectile; }
[[nodiscard]] constexpr ImpactBehavior behavior(WeaponType w) { return describe(w).behavior; }
[[nodiscard]] constexpr PayloadType payload(WeaponType w) { return describe(w).payload; }

/// @brief Whether a hit by \p w can count as a midair: `describe(projectile(w)).midair`
/// @details the only place the rule is read; no weapon list. False for every weapon firing
///          a bullet (`isBullet`: pistol, revolver, shotgun, chaingun s/m/l) or
///          \ref ProjectileType::k_rail_slug (railgun), and for every weapon whose body is k_none,
///          k_grapple_hook, k_flag or k_shockwave (sword, shock baton, protector, marker, grapple,
///          flag throw, boom blaster);
///          true for every weapon whose body is k_ball, k_disc, k_bolt, k_grenade,
///          k_launcher_grenade, k_mine or k_mortar_shell (disc and shuriken launchers, impalers
///          and impaler XS and imploder XS, grenade launchers, thumper, mortar, ball launcher,
///          every thrown grenade and hover mine)
[[nodiscard]] constexpr bool countsMidair(WeaponType w) { return describe(projectile(w)).midair; }

/// @brief Whether \p t is thrown or placed by the arm: an arm-category weapon whose projectile is
///        \ref ProjectileType::k_grenade or \ref ProjectileType::k_mine (every behavior x payload)
[[nodiscard]] constexpr bool isArmThrowable(WeaponType t) {
    WeaponDescription const& d = describe(t);
    return d.category == WeaponCategoryType::k_arm &&
           (d.projectile == ProjectileType::k_grenade || d.projectile == ProjectileType::k_mine);
}

namespace detail {
/// \brief Whether every \ref isArmThrowable row launches at \ref k_arm_throw_speed, except the
///   \ref ImpactBehavior::k_placed rows, which launch at 0.
consteval bool everyThrownArmRowSharesArmThrowSpeed() {
    for (auto const& w : k_weapons) {
        if (!isArmThrowable(w.type)) {
            continue;
        }
        auto const expected =
            w.behavior == ImpactBehavior::k_placed ? 0 * mm / s : k_arm_throw_speed;
        if (w.launch_speed != expected) {
            return false;
        }
    }
    return true;
}
}  // namespace detail
static_assert(detail::everyThrownArmRowSharesArmThrowSpeed(),
              "every thrown arm row shares k_arm_throw_speed");

/// @brief Whether \p t is an arm item (a throwable, the grapple, the protector) rather than a
///        weapon for an inventory slot: arm category and not \ref WeaponType::k_railgun
/// @details the railgun is arm-only but a slot weapon (it sits in the arm slot and is fired)
[[nodiscard]] constexpr bool isArmItemWeapon(WeaponType t) {
    return category(t) == WeaponCategoryType::k_arm && t != WeaponType::k_railgun;
}

/// @brief Whether \p t fits only the arm slot: arm category and not an arm item (the railgun)
[[nodiscard]] constexpr bool isArmOnly(WeaponType t) {
    return category(t) == WeaponCategoryType::k_arm && !isArmItemWeapon(t);
}

/// @brief The arm throwable (\ref isArmThrowable) whose behavior is \p b and payload is \p p,
///        \ref WeaponType::k_none if no weapon has that combination
/// @details linear scan of \ref k_weapons; e.g. (k_placed, k_shock) is the shock ground mine,
///          (k_impact, k_kinetic) and (k_none, k_explosive) are k_none
[[nodiscard]] constexpr WeaponType armThrowWeapon(ImpactBehavior b, PayloadType p) {
    for (WeaponDescription const& d : k_weapons) {
        if (isArmThrowable(d.type) && d.behavior == b && d.payload == p) {
            return d.type;
        }
    }
    return WeaponType::k_none;
}

/// @brief The arm weapon of the default grenade: <tt>armThrowWeapon(k_bouncy, k_explosive)</tt>
inline constexpr WeaponType k_default_arm_throw =
    armThrowWeapon(ImpactBehavior::k_bouncy, PayloadType::k_explosive);
static_assert(k_default_arm_throw != WeaponType::k_none);

/// @brief The weapon whose \ref WeaponDescription::name is \p name, if any
/// @details exact, case-sensitive match; "none" names \ref WeaponType::k_none (it is a row);
///          "sword" names k_sword and "shock_baton" k_shock_baton; the sword's and the shock
///          baton's former tokens name nothing ("melee" is the slot's and the category's name);
///          a family name ("disc_launcher"), a display name ("Pistol") or "" names nothing
[[nodiscard]] constexpr std::optional<WeaponType> weaponFromName(std::string_view name) {
    for (WeaponDescription const& d : k_weapons) {
        if (d.name == name) {
            return d.type;
        }
    }
    return std::nullopt;
}

/// @brief Fallback when neither projectile nor payload has a color (later: the player's color)
inline constexpr Color k_default_weapon_color{255, 255, 255, 255};

/// @brief The weapon's color: its row's own `color` when set (the sword: a light grey, the
///        buckler: a pale blue, both distinct from the white speed lance and from
///        \ref k_default_weapon_color), else from its projectile and payload; a row without its own
///        colour whose payload is k_none takes its body's colour untinted (the revolver: the
///        heavy bullet's darker yellow; the pistol and shotgun: the light bullet's yellow)
/// @details without an own colour: a colored projectile keeps its color, mixed 50/50 with the
///          payload's if that payload tints (i.e., is not explosive); a projectile without color
///          (grenade, mine, none) shows the payload's color as is, else
///          \ref k_default_weapon_color. The four melee weapons are pairwise distinct: the
///          sword grey, the shock baton the shock payload's cyan, the speed lance the kinetic
///          payload's white, the buckler pale blue.
[[nodiscard]] constexpr Color color(WeaponType w) {
    if (auto const& own = describe(w).color) {
        return *own;
    }
    auto const& body = describe(projectile(w)).color;
    auto const& load = describe(payload(w));
    if (body) {
        return load.tints_projectile && load.color ? mix(*body, *load.color) : *body;
    }
    return load.color.value_or(k_default_weapon_color);
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
