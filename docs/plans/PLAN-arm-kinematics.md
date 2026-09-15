# PLAN-arm-kinematics: a constrained three-segment arm chain, and the utility arm on it

Status: ready
Backlog source: docs/backlog/misc-fixes-pre-twoplayer-test.md ("feature: arm kinematics shall be added")
Concept sources: csvs/unbound - armors - public summary.csv rows "main arm: has approximately the same size as a normal arm. hand actuator interchangable (arm-slot) ..." and "arm array: in pairs of two, orthogonal to spine ... the upper pairs work as weapon slots"; csvs/unbound - gunplay.csv row "the arm slot: your armor is equipped with a multi-function arm, usually used to toss grenades"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Sequence position: plan 1 of 7 (pre-twoplayer-test series). PLAN-weapon-presentation (plan 6) depends on this plan's `ArmPose` shape and `armKeyframes`; nothing else does.

## Goal

The throwing arm becomes a kinematically honest chain: a base joint, two hinge joints and an effector over three rigid 300 mm segments, with joint-angle limits and a joint-rate limit, solved by a small pure IK module that any later arm (the smaller array arms, other assets) can reuse. The utility arm's idle/windup/throw postures are re-authored on it (folded behind the back, wound up above the right shoulder, released at the right-shoulder port), so the throw reads as an arm swinging instead of a two-link zigzag, and PLAN-weapon-presentation can hang the railgun, the grapple launcher and the flag off the same hand.

## Scope

- In:
  - `physics/arm_chain.hpp` (+ `.cpp`, target `//src/unbound/physics:arm_chain`, deps `core` only): `ArmChainSpec`, `ArmPosture`, `postureViolation`, `solvePosture`, `advancePosture`, `posturePath`.
  - `physics/arm_pose.hpp` rewritten on the chain: `ArmPose` becomes root / joint_1 / joint_2 / hand; keyframes per `ArmItem` (`armKeyframes`); `armPose(state, aim_dir)` keeps its signature and its pinned invariants (capsule clearance, z band).
  - Both renderers draw three segments and three joint spheres (root, joint_1, joint_2) plus the hand sphere; `physics/flag_pose.hpp`'s `heldFlagPose` keeps anchoring at `armPose(...).hand`.
  - Segment length 300 mm × 3 (draft), `k_arm_segment_length_mm` retuned, the 2×400 mm constants and the two-link elbow hints deleted.
- Out (non-goals and follow-ups):
  - Railgun/grapple/flag-specific keyframes beyond what keeps today's behaviour (PLAN-weapon-presentation owns them; this plan gives `armKeyframes(ArmItem)` one entry per item so that plan only edits numbers).
  - Smaller array arms, any asset other than the main arm.
  - Sim changes: `throwOrigin`, `stepArm`, spawn timing (`arm_releases_this_tick`) are untouched; the arm is presentation.
  - Elbow/root joint radius scaling on the Heavy (ISSUES "Models v3 leftovers" (a)) — keep today's scales.

## Current state

