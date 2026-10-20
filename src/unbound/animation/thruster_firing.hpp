#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

// The rest-pose check that a thruster orb's flame stays out of the suit and out of the mesh-mode
// pack body (animation/pack_shell.hpp), the per-orb table of clear exhaust directions built from
// it, and the firing rule (`thrusterFiring`: which orbs fire along the wanted exhaust, the dark
// ones following it, a split fallback) over the thruster table in
// //unbound/modelling:suit (`suitThrusters`). Pure; never read by the
// simulation.
namespace unbound {

/// \brief The extra clearance (mm) a flame keeps from every obstacle (`flameObstaclePart`):
///   `k_thruster_exhaust_margin` (modelling/suit/thruster.hpp) in mm.
inline constexpr double k_thruster_clearance_margin_mm =
    static_cast<double>(k_thruster_exhaust_margin.numerical_value_in(mm));

/// \brief The direction every orb rests along when the suit does not jet, in its bone's axes
///   `(x, y, z) = (right, forward, up)`: down-back, `(0, -1/sqrt 2, -1/sqrt 2)`.
inline constexpr Vec3<double> k_thruster_idle_axis{0.0, -std::numbers::sqrt2 / 2.0,
                                                   -std::numbers::sqrt2 / 2.0};

/// \brief The radius (mm) of the flame of a pod of ball radius `pod_radius`, drawn as a cone of
///   length `length` (mm) from its outlet, at `along` (mm) past the outlet: `f * pod_radius * (1 -
///   along / length)` with `f = k_pod_outlet_radius_share` (modelling/suit/thruster.hpp), clamped
///   to `[0, f * pod_radius]`; `f * pod_radius` for every `along` when `length <= 0`. So the flame
///   is widest at the outlet, exactly as wide as the pod's cut-out floor, and narrows linearly to
///   its apex. Pure.
[[nodiscard]] inline double thrusterFlameRadiusMm(MilliMeterI32 pod_radius, double along,
                                                  double length) {
    double const outlet =
        k_pod_outlet_radius_share * static_cast<double>(pod_radius.numerical_value_in(mm));
    if (length <= 0.0) return outlet;
    return outlet * std::clamp(1.0 - (along / length), 0.0, 1.0);
}

namespace detail {

/// \brief The step (mm) between `flameObstaclePart`'s sample points.
inline constexpr double k_exhaust_sample_step_mm = 10.0;

}  // namespace detail

/// \brief The grid cell of the direction `d` (bone axes `(x, y, z) = (right, forward, up)`).
/// \pre `d` non-zero (it need not be unit). A zero `d` gives an unspecified cell.
/// \detail `N = k_thruster_clearance_cells_per_edge`. The major axis `m` is the axis of the
///   largest `|d_m|` (a tie goes to the earlier of x, y, z); face `f = 2 m + (d_m < 0 ? 1 : 0)`.
///   `(u, v)` are the other two components in axis order, divided by `|d_m|` (so in [-1, 1]);
///   `i = min(N - 1, floor((u + 1) / 2 * N))`, `j` likewise from `v`; the cell is `f N^2 + i N +
///   j`, in `[0, k_thruster_clearance_cells)`. Scaling `d` by a positive factor keeps the cell.
///   `N` is odd, so each face's middle cell is centred on its axis (straight down is a cell
///   centre) and negating `x` maps cells onto cells except on a cell boundary (`u` or `v` at `-1 +
///   2 k / N`, where the floor takes the upper cell). Pure.
[[nodiscard]] std::size_t thrusterClearanceCell(Vec3<double> const& d);

/// \brief The unit centre direction of `cell`: the face's major component `+-1`, `u = -1 + (2 i +
///   1) / N`, `v = -1 + (2 j + 1) / N`, normalised. `thrusterClearanceCell` of it returns `cell`.
/// \pre `cell < k_thruster_clearance_cells`.
[[nodiscard]] Vec3<double> thrusterClearanceCellCenter(std::size_t cell);

/// \brief False for `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand` (the arms are reworked
///   in steps 3 and 5 of the player-model redesign); true for every other kind, `k_backpack`
///   included.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind) {
    return kind != BodyPartKind::k_upper_arm && kind != BodyPartKind::k_elbow_joint &&
           kind != BodyPartKind::k_forearm && kind != BodyPartKind::k_hand;
}

