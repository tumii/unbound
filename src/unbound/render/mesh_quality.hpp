/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>

// The mesh quality level and the scale rules builders size generated meshes with. A level is a
// bound on the chord error and on the turn between neighbouring segments of a round part; the cell
// and segment scales follow from the chord bound. Pure.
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

/// \brief The largest turn (degrees) between neighbouring segments of a round part: 7.5 for
///   `k_high`, 5 for `k_ultra`. An out-of-range value yields the `k_high` turn. Pure.
[[nodiscard]] constexpr double meshSegmentTurnDeg(MeshQuality quality) {
    return quality == MeshQuality::k_ultra ? 5.0 : 7.5;
}

/// \brief A segment of a round part need not be shorter than this (mm) at `k_high`; at another
///   level it is scaled by `meshCellScale`. Engineering.
inline constexpr double k_mesh_facet_mm = 3.0;

/// \brief The fewest segments `segmentsAround` returns. Engineering.
inline constexpr int k_mesh_min_segments = 12;

/// \brief How many segments a full circle of radius `radius_mm` gets at `quality`.
/// \pre `radius_mm > 0` and finite; `quality` a declared enumerator. For `radius_mm <= 0` or a
///   non-finite value the result is `k_mesh_min_segments`.
/// \detail With `n_turn = ceil(360 / meshSegmentTurnDeg(quality))`, `n_facet = ceil(2 pi
///   radius_mm / (k_mesh_facet_mm * meshCellScale(quality)))` and `n_chord = ceil(pi / acos(1 -
///   e / radius_mm))` for `e = meshChordErrorMm(quality) < radius_mm`, else 0: the result is
///   `max(n_chord, min(n_turn, max(k_mesh_min_segments, n_facet)))` rounded up to a multiple
///   of 4 (a ring then has points on both axes, so mirrored parts stay mirror-symmetric). So it
///   is a multiple of 4, at least `k_mesh_min_segments`, never falls when `radius_mm` grows, is
///   never lower at `k_ultra` than at `k_high`, equals `n_turn` (48 at `k_high`, 72 at
///   `k_ultra`) for radii from 28 mm to 230 mm, and above that grows so the chord error stays
///   within `meshChordErrorMm(quality)`. `n_chord` is capped at 1,000,000, which no radius below
///   5 x 10^10 mm reaches; beyond the cap the result stays 1,000,000 and the chord bound no longer
///   holds. Pure.
[[nodiscard]] inline int segmentsAround(double radius_mm, MeshQuality quality) {
    if (!std::isfinite(radius_mm) || radius_mm <= 0.0) return k_mesh_min_segments;
    int const n_turn = static_cast<int>(std::ceil(360.0 / meshSegmentTurnDeg(quality)));
    double const facets =
        std::ceil(2.0 * std::numbers::pi * radius_mm / (k_mesh_facet_mm * meshCellScale(quality)));
    int const n_facet = facets < static_cast<double>(n_turn) ? static_cast<int>(facets) : n_turn;
    double const e = meshChordErrorMm(quality);
    double const chords =
        e < radius_mm ? std::ceil(std::numbers::pi / std::acos(1.0 - e / radius_mm)) : 0.0;
    int const n_chord = chords < 1.0e6 ? static_cast<int>(chords) : 1000000;
    int const turn_bound = n_facet > k_mesh_min_segments ? n_facet : k_mesh_min_segments;
    int const n = n_chord > turn_bound ? n_chord : turn_bound;
    return ((n + 3) / 4) * 4;
}

/// \brief How many bands a meridian arc of `arc_rad` radians on a sphere of `radius_mm` gets at
///   `quality`: `max(1, ceil(segmentsAround(radius_mm, quality) * arc_rad / (2 pi)))`, so a band
///   turns no more than a segment does. Pure.
/// \pre `0 < arc_rad <= 2 pi`; `radius_mm` and `quality` as `segmentsAround`. For `arc_rad <= 0`
///   or a NaN `arc_rad` the result is 1.
[[nodiscard]] inline int bandsOverArc(double radius_mm, double arc_rad, MeshQuality quality) {
    if (!(arc_rad > 0.0)) return 1;
    double const bands = std::ceil(static_cast<double>(segmentsAround(radius_mm, quality)) *
                                   arc_rad / (2.0 * std::numbers::pi));
    return bands > 1.0 ? static_cast<int>(bands) : 1;
}

}  // namespace unbound::render
