/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array, to_array
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                          // for Color
#include "unbound/common/enum.hpp"                           // for toUnderlying, isKeyedByIndex
#include "unbound/common/units.hpp"                          // for mm, kg
#include "unbound/common/weapon/projectile_description.hpp"  // for ProjectileDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// \brief The grenade body's mass, shared by `k_grenade` and `k_launcher_grenade`: 1.2 kg.
inline constexpr KilogramF64 k_grenade_mass = 1.2 * kg;
/// \brief The grenade body's bounce restitution, shared by `k_grenade` and `k_launcher_grenade`:
///   0.5.
inline constexpr double k_grenade_restitution = 0.5;
/// \brief The grenade body's air-drag coefficient, shared by `k_grenade` and
///   `k_launcher_grenade`: 1e-6 / mm.
inline constexpr PerMilliMeterF64 k_grenade_air_drag = 1e-6 / mm;

/// @brief All projectiles and their properties, indexed by \ref ProjectileType
inline constexpr std::array k_projectiles = std::to_array<ProjectileDescription>(  //
    {
        {//
         .type = ProjectileType::k_none,
         .name = "none",
         .display_name = "None",
         .color = std::nullopt},
        {//
         .type = ProjectileType::k_ball,
         .name = "ball",
         .display_name = "Ball",
         .color = Color{255, 255, 255, 255},
         .radius = 150.0 * mm,
         .mass = 5.0 * kg,
         .restitution = 0.9,
         .air_drag = 2e-7 / mm,
         .midair = true},
        {//
         .type = ProjectileType::k_bullet_light,
         .name = "bullet_light",
         .display_name = "Light Bullet",
         .color = Color{255, 230, 51, 255},
         .radius = 60.0 * mm,
         // mass: the ejected projectile, not the cartridge
         .mass = 0.04 * kg,
         .air_drag = 5e-8 / mm},
        {//
         .type = ProjectileType::k_bullet_heavy,
         .name = "bullet_heavy",
         .display_name = "Heavy Bullet",
         .color = Color{204, 184, 41, 255},
         .radius = 60.0 * mm,
         // mass: the ejected projectile, not the cartridge
         .mass = 0.04 * kg,
         .air_drag = 5e-8 / mm},
        {//
         .type = ProjectileType::k_disc,
         .name = "disc",
         .display_name = "Disc",
         .color = Color{51, 102, 255, 255},
         .radius = 160.0 * mm,
         // mass: the S round's; the M and L launchers fire heavier rounds (round_mass.hpp)
         .mass = 4.0 * kg,
         .air_drag = 1e-8 / mm,
         .affected_by_gravity = false,
         .midair = true},
        {//
         .type = ProjectileType::k_bolt,
         .name = "bolt",
         .display_name = "Bolt",
         .color = Color{230, 26, 26, 255},
         .radius = 40.0 * mm,
         .mass = 0.3 * kg,
         .air_drag = 2e-8 / mm,
         .midair = true},
        {//
         .type = ProjectileType::k_grenade,
         .name = "grenade",
         .display_name = "Grenade",
         .color = std::nullopt,
         .radius = 70.0 * mm,
         .mass = k_grenade_mass,
         .restitution = k_grenade_restitution,
         .air_drag = k_grenade_air_drag,
         .midair = true},
        {//
         // a grenade body flying without gravity and with the mine's heavy drag
         // until it settles
         .type = ProjectileType::k_mine,
         .name = "mine",
         .display_name = "Mine",
         .color = std::nullopt,
         .radius = 70.0 * mm,
         .mass = 1.2 * kg,
         .restitution = 0.5,
         .air_drag = 1e-3 / mm,
         .affected_by_gravity = false,
         .midair = true},
        // ISSUE 26-09-20-20 Mortar shell self-splash question and unarmed per-tick hits
        {//
         .type = ProjectileType::k_mortar_shell,
         .name = "mortar",
         .display_name = "Mortar Shell",
         .color = Color{64, 204, 89, 255},
         .radius = 150.0 * mm,
         .mass = 10.0 * kg,
         .restitution = 0.15,
         .air_drag = 4.5e-6 / mm,
         .midair = true},
        // ISSUE 26-09-07-02 Fix railgun colour and model readability
        {//
         .type = ProjectileType::k_rail_slug,
         .name = "rail_slug",
         .display_name = "Rail Slug",
         .color = Color{90, 255, 190, 255},
         .radius = 40.0 * mm,
         .mass = 0.1 * kg,
         .air_drag = 0.0 / mm,
         .affected_by_gravity = false,
         .beam = true},
        {//
         // no mass or drag: the hook never flies as a ProjectileState; it flies under gravity in
         // the owner's AgentGrapple, grappleCast sweeping this radius along each tick's segment
         .type = ProjectileType::k_grapple_hook,
         .name = "grapple_hook",
         .display_name = "Grapple Hook",
         .color = Color{255, 51, 204, 255},
         .radius = 50.0 * mm},
        {//
         // radius: the flag pole's radius. 10 kg, no bounce; drag ten times the grenade's. No
         // color: the team decides.
         .type = ProjectileType::k_flag,
         .name = "flag",
         .display_name = "Flag",
         .color = std::nullopt,
         .radius = 40.0 * mm,
         .mass = 10.0 * kg,
         .restitution = 0.0,
         .air_drag = 1e-5 / mm},
        {//
         // radius: a part's radius at the muzzle (it grows with the distance flown, see
         // kinematics::projectileRadius). The mass is read only by the direct-hit rule on
         // deployables: a part never takes part in a body collision.
         .type = ProjectileType::k_shockwave,
         .name = "shockwave",
         .display_name = "Shockwave",
         .color = Color{48, 48, 52, 255},
         .radius = 150.0 * mm,
         .mass = 1.0 * kg,
         .restitution = 1.0,
         .air_drag = 0.0 / mm,
         .affected_by_gravity = false},
        {//
         // contact: a 40 mm sphere like the bolt's; flight numbers as k_grenade's. Drawn as a
         // cylinder k_launcher_grenade_half_length long each way along its flight.
         .type = ProjectileType::k_launcher_grenade,
         .name = "launcher_grenade",
         .display_name = "Launcher Grenade",
         .color = std::nullopt,
         .radius = 40.0 * mm,
         .mass = k_grenade_mass,
         .restitution = k_grenade_restitution,
         .air_drag = k_grenade_air_drag,
         .midair = true},
    });

/// \brief Half the drawn length of the launcher shell (`ProjectileType::k_launcher_grenade`),
///   along its flight: 105 mm, so the drawn shell is 210 mm long.
inline constexpr MilliMeterI32 k_launcher_grenade_half_length = 105 * mm;

static_assert(k_projectiles.size() == toUnderlying(ProjectileType::k_count),
              "one entry per ProjectileType");
static_assert(isKeyedByIndex(k_projectiles), "k_projectiles must be ordered like ProjectileType");

/// @brief all static properties of \ref ProjectileType \p p
[[nodiscard]] constexpr ProjectileDescription const& describe(ProjectileType p) {
    return k_projectiles[toUnderlying(p)];
}

[[nodiscard]] constexpr std::string_view name(ProjectileType p) { return describe(p).name; }
[[nodiscard]] constexpr std::string_view displayName(ProjectileType p) {
    return describe(p).display_name;
}

/// @brief The projectile whose \ref ProjectileDescription::name is \p name, if any
[[nodiscard]] constexpr std::optional<ProjectileType> projectileTypeFromName(
    std::string_view name) {
    for (auto const& p : k_projectiles) {
        if (p.name == name) {
            return p.type;
        }
    }
    return std::nullopt;
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
