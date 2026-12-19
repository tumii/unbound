/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"

// CORE's grown skin: the anatomy undersuit with muscle ellipsoids fused onto it by a smooth
// minimum, one seamless solid per part, fuller from the light to the heavy. Every shape is relative
// to the part's anatomy host, so it scales with every suit's proportions. Pure; `buildSuitMeshes`
// (suit_mesh.hpp) meshes it as the base of every anatomy part of the `k_grown_muscle` style.
// The female skin is the same rule on the female body: the breasts stand in place of the pectorals
// and the female seat in place of the glute and hip muscles (render/female_form.hpp).
namespace unbound::render3d {

/// \brief How a muscle is anchored on its host: on a limb (capsule) or on a torso box.
enum class MuscleAnchor : std::uint8_t { k_limb, k_box };

/// \brief One muscle of the CORE skin: an ellipsoid on its part kind's host.
/// \detail Limb (host `a`, `b`, `u = unit(b - a)`, `L = |b - a|`, `r(s)` the radius at
///   along-share `s`): `d` is `dir` made orthogonal to `u`; apex `P = a + s L u + (1 + F bulge)
///   r(s) d`; centre `C = P - depth r(s) d`; radii `radii[0] L` along `u`, `depth r(s)` along `d`,
///   `radii[1] r(s)` along `cross(u, d)`. Box (host centre `c`, half size `hy` up; `hx(y)` and
///   `hz(y)` the half sizes right and forward at height share `y`, linear from the bottom to the
///   top face): the face point `Q` has the two `position` coordinates and `+-1` along `dir` (`(x,
///   y)` with `z = dir.z` for `+-z`, `(x, z)` with `y = 1` for `+y`, `(y, z)` with `x = dir.x` for
///   `+-x`), `Q = c + (x hx(y), y hy, z hz(y))`; `h` the half size along `dir`; apex `P = Q + F
///   bulge h dir`; centre `C = P - depth h dir`; radii `depth h` along `dir`, `radii[0]` and
///   `radii[1]` times the face's two half sizes along its two axes, x before y before z. `F` is the
///   suit's `k_core_muscle_fullness`.
struct CoreMuscle {
    BodyPartKind kind;
    MuscleAnchor anchor;
    /// Limb: `{along share s, 0}`. Box: the two face coordinates.
    std::array<float, 2> position;
    /// Unit, in model axes `(x, y, z) = (right, up, forward)` of the rest body frame, right side;
    /// never parallel to a limb.
    std::array<float, 3> dir;
    float bulge;
    float depth;
    /// Limb: `{along share of L, width share of r}`. Box: shares of the face's half sizes.
    std::array<float, 2> radii;
};

/// \brief The model-axes `x` and `z` of the thigh's two slanted muscles' direction `(0.6, 0, 1)`.
inline constexpr float k_thigh_side_x = 0.514496f;
inline constexpr float k_thigh_side_z = 0.857493f;

/// \brief Every CORE muscle of the centre parts and the right side; a centre pair is listed
///   twice, mirrored; a left part wears its right twin's. `k_neck` has none. Order: pectorals,
///   lats; rectus rows, obliques, flank masses; trapezius; glutes, hip masses; deltoid, biceps,
///   triceps; extensor, flexor; quadriceps, vastus lateralis, vastus medialis, hamstring; calf,
///   soleus.
/// \detail Static_asserted: every `kind` is `hasAnatomy` and not `k_neck`; every `dir` unit
///   (1e-3) and, for a box anchor, one of `+-x`, `+-z`, `+y`; `0 < bulge < depth`; every radius
///   share positive; every box muscle off the centre plane has a twin with its `x` negated (the
///   face coordinate, or `dir.x` on a side face).
///   Held by the table's values, as the clearance clause of `buildSuitMeshes`, on every suit: at
///   `rounding / 2` of the abdomen above its bottom plane, the pelvis skin stands at or past the
///   abdomen skin on `+-x`.
/// \todo ISSUE 26-11-02-04 CORE muscles: what the art review left open
/// \todo ISSUE 26-11-02-05 CORE forearm mounts stand off the grown forearm
inline constexpr std::array<CoreMuscle, 31> k_core_muscles{{
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {0.52f, 0.3f},
     {0, 0, 1},
     0.2f,
     0.32f,
     {0.5f, 0.42f}},
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {-0.52f, 0.3f},
     {0, 0, 1},
     0.2f,
     0.32f,
     {0.5f, 0.42f}},
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {0.05f, -0.15f},
     {1, 0, 0},
     0.1f,
     0.2f,
     {0.8f, 0.75f}},
    {BodyPartKind::k_chest,
     MuscleAnchor::k_box,
     {0.05f, -0.15f},
     {-1, 0, 0},
     0.1f,
     0.2f,
     {0.8f, 0.75f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.24f, 0.62f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.36f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.24f, 0.62f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.36f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.24f, 0.0f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.36f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.24f, 0.0f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.36f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.24f, -0.5f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.3f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.24f, -0.5f},
     {0, 0, 1},
     0.12f,
     0.2f,
     {0.26f, 0.3f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.72f, 0.1f},
     {0, 0, 1},
     0.1f,
     0.2f,
     {0.34f, 0.6f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {-0.72f, 0.1f},
     {0, 0, 1},
     0.1f,
     0.2f,
     {0.34f, 0.6f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.2f, 0.0f},
     {1, 0, 0},
     0.05f,
     0.2f,
     {0.55f, 0.8f}},
    {BodyPartKind::k_abdomen,
     MuscleAnchor::k_box,
     {0.2f, 0.0f},
     {-1, 0, 0},
     0.05f,
     0.2f,
     {0.55f, 0.8f}},
    {BodyPartKind::k_yoke,
     MuscleAnchor::k_box,
     {0.42f, -0.15f},
     {0, 1, 0},
     0.3f,
     0.55f,
     {0.6f, 0.7f}},
    {BodyPartKind::k_yoke,
     MuscleAnchor::k_box,
     {-0.42f, -0.15f},
     {0, 1, 0},
     0.3f,
     0.55f,
     {0.6f, 0.7f}},
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {0.5f, -0.15f},
     {0, 0, -1},
     0.22f,
     0.34f,
     {0.52f, 0.6f}},
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {-0.5f, -0.15f},
     {0, 0, -1},
     0.22f,
     0.34f,
     {0.52f, 0.6f}},
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {0.45f, 0.0f},
     {1, 0, 0},
     0.3f,
     0.45f,
     {0.6f, 0.85f}},
    {BodyPartKind::k_pelvis,
     MuscleAnchor::k_box,
     {0.45f, 0.0f},
     {-1, 0, 0},
     0.3f,
     0.45f,
     {0.6f, 0.85f}},
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.15f, 0.0f},
     {1, 0, 0},
     0.34f,
     0.6f,
     {0.26f, 1.25f}},
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.46f, 0.0f},
     {0, 0, 1},
     0.38f,
     0.55f,
     {0.3f, 0.85f}},
    {BodyPartKind::k_upper_arm,
     MuscleAnchor::k_limb,
     {0.42f, 0.0f},
     {0, 0, -1},
     0.38f,
     0.55f,
     {0.34f, 0.9f}},
    {BodyPartKind::k_forearm,
     MuscleAnchor::k_limb,
     {0.22f, 0.0f},
     {1, 0, 0},
     0.26f,
     0.42f,
     {0.26f, 0.95f}},
    {BodyPartKind::k_forearm,
     MuscleAnchor::k_limb,
     {0.2f, 0.0f},
     {-1, 0, 0},
     0.24f,
     0.4f,
     {0.24f, 0.9f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.42f, 0.0f},
     {0, 0, 1},
     0.3f,
     0.46f,
     {0.36f, 0.8f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.45f, 0.0f},
     {k_thigh_side_x, 0, k_thigh_side_z},
     0.3f,
     0.46f,
     {0.34f, 0.8f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.68f, 0.0f},
     {-k_thigh_side_x, 0, k_thigh_side_z},
     0.24f,
     0.4f,
     {0.22f, 0.7f}},
    {BodyPartKind::k_thigh,
     MuscleAnchor::k_limb,
     {0.45f, 0.0f},
     {0, 0, -1},
     0.26f,
     0.45f,
     {0.38f, 0.65f}},
    {BodyPartKind::k_shin,
     MuscleAnchor::k_limb,
     {0.26f, 0.0f},
     {0, 0, -1},
     0.34f,
     0.5f,
     {0.36f, 0.9f}},
    {BodyPartKind::k_shin,
     MuscleAnchor::k_limb,
     {0.55f, 0.0f},
     {0, 0, -1},
     0.14f,
     0.3f,
     {0.3f, 0.7f}},
}};