/// \brief The lowest index in `parts` of an obstacle (`isThrusterObstacle`) that the exhaust column
///   of an orb at `center` (mm, same frame as `parts`) with ball `radius`, along unit `exhaust`, of
///   length `length`, comes too close to; `nullopt` when it clears every obstacle (an empty span
///   included). Arm parts are never reported.
/// \pre `exhaust` unit; `length >= 0`.
/// \detail Samples `a_k = min(10 k, length)` for `k = 0, 1, ...` up to and including `length`
///   (so `length == 0` samples only the outlet, `a_0 = 0`), points `p_k = center + exhaust *
///   (k_pod_outlet_depth_share * r + a_k)` (`r = radius`), and for every sample the exhaust radius
///   `f_k = k_pod_outlet_radius_share * r` (a column of the exhaust's width over the whole
///   `length`, not the drawn cone of `thrusterFlameRadiusMm`); part `j` is too close iff
///   `bodyPartOutsideMm(parts[j], p_k) < f_k + k_thruster_clearance_margin_mm` for some `k`
///   (equality clears). The implementation only evaluates the samples inside each part's bounding
///   box grown by the exhaust radius and the margin, which cannot change the result: the result is
///   as if every sample were tested. Pure, deterministic.
/// \todo ISSUE 26-10-01-15 Thruster pods/flames pass through arms and guns
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length);

