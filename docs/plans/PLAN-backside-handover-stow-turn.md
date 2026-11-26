# PLAN-backside-handover-stow-turn: a tube gun slides off its stow before it turns

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (series step 9, sub-plan 9b2 of `PLAN-backside-handover`): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons, the arm can be animated outwards (lift right arm for handover taking the gun etc.)"
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Most clashes of the tube switch paths happen within 2 ms of the stow. The gun starts turning and rolling while it still lies beside its stow, so its far end sweeps through the neighbouring stow, the trunks, the main orbs and the back. This plan holds the gun's orientation on the first 70 % of the segment that leaves the stow: it slides toward the swing point unturned, then turns. On the way back it finishes turning before the last 30 % and slides into the stow unturned. The path itself is unchanged, so leg timing, the right-arm clearance and every speed promise stay as they are.

## Scope

- In:
  - On the incoming tube leg's segment `stow -> swing` and the outgoing tube leg's segment `swing_back -> stow`, the frame's slerp parameter is remapped by `k_tube_stow_turn_delay`.
  - The tube measure's figures are refreshed.
- Out (do not add):
  - A pull-off key. Probes pull-1..3 measured one: it overshoots the swing anchor (60–120 mm behind the stow) into a hairpin, and `WithinALegTheDrivenPointMovesAtUniformSpeed` fails under every pull table.
  - Any key, anchor or row change.
  - The heavy's residuals this does not clear: main orbs, trunks, the hanging large gun, and the medium's mid-path waist and trunks. These go to the re-key, `backside-handover-rekey`.

## Current state

- **Frame rule:** `src/unbound/animation/tube_switch.cpp`, anonymous `legPose(keys, first, last, s, by_muzzle)`. The driven point moves at uniform arc-length speed along the centripetal Catmull-Rom spline. The frame is `slerp(frame(keys[seg]), frame(keys[seg + 1]), u)`, with `u` the segment's spline parameter at that arc length.
- **Incoming tube leg:** `tubeIncomingPoseOn` calls `legPose(path, 0, 2, p / k_tube_in_end)` on `path = {stow, swing, hand_over, aim}`, so segment 0 is `stow -> swing`.
- **Outgoing tube leg:** `tubeOutgoingPoseOn` calls `legPose(path, 2, 4, shareOf(p, k_hand_back_end, 1), true)` on `path = {start, take_over, hand_back, swing_back, stow}`, so segment 3 is `swing_back -> stow`.
- **Contract text:** `src/unbound/animation/tube_switch.hpp` `tubeSwitchPosesAt` `\detail`: "… and between two keys the axes follow the shortest-arc slerp of their orthonormal frames by the segment's spline parameter."
- **Measured figures:** `src/unbound/animation/tube_layout.hpp` `measureTubePaths`' `\detail` lists, least per suit and slot (landed with `PLAN-backside-handover-measure`):
  - light small: main 0.7, trunks 6.3;
  - medium small: main -25.5, trunks -11.4, stowed guns 28.2;
  - medium medium: trunks 3.3, stowed guns -22.8;
  - heavy small: body -3.2, main -67.2, waist -1.7, trunks -52.8, stowed guns -72.4;
  - heavy medium: body -7.8, waist -27.8, trunks -12.8, stowed guns -90.6.
- Issue: ISSUE 26-10-19-02 (a) carries these; the orchestrator refreshes it.

Measured (probe `generated/probe/delay-1/`, BASE e6adda4; sanity passed: `d = 0` reproduced today's figures field for field). This exact remap with `d` in {0.25, 0.4, 0.55, 0.7}:
- **Tests:** every test target of `//src/unbound/animation/...`, `//src/unbound/render/...`, `//tools/arm_layout/...`, `//src/unbound/app/...` and `//tools/scene_viewer/...` passes at every `d`. That includes `tube_switch_test` (uniform speed, tube-end speed, shape step), `tube_layout_test` and the app's tube and hand tests. The one red target was `thruster_trunk_test`, timed out by the probe's own added test.
- **Clearances at `d = 0.7`**, least per suit and slot (gun, path, ms):

  | slot | body | main | waist | trunks | stowed guns |
  |---|---|---|---|---|---|
  | light small | 0.0 | 30.7 (chaingun S, out 146.0) | – | 6.3 | – |
  | medium small | 0.0 | 0.0 | – | 0.8 | 28.2 |
  | medium medium | 0.0 | 148.4 | – | 3.3 | -12.3 (chaingun M, in 5.8) |
  | heavy small | 0.0 | -57.3 (chaingun S, out 147.75) | -1.7 | -42.0 (impaler S, in 2.4) | -72.4 (chaingun S, out 147.3) |
  | heavy medium | 0.0 | 74.2 | -27.8 | -12.8 | -90.6 (chaingun M, out 144.25) |

  The right arm, reach, `held_step`, and the tubes' body, main, gun and trunk clearances are unchanged from `d = 0`. The tubes' end step (the excepted right end chasing the gun) rises, from at most 260 mm per ms today to at most 699; it stays inside the asserted shape-step bound.
- `d = 0.55` is within a few mm of `d = 0.7` either way (heavy small main -53.2, trunks -44.5; medium medium stowed -9.5; light main 24.7). By the rule fixed before the run, the largest qualifying `d` wins.

## Design

One rule change in `animation` (presentation; no simulation, wire or threading code).

`k_tube_stow_turn_delay = 0.7` (engineering, probe delay-1) lives in `tube_switch.hpp` beside `k_tube_in_end`. In `legPose`, after `seg` and `u` are found, the slerp takes `u'` instead of `u`, with `δ = k_tube_stow_turn_delay`:
- on the incoming tube leg's segment `stow -> swing` (the leg's first segment): `u' = 0` for `u <= δ`, else `(u - δ) / (1 - δ)`;
- on the outgoing tube leg's segment `swing_back -> stow` (the leg's last segment): `u' = u / (1 - δ)` for `u < 1 - δ`, else `1`;
- `u' = u` everywhere else.