/// \brief Per `SuitType`, the share of each muscle's `bulge` a suit grows: the light lean, the
///   heavy full (strictly increasing, static_asserted).
inline constexpr std::array<float, 3> k_core_muscle_fullness = {0.55f, 0.8f, 1.0f};

/// \brief The smooth-minimum blend (mm) that fuses the muscles into the skin.
inline constexpr double k_core_muscle_blend_mm = 28.0;

/// \brief The smooth-minimum blend (mm) that fuses one part's muscles into each other; smaller
///   than `k_core_muscle_blend_mm`, so neighbours keep a shallow groove.
inline constexpr double k_core_muscle_union_mm = 14.0;

/// \brief The coarsest surface-nets cell (mm) of the CORE skin.
inline constexpr double k_core_skin_cell_max_mm = 14.0;

/// \brief The CORE heavy's dome shells: polar grid, fine enough that a dome's cell lies well below
///   the dome's rise and its rim stays round, gap to the skin (mm), shell thickness (mm).
inline constexpr int k_core_dome_rings = 12;
inline constexpr int k_core_dome_segments = 48;
inline constexpr float k_core_dome_gap_mm = 4.0f;
inline constexpr float k_core_dome_thickness_mm = 6.0f;

/// \brief The bounds a dome keeps: how far (mm) by its site's outside function, a lower bound of
///   the true distance to the drawn surface, any inner-face grid
///   point and any outer-ring point stands off, and the most two neighbouring grid vertices'
///   normals turn (degrees).
inline constexpr double k_core_dome_standoff_max_mm = 32.0;
inline constexpr double k_core_dome_rim_standoff_max_mm = 14.0;
inline constexpr double k_core_dome_turn_max_deg = 13.0;
/// \brief The least distance (mm) at rest from a shoulder dome's shell to an arm socket's joint
///   ball.
inline constexpr double k_core_dome_socket_clear_mm = 70.0;

