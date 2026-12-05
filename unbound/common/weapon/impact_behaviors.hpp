/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array, to_array
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/enum.hpp"  // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/impact_behavior_description.hpp"  // for ImpactBehaviorDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief All impact behaviors and their properties, indexed by \ref ImpactBehavior
/// @details the names of k_hover/k_placed are the grenade chassis tokens the loadout config
///          always stored ("mine", "ground_mine")
inline constexpr std::array k_impact_behaviors = std::to_array<ImpactBehaviorDescription>(  //
    {
        {//
         .type = ImpactBehavior::k_none,
         .name = "none",
         .display_name = "None"},
        {//
         .type = ImpactBehavior::k_impact,
         .name = "impact",
         .display_name = "Impact"},
        {//
         .type = ImpactBehavior::k_bouncy,
         .name = "bouncy",
         .display_name = "Bouncy"},
        {//
         .type = ImpactBehavior::k_sticky,
         .name = "sticky",
         .display_name = "Sticky"},
        {//
         .type = ImpactBehavior::k_hover,
         .name = "mine",
         .display_name = "Mine"},
        {//
         .type = ImpactBehavior::k_placed,
         .name = "ground_mine",
         .display_name = "Ground Mine"},
        {//
         .type = ImpactBehavior::k_landing,
         .name = "landing",
         .display_name = "Landing"},
    });

static_assert(k_impact_behaviors.size() == toUnderlying(ImpactBehavior::k_count),
              "one entry per ImpactBehavior");
static_assert(isKeyedByIndex(k_impact_behaviors),
              "k_impact_behaviors must be ordered like ImpactBehavior");

/// @brief all static properties of \ref ImpactBehavior \p b
[[nodiscard]] constexpr ImpactBehaviorDescription const& describe(ImpactBehavior b) {
    return k_impact_behaviors[toUnderlying(b)];
}

[[nodiscard]] constexpr std::string_view name(ImpactBehavior b) { return describe(b).name; }
[[nodiscard]] constexpr std::string_view displayName(ImpactBehavior b) {
    return describe(b).display_name;
}

/// @brief The behavior whose \ref ImpactBehaviorDescription::name is \p name, if any
[[nodiscard]] constexpr std::optional<ImpactBehavior> impactBehaviorFromName(
    std::string_view name) {
    for (auto const& b : k_impact_behaviors) {
        if (b.name == name) {
            return b.type;
        }
    }
    return std::nullopt;
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
