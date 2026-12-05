/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// How the 3D backend draws entity meshes for inspection. A data leaf with its two token
// conversions; the scene viewer's `--mesh-view` flag spells the same tokens.
namespace unbound::render {

/// \brief How the 3D backend draws entity meshes: `k_shaded` (the game's picture), `k_wireframe`
///   (triangle edges as pale lines, unlit) or `k_clay` (one grey material, lit, no patterns and no
///   glow). Scene viewer only; the game always draws `k_shaded`.
enum class MeshView : std::uint8_t { k_shaded, k_wireframe, k_clay };

/// \brief "shaded" -> k_shaded, "wireframe" -> k_wireframe, "clay" -> k_clay; anything else
///   (case-sensitive, untrimmed, including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<MeshView> meshViewFromToken(std::string_view token) {
    if (token == "shaded") return MeshView::k_shaded;
    if (token == "wireframe") return MeshView::k_wireframe;
    if (token == "clay") return MeshView::k_clay;
    return std::nullopt;
}

/// \brief The token of `view`; inverse of `meshViewFromToken`. An out-of-range value yields
///   "shaded". Pure.
[[nodiscard]] constexpr std::string_view meshViewToken(MeshView view) {
    switch (view) {
        case MeshView::k_wireframe:
            return "wireframe";
        case MeshView::k_clay:
            return "clay";
        case MeshView::k_shaded:
            break;
    }
    return "shaded";
}

}  // namespace unbound::render
