# PLAN-thruster-root-thick: thruster trunks as thick at the body as at the nozzle

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster carriers), through ISSUE 26-11-02-12 and ISSUE 26-11-16-01 item (b); the developer chose "thickness 1.0 first, a fairing only if the pictures still show stubs" on 2026-11-18.
Concept sources: none in `guidance/`. Art source: `docs/background/core.md` "**Thrusters.** Short, thick trunks that swivel to vector thrust."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE's and DEEP's thruster trunks are thinner at the body than at the nozzle and read as clubs; the heavy's upper-layer trunks start as free domed stubs 3 mm off the back. Trunks get one radius from root to nozzle. On the lanes as they are, neighbouring trunks then merge over their first 40 mm into one thick base, and the upper-layer starts reach into the back and into their neighbours.

## Scope

- In:
  - `k_thruster_root_share` is deleted; a trunk and its socket sphere have the stalk radius everywhere.
  - The pair-overlap relation of `thrusterRoots` applies from `k_root_merge_drop_mm` below a pair's higher root; above it trunks may merge.
  - ISSUE 26-11-02-12 closes (file and code link deleted).
- Out (non-goals and follow-ups):
  - Lanes, layers, knees, root positions, `k_root_tube_drop_mm`'s value: unchanged (see Design for why).
  - A fairing or mound on the back: not built (does not fit, see Design).
  - MERC's stilts (`k_thruster_stilt_*`): unchanged.
  - ISSUE 26-11-16-01: stays open; item (b) is judged from this plan's pictures by the developer, item (c) is his.
  - The trunk-to-nozzle join (`PLAN-thruster-trunk-join`): separate.

## Current state

Read at `049f52c`.

- `src/unbound/render/thruster_stalk.hpp`: `k_thruster_stalk_radius_mm` = 25; `k_thruster_root_share` = 0.75 with `\todo ISSUE 26-11-02-12`.
- `src/unbound/render/entity_effects.cpp`: the file-local `thrusterStalkPath` samples a trunk with `sampleTube(spans, k_thruster_stalk_samples, k_thruster_root_share * stalk.radius_mm, stalk.radius_mm)` (two calls, with and without a knee) and its Doxygen says "tapering over the whole path"; `addThrusterStalkEnds` draws the socket sphere with `k_thruster_root_share * stalk.radius_mm`. `entity_effects.hpp`, `addThrusters`' Doxygen, states both.
- `src/unbound/render/thruster_root.hpp`: `thrusterRoots`' Doxygen: "radius `k_thruster_root_share k_thruster_stalk_radius_mm` to `k_thruster_stalk_radius_mm`" and "ridge trunks of one side overlap each other by at most `k_root_pair_overlap_max_mm` at `k_thruster_idle_axis` (sample surfaces)"; `k_root_tube_drop_mm` = 24, "the trunk's root radius plus a gap"; `k_root_layer_mm` = 32, `k_root_sink_mm` = 10: an upper-layer root's centre stands 22 mm off the back.
- Tests that compose a trunk with the share: `thruster_root_test.cc` (`trunkAlong`), `entity_effects_test.cc` (`expectTrunkAheadOfItsRoot`). The overlap relation is `ThrusterRootsTest.RidgeTrunksOfOneSideOverlapAtMostTheAllowedDepthAtRest`.
- Issues: `docs/issues/*26-11-02-12*` (decide the taper), `docs/issues/low-26-11-16-01-thruster-trunk-transition.md` (b) (free stubs).

## Design

One radius: every `k_thruster_root_share * R` becomes `R`. Nothing else in the trunk rule changes.

Probes (all sanity lines held, no fixes):