/// \brief `!flameObstaclePart(suitBody(suit), c, r, exhaust, length).has_value()` for pod
///   `index` of `suitThrusters(suit)` (centre `c`, radius `r`), at rest: the flame clears the
///   drawn body (arm parts excluded, `isThrusterObstacle`) and the pack. Other orbs are not
///   obstacles here. \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit;
///   `length >= 0`.
/// \todo ISSUE 26-10-01-16 Thruster aim slew, raised mains, test gaps
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief Whether the exhaust of pod `index` of `suitThrusters(suit)` at rest along `exhaust`, of
///   length `length`, clears the pack body (`packBodyOutsideMm`, animation/pack_shell.hpp): true
///   iff every sample `p_k` of `flameObstaclePart`'s rule (the same `a_k`, `p_k = c + exhaust *
///   (k_pod_outlet_depth_share r + a_k)` with `c` the pod's centre and `r` its radius, `f_k =
///   k_pod_outlet_radius_share r`) has `packBodyOutsideMm(suit, p_k) >= f_k +
///   k_thruster_clearance_margin_mm` (equality clears). True for every allowed jet direction of
///   every chest orb (`thrusterJetDirection(k, side)` with bit `k` clear in
///   `thrusterForbiddenMask(suit, role)`; the pack body is cut clear of them), at any length.
///   The implementation skips samples outside `packShellBounds(suit)` grown by `f_k +
///   k_thruster_clearance_margin_mm`, which cannot change the result: the result is as if every
///   sample were tested. Pure, deterministic.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
[[nodiscard]] bool exhaustClearsPack(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief What blocks a required exhaust: a body part, another orb, or a stowed gun's solid
///   (`k_stow`, reported by `suitThrusterStowViolations`, thruster_layout_check.hpp).
enum class FieldObstacleKind : U8 { k_body_part, k_orb, k_stow };

/// \brief Pod `pod`'s exhaust along allowed jet direction `direction` meets `obstacle` (a part
///   index, an orb index or a stow solid index, by `kind`).
struct FieldViolation {
    std::size_t pod;
    std::size_t direction;
    FieldObstacleKind kind;
    std::size_t obstacle;
    constexpr bool operator==(FieldViolation const&) const = default;
};

/// \brief The direction a cell's table bit is evaluated along: the normalised jet direction
///   `g = (out, forward, up)` of `k_jet_directions` read as `(x, y, z)` that lies in the closure
///   of `cell`, if one does (at most one does), else `thrusterClearanceCellCenter(cell)`. Unit.
/// \pre `cell < k_thruster_clearance_cells`.
/// \detail `g` lies in the closure of cell `(f, i, j)` (face `f = 2 m + s`) iff its component on
///   axis `m` has the face's sign and the largest magnitude, ties included, and its other two
///   components divided by it lie in the closed intervals `[-1 + 2 i / N, -1 + 2 (i + 1) / N]`
///   and likewise for `j`. So a jet direction on a face edge or corner (a major-axis tie, 20 of
///   the 26) is the representative of every cell it touches: of its own cell
///   (`thrusterClearanceCell(g)`, ties to the earlier axis) and of the tied cells on the
///   neighbouring faces. A direction a few degrees off `g` that a non-identity bone frame sends
///   into a neighbouring face's cell therefore still reads `g`'s exact clearance.
[[nodiscard]] Vec3<double> thrusterClearanceCellRepresentative(std::size_t cell);

/// \brief The table of `suit`: `pods = suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff
///   `exhaustClearsBody(suit, i, thrusterClearanceCellRepresentative(c), length)` and
///   `exhaustClearsPack(suit, i, thrusterClearanceCellRepresentative(c), length)`; entries at or
///   past `pods` have no bit set. So the table is the span overload's on `suitBody(suit)` and
///   `suitThrusters(suit)` with the pack body as one more obstacle: every bit set here is set
///   there, and for every orb every cell whose representative is one of the orb's allowed jet
///   directions (`thrusterJetDirection(k, side)` with bit `k` clear in
///   `thrusterForbiddenMask(suit, role)`) has the span overload's bit exactly (by construction for
///   the chest orbs, whose allowed jets the pack body is cut clear of; the foot orbs' allowed jets
///   miss the pack body on every suit); only cells between jet directions can lose a bit to the
///   pack. Every cell whose closure contains a jet direction
///   (each tied edge and corner cell included, `thrusterClearanceCellRepresentative`) holds that
///   jet direction's exact clearance: a lookup `thrusterClearanceCell(b)` of any `b` in such a
///   cell, e.g. a jet direction expressed in a leaning bone's axes with rounding on a face
///   boundary, reads the jet direction's bit.
/// \pre `suit` valid; `length >= 0`.
/// \detail Mirror symmetry: for a mirror pair (entries `2q`, `2q + 1`), bit `c` of `clear[2q]`
///   equals bit `c'` of `clear[2q + 1]` with `c' = thrusterClearanceCell` of cell `c`'s
///   representative with `x` negated. Built once per suit at start-up (the 3D backend);
///   deterministic.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);

/// \brief As `buildThrusterClearance(suit, length)` for arbitrary orbs (a
///   candidate layout on a candidate body): `pods = pods.size()`; bit `c` of `clear[i]` set iff
///   `!flameObstaclePart(parts, pods[i].center, pods[i].radius,
///   thrusterClearanceCellRepresentative(c), length)` (centres in mm, the frame of `parts`);
///   entries at or past `pods.size()` have no bit set. The suit overload adds the pack body as
///   an obstacle (see there). Each pod's bits depend only on its
///   own centre and radius, so moving one pod changes only that pod's bits. Pure, deterministic.
/// \pre every radius > 0; `length >= 0`; `pods.size() <= k_max_thrusters`.
[[nodiscard]] ThrusterClearance buildThrusterClearance(std::span<BodyPart const> parts,
                                                       std::span<ThrusterGeometry const> pods,
                                                       MilliMeterF64 length);

/// \brief The fewest orbs that must fire along the exact wanted exhaust before the fallback
///   split is skipped (none or a single thruster firing is no solution).
inline constexpr std::size_t k_thruster_min_firing = 2;

/// \brief A heading-frame component of the wanted exhaust takes part in the fallback split when
///   its magnitude is at least this (engineering: about 14.5 degrees).
inline constexpr double k_thruster_split_min_share = 0.25;

/// \brief The unit direction of jet direction `k` for an orb on `side`, in its bone's axes
///   `(x, y, z) = (right, forward, up)`: `normalized(σ out, forward, up)` of
///   `k_jet_directions[k]`, `σ = +1` for `k_right`, `-1` for `k_left`. \pre `k < 26`.
[[nodiscard]] Vec3<double> thrusterJetDirection(std::size_t k, ThrusterSide side);

/// \brief Whether exhaust `d` (bone axes, non-zero, any length) is forbidden for an orb of `role`
///   on `side` of `suit`: true iff the angle between `normalized(d)` and
///   `thrusterJetDirection(k, side)` is strictly below `k_thruster_forbidden_cone` for some bit `k`
///   of `thrusterForbiddenMask(suit, role)`. Mirror rule: `k_left` with `d` equals `k_right` with
///   `d`'s x negated. Scale-invariant.
/// \pre `d != 0`; `suit` valid; `role` one of `thrusterRoles(suit)`.
[[nodiscard]] bool thrusterForbidden(suit::SuitType suit, ThrusterRole role, ThrusterSide side,
                                     Vec3<double> const& d);

/// \brief Whether an orb's flame clears another orb: true iff the distance from `orb_center` to
///   the segment from `center + axis * (k_pod_outlet_depth_share * r)` to `center + axis *
///   (k_pod_outlet_depth_share * r + length)` (`r = radius`) is at least `orb_radius +
///   k_pod_outlet_radius_share * r + k_thruster_clearance_margin_mm` (the full outlet width
///   along the whole flame). Equality clears. Pure. \pre `axis` unit; `length >= 0`.
[[nodiscard]] bool flameClearsOrb(Vec3<double> const& center, MilliMeterI32 radius,
                                  Vec3<double> const& axis, MilliMeterF64 length,
                                  Vec3<double> const& orb_center, MilliMeterI32 orb_radius);

/// \brief One orb as posed: centre (world, mm) and its carrying bone's axes (world).
struct ThrusterPodInput {
    Vec3<double> center_mm;
    Vec3<double> right;
    Vec3<double> forward;
    Vec3<double> up;
};

/// \brief One orb's decision: the unit world axis its cut-out faces, and whether it fires.
struct ThrusterFire {
    Vec3<double> axis;
    bool firing = false;
};

/// \brief Whether orb `index` may fire along world direction `v`: `!thrusterForbidden(suit, role,
///   side, b)`, `clearance.clear[index].test(thrusterClearanceCell(b))` with `b = (dot(right, v),
///   dot(forward, v), dot(up, v))` of `pods[index]`, and `flameClearsOrb(pods[index].center_mm,
///   r, v, length, pods[j].center_mm, r_j)` for every `j != index` (role, side, radii from
///   `suitThrusters(suit)`). \pre as `thrusterFiring`; `index < pods.size()`; `v` unit.
[[nodiscard]] bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
                                     std::span<ThrusterPodInput const> pods, std::size_t index,
                                     Vec3<double> const& v, MilliMeterF64 length);

