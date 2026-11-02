#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "unbound/common/vec3.hpp"

// Pure geometry of a tube along a curve: a knot spline, its sampling into a tube path with
// transported frames, radius taper and arc length, and a point on the path by arc length. World
// millimetres throughout.
namespace unbound::render {

/// \brief Pieces per knot span of a tentacle's sampled path (engineering).
inline constexpr std::size_t k_tentacle_samples_per_span = 8;
/// \brief A tentacle's tip radius as a share of its root radius (engineering).
inline constexpr double k_tentacle_tip_share = 0.8;

/// \brief One cubic Bezier span: its four control points (world mm).
struct CubicSpan {
    std::array<Vec3<double>, 4> control_mm{};
};

/// \brief The point of `span` at parameter `t` (Bernstein form). `t` outside [0, 1] is
///   extrapolated by the same polynomial. Pure.
[[nodiscard]] Vec3<double> cubicSpanPoint(CubicSpan const& span, double t);

/// \brief The spline through `knots`, one span per consecutive pair.
/// \pre every knot finite.
/// \detail Knots closer than 1e-6 mm to the previous kept knot are dropped first; with fewer than
///   two left the result is empty. With the kept knots `K_0 .. K_m` (`m >= 1`), `d_i = |K_{i+1} -
///   K_i|`, `u_i = unit(K_{i+1} - K_i)` and the unit tangents `T_0 = u_0`, `T_m = u_{m-1}`, `T_i =
///   unit(d_i u_{i-1} + d_{i-1} u_i)` for `0 < i < m`, so the shorter neighbouring span's direction
///   weighs more (when that sum is shorter than 1e-9 mm, a fold back, `u_{i-1}`): span `i` is
///   `(K_i, K_i + T_i d_i / 3, K_{i+1} - T_{i+1} d_i / 3, K_{i+1})`. Consequences: `m` spans; span
///   `i` starts on `K_i` and ends on `K_{i+1}`; at every interior knot the two spans' tangent
///   directions are equal (both `T_i`); two knots give the straight segment; every point of span
///   `i` lies within `d_i / 3` of the segment `K_i K_{i+1}` (the curve lies in its control
///   polygon's hull). Pure, deterministic.
[[nodiscard]] std::vector<CubicSpan> knotSpline(std::span<Vec3<double> const> knots);

/// \brief One sample of a tube along a curve: its centre, unit tangent, the transported unit
///   frame `normal`, `across` (`across = cross(tangent, normal)`), its radius and its arc length
///   from the path's start (chord sum).
struct TubeSample {
    Vec3<double> center_mm{};
    Vec3<double> tangent{};
    Vec3<double> normal{};
    Vec3<double> across{};
    double radius_mm = 0.0;
    double arc_mm = 0.0;
};

/// \brief `spans` sampled into a tube path, `samples_per_span` pieces per span.
/// \pre `samples_per_span >= 1`; `root_radius_mm >= 0`, `tip_radius_mm >= 0`; every control point
///   finite.
/// \detail Empty `spans`: empty result. Otherwise the points `cubicSpanPoint(span_s, j / n)` for
///   every span in order and `j = 0 .. n - 1` (`n = samples_per_span`), then the last span's end
///   point: `n * spans.size() + 1` samples, the first on the first span's start, the last on the
///   last span's end. `arc_mm`: 0 at the first, then the running sum of the distances between
///   consecutive centres; with `L` the last sample's `arc_mm`, `radius_mm = root + (tip - root)
///   arc / L` (`root` everywhere when `L == 0`). `tangent`: the unit chord to the next sample (the
///   last sample: from the previous one); a chord shorter than 1e-9 mm keeps the previous
///   sample's tangent (the first sample: world `+x`). `normal`: for the first sample world `+z`
///   made orthogonal to the tangent (world `+x` when that is shorter than 1e-6), for every later
///   sample the previous `normal` made orthogonal to this tangent (the previous `across` when
///   that is shorter than 1e-6), normalised; `across = cross(tangent, normal)`. Every frame is
///   orthonormal and right-handed. Pure, deterministic.
[[nodiscard]] std::vector<TubeSample> sampleTube(std::span<CubicSpan const> spans,
                                                 std::size_t samples_per_span,
                                                 double root_radius_mm, double tip_radius_mm);

/// \brief The sample of `path` at arc length `arc_mm`, clamped to `[0, L]` (`L` the last
///   sample's `arc_mm`): `center_mm` and `radius_mm` linear between the two samples around it,
///   `tangent`, `normal`, `across` those of the lower one, `arc_mm` the clamped arc. At a sample's
///   own arc it returns that sample; of several samples at one arc, the last.
/// \pre `path` non-empty, its first `arc_mm` 0, its `arc_mm` non-decreasing (as `sampleTube` makes
///   it).
[[nodiscard]] TubeSample tubeSampleAt(std::span<TubeSample const> path, double arc_mm);

/// \brief The point `offset_mm` off the tube's axis at sample `index` of `path`, in the direction
///   `across cos(angle) + normal sin(angle)` of that sample, mitred at a bend.
/// \pre `index < path.size()`; `path` as `sampleTube` makes it.
/// \detail With `d` that direction and `c` the sample's centre: the first and last sample give `c
///   + d offset_mm`. An interior sample, with `t` its tangent, `p` the previous sample's tangent
///   and `m = unit(t + p)`, gives `c + (d - t dot(d, m) / dot(t, m)) offset_mm`: the point where
///   the line parallel to `t` at `offset_mm` from the axis meets the plane bisecting the bend. So a
///   chord between two consecutive such points keeps `offset_mm` from the tube's own chord along
///   its whole length, on the inside and the outside of a bend, where points offset along each
///   sample's own frame would cut into the tube. A bend sharper than 120 degrees (`dot(t, m) <
///   0.5`) gives `c + d offset_mm`. Never nearer `c` than `offset_mm`. Pure.
[[nodiscard]] Vec3<double> tubeMitredPoint(std::span<TubeSample const> path, std::size_t index,
                                           double angle, double offset_mm);

}  // namespace unbound::render
