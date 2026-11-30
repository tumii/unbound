# PLAN-backside-finish-shoulder: shoulder trunks clear of the arm pads

Status: ready
Pair: low (recommendation: one module, four files, every number measured and every decision written; the coder changes one line of rule, a constant, Doxygen and the two tests that follow it)
Backlog source: docs/backlog/final-backside-redesign.md: "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float. The shoulder thrusters get an extended ridge where they can originate from, the utility arm root shall sit also on the ridge." Umbrella `PLAN-backside-finish`, part F1.
Concept sources: none beyond the backlog draft (render look).
Owner of the plan: planner + developer.

## Goal

From above, the light's shoulder trunks read as touching the utility arm's root, and the heavy's shoulder trunk runs into its arm pad. Both shoulder roots move 20 mm down the ridge, so each trunk and its lead-in clear every arm pad by at least 13 mm on every suit. This closes ISSUE 26-11-25-14. The backside series asks that nothing floats or clips; this is its last geometry residual.

## Scope

- In:
  - the shoulder root rule in `render/thruster_root.*`: the walk starts `k_shoulder_root_drop_mm` (20 mm) below `spineShoulderArm(suit).corner`, on every suit;
  - the trunk clauses in `thrusterRoots`' Doxygen:
    - the pad-cone and root-ball clause also covers a shoulder pod's CORE lead-in;
    - the stow clause gets one bounded exception for a shoulder trunk's first sample;
  - the shoulder lead-in sentence in `addThrusters`' Doxygen;
  - the two existing tests that follow the rule;
  - removing the issue's code link.
- Out:
  - the arm socket positions, `spineShoulderArm` and the pack ridge mesh (both unchanged);
  - the main and waist roots;
  - the shoulder lead-in's direction and length, which stay as today: `d = -root_tangent`, `k_thruster_lead_in_mm`. Probe bf1-1 showed that a level lead-in (`thrusterLeadDirection`) or a half-length one does not clear the heavy's pad: −14.56 mm and −0.12 mm at today's root;
  - F2 and F3 of the umbrella.

## Decided with the developer (planner session 2026-11-30)

- ISSUE 26-11-25-14 (a): the thruster root moves, not the utility arm.
- (b), the heavy: the same 20 mm drop on every suit, not a shortened or rerouted lead-in.
  - The data: probe bf1-1 found the heavy's trunk itself at 1.24 mm from its pad, not the issue file's 16.13 mm, and its lead-in at −0.12 mm. The half-length lead-in stays at −0.12; the level one gets worse.
  - One rule, no per-suit special case.
- The medium's moved root grazes eight medium-slot stowed guns by 0.65 mm with its first trunk sample, the root itself. The developer accepts this (bf1-2), so the stow clause carries a 1 mm exception for that sample. The medium does not need the drop for its pad (20.17 mm today), but it gets it, because the rule is uniform.

## Current state

- `src/unbound/render/thruster_root.cpp` `shoulderRoot` (line 74, carrying `// ISSUE 26-11-25-14 Shoulder trunks run close to the arm pads`):
  - `start = spineShoulderArm(suit).corner`, `axis = unit(center - start)`;
  - it walks `s = 0, 0.25, …` until `spineRidgeOutsideMm >= 0`;
  - `point = round(exit - k_root_sink_mm axis)`, `tangent = axis`;
  - then it mirrors to the pod's side.
- The rule is documented in `thruster_root.hpp` `thrusterRoots`, bullet `k_shoulder`, together with the trunk clauses:
  - pad cone and root ball of every `armSockets` entry;
  - no sample inside a stow solid of `armLayoutStowsAt(suit, F)`.