/// \brief The triangle budget of one CORE suit's anatomy bases together. The heavy's shells lie
///   outside it: `k_core_dome_rings` and `k_core_dome_segments` fix their count.
inline constexpr std::size_t k_core_skin_suit_triangle_max = 72000;

/// \brief The female CORE skin's triangle budget: a female suit's `buildCoreSkinPartMesh(suit,
///   Gender::k_female, i)` over every part with `hasAnatomy` together have at most this many
///   triangles, on every suit.
inline constexpr std::size_t k_female_core_skin_suit_triangle_max = 90000;

namespace detail {

/// \brief Whether `m` keeps the per-row relations `k_core_muscles` documents.
[[nodiscard]] consteval bool coreMuscleRowWellFormed(CoreMuscle const& m) {
    auto const [x, y, z] = m.dir;
    float const squared = (x * x) + (y * y) + (z * z);
    bool const is_box_dir = (y == 0.0f && z == 0.0f && (x == 1.0f || x == -1.0f)) ||
                            (x == 0.0f && y == 0.0f && (z == 1.0f || z == -1.0f)) ||
                            (x == 0.0f && y == 1.0f && z == 0.0f);
    return hasAnatomy(m.kind) && m.kind != BodyPartKind::k_neck && squared - 1.0f < 1e-3f &&
           1.0f - squared < 1e-3f && (m.anchor == MuscleAnchor::k_limb || is_box_dir) &&
           m.bulge > 0.0f && m.bulge < m.depth && m.radii[0] > 0.0f && m.radii[1] > 0.0f;
}

/// \brief Whether box muscle `m` has a twin in the table mirrored in `x`.
[[nodiscard]] consteval bool hasCoreMuscleTwin(CoreMuscle const& m) {
    bool const side_face = m.dir[0] != 0.0f;
    if (m.anchor != MuscleAnchor::k_box || (!side_face && m.position[0] == 0.0f)) return true;
    std::array<float, 2> const position =
        side_face ? m.position : std::array<float, 2>{-m.position[0], m.position[1]};
    std::array<float, 3> const dir{-m.dir[0], m.dir[1], m.dir[2]};
    for (CoreMuscle const& other : k_core_muscles) {
        if (other.kind == m.kind && other.position == position && other.dir == dir &&
            other.bulge == m.bulge && other.depth == m.depth && other.radii == m.radii) {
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

/// \brief Muscle `muscle`'s apex on part `part_index` of `suit` in the rest body frame, right
///   side or centre (mm, `(right, forward, up)`), and its unit direction there (`CoreMuscle`'s `P`
///   and `d` or `dir`, fullness `k_core_muscle_fullness[suit]`).
/// \detail The apex lies outside the plain undersuit, and its height over it along the direction
///   grows strictly from the light to the medium to the heavy. It lies on the muscle's own
///   ellipsoid, so `coreSkinOutsideMm` at it is at most 0 (1e-9) where no other muscle of the part
///   contains the apex and the apex stands at least `k_core_muscle_blend_mm +
///   k_core_muscle_union_mm` before every end plane of the part. The point
///   `coreMuscleReachMm(suit, kind) + 1` mm past the apex along the direction lies outside the
///   skin. Pure.
/// \pre `suit` valid; `suitCoreBody(suit)[part_index].kind == muscle.kind`, on the right side or
///   the centre.
[[nodiscard]] std::pair<std::array<double, 3>, std::array<double, 3>> coreMuscleApex(
    suit::SuitType suit, std::size_t part_index, CoreMuscle const& muscle);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the CORE skin of part
///   `part_index` of `suit`: `smin(U, M, k_core_muscle_blend_mm)`, `M` the part's muscles' `m`
///   folded in table order by `smin(·, ·, k_core_muscle_union_mm)`, `U = undersuitOutsideMm(suit,
///   part_index, ·)`, `m = (|D⁻¹ R (p - C)| - 1) min(radii)` the muscle's ellipsoid bound (`R` into
///   its axes, `D` its radii), `smin(f, g, k) = min(f, g) - max(k - |f - g|, 0)² / (4 k)`. A left
///   part's value is its right twin's at the point mirrored in `right`. On the `k_chest` part `U`
///   is `smin(undersuitOutsideMm(suit, part_index, ·), spineRidgeDrawnOutsideMm(suit, ·),
///   k_core_muscle_union_mm)` (render/spine_foot.hpp: the ridge of render/pack_ridge.hpp with a
///   fillet where each main trunk leaves its foot), so the chest's skin carries the ridge as one
///   solid. Negative inside; never above the Euclidean distance to its zero set, but on `k_chest`
///   only away from the ridge: the ridge's own value is a bound its cuts raise, and the chest
///   dome's spokes lie on the front, where it holds. Every point inside the plain undersuit or, on
///   `k_chest`, the spine ridge is inside. A part with no muscle is exactly its undersuit.
///   On the `k_pelvis` part the value is `smin` of the above with `seatFormOutsideMm(suit, ·)`
///   (render/seat_form.hpp) by `k_seat_blend_mm`: the skin carries the glutes. Every point inside
///   a glute is inside.
///   On the `k_yoke` part the value is `smin` of the above with `neckFormOutsideMm(suit, ·)`
///   (render/neck_form.hpp) by `k_neck_fillet_blend_mm`: the skin carries the neck fillets. Every
///   point inside the neck form is inside.
/// \detail End planes: `M` is first windowed by `M = smax(M, k_core_muscle_blend_mm + t,
///   k_core_muscle_union_mm)` folded over the part's end planes, `t` the signed distance past the
///   plane (`k_upper_arm` and `k_thigh`: `b`; `k_forearm` and `k_shin`: `a` and `b`; `k_abdomen`:
///   its bottom face; each across the host's axis), `smax(f, g, k) = max(f, g) + max(k - |f - g|,
///   0)² / (4 k)`. So at and past an end plane the skin's surface is the undersuit's, whatever the
///   table holds: no muscle or blend overhangs the next part. Pure.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                       double forward, double up);

/// \brief `coreSkinOutsideMm(suit, part_index, ·)` on the body of `gender`. `Gender::k_male`:
///   exactly `coreSkinOutsideMm(suit, part_index, right, forward, up)`. `Gender::k_female`: the
///   same rule with `U = undersuitOutsideMm(suit, Gender::k_female, part_index, ·)`, the muscles
///   placed on `anatomyHost(suit, Gender::k_female, part_index)` and windowed by its end planes,
///   and:
///   - no `k_pelvis` row of `k_core_muscles` and no `k_chest` row facing `+z` (the pectorals: the
///     breasts take their place); every other row as the male's;
///   - on `k_chest`, `U` after the ridge union is further `smin(U, eggFormOutsideMm(bustForm(suit),
///     ·), bustBlendMm(suit))` (render/female_form.hpp): every point inside a breast is inside;
///   - on `k_pelvis` the seat term is `smin(·, femaleSeatJoinOutsideMm(suit, ·),
///     k_female_seat_blend_mm)`; with no pelvis muscle the value equals `smin(undersuitOutsideMm(
///     suit, Gender::k_female, part_index, ·), femaleSeatJoinOutsideMm(suit, ·),
///     k_female_seat_blend_mm)`, the female undersuit pelvis's solid;
///   - on `k_yoke` the male neck form, as the female undersuit.
///   Every point inside the female undersuit (`undersuitOutsideMm(suit, Gender::k_female,
///   part_index, ·) <= 0`) is inside. Pure.
/// \pre `suit` valid; `gender` declared; `hasAnatomy(genderCoreBody(suit,
/// gender)[part_index].kind)`.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, Gender gender, std::size_t part_index,
                                       double right, double forward, double up);

/// \brief How far (mm) `suit`'s CORE skin of a part of `kind` reaches past the plain undersuit:
///   the largest `undersuitOutsideMm` over the kind's muscles' apexes and their ellipsoids' 26
///   points in the axis and diagonal directions, plus `k_core_muscle_blend_mm / 4 +
///   k_core_muscle_union_mm / 2`; for `k_pelvis` also over the 26 points of the seat form
///   (`seatForm(suit)`) in the axis and diagonal directions; for `k_yoke` also
///   `k_neck_fillet_radius_share * neck_radius + k_neck_fillet_blend_mm / 4`
///   (render/neck_form.hpp), when larger: the neck form stands off the yoke by at most its radius,
///   the union by a quarter of the blend; 0 for a kind with no muscle (`k_neck`,
///   every kind without anatomy). Strictly increasing from the light to the heavy for each kind
///   with a muscle; no apex lies further off the undersuit. Pure.
/// \pre `suit` valid.
[[nodiscard]] float coreMuscleReachMm(suit::SuitType suit, BodyPartKind kind);

/// \brief The surface-nets cell (mm) of part `part_index`'s CORE skin:
///   `min(undersuitCellMm(suit, part_index), k_core_skin_cell_max_mm)`. Pure.
/// \pre as `coreSkinOutsideMm`.
[[nodiscard]] double coreSkinCellMm(suit::SuitType suit, std::size_t part_index);

/// \brief `min(undersuitCellMm(suit, gender, part_index), k_core_skin_cell_max_mm)`.
///   `Gender::k_male` equals `coreSkinCellMm(suit, part_index)`. Pure.
/// \pre as `coreSkinOutsideMm(suit, gender, part_index, ·)`.
[[nodiscard]] double coreSkinCellMm(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief Part `part_index`'s CORE skin in its bone's rest frame (as `buildUndersuitPartMesh`):
///   surface nets of `coreSkinOutsideMm(suit, part_index, ·)` over the axis-aligned bounds of the
///   drawn part and the muscles' ellipsoids (on `k_pelvis` also `seatFormBounds(suit)`, on
///   `k_yoke` also `neckFormBounds(suit)`), grown by
///   `k_core_muscle_blend_mm / 4 + k_core_muscle_union_mm / 2` and two cells on every side (rounded
///   up to whole cells, centred on the bounds), cell `coreSkinCellMm(suit, part_index)`; on
///   `k_chest` the bounds also hold `spineRidgeDrawnBounds(suit)` (render/spine_foot.hpp) with its
///   low `up` lowered to at most `spineRidgeBottomMm(suit)` less two cells, in the chest bone's
///   frame as the chest. Every
///   vertex `k_undersuit`. Closed, non-empty, deterministic; every vertex within one cell of the
///   skin's surface
///   (`|coreSkinOutsideMm| <= coreSkinCellMm` at it). On `k_chest` the mesh reaches the ridge's
///   rear on the mirror plane: for every height `u` with `F + 3 k_pack_shell_mm <= u <=
///   spineRidgeWholeSectionTopMm(suit)` some vertex lies within one cell in each axis of
///   `spineRidgeRearSeat(suit, 0, u, 0)`'s point (there the ridge stands more than
///   `k_core_muscle_union_mm` behind the undersuit, so the skin's surface is the ridge's). On
///   `k_chest` the ridge's foot is drawn: in the body frame (vertex plus the chest's rest joint)
///   some vertex lies below `F - k_pack_shell_mm`, behind `b_F - k_pack_shell_mm` (`b_F =
///   spineRidgeRearMm(suit, spineRidgeBottomMm(suit), 0)`, the core back at `F`) and with
///   `spineRidgeHalfWidthMm(suit, F) + k_pack_shell_mm < |right| <=
///   k_spine_foot_half_width_mm[suit]`, wider than the ridge's stem there (measured).
/// \pre as `coreSkinOutsideMm`.
[[nodiscard]] EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, std::size_t part_index);

/// \brief Part `part_index`'s CORE skin on the body of `gender`, with the guarantees of
///   `buildCoreSkinPartMesh(suit, part_index)` (frame, `k_undersuit` vertices, closed, non-empty,
///   deterministic, every vertex within one cell of the surface) over `coreSkinOutsideMm(suit,
///   gender, part_index, ·)`, the bounds of `genderBody(suit, gender)[part_index]` and the muscles'
///   ellipsoids, cell `coreSkinCellMm(suit, gender, part_index)`; on the female `k_pelvis`
///   `femaleSeatJoinBounds(suit)` in place of `seatFormBounds(suit)`, on the female `k_chest` the
///   bounds also holding `bustBounds(suit)`; the ridge clauses on `k_chest` as the male's.
///   `Gender::k_male`: exactly `buildCoreSkinPartMesh(suit, part_index)`.
/// \pre as `coreSkinOutsideMm(suit, gender, part_index, ·)`.
[[nodiscard]] EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, Gender gender,
                                                   std::size_t part_index);

}  // namespace unbound::render3d
