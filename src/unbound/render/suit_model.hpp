/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// How suits are drawn: the primitive body, the low-fidelity collision capsule, or the generated
// meshes. A data leaf with its two token conversions; the `graphics` config spells the same tokens
// as its `suit_model` EnumField choices (config and render may not depend on each other; an
// app-side test keeps the two spellings in step).
namespace unbound::render {

/// \brief How suits are drawn: `k_body` (the primitive body, default), `k_capsule` (the
///   low-fidelity option: the collision capsule) or `k_mesh` (every suit's body parts draw their
///   generated meshes, render/suit_mesh.hpp, in the 3D backend; the 2D backend draws `k_body`).
///   The `graphics` config's `suit_model` tokens are "body" | "capsule" | "mesh", in this order.
enum class SuitModel : std::uint8_t { k_body, k_capsule, k_mesh };

/// \brief "body" -> k_body, "capsule" -> k_capsule, "mesh" -> k_mesh; anything else
///   (case-sensitive, untrimmed, including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SuitModel> suitModelFromToken(std::string_view token) {
    if (token == "body") return SuitModel::k_body;
    if (token == "capsule") return SuitModel::k_capsule;
    if (token == "mesh") return SuitModel::k_mesh;
    return std::nullopt;
}

/// \brief The token of `model`; inverse of `suitModelFromToken`. Pure. An out-of-range enum
///   value yields "body".
[[nodiscard]] constexpr std::string_view suitModelToken(SuitModel model) {
    switch (model) {
        case SuitModel::k_capsule:
            return "capsule";
        case SuitModel::k_mesh:
            return "mesh";
        case SuitModel::k_body:
            break;
    }
    return "body";
}

}  // namespace unbound::render
