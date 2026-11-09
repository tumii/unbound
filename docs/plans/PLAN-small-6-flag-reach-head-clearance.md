# PLAN-small-6-flag-reach-head-clearance: the arm reaching for a flag goes over the head

Status: ready
Pair: normal (one new pose rule in one module, relation tests whose pins move, a probe-picked constant)
Backlog source: docs/backlog/list-of-small-changes.md, line 8: "when reaching for flag sometimes the arm clips head (you look into it, but is also seen from 3d) -> animation shall lift the arm so it clears the head"
Concept sources: none (presentation pose; no sheet row on arm animation).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

While a suit reaches for a flag or pulls a grabbed one in, its utility arm no longer passes through its own helmet. Today the reach is a straight arm from a root behind the head toward the flag. It cuts the helmet by 130 to 176 mm: in first person the camera sees the arm's inside, and in third person the helmet is visibly cut.

The new reach goes over the head:
- the arm rises into the flag-carry pose (segments 1 and 2 straight up), and the hand segment swings over the helmet to point toward the flag, over it while the flag is ahead and low;
- it no longer touches a flag ahead, because the grab radius (1500 mm) is larger than the 800 mm arm for gameplay reasons;
- the flag flies to the hand on its own path ("magnetic"), which `heldFlagPose` already draws independently of the arm.

## Scope

- In:
  - the two flag poses of the utility arm: the approach reach of an `armCanHandleFlag` item and the pull-in of a grabbed flag;
  - every suit, every view pitch in [-80, +45] degrees, every bearing;
  - approach distances `d` in (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`), pull-ins from any grab distance;
  - flag heights `|dz| <= k_flag_grab_half_height_mm / 2` (1500 mm) promised;
  - the comment of `tools/scene_viewer/scenes/rig_f_flag_reach.sh`.
- Out:
  - `|dz|` above 1500 mm up to the grab's 3000 mm: not promised;
  - the flag-carry pose itself. It is inside the light's and medium's helmet when looking level to up (probe 3 in "Probe results"); the new reach is never deeper than it, but fixing it is a follow-up;
  - the human arms; the throw (routed through `k_fling_ready`); the flag pole clipping the body; the pull-in path `flagPullInGrip` (the flag still travels along it); the arm root's position; 2D (draws the same chain, has no head);
  - issue `low-26-11-08-04` (reach-weight paragraph): not closed here;
  - `heldFlagPose`'s own copy of the pull-in share formula (`flag_pose.hpp:79`): left as it is.

## Current state (read on `main` 2d7fe01; `arm_reach`, `arm_pose`, `arm_rig`, `flag_pose`, `flag_step` unchanged at 75f9d2c; no file under `src`, `unbound` or `tools` changed since)

- `src/unbound/animation/arm_reach.{hpp,cpp}` (part of target `//src/unbound/animation:pose`):
  - `detail::armReachJoints(root, target, lengths, hint)` (`arm_reach.hpp:52`, body `arm_reach.cpp:15-20`): the two-bone solve, segments 1 and 2 in line. The throw's release pose uses it too (`arm_pose.cpp:137`); it stays.
  - `detail::flagReachJoints(root, grip, lengths, chest)` (`arm_reach.hpp:56-66`, body `arm_reach.cpp:23-27`): `armReachJoints(root, grip, lengths, chest.up)`. It has two call sites:
    - `arm_pose.cpp:169`, the pull-in: `joints = flagReachJoints(root, *grip, lengths, chest)` with `grip = flagPullInGrip(..)`;
    - `arm_pose.cpp:178-183`, the approach: `blend(I, flagReachJoints(..), w)`.
  - `flagPullInGrip` (`arm_reach.hpp:152`, body `arm_reach.cpp:76-140`) computes the share `s = clamp((now - grabbed_at) / k_flag_pull_in_ns, 0, 1)` inline (`arm_reach.cpp:85-87`). `G0 = standingFlagGrip(grabbed_from)`. The path is `G0 -> W1 -> W2 -> G1` with `G1 = FK(k_flag_carry)[3]` on the moved body.
  - `k_flag_reach_lead_mm = 3000 mm` (`:27`), `k_flag_pull_in_ns = 300 ms` (`:41`), `detail::flagReach` (`arm_reach.cpp:43-63`): `w = clamp((k_flag_grab_radius_mm + lead - d) / lead, 0, 1)`.
- `unbound/game/flag.hpp:70,72`: `k_flag_grab_radius_mm = 1500 mm`, `k_flag_grab_half_height_mm = 3000 mm`. The sim grabs on the tick an agent `flagTouches` the flag (`src/unbound/physics/flag_step.cpp:310-343`). So the approach is drawn for `d` in (1500, 4500) mm, and a pull-in can start at any `d <= 1500`.
- The arm: segments 200 / 200 / 400 mm on every suit (`unbound/modelling/suit/suit_geometry.hpp:139-144`), segment radius 35 mm (`:150`). Roots (right, forward, up): light (0, -140, 1465), medium (0, -175, 1615), heavy (230, -150, 1850) mm.
- `armKeyframeDirections` (`src/unbound/animation/arm_rig.hpp:131-217`): `k_flag_carry` is `(0, 0, 1), (0, 0, 1), (0, -1, 0)` (segments 1 and 2 up the chest, the hand straight back); `k_idle` is `(0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1)`.
- `blendArmJoints` (`arm_rig.hpp:240-264`) slerps each segment's direction with `slerpUnit(.., chest.right)`. `slerpUnit` (`src/unbound/animation/arm_chain.hpp:20-31`) takes the great circle; it rotates about the axis argument only for antiparallel ends. Straight back (the carry's hand) and a hand raised `α > 0` above forward are never antiparallel, so the blend between them passes over the top.
- `armPose` (`arm_pose.cpp:92`), idle phase (`:157-185`), as above. In the `k_flag` branch, `carried_presentation` holds `grabbed_from` and `grabbed_at`. The Doxygen (`arm_pose.hpp:203-216`) describes both flag sites; "Body clearance" (`:261-268`) covers `flags` empty only.
- The drawn flag during the pull-in is `heldFlagPose` (`src/unbound/animation/flag_pose.hpp:29-82`). It uses `flagPullInGrip`, not the arm's hand, while the pull-in runs.
- Tests that pin today's reach (`src/unbound/animation/arm_pose_test.cc`):
  - the `reachPose` helper (1069, `armReachJoints(.., (0, 0, 1))`), used by `ArmPoseFlagReachTest.AFlagWithinTheGrabRadiusGivesTheFullReachPose` (1092), `.InsideTheLeadTheArmIsTheIdleBlendedTowardTheReachByTheWeight` (1105), `.TheNearestHandleableFlagIsReached` (1121) and `ArmPoseFlagPullInTest.StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` (1178; its mid-pull expectation at 1211 is `armReachJoints` toward `flagPullInGrip`);
  - `ArmPoseFlagPullInTest.TheHandIsOnTheTravellingFlagWhenItIsWithinReach` (1557): no longer true.
  - `flag_pose_test.cc`, `FlagPullInGripTest` and `FlagPullInGripPathTest` read the grip: unaffected.