- `src/unbound/render/entity_effects.cpp:610-616` (`addThrusters`, `k_tentacle_stalk`, CORE): a shoulder pod's drawn path is `{thrusterLeadIn(root, tangent, -tangent), stalk.curve}`. The lead-in runs `k_thruster_lead_in_mm` back along the trunk's line. `entity_effects.hpp:506-516` documents it as "continues the trunk's own line into the ridge's top corner".
- Sockets (bf1-1, body frame mm, `j` = joint radius):
  - light: utility root `(0, -140, 1465)`, `j` 38.5;
  - medium: utility root `(0, -175, 1615)`, `j` 38.5;
  - heavy: two roots `(±230, -150, 1850)`, `j` 38.5.
  The light's and the medium's arm stands on the mirror plane between the two shoulder trunks.
- Tests:
  - `src/unbound/render/thruster_root_test.cc` `ARightShoulderRootLeavesTheRidgesTopCornerStraightTowardItsOrb` (line 1007) recomputes the walk from `corner`;
  - `NoRidgeOrShoulderTrunkOfAnyAllowedJetEntersAStowSolid` (line 429) checks every sample;
  - `NoTrunkOfAnyAllowedJetTouchesAnArmSocketsPadConeOrRootBall` (line 1134) checks trunks only, not the lead-in;
  - `AShoulderLeadInStartsDeeperInTheSpineRidgeThanItsRoot` (line 1190).
- `docs/issues/low-26-11-25-14-shoulder-trunk-pad-clearance.md`: items (a) and (b). Its heavy trunk figure (16.13 mm) is stale; measured 1.24 mm.
- `docs/status/presentation.md` says "shoulder roots on the ridge's top corners" and "a shoulder trunk's lead-in instead continues its own line into the ridge's top corner".

## Design

All of it lies in `//src/unbound/render`. No new dependency edges, no sim, wire or thread change.

- `thruster_root.hpp`: a new constant `k_shoulder_root_drop_mm = 20.0`, placed after `k_root_sink_mm`. Source: probes bf1-1 and bf1-2. 20 mm is the smallest 5 mm step at which the light clears its pad by 15 mm or more on the trunk (20.12) and nearly so on the lead-in path (17.52), with the lead-in still deeper in the ridge than the root. At 30 mm the light's lead-in no longer starts deeper (bf1-1).
- `thruster_root.cpp` `shoulderRoot`: `V const start{corner[0], corner[1], corner[2] - k_shoulder_root_drop_mm};`. Everything else is unchanged: the walk, the sink, rounding and mirroring. Delete the `// ISSUE 26-11-25-14` line above it.
- The `thrusterRoots` Doxygen changes as in the sketch below.
- `entity_effects.hpp`: in the `k_tentacle_stalk` bullet, "(the lead-in continues the trunk's own line into the ridge's top corner)" becomes "(the lead-in continues the trunk's own line into the spine ridge)". Doxygen only; no code change in `entity_effects.cpp`.
- Measured results at the 20 mm drop (bf1-2, the production rule applied). Margins are in mm: pad-cone or ball distance less the sample radius; the stow figure is box distance less radius.

  | suit | root `(r, f, u)` today → new | pad: lead-in path at idle | pad: trunk, every allowed jet | root ball | stow (worst) | resting tube arms |
  |---|---|---|---|---|---|---|
  | light | (77,-125,1427) → (82,-127,1413) | 3.29 → 17.52 | 11.26 → 20.12 | 31.85 | passes | 261.88 |
  | medium | (95,-149,1577) → (100,-151,1563) | 20.17 → 32.27 | 30.97 → 38.32 | 47.30 | −0.65, sample 0 only | 30.76 |
  | heavy | (277,-193,1805) → (282,-198,1794) | −0.12 → 13.22 | 1.24 → 13.33 | 26.37 | passes | 95.17 |

  The medium's −0.65 is its shoulder trunks' first sample (arc 0) against eight medium-slot stow solids (weapons 12, 13, 21, 22, 24, 25, 27, 28), in every trunk direction. No other stow sample fails. Every other render, `tools/arm_layout` and manual target passed: 155 targets, the only failures in `thruster_root_test` and both named above.

### Public API sketch

`src/unbound/render/thruster_root.hpp`:

```cpp
/// \brief How far below the spine ridge's top corner (`spineShoulderArm(suit).corner`, mm) a
///   shoulder root's walk starts, so the shoulder trunk and its CORE lead-in clear the arm pads
///   (measured).
inline constexpr double k_shoulder_root_drop_mm = 20.0;
```

`thrusterRoots`: replace the `k_shoulder` bullet with:

```cpp
///   - `k_shoulder`: `bone == k_chest`, `arrival_reach_mm` and
///     `arrival_reach_long_mm` `+inf`. Built on the right, mirrored
///     to the pod's side. With `A = spineShoulderArm(suit)` (render/pack_ridge.hpp), the walk's
///     start `S = A.corner - (0, 0, k_shoulder_root_drop_mm)` and `a = unit(c - S)` (right twin):
///     `point = round(X - k_root_sink_mm a)` (whole mm), `X` the first point `S + s a`, `s = 0,
///     0.25, 0.5, …` mm, with `spineRidgeOutsideMm(suit, X, 0) >= 0`; `tangent = a`. `S` lies
///     inside the spine ridge (`spineRidgeOutsideMm(suit, S, 0) < 0`) on every shipped suit. So
///     the trunk leaves the ridge a little below its top corner (by the arm's tip on the light
///     and medium, under the anvil's rear corner on the heavy) straight toward its orb;
```

In the trunk clauses, replace the pad-cone bullet and the stow bullet with:

```cpp
///   - every sample's surface clears every arm socket's pad cone and root ball (`armSockets`, the
///     pad profile of `buildArmPadMesh`, render/mount_mesh.hpp, and the ball of
///     `joint_radius_mm` about `root`); on a shoulder pod, at `k_thruster_idle_axis` to `c`, the
///     same holds for every sample of CORE's drawn path `sampleTube({thrusterLeadIn(point,
///     tangent, -tangent), T.curve}, k_thruster_stalk_samples, k_thruster_stalk_radius_mm,
///     k_thruster_stalk_radius_mm)` (render/thruster_stalk.hpp; `T` the trunk's
///     `thrusterStalk`), its lead-in included;
///   - on a ridge pod's or a shoulder's trunk no sample's surface (centre less radius) lies inside
///     a stow solid of `armLayoutStowsAt(suit, F)` (animation/arm_layout.hpp), small or medium
///     slot, except a shoulder trunk's first sample (the root, arc 0), whose surface may lie up
///     to 1 mm inside one (as found: 0.65 mm, the medium's medium-slot stows);
```

In the closing paragraph, "they end on every shipped suit (the shoulder's corner lies inside the ridge and its orb's centre outside; …)" becomes "(the shoulder's start `S` lies inside the ridge and its orb's centre outside; …)".

`src/unbound/render/entity_effects.hpp`, `addThrusters`, `k_tentacle_stalk`: replace "(the lead-in continues the trunk's own line into the ridge's top corner)" with "(the lead-in continues the trunk's own line into the spine ridge)". The rest of the bullet holds as written, including "on a shoulder pod `s` lies inside `spineRidgeOutsideMm`, deeper than the root" (bf1-2: `lead1_deeper=1` on every suit).

### Blast radius

- `render:thruster_root`: 55 rdeps.
- `render:entity_effects`: 23 rdeps (Doxygen only).
- Where the 55 rdeps live:
  - 27 in `//src/unbound/render`;
  - 6 in `//src/unbound/app`;
  - 6 in `//tests/render_sim`;
  - 5 in `//dist`;
  - 4 in `//tools/arm_layout`, via `render:thruster_trunk`;
  - 3 in `//tools/mesh_stats`;
  - 2 in `//tools/scene_viewer`;
  - 1 is `//:smoke`, 1 a scratch probe.
  All of them reach the change through render. No header outside render changes.
- Size: four changed files in one module (`thruster_root.hpp`, `thruster_root.cpp`, `entity_effects.hpp`, `thruster_root_test.cc`). About 20 coder turns.

### Derived data

