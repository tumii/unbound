# PLAN-pack-ridge-cut: cut the pack at the lowest stow on every faction

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "backpack is still a slab and not part of the armor, remove anything below the lowest weapon stow."; DEEP armors: "same backpack and thruster antenae findings". Planning session: MERC also shortens its pack; its orbs stay and stand on stilts.
Concept sources: `guidance/unbound - armors - public summary.csv` row `general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere"`; `docs/background/suit.md` "Pack: A ridge along the upper spine, deeply integrated. No separate box, no jetpack."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Depends on `PLAN-thruster-tentacles`: thrusters must already be rooted on the body, so removing the housings leaves nothing floating. First of two: `PLAN-pack-ridge-armour` integrates the ridge into the CORE and DEEP armour.

## Goal

The drawn pack becomes the spine ridge `suit.md` asks for: no slab below the lowest stow, no shoulder wings, no housings. The lower back shows the suit itself and the roots of its thrusters.

## Scope

- In: on every faction the `k_backpack` part draws the pack body cut off at `stow_floor_up`, plus the arm sockets. The shoulder wings and every housing, chest and foot, leave the drawn suit.
- Out:
  - CORE's and DEEP's skin on the ridge (`PLAN-pack-ridge-armour`);
  - the flame obstacle: `packBodyOutsideMm` and `buildThrusterClearance` stay as they are, so `thrusterFiring` keeps every outcome; flames only ever had to clear the old body, and a smaller body cannot newly block them;
  - the `k_backpack` part's landmark data, stows, tube roots, arm sockets;
  - deleting the code this leaves unused (see follow-ups).

## Current state

- `render/suit_mesh.cpp`, end of `buildSuitMeshes`: `k_backpack` slot = `buildPackShellMesh(suit, chest_joint)`, then `buildThrusterHousingMesh` for each `packChestHousings(suit)`, then `buildArmSocketMesh` per `armSockets(suit)`. Right `k_shin` base appends `buildThrusterHousingMesh` for its foot pods.
- `animation/pack_shell.hpp`: `packBodyOutsideMm` (spine, cowls, bosses; orb cavities and exhaust cuts), `packShellBounds`; "every cowl lies at or below `suitGeometry(suit).stow_floor_up`".
- `animation/pack_wings.hpp`: `packShellOutsideMm`, the wings, `packChestHousings`.
- `render/mount_mesh.cpp` `buildPackShellMesh`: surface nets, cell `k_pack_cell_mm`, nine grid shifts, the first without a folded triangle.
- `suitGeometry(suit).stow_floor_up` (`suit_geometry.hpp`), shipped 1010, 1131, 1211 mm.
- `tube_arms.hpp`: tube bases on the pack's side edges at each slot's stow height, above that floor; `animation/arm_layout.hpp` and the stows read the landmark, not the drawn shell.
- `tests/render_sim/suit_mesh_step_world_test.cc`, `pack_shell_measure_test.cc`, `pack_shell_contract_test.cc`, `render/suit_mesh_test.cc`, `render/mount_mesh_test.cc` read these.
- Issues: ISSUE 26-10-20-07 (a), ISSUE 26-10-24-02, ISSUE 26-10-21-17 lose their subject with this plan; the orchestrator closes or rewrites them on the critic's word.

## Design

Module touched: `render`. New leaf `render/pack_ridge.{hpp,cpp}` (deps `:mount_mesh`, `:entity_vertex`, `//src/unbound/animation:pack_shell`, `//unbound/modelling:suit`, `//unbound/modelling:frame_offset`); `:suit_mesh` depends on it. No `animation -> render` edge is added: the leaf reads animation, as `mount_mesh` does.

