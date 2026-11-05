# PLAN-shock-baton-model: the shock baton swings as a rod with a thick head

Status: ready
Pair: low (presentation only, one new leaf header and two call sites, every number decided)
Backlog source: docs/backlog/polish-melee.md (item "shock lance shall be called shock baton (and may get thicker front)")
Concept sources: guidance/unbound - weapons - public summary.csv row `,shock~,at cost of energy overcharges enemy (prohibits armor's generator to work for short time + damage proportinal to enemies current energy),`; guidance/unbound - numbers - weapons.csv `"... Here, a lot of visual customization could take place. ..."` (melee column). No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of 3 of the melee polish draft. Depends on `PLAN-melee-rename.md` (part 1, `k_shock_baton`). It is independent of `PLAN-melee-kill-feed.md` (part 2) and may run in parallel with it.

## Goal

During its swing the shock baton reads as a club, not as a second sword: a round rod with a thicker round head at its front. Today all three melee weapons swing the same flat 3 cm × 10 cm box. Sim, reach and the rested grip are unchanged; only the drawn swing changes.

## Scope

- In:
  - While the shock baton's drawn melee box is extended past the grip (`meleeBladePose` during the swing), both renderers draw two coaxial cylinders instead of the box: a rod of radius 20 mm from the hand, and a head of radius 40 mm over the front 300 mm.
  - 3D (`addWeaponBoxes`, ego and remote, every view) and 2D (`drawWeaponBoxes`).
- Out:
  - The rested and held grip (unchanged box).
  - The swing trail (`buildMeleeTrail`, unchanged slabs).
  - The sword and the speed lance.
  - Any reach or arc change: the tip stays on `meleeOf(k_shock_baton).range`.
  - `weaponBoxHalfExtents(k_shock_baton)` (modelling envelope, unchanged).
  - Melee art issues 26-09-20-11 and 26-09-20-00.

## Current state

- `src/unbound/animation/weapon_motion.hpp:583-644`: `meleeBladeReachPose` runs from the hand (`meleeHandPoint`) to the tip `pivot + dir * meleeOf(w).range`. `meleeBladePose` grows that pose from `k_melee_folded_length` (100 mm, `unbound/modelling/weapon/weapon_geometry.hpp:811-813`) to full length over the first `k_melee_extend_fraction = 1/18` of the arc (`weapon_motion.hpp:52`). Its cross-section is `weaponBoxHalfExtents` (right 15, up 50 mm, `weapon_geometry.hpp:394-397`), shared by all three melee weapons.
- `weapon_motion.hpp:646-700` `meleeSlotBox`: the rested grip, the grip in hand, or the blade pose by swing progress. The grip boxes have half extents `k_melee_grip_half_extents` (forward 50), i.e. length exactly `k_melee_folded_length` (`weapon_geometry.hpp:805-813, 829-832`).
- `weapon_motion.hpp:125-205` `weaponPartPoses(envelope, type, spin, fold, break, carrier)`: `weaponParts(k_shock_lance)` is empty, so the melee slot draws one `k_box` equal to the envelope (line 147-151). Envelope axes map `(x, y, z) = (right, up, forward)` (doc, line 96).
- Call sites drawing slot boxes:
  - `src/unbound/render/entity_effects.cpp:746-776` `addWeaponBoxes` (3D, each part via `addWeaponPart`; a `k_cylinder` part is `addOrientedCylinder(center, forward, half_extents.x, half_extents.z, colour)`, doc `entity_effects.hpp:555-560`);
  - `src/unbound/render/renderer.cpp:1445-1470` `drawWeaponBoxes` (2D, `drawWeaponPartRect`: a `k_cylinder` part is drawn as its pose box, `renderer.cpp:1414-1421`).

  Both colour every part `weaponColor(weapon)`, cyan for the baton.
