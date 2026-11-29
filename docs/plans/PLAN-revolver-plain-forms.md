# PLAN-revolver-plain-forms: the revolver without bore and chamber holes

Status: ready
Pair: low
Backlog source: none; the developer's word in the planning session: "remove the borehole dark patches from the revolver model (drum and muzzle), our weapons are pure stylized geometric forms, not more".
Concept sources: none (model detail, no CSV row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The revolver reads as plain geometric solids: a frame, two straps, a square barrel and a round drum. The dark muzzle bore and the six dark chamber mouths go away. This also removes the jagged dark dashes where the drum meets the frame (ISSUE 26-11-28-11).

## Scope

- In: the revolver's part table loses its bore part and its six chamber parts, going from 12 parts to 5. The barrel now reaches the muzzle plane. The drum reload carries one loose part (the drum) instead of seven.
- Out: the light pistol's dark bore stays. `WeaponPart::dark`, `k_weapon_part_dark_scale`, `k_weapon_bore_relief` and `k_weapon_bore_mark_half_length` stay; the pistol still uses them. The envelope, the muzzle (`weaponMuzzles`), the drum constants and the reload timing do not change.

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp` `revolverParts()` (around line 611) returns `std::array<WeaponPart, 12>`:
  - [0] rear frame box, [1]/[2] top/bottom strap;
  - [3] square barrel at `up = k_revolver_chamber_ring_radius`, front face `k_weapon_bore_relief` behind `E.forward`;
  - [4] dark bore cylinder;
  - [5] drum cylinder;
  - [6..11] six dark chamber cylinders, `k_weapon_bore_relief` proud of both drum faces.

  `k_revolver_parts = revolverParts()` sits next to it. The `\todo ISSUE 26-11-28-11` link is at line 971, on `weaponParts`.
- `unbound/modelling/weapon/weapon_part.hpp` `WeaponPart::dark` doc says it is "True only for the light pistol's bore and the revolver's bore and six chambers".
- `src/unbound/animation/weapon_motion.hpp`:
  - `withoutSeatedReloadPart` removes entries 5..11 for `k_revolver` (`k_first = 5`, `k_removed = 7`), with `\pre parts.count >= 12`.
  - `looseReloadParts` copies the 7 parts starting at index 5 (`k_drum_parts = 7`). Its doc describes "the seven parts 5 to 11 … the drum cylinder, then its six dark chambers".
- `src/unbound/animation/reload_hand.cpp:74` `revolverDrumSeat` reads `weaponParts(k_revolver)[5]`; its doc in `reload_hand.hpp` (around line 100) says "part 5".
- `docs/status/combat.md` describes the revolver as having "six dark chambers".
- `docs/issues/low-26-11-28-11-revolver-drum-rear-dashes.md`: its cause is the chamber ends. This plan closes it.

## Design

New `revolverParts()` (array of 5, `k_revolver_parts` likewise):

| idx | part | change |
|---|---|---|
| 0 | rear frame box | unchanged |
| 1, 2 | top, bottom strap | unchanged |
| 3 | square barrel at `up = R` | front face now at `E.forward` (`barrel_front = envelope.forward`), rear unchanged (`k_weapon_bore_relief` inside the drum's front face) |
| 4 | drum cylinder on the envelope axis | was index 5, otherwise unchanged |

No part of the revolver is dark. Delete the `bore_radius` local and the chamber loop. Delete `ring_mm` if the chamber loop was its only use. Remove includes only if they become unused.

The drum index becomes 4 everywhere:
- `withoutSeatedReloadPart`: `k_first = 4`, `k_removed = 1`, `\pre parts.count >= 5`.
- `looseReloadParts`: copies one part, index 4.
- `revolverDrumSeat`: reads `[4]`.

`k_weapon_part_max` (13) stays; it is a maximum over all weapons.

Dependency direction is unchanged and there are no new edges. Nothing changes in the sim, the wire or the threads.

### Public API sketch

```cpp
/// \brief The revolver's five parts, with `E` its envelope, `R = k_revolver_chamber_ring_radius`
///   and `f = -E.forward + 2 * k_revolver_rear_half_length + k_revolver_drum_half_length` (the
///   drum's centre): [0] the rear frame box, [1] the top and [2] the bottom strap box, [3] the
///   square barrel box at `up = R` from `k_weapon_bore_relief` inside the drum's front face to
///   `E.forward`, [4] the drum cylinder on the envelope axis at `forward = f`, radius
///   `k_revolver_drum_radius`. None is dark.
[[nodiscard]] constexpr std::array<WeaponPart, 5> revolverParts();

/// (WeaponPart::dark) ... True only for the light pistol's bore; false for every other part of
///   every weapon.

/// \brief `parts` without the seated reload part of `type` on `carrier`: for `k_pistol` with
///   `weaponMagazineBox(type, carrier)` engaged, `parts` with its last entry dropped; for
///   `k_revolver`, `parts` with entry 4 (the drum) removed and the entries after it moved up in
///   order; `parts` unchanged otherwise. ...
/// \pre for `k_pistol` with the magazine engaged `parts.count >= 1`; for `k_revolver`
///   `parts.count >= 5`.

/// (looseReloadParts) - `k_revolver_drum` and `p < 0.8`: one part, part 4 of
///   `weaponPartPoses(G, k_revolver, 0, 0, 0, k_side_arm)` (the drum cylinder), translated by
///   `X - detail::revolverDrumSeat(G)` ... (rest unchanged).

/// (revolverDrumSeat) part 4 of `weaponPartPoses(box, k_revolver, 0, 0, 0, k_side_arm)`,
///   computed here from `weaponParts(k_revolver)[4]` ...
```

### Blast radius

- `unbound/modelling/weapon/weapon_geometry.hpp` and `weapon_part.hpp` (`//unbound/modelling:weapon`): 633 dependents. The edit is a table change plus a doc line. Callers take `weaponParts` as a `std::span`, so no call site changes. One step of its own.
- `src/unbound/animation/weapon_motion.hpp` (`//src/unbound/animation:weapon`): 139 dependents. `reload_hand.hpp`/`.cpp` are in `//src/unbound/animation:human_arm`.
- Size: 5 source files plus `docs/status/combat.md` (orchestrator), 2 modules, about 20 coder turns.

### Derived data

- Checked: no hold table, layout, baked map, kernel hash or snapshot version depends on the revolver's part list. Parts are visual. The envelope, the muzzle and the hold are unchanged.
- Clearance and cover checkers see fewer solids, all inside the old ones' union apart from the 1 mm proud chamber ends and the 1 mm barrel extension to `E.forward`. That point is still inside the envelope, so no margin shrinks.
- `docs/status/combat.md` says "six dark chambers". The orchestrator updates it when the plan lands.
- `docs/PLAYTEST.md` P-WPN-88 has a "Known: dark dashes … ISSUE 26-11-28-11" line. The orchestrator drops it.

## Acceptance criteria

- `weaponParts(k_revolver).size() == 5`; no revolver part has `dark == true`.
- Exactly one revolver part is a cylinder: the drum, on the envelope axis, radius `k_revolver_drum_radius`, at `weaponParts(k_revolver)[4]`.
- The revolver barrel's front face lies on `E.forward`; every part stays inside the envelope.
- `revolverDrumSeat` equals the posed part 4's centre. `looseReloadParts` during a revolver drum reload with `p < 0.8` returns `count == 1`, and that part's shape is `k_cylinder`. At `p = 0` it equals part 4 of `weaponPartPoses`.
- `withoutSeatedReloadPart` for the revolver returns `count` one less than its input, without the drum.
- The light pistol still has exactly one dark part, its bore.
- `docs/issues/low-26-11-28-11-revolver-drum-rear-dashes.md` and its `\todo ISSUE 26-11-28-11` link in `weapon_geometry.hpp` are deleted in the coder's commit.
- `tools/run_tests.sh` is green.

## Test contract

- `weaponParts(k_revolver)` tests:
  - assert the count (5), no dark part, the single cylinder (index 4) on the axis with the drum radius, the barrel front on `E.forward`, and every part inside the envelope;
  - only the drum bulges past `k_revolver_frame_half_width`.
- Remove or rewrite the tests that need dark chambers:
  - `weapon_geometry_test.cc`: `RevolverHasTwelvePartsInsideItsEnvelope`, `RevolverHasSixDarkChambers…`, the `isRevolverChamber` use in `OnlyTheRevolverDrumAndChambersBulge…`, and `revolverDrum()`'s "only non-dark cylinder" premise (now "only cylinder");
  - `weapon_motion_test.cc` around line 2565 (`chambers == 6`);
  - `sidearm_reload_test.cc` around line 387 (`dark == (i != 0)`).
- `withoutSeatedReloadPart`:
  - revolver class: an input of `count >= 5` comes back with `count - 1` entries; entries 0..3 are unchanged; the drum is gone.
  - pistol and other weapons: unchanged.
  - `count < 5` for the revolver violates the precondition; do not test it.
- `looseReloadParts` drum reload:
  - at `p = 0`, one part equal to the seated drum;
  - for `0 < p < 0.8`, one cylinder whose half extents equal the drum's;
  - for `p >= 0.8`, none.
- Smoke: the drawn revolver over a whole drum reload. While the loose drum is out, `drawnWeaponParts` combined with `withoutSeatedReloadPart` never shows two drums at once.
- Do not test: the drum's or the barrel's exact millimetre values beyond the named relations, or colours.

## Playtest steps

- P-WPN-89 Revolver as plain solids (`./play --host` on `drop`, light and heavy suit, loadout with the revolver).
  - (1) First person at eye level and 45 degrees down. (2) A bot holding it, side orbit at 2.5 m and from the front at 5 m. (3) Reload.
  - Correct: frame, straps, a square barrel ending flat at the muzzle, a smooth round drum, no dark spots anywhere; the loose drum during reload is a plain cylinder.
  - Wrong: any dark disc or line on the drum faces or at the muzzle; a drum seated while another is in the hand.
  - Over: nothing to overdo.

## Sequencing

1. `weapon_part.hpp` doc line; `weapon_geometry.hpp` new `revolverParts()` (5 parts) and `k_revolver_parts`, with the ISSUE 26-11-28-11 link removed; delete the issue file. In the same commit, change the indices in `weapon_motion.hpp` (`withoutSeatedReloadPart`, `looseReloadParts` and their docs) and in `reload_hand.hpp`/`.cpp` (`revolverDrumSeat`, `[5]` → `[4]`). Without these index changes the tree builds but reads the wrong part, so all of this goes in one commit.
2. Leave the test files to the tester. `bazel build //...` must pass after step 1.

Disjoint from the open plans, except any plan editing `weapon_motion.hpp` or `reload_hand.*`. Of those, the orchestrator checks `PLAN-RUNWAY-sidearms.md`.

## Open questions

None.
