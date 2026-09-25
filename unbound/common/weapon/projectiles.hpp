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

/// @brief All projectiles and their properties, indexed by \ref ProjectileType
/// @details bodies and colors mirrored from src/unbound/physics/projectile_properties.hpp and
///          src/unbound/world/projectile_palette.hpp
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
         .air_drag = 2e-7 / mm},
        {//
         .type = ProjectileType::k_bullet_light,
         .name = "bullet_light",
         .display_name = "Light Bullet",
         .color = Color{255, 230, 51, 255},
         .radius = 60.0 * mm,
         .mass = 0.15 * kg,
         .air_drag = 5e-8 / mm},
        {//
         // TODO(review): reserved; body copied from the light bullet until heavy bullets land
         .type = ProjectileType::k_bullet_heavy,
         .name = "bullet_heavy",
         .display_name = "Heavy Bullet",
         .color = Color{255, 160, 60, 255},
         .radius = 60.0 * mm,
         .mass = 0.15 * kg,
         .air_drag = 5e-8 / mm},
        {//
         .type = ProjectileType::k_disc,
         .name = "disc",
         .display_name = "Disc",
         .color = Color{51, 102, 255, 255},
         .radius = 160.0 * mm,
         .mass = 6.0 * kg,
         .air_drag = 1e-8 / mm,
         .affected_by_gravity = false},
        {//
         .type = ProjectileType::k_bolt,
         .name = "bolt",
         .display_name = "Bolt",
         .color = Color{230, 26, 26, 255},
         .radius = 40.0 * mm,
         .mass = 0.3 * kg,
         .air_drag = 2e-8 / mm},
        {//
         .type = ProjectileType::k_grenade,
         .name = "grenade",
         .display_name = "Grenade",
         .color = std::nullopt,
         .radius = 70.0 * mm,
         .mass = 1.2 * kg,
         .restitution = 0.5,
         .air_drag = 1e-6 / mm},
        {//
         // a grenade body flying without gravity and with the mine's heavy drag (src:
         // k_mine_air_drag_coeff) until it settles
         .type = ProjectileType::k_mine,
         .name = "mine",
         .display_name = "Mine",
         .color = std::nullopt,
         .radius = 70.0 * mm,
         .mass = 1.2 * kg,
         .restitution = 0.5,
         .air_drag = 1e-3 / mm,
         .affected_by_gravity = false},
        {//
         .type = ProjectileType::k_mortar_shell,
         .name = "mortar",
         .display_name = "Mortar Shell",
         .color = Color{64, 204, 89, 255},
         .radius = 150.0 * mm,
         .mass = 10.0 * kg,
         .restitution = 0.2,
         .air_drag = 4.5e-6 / mm},
        {//
         .type = ProjectileType::k_rail_slug,
         .name = "rail_slug",
         .display_name = "Rail Slug",
         .color = Color{140, 255, 89, 255},
         .radius = 40.0 * mm,
         .mass = 0.1 * kg,
         .air_drag = 0.0 / mm,
         .affected_by_gravity = false,
         .beam = true},
        {//
         // TODO(review): src models the hook in physics/grapple*.hpp, only its radius is a
         // projectile number; mass/drag still to be decided
         .type = ProjectileType::k_grapple_hook,
         .name = "grapple_hook",
         .display_name = "Grapple Hook",
         .color = Color{255, 51, 204, 255},
         .radius = 50.0 * mm},
        {//
         // src physics/flag.hpp: k_flag_pole_radius_mm, k_flag_mass_kg, k_flag_air_drag_coeff.
         // No color: the team decides.
         .type = ProjectileType::k_flag,
         .name = "flag",
         .display_name = "Flag",
         .color = std::nullopt,
         .radius = 40.0 * mm,
         .mass = 10.0 * kg,
         .air_drag = 1e-5 / mm},
    });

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