- `generated/probe/roots-3/` (BASE `049f52c`): with the share at 1.0 and the overlap rule below, the whole suite passes (754 targets).
- `generated/probe/roots-1/` (BASE `dfeed76`): at share 1.0 on today's lanes only the overlap test fails. Wider lanes (pitch 44 to 52, layer 36 to 44) put the heavy's upper main trunk into a stowed small gun and keep overlaps above 6 mm: lanes stay.
- Where the overlap lies (`roots-3`, per pair of one side, sample surfaces at the idle axis): with both centres at least 40 mm below the pair's higher root point, at most 5.6 mm (heavy `k_main_lower` against `k_main_lower_outer`; medium 1.5); nearer the roots up to 16.7 mm on the heavy and 13.5 mm on the medium. So trunks merge over their first 40 mm and keep the 6 mm rule below.
- `generated/probe/roots-4/` (BASE `049f52c`): lowering the root row to 30 or 27 mm below the carrier tube fails (a stowed gun at 30, the knee stand-off at both): `k_root_tube_drop_mm` stays 24; only its comment changes.
- `generated/probe/roots-2/` (BASE `a311198`): a fairing of the trunk radius plus 5 mm over the first 40 mm cuts 3.5 mm into a stowed small gun on the heavy, and on the medium and heavy trunk centres there lie up to 3 mm inside firable exhaust columns, so a body-skin solid would be carved open. Sinking the upper-layer roots does not help. No fairing.

Stubs: an upper-layer root's centre stands `k_root_layer_mm - k_root_sink_mm` = 22 mm off the back. At radius 18.75 its dome floats 3 mm off the back; at 25 it reaches 3 mm into the back and 12 to 17 mm into its lower neighbours. Whether that reads as one base is the art critic's and the developer's call.

Rule for the overlap relation: for two ridge trunks of one side at `k_thruster_idle_axis`, with `u = max(point_a.up, point_b.up) - k_root_merge_drop_mm`, every pair of samples whose centres both lie at or below `u` overlaps by at most `k_root_pair_overlap_max_mm`. Pairs with a centre above `u` are not bounded.

Numbers: `k_root_merge_drop_mm = 40.0` (engineering: the smallest of 40, 60, 80 at which the rule holds on every suit), in `thruster_root.hpp`.

### Public API sketch

`src/unbound/render/thruster_stalk.hpp`: delete `k_thruster_root_share` with its `\todo`. `k_thruster_stalk_radius_mm`'s brief becomes: "A stalk's radius (mm), the same from its root to its nozzle: 1.25 times the flame's base radius of 20 mm."

`src/unbound/render/thruster_root.hpp`:

```cpp
/// \brief How far a ridge pod's root cast sits below the lower edge of the small slot's carrier
///   tube (mm): about one trunk radius (engineering).
inline constexpr double k_root_tube_drop_mm = 24.0;

/// \brief How far below the higher of their two roots (mm) two ridge trunks of one side may merge:
///   above that height they sink into each other as one base, below it
///   `k_root_pair_overlap_max_mm` bounds them (engineering).
inline constexpr double k_root_merge_drop_mm = 40.0;
```

`k_root_pair_overlap_max_mm`'s brief becomes: "How far any two ridge trunks of one side may sink into each other at rest below their merge height (mm) (engineering)."

`k_root_layer_mm`'s brief gains: "; with `k_root_sink_mm` an upper-layer root's centre stands less than one stalk radius (render/thruster_stalk.hpp) off the back, so its start reaches into the back".

`thrusterRoots`' `\detail`:
- "radius `k_thruster_root_share k_thruster_stalk_radius_mm` to `k_thruster_stalk_radius_mm`" becomes "radius `k_thruster_stalk_radius_mm` throughout".
- the last relation becomes:

```
///   - two ridge trunks of one side at `k_thruster_idle_axis`, with `u` the higher of their two
///     `point.up` less `k_root_merge_drop_mm`: every two samples, one of each, whose centres both
///     lie at or below `u` overlap by at most `k_root_pair_overlap_max_mm` (sample surfaces);
///     samples above `u` may merge.
```

`src/unbound/render/entity_effects.hpp`, `addThrusters`' stalk bullet: "`Q = sampleTube({T.curve}, k_thruster_stalk_samples, k_thruster_root_share T.radius_mm, T.radius_mm)`" becomes "`Q = sampleTube({T.curve}, k_thruster_stalk_samples, T.radius_mm, T.radius_mm)`"; "and one taper over the whole trunk" becomes "and one radius over the whole trunk"; "a socket sphere of `k_thruster_root_share T.radius_mm`" becomes "a socket sphere of `T.radius_mm`".

`entity_effects.cpp`: the three uses and `thrusterStalkPath`'s Doxygen ("one radius, the stalk's, over the whole path").

### Existing tests

