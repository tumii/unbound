#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The checks of a thruster layout (PLAN-compact-pods Design §Compactness, §Fired flames, §Keys):
// how far each orb sits from the body and the stows, whether the stows fit, which flames the
// firing rule (animation/thruster_firing.hpp) fires over a pose set and what they meet, and the
// lexicographic keys `tools/thruster_layout` minimises. Every function reads a candidate layout
// (`ThrusterCandidate`, animation/thruster_mount.hpp) and its body (`buildBody(c.body)`), the
// suit's skeleton and stows; nothing reads the table's thrusters except through
// `suitThrusterCandidate`. The frame is the body frame read as world coordinates (`x` right, `y`
// forward, `z` up, mm, feet at the origin, heading `(0, 1, 0)`), as animation/arm_layout.hpp's.
// Presentation and tooling only; no simulation code reads it. Pure, deterministic.
namespace unbound {

/// \brief Signed exact Euclidean distance (mm, negative inside) from body-frame point `p` (mm) to
///   the oriented box `box` (`WeaponBoxPose` convention: centre, unit axes `right`, `up`,
///   `forward`, `half_extents` `(x, y, z)` along them, lengths in mm): outside the distance to the
///   nearest point of the box (to a face, an edge or a corner), inside minus the distance to the
///   nearest face (at the centre minus the smallest half extent), 0 on the surface. Pure.
/// \pre `box` axes orthonormal; half extents >= 0.
[[nodiscard]] double weaponBoxOutsideMm(WeaponBoxPose const& box, Vec3<double> const& p);

/// \brief `min over parts j with isThrusterObstacle(parts[j].kind) of bodyPartOutsideMm(parts[j],
///   pod.center) - pod.radius` (mm): 0 when the ball touches the nearest obstacle part, negative
///   when it enters one; the arm parts are ignored, the pack counts. Pure.
/// \pre `parts` contains at least one obstacle part.
[[nodiscard]] double thrusterOrbGapMm(std::span<BodyPart const> parts, ThrusterGeometry const& pod);

/// \brief The lower gap bound of C1 (mm): 0 for `k_pan_only` roles, `k_mount_orb_gap_mm + 2.5 *
///   k_mount_fork_tube_mm` for `k_yoked` roles (the fork's bound `R_f + 1.5 w_f` less the orb
///   radius, so the turning fork never enters the body). Pure.
[[nodiscard]] double thrusterOrbGapMinMm(ThrusterRole role);

/// \brief How far (mm) above its rest height a shoulder orb may sit (`thrusterShoulderRestUpMm`):
///   one search step's worth of play above the joint (engineering, developer 2026-10-06: the
///   shoulder orb rests on the joint).
inline constexpr double k_shoulder_rest_margin_mm = 10.0;

/// \brief The rest height (mm, body frame `up`) of a shoulder orb of radius `radius` on proportions
///   `body` (developer 2026-10-06, replacing C1's gap bound for the shoulder): just clear of the
///   drawn shoulder-joint sphere, `shoulder_up + shoulder_joint_radius +
///   drawnInflation(k_shoulder_joint, inflation) + radius`. C1 then holds the shoulder at `up` in
///   `[rest, rest + k_shoulder_rest_margin_mm]`; its gap follows from that height and R4. Pure.
[[nodiscard]] double thrusterShoulderRestUpMm(BodyProportions const& body, MilliMeterI32 radius);

/// \brief The upper gap bound of C1 (mm): `radius` (the orb radius) for every role but
///   `k_shoulder`, whose orb rests on the joint (`thrusterShoulderRestUpMm`) and may stand off the
///   body by at most the drawn joint radius plus its own: `shoulder_joint_radius +
///   drawnInflation(k_shoulder_joint, body.inflation) + radius`. Pure.
[[nodiscard]] double thrusterOrbGapMaxMm(ThrusterRole role, MilliMeterI32 radius,
                                         BodyProportions const& body);

/// \brief Whether `suit`'s stow fit is deferred: true for the heavy only (developer 2026-10-06: the
///   heavy's stows wait for PLAN-high-base-short-arm; its stow fit is measured, not in the
///   excess). Pure.
[[nodiscard]] bool stowFitDeferred(suit::SuitType suit);

/// \brief How far (whole mm, >= 0) `pod` pokes horizontally outside `suit`'s hit capsule:
///   `max(0, ceil(sqrt(right² + forward²)) + radius - describe(suit).radius)` of its centre. Pure.
/// \pre `suit` valid.
[[nodiscard]] I64 thrusterCapsulePokeMm(suit::SuitType suit, ThrusterGeometry const& pod);

/// \brief One pose of the check set: a name, the motion (used when `!standing_target`), the view
///   pitch in degrees, and whether the motion is the standing `bodyMotionTarget` at that pitch.
struct ThrusterCheckPose {
    char const* name;
    BodyMotion motion;
    double view_pitch_deg;
    bool standing_target;
};

/// \brief The 9 poses of PLAN-compact-pods Design §Fired flames, in this order: "rest" (zero
///   motion), "root_pitch+" and "root_roll+" (`root_pitch`, `root_roll` `+k_air_lean_max`),
///   "stand_view+60", "root_pitch-", "root_roll-" (`-k_air_lean_max`), "stand_view-60",
///   "stand_view-89", "stand_view+89" (standing targets at those view pitches). The non-standing
///   poses have view pitch 0. So the first seven are PLAN-thruster-layout's coverage set in its
///   order and the last two the look-pitch extremes (the torso bent at -89, leaning back at +89).
///   Pure.
[[nodiscard]] std::vector<ThrusterCheckPose> thrusterCheckPoses();

/// \brief The scene of one check pose: the agent, its aim, its motion and the torso it is posed on.
struct ThrusterCheckScene {
    PlayerState state;
    WeaponAim aim;
    BodyMotion motion;
    SkeletonPose torso;
};

/// \brief The scene of check pose `pose` on `suit`: `state` (suit `suit`, feet at the origin, zero
///   velocity, `body.jetting` true, `body.grounded == pose.standing_target`, every other field
///   default), `aim` (`frame = (0, cos p, sin p)` for the view pitch `p`, so the heading is `(0, 1,
///   0)`; `target` the feet plus `frame` times 10 m), `motion` (`bodyMotionTarget(state, aim)` when
///   `pose.standing_target`, else `pose.motion`) and `torso = torsoSkeletonPose(state, aim.frame,
///   motion)`. Pure.
/// \pre `suit` valid.
[[nodiscard]] ThrusterCheckScene thrusterCheckScene(suit::SuitType suit,
                                                    ThrusterCheckPose const& pose);

/// \brief The orbs of a candidate as posed in a check scene (`centers`, mm) and the firing rule's
///   decision for each (`fires`); `count` valid entries.
struct ThrusterCheckFiring {
    std::array<Vec3<double>, k_max_thrusters> centers{};
    std::array<ThrusterFire, k_max_thrusters> fires{};
    std::size_t count = 0;
};

/// \brief The orbs of candidate `c` posed on `scene.torso` and the firing rule's decision for the
///   world exhaust `normalized(k_jet_directions[exhaust])` (read as `(x, y, z)`): `count =
///   thrusterEntries(c.layout)`; orb `i` (bone `B_i = thrusterBone`) has `centers[i] =
///   restPointOn(suit, scene.torso, B_i, its centre)` (mm) and input axes those of
///   `scene.torso.bones[B_i]`; `fires = thrusterFiring(suit, clearance, inputs, (0, 1, 0), that
///   exhaust, true, length)`. For `suitThrusterCandidate(suit)` with `clearance =
///   buildThrusterClearance(suit, length)` these are `render::thrusterPodPoses`' centres, axes and
///   firing flags for the scene's state, aim and motion with the thrust opposite the exhaust. Pure.
/// \pre as `thrusterMounts`; `clearance` built for `c` with `length`; `exhaust < 26`.
[[nodiscard]] ThrusterCheckFiring thrusterCheckFiring(suit::SuitType suit,
                                                      ThrusterCandidate const& c,
                                                      ThrusterClearance const& clearance,
                                                      ThrusterCheckScene const& scene,
                                                      std::size_t exhaust, MilliMeterF64 length);

/// \brief What a fired flame met: a body part, a stow (the field obstacles), or a mount solid (a
///   pan, a connector, a yoke, the chest base, an arm socket, the light's harness bound).
enum class FiredObstacle : U8 {
    k_body_part,
    k_stow,
    k_pan,
    k_connector,
    k_yoke,
    k_chest_base,
    k_socket,
    k_harness
};

/// \brief One fired flame meeting an obstacle: pose index in `thrusterCheckPoses()`, exhaust index
///   `e` in `k_jet_directions`, firing pod, obstacle kind and index (the part's index in
///   `buildBody(c.body)` for `k_body_part`, the stow's index in `armLayoutStowsAt` for `k_stow`,
///   the owner pod for `k_pan`, `k_connector` and `k_yoke`, the socket's index in `armSockets` for
///   `k_socket`, 0 otherwise). Totally ordered by its fields in that order.
struct FiredFlameHit {
    std::size_t pose;
    std::size_t exhaust;
    std::size_t pod;
    FiredObstacle kind;
    std::size_t obstacle;
    auto operator<=>(FiredFlameHit const&) const = default;
};

/// \brief Whether `kind` is a mount kind (`k_pan` .. `k_harness`), counted by `mount_hits`, rather
///   than a field kind (`k_body_part`, `k_stow`), counted by `field_hits`. Pure.
[[nodiscard]] constexpr bool isMountObstacle(FiredObstacle kind) {
    return kind != FiredObstacle::k_body_part && kind != FiredObstacle::k_stow;
}

/// \brief Every hit of every flame `thrusterFiring` fires for candidate `c` on `suit` over the 9
///   poses of `thrusterCheckPoses()` and the 26 world exhausts (PLAN-compact-pods Design §Fired
///   flames). Sorted, no duplicates. Pure, deterministic.
/// \pre as `thrusterMounts`; `length > 0`.
/// \detail With `T = buildThrusterClearance(buildBody(c.body), derivedThrusters(c.layout),
///   length)`, for each pose `p` (scene `thrusterCheckScene(suit, p)`, torso `X`) and exhaust `e`,
///   the firings `thrusterCheckFiring(suit, c, T, scene, e, length)`. Each firing pod `i` (centre
///   `c_i`, radius `r`, fired axis `a`) is sampled with `flameObstaclePart`'s rule: `p_j = c_i + a
///   (k_pod_outlet_depth_share r + a_j)`, `a_j = min(10 j, length)`, `j = 0, 1, ...` up to
///   `length`, `f_j = thrusterFlameRadiusMm(r, a_j, length)`. It hits obstacle `O` when `O(p_j) <
///   f_j + k_thruster_clearance_margin_mm` for some `j`, `O` evaluated in its bone's rest frame
///   (the sample mapped back through `X.bones[b]`: `joint[b] + (dot(p - origin, right), dot(p -
///   origin, forward), dot(p - origin, up))`, `joint` the suit's skeleton). The obstacles:
///   - `k_body_part`: every obstacle part (`isThrusterObstacle`) of `buildBody(c.body)` on its bone
///     `bodyPartBones(kind, side).bone`, measured with `bodyPartOutsideMm` (for the table's
///     candidate this is `posedBodyPartOutsideMm` on `posedBodyPartPoses(state, aim, 0, motion)`);
///   - `k_stow`: every solid of every stow of `armLayoutStowsAt(suit, derivedStowFloor(c.body,
///     c.layout))` on `k_chest`, measured with `weaponBoxOutsideMm`;
///   - mounts `M = thrusterMounts(suit, c, length)`, each on its pod's bone (`thrusterBone`):
///     `k_pan` and `k_connector` of every pod `m` (`mountOutsideMm` of the pan alone and of the
///     connector alone; owner `m`, the firing pod's own included, its own connector only where it
///     lies outside its own ball: `connectorOutsideBallMm(M[i], r, ·)`, the exact distance to the
///     part of the connector capsule outside the orb's ball, since inside the opaque ball neither
///     the boss nor the flame shows; a sample lying in the ball, e.g. the outlet sample `j = 0`,
///     meets the own connector only if that outer part lies within `f_j + m` of it; `max(connector,
///     r - |x - c_i|)` would be only a lower bound of that distance and would count such samples
///     against the hidden part); `k_yoke` of every `k_yoked` pod
///     `m != i`, the ball of radius `yokeBoundMm` about its centre, and of pod `i` itself when it
///     is `k_yoked`, its yoke posed for `yokePivotAxis(s_i, a_b, (0, 0, 1), (1, 0, 0))` with `a_b`
///     the fired axis in its bone's axes (`yokeOutsideMm`); `k_chest_base`
///     (`chestBaseOutsideMm(suit, c.body, ·)`), `k_socket` (each of `armSockets(suit)`,
///     `armSocketOutsideMm`) and on a suit with `armorLayout(suit).strap_band_rows > 0` `k_harness`
///     (`bodyPartOutsideMm(envelopePart(core chest, inflation), ·)`), all on `k_chest`.
///   One entry per distinct `(pose, exhaust, pod, kind, obstacle)`. At rest every fired axis is a
///   jet direction or a split member, both grid directions whose table bit is exact, so pose 0
///   yields no `k_body_part` hit.
[[nodiscard]] std::vector<FiredFlameHit> thrusterFiredFlameHits(suit::SuitType suit,
                                                                ThrusterCandidate const& c,
                                                                MilliMeterF64 length);

/// \brief `c.mounts` with the strut angle of every `k_shoulder` pair `q` set to the steepest whole
///   `strut_deg[q]` in `[0, k_shoulder_strut_max_deg]` (tried from the top down) for which no flame
///   `thrusterFiredFlameHits`' firings fire from that pair's two orbs, over the 9 poses and 26
///   exhausts, meets the orb's own strut (counted outside its own ball, as there) or its own yoke
///   posed for that flame; 0 when no angle clears (developer 2026-10-06). Every other entry as
///   `c.mounts`. Pure, deterministic.
/// \pre as `thrusterMounts`; `length > 0`.
[[nodiscard]] ThrusterMountRow thrusterShoulderStrutRow(suit::SuitType suit,
                                                        ThrusterCandidate const& c,
                                                        MilliMeterF64 length);

/// \brief The stow fit depth of `c` (mm, >= 0): 0 on a suit without both small and medium carriers
///   (`describe(suit).capacity`); otherwise the sum over every pair of a small-carrier stow solid
///   and a medium-carrier stow solid of `armLayoutStowsAt(suit, derivedStowFloor(c.body,
///   c.layout))` of `ceil` of how far the small solid must move down along body `up` to lie below
///   the medium solid: the translations along `up` at which the two oriented boxes overlap form an
///   interval `(low, high)` (separating-axis test over the 15 axes; touching is disjoint), and the
///   pair's depth is `max(0, -low)`, 0 when the interval is empty (the boxes never meet moving
///   along `up`, e.g. they lie side by side). So it is 0 exactly when every small stow solid lies
///   below or beside every medium stow solid (the small stow under the medium stow, the main
///   cluster under both, PLAN-compact-pods C6), and positive when a small solid enters a medium one
///   or lies above it. Pure.
/// \pre `suit` valid.
[[nodiscard]] I64 stowFitDepthMm(suit::SuitType suit, ThrusterCandidate const& c);

/// \brief The search keys of PLAN-compact-pods Design §Keys, compared lexicographically.
struct ThrusterLayoutKeys {
    I64 excess;
    std::size_t mount_hits;
    std::size_t field_hits;
    I64 score;
    auto operator<=>(ThrusterLayoutKeys const&) const = default;
};

/// \brief Whether `(suit, pose, exhaust)` is exempt from A4 by design (developer 2026-10-06): the
///   world-forward exhaust `(0, 1, 0)` in the leaning-back poses `root_pitch-` and `stand_view+89`,
///   on every suit. Rationale: "shoulder thrusters tilt the body back, then the mains fire
///   down-forward"; the leaned-back body hides the shoulders' forward flame behind the shoulder
///   joints, and the down-forward exhaust `(0, 1, -1)` keeps its coverage there. Pure.
[[nodiscard]] bool coverageExempt(suit::SuitType suit, ThrusterCheckPose const& pose,
                                  std::size_t exhaust);

/// \brief How many firing orbs candidate `c` lacks for A4 (PLAN-compact-pods): over the 9 poses
///   of `thrusterCheckPoses()` and the 26 world exhausts, except `coverageExempt`, the sum of
///   `max(0, k_thruster_min_firing - n)` with `n` the firing orbs of `thrusterCheckFiring`
///   (clearance `buildThrusterClearance(buildBody(c.body), its pods, length)`). 0 iff every exhaust
///   fires at least `k_thruster_min_firing` orbs in every pose. Pure, deterministic.
/// \pre as `thrusterMounts`.
[[nodiscard]] std::size_t thrusterCoverageDeficit(suit::SuitType suit, ThrusterCandidate const& c,
                                                  MilliMeterF64 length);

/// \brief One right twin's excess terms (whole mm, each `ceil` of a positive real, else 0), as
///   `thrusterExcessTerms` defines them.
struct ThrusterTwinExcess {
    ThrusterRole role;
    I64 gap_high;
    I64 gap_low;
    I64 poke;
    I64 stow_keep_out;
    I64 mount_stow;
    I64 strut_body;
    I64 shoulder_rest;
    I64 main_height;
};

/// \brief Every excess term of a candidate: the per-candidate terms and one entry per right twin;
///   `total()` their sum.
struct ThrusterExcessTerms {
    I64 pack_cap;
    I64 stow_fit;
    I64 coverage;
    std::vector<ThrusterTwinExcess> twins;
    /// \brief The sum of every term. Pure.
    [[nodiscard]] I64 total() const;
};

/// \brief The excess terms of candidate `c` on `suit` (Design §Keys; integer mm, each positive
///   real term rounded up). Per right twin in table order, with `gap = thrusterOrbGapMm(
///   buildBody(c.body), orb)`, `r` the radius, `M = thrusterMounts(suit, c, length)` and the stows
///   `S = armLayoutStowsAt(suit, derivedStowFloor(c.body, c.layout))`:
///   - `gap_high = max(0, gap - thrusterOrbGapMaxMm(role, r, c.body))`, `gap_low = max(0,
///     thrusterOrbGapMinMm(role) - gap)` (C1); `poke = thrusterCapsulePokeMm`;
///   - `stow_keep_out = max(0, ρ - min over solids of S of weaponBoxOutsideMm(solid, centre))`,
///     `ρ = r` (`k_pan_only`) or `yokeBoundMm` (`k_yoked`) (C5);
///   - `strut_body` (a `k_yoked` twin, else 0): the largest `max(0, w_s - bodyPartOutsideMm(P,
///     x))` over obstacle parts `P` other than the pack and the strut's own host (`host_kind`)
///     and over samples `x` every 2 mm along the strut axis from its fork apex (`connector[0]`) up
///     to `2 w_s` before its anchor, `w_s` the strut radius;
///   - `mount_stow`: the largest `max(0, w - weaponBoxOutsideMm(solid, x))` over the solids of `S`
///     and the samples `x` of the twin's mount: its connector axis every 2 mm from `connector[0]`
///     to `connector[1]` with `w` the connector radius, and when it has a pan the mid-shell sphere
///     of radius `pan_inner + pan_thickness / 2` at polar angles 0, 3, 6, ... up to `pan_deg`
///     degrees from its axis and 120 azimuths each, with `w = pan_thickness / 2`;
///   - `shoulder_rest` (a `k_shoulder` twin, else 0): `max(0, rest - up) + max(0, up - rest -
///     k_shoulder_rest_margin_mm)`, `rest = thrusterShoulderRestUpMm(c.body, r)`;
///   - `main_height` (a main twin, else 0): `max(0, up - k_main_thruster_up_cap[suit][q])` (C6,
///     orchestrator D35: no main orb above its pre-plan height).
///   Per candidate: `pack_cap = max(0, c.body.backpack_bottom_up - k_pack_bottom_up_cap[suit])`;
///   `stow_fit = stowFitDepthMm(suit, c)` unless `stowFitDeferred(suit)`, else 0 (C6);
///   `coverage = thrusterCoverageDeficit(suit, c, length)` (A4 as a search term). Pure.
/// \pre as `thrusterMounts`.
[[nodiscard]] ThrusterExcessTerms thrusterExcessTerms(suit::SuitType suit,
                                                      ThrusterCandidate const& c,
                                                      MilliMeterF64 length);

/// \brief `thrusterExcessTerms(suit, c, length).total()`. Pure.
/// \pre as `thrusterMounts`.
[[nodiscard]] I64 thrusterLayoutExcess(suit::SuitType suit, ThrusterCandidate const& c,
                                       MilliMeterF64 length);

/// \brief The keys of candidate `c` on `suit` (Design §Keys): `excess = thrusterLayoutExcess(suit,
///   c, length)`, which is 0 iff every term of `thrusterExcessTerms` is 0: every right twin meets
///   C1 (`thrusterOrbGapMinMm(role) <= thrusterOrbGapMm <= thrusterOrbGapMaxMm`, poke 0), C5 (ball
///   or yoke bound clear of every stow solid, every connector and pan sample clear of every stow by
///   its radius), the strut clause, the shoulder rest height and the main height cap, and the
///   candidate keeps C6 (`backpack_bottom_up <= k_pack_bottom_up_cap[suit]`, `stowFitDepthMm == 0`
///   unless `stowFitDeferred`) and A4 (`thrusterCoverageDeficit == 0`); `mount_hits` the number of
///   `thrusterFiredFlameHits(suit, c, length)` entries of a mount kind (`isMountObstacle`);
///   `field_hits` the number of its `k_body_part` and `k_stow` entries plus
///   `thrusterFieldViolations(buildBody(c.body), derivedThrusters(c.layout) (its first
///   thrusterEntries), length).size()`; `score` the sum over right twins of `ceil(max(0, gap))`.
///   Pure, deterministic.
/// \pre as `thrusterFiredFlameHits`.
[[nodiscard]] ThrusterLayoutKeys thrusterLayoutKeys(suit::SuitType suit, ThrusterCandidate const& c,
                                                    MilliMeterF64 length);

}  // namespace unbound