- Probe (analytic, from code): at full extension `L = |tip − hand| ≥ range − |hand − pivot|`. For every suit, `|hand − pivot| ≤ upper_arm_length + forearm_length + |shoulder − pivot|`:
  - light: 325 + 255 + about 265 ≈ 845 mm (`suit_geometry.hpp:403-417`: eye 1665, shoulder_up 1460, half width 175, pivot 400 below the eye);
  - heavy: below 1100 mm.

  So `L ≥ 2500 − 1100 = 1400 mm > 400 mm`: the head always reaches its full 300 mm once the extension ends, for every suit. The existing contract "the tip is on the sim's range at extension" (`weapon_motion.hpp:592-593`) is not touched.

## Design

- New leaf target `//src/unbound/animation:baton_parts`: `baton_parts.hpp` + `baton_parts.cpp`, deps `:weapon` (for `WeaponPartPoses`, `WeaponPartPose`, `weaponPartPoses`), `//unbound/common:weapon`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/modelling:weapon` (for `k_melee_folded_length`). Only the deps actually included; `scripts/unused_deps.py` decides.
- `drawnWeaponParts` wraps `weaponPartPoses` and replaces the extended baton. Both renderers call it instead of `weaponPartPoses` in `addWeaponBoxes` and `drawWeaponBoxes` (only those two loops; the arm box, course props and pistol magazine keep calling `weaponPartPoses`).
- `entity_effects` and `backend_2d` gain the dep `//src/unbound/animation:baton_parts`. render → animation is an existing allowed edge (both targets already depend on `//src/unbound/animation:weapon`), so there is no new module edge.
- Constants live in `baton_parts.hpp`: presentation only, not sim-visible, so not in `//unbound/modelling`. Values are the developer's chosen shape (rod r = 20 mm, head r = 40 mm, head 300 mm).
- "Extended" means `2 * box.half_extents.z > k_melee_folded_length + 1 mm`. The rested grip, the grip in hand and their blends all have length exactly `k_melee_folded_length`; the 1 mm margin absorbs float rounding of those blends.
- Head length `h = min(k_shock_baton_head_length, L − k_melee_folded_length)`, rod length `L − h`. While the baton extends (L from 100 to 400 mm) the rod stays the grip's 100 mm and the head grows from the rod's front. After that the head is 300 mm and the rod grows. The two cylinders always abut and together span exactly the box's length, rear end at the hand and front end at the tip.
- 2D draws the two cylinders as their pose boxes (existing `drawWeaponPartRect` behaviour), so the 2D baton shows a wider front too.
- Engineering note: the head radius (40 mm) exceeds the box's right half extent (15 mm). Nothing promises that drawn parts of the melee blade lie inside `weaponBoxHalfExtents` (that promise in `weapon_geometry.hpp:816-825` is about the folded envelope and the `weaponParts` table, which this plan does not touch).

### Public API sketch

