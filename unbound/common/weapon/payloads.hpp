/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array, to_array
#include <cstddef>      // for size_t
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                       // for Color
#include "unbound/common/enum.hpp"                        // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/payload_description.hpp"  // for PayloadDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief All payloads and their properties, indexed by \ref PayloadType
/// @details explosive is the reference: projectile colors are defined for it, so it does not tint
inline constexpr std::array k_payloads = std::to_array<PayloadDescription>(  //
    {
        {//
         .type = PayloadType::k_none,
         .name = "none",
         .display_name = "None",
         .color = std::nullopt,
         .tints_projectile = false},
        {//
         .type = PayloadType::k_explosive,
         .name = "explosive",
         .display_name = "Explosive",
         .color = Color{230, 31, 26, 255},
         .tints_projectile = false},
        {//
         .type = PayloadType::k_kinetic,
         .name = "kinetic",
         .display_name = "Kinetic",
         .color = Color{255, 255, 255, 255},
         .tints_projectile = true},
        {//
         .type = PayloadType::k_impulse,
         .name = "impulse",
         .display_name = "Impulse",
         .color = Color{255, 140, 26, 255},
         .tints_projectile = true},
        {//
         .type = PayloadType::k_shock,
         .name = "shock",
         .display_name = "Shock",
         .color = Color{51, 242, 255, 255},
         .tints_projectile = true},
        {//
         .type = PayloadType::k_deployable_protector,
         .name = "protector",
         .display_name = "Protector",
         .color = Color{180, 180, 180, 255},
         .tints_projectile = false},
        {//
         .type = PayloadType::k_deployable_marker,
         .name = "marker",
         .display_name = "Marker",
         .color = Color{180, 180, 180, 255},
         .tints_projectile = false},
        {//
         .type = PayloadType::k_shockwave,
         .name = "shockwave",
         .display_name = "Shockwave",
         .color = std::nullopt,
         .tints_projectile = false},
        {//
         .type = PayloadType::k_rubber,
         .name = "rubber",
         .display_name = "Rubber",
         .color = Color{255, 51, 204, 255},
         .tints_projectile = true},
    });

static_assert(k_payloads.size() == toUnderlying(PayloadType::k_count), "one entry per PayloadType");
static_assert(isKeyedByIndex(k_payloads), "k_payloads must be ordered like PayloadType");

/// @brief all static properties of \ref PayloadType \p p
[[nodiscard]] constexpr PayloadDescription const& describe(PayloadType p) {  //
    return k_payloads[toUnderlying(p)];
}

[[nodiscard]] constexpr std::string_view name(PayloadType p) { return describe(p).name; }
[[nodiscard]] constexpr std::string_view displayName(PayloadType p) {
    return describe(p).display_name;
}

/// @brief The payload whose \ref PayloadDescription::name is \p name, if any
[[nodiscard]] constexpr std::optional<PayloadType> payloadFromName(std::string_view name) {
    for (auto const& p : k_payloads) {
        if (p.name == name) {
            return p.type;
        }
    }
    return std::nullopt;
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
