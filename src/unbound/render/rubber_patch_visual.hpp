/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/rubber_patch.hpp"

// How a rubber patch looks: the rim's blink schedule, the fragment uniform block the terrain and
// structure shaders paint it from, and the circle its burst sphere leaves in the 2D slice. Pure.
namespace unbound::render {

/// The most patches the terrain and structure shaders paint in one frame; sizes their arrays.
inline constexpr std::size_t k_max_drawn_rubber_patches = 16;
/// The width of a patch's rim band near the camera, measured inward from its radius. The shaders
/// widen the band to at least 2 screen pixels (`fwidth` of the distance to the centre), so it stays
/// a solid ring at range and at grazing angles. The band is painted in the full lit payload colour
/// (the fill inside it is mixed at `k_rubber_fill_strength`), so it reads as a border in the
/// blink's off-phases too; its emissive is `rim[i].x`.
inline constexpr double k_rubber_rim_width_mm = 150.0;
/// How far the paint pulls a fragment's lit colour towards the lit payload colour.
inline constexpr float k_rubber_fill_strength = 0.6f;
/// The 2D slice circle's fill alpha; also the rim ring's alpha while the rim is dark.
inline constexpr float k_rubber_2d_fill_alpha = 0.35f;
/// The span before a patch ends during which its rim blinks.
inline constexpr NanosecondI64 k_rubber_blink_window_ns = 3'000'000'000 * ns;

/// \brief The rim glow's brightness share for a patch of age `age_ns` (pose time minus its spawn
///   tick): 1 while steady, 1/2, 1/4, 1/8 during the on-phases of the last three seconds, 0 during
///   their off-phases and outside the patch's life.
/// \detail With L = k_rubber_patch_lifetime_ns and W = k_rubber_blink_window_ns (3 s): `age_ns < 0`
///   or `>= L` gives 0; `age_ns < L - W` gives 1. Otherwise `t = age_ns - (L - W)`, `k = t / 1 s`
///   (0, 1, 2), period `P = 1 s >> (k + 1)` (500, 250, 125 ms): `1 / 2^(k+1)` when `t mod P < P /
///   2`, else 0. So the last three seconds hold 2, 4 and 8 on-phases. Pure.
[[nodiscard]] float rubberPatchBlink(std::int64_t age_ns);

/// \brief The fragment uniform block terrain.frag and structure.frag read at slot 1, std140-trivial
///   (34 vec4, 544 bytes).
/// \detail `center_radius[i]` = centre in world mm (xyz) and radius in mm (w); `rim[i]` = (rim
///   emissive amount, 0, 0, 0); `color` = the rubber payload colour, rgb in [0, 1], a = 1; `params`
///   = (count, k_rubber_rim_width_mm, k_rubber_fill_strength, 0). Entries at or past `count` are 0.
struct RubberPatchFragUniforms {
    float center_radius[k_max_drawn_rubber_patches][4];  ///< centre xyz and radius, mm
    float rim[k_max_drawn_rubber_patches][4];            ///< rim emissive amount in x
    float color[4];                                      ///< payload colour, a = 1
    float params[4];                                     ///< count, rim width mm, fill strength, 0
};
static_assert(sizeof(RubberPatchFragUniforms) == 544);

/// \brief Packs the patches drawn this frame.
/// \detail Keeps the patches with `0 <= now_ns - toNanos(spawn_tick) < k_rubber_patch_lifetime_ns`;
///   when more than `k_max_drawn_rubber_patches` remain, the ones whose centres are nearest
///   `camera_mm` (ties: earlier in `patches`), nearest first; otherwise in `patches` order. Per
///   kept patch: centre = `patch.center` in mm, radius = `rubberPatchRadius(patch)` in mm, rim =
///   `glowPeak(k_glow_rubber_rim) * rubberPatchBlink(age)`. `color` = `weapon::describe(k_rubber)
///   .color` / 255. `overview` packs count 0 with `color` and the other params set. Pure.
/// \pre Every kept patch's `source_weapon` has a `weapon::Explosion`.
[[nodiscard]] RubberPatchFragUniforms makeRubberPatchFragUniforms(
    std::span<RubberPatch const> patches, Vec3d const& camera_mm, std::int64_t now_ns,
    bool overview);

/// \brief Where a patch's burst sphere meets the 2D slice: a circle in slice coordinates.
struct RubberSliceCircle {
    double along_mm = 0.0;   ///< the centre's signed distance along the slice from its origin
    double z_mm = 0.0;       ///< the centre's world z
    double radius_mm = 0.0;  ///< the circle's radius
};

/// \brief The circle in which the sphere of `rubberPatchRadius(patch)` around `patch.center` cuts
///   the vertical plane of `slice`, or nullopt when the plane misses it.
/// \detail With `u` = slice.direction's xy normalized and `q` = centre minus slice.origin (xy):
///   `along_mm = dot(q, u)`, `z_mm` = centre z, plane distance `h = |q.x * u.y - q.y * u.x|`;
///   `h >= R` gives nullopt, else `radius_mm = sqrt(R^2 - h^2)`.
/// \pre `slice.direction` has a non-zero xy part; `patch.source_weapon` has a `weapon::Explosion`.
[[nodiscard]] std::optional<RubberSliceCircle> rubberPatchSliceCircle(RubberPatch const& patch,
                                                                      Slice const& slice);

}  // namespace unbound::render