```cpp
// src/unbound/animation/baton_parts.hpp
namespace unbound {

/// \brief The shock baton's rod radius during the swing (presentation only).
inline constexpr MilliMeterI32 k_shock_baton_rod_radius = 20 * mm;
/// \brief The shock baton's head radius; larger than the rod's.
inline constexpr MilliMeterI32 k_shock_baton_head_radius = 40 * mm;
/// \brief The length of the head at the baton's front once fully extended.
inline constexpr MilliMeterI32 k_shock_baton_head_length = 300 * mm;
static_assert(k_shock_baton_head_radius > k_shock_baton_rod_radius);

/// \brief The drawn parts of a slot's weapon `type` in its slot box `box`: exactly
///   `weaponPartPoses(box, type, spin_rad, fold, break_rad, carrier)`, except for the shock baton
///   swung out past its grip, which draws as a rod with a thick head.
/// \pre as `weaponPartPoses`: `box`'s axes unit and mutually orthogonal; `box.half_extents.z >= 0`.
/// \detail With `L = 2 * box.half_extents.z`: when `type == weapon::WeaponType::k_shock_baton` and
///   `L > k_melee_folded_length + 1 mm` (the swing's `meleeBladePose`; the rested grip, the grip in
///   hand and their blends are exactly `k_melee_folded_length` long and fall through), the result
///   is two `WeaponPartShape::k_cylinder` parts (count 2, no trigger box or rail), both with
///   `box.forward`, `box.right`, `box.up` and corner radius 0. With `rear = box.center -
///   box.forward * box.half_extents.z` (the hand end) and `h = min(k_shock_baton_head_length, L -
///   k_melee_folded_length)`:
///   - parts[0], the rod: centre `rear + forward * (L - h) / 2`, half extents
///     `(k_shock_baton_rod_radius, k_shock_baton_rod_radius, (L - h) / 2)`;
///   - parts[1], the head: centre `rear + forward * (L - h / 2)`, half extents
///     `(k_shock_baton_head_radius, k_shock_baton_head_radius, h / 2)`.
///   So the rod starts at `rear`, the head ends at `rear + forward * L` (the box's front face, the
///   swing's tip), the rod's front face is the head's rear face, `h > 0`, and `h ==
///   k_shock_baton_head_length` whenever `L >= k_melee_folded_length + k_shock_baton_head_length`.
///   `carrier`, `spin_rad`, `fold` and `break_rad` are not read in this case. Every other `type`, and
///   the baton at `L <= k_melee_folded_length + 1 mm`, returns `weaponPartPoses(...)` unchanged.
///   Pure.
[[nodiscard]] WeaponPartPoses drawnWeaponParts(WeaponBoxPose const& box, weapon::WeaponType type,
                                               double spin_rad, double fold, double break_rad,
                                               weapon::WeaponCategoryType carrier);

}  // namespace unbound
```

Doc updates (no signature change):
- `render/entity_effects.hpp` `addWeaponBoxes`: "expands each returned pose through `drawnWeaponParts(pose, weapon, …)` (animation/baton_parts.hpp: `weaponPartPoses` except the swung shock baton's rod and head)" in place of `weaponPartPoses`.
- The `drawWeaponBoxes` comment in `renderer.cpp`: the same change.

### Blast radius

- New `//src/unbound/animation:baton_parts`: 0 dependents before this plan, 2 after (`entity_effects`, `backend_2d`).
- `//src/unbound/render:entity_effects` (header doc and `.cpp`): 18 dependents. `//src/unbound/render:backend_2d` (`renderer.cpp`): 10.
- No shared header changes (`weapon_motion.hpp` and `weapon_geometry.hpp` are read, not edited).
- Size: 7 files (`baton_parts.hpp`, `baton_parts.cpp`, `animation/BUILD.bazel`, `entity_effects.hpp`, `entity_effects.cpp`, `renderer.cpp`, `render/BUILD.bazel`), 2 modules, about 25-40 coder turns.

### Derived data

None. Kernel hash, snapshot version, replay format, hold tables, layouts and baked maps are unchanged (presentation only; no `//unbound/modelling` edit). No relation test (reach, clearance, grip, seat) reads the drawn swing parts. The view-cover check calls `weaponPartPoses` only for the held gun (`animation/view_cover.cpp:162`, `heldViewSolidsOf`), never for the melee slot's swing. It keeps calling `weaponPartPoses` and is unaffected.

## Acceptance criteria