- `thruster_root_test.cc`: `trunkAlong` samples with `k_thruster_stalk_radius_mm` twice; `RidgeTrunksOfOneSideOverlapAtMostTheAllowedDepthAtRest` bounds only sample pairs at or below `u` (the rule above).
- `entity_effects_test.cc` `expectTrunkAheadOfItsRoot`: the same radius change.
- No other test failed in `roots-3`.

### Blast radius

| Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|
| `//src/unbound/render:thruster_stalk` | 26 |
| `//src/unbound/render:thruster_root` | 25 |
| `//src/unbound/render:entity_effects` | 23 |

One module (`render`). Changed files: `thruster_stalk.hpp`, `thruster_root.hpp`, `entity_effects.{hpp,cpp}`, `thruster_root_test.cc`, `entity_effects_test.cc`, the issue file, the shots script. About 40 coder turns without art rounds.

### Derived data

None checked in. Roots do not move (the root rule does not read the radius). No simulation, wire or map input.

## Acceptance criteria

- `tools/run_tests.sh` passes.
- `grep -rn "k_thruster_root_share\|26-11-02-12" src unbound tools` is empty; the issue file of ISSUE 26-11-02-12 is deleted.
- A trunk's sampled path has `radius_mm == k_thruster_stalk_radius_mm` at every sample, with and without a knee; the socket sphere has that radius.
- `thruster_root.cpp` is not in the diff; `thrusterRoots` returns what it returned before.
- For every suit and every two ridge trunks of one side at the idle axis, the relation of Design holds with `k_root_merge_drop_mm`.
- MERC's `before/` and `after/` shots are identical.
- The commit message names `generated/sv/thruster-root-thick/` with `before/` and `after/` shots (see Playtest steps).

## Test contract

Trunk radius (through `thrusterRoots`, `thrusterStalk`, `thrusterDropSpan`, `sampleTube` as `thruster_root.hpp` composes a trunk): every sample of every trunk of every suit, idle axis and every allowed jet, has radius `k_thruster_stalk_radius_mm`.

Merge relation, every suit, every two ridge pods of one side, idle axis: with `u` as documented, sample pairs with both centres at or below `u` overlap by at most `k_root_pair_overlap_max_mm`. A pair that has no such samples (the waist trunk rises from its root) asserts nothing. Do not assert that trunks do merge above `u`.