- `src/unbound/physics/arm_pose.hpp` (`:types`, header-only): `ArmPhase`, `ArmMotion`, `armMotion(state)` (phase + progress from `arm_charge_ns` / `arm_cooldown_remaining`; keep verbatim), `ArmPose{root, elbow, hand, segment_radius}`, `armPose(state, aim_dir)` — two-link IK with elbow hints (`k_arm_elbow_hint_idle/_windup/k_arm_elbow_hint`), keyframes `k_arm_hand_idle_fraction`, `k_arm_hand_windup_fraction`, `k_arm_throw_arc_apex_fraction` (`physics/weapon_shape.hpp` lines 484–550), `k_arm_segment_length_mm = 400`, `k_arm_segment_radius_mm = 40`, `k_arm_root_joint_radius_scale = 1.75`, `k_arm_elbow_joint_radius_scale`, `k_arm_pose_z_margin_mm = 80`, `k_arm_throw_swing_ns = 60 ms`, `k_arm_throw_return_ns = 200 ms`; `k_arm_spinup_ns = 500 ms` (`physics/constants.hpp:225`).
- Root formula (keep exactly): capsule centre + `heading.right * shoulder_mid_fraction.x * radius` − `heading.horizontal * (radius + root_joint_radius)` + `world_up * shoulder_mid_fraction.z * half_segment`, from `thrusterLayout(suit)[1]/[2]`.
- Consumers of `ArmPose::elbow`: grep `\.elbow` under `src/unbound/render/` (both backends' arm drawers), `tools/scene_viewer/`, `physics/arm_pose_test.cc`, `physics/flag_pose.hpp` (hand only).
- STATUS "Findings pass 2026-09-07/08 (… arm …)" and "Arm alternatives" describe the current arm; ISSUES "Models v3 leftovers" (a) (bead chain on the Heavy) stays open.

## Design

**Developer decision 2026-09-15 (unblocks the art-critic blocker):** the segment lengths scale with the suit (`k_arm_segment_length_mm` × the suit's scale, so the same picture at every size and the hand reaches the suit-scaled `throwOrigin`); the segment radius scales with the suit as well; joint spheres are not much thicker than the segments (drop the 1.75 root scale and the elbow scale to ≈ 1.0–1.2); slight clipping with the capsule is accepted (the capsule over-approximates the suit) — the capsule-clearance invariant becomes a tolerance, not a hard rule. Do not over-invest: the spheres are stand-ins for the real models; only the movement has to fit.

### Modules and dependency direction

- New `physics/arm_chain.hpp` / `arm_chain.cpp`, Bazel target `//src/unbound/physics:arm_chain`, deps `//src/unbound/core` only (typed `Vec3<Length>`, doubles). No state, no map, no render types. `physics:types` (`arm_pose.hpp`) depends on it — a new intra-package edge, no cross-package edge (MAP.md unchanged).
- Data (`ArmChainSpec`, `ArmPosture`) at the top of the header; algorithms below (GUIDELINES "separate data from algorithm" — one header is fine since nothing else needs the data without the algorithms).

### Chain model

- Posture = four points `joint[0..3]` (base, joint_1, joint_2, effector) in the arm's *body frame* or in world; the chain functions are frame-agnostic (they only use the points, the spec's `rest_direction` and `up`).
- Constraints (`ArmChainSpec`):
  - `segment_length[3]` (mm): `|joint[i+1] − joint[i]| == segment_length[i]` within `k_arm_chain_length_tolerance = 1e-6` relative.
  - `bend_max_rad[2]`: the turn angle at joint_1 and joint_2 (angle between consecutive segment directions, 0 = straight) is ≤ `bend_max_rad[i]`. A *minimum* bend is 0 (straight allowed).
  - `root_cone_half_angle_rad`: the first segment's direction is within this angle of `rest_direction` (unit).
  - `max_rate_rad_s`: no segment direction rotates faster than this (used by `advancePosture`/`posturePath` only).
- `solvePosture`: FABRIK (forward-and-backward reaching) seeded from `hint`, at most `k_arm_chain_max_iterations = 16` passes, stopping when the effector is within `k_arm_chain_target_tolerance_mm = 0.5` of the target; after every backward pass project the constraints (clamp segment 1 into the root cone, clamp each turn angle to its `bend_max`, both by rotating the offending direction in the plane it spans with its predecessor toward the limit). Unreachable targets (farther than Σ lengths, or blocked by the constraints) end at the closest reachable effector the iteration converged to. Deterministic (plain doubles, fixed iteration count, no RNG).
- `advancePosture`: one time step toward `solvePosture(spec, target, hint = from)`: each segment direction slerps from its `from` direction toward the solved direction by at most `max_rate_rad_s * dt`, the points are rebuilt from the base along the limited directions (lengths exact by construction), then the constraints are projected once more. Converges to the solved posture in finite steps; never violates the limits.
- `posturePath`: `from` advanced by `advancePosture` in fixed sub-steps of `k_arm_chain_step_s = 0.01` until `elapsed_s` is covered (the last sub-step is the remainder). Pure function of (spec, from, target, elapsed) — both renderers and a joined client compute the identical posture without keeping state between frames.

### The utility arm on the chain (`arm_pose.hpp`)

- `k_arm_segment_length_mm = 300` (draft "3x 30cm"), same for every suit (as today); `k_arm_segment_radius_mm = 40` (unchanged, suit-scaled).
- Spec (`k_utility_arm_spec`, engineering choices): `bend_max_rad = {160°, 160°}` (a near-fold, never a straight reversal); `root_cone_half_angle_rad = 150°` about `rest_direction = (0, 0, −1)` in the body frame (right, forward, up); `max_rate_rad_s = 40` (a 120° segment turn in the 60 ms swing needs 35 rad/s).
- Body frame as today (`detail::headingBasis(aim_dir)`: `right`, `horizontal` = forward, world up). Keyframes are effector targets (mm, body frame offsets from root) plus the full posture they resolve to; `armKeyframes(ArmItem)` returns `{idle, windup, release}` with `release` always `throwOrigin(state, aim_dir)` (world; unchanged sim spawn point, "the right shoulder weapon port"):
  - idle (grenade/protector/flag/weapon/grapple alike in this plan): the folded triangle behind the back — target *posture* (not solved): `joint_1 = root + (−150, −60, −255)`, `joint_2 = root + (0, −130, −10)`, `hand = root + (150, −170, −265)` (each offset re-scaled to exactly 300 mm per segment by the coder; turn angles ≈ 155° and ≈ 115°, both under 160°; base direction ≈ 34° from straight down). "base → left down → almost 180° back past the base (130 mm further out from the back, so nothing clips) → right down".
  - windup: effector target `root + (250, −450, 350)` (above/behind the right shoulder, as far back as the cone allows), solved from the idle posture.
  - release: `throwOrigin(state, aim_dir)`, solved from the windup posture.
- Timeline (`armMotion` unchanged): `k_idle` → idle posture. `k_windup` → `posturePath(spec, idle, windup_target, progress * k_arm_spinup_s)`. `k_throw` → `posturePath(spec, windup_posture, release, progress * k_arm_throw_swing_s)` where `windup_posture = posturePath(spec, idle, windup_target, k_arm_spinup_s)` (the fully wound posture, whatever the charge actually reached — a tap-throw still swings from the full windup, as today's Bezier did). `k_return` → `posturePath(spec, release_posture, idle_hand, progress * k_arm_throw_return_s)` with `release_posture = posturePath(spec, windup_posture, release, k_arm_throw_swing_s)`.
- Invariants kept from today (pinned by `arm_pose_test`): every point on all three segments ≥ `suitRadiusMm(suit) + segment_radius` from the capsule axis for every suit, phase, progress ∈ {0, .25, .5, .75, 1} and the four horizontal cardinal aims; `hand.z`, `joint_1.z`, `joint_2.z` within `[feet.z + k_arm_pose_z_margin_mm, feet.z + suitHeightMm − k_arm_pose_z_margin_mm]` (apply the z clamp to the *targets* before solving, and assert the solved posture; if a solved joint leaves the band, rotate the chain about the base in its bend plane as the old code did — coder's choice, but the test pins the band). Lateral fold rule: while `k_idle`, every joint within `suitRadiusMm + 50 mm` of root along `right`.
- `ArmPose` becomes `{root, joint_1, joint_2, hand, segment_radius}`; both renderers draw segments root→joint_1→joint_2→hand and spheres at root (`k_arm_root_joint_radius_scale`), joint_1 and joint_2 (`k_arm_elbow_joint_radius_scale`), hand (`k_arm_hand_radius_scale`).
- Deleted: `k_arm_hand_idle_fraction`, `k_arm_hand_windup_fraction`, `k_arm_throw_arc_apex_fraction`, `k_arm_elbow_hint*`, `detail::armSmoothstep`.

### Threads, wire, config

None. Pure presentation; no `PlayerState` change, no wire bump, no config key.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_arm_segment_length_mm` | 300 | draft "3x 30cm instead of 2x 40cm" |
| `k_arm_chain_max_iterations` | 16 | engineering (FABRIK converges in < 10 on 3 links) |
| `k_arm_chain_target_tolerance_mm` | 0.5 | engineering |
| `k_arm_chain_step_s` | 0.01 | engineering (one sim tick) |
| `k_utility_arm_spec.bend_max_rad` | 160° | engineering; idle fold needs ≥ 155° |
| `k_utility_arm_spec.root_cone_half_angle_rad` | 150° | engineering |
| `k_utility_arm_spec.max_rate_rad_s` | 40 | engineering, from the 60 ms swing |
| idle/windup offsets | see above | draft's three postures, initial tuning |

### Public API sketch

```cpp
// physics/arm_chain.hpp  (deps: core only)
namespace unbound {

/// \brief The rigid geometry and joint limits of a base + 2 hinge joints + effector chain.
/// \detail `rest_direction` is unit, the axis of the root cone; every angle is radians.
struct ArmChainSpec {
    std::array<Length, 3> segment_length;
    std::array<double, 2> bend_max_rad;
    double root_cone_half_angle_rad;
    Vec3<double> rest_direction;
    double max_rate_rad_s;
};

/// \brief Four points: base, joint_1, joint_2, effector, in whichever frame the caller uses
///   consistently with `spec.rest_direction`.
struct ArmPosture {
    std::array<Vec3<Length>, 4> joint;
};

/// \brief Which constraint a posture breaks, or `k_none`.
enum class ArmPostureViolation : std::uint8_t {
    k_none, k_segment_length, k_root_cone, k_bend_joint_1, k_bend_joint_2
};

/// \brief The first violated constraint of `posture` against `spec`, checked in enum order
///   (`k_segment_length` with relative tolerance `k_arm_chain_length_tolerance`, then the root
///   cone, then joint_1's turn angle, then joint_2's). Pure.
[[nodiscard]] ArmPostureViolation postureViolation(ArmChainSpec const& spec,
                                                   ArmPosture const& posture);

/// \brief A viable posture with base `base` whose effector is at (or, if unreachable, as close
///   as the constraints allow to) `target`, iterated from `hint`.
/// \pre `hint.joint[0] == base`; every `spec.segment_length > 0`; `spec.rest_direction` unit.
/// \detail FABRIK from `hint`, at most `k_arm_chain_max_iterations` passes, constraint
///   projection after every backward pass, stops when the effector is within
///   `k_arm_chain_target_tolerance_mm` of `target`. Result always satisfies
///   `postureViolation == k_none`. For a target within reach and within the limits, the effector
///   lands within the tolerance. `hint` may violate the constraints; it only seeds the iteration.
///   Deterministic.
[[nodiscard]] ArmPosture solvePosture(ArmChainSpec const& spec, Vec3<Length> const& base,
                                      Vec3<Length> const& target, ArmPosture const& hint);

/// \brief `from` moved one step of `dt` toward `solvePosture(spec, from.joint[0], target, from)`
///   with no segment direction rotating more than `spec.max_rate_rad_s * dt`.
/// \pre `dt > 0`; `postureViolation(spec, from) == k_none`.
/// \detail Each segment direction slerps toward the solved direction by at most the rate cap;
///   points are rebuilt from the base along the limited directions; constraints projected once
///   more. Result satisfies `postureViolation == k_none`; with `dt` large enough to cover every
///   rotation it equals the solved posture. Pure.
[[nodiscard]] ArmPosture advancePosture(ArmChainSpec const& spec, ArmPosture const& from,
                                        Vec3<Length> const& target, SecondF64 dt);

/// \brief The posture `elapsed_s` seconds into a transition from `from` toward effector `target`:
///   `advancePosture` applied in fixed `k_arm_chain_step_s` sub-steps (last one the remainder).
/// \pre `elapsed_s >= 0`; `postureViolation(spec, from) == k_none`.
/// \detail `elapsed_s == 0` returns `from`. Monotone: the effector's distance to `target` never
///   increases with `elapsed_s`. Pure and stateless, so two callers with the same arguments get
///   bit-identical postures.
[[nodiscard]] ArmPosture posturePath(ArmChainSpec const& spec, ArmPosture const& from,
                                     Vec3<Length> const& target, double elapsed_s);

}  // namespace unbound
```

```cpp
// physics/arm_pose.hpp (changed)
/// \brief The chain's world-space joints for the current phase: `root` (unchanged formula),
///   `joint_1`, `joint_2`, `hand`, and the drawn segment radius.
struct ArmPose {
    Vec3<Length> root;
    Vec3<Length> joint_1;
    Vec3<Length> joint_2;
    Vec3<Length> hand;
    Length segment_radius;
};

/// \brief The utility arm's chain spec (300 mm × 3, bends ≤ 160°, root cone 150° about straight
///   down, 40 rad/s).
inline constexpr ArmChainSpec k_utility_arm_spec = {...};

/// \brief The body-frame keyframes for `item`: the idle posture (offsets from root) and the windup
///   effector target. This plan returns the same triangle/windup for every item;
///   PLAN-weapon-presentation differentiates them.
struct ArmKeyframes {
    std::array<Vec3<double>, 3> idle_offsets_mm;  // joint_1, joint_2, hand relative to root
    Vec3<double> windup_target_mm;                // effector relative to root
};
[[nodiscard]] constexpr ArmKeyframes armKeyframes(ArmItem item);

/// \brief The arm's pose for `state` at unit `aim_dir` (see Design "Timeline").
/// \pre `aim_dir` is a unit vector.
/// \detail Root as before. Idle = `armKeyframes(state.arm_item).idle_offsets_mm` placed in the
///   heading frame at root. Windup = `posturePath(spec, idle, windup_target, progress *
///   k_arm_spinup_s)`; throw = `posturePath(spec, full_windup, throwOrigin(state, aim_dir),
///   progress * k_arm_throw_swing_s)`; return = `posturePath(spec, release_posture, idle_hand,
///   progress * k_arm_throw_return_s)`. Invariants: segment lengths exact; every segment point ≥
///   `suitRadiusMm + segment_radius` from the capsule axis (all suits, phases, cardinal aims);
///   joints inside the z band `[feet.z + k_arm_pose_z_margin_mm, feet.z + suitHeightMm −
///   k_arm_pose_z_margin_mm]`; while idle, every joint within `suitRadiusMm + 50 mm` of root
///   laterally. At `k_throw` progress 1 the hand is within `k_arm_chain_target_tolerance_mm` of
///   `throwOrigin(state, aim_dir)` for every suit and cardinal aim.
[[nodiscard]] inline ArmPose armPose(PlayerState const& state, Vec3<double> const& aim_dir);
```

## Acceptance criteria

- `//src/unbound/physics:arm_chain` exists, depends on `core` only, and `scripts/dependency-graph.sh --check` is green.
- `postureViolation`, `solvePosture`, `advancePosture`, `posturePath` behave per their Doxygen; `arm_chain_test.cc` covers the test contract below.
- `ArmPose` has `joint_1`/`joint_2`; no `elbow` remains anywhere (`grep -rn '\.elbow' src tools` empty).
- `k_arm_segment_length_mm == 300`; the two-link keyframe/hint constants are deleted.
- `arm_pose_test.cc` pins: exact segment lengths; capsule clearance; z band; idle lateral fold; hand at `throwOrigin` at release; the idle posture equals the keyframe triangle within 1 mm; continuity — the hand moves < 60 mm between successive progress samples 0.05 apart within any phase.
- Both renderers draw 3 segments + 4 spheres; `tools/scene_viewer/scenes/arm_a_throw.sh` (and the other `arm_*` scenes) still run; `heldFlagPose` unchanged in signature and still anchors at `.hand`.
- `bazel test //...` green; `replay_test` byte-identical (no sim change).

## Test contract

- `postureViolation`: (a) a straight chain along `rest_direction` → `k_none`; (b) one segment 1 % too long → `k_segment_length`; (c) segment 1 rotated past the cone → `k_root_cone`; (d) turn at joint_1 of `bend_max + 1°` → `k_bend_joint_1`; (e) same at joint_2 → `k_bend_joint_2`; (f) the enum-order rule: a posture violating both length and cone reports `k_segment_length`.
- `solvePosture`: (a) reachable target inside the limits → effector within tolerance, `k_none`; (b) target beyond Σ lengths → effector on the reach sphere within tolerance along the base→target direction (with a straight chain being viable), `k_none`; (c) a target requiring a turn > `bend_max` → `k_none` and effector strictly farther than the tolerance (the limit binds); (d) determinism: two calls, same inputs → identical bytes; (e) the hint's own violations do not leak (a violating hint still yields `k_none`).
- `advancePosture`: (a) `dt` small → every segment direction rotated ≤ `max_rate * dt` (+1e-9) from `from`; (b) `dt` huge → equals `solvePosture` result within 1e-6 mm; (c) result `k_none`; (d) precondition `dt <= 0` is a programming error (document as assert; the tester does not exercise it).
- `posturePath`: (a) `elapsed 0` → `from` exactly; (b) effector distance to target non-increasing over a 0..0.5 s sweep in 0.01 s steps; (c) `posturePath(x, t1+t2)` equals `posturePath(posturePath(x, t1), t2)` when `t1` is a multiple of `k_arm_chain_step_s`.
- `armPose`: the invariants listed under Acceptance, over all three suits, four cardinal aims, all phases at progress {0, .25, .5, .75, 1}; the near-vertical aim is finite (existing carve-out).
- Smoke: a `PlayerState` with `arm_charge_ns = k_arm_spinup_ns` (full windup) then cooldown-driven throw → hand leaves the idle triangle, passes above the root's z during the swing, and ends at `throwOrigin`.
- Must not be tested: the keyframe numbers themselves, FABRIK's iteration count, the exact intermediate joint positions along a path (only the invariants and monotonicity).

## Playtest steps

1. `./play`, any map, third person (Z), grenade arm: idle — the arm is folded behind the back as a flat triangle, no segment intersects the body; from directly behind the two lower joints sit left and right of the spine. Wrong: a segment through the capsule, or the triangle sticking out sideways past the shoulders.
2. Hold F for 0.5 s: the hand rises above and behind the right shoulder in one smooth motion (no pop at the start or the end). Release: the swing passes over the shoulder and the grenade leaves from the hand. Wrong: the hand teleports, or the grenade appears away from the hand.
3. Repeat on the Heavy: the arm keeps the same segment lengths (it does not scale with the suit) and still clears the body.
4. Carry a flag (`dangerous_crossing_t2`, ctf): the pole still starts at the hand; the first-person framing is judged in PLAN-weapon-presentation, not here.

## Sequencing

1. Add `physics/arm_chain.hpp/.cpp` + `arm_chain_test.cc` + BUILD target (`core` dep only). Build + test green; nothing uses it yet.
2. Rewrite `arm_pose.hpp` on the chain (new `ArmPose` fields, `armKeyframes`, `k_utility_arm_spec`, constants), update `arm_pose_test.cc`. The tree is red until step 3 — do steps 2 and 3 in one commit.
3. Update every `.elbow` consumer (both renderers' arm drawers, scene viewer) to draw joint_1/joint_2. `bazel build //... && bazel test //...`.
4. Re-shoot the `arm_*` scene-viewer scenes for the art critic (`tools/scene_viewer/scenes/arm_a_throw.sh`, `arm_b..f`).

Cannot run in parallel with PLAN-weapon-presentation (same files); disjoint from plans 2–5.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`arm_chain` → `core` only).
- [x] Simulation invariants hold (no sim change; `throwOrigin`/spawn untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
