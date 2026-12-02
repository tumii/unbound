/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

// Where each thruster of a suit grows from the drawn body: built once per suit on the rest body.
namespace unbound::render {

/// \brief How far under the drawn surface a root sits (mm), so a muscle or plate never leaves a gap
///   (engineering).
inline constexpr double k_root_sink_mm = 10.0;

/// \brief How far below the spine ridge's top corner (`spineShoulderArm(suit).corner`, mm) a
///   shoulder root's walk starts, so the shoulder trunk and its CORE lead-in clear the arm pads
///   (measured).
inline constexpr double k_shoulder_root_drop_mm = 20.0;

/// \brief The `|right|` (mm) of an inner main root: two trunks of `k_thruster_stalk_radius_mm`
///   (render/thruster_stalk.hpp) side by side across the mirror plane with a 4 mm gap
///   (engineering).
inline constexpr double k_root_inner_x_mm = 27.0;
/// \brief How far (mm) the two rows of a side with a `k_main_rear` pod sit in front of and
///   behind the fall's middle (engineering).
inline constexpr double k_root_row_offset_mm = 24.0;
/// \brief The longest arrival handle (mm) of a main or waist trunk's curve (`thrusterStalk`'s
///   `arrival_reach_max_mm`): short enough that every main trunk stays out of the small stows
///   (measured: the waist needs it to clear the small stows). The short cap; see
///   `k_root_arrival_reach_long_mm`.
/// \todo ISSUE 26-11-16-01 Main thruster roots: closer spacing and a smooth trunk-to-thruster
/// transition
inline constexpr double k_root_arrival_reach_mm = 35.0;
/// \brief The longest arrival handle (mm) of a main trunk whose exhaust axis points backward, per
///   suit (light, medium, heavy): `thrusterArrivalReachMm` lengthens `k_root_arrival_reach_mm`
///   toward it as the axis turns backward, so the heavy's trunks curve gently at rest while a
///   trunk pointing down or forward keeps the short handle that keeps it out of the stows
///   (measured; the light and the medium keep the short handle everywhere).
inline constexpr std::array<double, 3> k_root_arrival_reach_long_mm{35.0, 35.0, 60.0};
/// \brief How far below the higher of their two roots (mm) two ridge trunks of one side may merge:
///   above that height they sink into each other as one base, below it
///   `k_root_pair_overlap_max_mm` bounds them (engineering).
inline constexpr double k_root_merge_drop_mm = 40.0;
/// \brief How far any two ridge trunks of one side may sink into each other at rest below their
///   merge height (mm) (engineering).
inline constexpr double k_root_pair_overlap_max_mm = 6.0;
/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface or inside the spine ridge, the unit direction it leaves along
///   as components `(right, forward, up)` of the bone's axes (at rest a bone's axes are the body
///   axes, so `tangent` is also the direction's components in the body frame), and the longest
///   arrival handle of its trunk's curve (mm; `+inf` but on a main or waist pod), and the same cap
///   for a backward-pointing exhaust.
struct ThrusterRoot {
    Bone bone = Bone::k_pelvis;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
    double arrival_reach_mm = std::numeric_limits<double>::infinity();
    /// The arrival handle's cap (mm) for a backward-pointing exhaust: `+inf` but on a main or
    /// waist pod; equal to `arrival_reach_mm` but on the heavy's mains.
    double arrival_reach_long_mm = std::numeric_limits<double>::infinity();
};

/// \brief The arrival cap (mm) of `root`'s trunk toward exhaust `axis` (the root bone's
///   `(right, forward, up)` components, any non-zero length): `arrival_reach_mm` when
///   `arrival_reach_long_mm` is not finite or equals it; otherwise `arrival_reach_mm + (long -
///   arrival_reach_mm) s` with `s = clamp(-sqrt(2) axis.y / |axis|, 0, 1)`. So the long cap from a
///   forward component of `-sqrt(2)/2 |axis|` backward (the rest axis `k_thruster_idle_axis`
///   included), the short cap at a forward component of 0 or more (straight down, level, forward),
///   linear in between. Continuous and scale-invariant in `axis`. Pure.
/// \pre `axis` non-zero.
[[nodiscard]] inline double thrusterArrivalReachMm(ThrusterRoot const& root,
                                                   Vec3<double> const& axis) {
    if (!std::isfinite(root.arrival_reach_long_mm) ||
        root.arrival_reach_long_mm == root.arrival_reach_mm) {
        return root.arrival_reach_mm;
    }
    double const length = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    double const s = std::clamp(-std::numbers::sqrt2 * axis.y / length, 0.0, 1.0);
    return root.arrival_reach_mm + (root.arrival_reach_long_mm - root.arrival_reach_mm) * s;
}

using unbound::isMainThruster;

/// \brief Whether `role` roots beside the ridge: a main thruster or `k_waist`.
[[nodiscard]] constexpr bool isRidgeThruster(ThrusterRole role) {
    return isMainThruster(role) || role == ThrusterRole::k_waist;
}

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit, whatever the faction. `c` the pod's signed centre (a
///   left twin's `c.right` is negative), `F = suitGeometry(suit).stow_floor_up`, `B =
///   spineRidgeBottomMm(suit)`, `ρ(u) = spineRidgeRearMm(suit, u, 0)`, `W =
///   k_spine_foot_half_width_mm[suit]` (render/pack_ridge.hpp), `nozzle = c +
///   k_pod_outlet_depth_share radius k_thruster_idle_axis`. Rules:
///   - main pods (`isMainThruster(role)`): `bone == k_chest`, `arrival_reach_mm ==
///     k_root_arrival_reach_mm`, `arrival_reach_long_mm == k_root_arrival_reach_long_mm[suit]`.
///     Built on the right, mirrored to the pod's side. Rows: a side with
///     a `k_main_rear` pod has a rear row (`k_main_rear`, `k_main_upper`) and a front row (the
///     others), every other side one row; `f_mid = (ρ(F) + ρ(B)) / 2`, `f_row = f_mid` on a
///     one-row side, `f_mid + k_root_row_offset_mm` on a front row, `f_mid -
///     k_root_row_offset_mm` on a rear row. `u_row` the height in `[B, F]` with `ρ(u_row) = f_row`
///     (60 bisections from `[B, F]`, the midpoint of the last interval; `ρ` is monotone there). `n
///     = unit(0, -1, ρ(u_row + 0.5) - ρ(u_row - 0.5))`, the fall's outward normal. Inner slot
///     (`k_main_lower`, `k_main_rear`): `s = (k_root_inner_x_mm, f_row, u_row)`, `ν = n`; corner
///     slot (`k_main_upper`, `k_main_lower_outer`): `s = (W, f_row, u_row)`, `ν = unit((1, 0, 0) +
///     n)`. `point = round(s - k_root_sink_mm ν)` (whole mm). `tangent = ν` on a corner slot (45°
///     to the side: `|tangent.right| = cos 45°`, `tangent.up < 0`); on an inner slot `unit(ν + w)`
///     with `w = unit(nozzle - point)` when `ν · w >= 0`, else `ν`. Consequences: every main root
///     lies inside the spine ridge (`spineRidgeOutsideMm(suit, point, 0) < 0`) and `B < point.up <
///     F`; an inner root has `|point.right| == k_root_inner_x_mm`; a corner root's `|point.right|`
///     is within 0.5 of `W - k_root_sink_mm / sqrt 2`; on a two-row side each rear-row root lies
///     behind and above the front-row root of its slot;
///   - the waist (`k_waist`, the heavy): `bone == k_chest`, `arrival_reach_mm ==
///     k_root_arrival_reach_mm`, `arrival_reach_long_mm == arrival_reach_mm`. Built on the
///     right, mirrored to the pod's side. With `u_w` midway
///     between the highest box corner of every solid of the `k_small`-carrier entries of
///     `armLayoutStowsAt(suit, F)` (animation/arm_layout.hpp) and the lowest box corner of every
///     solid of the other entries, `f_w = c.forward + k_thruster_stalk_radius_mm`
///     (render/thruster_stalk.hpp), `X` the first point `(x, f_w, u_w)`, `x = |c.right|,
///     |c.right| - 0.25, …` mm, with `spineRidgeOutsideMm(suit, X, 0) < 0`: `point = round(X -
///     k_root_sink_mm (1, 0, 0))` (whole mm), `tangent = (1, 0, 0)` (straight out to its side).
///     So the root lies inside the ridge's flank between the two stow rows, one trunk radius in
///     front of the orb's centre;
///   - `k_shoulder`: `bone == k_chest`, `arrival_reach_mm` and
///     `arrival_reach_long_mm` `+inf`. Built on the right, mirrored
///     to the pod's side. With `A = spineShoulderArm(suit)` (render/pack_ridge.hpp), the walk's
///     start `S = A.corner - (0, 0, k_shoulder_root_drop_mm)` and `a = unit(c - S)` (right twin):
///     `point = round(X - k_root_sink_mm a)` (whole mm), `X` the first point `S + s a`, `s = 0,
///     0.25, 0.5, …` mm, with `spineRidgeOutsideMm(suit, X, 0) >= 0`; `tangent = a`. `S` lies
///     inside the spine ridge (`spineRidgeOutsideMm(suit, S, 0) < 0`) on every shipped suit. So
///     the trunk leaves the ridge a little below its top corner (by the arm's tip on the light
///     and medium, under the anvil's rear corner on the heavy) straight toward its orb;
///   - heel pods (`isHeelThruster(role)`): `bone = thrusterBone(pod)` (the pod's foot),
///     `point` the core foot box's centre on the pod's side `(σ hip_half_width, foot_forward,
///     inflation + foot_half.up)` from the suit row's `body_proportions`, `tangent = unit(c -
///     point)`. No trunk is drawn for a heel pod; the trunk clauses below hold for every other
///     pod;
///   - every pod but a main or the waist has `arrival_reach_mm == arrival_reach_long_mm == +inf`;
///   - left and right twins mirror exactly in `right` (`point`, `tangent`);
///   The trunk of a pod is `sampleTube` over `{thrusterStalk(point, tangent, c, e, depth, r,
///   thrusterArrivalReachMm(root, e)).curve}` (render/thruster_stalk.hpp),
///   `k_thruster_stalk_samples` pieces, radius `k_thruster_stalk_radius_mm`. At rest, for every pod
///   but a heel pod, for `k_thruster_idle_axis` with the trunk to `c`, and for every jet `k`
///   allowed by `thrusterForbiddenMask`, with `e = thrusterJetDirection(k, side)` and the trunk
///   drawn to the slid centre `c' = c + thrusterJetSlideMm(suit, role, side, k)`
///   (modelling/suit/thruster_slide.hpp; `c' = c` where the slide is zero), in place of `c`:
///   - every sample past the first stays ahead of the root, `(p - point) · tangent > 0`;
///   - no sample lies deeper inside `suitBody(suit)`, the `k_backpack` landmark included, than its
///     radius plus `k_root_sink_mm`; on a ridge pod's trunk nor deeper inside the seat form;
///   - every root lies inside the spine ridge (`spineRidgeOutsideMm`), and every sample from
///     index 3 on lies outside it (every main, shoulder and the waist);
///   - every sample's centre has `helmetSweepOutsideMm(suit, ·) >= k_thruster_stalk_radius_mm`
///     (render/neck_form.hpp);
///   - every sample's surface clears every arm socket's pad cone and root ball (`armSockets`, the
///     pad profile of `buildArmPadMesh`, render/mount_mesh.hpp, and the ball of
///     `joint_radius_mm` about `root`); on a shoulder pod, at `k_thruster_idle_axis` to `c`, the
///     same holds for every sample of CORE's drawn path `sampleTube({thrusterLeadIn(point,
///     tangent, -tangent), T.curve}, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
///     k_thruster_stalk_radius_mm)` (render/thruster_stalk.hpp; `T` the trunk's
///     `thrusterStalk`), its lead-in included;
///   - on a ridge pod's or a shoulder's trunk every sample's surface clears every resting tube
///     arm (`tubeArm`, segment `base`–`rest_end`, radius `radius`);
///   - on a ridge pod's or a shoulder's trunk no sample's surface (centre less radius) lies inside
///     a stow solid of `armLayoutStowsAt(suit, F)` (animation/arm_layout.hpp), small or medium
///     slot, except a shoulder trunk's first sample (the root, arc 0), whose surface may lie up
///     to 1 mm inside one (as found: 0.65 mm, the medium's medium-slot stows);
///   - on a main pod's trunk every sample's centre lies at least `k_thruster_stalk_radius_mm` plus
///     the other pod's radius from every other pod's slid centre `c_j + thrusterSlideMm(suit,
///     role_j, side_j, e)` (`c_j` at `k_thruster_idle_axis`) (no trunk through another orb),
///     except the heavy's `k_main_rear` trunk along jet `(1, -1, 1)`, whose samples may come up to
///     2 mm closer to the same side's `k_main_lower` centre (as found: 1.48 mm);
///   - two ridge trunks of one side at `k_thruster_idle_axis`, with `u` the higher of their two
///     `point.up` less `k_root_merge_drop_mm`: every two samples, one of each, whose centres both
///     lie at or below `u` overlap by at most `k_root_pair_overlap_max_mm` (sample surfaces);
///     samples above `u` may merge;
///   - every main trunk at `k_thruster_idle_axis` has a least radius of curvature of at least
///     `k_thruster_stalk_radius_mm` (as found: the heavy's `k_main_upper` 1.06 of it).
///   The stilt of every pod but a heel pod (MERC's drawing, `addThrusters` with `k_orb`) is the
///   frustum from
///   `point` to `c`, radius `k_thruster_stilt_root_radius_mm` at `point` falling linearly to
///   `k_thruster_stilt_tip_radius_mm` at `c` (render/thruster_stalk.hpp); with `S(s) = point + s (c
///   - point)`, `q(s)` its radius and `v(s) = packRidgeOutsideMm(suit, S(s))`
///   (render/pack_ridge.hpp), at rest on every suit: the same holds for the stilt to every
///   allowed jet's slid centre `c'` in place of `c` (`S(s) = point + s (c' - point)`), with the
///   other orbs at their slid centres for that jet's `e`;
///   - `point` lies inside the drawn pack: `v(0) < 0`;
///   - the stilt leaves it: some `s_e` has `v(s_e) >= q(s_e)`, `s_e <= 1/2` on a main or
///     shoulder pod and `s_e <= 3/4` on the waist (as found: 43/64), and for
///     every `s >= s_e` the axis stays outside, `v(s) >= 0` (the surface may touch the pack's
///     underside again: as found, by up to 2 mm on the heavy's `k_main_upper`);
///   - its surface clears every solid of every `k_small`-carrier stow of `armLayoutStowsAt(suit,
///     F)`: box distance of `S(s)` at least `q(s)`;
///   - its surface clears every other pod's orb: `|S(s) - c_j| >= R_j + q(s)`;
///   - its surface clears the helmet's sweep: `helmetSweepOutsideMm(suit, S(s)) >= q(s)`.
///   The rest pose only; trunks on a posed body are not covered. The shoulder and waist walks
///   are unbounded: they end on every shipped suit (the shoulder's start `S` lies inside the ridge
///   and its orb's centre outside; the waist's line starts outside at the orb and meets the
///   ridge's flank); a suit where they do not is a programming error and the first call does not
///   return. Thread safe, deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

}  // namespace unbound::render
