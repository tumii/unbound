/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <functional>
#include <optional>

// Sphere tracing onto a signed distance bound: the cast every seated suit mesh is placed with.
// Pure; standard library only.
namespace unbound::render3d {

/// \brief Where a cast hit a solid: the point and the unit outward normal there.
struct SurfaceHit {
    std::array<double, 3> point{};
    std::array<double, 3> normal{};
};

/// \brief The first point where the ray from `origin` along `direction` meets the solid of the
///   signed function `outside` (mm, negative inside, never above the Euclidean distance to its
///   zero set), in the frame `outside` reads, by sphere tracing `F = outside`: steps of `0.9 F`
///   while `F > 0.01`, at most `max_mm` along the ray and 512 steps; the normal is the unit
///   central-difference gradient of `F` with half step 0.5 mm. Nothing on a miss (the ray leaves
///   `max_mm` or the step budget without reaching `F <= 0.01`), or when `origin` is inside the
///   solid (`F(origin) < 0`). An origin with `0 <= F(origin) <= 0.01` is its own hit.
/// \pre `direction` unit; `max_mm > 0`; `outside` a lower bound as stated (otherwise a step may
///   cross the surface and the hit is unspecified).
[[nodiscard]] std::optional<SurfaceHit> surfaceHit(
    std::function<double(std::array<double, 3> const&)> const& outside,
    std::array<double, 3> const& origin, std::array<double, 3> const& direction, double max_mm);

}  // namespace unbound::render3d
