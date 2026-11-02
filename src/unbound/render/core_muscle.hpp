#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"

// CORE's grown skin: the anatomy undersuit with muscle ellipsoids fused onto it by a smooth
// minimum, one seamless solid per part, fuller from the light to the heavy. Every shape is relative
// to the part's anatomy host, so it scales with every suit's proportions. Pure; `buildSuitMeshes`
// (suit_mesh.hpp) meshes it as the base of every anatomy part of the `k_grown_muscle` style.
namespace unbound::render3d {

/// \brief How a muscle is anchored on its host: on a limb (capsule) or on a torso box.
enum class MuscleAnchor : std::uint8_t { k_limb, k_box };

/// \brief One muscle of the CORE skin: an ellipsoid on its part kind's host.
/// \detail Limb (host `a`, `b`, `u = unit(b - a)`, `L = |b - a|`, `r(s)` the radius at along-share
///   `s`): `d` is `dir` made orthogonal to `u`; apex `P = a + s L u + (1 + F bulge) r(s) d`; centre
///   `C = P - depth r(s) d`; radii `radii[0] L` along `u`, `depth r(s)` along `d`, `radii[1] r(s)`
///   along `cross(u, d)`.
///   Box (host centre `c`, half size `hy` up; `hx(y)` and `hz(y)` the half sizes right and forward
///   at height share `y`, linear from the bottom to the top face): the face point `Q` has the two
///   `position` coordinates and `+-1` along `dir` (`(x, y)` with `z = dir.z` for `+-z`, `(x, z)`
///   with `y = 1` for `+y`), `Q = c + (x hx(y), y hy, z hz(y))`; `h` the half size along `dir`;
///   apex `P = Q + F bulge h dir`; centre `C = P - depth h dir`; radii `depth h` along `dir`,
///   `radii[0]` and `radii[1]` times the face's two half sizes along its two axes, x before y
///   before z.
///   `F` is the suit's `k_core_muscle_fullness`.
struct CoreMuscle {
    BodyPartKind kind;
    MuscleAnchor anchor;
    /// Limb: `{along share s, 0}`. Box: the two face coordinates.
    std::array<float, 2> position;
    /// Unit, in model axes `(x, y, z) = (right, up, forward)`.
    std::array<float, 3> dir;
    float bulge;
    float depth;
    /// Limb: `{along share of L, width share of r}`. Box: shares of the face's half sizes.
    std::array<float, 2> radii;
};

/// \brief The model-axes `x` and `z` of the thigh's two slanted muscles' direction `(0.6, 0, 1)`.
inline constexpr float k_thigh_side_x = 0.514496f;
inline constexpr float k_thigh_side_z = 0.857493f;

/// \brief Every CORE muscle of the centre parts and the right side; a centre pair is listed twice,
///   mirrored; a left part wears its right twin's. `k_neck` has none.
/// \detail Static_asserted: every `kind` is `hasAnatomy` and not `k_neck`; every `dir` unit (1e-3)
///   and, for a box anchor, one of `+z`, `-z`, `+y`; `0 < bulge < depth`; every radius share
///   positive; every box muscle with a non-zero `x` face coordinate has a twin with it negated.
inline constexpr std::array<CoreMuscle, 23> k_core_muscles{{
    // Pectorals.
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {0.45f, 0.25f},
     {0, 0, 1},
     0.15f,
     0.35f,
     {0.42f, 0.32f}},
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {-0.45f, 0.25f},
     {0, 0, 1},
     0.15f,
     0.35f,
     {0.42f, 0.32f}},
    // Rectus abdominis.
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.22f, 0.55f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.22f, 0.55f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.22f, 0.05f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.22f, 0.05f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.22f, -0.45f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.22f, -0.45f},
     {0, 0, 1},
     0.10f,
     0.25f,
     {0.2f, 0.22f}},
    // Obliques.
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.75f, 0.0f},
     {0, 0, 1},
     0.08f,
     0.3f,
     {0.22f, 0.6f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.75f, 0.0f},
     {0, 0, 1},
     0.08f,
     0.3f,
     {0.22f, 0.6f}},
    // Trapezius.
    {BodyPartKind::k_yoke,
     MuscleAnchor::k_box,
     {0.5f, -0.2f},
     {0, 1, 0},
     0.25f,
     0.5f,
     {0.45f, 0.5f}},
    {BodyPartKind::k_yoke,
     MuscleAnchor::k_box,
     {-0.5f, -0.2f},
     {0, 1, 0},
     0.25f,
     0.5f,
     {0.45f, 0.5f}},
    // Glutes.
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {0.45f, -0.1f},
     {0, 0, -1},
     0.15f,
     0.35f,
     {0.4f, 0.45f}},
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {-0.45f, -0.1f},
     {0, 0, -1},
     0.15f,
     0.35f,
     {0.4f, 0.45f}},
    // Deltoid, biceps, triceps.
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.12f, 0},
     {1, 0, 0},
     0.30f,
     0.55f,
     {0.22f, 1.0f}},
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.5f, 0},
     {0, 0, 1},
     0.25f,
     0.45f,
     {0.3f, 0.7f}},
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.45f, 0},
     {0, 0, -1},
     0.25f,
     0.45f,
     {0.32f, 0.75f}},
    // Forearm extensor.
    {BodyPartKind::k_forearm,
     MuscleAnchor::k_limb,
     {0.25f, 0},
     {1, 0, 0},
     0.20f,
     0.45f,
     {0.25f, 0.8f}},
    // Quadriceps, vastus lateralis, vastus medialis, hamstring.
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.45f, 0},
     {0, 0, 1},
     0.18f,
     0.4f,
     {0.35f, 0.6f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.5f, 0},
     {k_thigh_side_x, 0, k_thigh_side_z},
     0.18f,
     0.45f,
     {0.3f, 0.7f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.78f, 0},
     {-k_thigh_side_x, 0, k_thigh_side_z},
     0.15f,
     0.45f,
     {0.18f, 0.6f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.5f, 0},
     {0, 0, -1},
     0.15f,
     0.45f,
     {0.35f, 0.8f}},
    // Calf.
    {BodyPartKind::k_shin,
     MuscleAnchor::k_limb,
     {0.3f, 0},
     {0, 0, -1},
     0.25f,
     0.5f,
     {0.25f, 0.85f}},
}};

