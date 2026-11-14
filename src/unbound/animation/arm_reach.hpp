#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"

// The utility arm reaching for a point, and the flag it reaches for: the reach lead and pull-in
// constants, which flag the arm reaches for or carries, and the pull-in path of a grabbed flag.
// armPose (arm_pose.hpp) poses both flag reaches through flagLeanJoints. Presentation only;
// pure.
namespace unbound {

// ISSUE 26-11-08-03 Two Doxygen briefs in arm_reach.hpp break mid-sentence
/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag
/// (presentation only,
///   the grab radius is unchanged).
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 3000.0 * mm;

/// \brief How far the pulled-in flag's pole clears the suit capsule while it swings around the
///   body (`flagPullInGrip`). Engineering.
inline constexpr MilliMeterF64 k_flag_swing_clearance_mm = 100.0 * mm;

/// \brief The width of the lateral band left of the body's mid-plane over which the pull-in's
///   side blends from right to left (`flagPullInGrip`), so the path is continuous in the
///   puller's position and heading. Engineering.
inline constexpr MilliMeterF64 k_flag_swing_side_blend_mm = 200.0 * mm;

/// \brief How long the arm takes to pull a just-grabbed flag into the carry pose. Engineering:
///   shorter than the 500 ms spin-up (`k_arm_spinup_ns`), so a pull-in always ends before a throw
///   can start.
inline constexpr NanosecondI64 k_flag_pull_in_ns = 300'000'000 * ns;

/// \brief The lowest the utility arm's hand segment points while it reaches for a flag straight
///   ahead of the chest, in degrees above the chest's horizontal (`detail::flagReachJoints`; the
///   floor fades to 0 for a flag to the side). Engineering, sized by a throwaway probe of the
///   head clearance: the smallest tried floor that keeps the reach out of the drawn head and jaw
///   wherever the flag-carry pose is.
inline constexpr double k_flag_reach_hand_floor_deg = 15.0;

/// \brief How far the utility arm's segments 1 and 2 lean from the chest's up toward a flag's
///   bearing at full reach, in degrees, before the head limits the lean (`detail::flagLean`).
///   Engineering, picked by a throwaway probe: the largest tried cap (45, 60) that keeps every
///   approach and pull-in pose of every suit within `armPose`'s flag clearance clause.
inline constexpr double k_flag_reach_lean_cap_deg = 45.0;

/// \brief The gap the flag lean keeps between the utility arm's surface and the drawn helmet
///   (`detail::flagLeanHead`). Developer decision.
inline constexpr MilliMeterF64 k_flag_reach_head_margin_mm = 10.0 * mm;

// unbound::detail rather than a nested pose detail: the helpers keep their `unbound::detail`
// names, which headers outside the animation package already use.
namespace detail {

/// \brief The three-segment utility arm from `root` whose hand reaches for `target` with its
///   first two segments in line: `solveTwoBone(root, target, l1 + l2, l3, hint)` gives `joint[2]`
///   (its joint) and `joint[3]` (its effector); `joint[1]` is the midpoint of `root` and
///   `joint[2]`. `(l1, l2, l3) = lengths`.
/// \pre `lengths[0] == lengths[1]`; `hint` non-zero.
[[nodiscard]] std::array<Vec3<Length>, 4> armReachJoints(Vec3<Length> const& root,
                                                         Vec3<Length> const& target,
                                                         std::array<Length, 3> const& lengths,
                                                         Vec3<double> const& hint);

/// \brief The utility arm from `root` reaching over the head for the flag grip `grip`: segments
///   1 and 2 straight up the chest, `joint[1] = root + chest.up * l1`, `joint[2] = joint[1] +
///   chest.up * l2` (the `k_flag_carry` keyframe's), and the hand segment from the elbow
///   `joint[2]` toward `grip`, raised over the helmet while the grip is ahead and low.
///   `flagLeanJoints` takes its hand direction from it. Pure.
/// \pre `chest` orthonormal; `lengths` positive.
/// \detail With `E = joint[2]`, `(l1, l2, l3) = lengths`, `t = unit(grip - E)`, `ρ = dot(t,
///   chest.up)` and `ℓ = t - chest.up * ρ`, the hand direction `u` is:
///   - `|grip - E| <= 1e-9 mm`: `-chest.forward` (the carry's);
///   - `|ℓ| <= 1e-9` (the grip straight above or below the elbow): `t`;
///   - otherwise, with `h = unit(ℓ)` and the floor `φ = k_flag_reach_hand_floor_deg` (as radians)
///     `* max(0, dot(h, chest.forward))`: `t` when `ρ >= sin φ`, else `h cos φ + chest.up sin φ`;
///   and `joint[3] = E + u * l3`. So in the last case the hand's level direction is always the
///   grip's. A grip at or above the floor is pointed at exactly. Behind or on the chest's side
///   plane (`dot(h, chest.forward) <= 0`) the floor is 0, so a grip below the elbow's horizontal
///   gets a level hand toward it. A grip ahead and below the floor gets a hand at elevation `φ`. At
///   `grip = FK(k_flag_carry)[3]` (the hand of `armForward(root, chest,
///   armKeyframeDirections(k_flag_carry, suit, 1), lengths, 3)`) the result is that pose within
///   1e-6 mm. `u` is continuous in `grip` except across the elbow's vertical line.
/// \todo ISSUE 26-11-14-06 Heavy's flag reach on its left: no lean, claw on the large arm's load
[[nodiscard]] std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root,
                                                          Vec3<Length> const& grip,
                                                          std::array<Length, 3> const& lengths,
                                                          BoneFrame const& chest);

/// \brief An ellipsoid in world space: `centre`, orthonormal `axes`, semi-axes in mm along them.
struct LeanEllipsoid {
    Vec3<Length> centre;
    std::array<Vec3<double>, 3> axes;
    std::array<double, 3> semi_axes_mm;
};

/// \brief The drawn helmet of `state`'s suit on the head bone of `torso`, grown by the utility
///   arm's segment radius plus `k_flag_reach_head_margin_mm`: centre `restPointOn(suit, torso,
///   Bone::k_head, bodyLandmarks(p).head_center)`, axes the posed head bone's `(right, forward,
///   up)`, semi-axes `helmet_half.{right, forward, up} + p.inflation + segment_radius + margin`
///   (mm), `p = suitGeometry(suit).body_proportions`. Grown by 0 instead, it is exactly the drawn
///   `k_head` part of `bodyPartPosesOn(state, torso, BodyLayer::k_drawn)`. Pure.
/// \pre `torso` a pose of `state`'s suit.
[[nodiscard]] LeanEllipsoid flagLeanHead(PlayerState const& state, SkeletonPose const& torso);

/// \brief A closed arc of sweep angles, radians, `lo <= hi`, both in [-pi/2, pi/2].
struct LeanArc {
    double lo;
    double hi;
};

/// \brief The sweep angles `x` in (-pi/2, pi/2) for which the ray from `from` along
///   `cos x * v + sin x * w` meets `e` (closed form). `nullopt` when no such `x` exists. Pure.
/// \pre `v`, `w` unit and orthogonal; `e`'s axes orthonormal, semi-axes positive.
/// \detail With `p0_i = dot(from - e.centre, axes_i) / s_i`, `qv_i = dot(v, axes_i) / s_i`, `qw_i =
///   dot(w, axes_i) / s_i` (`s = semi_axes_mm`, lengths in mm), `A = p0·qv`, `B = p0·qw`, `P =
///   |qv|²`, `Q = qv·qw`, `S = |qw|²`, `γ = |p0|² - 1`:
///   - `γ <= 0` (`from` inside or on `e`): `{-pi/2, pi/2}`;
///   - else `x` is blocked iff `τ = tan x` has `(B² - γS) τ² + 2 (AB - γQ) τ + (A² - γP) > 0`
///     (the line meets `e`) and `A + Bτ < 0` (ahead of `from`). The blocked `τ` form one interval;
///     the result is `{atan(lower end), atan(upper end)}`, an unbounded end giving `∓pi/2`.
///   So for every `x` strictly inside the result the ray meets `e`, and for every `x` outside it
///   the ray misses `e`, up to rounding at the ends.
[[nodiscard]] std::optional<LeanArc> flagLeanBlockedArc(LeanEllipsoid const& e,
                                                        Vec3<Length> const& from,
                                                        Vec3<double> const& v,
                                                        Vec3<double> const& w);

/// \brief How far a lean from 0 toward `want` gets before the blocked `arc` stops it: `want` when
///   `arc` is `nullopt`, `arc->hi <= 0` or `arc->lo >= want`; otherwise `max(0, arc->lo)`. Pure.
/// \pre `want >= 0`.
[[nodiscard]] double flagLeanLimit(double want, std::optional<LeanArc> const& arc);

/// \brief The full flag lean of segments 1 and 2: the side `side` (+1 toward `chest.right`, -1
///   away), the side tilt `sigma` and the forward swing `omega` (radians, `sigma >= 0`).
struct FlagLean {
    double side;
    double sigma;
    double omega;
};

/// \brief The full lean of the utility arm rooted at `root` toward the flag grip `grip`, limited
///   by `head` (`flagLeanHead`). `root_side` is the sign of the arm root's `right` offset (0 for a
///   root on the body's midline). Pure.
/// \pre `chest` orthonormal; `root_side` in {-1, 0, +1}; `head` as `flagLeanHead` returns it.
/// \detail `U, F, Rt` = `chest.up, forward, right`; `α = k_flag_reach_lean_cap_deg` (radians);
///   `v = grip - root`, `f = dot(v, F)`, `r = dot(v, Rt)` (mm), `ℓ = hypot(f, r)`.
///   - Fit: with `p0`, `q` as in `flagLeanBlockedArc` for `from = root`, `v = U`, `g = |p0|² -
///     (p0·q)² / |q|²`; when `g < 1` every semi-axis of `head` is scaled by `sqrt(max(g, 0)) (1 -
///     1e-9)`, so the upright line from `root` is outside the fitted `H`.
///   - Want: `ℓ <= 1e-9`: `σ* = ω* = 0`, `side = +1`. Otherwise `cψ = f / ℓ`; `root_side == 0`:
///     `side = r >= 0 ? +1 : -1`, `sψ = |r| / ℓ`; `root_side == ±1`: `side = root_side`, `sψ =
///     max(0, side · r) / ℓ` (a grip across the head gives no side tilt). `σ* = atan2(sin α sψ,
///     cos α)`, `ω* = asin(sin α cψ)`.
///   - `sigma = flagLeanLimit(σ*, flagLeanBlockedArc(H, root, U, side Rt))`; with `V = U cos sigma
///     + side Rt sin sigma`: `omega = ω*` when `ω* < 0`; `0` when `root_side == 0` (a root on the
///     yoke does not swing forward); otherwise `flagLeanLimit(ω*, flagLeanBlockedArc(H, root, V,
///     F))`.
///   So `sigma <= α`, `|omega| <= α`; `omega > 0` only for `root_side != 0`; the lean is
///   continuous in `grip` (bearing) across the chest's mid-plane, where `σ* = 0`.
///   A grip straight ahead (`r == 0`, `f > 0`) with `root_side != 0` gives `sigma == 0` and
///   `omega > 0` for every `head`: then `V = U`, the fit puts the upright ray from `root` outside
///   `H`, so the blocked arc does not contain 0 and the forward swing stops at `min(ω*, lo) > 0`.
///   Mirror: with `root_side == 0` and `head` symmetric about the chest's mid-plane through `root`
///   (as `flagLeanHead` returns it for an unmoved, unrolled body), a grip and its mirror across
///   that plane give the same `sigma` and `omega` and the opposite `side` (exactly so off the
///   plane; on it, `side` is +1 for both).
[[nodiscard]] FlagLean flagLean(Vec3<Length> const& root, Vec3<Length> const& grip,
                                BoneFrame const& chest, LeanEllipsoid const& head,
                                double root_side);

/// \brief The utility arm at share `share` of the flag lean `lean` toward `grip`: segments 1 and 2
///   along `d = (U cos(share σ) + side Rt sin(share σ)) cos(share ω) + F sin(share ω)` from
///   `root` (`joint[1] = root + d l1`, `joint[2] = joint[1] + d l2`), the hand `joint[3] =
///   joint[2] + slerpUnit(-F, u, share, Rt) l3` with `u = unit(j[3] - j[2])` of
///   `flagReachJoints(root, grip, lengths, chest)` (the hand direction from the upright elbow).
///   `armPose` poses both flag reaches through it. Pure.
/// \pre `chest` orthonormal; `lengths` positive; `share` in [0, 1].
/// \detail `share == 0` is `FK(k_flag_carry)` (`armForward(root, chest,
///   armKeyframeDirections(k_flag_carry, suit, 1), lengths, 3)`) within 1e-9 mm; `share == 1`
///   with `lean.sigma == lean.omega == 0` is `flagReachJoints(root, grip, lengths, chest)` within
///   1e-9 mm. Segment lengths are exact (relative 1e-9) at every share; the joints are continuous
///   in `share`.
[[nodiscard]] std::array<Vec3<Length>, 4> flagLeanJoints(Vec3<Length> const& root,
                                                         Vec3<Length> const& grip,
                                                         std::array<Length, 3> const& lengths,
                                                         BoneFrame const& chest,
                                                         FlagLean const& lean, double share);

/// \brief The pull-in share of a flag grabbed at `grabbed_at`: `clamp((now - grabbed_at) /
///   k_flag_pull_in_ns, 0, 1)`, so 0 at and before the grab and 1 from `k_flag_pull_in_ns` after
///   it on. `flagPullInGrip` and `armPose` read it. Pure.
[[nodiscard]] double flagPullInShare(TickPoint now, TickPoint grabbed_at);

/// \brief `point_mm` (untyped mm) as a sim length vector.
[[nodiscard]] Vec3<Length> armMmToLength(Vec3<double> const& point_mm);

/// \brief `point` as untyped mm.
[[nodiscard]] Vec3<double> armPointMm(Vec3Point<ExactLength> const& point);

/// \brief The grip on the pole of a flag standing or lying at `base`:
///   `flagGripPoint(flagPoseAt(base))` as a sim length vector.
[[nodiscard]] Vec3<Length> standingFlagGrip(Vec3Point<ExactLength> const& base);

/// \brief The flag an arm reaches for (`index` into the caller's flags) and its reach weight.
struct FlagReach {
    std::size_t index;
    double weight;
};

/// \brief The flag `state`'s arm reaches for, as documented on `armPose`: over `flags` with
///   `flagHandleable(f, state.spawn.team_id)`, `|f.live.position.z - state.live.body.position.z| <=
///   k_flag_grab_half_height_mm` and horizontal distance `d` from `state.live.body.position` below
///   `k_flag_grab_radius_mm + k_flag_reach_lead_mm`, the smallest `d` (lower index on ties), with
///   `weight = clamp((k_flag_grab_radius_mm + k_flag_reach_lead_mm - d) / k_flag_reach_lead_mm, 0,
///   1)`; `nullopt` without a candidate. Pure.
[[nodiscard]] std::optional<FlagReach> flagReach(PlayerState const& state,
                                                 std::span<FlagState const> flags);

/// \brief The first flag of `flags` that `state` carries (`phase == k_carried`, `holder ==
///   state.spawn.agent_id`); `nullptr` when none.
/// \todo ISSUE 26-09-15-09 Carrier, gripper and utility arm rig nits
[[nodiscard]] FlagState const* carriedFlag(PlayerState const& state,
                                           std::span<FlagState const> flags);

}  // namespace detail

