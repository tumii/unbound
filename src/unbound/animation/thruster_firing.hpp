/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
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
#include "unbound/modelling/suit/thruster_placement.hpp"

// The rest-pose check that a thruster orb's flame stays out of the suit and out of the mesh-mode
// pack body (animation/pack_shell.hpp; the shared exhaust geometry is
// animation/thruster_exhaust.hpp), the per-orb table of clear exhaust directions built from
// it, and the firing rule (`thrusterFiring`: which orbs fire along the wanted exhaust, the dark
// ones following it, a split fallback) over the thruster table in
// //unbound/modelling:suit (`suitThrusters`). Pure; never read by the
// simulation.
namespace unbound {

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

/// \brief `!flameObstaclePart(suitBody(suit), c', r, exhaust, length, role).has_value()` for pod
///   `index` of `suitThrusters(suit)` (centre `c`, radius `r`, role `role`, side `side`), at rest:
///   the exhaust of pod `index` from its slid centre `c' = c + thrusterSlideMm(suit, role, side,
///   exhaust)` (modelling/suit/thruster_slide.hpp; the chest bone's axes are the body frame at
///   rest) clears the drawn body (arm parts excluded, the boots for a heel orb, the legs for a
///   main's forward-and-down exhaust: the role overload of `flameObstaclePart`). The pack is
///   `exhaustClearsPack`'s. Other orbs are not obstacles here. On every shipped suit the right main
///   pods (roles `k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`) clear the
///   body along straight down and along straight down tilted forward (`+y`) by 2 and by 4 degrees,
///   for a 3000 mm flame.
///   \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit;
///   `length >= 0`.
/// \todo ISSUE 26-10-01-16 Raised mains, test gaps
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief Whether the exhaust of pod `index` of `suitThrusters(suit)` at rest along `exhaust`, of
///   length `length`, clears the pack body (`packBodyOutsideMm`, animation/pack_shell.hpp): true
///   iff every sample `p_k` of `flameObstaclePart`'s rule from the slid centre `c' = c +
///   thrusterSlideMm(suit, role, side, exhaust)` (the same `a_k`, `p_k = c' + exhaust *
///   (k_pod_outlet_depth_share r + a_k)` with `c`, `r`, `role`, `side` the pod's centre, radius,
///   role and side, `f_k = k_pod_outlet_radius_share r`) has `packBodyOutsideMm(suit, p_k) >= f_k
///   + k_thruster_clearance_margin_mm` (equality clears). True for every allowed jet direction of
///   every chest orb (`thrusterJetDirection(k, side)` with bit `k` clear in
///   `thrusterForbiddenMask(suit, role)`; the pack body is cut clear of them from the slid
///   centres), at any length.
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

/// \brief The table of `suit`: `pods = suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff
///   the column of pod `i` along `e_c = thrusterClearanceCellRepresentative(c)` from `c_i +
///   thrusterSlideMm(suit, role_i, side_i, e_c)` clears the body (`flameObstaclePart`'s role
///   overload over `suitBody(suit)`) and the pack body (as `exhaustClearsPack`); that is,
///   `exhaustClearsBody(suit, i, e_c, length)` and `exhaustClearsPack(suit, i, e_c, length)`;
///   entries at or past `pods` have no bit set. For every cell whose slide is zero the table is
///   the span overload's on `suitBody(suit)` and `suitThrusters(suit)` with the pack body as one
///   more obstacle: every such bit set here is set there; at every `length >=
///   k_thruster_flame_length`, for every orb every such cell open for its role
///   (`thrusterCellOpen(suit, role, side, c)`, animation/thruster_exhaust.hpp; so every cell
///   whose representative `thrusterForbidden` lets through) has the span overload's bit exactly:
///   the pack body is cut clear along each such representative the body leaves clear
///   (`packBodyOutsideMm`), and so are the allowed jet directions of every chest orb at any
///   length. Only cells closed to the orb (every sample direction of `thrusterCellOpen` inside a
///   forbidden cone) can lose a bit to the pack.
///   Every cell whose closure contains a jet direction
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

/// \brief The table of `suit` with the legs at tuck step `tuck_step`.
/// \pre `suit` valid; `tuck_step < k_thruster_tuck_steps`; `length >= 0`.
/// \detail As `buildThrusterClearance(suit, length)` with `thrusterTuckedBody(suit, tuck_step *
///   k_thruster_tuck_step)`'s parts and pods in place of `suitBody(suit)` and
///   `suitThrusters(suit)`: per pod `i` of the tucked pods and cell `c`, the body test (the role
///   overload of `flameObstaclePart` over the tucked parts) and the pack test
///   (`exhaustClearsPack`'s rule) both from the tucked centre plus `thrusterSlideMm(suit, role_i,
///   side_i, e_c)`. The pack body does not move with the legs and is carved for every cell a chest
///   orb's flame clears at rest or at some step. `tuck_step == 0` equals
///   `buildThrusterClearance(suit, length)` bit for bit. At every step, for every main pod
///   (`k_main_lower`, `k_main_lower_outer`, `k_main_upper`, `k_main_rear`), the cell of the
///   straight-down direction in the pod's axes `(0, 0, -1)` is clear (its slide is zero). Nothing
///   else is promised across steps: which other cells a step clears or blocks depends on the tucked
///   legs.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, std::size_t tuck_step,
                                                       MilliMeterF64 length);