/// \brief Per `SuitType`, the share of each muscle's `bulge` a suit grows: the light lean, the
///   heavy full (strictly increasing, static_asserted).
inline constexpr std::array<float, 3> k_core_muscle_fullness = {0.5f, 0.75f, 1.0f};

/// \brief The smooth-minimum blend (mm) that fuses a muscle into the skin.
inline constexpr double k_core_muscle_blend_mm = 12.0;

/// \brief The triangle budget of one CORE suit's anatomy bases together.
inline constexpr std::size_t k_core_skin_suit_triangle_max = 72000;

namespace detail {

/// \brief Whether `m` keeps the per-row relations `k_core_muscles` documents.
[[nodiscard]] consteval bool coreMuscleRowWellFormed(CoreMuscle const& m) {
    auto const [x, y, z] = m.dir;
    float const squared = (x * x) + (y * y) + (z * z);
    bool const is_box_dir =
        x == 0.0f && ((y == 0.0f && (z == 1.0f || z == -1.0f)) || (y == 1.0f && z == 0.0f));
    return hasAnatomy(m.kind) && m.kind != BodyPartKind::k_neck && squared - 1.0f < 1e-3f &&
           1.0f - squared < 1e-3f && (m.anchor == MuscleAnchor::k_limb || is_box_dir) &&
           m.bulge > 0.0f && m.bulge < m.depth && m.radii[0] > 0.0f && m.radii[1] > 0.0f;
}

/// \brief Whether box muscle `m` has a twin in the table with its `x` face coordinate negated.
[[nodiscard]] consteval bool hasCoreMuscleTwin(CoreMuscle const& m) {
    if (m.anchor != MuscleAnchor::k_box || m.position[0] == 0.0f) return true;
    for (CoreMuscle const& other : k_core_muscles) {
        if (other.kind == m.kind && other.position[0] == -m.position[0] &&
            other.position[1] == m.position[1] && other.dir == m.dir && other.bulge == m.bulge &&
            other.depth == m.depth && other.radii == m.radii) {
            return true;
        }
    }
    return false;
}

/// \brief Whether every row of `k_core_muscles` keeps its documented relations.
[[nodiscard]] consteval bool coreMusclesWellFormed() {
    for (CoreMuscle const& m : k_core_muscles) {
        if (!coreMuscleRowWellFormed(m) || !hasCoreMuscleTwin(m)) return false;
    }
    return true;
}

}  // namespace detail

