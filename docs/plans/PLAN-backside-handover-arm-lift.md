# PLAN-backside-handover-arm-lift: the right elbow stays out while a tube brings the gun to the hip

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (series step 9, sub-plan 9b1 of `PLAN-backside-handover`): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons, the arm can be animated outwards (lift right arm for handover taking the gun etc.)"
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Drawing a tube-stowed gun, the right tube swings the gun from the back to a hand-over point beside the right hip, while the right hand reaches for it. Today the right elbow turns straight back from the start of that leg, into the gun's path, so the gun runs through the upper arm and forearm by up to 80 mm. Holding the elbow out to the side for most of the leg opens the space between hip and arm that the backlog asks for, on every suit and slot.

## Scope

- In:
  - On the incoming tube leg (`p_in < k_tube_in_end`), the right arm's elbow hint turns from its default to outward, holds outward, and turns to straight back only over the last 15 % of the leg.
  - The right-arm clearance becomes a promise on the shipped rows.
  - `measureTubeRightArm`'s measured figures are refreshed.
- Out (do not add):
  - Any palm lift (the wrist target is unchanged). Probe lift-1 measured one; it gives more margin, but probe lift-2 measured it at 6 to 7 times today's wrist speed.
  - Changes to the hand leg (`p_in >= k_tube_in_end`), the outgoing rule or the returning rule.
  - Re-keyed switch paths and a key-parametric arm for the search (9b2, `backside-handover-rekey`).
  - The trunk, orb and stowed-gun residuals (9b2).

## Current state

- **The incoming rule today:** `src/unbound/animation/human_arm_pose.cpp`, `humanArmPoses`' target block, the branch `if (tube.incoming.has_value())`.
  - With `switch_progress = P.incoming.p`, `key_hint = detail::keyElbowHint(chest)` (`-chest.forward`) and `right_default` (the right default hint, `unit(chest.right - chest.up)` unless a hold sets one), the hint is `blendedHint(right_default, key_hint, switch_progress / k_tube_in_end)` while `switch_progress < k_tube_in_end`, then `blendedHint(key_hint, right_default, share(switch_progress, k_tube_in_end, 1))`.
  - The right target is `blend(ready_right_hand, grip(H), switch_progress / k_tube_in_end)`, with `H` the incoming box at the hand-over key.
- **Its contract:** the "Elbow:" paragraph near the end of `humanArmPoses`' `\detail` in `src/unbound/animation/human_arm_pose.hpp` says: "the right arm of an incoming tube gun, whose hint turns from the default to `detail::keyElbowHint` (elbow straight back) by `t / k_tube_in_end` and back to the default by `share(t, k_tube_in_end, 1)` (`detail::blendedHint`)".
- **The side-arm put-away rule** blends toward "the hint the incoming tube rule gives" (`targets.right_hint.value_or(right_default)`, the same file), so it follows the new rule unchanged.
- **The hints:** `detail::keyElbowHint`, `detail::defaultElbowHint` and `detail::blendedHint` are declared in `src/unbound/animation/hand_target.hpp`, defined in `hand_target.cpp` (`keyElbowHint` returns `chest.forward * -1.0`).
- **The measure:** `measureTubeRightArm(layout, sample_mm)` in `src/unbound/animation/tube_layout.hpp` (landed with `PLAN-backside-handover-measure`) measures the switching gun against the right upper arm and the forearm's elbow half while the right hand does not hold the gun. Today it lists, as upper; forearm, least per suit and slot:
  - light small -14.4; -16.7;
  - medium small -34.7; -20.7;
  - medium medium -64.8; -50.6;
  - heavy small 15.2; 13.5;
  - heavy medium -80.5; -62.9.
- Issues: ISSUE 26-10-19-02 (a) lists these arm figures; the orchestrator refreshes them.

Measured (probes `generated/probe/lift-1/` and `lift-2/`, BASE 3f12342, sanity passed: the unchanged rule reproduced the landed figures to 0.1 mm):
- **Clearance with the rule below** (lift-1 combo `0,0,0,1,0.85`), upper; forearm:

  | suit, slot | upper | forearm |
  |---|---|---|
  | light small | 122.50 (impaler S, out 20) | 46.04 (impaler S, in 44.5) |
  | medium small | 126.89 (disc launcher S, out 20) | 58.31 (impaler S, in 45.0) |
  | medium medium | 105.68 (disc launcher M, out 20) | 14.07 (impaler M, in 44.5) |
  | heavy small | 162.30 (impaler S, out 20) | 80.99 (impaler S, in 45.5) |
  | heavy medium | 117.09 (disc launcher M, in 33.0) | 14.60 (impaler M, in 44.5) |

  The upper-arm minima now lie on the outgoing leg at 20 ms (`k_take_over_end`), where the right hand lets go. This rule does not touch them.
