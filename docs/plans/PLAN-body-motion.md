# PLAN-body-motion: the head follows the look, the body leans in the air and crouches on skis

Status: ready (restart after developer decisions D15, see "Developer decisions 2026-09-30"; first attempt STOPPED 2026-09-30 at the plan's fallback 3 before any code: the torso rule cannot meet blocking criterion 12, see ISSUES "Body-motion stopped" and run log 2026-09-30-body-series O4; worktree `agent-af1333a541be4fb52` kept for its probes. Before the stop: ready, start only after PLAN-movable-rig and PLAN-steep-aim-standoff are merged)
High pair: yes (three values are found by search against clearance and reach tests; the tempting shortcut is loosening a test)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "we shall add better looking-animations (looking straight up and down are core gameplay mechanics and in the current rigid setup are not possible without clipping), walking, ski-crouch, jet-lean, ski-attached to surface (walls etc.)"
- "Animations could be disabled for weaker pcs."
- Body drift, asked and answered 2026-09-30: "Small, presentation only": "Jet lean pivots at the shoulder line, so head and shoulders stay put and the legs trail behind. Ski crouch lowers the shoulders by at most about 8 % of the suit height (150 to 180 mm) with bent knees and a forward-leaning torso; the arms absorb the difference. No simulation change."
Concept sources: `csvs/unbound - armors - public summary.csv` rows "skiing-boots / modes": "when omnidirectional: round glowing 'shild' below feet, when directional narrowing to ellipsoid"; "thrusters / general": "build into armor ... main parts in legs and left/right back of the upper body".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A suit's body reacts to what its player does: the head turns up and down with the look, the torso leans back when looking up, the whole body leans into its flight direction with the legs trailing, and the knees bend on skis.
Until now the body is a statue that only moves its arms, which is the second thing a first-time viewer notices after the boxes.
All of it is presentation: the camera, the hit capsule and every firing point stay where the simulation puts them, and a graphics setting turns it off.

## Scope

- In:
  - `BodyMotion::drop` and bent legs in `torsoSkeletonPose` (feet stay planted).
  - `src/unbound/animation/body_motion_drive.hpp` (`:body_motion_drive`): the target motion from state, its smoothing over presentation time, the per-agent memory.
  - Both renderers resolve one motion per drawn suit per frame and pass it to every pose call of that suit.
  - `graphics` config key `body_motion` (`on` | `off`), `FrameScene::body_motion`, scene viewer flag `--body-motion`.
  - Clearance and reach promises for the motions the target function can produce.
- Out (non-goals and follow-ups):
  - Walking, a stride, foot placement on slopes, aligning the body to a wall or structure it rides: the next plan.
  - No simulation change: nothing under `src/unbound/physics/` or `unbound/` is modified.
  - No torso lean toward the gun when looking down, and no forward torso lean in the ski crouch (see "Design": both put the chest or head into the held gun). This narrows the developer's "forward-leaning torso"; recorded under "Out of scope / follow-ups".
  - No reach promise for the robotic arms under motion (they stretch toward their target as today when it is out of reach).
  - No per-suit or per-player animation style.

## Current state

- `animation/body_motion.hpp` (PLAN-movable-rig): `BodyMotion {root_pitch, root_roll, torso_pitch, head_pitch}`, `torsoSkeletonPose(state, aim_dir, motion)`; every pose function takes `BodyMotion const& motion = {}`; every caller passes zero.
- `animation/arm_chain.hpp`: `solveTwoBone(root, target, l1, l2, hint)`.
- `physics/state.hpp` `AgentBody`: `velocity` (mm/s), `grounded`, `structure_supported`, `wall_supported`, `skiing` ("grounded, ski held, past the leg-drive gate").
- `physics/weapon_pose.hpp`: `WeaponAim` (`frame`, `target`), `weaponAimOf`.
- Renderers: `render/renderer3d_impl.cpp` draws each agent and the ego through `render::addSuitBody`, `addThrusters`, `addWeaponBoxes`, `addArm`, `addCarrierArms`, `addFirstPersonArms` and keeps `m_ski_dish_hold` (per-agent presentation memory, pruned once per frame); `render/renderer.cpp` is the 2D counterpart; `render/entity_effects.cpp` `wristAnchoredBeam` re-anchors laser beams on the drawn wrist box.
- `render/ski_dish.hpp`: `SkiDishHold`, `resolveSkiDish`, `pruneSkiDishHold`: the precedent for presentation memory keyed by agent id.
- `render/renderer_api.hpp` `FrameScene`: `pose_ns` (the time every pose draws at), `suit_model`, `ego`, `ego_has_body`, `agents`.
- Config: `config/game_config.hpp` `suit_model`, `config/game_config_fields.cpp` (`EnumField{&GameConfig::suit_model, {"body", "capsule"}}`), `configs/default.graphics.cfg`, `app/main.cpp` (`scene.suit_model = ...`), `tools/scene_viewer/scene_script.cpp` (`--suit-model`).
- `firingWeaponPose`'s clearance contract (PLAN-steep-aim-standoff): hand-held classes clear the upright body at view pitches -89 to +89.
- STATUS.md sections of the plans above. No ISSUES.md entry is closed.

## Developer decisions 2026-09-30 (run log 2026-09-30-body-series D15; supersede the sections they name)

The first implementation attempt stopped at fallback 3 before any code (ISSUES "Body-motion stopped" has the measurements; the probes are in `.claude/worktrees/agent-af1333a541be4fb52/.handover/`). The developer decided:

1. Torso rule (supersedes the `torso_pitch` row of "The target motion", `k_torso_look_back_share` in "Numbers", fallback 2 and the matching Doxygen in the API sketch): the torso leans forward toward the look in both directions, `torso_pitch = |theta| * share(sign(theta))` about the shoulder line, with one share for looking down and one for looking up, each found by search (start from the probe's 30 degrees at straight down and 20 at straight up; 10 each way already holds the right hand everywhere but the light thumper) against the clearance promises A-C and the reach promise D. The up share is the smallest that satisfies every promise; the down share follows the developer's "lean toward the look both ways" at 30 degrees at straight down (orchestrator D16: the smallest-share search gave 0, which contradicts the decision). Criterion 12 applies with body motion on; `body_motion = off` keeps today's upright behaviour (D17). The head rule and everything else in "The target motion" stay.
2. The left-hand steady check, the reload clamp and the laser wrist target `W` in `humanArmPoses` are measured from the posed left shoulder, not the rest shoulder (Movable-rig follow-up 3). This is a `humanArmPoses` behaviour change inside this plan's scope.
3. The left steadying hand may let go at steep pitch: beyond a measured pitch range per suit and gun it takes its non-steadying pose (whatever `humanArmPoses` already does when the steady check fails). The ranges are measured after decisions 1 and 2, documented in `humanArmPoses`' Doxygen and pinned by a test so they cannot shrink. Criterion 12's left-hand half is narrowed to this; its right-hand half stays blocking at every pitch.
4. The held gun's roll below about -87 degrees (`firingWeaponPose`, physics) is out of scope: criterion 9 stands; it is filed in ISSUES for a separate small physics plan. Pitches below -87 are excluded from the left-hand ranges of decision 3 only.
5. Side view with the target behind the view is not in criterion 12. `HumanArmReachTest` sets `state.look.view_yaw` to the view's yaw (first and third person), and its ranges (`gripHeldPitchRangeDeg`) widen to the full -89..+89 for every hand-held gun but the ball launcher; the reach paragraph of `firingWeaponPose` is restated to match (Doxygen only, the one physics edit allowed).

Fallback 3 now reads: A-C fail at some pitch, D fails, or a share reaches 45 degrees: stop and report as before.

## Design

### The target motion

`bodyMotionTarget(state, aim)`, pure. With `z = aim.frame.z` and `theta = asin(clamp(z, -1, 1))` (the aim's pitch), `h = detail::headingBasis(aim.frame)`, velocity `v` in mm/s:

| Field | Target | Why |
|---|---|---|
| `torso_pitch` | `-max(0, theta) * k_torso_look_back_share` | looking up leans the torso back, away from the gun standing in front of it; looking down leaves it upright, because bending forward would move the chest into the gun |
| `root_pitch` | airborne: `k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`; else 0 | flying forward leans forward about the shoulder point, legs trailing |
| `root_roll` | airborne: `k_air_lean_max * clamp(dot(v, h.right) / k_air_lean_full_speed, -1, 1)`; else 0 | flying sideways leans into it |
| `drop` | `crouchDrop(suit)` while `state.body.skiing`; else 0 | bent knees on skis |
| `head_pitch` | `clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) + torso_pitch + root_pitch` | the head's world pitch is the clamped share of the look, whatever the torso and root do under it |

Airborne: none of `grounded`, `structure_supported`, `wall_supported` is set.

### Drop and legs

`BodyMotion` gains `Length drop` (zero at rest, never negative). In `torsoSkeletonPose`, after the root transform `T`:
- every bone but the six leg bones is moved by `-T.up * drop`;
- each hip (thigh origin) moves with the pelvis; each foot bone keeps `T`'s frame and origin (the ankle stays planted);
- the knee is `solveTwoBone(hip, ankle, thigh length, shin length, T.forward)` (lengths: the rest distances hip to knee and knee to ankle), so the knee bends forward;
- the thigh's axes are `T`'s turned by the shortest rotation that takes its rest direction (hip to knee) onto the posed one, the shin's likewise (knee to ankle); the rule and its degenerate cases are `posedSkeleton`'s arm rule.

With `drop == 0` the legs are exactly the rest legs under `T`.

### Smoothing and memory

`approachBodyMotion(current, target, elapsed_ns)`: every field moves toward its target by the share `1 - exp(-elapsed_ns / k_body_motion_time_constant_ns)`; `elapsed_ns <= 0` returns `current`.

`BodyMotionHold`: an `unordered_map` from `agent_id` to `{BodyMotion motion, std::int64_t last_ns, bool seen}`, owned by each render backend beside its ski dish memory, never by the simulation.

`resolveBodyMotion(hold, state, aim, pose_ns)`: no entry, or `pose_ns < last_ns`, or `pose_ns - last_ns > k_body_motion_snap_ns`: the entry becomes the target (a new agent, a respawn after a gap, a replay seek). Otherwise the entry's motion becomes `approachBodyMotion(entry, target, pose_ns - last_ns)`. It sets `last_ns = pose_ns`, marks the entry seen and returns its motion.
`heldBodyMotion(hold, agent_id)`: the entry's motion, or the zero motion when there is none. It changes nothing.
`pruneBodyMotionHold(hold)`: drops entries not resolved since the last call, clears the mark on the rest.

Time is `FrameScene::pose_ns`, the simulation time poses draw at: a stopped time scale freezes the motion, a slow one slows it, and the scene viewer's pictures do not depend on its frame rate.

### Renderers

Per frame, in each backend:
1. When `scene.body_motion` is true: `resolveBodyMotion` once for the ego (when `ego_has_body`, with the ego's aim) and once for every entry of `scene.agents` (with `weaponAimOf(agent.state)`), before anything is drawn.
2. Every pose and entity-effect call for a suit passes `heldBodyMotion(hold, agent_id)`; when `scene.body_motion` is false, the zero motion.
3. `pruneBodyMotionHold` after the last suit is drawn.

`render/entity_effects.hpp`: `addSuitBody`, `addFirstPersonArms`, `addThrusters`, `addWeaponBoxes`, `addArmWeaponBox`, `addArm`, `addCarrierArms`, `addHeldPlaceable`, `addHeldThrowable` and the gripper draws gain a required `BodyMotion const& motion` parameter (no default, so no call site can forget it) and forward it. `wristAnchoredBeam` gains `BodyMotionHold const& hold` and reads each agent's motion through `heldBodyMotion`, so a laser beam starts on the box exactly as drawn. The 2D routines in `renderer.cpp` likewise.
First person draws the ego's arms with the ego's motion like every other view.

### Setting

- `GameConfig::body_motion` (`std::string`, default `"on"`), declared like `suit_model`: `{"body_motion", ConfigSection::k_graphics, EnumField{&GameConfig::body_motion, {"on", "off"}}}`; one line `body_motion = on` in `configs/default.graphics.cfg`.
- `FrameScene::body_motion` (`bool`, default `true`), set in `app/main.cpp` next to `suit_model`; applied live.
- Scene viewer: `--body-motion on|off`, default `on`; any other value is the parse error `unknown --body-motion '<v>'`.
- No key binding (KEYS.md unchanged).

### Files and dependency direction

- `animation/body_motion.hpp`: the `drop` field and the leg rule; `:body_motion` gains the dep `:arm_chain` (core only).
- New `animation/body_motion_drive.hpp`, target `:body_motion_drive` (header-only; deps `:body_motion`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/common:suit`, `//unbound/modelling:suit`).
- `render:entity_effects`, `render:backend_2d`, `render:backend_3d` gain the dep `//src/unbound/animation:body_motion_drive` (package edges exist). `render:api` gains one `bool`; no new edge.
- No thread change (the memory lives on the render thread with the ski dish memory), no wire or map change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_head_look_share` | 2/3 | `body_motion_drive.hpp` | engineering: the eyes do the rest |
| `k_head_look_limit` | 50 degrees | same | engineering: a helmeted neck's range |
| `k_torso_look_back_share` | 1/9 (10 degrees at straight up) | same | engineering |
| `k_air_lean_max` | 15 degrees | same | engineering; bounded by the clearance promise below |
| `k_air_lean_full_speed` | 20 m/s | same | engineering: 72 km/h, a moderate flight speed |
| `k_body_motion_time_constant_ns` | 120 ms | same | engineering: settles in about a third of a second |
| `k_body_motion_snap_ns` | 1 s | same | engineering: longer gaps are not continued |
| `k_crouch_drop_cap_percent` | 8 | same | developer, 2026-09-30: "at most about 8 % of the suit height" |
| `crouchDrop(suit)` | per suit, found by rule | same | the rule below |

`crouchDrop(suit)` is the largest multiple of 10 mm, at most `describe(suit).height * k_crouch_drop_cap_percent / 100`, for which promises B and D below hold. The coder finds it by starting at the cap and lowering by 10 mm while a promise fails, and writes the three values into a table indexed by suit with a Doxygen line naming the limiting weapon and pitch. All angle and time values are first values to be judged in play; tests must not pin them.

### Promises under motion

For every suit and every side arm, small and medium gun it can carry, with the body posed by `posedBodyPartPoses(state, aim, now, bodyMotionTarget(state, aim))` and the clearance meaning of `firingWeaponPose`'s contract (no point of a weapon part but the trigger box strictly inside a body part other than the holding arm's):

- A. Standing (grounded, not skiing), view pitches -89 to +89.
- B. Skiing, view pitches -45 to +45.
- C. Airborne at any horizontal velocity, view pitches -45 to +45.
- D. In A, B and C the right hand reaches the held gun's grip (the wrist target is within `upper_arm_length + forearm_length` of the posed right shoulder).

### Fallbacks

1. C fails: lower `k_air_lean_max` in steps of 5 degrees, not below 5.
2. A fails at an upward pitch: set `k_torso_look_back_share` to 0; if it still fails, lower `k_head_look_limit` in steps of 10 degrees, not below 20.
3. A fails at a downward pitch, D fails in A, or a bound above is reached: stop and report the suit, weapon, pitch and overlap or missing reach. Do not edit a clearance relation, exempt a weapon or narrow a pitch range.

Whatever was applied goes into the constant's Doxygen and the handover.

### Public API sketch

```cpp
// src/unbound/animation/body_motion.hpp  (added field; changed paragraph)

struct BodyMotion {
    double root_pitch = 0.0;
    double root_roll = 0.0;
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    /// How far the body above the legs is lowered along its own up axis, the feet staying planted
    /// and the knees bending forward. Zero at rest.
    Length drop{};
    constexpr bool operator==(BodyMotion const&) const = default;
};
```

`torsoSkeletonPose`'s `\pre` gains: "`0 <= motion.drop`, and `motion.drop` below the rest distance from hip to ankle." Its `\detail` gains:

```cpp
///   - Drop: with `d = motion.drop`, every bone but thighs, shins and feet is moved by `-T.up *
///     d` after the rules above. Per side: the thigh's origin (the hip) moves with the pelvis; the
///     foot keeps `T`'s frame (origin and axes, the ankle planted); the shin's origin (the knee)
///     is the joint of `solveTwoBone(hip, ankle, a, b, T.forward)` with `a`, `b` the rest
///     distances hip to knee and knee to ankle. The thigh's axes are `T`'s turned by the shortest
///     rotation taking its rest direction (hip to knee under `T`) onto the posed one; the shin's
///     likewise (knee to ankle); when the two directions differ by less than 1e-12 the axes are
///     exactly `T`'s.
///   Consequences of a drop: `|knee - hip| == a` and `|ankle - knee| == b` (1e-6 mm); the knee is
///   ahead of the line hip to ankle along `T.forward`; both feet are where they are without the
///   drop; the head, chest and pelvis origins are `d` lower along `T.up`; with `d == 0` the leg
///   bones are exactly the rest legs under `T`.
```

```cpp
// src/unbound/animation/body_motion_drive.hpp

/// \brief The knee-bend drop of a skiing `suit`.
/// \pre `suit` valid.
/// \detail A multiple of 10 mm, greater than 0 and at most `describe(suit).height *
///   k_crouch_drop_cap_percent / 100`: the largest such value for which, skiing at view pitches
///   -45 to +45 degrees, no side arm, small or medium gun the suit can carry enters the posed body
///   and the right hand reaches its grip (promises B and D of PLAN-body-motion).
[[nodiscard]] constexpr Length crouchDrop(suit::SuitType suit);

/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre `aim.frame` unit; `state.suit_type` valid.
/// \detail With `theta = asin(clamp(aim.frame.z, -1, 1))`, `h =
///   detail::headingBasis(aim.frame)`, `v = state.body.velocity` and "airborne" meaning none of
///   `body.grounded`, `body.structure_supported`, `body.wall_supported` is set:
///   - `torso_pitch = -max(0, theta) * k_torso_look_back_share` (never positive).
///   - `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`
///     when airborne, else 0; `root_roll` the same with `h.right`. Vertical velocity has no
///     effect.
///   - `drop = crouchDrop(state.suit_type)` when `body.skiing`, else 0.
///   - `head_pitch = clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) +
///     torso_pitch + root_pitch`, so the head bone's `forward` of `torsoSkeletonPose(state,
///     aim.frame, result)` has the world pitch `clamp(theta * k_head_look_share, ...)` whenever
///     `root_roll == 0`.
///   A level aim on the ground without skis gives the zero motion. Depends on `state` only through
///   `suit_type`, `body.velocity` and the four body flags. Pure.
[[nodiscard]] inline BodyMotion bodyMotionTarget(PlayerState const& state, WeaponAim const& aim);

/// \brief `current` moved toward `target` over `elapsed_ns` of presentation time: every field `f`
///   becomes `f_current + (f_target - f_current) * (1 - exp(-elapsed_ns /
///   k_body_motion_time_constant_ns))`.
/// \detail `elapsed_ns <= 0` returns `current`. Every field stays between its current and its
///   target value; two steps of `a` and `b` equal one step of `a + b` (1e-9 relative).
[[nodiscard]] inline BodyMotion approachBodyMotion(BodyMotion const& current,
                                                   BodyMotion const& target,
                                                   std::int64_t elapsed_ns);

/// \brief One agent's motion memory: its smoothed motion, the pose time it was last resolved at,
///   and whether it was resolved since the last prune.
struct BodyMotionHoldEntry {
    BodyMotion motion{};
    std::int64_t last_ns = 0;
    bool seen = false;
};

/// \brief The presentation-only motion memory of every drawn agent, keyed by `agent_id`. Lives
///   in a renderer, never in the simulation.
using BodyMotionHold = std::unordered_map<std::uint64_t, BodyMotionHoldEntry>;

/// \brief Advances `state.agent_id`'s entry of `hold` to `pose_ns` and returns its motion.
/// \pre as `bodyMotionTarget`.
/// \detail With `target = bodyMotionTarget(state, aim)`: when there is no entry, or `pose_ns <
///   entry.last_ns`, or `pose_ns - entry.last_ns > k_body_motion_snap_ns`, the entry's motion
///   becomes `target`; otherwise `approachBodyMotion(entry.motion, target, pose_ns -
///   entry.last_ns)`. Then `last_ns = pose_ns`, `seen = true`. A second call with the same
///   `pose_ns` leaves the motion unchanged.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns);

/// \brief `agent_id`'s motion in `hold`, or the zero motion when it has no entry. Changes nothing.
[[nodiscard]] inline BodyMotion heldBodyMotion(BodyMotionHold const& hold, std::uint64_t agent_id);

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark on
///   the rest. Call once per frame after the last suit is drawn.
inline void pruneBodyMotionHold(BodyMotionHold& hold);
```

```cpp
// src/unbound/render/renderer_api.hpp  (FrameScene, added field)

    /// Whether suit bodies move this frame (`graphics` config `body_motion`, applied live). When
    /// false every suit is posed with the zero `BodyMotion`: the head, torso and legs hold their
    /// rest pose and only the arms move.
    bool body_motion = true;
```

Scene script (`tools/scene_viewer/scene_script.hpp`, `SceneScript`): `bool body_motion = true;` with the Doxygen "`--body-motion on|off`: `FrameScene::body_motion`; any other value is the parse error `"unknown --body-motion '<v>'"`. Defaults to on."

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. Standing at a level aim, every pose equals its zero-motion pose.
2. Looking up, the head's forward axis rises and the chest's top moves back; looking down, the head's forward axis falls and the chest does not move.
3. Airborne with forward velocity, the body is turned about the shoulder point with the feet behind; with sideways velocity it rolls toward that side; on the ground it is upright.
4. Skiing, the pelvis, chest and head are `crouchDrop(suit)` lower, both feet are where they stand without the crouch, and both knees are ahead of the hip-to-ankle line.
5. Promises A to D hold; `crouchDrop(suit)` is positive, a multiple of 10 mm, at most 8 % of the suit height, and 10 mm more breaks promise B or D or exceeds the cap.
6. The held gun's box, `muzzlePoint`, `throwOrigin` and the camera do not depend on the motion.
7. With `body_motion = off` (config or `--body-motion off`) every picture equals the picture before this plan.
8. A laser beam starts on the wrist laser box as drawn, in every view, while the body moves.
9. Nothing under `src/unbound/physics/` or `unbound/` is modified; `replay_test` passes.
10. `bazel build //...`, `tools/run_tests.sh` (including `config/default_config_files_test`) and `scripts/dependency-graph.sh --check` pass; no edge line is added to `scripts/dependency_rules.txt`.
11. Pictures at 1280x720 and 1920x1080, side view, each suit with its largest hand-held gun: standing at pitches -89, -45, 0, +45, +89; skiing at 0; airborne at full forward speed and at full sideways speed (front view for the roll). In each the gun is outside the body, the hands are on it, the pack and stowed guns sit on the back, and the feet of the skiing suit are on the ground.
12. Blocking (developer, 2026-09-30, run log 2026-09-30-body-series D9, extended by D14, narrowed for the left hand by D15 decision 3 above): PLAN-steep-aim-standoff landed (`a6a594f`) with the right hand leaving the grip at steep pitch (grip held only over [-80, +89] for pistol and shotgun and [-79, +52] for the thumper on the side-arm carrier, [-80, +76] on the small and medium carriers; worst miss 94 mm), and the heavy's left steadying hand dropping off the chaingun M at +60 while back on it at +89; this plan restores both: at every pitch from -89 to +89 degrees the right hand is on the grip, and the left hand holds its steadying target wherever it does at level aim, of every hand-held gun (`HumanArmReachTest` over that full range, no weapon exempt except the ball launcher, which never blocks). This plan is not mergeable while any hand-held gun other than the ball launcher is out of the hand.

## Test contract

Relations only; no angle, time or drop as a literal.

- `torsoSkeletonPose` with a drop (`//src/unbound/animation:body_motion_test`), per suit: the documented consequences; a drop combined with a root pitch keeps the segment lengths and plants the feet at their root-transformed rest places; zero drop equals the PLAN-movable-rig result exactly; boundary: a very small positive drop gives finite frames with the knee still ahead. A negative drop or one at or above the hip-to-ankle distance is undefined, not tested.
- `crouchDrop` (`//src/unbound/animation:body_motion_drive_test`): positive; a multiple of 10 mm; at most the cap; criterion 5's minimality (through the promise helpers the clearance tests already use).
- `bodyMotionTarget`, per suit:
  - input classes for the look: down, level, up, and the pitch beyond which the head clamp applies on both sides; `torso_pitch` is zero for level and downward looks and strictly negative and monotone for upward ones; the head bone's world pitch relation;
  - classes for the body flags: each of `grounded`, `structure_supported`, `wall_supported` alone suppresses the lean; none set gives it;
  - velocity: zero, forward, backward, left, right, and beyond the full speed (clamped, equal to the value at full speed); vertical velocity alone gives no lean;
  - `skiing` on and off;
  - a level aim on the ground without skis is the zero motion;
  - fields of `state` other than the documented ones do not change the result (one spot check: a different loadout and arm state).
- `approachBodyMotion`: zero and negative elapsed; monotone approach per field; never past the target; the composition property; a very long elapsed time reaches the target within 1e-9.
- `resolveBodyMotion` / `heldBodyMotion` / `pruneBodyMotionHold`: a first call snaps to the target; a second call later approaches; the same `pose_ns` twice is idempotent; an earlier `pose_ns` snaps; a gap beyond the snap time snaps; two agents are independent; an unresolved agent is dropped by the second prune and `heldBodyMotion` then gives zero; `heldBodyMotion` does not create an entry.
- Promises A to D (`//src/unbound/animation:weapon_clearance_test`, `:human_arm_pose_test`): as stated, pitches in steps of at most 5 degrees; airborne at zero, full forward, full backward and full sideways velocity.
- Config (`config/` tests): the key parses `on` and `off`, rejects another word, round-trips, and the default file contains it.
- Scene script (`tools/scene_viewer:scene_script_test`): the flag's two values, the default, the error text.
- Renderer wiring is not unit-tested; criteria 7, 8 and 11 cover it by pictures.
- Smoke scenario: for each suit a world from `testing/map_fixtures.hpp` stepped through `stepWorld`: the agent jets up and forward, flies, lands and skis. A `BodyMotionHold` is resolved at every tick with `pose_ns` the tick time. While airborne with forward speed the returned `root_pitch` becomes positive and grows toward its target; after landing it decays toward zero without changing sign; while `skiing` the `drop` rises toward `crouchDrop`; the held gun's box never depends on the motion; every frame of `posedSkeleton` is orthonormal.
- Must not be tested: the constants' values, how many ticks a transition takes, picture content, the robotic arms' reach under motion.

## Playtest steps

1. `./play`, third person (Z), each suit. Look slowly from straight down to straight up.
   - Correct: the head follows, further than the torso; looking up the torso leans back a little; the gun never enters the body.
   - Wrong: the head snapping, the visor pointing away from the look, the neck detached.
2. Jet up and fly forward, then strafe in the air, then land.
   - Correct: the body leans into the flight with the legs behind, returns upright within a moment of landing.
   - Wrong: the pack, stowed guns or thrusters left behind; the body pivoting about the feet; a pop on landing.
   - Over-corrected: the suit lying flat in the air or swinging like a pendulum on every small velocity change.
3. Ski down a slope: the knees are bent, the feet stay on the dish, the gun stays level in the hands.
4. First person: the view does not move with any of it; the arms shift slightly when the body crouches or leans. Note any shiver of the arms or the gun.
5. Settings: set `body_motion` to off in the graphics settings while playing; the bodies go rigid at once; on again, they move.
6. Slow time (numpad minus): the body motion slows with it; stopped time freezes it.
7. Heavy with a large weapon, skiing and flying: watch the large arm on the weapon's trigger. Note the pitch and state if it visibly lets go.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `BodyMotion::drop` and the leg rule in `torsoSkeletonPose`; tests.
2. `body_motion_drive.hpp` with every function and constant, `crouchDrop` returning the cap for now; tests except the promises.
3. Promises A to D as tests; find `crouchDrop` per suit; apply fallbacks if needed.
4. Config key, `FrameScene::body_motion`, `main.cpp`, the default config file, the scene viewer flag.
5. `entity_effects` signatures and the 3D backend (resolve pass, per-suit motion, prune, `wristAnchoredBeam`); then the 2D backend.
6. Gates; pictures.

Steps 1 to 3 touch only `src/unbound/animation/`; step 4 only config, app and tools; step 5 only render. Step 4 can run in parallel with steps 1 to 3.
Not parallel with any plan that edits `render/entity_effects.*`, the two renderer files or `animation/body_motion.hpp`.
The art critic judges criterion 11's pictures after the reviewer.

Orchestrator write-back: MAP.md (`animation`: `:body_motion_drive`; `render`: the backends' motion memory), STATUS.md, PLAYTEST.md (the seven steps), ISSUES.md (the robotic arms' reach under motion as an open item if playtest step 7 finds it).

## Out of scope / follow-ups

- The developer's "forward-leaning torso" in the ski crouch is not done: with the gun fixed at the simulation's firing point, a torso bent forward puts the head into a level-held medium gun. It needs either a lower firing point while skiing (a simulation change the developer declined for now) or a gun-aware torso pose; decide after seeing the knee-only crouch.
- Walking and a stride; feet on slopes; the body aligned to a wall or structure it rides (`attach_normal`): the next plan.
- The shoulder-mounted weapons and the robotic arms under motion: measure, then decide.
- A recoil kick, a landing dip, a hit flinch: natural next fields of `BodyMotion`.
- Death debris starts from the posed parts with the motion of the moment.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:body_motion_drive` depends on `:body_motion` only within animation).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes; the memory is presentation state on the render thread, keyed by presentation time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