- Solid: `packRidgeOutsideMm(suit, r, f, u) = smax_{2t}(packBodyOutsideMm(suit, r, f, u), stow_floor_up - u)`, `t = k_pack_shell_mm`. So it is the existing body above the floor with a rounded bottom edge: spine, bosses, relief and exhaust cuts come along, the cowls go.
- Mesh: `buildPackRidgeMesh`, the same grid-shift search as `buildPackShellMesh`, over `packShellBounds(suit)` with its low `up` raised to the floor less two cells. To reuse it, `mount_mesh.cpp`'s search becomes a function declared in `mount_mesh.hpp`:

  `buildPackSurfaceMesh(bounds, outside, chest_joint)`.

- `buildSuitMeshes`: every style's `k_backpack` slot = `buildPackRidgeMesh`, then the sockets; no housing is appended to the slot or to the shin.
- Mid-state note: the old `packBodyOutsideMm` keeps its orb cavities. Each is at most `R + g` from a main orb's centre, and the floor lies on the top of the highest main, so the cut leaves no cavity above it beyond a shallow dent under the rounded edge.
- Clause changes in `suit_mesh.hpp`: the `k_backpack` clause; the `k_shin` base clause (no housing); "ankle housings" sentences; the MERC and CORE blocks that repeat them; the statement on what the straps clear.
- The straps stay: they end on the landmark's top face, above the floor.

Numbers: no new number but the two-cell margin, which is the mesher's own rule.

### Public API sketch

```cpp
// src/unbound/render/pack_ridge.hpp
/// \brief Signed value of the drawn pack ridge of `suit` at body-frame point `(r, f, u)` (mm):
///   negative inside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail `smax_{2 t}(packBodyOutsideMm(suit, r, f, u), floor - u)`, `floor =
///   suitGeometry(suit).stow_floor_up`, `t = k_pack_shell_mm`, `smax_k(a, b) = -smin_k(-a, -b)`.
///   Consequences: value >= the pack body's everywhere, so every point outside the pack body is
///   outside, and each of the body's cuts and exhaust clearances holds; every point below `floor`
///   is outside; every point at least `3 t` above `floor` has exactly the body's value, because
///   the body is never below `-t`; `value(r) == value(-r)` exactly. The rounding raises the value
///   by up to `t / 2` near the cut, so this is not a lower bound of the Euclidean distance: do not
///   hand it to `surfaceHit`. Pure, deterministic.
[[nodiscard]] double packRidgeOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The ridge of `suit` in the chest bone's frame (rest joint `chest_joint`), as
///   `buildPackShellMesh` builds the shell: `buildPackSurfaceMesh` of `packRidgeOutsideMm`.
///   Every vertex `k_primary`; closed, non-empty, deterministic; no vertex below `floor` less
///   `k_pack_cell_mm` in the body frame; every vertex within one cell of the ridge's zero set;
///   at most `k_suit_mesh_vertex_max` vertices.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildPackRidgeMesh(suit::SuitType suit, FrameOffsetMm chest_joint);

// src/unbound/render/mount_mesh.hpp
/// \brief The surface nets of `outside` (body frame, mm) over `bounds` in the frame of the bone
///   whose rest joint is `chest_joint`: the grid, the nine shifts, the folded-triangle choice and
///   the mesh's guarantees as `buildPackShellMesh` states them.
/// \pre `outside` finite; every boundary corner of the grown grid outside.
[[nodiscard]] EntityMeshData buildPackSurfaceMesh(
    PackBounds const& bounds, std::function<double(double, double, double)> const& outside,
    FrameOffsetMm chest_joint);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes contract:
//  `k_backpack` clause: base `buildPackRidgeMesh(suit, chest_joint)`, then `buildArmSocketMesh` of
//    every `armSockets(suit)` entry, in every style; no housing, no stalk tube, no emissive
//    vertex; armour empty.
//  `k_shin`: base the undersuit alone; no housing on any part of any suit.
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/mount_mesh.hpp` | `//src/unbound/render:mount_mesh` | 25 |
| `render/suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 24 |
| `render/pack_ridge.hpp` | new leaf | about 25 |

No shared animation or modelling header is edited. Expected size: `pack_ridge.{hpp,cpp}` and test (new), `mount_mesh.{hpp,cpp}`, `suit_mesh.{hpp,cpp}`, `suit_mesh_test.cc`, `mount_mesh_test.cc`, `tests/render_sim/suit_mesh_step_world_test.cc`, `render/BUILD.bazel`: 11 files; one module plus one render-sim test; about 90 coder turns.

## Acceptance criteria

- On every suit and faction no `k_backpack` vertex lies below `stow_floor_up` less one cell, in the body frame at rest.
- No `k_shin` base and no `k_backpack` base holds a housing, on every suit and faction: the vertex counts equal the undersuit's and the ridge plus sockets'.
- Every stow solid keeps `k_stow_gap - 1 mm` from the ridge; every exhaust column clears it.
- Every tube base still lies on or inside the landmark pack part: `tube_arms` and `arm_layout` tests pass untouched.
- `thrusterFiring` outcomes are unchanged, and `pack_shell_test`, `pack_wings_test`, `thruster_housing_test` pass untouched, because their code stays.
- `kernel_identity_test` is untouched.

## Test contract

- `packRidgeOutsideMm`, each suit: inside, on a sample deep in the spine above the floor; outside below the floor at every `(r, f)`; never below `packBodyOutsideMm`; mirror exact; on the exhaust cut rays never below the body's value, so columns stay open.
- `buildPackRidgeMesh`, each suit: non-empty, closed, unit normals, every vertex `k_primary`, height relation to the floor, the zero-set relation, the vertex maximum, determinism across two calls.
- `buildPackSurfaceMesh`: `buildPackShellMesh` unchanged byte for byte through it.
- `buildSuitMeshes`: each style, each suit: the `k_backpack` and `k_shin` clauses above; the stow and column clearance of the slot.
- Smoke: `tools/scene_viewer/scenes/pack_shell_a_views.sh generated/sv/pack-ridge-cut/views`, then `tools/scene_viewer/scenes/faction_a_lineup.sh generated/sv/pack-ridge-cut/lineup`.
- Do not test: cell sizes, the rounded edge's exact shape.

## Playtest steps

- P-REN-56 `./play`, each faction and suit, full loadout, third person from behind at 3 m. Correct: the back shows a ridge between the shoulder blades down to the stows and nothing below; the small stow sits on it; the lower back is bare suit with the thruster roots; no shoulder wing; no cup at any orb or trunk. Wrong: a floating tube root, a stowed gun with nothing behind it, a hole in the back. Over-corrected: the ridge gone above the stows.
- P-REN-57 Same, jet in every direction, weapon switch through the tubes. Correct: flames as before; tubes and stows behave as before.
- The orchestrator rewrites P-REN-09, P-REN-24 and the pack steps on landing.

## Sequencing

1. `mount_mesh`: extract `buildPackSurfaceMesh`, no behaviour change.
2. `pack_ridge` leaf, BUILD, test. Builds alone, no caller.
3. `suit_mesh`: `k_backpack` to the ridge, no housing, contract, tests. Every suit changes at once: one commit.

Runs after `PLAN-thruster-tentacles`, before `PLAN-pack-ridge-armour`, serially with the plans on `suit_mesh.*`. Disjoint from `PLAN-funnel-panel-polish` and `PLAN-deep-optic-line`.

## Out of scope / follow-ups

- File an issue on landing, for the orchestrator: after this plan `packShellOutsideMm`, `packWingsOutsideMm`, `packChestHousings`, `packBrackets`, `buildPackShellMesh`, `buildThrusterHousingMesh`, `thrusterHousing`, `thrusterHousingOutsideMm` and their tests have no drawn user. `exhaustCarveMm` and `packBodyOutsideMm` stay in use. Retiring them is a separate deletion plan, kept apart because it edits `animation` and its tests widely. `PLAN-pack-ridge-armour` is the next plan of this series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