Relation between the constants: `k_thruster_stalk_radius_mm > k_root_layer_mm - k_root_sink_mm` (an upper-layer root's start reaches the back).

Every other relation of `thrusterRoots`' Doxygen (ahead of the root, body depth, ridges, stow solids, seat form) holds unchanged at the new radius, for the idle axis and every allowed jet.

Smoke: `thrusterPodPoses` at rest for each suit; the trunk composed from each pod's pose stays ahead of its root for every allowed jet (the existing `ThrusterPodPosesTest` case at the new radius).

Must not be tested: 25, 40, 5.6 or any overlap in mm beyond the documented bound; how deep trunks merge above `u`; renderer draw counts; MERC's stilt radii.

## Playtest steps

One step, the next free `P-REN-<NN>`.

- Thick thruster trunks (CORE and DEEP, each suit; third person from behind and the rear quarter within 2 m, no gun stowed, then with small and medium guns stowed; jet up and dash once). Correct: each trunk is one even thickness from the back to its nozzle; on the heavy the trunks of a side come out of the back as one thick bundle that splits toward the thrusters. Wrong: a domed stub standing free of the back or of its neighbours; a trunk through a stowed gun or a carrier tube; DEEP's rings or CORE's stripes cut by a neighbouring trunk below the bundle. Over: the bundle reading as one shapeless lump with no single trunk to follow. If the heavy's upper trunks still read as stubs, say so: item (b) of ISSUE 26-11-16-01 then stays open for a fairing.

Shots for the art critic in `generated/sv/thruster-root-thick/{before,after}/<faction>/`, by a script `generated/sv/thruster-root-thick/shots.sh` modelled on `generated/sv/thruster-roots-stacked/extra.sh` (before from `main`'s scene viewer binary, after from the branch's). Per faction (`--ego-team` 0 merc, 1 core, 2 deep), common flags `--suit-model mesh --size 1280x720 --camera free --camera-frame body`, `bare` = `--weapons sword,none,none,none,none,none`, `stowed` = `--weapons sword,chaingun_s,impaler_m,none,none,none`:

| Name | `--suit` | Weapons | `--camera-at` | `--look-at` | Extra |
|---|---|---|---|---|---|
| `heavy_above_clay` | heavy | bare | `650,-800,1750` | `170,-180,1300` | `--fov 30 --mesh-view clay --at 500` |
| `heavy_quarter_clay` | heavy | bare | `750,-850,1200` | `60,-170,1230` | `--fov 30 --mesh-view clay --at 500` |
| `heavy_quarter` | heavy | bare | `750,-850,1200` | `60,-170,1230` | `--fov 30 --at 500` |
| `heavy_low_back` | heavy | bare | `0,-1150,900` | `0,-170,1240` | `--fov 35 --at 500` |
| `heavy_profile_clay` | heavy | bare | `1100,-190,1240` | `0,-190,1240` | `--fov 25 --mesh-view clay --at 500` |
| `heavy_quarter_stowed` | heavy | stowed | `750,-850,1000` | `60,-170,1230` | `--fov 30 --at 500` |
| `heavy_profile_stowed` | heavy | stowed | `1100,-190,1240` | `0,-190,1240` | `--fov 25 --at 500` |
| `medium_quarter_clay` | medium | bare | `700,-800,1120` | `50,-150,1150` | `--fov 30 --mesh-view clay --at 500` |
| `medium_low_back` | medium | bare | `0,-1100,820` | `0,-150,1160` | `--fov 35 --at 500` |
| `light_quarter_clay` | light | bare | `650,-750,1000` | `45,-120,1030` | `--fov 30 --mesh-view clay --at 500` |
| `heavy_jet_up` | heavy | bare | `750,-850,1200` | `60,-170,1230` | `--fov 30 --glow-percent 0 --do "jet:800@0,thrust_z:u:800@0" --at 300` |

## Sequencing

1. `shots.sh` and the `before/` shots.
2. `thruster_root.hpp`: `k_root_merge_drop_mm`, the briefs, the `\detail` edits. `thruster_root_test.cc`: the overlap test by the new rule (it still passes at the old radius, a weaker bound).
3. `entity_effects.{hpp,cpp}`, `thruster_root_test.cc` `trunkAlong`, `entity_effects_test.cc`: the stalk radius in place of the share; then `thruster_stalk.hpp`: delete the constant and its `\todo`; delete the issue file. One commit (the constant's last uses and its deletion).
4. The `after/` shots.

Cannot run side by side with `PLAN-thruster-trunk-join` (same section of `entity_effects.cpp`, same header); run it after that plan. Its numbers hold either way (the merge relation was measured with and without that plan's trunk end: 5.6 mm both times). Disjoint from `PLAN-pack-tuck-carve` and `PLAN-heavy-shoulder-pod-clear`.

## Out of scope / follow-ups

- A fairing, if the pictures still show stubs: it would have to be a collar with about 1 mm of skin toward the stowed gun on the heavy and cut by the exhaust columns; probe `roots-2` has the numbers.
- Trunk starts inside firable exhaust columns on the medium and heavy (a flame can pass through a neighbouring trunk's first 40 mm): seen in `roots-2`, exists today, not measured further; a candidate issue for the orchestrator (area render-3d, `thruster_root`).
- The merge relation's margin is 0.4 mm on the heavy (5.6 of 6): any later move of lanes, knees or orbs must re-run it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration is quoted with its Doxygen.
- [x] Every number has a source; `22 = 32 - 10`, `25 - 22 = 3`, `22 - 18.75 = 3.25`, recomputed; the 5.6 and 1.5 are probe rows.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premises carry probe results with passed sanity lines; derived data is listed.
- [x] The playtest ID is left to the orchestrator; ISSUE 26-11-02-12 and 26-11-16-01 exist; shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no tree-wide header; the plan fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: how the merged bundle looks (the prober cannot render); whether a thicker trunk start touches the small slot's carrier tube (the root's top edge now reaches the tube's lower edge height within 1 mm; by the base points alone they are about 7 mm apart on the heavy, the tube's direction was not read); the camera framings of the medium and light shots (scaled from the heavy's by eye).