- **Variants:**
  - The elbow turning back only from 95 % instead of 85 % of the leg (with a palm lift) raised the medium medium forearm to 64.6, at a far faster swing.
  - A palm lift without the outward elbow left medium medium at -58.9 and heavy medium at -79.6.
- **Speeds** (lift-2, 0.25 ms samples of the incoming path, peak per suit, light / medium / heavy):
  - wrist unchanged, 8.4 / 10.1 / 11.6 mm/ms;
  - elbow 52.8 / 61.9 / 66.2 mm/ms at 45.5 ms, against 8.8 / 10.6 / 12.0 today.

  The elbow swings back during the last 7.5 ms of the 50 ms leg. The forearm minimum lies inside that swing (44.5–45.5 ms), so an earlier swing costs clearance.
- **Tests:** all 199 test targets of `//src/unbound/animation/...`, `//src/unbound/render/...` and `//tools/arm_layout/...` pass under the rule (lift-2).

## Design

One rule change in `animation` (presentation only; no simulation, wire or threading code).

Leg share `s = p_in / k_tube_in_end` in [0, 1) on the tube leg. With `D = right_default`, `O = detail::liftElbowHint(chest)` (`chest.right`, elbow straight out) and `K = detail::keyElbowHint(chest)`, the right arm's hint is:
- `blendedHint(D, O, s / k_tube_lift_hint_out_share)` for `s < k_tube_lift_hint_out_share`;
- `O` for `k_tube_lift_hint_out_share <= s < k_tube_lift_hint_back_share`;
- `blendedHint(O, K, (s - k_tube_lift_hint_back_share) / (1 - k_tube_lift_hint_back_share))` for `s >= k_tube_lift_hint_back_share`.

From `p_in >= k_tube_in_end` on it is unchanged: `blendedHint(K, D, share(p_in, k_tube_in_end, 1))`. The hint is continuous in `p_in`: it is `D` at 0 and tends to `K` at `k_tube_in_end`, exactly as today's hint does.

Numbers (both shares of the tube leg, engineering, probe lift-1):
- `k_tube_lift_hint_out_share = 0.3`: the elbow is out by 15 ms of the 150 ms switch, before the earliest arm clash today (26 ms);
- `k_tube_lift_hint_back_share = 0.85`: the elbow turns back over the last 7.5 ms.

They live in `human_arm_pose.hpp` beside the rule's contract. `liftElbowHint` lives in `hand_target.hpp` beside `keyElbowHint`.

### Public API sketch

`src/unbound/animation/hand_target.hpp` (namespace `detail`, after `keyElbowHint`):

```cpp
/// \brief The elbow hint of the right arm while a tube brings a gun to the right hand-over key
///   (`humanArmPoses`' incoming tube rule) on the chest `chest`: `chest.right` (elbow straight
///   out, so the gun passes between the hip and the arm).
[[nodiscard]] Vec3<double> liftElbowHint(BoneFrame const& chest);
```

`src/unbound/animation/human_arm_pose.hpp` (before `humanArmPoses`):

```cpp
/// \brief Share of the incoming tube leg (`p_in / k_tube_in_end`) by which the right elbow hint
///   has turned from the default to `detail::liftElbowHint` (elbow out): 0.3, 15 ms of the 150 ms
///   switch (engineering: before the gun reaches the arm on any shipped suit, slot and gun).
inline constexpr double k_tube_lift_hint_out_share = 0.3;

/// \brief Share of the incoming tube leg from which the right elbow hint turns from
///   `detail::liftElbowHint` to `detail::keyElbowHint` (elbow straight back), reaching it at the
///   hand-over: 0.85 (engineering: the measured right-arm clearance stays positive on every shipped
///   suit, slot and gun; a later turn is a faster elbow swing).
inline constexpr double k_tube_lift_hint_back_share = 0.85;
```