/// \brief Every orb's axis and firing for the wanted world exhaust `exhaust`.
/// \pre `suit` valid; `clearance` is `buildThrusterClearance(suit, length)`; `pods.size() ==
///   suitThrusters(suit).size()`; each pod's axes orthonormal; `heading_forward` unit with zero z;
///   `exhaust` unit; `length >= 0`. Entries at or past `pods.size()` are value-initialised.
/// \detail With `ok_i(v) = thrusterPodAllows(suit, clearance, pods, i, v, length)`:
///   1. `!lit`: every orb `{F_i(k_thruster_idle_axis), false}` (`F_i(a) = a.x right_i + a.y
///      forward_i + a.z up_i`).
///   2. `E = {i : ok_i(exhaust)}`; `|E| >= k_thruster_min_firing`: `i ∈ E` `{exhaust, true}`,
///      every other `{exhaust, false}` (dark orbs follow).
///   3. Otherwise: `h_r = (heading_forward.y, -heading_forward.x, 0)`, `h_f = heading_forward`,
///      `h_u = (0, 0, 1)`, `c_a = dot(exhaust, h_a)`; members `m_a = sign(c_a) h_a` for every `a`
///      with `|c_a| >= k_thruster_split_min_share`; `cov(m) = |{j : ok_j(m)}|`. Orb `i ∈ E`:
///      `{exhaust, true}`. Other orb `i`: candidates `{m_a : ok_i(m_a)}`; none: `{exhaust,
///      false}`; else `{m*, true}` with `m*` the candidate of least `cov`, then largest `|c_a|`,
///      then first of right, forward, up.
///   Every firing orb's axis is `exhaust` or one member. Lit, every orb is dark exactly when no
///   orb allows `exhaust` and no orb allows any member (a unit `exhaust` always has at least one
///   member: three components below `k_thruster_split_min_share` cannot square-sum to 1). With
///   exactly one orb allowing `exhaust`, that orb fires. Nothing here guarantees a firing orb;
///   whether every exhaust finds one on a suit is the layout's property (measured, asserted by
///   the thruster layout check). Pure, deterministic.
/// \todo ISSUE 26-10-10-03 Thruster layout: heavy backpedal, shoulder stalk
/// length, lean shots
[[nodiscard]] std::array<ThrusterFire, k_max_thrusters> thrusterFiring(
    suit::SuitType suit, ThrusterClearance const& clearance, std::span<ThrusterPodInput const> pods,
    Vec3<double> const& heading_forward, Vec3<double> const& exhaust, bool lit,
    MilliMeterF64 length);

/// \brief Every strict-field failure of `pods` over `parts` at rest: for every pod
///   `i` and every jet direction `k` whose bit is clear in `thrusterForbiddenMask(suit, role_i)`,
///   with
///   `d = thrusterJetDirection(k, side_i)`: `{i, k, k_body_part, j}` for `j =
///   flameObstaclePart(parts, c_i, r_i, d, length)` when it has a value, and `{i, k, k_orb, j}`
///   for every `j != i` with `!flameClearsOrb(c_i, r_i, d, length, c_j, r_j)` (`c` the pod's
///   centre in mm, `r` its radius). Sorted by `(pod, direction, kind, obstacle)`. Empty means
///   every orb can fire along every jet direction its role allows. Pure, deterministic.
/// \pre `length >= 0`; every pod's `radius > 0`; every pod's role is one of `thrusterRoles(suit)`.
[[nodiscard]] std::vector<FieldViolation> thrusterFieldViolations(
    suit::SuitType suit, std::span<BodyPart const> parts, std::span<ThrusterGeometry const> pods,
    MilliMeterF64 length);

/// \brief `thrusterFieldViolations(suit, suitBody(suit), suitThrusters(suit), length)`. Empty on
///   every suit at `k_thruster_flame_length` (the layout's strict field). \pre suit valid;
///   `length >= 0`.
[[nodiscard]] std::vector<FieldViolation> suitThrusterFieldViolations(suit::SuitType suit,
                                                                      MilliMeterF64 length);

}  // namespace unbound
