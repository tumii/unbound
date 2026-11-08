# PLAN-anim-split-1-arm-pose: the utility arm's bodies leave the header, the flag reach gets its own file

Status: ready
Pair: low. Six files in one package; a behaviour-preserving move with one extracted helper; no sim, wire or threading change; every step is literal.
Backlog source: none. The developer asked for an architecture round on the animation headers before the `small-6` and `small-7` probes, so those plans and their coders work in small files.
Concept sources: none (presentation code; no sheet row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`src/unbound/animation/arm_pose.hpp` is header-only: 827 lines, about 490 of them code, in the target `//src/unbound/animation:pose` with 41 dependents.
Every edit to the utility arm's pose therefore recompiles every dependent, and a coder who changes one flag reach has to load the whole file.
This plan moves every non-constexpr function body into `.cpp` files and puts the flag reach (constants, lookups, pull-in path) into a new header, `arm_reach.hpp`.
Both flag sites of `armPose` then call one helper, `detail::flagReachJoints`.
`PLAN-small-6-flag-reach-head-clearance` then changes that one helper and recompiles one translation unit.

## Scope

- In:
  - `arm_pose.hpp` keeps only declarations, data and constants; bodies go to `arm_pose.cpp`.
  - New `arm_reach.hpp` / `arm_reach.cpp`: `detail::armReachJoints`, the flag reach constants, `detail::armMmToLength`, `detail::armPointMm`, `detail::standingFlagGrip`, `detail::FlagReach`, `detail::flagReach`, `detail::carriedFlag`, `flagPullInGrip`, and the new `detail::flagReachJoints`.
  - `armPose`'s two flag sites call `detail::flagReachJoints`.
  - Close ISSUE 26-09-30-21 (the stale "pose target" comment in the same BUILD file).
- Out:
  - Any change of behaviour, pose, constant or signature. The head-clearance fix is `PLAN-small-6`.
  - `flag_pose.hpp`, `flag_grip.hpp`, `grapple_pose.hpp` (they stay in `:pose` as they are).
  - Trimming `arm_pose.hpp`'s include list. Dependents may rely on its transitive includes, and narrowing them is a follow-up with its own blast radius.
  - New Bazel targets. `:pose` gains `srcs`; no dependent's BUILD changes.
  - `human_arm_pose.hpp` (`PLAN-anim-split-2-human-arm`).

## Current state

Read for this plan at `0c3d211`:

- `src/unbound/animation/BUILD.bazel:767-809`: `cc_library(name = "pose", hdrs = ["arm_pose.hpp", "flag_grip.hpp", "flag_pose.hpp", "grapple_pose.hpp"], deps = [...])`, with no `srcs`.
- `src/unbound/animation/arm_pose.hpp`:
  - The file comment (lines 45-52) says "Pure, header-only".
  - Lines 56-142: `ArmPhase`, `ArmMotion`, `armMotion` (inline, line 76), `ArmPose`, then `k_flag_reach_lead_mm` (113), `k_flag_swing_clearance_mm` (117), `k_flag_swing_side_blend_mm` (122), `k_flag_pull_in_ns` (127), `k_arm_follow_through_share` (132), the `static_assert` on `k_arm_throw_swing_ns` (134-136) and `k_arm_return_fling_share` (142).
  - `namespace detail` (lines 146-259): `armReachJoints` (153), `armMmToLength` (162), `armPointMm` (167), `standingFlagGrip` (175), `FlagReach` (180), `flagReach` (191), `carriedFlag` (218), `grappleLauncherHeldPose` (233), `armSlotReadyProgress` (246).
  - Lines 312-827: `flagPullInGrip` (312; it calls `armMotion` at line 319), `grappleReadyWeight` (387), `armWeaponBoxPose` (432), `armPose` (564), `heldPlaceablePose` (734), `heldDeployableState` (772), `heldThrowableCenter` (818).
  - Every function is `inline` and non-constexpr; there is no template, no `static` and no constexpr function.
- The two flag sites in `armPose`'s `k_idle` case:
  - pull-in, line 642: `joints = detail::armReachJoints(root, *grip, lengths, chest.up);`
  - approach, lines 652-656: `joints = blend(joints, detail::armReachJoints(root, detail::standingFlagGrip(flags[reach->index].live.position), lengths, chest.up), reach->weight);`
  - `armPose`'s Doxygen names them `reach(that grip, up)` (line 484) and `blend(I, reach(G, up), w)` (line 492), with `reach(G, hint) = detail::armReachJoints(R, G, lengths, hint)` (line 478).
- Who uses these names (grep at `0c3d211`): every user includes `arm_pose.hpp`, and no file names `arm_reach.hpp`.
  - `flag_pose.hpp` uses `armPose`, `flagPullInGrip`, `k_flag_pull_in_ns`.
  - `gripper_pose.hpp` uses `detail::carriedFlag`, `armMotion`, `armPose`, `armWeaponBoxPose`, `heldPlaceablePose`, `heldThrowableCenter`.
  - `arm_pose_test.cc` uses `detail::armReachJoints`, `detail::standingFlagGrip`, `detail::grappleLauncherHeldPose` and the four flag constants.
  - `speed_lance_hold_test.cc` uses `detail::armSlotReadyProgress`.
  - `render/entity_effects.cpp` and `render/renderer.cpp` use the public poses.
- `.bazelrc:5-6`: `-O2 -ffp-contract=off` on every Linux build; no `-march`.
  - So the compiler never fuses a multiply and an add, and a body compiled in another translation unit computes the same IEEE results. This is why a move cannot change a pose by rounding.
- ISSUE 26-09-30-21 (`docs/issues/nit-26-09-30-21-pose-package-stale-comments.md`): its only code link is `src/unbound/animation/BUILD.bazel:37`, above the `:arm_rig` comment, whose line 40 reads "other pose target except :arm_chain, :skeleton_frame and :body_motion."
- MAP.md (animation, "Arms") lists `arm_pose.hpp` without a description.

## Design

One package, `//src/unbound/animation`, and one target, `:pose`.

Include graph:
- `arm_pose.hpp` includes `arm_reach.hpp` (new).
- `arm_reach.hpp` does not include `arm_pose.hpp`.
- `arm_reach.cpp` includes `arm_pose.hpp`, because `flagPullInGrip`'s body calls `armMotion`.
- `arm_pose.cpp` includes `arm_pose.hpp`.

There is no cycle, and every name reachable through `arm_pose.hpp` today stays reachable through it.

Rules for the move, applied to every function named in Scope:
1. The declaration stays in its header with its Doxygen verbatim (every `\brief`, `\pre`, `\detail`, `\todo ISSUE` line), its `[[nodiscard]]`, its namespace and its default arguments. The `inline` keyword is dropped.
2. The body moves unchanged to the `.cpp`, in the same namespace, without default arguments, without `inline`, and not `static` or in an anonymous namespace (tests call the `detail::` ones).
3. `inline constexpr` variables, the `static_assert`, structs and enums stay in their header.
4. Each header keeps every `#include` it has today. Each new header includes what its declarations name. Each `.cpp` includes its own header first, then what its bodies use.
5. Lambdas inside a body move with it.

Where each name lands:

| name | header | body |
|---|---|---|
| `ArmPhase`, `ArmMotion`, `ArmPose`, `k_arm_follow_through_share`, the `static_assert`, `k_arm_return_fling_share` | `arm_pose.hpp` | (data) |
| `armMotion`, `detail::grappleLauncherHeldPose`, `detail::armSlotReadyProgress`, `grappleReadyWeight`, `armWeaponBoxPose`, `armPose`, `heldPlaceablePose`, `heldDeployableState`, `heldThrowableCenter` | `arm_pose.hpp` | `arm_pose.cpp` |
| `k_flag_reach_lead_mm`, `k_flag_swing_clearance_mm`, `k_flag_swing_side_blend_mm`, `k_flag_pull_in_ns`, `detail::FlagReach` | `arm_reach.hpp` | (data) |
| `detail::armReachJoints`, `detail::armMmToLength`, `detail::armPointMm`, `detail::standingFlagGrip`, `detail::flagReach`, `detail::carriedFlag`, `flagPullInGrip`, `detail::flagReachJoints` (new) | `arm_reach.hpp` | `arm_reach.cpp` |

`arm_reach.hpp` keeps the names in the order they have in `arm_pose.hpp` today; `detail::flagReachJoints` comes right after `detail::armReachJoints`.
The comment above `namespace detail` (`// unbound::detail rather than a nested pose detail: ...`, lines 144-145) is copied above each header's first `namespace detail`.

Header file comments (plain `//`, the house style for file comments):
- `arm_pose.hpp`: the existing comment with "Pure, header-only, a function of state" changed to "Pure, a function of state".
- `arm_reach.hpp`:
  `// The utility arm reaching for a point, and the flag it reaches for: the reach lead and pull-in`
  `// constants, which flag the arm reaches for or carries, and the pull-in path of a grabbed flag.`
  `// armPose (arm_pose.hpp) poses both flag reaches through flagReachJoints. Presentation only;`
  `// pure.`

`armPose`'s body: line 642 becomes `joints = detail::flagReachJoints(root, *grip, lengths, chest);`. Lines 652-656 become:
```cpp
joints = blend(joints,
               detail::flagReachJoints(
                   root, detail::standingFlagGrip(flags[reach->index].live.position), lengths,
                   chest),
               reach->weight);
```
The result is bit for bit today's, because `flagReachJoints(root, g, lengths, chest)` returns `armReachJoints(root, g, lengths, chest.up)`.

`armPose`'s Doxygen, the two flag phrases only:
- line 484: "`reach(that grip, up)` (the hand on the travelling flag ..." becomes "`detail::flagReachJoints(R, that grip, lengths, Q)` (the hand on the travelling flag ...", rest of the sentence unchanged;
- line 492: "`blend(I, reach(G, up), w)`" becomes "`blend(I, detail::flagReachJoints(R, G, lengths, Q), w)`".
- The definition of `reach(G, hint)` (line 478) stays: the release pose still uses it.

BUILD (`src/unbound/animation/BUILD.bazel`):
- `:pose` gets `srcs = ["arm_pose.cpp", "arm_reach.cpp"]` and `"arm_reach.hpp"` in `hdrs` (alphabetical: after `arm_pose.hpp`).
- Its `deps` stay as they are: the new files use only what the old header used.
- If `python3 scripts/unused_deps.py --check` then reports a `:pose` dep as unused, that is a finding to report, not to fix by deleting the dep in this plan.
- ISSUE 26-09-30-21: delete the line `# ISSUE 26-09-30-21 Comments still say pose for the animation package`. In the next comment, "Depends on no other pose target" becomes "Depends on no other animation target". Delete `docs/issues/nit-26-09-30-21-pose-package-stale-comments.md`.

No new dependency edge: `:pose` keeps its deps and dependents. No config, binding, wire, map or replay change. No new number.

### Public API sketch

Every declaration listed in the Design table keeps its current signature and Doxygen (read them in `arm_pose.hpp` at the base commit), with `inline` dropped. The exceptions are `armPose`'s two flag phrases above. The one new declaration, in `arm_reach.hpp`, `namespace unbound::detail`:

```cpp
/// \brief The utility arm from `root` reaching its hand for the flag grip `grip`:
///   `armReachJoints(root, grip, lengths, chest.up)`, segments 1 and 2 in line and the elbow bent
///   toward `chest.up`. `armPose` poses both flag reaches through it: the approach toward a
///   standing or lying flag (blended in by the reach weight) and the pull-in of a grabbed one.
///   Pure.
/// \pre `lengths[0] == lengths[1]`; `chest.up` unit.
[[nodiscard]] std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root,
                                                          Vec3<Length> const& grip,
                                                          std::array<Length, 3> const& lengths,
                                                          BoneFrame const& chest);
```

### Blast radius

- `//src/unbound/animation:pose` (`arm_pose.hpp`, new `arm_reach.hpp`): 41 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` at `0c3d211`), of them 30 `cc_test` and 7 `cc_library`.
  - This plan recompiles them once.
  - Afterwards an edit to `arm_pose.cpp` or `arm_reach.cpp` recompiles one translation unit and relinks those 41.
- No other header changes. No dependent's source or BUILD file changes.
- Size: 6 files (`arm_pose.hpp`, `arm_pose.cpp` new, `arm_reach.hpp` new, `arm_reach.cpp` new, `BUILD.bazel`, the deleted issue file). One module. About 25-40 coder turns.

### Derived data

None:
- the poses are bit-identical (same source expressions, `-ffp-contract=off`);
- no hold table, layout, baked map, kernel hash or snapshot version reads the move;
- the `arm_layout` search and its reports call the same functions.

## Acceptance criteria

1. `git diff --name-status main...HEAD` lists exactly:
   - `M src/unbound/animation/arm_pose.hpp`
   - `A src/unbound/animation/arm_pose.cpp`
   - `A src/unbound/animation/arm_reach.hpp`
   - `A src/unbound/animation/arm_reach.cpp`
   - `M src/unbound/animation/BUILD.bazel`
   - `D docs/issues/nit-26-09-30-21-pose-package-stale-comments.md`
   - plus the tester's files, if any.
   - No `*_test.cc` and no file outside `src/unbound/animation/` and that issue file is changed.
2. Neither `arm_pose.hpp` nor `arm_reach.hpp` defines a function: `grep -nE '\) (const )?\{$|^\[\[nodiscard\]\] inline|^inline [^c]' src/unbound/animation/arm_pose.hpp src/unbound/animation/arm_reach.hpp` prints nothing.
3. Each name in the Design table is declared exactly once, in the header the table names, in the same namespace as at the base. Its declaration differs from the base only by the dropped `inline`, the trailing `;` and clang-format's re-wrapping. Its Doxygen block is byte-identical to the base, except `armPose`'s two flag phrases.
4. `arm_reach.hpp` does not include `arm_pose.hpp` (`grep -c arm_pose.hpp src/unbound/animation/arm_reach.hpp` prints 0).
5. Both flag sites call `detail::flagReachJoints`, and only the release pose still calls `detail::armReachJoints`: `grep -c 'flagReachJoints' src/unbound/animation/arm_pose.cpp` prints 2 and `grep -c 'armReachJoints' src/unbound/animation/arm_pose.cpp` prints 1.
6. `arm_pose.hpp`'s file comment no longer says "header-only".
7. `grep -rn '26-09-30-21' src tools docs/issues` prints nothing; the `:arm_rig` comment says "Depends on no other animation target".
8. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

No new test.
The contract is unchanged, and every existing test of these names (`animation:arm_pose_test`, `animation:flag_pose_test`, `app:motion_relations_test`, `app:gripper_pose_test`, `render:arm_mesh_draws_test` among the 30 dependents) is the regression net, unmodified.
`detail::flagReachJoints` is covered through `armPose`'s flag tests. A test pinning its identity with `armReachJoints(..., chest.up)` would be thrown away by `PLAN-small-6`, so none is written.
The tester confirms `git diff main...HEAD -- '*_test.cc'` is empty and reports "no test added: behaviour-preserving move".

Must not be tested: anything. In particular, not the file layout (which header declares what) and not the hint `flagReachJoints` uses.

## Playtest steps

None. Nothing a player sees changes.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own; commit after each.

1. `arm_reach.hpp` / `arm_reach.cpp`:
   - Move the flag constants, `detail::armReachJoints`, `armMmToLength`, `armPointMm`, `standingFlagGrip`, `FlagReach`, `flagReach`, `carriedFlag` and `flagPullInGrip` (declarations and Doxygen to the header, bodies to the `.cpp`).
   - Add `detail::flagReachJoints`.
   - `arm_pose.hpp` includes `arm_reach.hpp` and loses those names.
   - `armPose` (still inline in the header in this step) calls `flagReachJoints` at both flag sites, and its two Doxygen phrases change.
   - BUILD: `arm_reach.hpp` in `:pose`'s `hdrs`, `srcs = ["arm_reach.cpp"]`.
   - Commit `animation: arm_reach.hpp holds the utility arm's reach and the flag reach`.
2. `arm_pose.cpp`:
   - Move the bodies of the remaining nine functions, drop `inline`, and change the file comment.
   - BUILD: `arm_pose.cpp` first in `srcs`.
   - Commit `animation: arm_pose bodies into arm_pose.cpp`.
3. ISSUE 26-09-30-21: the BUILD comment fix, the link line removed, the issue file deleted. Commit `animation: BUILD comments name animation targets`.

Parallel: disjoint from `PLAN-shootout-5-round-gates`, `PLAN-shootout-6-waiting-view` and `PLAN-hand-carry-2b-put-away`.
- `PLAN-hand-carry-2b-put-away` edits `hand_carry.*`, `tube_switch.*`, `weapon_motion.hpp` and `human_arm_pose.hpp`, and no BUILD file ("No new BUILD edge").
- `arm_pose.hpp` reads `tubeLiftWeight` from `tube_switch.hpp`, whose signature that plan does not change.
- Must land before `PLAN-small-6-flag-reach-head-clearance` is made ready (that plan is rewritten against `flagReachJoints`).

For the orchestrator after the merge: MAP.md's animation "Arms" line gains `arm_reach.hpp` (the utility arm's reach and the flag reach: lead, pull-in, `flagReachJoints`) next to `arm_pose.hpp`.

## Out of scope / follow-ups

- `PLAN-anim-split-2-human-arm`: the same treatment for `human_arm_pose.hpp` (131 dependents), before `PLAN-small-7`.
- Trimming `arm_pose.hpp`'s includes down to what its declarations name, with dependents adding their own includes. Its own plan: it edits dependents.
- `weapon_motion.hpp` (877 lines, header-only, `:weapon`, 93 dependents) and `gait.hpp` (836 lines, header-only) are the next header-only candidates. Not drafted; a debt-critic or developer call.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (the one new function; the moved ones keep theirs).
- [x] Every number has a source (no new number; dependents counted with `bazel query`).
- [x] Every "Current state" claim is cited from code read for this plan (`arm_pose.hpp`, `BUILD.bazel`, `.bazelrc`, the users' greps).
- [x] No geometric premise (behaviour-preserving move); derived data listed (none).
- [x] No playtest step; issue 26-09-30-21 exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle (`arm_reach.hpp` does not include `arm_pose.hpp`).
- [x] Blast radius filled in; one target; 6 files.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria cover every "In" line.
- [x] Open questions empty.