- `drawnWeaponParts` equals `weaponPartPoses` (same count, shapes, poses) for every weapon type other than `k_shock_baton` and for the baton's rested and in-hand grip boxes.
- For the baton with `L` at any value above `k_melee_folded_length + 1 mm`: two `k_cylinder` parts, coaxial with the box, spanning exactly `[rear, rear + forward * L]` without gap or overlap. The head radius is larger than the rod's, and the head is `k_shock_baton_head_length` long once `L ≥ k_melee_folded_length + k_shock_baton_head_length`.
- Mid-swing (`meleeSwingProgress` at the arc's middle), the head's front face centre is the swing tip `meleeBladeReachPose(state, a).center + forward * half_extents.z`, i.e. on `meleeOf(k_shock_baton).range` from the pivot. This holds for each suit (light, medium, heavy).
- `addWeaponBoxes` and `drawWeaponBoxes` call `drawnWeaponParts`; `grep -n 'weaponPartPoses(\*poses\[i\]' src/unbound/render/entity_effects.cpp src/unbound/render/renderer.cpp` prints nothing.
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

`drawnWeaponParts` (`animation/baton_parts.hpp`):

- Classes:
  - (a) any non-baton type (the sword and the speed lance with a long box; a gun with parts): equal to `weaponPartPoses`;
  - (b) the baton with `L == k_melee_folded_length` (the grip): equal to `weaponPartPoses` (one box);
  - (c) the baton with `L` between `k_melee_folded_length + 1 mm` and `k_melee_folded_length + k_shock_baton_head_length`: rod length `k_melee_folded_length`, head `L − k_melee_folded_length`;
  - (d) the baton with `L` above that: head `k_shock_baton_head_length`, rod `L − k_shock_baton_head_length`.
- Boundaries, one unit inside and outside (mm, float path):
  - `L = k_melee_folded_length + 0.5 mm` → (b) behaviour; `L = k_melee_folded_length + 1.5 mm` → two parts;
  - `L = k_melee_folded_length + k_shock_baton_head_length ± 1 mm` → head `h` continuous across the boundary (equal to `L − k_melee_folded_length` below, `k_shock_baton_head_length` at and above).
- Relations to assert for every two-part result:
  - both shapes are `k_cylinder` with `half_extents.x == half_extents.y`;
  - both axes equal the box's;
  - rod rear face = box rear face; head front face = box front face; rod front face = head rear face (within 1e-6 mm);
  - head radius > rod radius;
  - the result does not depend on `spin_rad`, `fold`, `break_rad` or `carrier`.
- Box orientation: a rotated box (axes not world-aligned) gives the same relations (the parts follow the box frame).
- Precondition violations: non-orthonormal axes, negative half extents: undefined, not tested.
- Smoke: a `PlayerState` holding `k_shock_baton` in its melee slot with a committed swing (`live.melee` latched yaw and pitch, the swing timer at mid-arc), per suit. `weaponBoxPoses(state, aim, now)[melee]` through `drawnWeaponParts(…, carrierClass(…))` gives two parts whose head front face centre lies at `meleeOf(k_shock_baton).range` from the pivot (`eyePoint − (0, 0, k_melee_pivot_below_eye_mm)`), within 1 mm. The same state with the sword gives one box.
- Must not be tested: the radii and head length values themselves (use the named constants), colours, draw calls inside the renderers.

## Playtest steps

- P-WPN-61 (the next free WPN id; P-WPN-60 is taken by `PLAN-melee-rename.md`):
  - Run `bazel build //tools/scene_viewer` and then `tools/scene_viewer/scenes/shock_baton_a.sh` (renamed by part 1; side camera, 1280x720, shot at 220 ms).
  - Correct: mid-swing, the cyan baton reads as a thin rod with a clearly thicker rounded end at the tip, toward agent 1.
  - Wrong: one flat box as before; the head at the hand end; a gap between rod and head.
  - Over-corrected: the head so large it reads as a mace ball hiding agent 1's torso.
  - Then in `./play` with the baton equipped, swing (E) in first person and in third person (C): the head stays at the end of the swing and does not flicker at the swing's start.

## Sequencing

1. Add `baton_parts.hpp`/`.cpp` and the `baton_parts` target in `src/unbound/animation/BUILD.bazel`. Build. Commit.
2. Switch `addWeaponBoxes` (`entity_effects.cpp`) and `drawWeaponBoxes` (`renderer.cpp`) to `drawnWeaponParts`; add the dep to `entity_effects` and `backend_2d`; update the two docs. Build, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`. Commit.

Can run in parallel with `PLAN-melee-kill-feed.md` (disjoint files). Not before `PLAN-melee-rename.md` lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (analytic bound from the suit geometry; no rendered probe, see hand-over); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (220 ms); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