- Playtest steps that describe the old reach: `P-ARM-11` ("fully extended at the grab"), `P-ARM-20` ("is on the flag at the grab"); `P-ARM-10` runs `rig_f_flag_reach.sh`.

## Decisions taken

- Developer (2026-11-09): the arm goes over the head. The hand points over the flag, with less forward reach; it need not touch a flag ahead.
- The over-head reach `T(G)` (`flagReachJoints`), in the posed chest frame `Q`:
  - segments 1 and 2 straight up `Q.up` (the carry's); elbow `E = R + Q.up (l1 + l2)`;
  - the hand from `E` toward `G`, its elevation over `Q`'s horizontal raised to at least `φ = α max(0, dot(h, Q.forward))`, with `h` the level direction toward `G` and `α = k_flag_reach_hand_floor_deg = 15` degrees (probe 3).
- Approach: via the carry. `blend(I, FK(k_flag_carry), 2w)` for `w < 1/2`, `blend(FK(k_flag_carry), T(G), 2w - 1)` from `w = 1/2` on. Probe 3 `V15`.
- Pull-in: `blend(T(G0), FK(k_flag_carry), s)`.
  - The reach pose at the grab turns into the carry by the pull-in share, while the flag flies along `flagPullInGrip`'s path and meets the hand at the end.
  - Probe 3 showed that pointing the hand at the travelling grip (`F` rules) jumps up to 771 mm in one 10 ms frame, against today's 454: the grip passes close to the elbow.
  - The blend's hand moves at most `l3 * pi / 30` (42 mm) per 10 ms frame, and its segments 1 and 2 never move. Probe 4 measured 38.4 mm on every suit.
- Clearance promise: no pose of either reach is deeper inside the drawn head and jaw than `FK(k_flag_carry)` at the same aim and motion, and every pose is outside them wherever the carry is.
  - Why not 10 mm everywhere: the carry itself is inside the light's helmet from pitch 0 up and the medium's from +20 up (probe 3 baseline).
  - Segments 1 and 2 of every reach pose at `w >= 1/2` are the carry's.
- Head envelope: the drawn `k_head` and `k_jaw` (`bodyPartPosesOn(state, torso, BodyLayer::k_drawn)`).
- Motion: `bodyMotionTarget(state, aim)` (a standing player) and the zero motion.

## Probe results

- Probe 1 (0f72680, `generated/probe/small-6-probe-output.txt`) and probe 2 (1160028, `generated/probe/small-6-probe2-output.txt`):
  - no elbow hint and no lifted elbow keeps an arm whose hand points at a flag ahead out of the helmet;
  - the deepest sample is always on the hand segment.
- Probe 3 (382958d, `generated/probe/small-6-probe3-output.txt`, source in this plan at 382958d). Sanity: `R0` equals `armPose` with 0 mm joint error on every suit. Worst head+jaw margin in mm over bearings, `d` or time, and `|dz| <= 1500`, at pitches -80 / -45 / -20 / 0 / +20 / +45:

| suit | `FK(k_flag_carry)` (baseline) | today's approach `R0` | approach `V15` | pull-in `F15` | `F15` max step (`R0`) |
|---|---|---|---|---|---|
| light | 29.3 / 24.2 / 9.0 / -8.4 / -32.9 / -61.5 | -130.7 .. -131.9 | = baseline, segment 1 | = baseline | 348.0 (213.8) |
| medium | 43.3 / 38.2 / 22.5 / 3.6 / -23.6 / -55.9 | -148.4 .. -154.6 | = baseline, segment 2 | = baseline | 771.5 (453.5) |
| heavy | 115.6 / 112.2 / 102.2 / 91.4 / 78.2 / 65.8 | -163.6 .. -172.9 | 92.2 / 74.2 / 46.6 / 33.9 / 26.8 / 37.2 | 92.0 / 74.0 / 46.4 / 32.3 / 26.5 / 37.0 | 714.4 (442.6) |

- More from probe 3:
  - The `FK(k_idle)` baseline is above the carry's at every pitch (light 39.1 to 69.8 mm).
  - The direct blends `D15` to `D45` reach -58 to -154 mm: the hand swings forward and down through the face.
  - `V30` and `V45` equal `V15` on the light and medium and are higher on the heavy.
  - `V15` other margins: neck 40.0 / 55.0 / 124.6 mm; yoke+chest -5.0 / -5.0 / -1.8 mm (today -150 / -174 / -216; the root rests on the yoke, a measured residual of the idle as well).
  - Ahead offset of `V15` (hand against the grip direction, pitch 0, flag 1501 mm straight ahead): 13.8 / 18.9 / 26.7 degrees at `dz = 0`, 56.8 / 58.9 / 62.8 at `dz = -1500`.
- Decision rule outcome:
  - (h1) `V15` meets it on every suit: its margin equals `min(10, B)` or is above it at every pitch;
  - (s1) `V` before `D`; (s2) the smallest `α`, so `α = 15`.
  - The pull-in `F` rules fail (h2): max step above 1.5 times `R0`'s (320.7 / 680.3 / 663.9 mm). This led to the blended pull-in above.
- Probe 4 (BASE 75f9d2c, `generated/probe/small-6-4/`): probe 3 with the pull-in rules `B<α> = blend(overHead(G0, α), FK(k_flag_carry), s)`. Sanity passed: `R0` against `armPose` 0 mm on every suit; every `reach` row and the `pull R0` and `F15` rows equal probe 3's; no prober fixes.

| suit | pull-in `B15` head+jaw, pitches -80 / -45 / -20 / 0 / +20 / +45 | `B15` max step (`R0`) |
|---|---|---|
| light | = carry baseline | 38.4 (213.8) |
| medium | = carry baseline | 38.4 (453.5) |
| heavy | 92.1 / 74.0 / 46.5 / 32.3 / 26.5 / 37.1 | 38.4 (442.6) |

- `B15` other margins: neck 40.0 / 55.0 / 124.6 mm; yoke+chest -5.0 / -5.0 / -1.8 mm (the reach's and the carry's own).
- Decision rule (fixed before the run: `B15` if its margin is at least `min(10 mm, carry baseline)` at every pitch and its max step at most 1.5 times `R0`'s, else `B30`): `B15` ships, `α` stays 15.
- Probe 5 (BASE 75f9d2c, `generated/probe/small-6-5/`): probe 4 with the zero motion `BodyMotion{}` instead of `bodyMotionTarget` (the clause's second motion). Sanity passed (`R0` against `armPose` 0 mm on every suit); no prober fixes. With the zero motion every pitch gives the same body, so one value per suit:
  - carry baseline: light -8.4, medium 3.6, heavy 91.4 mm;
  - `V15`: light -8.4, medium 3.6, heavy 33.9 mm; `B15`: light -8.4, medium 3.6, heavy 32.3 mm; `B15` max step 38.4 / 38.4 / 38.3 mm.
  - So both reaches meet the clearance clause with the zero motion as well (the light's and medium's deepest point is the carry's segment 1 or 2).

## Design

- One module, `src/unbound/animation` (target `:pose`). No BUILD change, no new dependency edge.
- `arm_reach.hpp`:
  - new constant `k_flag_reach_hand_floor_deg = 15.0`;
  - new helper `detail::flagPullInShare`;
  - the `flagReachJoints` Doxygen rewritten (sketch below); signatures of existing functions unchanged.
- `arm_reach.cpp`:
  - `flagReachJoints`'s body becomes the over-head reach. It is exactly this function, the probe's `overHead`, with `floor_deg = k_flag_reach_hand_floor_deg` and the degree conversion through `detail::armRadians` (`arm_rig.hpp:104`). Include `arm_rig.hpp` and `<cmath>` directly in `arm_reach.cpp`, both in target `:pose`'s deps already:

    ```cpp
    double const floor_rad = detail::armRadians(k_flag_reach_hand_floor_deg);
    Vec3<Length> const joint1 = root + chest.up * lengths[0];
    Vec3<Length> const elbow = joint1 + chest.up * lengths[1];
    if (magnitude(grip - elbow).numerical_value_in(mm) <= 1e-9) {
        return {root, joint1, elbow, elbow - chest.forward * lengths[2]};
    }
    Vec3<double> const toward = normalized(grip - elbow);
    double const rise = dot(toward, chest.up);
    Vec3<double> const level = toward - chest.up * rise;
    double const level_length = magnitude(level);
    Vec3<double> hand = toward;
    if (level_length > 1e-9) {
        Vec3<double> const h = level * (1.0 / level_length);
        double const floor = floor_rad * std::max(0.0, dot(h, chest.forward));
        if (rise < std::sin(floor)) hand = h * std::cos(floor) + chest.up * std::sin(floor);
    }
    return {root, joint1, elbow, elbow + hand * lengths[2]};
    ```

  - `detail::flagPullInShare(now, grabbed_at)` holds the share expression of `arm_reach.cpp:85-87`. `flagPullInGrip` calls it; its behaviour is unchanged.
- `arm_pose.cpp`, idle phase:
  - pull-in (line 168-170): when `grip.has_value()`, `joints = blend(detail::flagReachJoints(root, detail::standingFlagGrip(carried_presentation.grabbed_from), lengths, chest), joints, detail::flagPullInShare(now, *carried_presentation.grabbed_at))`. Here `joints` is still `FK(k_flag_carry)`; an engaged pull-in implies `grabbed_at` is set. The `grip` value itself is no longer read, only its presence.
  - approach (lines 178-183): with `T = detail::flagReachJoints(root, detail::standingFlagGrip(flags[reach->index].live.position), lengths, chest)`, `C = forward_pose(ArmKeyframe::k_flag_carry)` and `w = reach->weight`: `joints = w < 0.5 ? blend(joints, C, 2.0 * w) : blend(C, T, 2.0 * w - 1.0)`.
- `arm_pose.hpp`, `armPose` Doxygen:
  - the `k_flag` bullet (203-209):
    - "while `flagPullInGrip(..)` is set: `blend(detail::flagReachJoints(R, G0, lengths, Q), FK(k_flag_carry), s)` with `G0 = detail::standingFlagGrip(grabbed_from)` and `s = detail::flagPullInShare(now, grabbed_at)` of that flag's presentation";
    - "(the reach at the grab turns into the carry while the flag travels to the hand on `flagPullInGrip`'s path; at `s = 0` the reach toward where the flag stood)";
    - "otherwise exactly `FK(k_flag_carry)`".
  - the approach (213-216): the via-carry form. Exactly `FK(k_flag_carry)` at `w == 1/2` and the reach pose at `w == 1`.
  - "Body clearance": the flag-reach clause from the sketch, after the existing clause, which stays.
- `tools/scene_viewer/scenes/rig_f_flag_reach.sh`, the comment (lines 2-5):
  - "At 2000mm the arm leans halfway toward the flag's pole below the cloth" becomes "At 2000mm the arm stands up behind the head and its hand swings over the helmet toward the flag";
  - add "on the grab the flag flies to the hand, which turns back into the carry over 300ms".
  - The commands stay; every `--at` is already a multiple of 10 ms.
- Numbers:
  - `α = 15` degrees (probe 3, the smallest tried floor that meets the rule);
  - the via-carry split `w = 1/2` (engineering: the carry pose at `d = 3000 mm`, halfway through the lead);
  - the floor's `max(0, dot(h, Q.forward))` weighting (engineering: the head is only in front of the elbow);
  - the 1e-9 degeneracy thresholds (engineering, as in `slerpUnit`).

### Public API sketch

```cpp
// arm_reach.hpp

/// \brief The lowest the utility arm's hand segment points while it reaches for a flag straight
///   ahead of the chest, in degrees above the chest's horizontal (`detail::flagReachJoints`; the
///   floor fades to 0 for a flag to the side). Engineering, sized by a throwaway probe of the
///   head clearance: the smallest tried floor that keeps the reach out of the drawn head and jaw
///   wherever the flag-carry pose is.
inline constexpr double k_flag_reach_hand_floor_deg = 15.0;

namespace detail {

/// \brief The utility arm from `root` reaching over the head for the flag grip `grip`: segments
///   1 and 2 straight up the chest, `joint[1] = root + chest.up * l1`, `joint[2] = joint[1] +
///   chest.up * l2` (the `k_flag_carry` keyframe's), and the hand segment from the elbow
///   `joint[2]` toward `grip`, raised over the helmet while the grip is ahead and low. `armPose`
///   poses both flag reaches through it. Pure.
/// \pre `chest` orthonormal; `lengths` positive.
/// \detail With `E = joint[2]`, `(l1, l2, l3) = lengths`, `t = unit(grip - E)`, `ρ = dot(t,
///   chest.up)` and `ℓ = t - chest.up * ρ`, the hand direction `u` is:
///   - `|grip - E| <= 1e-9 mm`: `-chest.forward` (the carry's);
///   - `|ℓ| <= 1e-9` (the grip straight above or below the elbow): `t`;
///   - otherwise, with `h = unit(ℓ)` and the floor `φ = k_flag_reach_hand_floor_deg` (as radians)
///     `* max(0, dot(h, chest.forward))`: `t` when `ρ >= sin φ`, else `h cos φ + chest.up sin φ`;
///   and `joint[3] = E + u * l3`. So in the last case the hand's level direction is always the
///   grip's. A grip behind the chest's side plane (`dot(h, chest.forward) <= 0`) or above the
///   floor is pointed at exactly; a grip ahead and below the floor is pointed over, at elevation
///   `φ`. At `grip = FK(k_flag_carry)[3]` (the hand of `armForward(root, chest,
///   armKeyframeDirections(k_flag_carry, suit, 1), lengths, 3)`) the result is that pose within
///   1e-6 mm. `u` is continuous in `grip` except across the elbow's vertical line.
[[nodiscard]] std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root,
                                                          Vec3<Length> const& grip,
                                                          std::array<Length, 3> const& lengths,
                                                          BoneFrame const& chest);

/// \brief The pull-in share of a flag grabbed at `grabbed_at`: `clamp((now - grabbed_at) /
///   k_flag_pull_in_ns, 0, 1)`, so 0 at and before the grab and 1 from `k_flag_pull_in_ns` after
///   it on. `flagPullInGrip` and `armPose` read it. Pure.
[[nodiscard]] double flagPullInShare(TickPoint now, TickPoint grabbed_at);

}  // namespace detail
```

The old `flagReachJoints` `\pre` "`lengths[0] == lengths[1]`" and its elbow-hint sentence go.

`armPose`'s new "Body clearance" clause, after the existing one:

```text
///   Flag reach: with `flags` holding one handleable flag at horizontal distance `d` in
///   (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`) and `|dz| <=
///   k_flag_grab_half_height_mm / 2` from the body (the approach), or during the pull-in of a flag
///   grabbed at any horizontal distance up to `k_flag_grab_radius_mm` with that `|dz|`, at any
///   bearing, aim pitch in [-80, +45] degrees and `motion` zero or `bodyMotionTarget(state, aim)`:
///   no point of any segment axis lies deeper inside the drawn `k_head` and `k_jaw`
///   (`bodyPartPosesOn(state, torsoSkeletonPose(state, aim.frame, motion), BodyLayer::k_drawn)`)
///   grown by `segment_radius` than the deepest point of `FK(k_flag_carry)` at the same aim and
///   motion, and none lies inside them where `FK(k_flag_carry)` lies outside. Segments 1 and 2
///   are the carry's from the reach weight 1/2 on. The carry itself is inside the light's and
///   medium's helmet from a level aim up (measured, not promised).
```

### Blast radius

- `src/unbound/animation/arm_reach.hpp` (`//src/unbound/animation:pose`): 41 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` on 2d7fe01). The header change adds one constant and one function, plus Doxygen; no existing signature changes.
- `arm_pose.hpp` (same target): Doxygen only.
- Files: `arm_reach.hpp`, `arm_reach.cpp`, `arm_pose.cpp`, `arm_pose.hpp`, `rig_f_flag_reach.sh`, plus the existing tests in `arm_pose_test.cc` that follow the change. That is 6 files, one module plus one script, about 40 coder turns.

### Derived data

- No hold table, arm layout row, baked map, kernel hash, snapshot field or wire format reads the flag reach. `tools/arm_layout` and `arm_layout.cpp` pass no flags; `model_shot` poses a carried flag without a grab stamp, i.e. the carry.
- `docs/PLAYTEST.md` `P-ARM-11` and `P-ARM-20` describe the old reach ("fully extended / on the flag at the grab"). The orchestrator rewrites them from "Playtest steps".
- Head+jaw margins, the relation this plan adds:
  - today: light -131.9, medium -154.6, heavy -172.9 mm (approach); -130.9, -147.5, -175.7 mm (pull-in);
  - new approach: equal to the carry baseline on the light and medium, at least 26.8 mm on the heavy;
  - new pull-in: equal to the carry baseline on the light and medium, at least 26.5 mm on the heavy (probe 4).

## Acceptance criteria

1. `detail::flagReachJoints` is the function in "Design". `k_flag_reach_hand_floor_deg` is 15.0 and names the probe as its source without a plan name. `detail::flagPullInShare` exists, and `flagPullInGrip` uses it.
2. `armPose`'s approach is the via-carry blend: exactly `FK(k_flag_carry)` at `w == 1/2` (a flag 3000 mm from the body), the reach pose at `w == 1`.
3. `armPose`'s pull-in is `blend(flagReachJoints(R, G0, lengths, Q), FK(k_flag_carry), s)`. It is exactly `FK(k_flag_carry)` from `k_flag_pull_in_ns` on and within 0.01 mm of it 1 ns before.
4. The clearance clause holds on light, medium and heavy at every pitch and bearing of the test grid, for both reaches, as `arm_pose_test.cc` shows.
5. `rig_f_flag_reach.sh`'s comment describes the over-head reach; its commands are unchanged.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

The tester works from `arm_reach.hpp` and `arm_pose.hpp`.

`detail::flagReachJoints(root, grip, lengths, chest)`, for each suit's `lengths`, with `chest` the chest of `restSkeletonPose(state, aim)` (cardinal and pitched aims) and of `torsoSkeletonPose(state, aim, bodyMotionTarget(state, aim))`:
- Every result:
  - `joint[0] == root`;
  - `joint[1] - root` and `joint[2] - joint[1]` are `chest.up * l1` and `chest.up * l2` (1e-6 mm);
  - `|joint[3] - joint[2]| == l3` (relative 1e-9).
- A grip behind the chest's side plane, at any height: pointed at exactly (directions within 1e-9).
- A grip ahead, above the floor: pointed at exactly.
- A grip ahead and below the floor (a standing flag 2000 mm straight ahead on the ground):
  - the hand's level direction equals the grip's (1e-9);
  - its elevation is greater than the grip direction's;
  - it does not point at the grip.
- Floor boundary, for a grip straight ahead of the chest:
  - at elevation `k_flag_reach_hand_floor_deg + 0.01` degrees from the elbow, it is pointed at;
  - at `- 0.01` degrees, the hand's elevation is `k_flag_reach_hand_floor_deg` (1e-9 rad).
  - The test reads the constant by name.
- A grip on the side plane, below the elbow: pointed at.
- `grip = FK(k_flag_carry)[3]`: the result is `FK(k_flag_carry)` (1e-6 mm).
- A grip at the elbow: the hand along `-chest.forward`. Straight below the elbow: straight down.
- Continuity: a grip swept around the elbow at fixed distance and depth through 360 degrees of bearing. The largest hand step at 0.1-degree steps is at most a fifth of the largest at 1-degree steps.

`detail::flagPullInShare`:
- 0 at and before `grabbed_at`;
- `1/2` at `grabbed_at + k_flag_pull_in_ns / 2`;
- below 1 at `k_flag_pull_in_ns - 1 ns`;
- 1 at `k_flag_pull_in_ns` and later.

`armPose`, flag sites (existing helpers `reacher`, `puller`, `pulledFlag`, `keyframe`, `expectedRoot`, `along`):
- The `reachPose` helper becomes `detail::flagReachJoints(root, grip, lengths, chest)` with the rest chest.
- Approach weight classes:
  - `w == 0` (at or beyond the lead edge): exactly `I`;
  - `w = 1/4` (a flag 3750 mm ahead): `blend(I, FK(k_flag_carry), 1/2)`;
  - `w == 1/2` (3000 mm): `FK(k_flag_carry)` exactly;
  - `w = 3/4` (2250 mm): `blend(FK(k_flag_carry), reach, 1/2)`;
  - `w == 1`: the reach pose.
- Pull-in:
  - at and before the grab: the reach toward `grabbed_from`'s grip;
  - at `s = 1/2`: `blend(reach toward grabbed_from, FK(k_flag_carry), 1/2)`;
  - at `k_flag_pull_in_ns - 1 ns`: within 0.01 mm of `FK(k_flag_carry)`;
  - at and after `k_flag_pull_in_ns`: `FK(k_flag_carry)` exactly.
  - Segments 1 and 2 are the carry's throughout.
  - `TheHandIsOnTheTravellingFlagWhenItIsWithinReach` is deleted.
- Clearance relation:
  - grid: light, medium and heavy; pitches -80, -45, 0 and +45 with `bodyMotionTarget`, and the zero motion at pitch 0; 8 bearings; `dz` in {-1500, 0, +1500} mm; approach `d` in {1600, 2250, 3000, 3750, 4400} mm; pull-ins from 750 and 1500 mm at every 1/10 of it;
  - per pose, take the smallest over the `k_head` and `k_jaw` parts and 41 samples per segment axis of `posedBodyPartOutsideMm(state, k_drawn, part, p) - segment_radius`;
  - it is at least `min(0, the same for FK(k_flag_carry) at that aim and motion) - 1e-6` mm.
- Continuity:
  - the approach as `d` falls from 4400 to 1501 mm: the largest joint step at 1 mm steps is at most a fifth of the largest at 10 mm steps;
  - the pull-in: the same ratio for 1 ms against 10 ms frames.
- Smoke, through `armPose` with flags and flag presentations as `render/entity_effects.cpp` calls it:
  - a medium with grenades, level aim, `bodyMotionTarget`, walks toward an enemy flag 30 degrees left of ahead from 4400 to 1501 mm in 100 mm steps;
  - the flag is then grabbed (`k_carried`, `grabbed_from` its stand, `grabbed_at` now) and pulled in over 0..300 ms in 10 ms frames;
  - every frame meets the clearance relation;
  - the pose at 3000 mm is `FK(k_flag_carry)`;
  - the last approach frame and the first pull-in frame differ by less than the largest step between two approach frames;
  - the pose at 300 ms is `FK(k_flag_carry)`.
- Must not be tested:
  - the value 15 or any probe angle;
  - margin sizes beyond the relation;
  - the ahead offset;
  - the split `1/2` other than through the documented `w` classes.

## Playtest steps (the orchestrator takes `P-ARM-50`, the next free ID, when the plan lands)

- `P-ARM-50` Flag reach over the head:
  - Setup: light, medium and heavy with a grenade arm, a CTF map, an enemy flag at home.
  - Run straight at it looking level, then 45 degrees down, then 30 degrees up; repeat from its left side and from behind it.
  - Correct:
    - about 3 m out the arm stands up behind the head (the carry pose), then its hand swings up over the helmet and points toward the flag, over it when the flag is ahead and low;
    - in first person nothing of the arm fills the screen from inside;
    - on the grab the flag flies round the body side to the hand, which turns back over the head into the carry, with no pop at the end.
  - Wrong: the arm passes through the face or helmet front; the hand swings forward and down through the face; a jump at the grab or at the end of the pull-in.
  - Over-corrected: the hand points straight up like a mast; the arm stays in the carry and never points at the flag.
  - Third person: `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/rig_f_flag_reach.sh`. In `reach` and `grab`, the hand passes over the head.
  - Known and accepted: looking up, the upright arm grazes the back of the light's and medium's helmet, exactly as the flag carry does today.
- The orchestrator rewrites `P-ARM-11` and `P-ARM-20` to the new reach: the hand points over the flag at the grab, and the flag flies to it.

## Sequencing

1. `arm_reach.hpp`: `k_flag_reach_hand_floor_deg`, `detail::flagPullInShare` and the new `flagReachJoints` Doxygen.
   - `arm_reach.cpp`: the new `flagReachJoints` body, `flagPullInShare`, and `flagPullInGrip` calling it.
   - Adapt the existing tests that pinned the old reach, keeping their intent: in `arm_pose_test.cc`, the `reachPose` helper (1069) becomes `detail::flagReachJoints` with the rest chest (`restSkeletonPose(state, along(state, aim)).bones[toUnderlying(Bone::k_chest)]`).
   - `StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry`'s mid-pull expectation (the `armReachJoints` call at 1211) becomes `detail::flagReachJoints` toward `flagPullInGrip`; step 2 changes it again.
   - Delete `TheHandIsOnTheTravellingFlagWhenItIsWithinReach` (1557) and list it under "Tests I rewrote or deleted".
   - Run `//src/unbound/animation:arm_pose_test` and `:flag_pose_test`.
   - Commit `animation: the flag reach goes over the head`.
2. `arm_pose.cpp`: the via-carry approach and the blended pull-in.
   - `arm_pose.hpp`: the two flag bullets and the clearance clause.
   - Adapt `InsideTheLeadTheArmIsTheIdleBlendedTowardTheReachByTheWeight` (1105) to the via-carry form, and `StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry`'s mid-pull expectation to `blend(reach toward grabbed_from, FK(k_flag_carry), s)`.
   - Run `tools/run_tests.sh`.
   - Commit `animation: the flag reach blends through the carry pose`.
3. `rig_f_flag_reach.sh` comment. Commit `tools: flag reach scene describes the reach over the head`. Run the commands of acceptance criterion 6.

Each step leaves the tree green. Disjoint from every plan in progress (no shared file).

## Out of scope / follow-ups

- The flag-carry pose (`k_flag_carry`) is inside the drawn helmet when looking level to up:
  - light: -8.4 mm at pitch 0, -32.9 at +20, -61.5 at +45;
  - medium: -23.6 at +20, -55.9 at +45.
  - The upright upper arm sits behind a head that tilts back.
  - For an issue (orchestrator) and a later plan: tilting segments 1 and 2 back would fix the carry and this reach together.
- The `armPose` throw bullet (`arm_pose.hpp:236`) states 1020 / 1300 / 1300 mm for an 800 mm arm. No issue is filed yet; the orchestrator files one.
- `|dz|` beyond 1500 mm: not promised.
- `heldFlagPose` could read `detail::flagPullInShare` instead of its own copy.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; criteria recomputed (`w = 1/4, 1/2, 3/4` at 3750, 3000, 2250 mm from `w = (4500 - d) / 3000`).
- [x] Every "Current state" claim is cited from code read on 2d7fe01.
- [x] Geometric premise carries a probe result with a passed sanity line (probes 3, 4 and 5; `R0` against `armPose` 0 mm in each).
- [x] Playtest ID `P-ARM-50` is free (last `P-ARM-49`); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared-header edit beyond one module's Doxygen, a constant and a helper; fits the size limit.
- [x] Simulation invariants: presentation only, the sim is untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