- `render:thruster_trunk` `restThrusterTrunks` (the tube search's obstacles) moves with the shoulder roots. `tools/arm_layout` tests all pass at the new roots (bf1-2), and the resting tube-arm clause holds with at least 30.76 mm (medium). The baked `k_tube_rows` are not re-searched: out of scope.
- Stills under `generated/sv/backside-shoulder-waist-roots/` are out of date; the art critic's shots below replace them.
- Kernel hash, snapshot version, hold tables and maps are untouched.
- Relation tests the new roots must satisfy, with the bf1-2 margins:
  - pad cone: table above;
  - root ball: 26.37 or more;
  - stow solids: −0.65 on the medium's root sample (excepted, bound 1 mm), otherwise passing;
  - resting tube arms: 30.76 or more;
  - helmet sweep: 77.89 or more;
  - lead-in deeper than the root: holds;
  - every other `thruster_root_test`, `pack_ridge_test`, `spine_shoulder_arm_test`, `suit_mesh_test` and `entity_effects_test` clause: passing.

## Acceptance criteria

1. `src/unbound/render/thruster_root.hpp` declares `k_shoulder_root_drop_mm` with the Doxygen above, and the `k_shoulder` bullet, the pad-cone bullet, the stow bullet and the closing paragraph read as in the sketch.
2. `shoulderRoot` in `thruster_root.cpp` starts its walk at `corner - (0, 0, k_shoulder_root_drop_mm)`. The `ISSUE 26-11-25-14` line is gone: `grep -rn "26-11-25-14" src` is empty.
3. `entity_effects.hpp`'s shoulder lead-in sentence reads "into the spine ridge"; `entity_effects.cpp` is unchanged.
4. `thruster_root_test` `ARightShoulderRootLeavesTheRidgesTopCornerStraightTowardItsOrb` recomputes the walk from `S = corner - (0, 0, k_shoulder_root_drop_mm)` and passes on every suit (the coder follows the rule change).
5. `thruster_root_test` `NoRidgeOrShoulderTrunkOfAnyAllowedJetEntersAStowSolid` allows a shoulder trunk's first sample to come 1 mm inside, and only that sample; it passes on every suit (the coder follows the contract change).
6. A test asserts the shoulder lead-in path's pad-cone and root-ball clearance on every suit, and passes.
7. `tools/run_tests.sh` passes, as do the manual targets `//src/unbound/render:pack_ridge_test`, `:mount_mesh_test`, `:suit_mesh_test`, `:suit_mesh_quality_test`, `:feature_mesh_smoke_test` and `:surface_nets_band_smoke_test`, plus the merge gates.

## Test contract

`thrusterRoots(suit)`, shoulder pods, every suit, both twins:
- Rule:
  - the right twin's `point` lies within 0.87 mm of the walk from `S` (rounding);
  - `tangent == unit(c - S)` within 1e-9;
  - `S` lies inside the spine ridge;
  - the left twin mirrors exactly.
- Drawn path at `k_thruster_idle_axis`:
  - every sample of `{thrusterLeadIn(point, tangent, -tangent), T.curve}` has pad-cone distance at least its radius;
  - its distance to each socket's root ball is at least `joint_radius_mm` plus its radius, for every `armSockets` entry.
- Stow clause:
  - sample 0 of a shoulder trunk is at least radius − 1 mm from every stow solid;
  - every later sample is at least its radius away;
  - every main and waist sample is at least its radius away;
  - all of this for every allowed jet and the idle axis.
- The existing shoulder clauses keep passing as they are: lead-in deeper than the root, helmet, tube arms, stilts.

Do not test:
- the value 20;
- the measured margins (13.22, 17.52 and so on);
- the 0.65 mm graze value;
- which stow weapons graze.
Use relations only; the suits are re-tuned by hand.

Smoke: the existing `entity_effects_test` and render smoke draw every suit's shoulder trunks through `addThrusters` and keep passing.

## Playtest steps

P-REN-135, Shoulder trunks clear of the arm pads:
- Setup: `./play`, team CORE, each suit (light, medium, heavy), full loadout (light: sword, pistol, disc_launcher_s; medium and heavy: also disc_launcher_m), third person at 1280x720.
- Views: from above-behind at 2 m and from the exact side at 3 m; idle, then jet up, sideways and back.
- Correct:
  - on the light, a visible gap separates each shoulder trunk's base from the utility arm's round pad, both from above and from behind;
  - on the heavy, the shoulder trunk leaves the anvil below its rear corner without touching the arm pad;
  - on the medium, the trunk base sits beside the stowed medium launcher without visible overlap.
- Wrong: a trunk base reads as fused with the arm pad or the arm's root.
- Over-corrected: the trunk visibly starts from the ridge's flank rather than near its top, or looks detached from the ridge.

P-REN-128's line "Also: on CORE light the shoulder trunk bases sit close against the utility arm's root …" is dropped when this lands (orchestrator).

## Sequencing

1. `thruster_root.hpp`: add the constant and update the Doxygen. `thruster_root.cpp`: the new start, and delete the ISSUE line. `entity_effects.hpp`: the sentence. In the same commit, `thruster_root_test.cc`: make the two tests follow (acceptance criteria 4 and 5); otherwise the tree is red. Build and run `bazel test --config=quiet //src/unbound/render:thruster_root_test //src/unbound/render:pack_ridge_test //src/unbound/render:entity_effects_test //tools/arm_layout/...`.
2. `tools/run_tests.sh --config=quiet`, the six manual render targets named in acceptance criterion 7, and the merge gates.

The plan's files are disjoint from `PLAN-backside-finish` F2 and F3, which are not yet written; F2 will touch `pack_ridge.cpp` and `suit_mesh.cpp`. It can run alongside any plan that does not edit `render/thruster_root.*`.

Orchestrator on landing:
- delete `docs/issues/low-26-11-25-14-shoulder-trunk-pad-clearance.md`;
- update `docs/status/presentation.md`: shoulder roots "a little below the ridge's top corners", and the lead-in "into the ridge";
- trim P-REN-128.

Art critic shots (scene viewer, 10 ms multiples), CORE, at 200 ms:
- build: `bazel build //tools/scene_viewer`;
- common arguments: `--slot 1 --suit-model mesh --ego-team 1 --camera free --camera-frame body`, with the weapons of the playtest step;
- top: `--camera-at 0,-800,<r+1500> --look-at 0,-180,<r+400> --size 1920x1080`;
- quarter: `--camera-at 900,-1100,<r+800> --look-at 0,-150,<r+400>`;
- `r` per suit: light 1000, medium 1120, heavy 1200 (as `generated/sv/backside-shoulder-waist-roots/shots.sh`).

## Probes

- bf1-1: `generated/probe/bf1-1/`, BASE dc48d44. Pad, ball, helmet and tube margins of the shoulder paths at today's root and for walk starts moved rearward, downward or outward by 0–40 mm; lead-in variants. Sanity passed: the walk reproduces `thrusterRoots` exactly, `leadIn` reproduces `thrusterLeadIn`, and the issue's light 3.29, medium 20.17 and heavy −0.12 reproduce. The heavy trunk's 16.13 does not (1.24 measured).
- bf1-2: `generated/probe/bf1-2/`, BASE edb3bfc (on bf1-1). The production rule at 20 mm: sanity passed (the walk from `S` reproduces the new roots, and margins equal bf1-1's down-20 rows). The full render, `tools/arm_layout` and manual suite gave exactly the two failures named above.

## Out of scope / follow-ups

- F2 `backside-finish-deep` and F3 `backside-finish-shading` (umbrella `PLAN-backside-finish`).
- Re-searching `k_tube_rows` against the moved shoulder trunks: not needed, since the tube clause holds with at least 30.76 mm.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none new).
- [x] Every number has a source (bf1-1, bf1-2), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry probe results with passed sanity lines; derived data is listed.
- [x] P-REN-135 is free (the last is P-REN-134); ISSUE 26-11-25-14 exists; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; render only; four files.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
