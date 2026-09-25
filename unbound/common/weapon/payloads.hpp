#pragma once

#include <array>        // for array, to_array
#include <optional>     // for optional, nullopt
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                       // for Color, mix
#include "unbound/common/enum.hpp"                        // for toUnderlying, isKeyedByIndex
#include "unbound/common/weapon/payload_description.hpp"  // for PayloadDescription

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief All payloads and their properties, indexed by \ref PayloadType
/// @details explosive is the reference: projectile colors are defined for it, so it has no tint
inline constexpr std::array k_payloads = std::to_array<PayloadDescription>(  //
    {
        {//
         .type = PayloadType::k_none,
         .name = "None",
         .tint = std::nullopt},
        {//
         .type = PayloadType::k_explosive,
         .name = "Explosive",
         .tint = std::nullopt},
        {//
         .type = PayloadType::k_kinetic,
         .name = "Kinetic",
         .tint = Color{255, 255, 255, 255}},
        {//
         .type = PayloadType::k_shock,
         .name = "Shock",
         .tint = Color{0, 255, 255, 255}},
    });

static_assert(k_payloads.size() == toUnderlying(PayloadType::k_count), "one entry per PayloadType");
static_assert(isKeyedByIndex(k_payloads), "k_payloads must be ordered like PayloadType");

/// @brief all static properties of \p p
[[nodiscard]] constexpr PayloadDescription const& describe(PayloadType p) {  //
    return k_payloads[toUnderlying(p)];
}

[[nodiscard]] constexpr std::string_view name(PayloadType p) { return describe(p).name; }

/// @brief \p base as modified by payload \p p: unchanged without a tint, else mixed 50/50 with it
[[nodiscard]] constexpr Color tinted(Color const& base, PayloadType p) {
    auto const& tint = describe(p).tint;
    return tint ? mix(base, *tint) : base;
}

}  // namespace weapon
}  // namespace common
}  // namespace unbound
