#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// How suits are drawn (PLAN-suit-body-model): the primitive body or the low-fidelity collision
// capsule. A data leaf with its two token conversions; the `graphics` config spells the same
// tokens as its `suit_model` EnumField choices (config and render may not depend on each other;
// an app-side test keeps the two spellings in step).
namespace unbound::render {

/// \brief How suits are drawn: `k_body` (the primitive body, default) or `k_capsule` (the
///   low-fidelity option: the collision capsule). The `graphics` config's `suit_model` tokens
///   are "body" | "capsule", in this order.
enum class SuitModel : std::uint8_t { k_body, k_capsule };

/// \brief "body" -> k_body, "capsule" -> k_capsule; anything else (case-sensitive, untrimmed,
///   including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SuitModel> suitModelFromToken(std::string_view token) {
    if (token == "body") return SuitModel::k_body;
    if (token == "capsule") return SuitModel::k_capsule;
    return std::nullopt;
}

/// \brief The token of `model`; inverse of `suitModelFromToken`. Pure. An out-of-range enum
///   value yields "body".
[[nodiscard]] constexpr std::string_view suitModelToken(SuitModel model) {
    switch (model) {
        case SuitModel::k_capsule:
            return "capsule";
        case SuitModel::k_body:
            break;
    }
    return "body";
}

}  // namespace unbound::render
