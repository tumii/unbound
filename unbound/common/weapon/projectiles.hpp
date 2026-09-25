#pragma once

#include <array>        // for array, to_array
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                          // for Color
#include "unbound/common/enum.hpp"                           // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/projectile_description.hpp"  // for ProjectileDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief All projectiles and their properties, indexed by \ref ProjectileType
inline constexpr std::array k_projectiles = std::to_array<ProjectileDescription>(  //
    {
        {//
         .type = ProjectileType::k_none,
         .name = "None",
         .color = {255, 255, 255, 255}},
        {//
         .type = ProjectileType::k_bullet_light,
         .name = "Light Bullet",
         .color = {255, 220, 120, 255}},
        {//
         .type = ProjectileType::k_bullet_heavy,
         .name = "Heavy Bullet",
         .color = {255, 160, 60, 255}},
        {//
         .type = ProjectileType::k_bolt,
         .name = "Bolt",
         .color = {255, 0, 0, 255}},
        {//
         .type = ProjectileType::k_disc,
         .name = "Disc",
         .color = {0, 80, 255, 255}},
        {//
         .type = ProjectileType::k_grenade_shell,
         .name = "Grenade Shell",
         .color = {60, 200, 60, 255}},
        {//
         .type = ProjectileType::k_mortar_shell,
         .name = "Mortar Shell",
         .color = {20, 120, 20, 255}},
        {//
         .type = ProjectileType::k_rail_slug,
         .name = "Rail Slug",  //
         .color = {180, 60, 255, 255}},
        {//
         .type = ProjectileType::k_ball,
         .name = "Ball",
         .color = {255, 255, 0, 255}},
        {//
         .type = ProjectileType::k_flag,
         .name = "Flag",
         .color = {255, 255, 255, 255}},
    });

static_assert(k_projectiles.size() == toUnderlying(ProjectileType::k_count),
              "one entry per ProjectileType");
static_assert(isKeyedByIndex(k_projectiles), "k_projectiles must be ordered like ProjectileType");

/// @brief all static properties of \ref ProjectileType \p p
[[nodiscard]] constexpr ProjectileDescription const& describe(ProjectileType p) {
    return k_projectiles[toUnderlying(p)];
}

[[nodiscard]] constexpr std::string_view name(ProjectileType p) { return describe(p).name; }
[[nodiscard]] constexpr Color color(ProjectileType p) { return describe(p).color; }

}  // namespace weapon
}  // namespace common
}  // namespace unbound
