#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/muscle.hpp"

// The high-detail undersuit's solid (PLAN-anatomy-mesh): the mesh-mode host parts (the core
// mannequin with a narrower neck end and pelvis underside), the muscles of `k_muscle_specs`
// (muscle.hpp) seated on them, and the smooth union of both, which the render side meshes. Double
// arithmetic; body frame (`right`, `forward`, `up`, mm) as `bodyPartOutsideMm` (body_solid.hpp).
namespace unbound {
inline namespace modelling {

/// \brief The part of `suitCoreBody(suit)` at `part_index` as the mesh-mode undersuit builds on it:
///   the core part, except `k_neck` with `end_radius = min(neck_radius, helmet_half.right * 7 /
///   10)` (integer mm, `/` truncating) and `k_pelvis` with `taper_bottom_half_right =
///   min(bottom, hip_half_width)`, `bottom` the core pelvis's bottom half width
///   (`taper_bottom_half_right`, or `half_extents.right` when that is 0); every other field equal
///   to the core part's. Never larger than the core part (contained in it). Pure.
/// \pre `suit` valid; `part_index < k_body_part_max`.
[[nodiscard]] BodyPart anatomyHost(suit::SuitType suit, std::size_t part_index);

/// \brief One placed muscle: its solid (`k_ellipsoid`, kind and side as `muscleSolids` states,
///   integer mm), the index of its host in `suitCoreBody(suit)`, the smooth-union blend (mm) and
///   its apex (body frame `(right, forward, up)`, mm, unrounded: the seated surface point plus
///   `n * h`).
struct MuscleSolid {
    Muscle muscle;
    BodySide side;
    std::size_t host_index;
    BodyPart solid;
    double blend_mm;
    std::array<double, 3> apex;
};

/// \brief Every muscle of `suit` placed by the seat rule of PLAN-anatomy-mesh Design §Muscles, in
///   `Muscle` order. A centre-host muscle (`k_chest`, `k_abdomen`, `k_pelvis`) whose anchor right
///   percent is 0 gives one `k_center` solid; any other centre-host muscle gives a mirrored pair,
///   left then right (sides `k_left`, `k_right`, both with the centre host's index); a side-host
///   muscle gives one solid on each side, left then right, each with the index of that side's
///   host part. Every solid's kind is its host's kind. Count: 31 with `k_muscle_specs`.
/// \detail Per right (or centre) solid, with `H = anatomyHost(suit, host_index)`, `spec` its row,
///   `n` the unit seat direction:
///   - reference sizes: a box host's `(right, forward, up)` half extents about its centre `a`,
///     except that on a `k_pelvis` host with a non-zero `taper_bottom_half_right` the `right`
///     reference is the box's half width at the anchor's own height, `bottom + (top - bottom) *
///     (1 + anchor_up / 100) / 2` (`top = half_extents.right`, `bottom =
///     taper_bottom_half_right`, real arithmetic), so the pelvis muscles follow its taper
///     (PLAN-body-proportions, developer 2026-10-06); a
///     capsule host's length `L = |b - a|`, axis `u = (b - a) / L`, and at `t = anchor_up / 100`
///     the axis point `a + u L t` and radius `r_t = radius + (end_radius - radius) t`;
///   - anchor `Q`: a box host's centre plus each anchor percent of the matching half extent; a
///     capsule host's axis point plus `anchor_right / 100 * r_t` along right and `anchor_forward /
///     100 * r_t` along forward;
///   - semi-axes: a box host's semi percent of each half extent; on a capsule host the body axis
///     with the largest `|u|` component takes its percent of `L`, the other two theirs of `r_t`;
///   - `h = proud_percent * muscleReliefPercent(suit) * drawnInflation(host kind, inflation) /
///     10000` (mm, real);
///   - `apex = Q + n t_h`, the smallest `t_h >= 0` with `bodyPartOutsideMm(H, Q + n t_h) >= h`,
///     by bisection to 1e-5 mm on `[0, 2 * the largest reference size + h]` (where `n` is not the
///     surface normal the apex therefore stands further along `n` than the surface point plus `h`);
///   - the semi-axes are rounded to the nearest mm (half away from zero), each at least 1 mm;
///     with `s_n` the rounded semi-axis along `n`'s axis, the solid's centre is `apex - n s_n`
///     rounded to the nearest mm per component (half away from zero), so the solid's extent along
///     `n` ends within 0.5 mm of the apex;
///   - `blend_mm = blend_percent * drawnInflation(host kind, inflation) / 100`.
///   So the apex lies outside `H` by `h` within 1e-3 mm (`bodyPartOutsideMm(H, apex)`); the
///   solid's centre lies strictly inside `H`; its semi-axis along `n` exceeds `h`. A left solid is
///   its right twin with `side = k_left` and its centre `mirroredAcrossRight` (semi-axes equal); a
///   `k_center` solid has centre `right == 0`. Deterministic. Table check: every anchor must lie
///   strictly inside its host and the search interval must reach `h`; a `k_muscle_specs` row that
///   breaks either aborts the program at the first call (the shipped table keeps both on every
///   suit).
/// \pre `suit` valid.
[[nodiscard]] std::vector<MuscleSolid> muscleSolids(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the undersuit of part
///   `part_index` of `suit`: `bodyPartOutsideMm(anatomyHost(suit, part_index), ·)` folded with
///   every muscle solid whose `host_index == part_index`, in `muscleSolids` order, by `smin(f, g,
///   k) = min(f, g) - max(k - |f - g|, 0)^2 / (4k)` with `g = bodyPartOutsideMm(solid, ·)` and `k =
///   blend_mm` (`min(f, g)` when `k == 0`). Negative inside. Pure.
/// \detail Since `smin <= min`, every point inside or on `anatomyHost` has a value `<= 0` (the
///   host is contained), and every point inside a muscle solid is inside. Without muscles
///   (`k_neck`, `k_yoke`) the value is the host's `bodyPartOutsideMm`; at a point whose distance
///   value to every muscle solid exceeds the host's by at least that solid's blend, the value is
///   the host's. Contracts on every suit and anatomy part (PLAN-anatomy-mesh A3): every point with
///   a negative value lies inside or on the drawn part
///   (`bodyPartOutsideMm(suitBody(suit)[part_index], ·) <= 0`), so the undersuit fits in the mid
///   model's drawn part and leaves the envelope's other half to the armour; every muscle apex of
///   the part has a value `<= 0.5` (the muscle shows, it is not swallowed by the blend).
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                        double forward, double up);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the mesh-mode helmet
///   shell of `suit`: `smin(E, J, k_h)` (the smooth minimum of `undersuitOutsideMm`) with `E`, `J`
///   the `bodyPartOutsideMm` of the core head ellipsoid and the core jaw box, each grown by
///   `inflation - armorLayout(suit).plate_thickness` (`inflatedPart`), and `k_h` the core jaw's
///   `rounding` (mm): the jaw guard flows out of the dome as a chin guard. Negative inside. Pure.
/// \detail Every point inside the core head or the core jaw is inside (the grown parts contain
///   them and `smin <= min`). Every `suitHelmetOptics(suit)` centre has a value in
///   `[-k_eye_orb_radius, k_eye_orb_radius / 2]` (seated: neither floating nor buried).
/// \pre `suit` valid.
[[nodiscard]] double helmetShellOutsideMm(suit::SuitType suit, double right, double forward,
                                          double up);

/// \brief As `helmetShellOutsideMm` with both parts grown by the full `inflation`: the head's
///   clearance envelope. Every point inside the shell is inside the envelope; every helmet vertex
///   of `buildSuitMeshes` (both layers of `k_head`) lies inside or within 0.5 mm of it.
/// \pre `suit` valid.
[[nodiscard]] double helmetEnvelopeOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

}  // namespace modelling
}  // namespace unbound