static_assert(detail::coreMusclesWellFormed());
static_assert(k_core_muscle_fullness[0] < k_core_muscle_fullness[1] &&
              k_core_muscle_fullness[1] < k_core_muscle_fullness[2]);

/// \brief Muscle `muscle`'s apex on part `part_index` of `suit` in the body frame (mm, `(right,
///   forward, up)`) and its unit direction there (`CoreMuscle`'s `P` and `d` or `dir`, fullness
///   `k_core_muscle_fullness[suit]`). The apex lies on the muscle's ellipsoid, so
///   `coreSkinOutsideMm` at it is 0 within rounding (1e-9) where the plain undersuit is at least
///   `k_core_muscle_blend_mm` away, and below 0 elsewhere. Pure.
/// \pre `suit` valid; `suitCoreBody(suit)[part_index].kind == muscle.kind`, on the right side or
///   the centre.
[[nodiscard]] std::pair<std::array<double, 3>, std::array<double, 3>> coreMuscleApex(
    suit::SuitType suit, std::size_t part_index, CoreMuscle const& muscle);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the CORE skin of part
///   `part_index` of `suit`: `smin(U, min over the part's muscles of m, k_core_muscle_blend_mm)`,
///   `U = undersuitOutsideMm(suit, part_index, ·)`, `m = (|D⁻¹ R (p - C)| - 1) min(radii)` the
///   muscle's ellipsoid bound (`R` into its axes, `D` its radii), `smin(f, g, k) = min(f, g) -
///   max(k - |f - g|, 0)² / (4 k)`. A left part's value is its right twin's at the point mirrored
///   in `right`. Negative inside; never above the Euclidean distance to its zero set. Every point
///   inside the plain undersuit is inside. A part with no muscle is exactly its undersuit. Pure.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                       double forward, double up);

/// \brief How far (mm) `suit`'s CORE skin of a part of `kind` reaches past the plain undersuit by
///   its apexes: the largest `F bulge h` over the kind's muscles (`h` the host's radius at the
///   muscle or its half size along `dir`, `F` the suit's fullness) plus `k_core_muscle_blend_mm /
///   4`; 0 for a kind with no muscle (`k_neck`, every kind without anatomy). Pure.
/// \pre `suit` valid.
[[nodiscard]] float coreMuscleReachMm(suit::SuitType suit, BodyPartKind kind);

/// \brief Part `part_index`'s CORE skin in its bone's rest frame (as `buildUndersuitPartMesh`):
///   surface nets of `coreSkinOutsideMm(suit, part_index, ·)` over the drawn part's axis-aligned
///   bounds grown by `coreMuscleReachMm` and two cells on every side (rounded up to whole cells,
///   centred on the bounds), cell `undersuitCellMm(suit, part_index)`. Every vertex `k_undersuit`.
///   Closed, non-empty, deterministic; every vertex within one cell of the skin's surface
///   (`|coreSkinOutsideMm| <= undersuitCellMm` at it).
/// \pre as `coreSkinOutsideMm`.
[[nodiscard]] EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, std::size_t part_index);

}  // namespace unbound::render3d