The coder passes the delays into `legPose` as two parameters (`delay_first`, `delay_last`, default 0). The incoming tube call passes `(δ, 0)` and the outgoing tube call `(0, δ)`; the hand legs and the left-hand leg pass none. The frame stays continuous; its turn rate jumps at `u = δ` (incoming) and `u = 1 - δ` (outgoing), which is accepted.

### Public API sketch

`src/unbound/animation/tube_switch.hpp` (after `k_tube_in_end`):

```cpp
/// \brief Share of the spline parameter of the tube legs' segment next to the stow over which the
///   gun keeps the stow's frame: 0.7 (engineering: the gun slides off its stow before it turns, so
///   its far end does not sweep through the neighbouring stow, the trunks and the orbs; the
///   least stow-end clearances improve on every shipped suit and slot and no promise breaks).
inline constexpr double k_tube_stow_turn_delay = 0.7;
```

`tubeSwitchPosesAt` `\detail`: the sentence "… and between two keys the axes follow the shortest-arc slerp of their orthonormal frames by the segment's spline parameter." becomes:

```cpp
///   … and between two keys the axes follow the shortest-arc slerp of their orthonormal frames by
///   the segment's spline parameter `u`, except on the two segments next to the stow: on the
///   incoming tube leg's `stow -> swing` the slerp parameter is 0 for `u <= k_tube_stow_turn_delay`
///   and `(u - k_tube_stow_turn_delay) / (1 - k_tube_stow_turn_delay)` after (the gun leaves its
///   stow unturned, then turns), and on the outgoing tube leg's `swing_back -> stow` it is `u / (1 -
///   k_tube_stow_turn_delay)` up to `1 - k_tube_stow_turn_delay` and 1 after (the gun has turned
///   before it slides into its stow). The axes are continuous in the path fraction.
```

`src/unbound/animation/tube_layout.hpp` `measureTubePaths` `\detail`: the measured list is replaced by the new least values per suit and slot, with gun, path and ms. They come from `bazel run //tools/arm_layout:search -- --tubes --report` and must match the table under Current state to 0.1 mm, or the coder stops and reports. Also update the "Shares per path" sentence to the report's new average and maximum. `measureTubeRightArm`'s list does not change (verify against the report).

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/animation/tube_switch.hpp` | `//src/unbound/animation:tube_switch` | 187 |
| `src/unbound/animation/tube_layout.hpp` (Doxygen only) | `//src/unbound/animation:tube_layout` | 13 |

The constant and the Doxygen in `tube_switch.hpp` form one step (one rebuild of 187 targets). Three files (`tube_switch.hpp`, `tube_switch.cpp`, `tube_layout.hpp`), one module, about 20–30 coder turns.

### Derived data

None. No key, row, hold table, kernel hash or snapshot version changes. The measured figures in `tube_layout.hpp` are refreshed (in scope). The asserted promises this touches stay held at `d = 0.7` (probe delay-1):
- uniform driven-point speed per leg (only the frame changes, not the path);
- tube-end speed of 20 mm per ms for free ends;
- `shape_step <= end_step + 20`;
- `own_stow >= 0`;
- the right-arm promise (least 14.1, unchanged).

## Acceptance criteria

- `k_tube_stow_turn_delay == 0.7` is in `tube_switch.hpp` with the Doxygen above, and `tubeSwitchPosesAt`'s `\detail` carries the new sentence.
- `legPose` remaps the slerp parameter only on the incoming tube leg's first segment and the outgoing tube leg's last segment; every other leg passes no delay (visible in `tube_switch.cpp`'s diff).
- `measureTubePaths`' list matches the Current state table to 0.1 mm; `measureTubeRightArm`'s list is unchanged.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Use every suit, slot and gun of `tubeSlotGuns`, the layout state (`tubeLayoutState`), the table keys (`tubeSwitchKeys`), aim `{0, 1, 0}`, and the public `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` / `tubeKeyPose`. Sample the incoming tube leg at `p = k_tube_in_end * j / 2000` and the outgoing tube leg at `p = k_hand_back_end + (1 - k_hand_back_end) * j / 2000`, for `j = 0..2000`.

- **Incoming hold:** let `p*` be the first sample whose box axes differ from the stow key box's axes (`tubeKeyPose` of `keys.stow`) by more than 1e-9. Then `p* > 0`, every sample before `p*` has the stow axes, and the rear-face centre at the sample before `p*` lies at least `0.5 * |swing anchor - stow anchor|` (both key boxes' rear-face centres) from the stow's rear-face centre. That is, the gun has slid at least half way toward the swing point before it turns.
- **Outgoing hold (mirror):** let `p**` be the last sample whose axes differ from the stow box's. Every later sample has the stow axes, and the muzzle face centre at the sample after `p**` lies at least `0.5 * |swing_back muzzle - stow muzzle|` from the stow's muzzle face centre.
- **Continuity:** the axes change by at most 0.2 rad between consecutive samples (`acos` of the forward dot, and of the up dot) on both legs. The measured largest turn at 1/2000 of the leg is well under it; today's paths satisfy it too.
- **Keys unchanged:** at `p = 0` the incoming box equals the stow box; at the incoming share where the driven point reaches the swing anchor (the share whose rear-face centre is nearest it), the axes equal the swing key's within 1e-6. Both legs still end on their keys, as the existing key tests assert.
- **Other legs unchanged:** at `k_tube_in_end <= p < 1` (incoming) and `p < k_hand_back_end` (outgoing), the boxes equal what the same functions gave before this plan. Assert with the existing hand-leg tests; no new snapshot test.

Must not be tested: the value 0.7; the measured clearance figures; exact axes inside the turning stretch.

## Playtest steps

P-ARM-67 Guns slide off the stow before they turn. Run `bazel build //tools/scene_viewer`, then for each suit and for the cameras `back` and `side`:
```sh
bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/handover-stow-turn/<suit>/<camera> \
  --ego-team 1 --suit <suit> --suit-model mesh --distance 2500 --size 1280x720 \
  --weapons <loadout> --camera <camera> --do "switch:0@0,switch:1@300,switch:2@800" \
  --at 300,310,320,330,800,810,940,950
```
Loadouts: medium and heavy `sword,chaingun_s,impaler_m,pistol,none,railgun`; light `sword,chaingun_s,pistol,none,none,none` (if the viewer rejects one, drop the pistol). Then `./play` with each suit, switching 1, 2, 1 in a replay at 25 %.
- **Correct:** at 310 the small gun has moved back off its stow still lying across the pack, then swings to point back. Stowing (940–950), the gun lies across the pack before it reaches the stow and slides in. The heavy's main orbs and trunks are passed by the gun's end, not cut through, at 310 and 940.
- **Wrong:** the gun's barrel sweeping through the neighbouring stowed gun or the trunks at 310 or 940.
- **Over-corrected:** a visible pause at the stow, or the turn reading as a snap at 25 % replay. If it does, name the suit and the frame.

## Sequencing

1. **Header** (one commit; rebuilds the 187 dependents): `k_tube_stow_turn_delay` and the `tubeSwitchPosesAt` `\detail` sentence in `tube_switch.hpp`.
2. **Rule:** `legPose`'s two delay parameters and the remap; the incoming and outgoing tube calls pass `k_tube_stow_turn_delay`. `tools/run_tests.sh` stays green (probe delay-1).
3. **Figures:** run `bazel run //tools/arm_layout:search -- --tubes --report` and refresh `measureTubePaths`' list in `tube_layout.hpp`. The commit message quotes the per-slot least lines.

Runs in parallel with `PLAN-backside-finish` and `PLAN-backside-slide-rows` (disjoint files). It does not run in parallel with any plan that edits `tube_switch.*` or `tube_layout.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no new precondition.
- [x] Every number has a source (probe delay-1, BASE e6adda4, sanity passed); the criteria follow from it.
- [x] Current state cited from `tube_switch.{hpp,cpp}` (`legPose`, `tubeIncomingPoseOn`, `tubeOutgoingPoseOn`) and `tube_layout.hpp`.
- [x] The geometric premise carries a probe result over every test target; derived data listed.
- [x] P-ARM-67 is the next free ARM step; scene shot times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the 187-target header edit is one step of its own; 3 files.
- [x] No simulation code touched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