/// \brief Where the drawn flag's grip travels while the arm pulls it in after a grab
///   (`heldFlagPose`), meeting the carry pose's hand at the end of the pull-in, or `nullopt` when
///   it is not pulling it in. Engaged iff `flag.live.phase == k_carried`, `flag.live.holder ==
///   state.spawn.agent_id`, `state.live.arm.item == k_flag`, `armMotion(state).phase == k_idle`,
///   `flag_presentation.grabbed_at` is set and `now - grabbed_at < k_flag_pull_in_ns` (a `now`
///   before
///   `grabbed_at` counts as the start, so a frame drawn just before the grab tick shows the flag
///   where it stood). With `s = clamp((now - grabbed_at) / k_flag_pull_in_ns, 0, 1)`, `G0 =
///   flagGripPoint(flagPoseAt(grabbed_from))` (the grip of the flag standing or lying where it was
///   grabbed) and `G1` the hand of the `k_flag_carry` keyframe on the body moved by `motion`
///   (`armForward` from the arm root `restPointOn(suit, T, k_chest, arm.root)` on the chest of `T =
///   torsoSkeletonPose(state, aim.frame, motion)`, `armPose`'s `FK(k_flag_carry)[3]` for that
///   motion; with the zero motion exactly the upright carry hand, `armForward` from
///   `detail::bodyPoint(state, h, arm.root)` on the chest of `restSkeletonPose(state, aim.frame)`,
///   which that point equals within 1e-6 mm), the result is the point at arc-length fraction `s` of
///   the polyline `G0 -> W1 -> W2 -> G1` (constant speed along its length), `grabbed_from` being
///   `flag_presentation.grabbed_from`: the flag swings around
///   a side of the body instead of through it. So `s = 0` gives `G0` and `s = 1` gives `G1`, where
///   the carry pose of `armPose` takes over. Pure.
/// \pre `aim.frame` unit; every field of `motion` finite.
/// \detail With `h = detail::headingBasis(aim.frame)`, `feet = state.live.body.position`, `P =
///   detail::bodyPoint(state, h, .)`, `R_c = suit::describe(suit).radius + k_flag_pole_radius_mm +
///   k_flag_swing_clearance_mm`, `z_c` the height above the feet of `G1` with the zero motion (the
///   hand of the upright body's carry keyframe, so the waypoints do not move with `motion`), `u =
///   dot(G0 - feet, h.right)` and `v = dot(G0 - feet, h.horizontal)`:
///   - side `σ = clamp(1 + 2 u / k_flag_swing_side_blend_mm, -1, 1)`: `+1` (right) for a flag on
///     the right, straight ahead or straight behind (`u >= 0`), `-1` (left) for `u <=
///     -k_flag_swing_side_blend_mm`, linear in between;
///   - front share `f = clamp(v / R_c, -1, 1)`;
///   - `W1 = P(σ R_c, f R_c, z_c)` (beside the body, as far forward as the flag up to `R_c`; equal
///     to `W2` for a flag at least `R_c` behind the feet), `W2 = P(σ R_c, -R_c, z_c)` (beside the
///     body, behind).
///   Continuity: every waypoint is a continuous function of `feet` and `aim.frame`
///   and the arc-length parametrisation is continuous (a zero-length leg contributes nothing), so
///   the grip moves continuously however the puller moves or turns during the pull-in; the side
///   never jumps. What it cannot do: `PlayerState` and `FlagState` hold no heading of the grab, so
///   the side follows the flag's current bearing; a flag that crosses the blend band
///   during the pull-in (running past it, turning) makes the waypoints slide across the front or
///   back of the body continuously instead of switching sides.
///   Clearance: with `|σ| = 1` the leg `W1 -> W2` runs at exactly `R_c` to the side, `100 mm`
///   (`k_flag_swing_clearance_mm`) outside `radius + k_flag_pole_radius_mm` horizontally. The
///   chord `W2 -> G1` clears `radius + k_flag_pole_radius_mm` for a level aim on every suit
///   (the carry grip is behind the back; smallest measured margin 6.3 mm, on the
///   heavy; on the slim pack measured, not promised on the heavy: the grip comes 90.1 mm inside
///   it); for a pitched aim
///   `G1` follows the carry keyframe and the chord is not guaranteed to clear. The first leg (from
///   where the flag stood) and any `|σ| < 1` path (the blend band) carry no clearance promise.
///   `motion`: `G0`, `W1` and `W2` are world-referenced (a path around the
///   capsule) and do not depend on it; only the end `G1` is body-attached, so the pull-in ends on
///   the moved carry hand and hands over to `armPose` without a step. With the zero motion `G1` is
///   the upright carry hand and every statement above holds as written.
/// \todo ISSUE 26-09-30-10 Movable body rig: measure from posed body, tests
[[nodiscard]] std::optional<Vec3<Length>> flagPullInGrip(PlayerState const& state,
                                                         WeaponAim const& aim, TickPoint now,
                                                         FlagState const& flag,
                                                         FlagPresentation const& flag_presentation,
                                                         BodyMotion const& motion = {});

}  // namespace unbound