/// \brief The rest exhaust columns of `suit`: with `T =
///   buildThrusterClearance(suit, k_thruster_flame_length)`, per orb `i` of `suitThrusters(suit)`
///   in order, one ray per allowed jet direction (`thrusterJetDirection(k, side_i)`, bit `k` clear
///   in `thrusterForbiddenMask(suit, role_i)`), in `k` order, then one per cell `c` in index order
///   with `thrusterCellOpen(suit, role_i, side_i, c)` and bit `c` of `T.clear[i]` set, along `e =
///   thrusterClearanceCellRepresentative(c)`, skipping an `e` equal to one of the orb's jets or to
///   an earlier cell's `e`. For direction `d`: `origin = c_i + thrusterSlideMm(suit, role_i,
///   side_i, d) + d k_pod_outlet_depth_share R_i` (`c_i`, `R_i` the orb's centre and radius, body
///   frame, mm; the slide is `thrusterSlideMm`'s rule, modelling/suit/thruster_slide.hpp: zero for
///   a role without slide rows, otherwise the interpolation of the jet slides, so it can be
///   non-zero on any direction next to a slid jet), `direction = d`, `length =
///   k_thruster_flame_length`, `radius_mm = k_pod_outlet_radius_share R_i +
///   k_thruster_exhaust_margin + k_pack_carve_extra_mm`, `pod = i`. A mirror pair's rays are
///   mirrored (`right` negated) in the same order: the second orb of each pair (entry `2q + 1`)
///   gets the first's rays mirrored, which are the set the rule above gives it, in the first's
///   order (the table, `thrusterCellOpen`, the jets and the slides are mirror-symmetric). A cell's
///   representative may lie inside a forbidden cone (`thrusterForbidden`) while the cell is open;
///   its ray is kept, so the column covers the cell's allowed directions next to it. Deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ExhaustRay> suitExhaustRays(suit::SuitType suit);

/// \brief As `buildThrusterClearance(suit, length)` for arbitrary orbs (a
///   candidate layout on a candidate body): `pods = pods.size()`; bit `c` of `clear[i]` set iff
///   `!flameObstaclePart(parts, pods[i].center, pods[i].radius,
///   thrusterClearanceCellRepresentative(c), length, pods[i].role)` (centres in mm, the frame of
///   `parts`; through the role overload a heel orb's column passes the `k_foot` parts and a main's
///   forward-and-down column passes the leg parts);
///   entries at or past `pods.size()` have no bit set; no slide (every column starts at the rest
///   centre). The suit overload slides the mains' centres and adds the pack body as an obstacle
///   (see there). Each pod's bits depend only on its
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
///   dot(forward, v), dot(up, v))` of `pods[index]`, and `flameClearsOrb(center_index +
///   F_index(s_index), r, v, length, center_j + F_j(s_j), r_j)` for every `j != index` with
///   `isThrusterOrbObstacle(role_index, role_j, b)` (thruster_exhaust.hpp; a heel orb does not
///   block a main's forward-and-down exhaust), where
///   `center_j = pods[j].center_mm`, `s_j = thrusterSlideMm(suit, role_j, side_j, b_j)`, `b_j` the
///   components of `v` in pod `j`'s axes and `F_j(x) = x.x right_j + x.y forward_j + x.z up_j`
///   maps bone components back to world: every orb stands where the wanted exhaust `v` slides it
///   (role, side, radii from `suitThrusters(suit)`). \pre as `thrusterFiring`; `index <
///   pods.size()`; `v` unit.
/// \detail Measured residual (not a contract violation): within 45 degrees of straight down
///   some exhausts are refused because a main orb of the same cluster sits in the flame,
///   counted over 3240 directions (every 5 degrees of azimuth, every degree of tilt) per twin:
///   medium `k_main_upper` 510, deepest 34.5 mm into `k_main_lower`; heavy `k_main_upper` 225,
///   17.7 mm into `k_main_lower_outer`; heavy `k_main_rear` 56, 24.0 mm into
///   `k_main_lower_outer`. Every other main refuses none for this reason. No slide row of
///   `k_jet_slides` clears them without refusing others; the refused orb stays dark while the
///   cluster's other orbs fire.
/// \todo ISSUE 26-11-25-19 Mains blocked between jets by an orb of their own cluster
[[nodiscard]] bool thrusterPodAllows(suit::SuitType suit, ThrusterClearance const& clearance,
                                     std::span<ThrusterPodInput const> pods, std::size_t index,
                                     Vec3<double> const& v, MilliMeterF64 length);

/// \brief Every orb's axis and firing for the wanted world exhaust `exhaust`.
/// \pre `suit` valid; `clearance` is `buildThrusterClearance(suit, length)` or
///   `buildThrusterClearance(suit, step, length)` for some `step < k_thruster_tuck_steps`;
///   `pods.size() == suitThrusters(suit).size()`; each pod's axes orthonormal; `heading_forward`
///   unit with zero z; `exhaust` unit; `length >= 0`. Entries at or past `pods.size()` are
///   value-initialised.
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
///   with `d = thrusterJetDirection(k, side_i)`, `c'_i = c_i + thrusterJetSlideMm(suit, role_i,
///   side_i, k)` and `c'_j = c_j + thrusterSlideMm(suit, role_j, side_j, d)`: `{i, k,
///   k_body_part, j}` for `j = flameObstaclePart(parts, c'_i, r_i, d, length, role_i)` when it has
///   a value, and `{i, k, k_orb, j}` for every `j != i` with `isThrusterOrbObstacle(role_i, role_j,
///   d)` and
///   `!flameClearsOrb(c'_i, r_i, d, length,
///   c'_j, r_j)` (`c` the pod's centre in mm, `r` its radius; slides from `suit`'s table by role
///   and side, also for candidate pods). Sorted by `(pod, direction, kind, obstacle)`. Empty means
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
