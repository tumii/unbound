#pragma once

#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>

// The mesh quality level and the scale rules builders size generated meshes with. A level is a
// bound on the chord error; the cell and segment scales follow from it. Pure constexpr.
namespace unbound::render {

/// \brief How finely the generated meshes are built: `k_high` (the default) or `k_ultra` (about
///   twice the triangles on curved surfaces). The `graphics` config's `mesh_quality` tokens are
///   "high" | "ultra", in this order.
enum class MeshQuality : std::uint8_t { k_high, k_ultra };

/// \brief "high" -> k_high, "ultra" -> k_ultra; anything else (case-sensitive, untrimmed,
///   including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<MeshQuality> meshQualityFromToken(std::string_view token) {
    if (token == "high") return MeshQuality::k_high;
    if (token == "ultra") return MeshQuality::k_ultra;
    return std::nullopt;
}

/// \brief The token of `quality`; inverse of `meshQualityFromToken`. An out-of-range value yields
///   "high". Pure.
[[nodiscard]] constexpr std::string_view meshQualityToken(MeshQuality quality) {
    return quality == MeshQuality::k_ultra ? "ultra" : "high";
}

/// \brief The largest distance (mm) a mesh of `quality` may leave between a chord and the curve
///   it approximates: 0.5 for `k_high`, 0.25 for `k_ultra`. The two scales below follow from it.
///   An out-of-range value yields the `k_high` bound. Pure.
/// \detail A chord of length `l` on a curve of radius `c` errs by about `l^2 / (8 c)`, so halving
///   the bound scales lengths by `sqrt(1/2)`.
[[nodiscard]] constexpr double meshChordErrorMm(MeshQuality quality) {
    return quality == MeshQuality::k_ultra ? 0.25 : 0.5;
}

/// \brief The factor on a builder's `k_high` cell or step length: `sqrt(meshChordErrorMm(quality)
///   / meshChordErrorMm(k_high))`: 1 for `k_high`, `sqrt(0.5)` for `k_ultra`. An out-of-range
///   value yields 1. Pure.
[[nodiscard]] constexpr double meshCellScale(MeshQuality quality) {
    return quality == MeshQuality::k_ultra ? std::numbers::sqrt2 / 2.0 : 1.0;
}

/// \brief A builder's `k_high` segment count `high_count` at `quality`: `ceil(high_count /
///   meshCellScale(quality))`, so `high_count` for `k_high` and about 1.414 times it, rounded up,
///   for `k_ultra`. Pure.
/// \pre `high_count >= 1`.
[[nodiscard]] constexpr int segmentCount(int high_count, MeshQuality quality) {
    double const exact = static_cast<double>(high_count) / meshCellScale(quality);
    int const whole = static_cast<int>(exact);
    return static_cast<double>(whole) < exact ? whole + 1 : whole;
}

}  // namespace unbound::render