`humanArmPoses`' `\detail`, "Elbow:" paragraph: the clause "except the right arm of an incoming tube gun, whose hint turns from the default to `detail::keyElbowHint` (elbow straight back) by `t / k_tube_in_end` and back to the default by `share(t, k_tube_in_end, 1)` (`detail::blendedHint`)" becomes:

```cpp
///   except the right arm of an incoming tube gun: with `s = t / k_tube_in_end`, `D` the right
///   default, `O = detail::liftElbowHint(K)` (elbow out) and `B = detail::keyElbowHint(K)` (elbow
///   straight back), its hint is `detail::blendedHint(D, O, s / k_tube_lift_hint_out_share)` for
///   `s < k_tube_lift_hint_out_share`, `O` up to `k_tube_lift_hint_back_share`, then
///   `detail::blendedHint(O, B, (s - k_tube_lift_hint_back_share) / (1 -
///   k_tube_lift_hint_back_share))` until the hand-over, and from `t >= k_tube_in_end`
///   `detail::blendedHint(B, D, share(t, k_tube_in_end, 1))`; so the gun the right tube swings to
///   the hip passes between the hip and the out-turned arm, and the elbow is straight back when
///   the hand closes on the grip. Continuous in `t`.
```

`src/unbound/animation/tube_layout.hpp` `measureTubeRightArm` `\detail`:
- Its "Measured on the shipped rows …" list is replaced by the new least values per suit and slot, with gun, path and ms. The coder takes them from `bazel run //tools/arm_layout:search -- --tubes --report`. They must match the table under Current state to 0.1 mm, or the coder stops and reports.
- Add the sentence: "Promised on the shipped rows (asserted, every suit, slot and gun of `tubeSlotGuns`): `upper_arm_mm >= 0` and `forearm_mm >= 0` (measured least: 105.7 and 14.1)."
- Drop "Measured, not promised." from the struct's sentence for these two fields.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/animation/hand_target.hpp` | `//src/unbound/animation:human_arm` | 179 |
| `src/unbound/animation/human_arm_pose.hpp` | `//src/unbound/animation:human_arm` | 179 |
| `src/unbound/animation/tube_layout.hpp` (Doxygen only) | `//src/unbound/animation:tube_layout` | 13 |

Both `human_arm` headers change in one step (one rebuild of 179 targets); the rule in `.cpp` follows. Four source files (`hand_target.hpp`, `hand_target.cpp`, `human_arm_pose.hpp`, `human_arm_pose.cpp`) plus the Doxygen in `tube_layout.hpp`; one module; about 25–40 coder turns.

### Derived data

None. No key, row, hold table, baked joint-limit table, kernel hash or snapshot version changes. The shared tube measure (`measureTubeRightArm`) reads the rule through `humanArmPoses` and needs only its figures refreshed (in scope). The relation this plan adds (`measureTubeRightArm >= 0`, least margin 14.07 mm on medium and 14.60 mm on heavy medium) binds `backside-handover-rekey`: re-keyed paths must keep it.

## Acceptance criteria

- `detail::liftElbowHint(chest)` returns `chest.right`; it is declared in `hand_target.hpp` with the `\brief` above.
- `k_tube_lift_hint_out_share == 0.3` and `k_tube_lift_hint_back_share == 0.85` are in `human_arm_pose.hpp` with the Doxygen above.
- `humanArmPoses` implements the hint of the "Elbow:" paragraph above. The branch for `p_in >= k_tube_in_end`, the side-arm put-away rule's code and the right target are unchanged (`git diff` of `human_arm_pose.cpp` touches only the hint assignment in the incoming branch).
- `measureTubeRightArm` lists the new least values, within 0.1 mm of the Current state table, and states the promise. `tube_switch_test` (or the tester's file) asserts it for every suit, slot and gun.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`detail::liftElbowHint(chest)`: for the rest chest and for a chest turned by any yaw and by ±30° pitch, equal to `chest.right` (unit).

`humanArmPoses` on the incoming tube leg. Use every suit, slot and gun of `tubeSlotGuns`, the layout state (`tubeLayoutState`: origin, facing +y, so the chest's right is world +x at zero motion), switched from melee to the gun's slot, aim `{0, 1, 0}`, 0.25 ms samples of `[0, k_tube_in_end)`. Let `b` be the unit bend offset of the right arm: `elbow` minus its projection on the line `shoulder`–`wrist`, normalised.
- **Hold class** (`k_tube_lift_hint_out_share <= s < k_tube_lift_hint_back_share`): `b.x > 0` (the elbow bends outward).
- **Turn-back class** (`s` within 0.25 ms of `k_tube_in_end`): `-b.y > b.x` (the elbow bends more backward than outward, approaching the hand-over hint).
- **Continuity:** over `[0, k_tube_in_end + 5 ms]`, consecutive 0.25 ms samples move the right elbow at most 40 mm (measured peak 16.6 mm per 0.25 ms on the heavy; today's 3.0). The wrist moves at most 10 mm (measured peak 2.9).
- **Hand leg unchanged:** the 0.25 ms continuity bound holds across `k_tube_in_end` (covered by the window above), and the hand leg's existing tests stay as they are.
- The side-arm put-away code is unchanged and already blends toward the incoming rule's hint. No new test for it; its existing tests must stay green.

`measureTubeRightArm(layout, 15.0)` on every suit, slot and gun: `upper_arm_mm >= 0` and `forearm_mm >= 0`.

Smoke: the scene the playtest uses (`switch:1@300` on each suit, mesh model) runs in the scene viewer smoke if one covers tube switches; otherwise the matrix above is the smoke.

Must not be tested: the values 0.3 and 0.85; exact elbow positions or speeds beyond the continuity bounds; the measured clearance figures beyond `>= 0`.

## Playtest steps

P-ARM-66 Right elbow out on the tube draw. Run `bazel build //tools/scene_viewer`, then for each suit:
```sh
bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/handover-arm-lift/<suit>/<camera> \
  --ego-team 1 --suit <suit> --suit-model mesh --distance 2500 --size 1280x720 \
  --weapons <loadout> --camera <camera> --do "switch:0@0,switch:1@300,switch:2@800" \
  --at 300,310,320,330,340,350,800,810,820,830,840,850
```
- Loadouts: medium and heavy `sword,impaler_s,impaler_m,pistol,none,railgun`; light `sword,impaler_s,pistol,none,none,none` (if the viewer rejects a loadout, drop the pistol).
- Cameras: `side` and `back`.
- Then `./play`, each suit, switching 1, 2, 1 in a replay at 25 %.

What to look for:
- **Correct:** from about 315 ms the right elbow points out to the side; the gun swings past the hip inside the arm and never through it. By 350 the hand is on the grip with the elbow back, as before. The same holds from 815 to 850.
- **Wrong:** the gun through the upper arm or forearm; the elbow pointing back while the gun is still behind the hip.
- **Over-corrected:** the elbow above shoulder height, the arm flung wide or a visible elbow flip when the hand closes on the grip at 25 % replay. A flip reads as a snap of the elbow from the side to the back within one frame; if it does, note the suit and the frame for the re-key plan.

## Sequencing

1. **Headers** (one commit; rebuilds the 179 `human_arm` dependents once):
   - `liftElbowHint` in `hand_target.hpp` and its definition in `hand_target.cpp`;
   - the two constants and the new "Elbow:" text in `human_arm_pose.hpp`.

   Builds; nothing uses them yet.
2. **Rule:** the hint assignment in `humanArmPoses`' incoming branch (`human_arm_pose.cpp`). `tools/run_tests.sh` stays green (probe lift-2: all animation, render and arm-tool targets pass with this rule).
3. **Figures:** run `bazel run //tools/arm_layout:search -- --tubes --report` and update `measureTubeRightArm`'s list and promise sentence in `tube_layout.hpp`. The commit message quotes the per-slot right-arm lines.

Runs in parallel with `PLAN-backside-finish` and `PLAN-backside-slide-rows` (disjoint files). It does not run in parallel with any plan that edits `human_arm_pose.*`, `hand_target.*` or `tube_layout.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no real precondition beyond the existing ones.
- [x] Every number has a source (probes lift-1, lift-2, BASE 3f12342, sanity passed); the criteria follow from them.
- [x] Current state cited from `human_arm_pose.{hpp,cpp}`, `hand_target.{hpp,cpp}`, `tube_layout.hpp`.
- [x] The geometric premise carries a probe result; derived data listed (none, plus the relation it adds).
- [x] P-ARM-66 is the next free ARM step; scene shot times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 179-target header edit is one step of its own; 5 files.
- [x] No simulation code touched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
