# PLAN-revolver-plain-forms: side arms without bore and chamber holes

Status: ready
Pair: low
Backlog source: none; the developer's word in the planning session: "remove the borehole dark patches from the revolver model (drum and muzzle), our weapons are pure stylized geometric forms, not more" and "Add revolver bore, too; and any other weapon where you find one".
Concept sources: none (model detail, no CSV row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Weapons are plain geometric solids. The only dark "hole" parts in the game are the light pistol's muzzle bore and the revolver's bore and six chamber mouths. All of them go. Once they are gone nothing is dark, so the dark-part feature goes too: the flag, the colour scale and the two renderer branches. This also removes the jagged dashes at the revolver drum (ISSUE 26-11-28-11).

## Scope

- In:
  - The light pistol loses its bore part (3 → 2 parts).
  - The revolver loses its bore part and six chamber parts (12 → 5 parts).
  - Both barrels reach the muzzle plane `E.forward`.
  - The drum reload carries one loose part, the drum.
  - Remove `WeaponPart::dark`, `WeaponPartPose::dark`, `k_weapon_part_dark_scale`, `k_weapon_bore_relief`, `k_weapon_bore_mark_half_length`, and the dark branches in the 3D and 2D renderers.
- Out: envelopes, muzzles (`weaponMuzzles`), the drum constants, the pistol magazine and the reload timing do not change. No other weapon is touched.

## Current state

- `unbound/modelling/weapon/weapon_part.hpp:48-53`: `bool dark` documented as "True only for the light pistol's bore and the revolver's bore and six chambers".
  - A grep of `dark = true` finds only `weapon_geometry.hpp:605` (pistol), `:660` (revolver bore) and `:678` (chambers).
- `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `k_weapon_bore_relief` (385) and `k_weapon_bore_mark_half_length` (388): only these parts and the two barrel ends use them.
  - `pistolParts()` (~570) returns 3 parts: [0] receiver box, [1] round barrel with front face `k_weapon_bore_relief` behind `E.forward`, [2] dark bore. `k_pistol_parts` follows it.
  - `revolverParts()` (~611) returns 12 parts:
    - [0] rear frame, [1]/[2] straps;
    - [3] square barrel at `up = k_revolver_chamber_ring_radius`, from `k_weapon_bore_relief` inside the drum's front face to `k_weapon_bore_relief` behind `E.forward`;
    - [4] dark bore;
    - [5] drum;
    - [6..11] dark chambers.
  - The `weaponParts` doc (893-925) restates both constructions. It carries `\todo ISSUE 26-11-28-11` at line 971.
- `src/unbound/animation/weapon_motion.hpp`:
  - `WeaponPartPose::dark` (66-67); doc lines 89 and 124 mention `dark`.
  - `weaponPartPoses` passes `part.dark` positionally at 221-222. Every other `WeaponPartPose{...}` uses 2 or 3 fields: `baton_parts.cpp:26,31`, `arm_layout.cpp:547`, and `weapon_motion.hpp:149,160,292`.
  - `withoutSeatedReloadPart` (~229) uses `k_first = 5`, `k_removed = 7`, `\pre parts.count >= 12`. The pistol drops the last entry (the appended magazine), which is index-free.
  - `looseReloadParts` (~269) copies 7 parts starting at index 5; doc line 274 reads "not dark".
- `src/unbound/animation/reload_hand.cpp:74` `revolverDrumSeat` reads `weaponParts(k_revolver)[5]`; its doc in `reload_hand.hpp` (~100) says "part 5".
- Render:
  - `src/unbound/render/entity_visual_tuning.hpp:110-112` `k_weapon_part_dark_scale`.
  - `entity_effects.cpp:157-165` `addWeaponPart` darkens a `dark` part.
  - `entity_effects.hpp:776-779` doc mentions dark parts.
  - `renderer.cpp:1424-1427` `drawWeaponPartRect` skips a `dark` part; comments at 1447 and 1451 mention it.
- `docs/status/combat.md`: the pistol "drawn as … a dark bore"; the revolver "six dark chambers (dark parts: `WeaponPart::dark`, …)".
- `docs/issues/low-26-11-28-11-revolver-drum-rear-dashes.md`: caused by the chamber ends. This plan closes it.

## Design

`pistolParts()` → `std::array<WeaponPart, 2>`:
- [0] receiver, unchanged.
- [1] round barrel: front face at `E.forward`, offset `forward = E.forward - k_pistol_barrel_half_length`, same radius and half length. The rear end moves 1 mm forward and stays inside the receiver.

`revolverParts()` → `std::array<WeaponPart, 5>`:
- [0..2] unchanged.
- [3] square barrel: from `drum_forward + k_revolver_drum_half_length` (the drum's front face) to `E.forward`.
- [4] drum, otherwise unchanged.

Delete the bore locals, the chamber loop and its `ring_mm`. Drop includes only if they become unused. Update `k_pistol_parts` and `k_revolver_parts` to the new sizes, and update the `weaponParts` doc paragraph to match. `k_weapon_part_max` (13) stays; it is a maximum over all weapons.

Remove the dark feature. Every one of these is deleted outright, with no replacement:
- `WeaponPart::dark` and `WeaponPartPose::dark`;
- the `part.dark` argument in `weaponPartPoses`;
- `k_weapon_part_dark_scale`;
- the `if (part.dark)` lines in `addWeaponPart` and `drawWeaponPartRect`;
- `k_weapon_bore_relief` and `k_weapon_bore_mark_half_length`.

Also remove every doc and comment sentence about dark parts, bores or chamber mouths in the files listed in Current state. If `scaledRgb` becomes unused in `entity_effects.cpp`, leave it only if another caller exists; otherwise the unused-function warning decides.

The drum index becomes 4 everywhere:
- `withoutSeatedReloadPart`: `k_first = 4`, `k_removed = 1`, `\pre parts.count >= 5`.
- `looseReloadParts`: copies one part, index 4.
- `revolverDrumSeat`: reads `[4]`.

There are no new dependency edges. Nothing changes in the sim, the wire or the threads.

### Public API sketch

```cpp
/// \brief The light pistol's two parts, with `E` its envelope: [0] the receiver box over the rear
///   (`(0, -E.forward + k_pistol_receiver_half_length, 0)`, half extents `(E.right,
///   k_pistol_receiver_half_length, E.up)`), [1] the round barrel on the axis (radius
///   `weaponBoreHalfExtents(k_pistol).right`, half length `k_pistol_barrel_half_length`, front
///   face at `E.forward`).
[[nodiscard]] constexpr std::array<WeaponPart, 2> pistolParts();

/// \brief The revolver's five parts, with `E` its envelope, `R = k_revolver_chamber_ring_radius`
///   and `f = -E.forward + 2 * k_revolver_rear_half_length + k_revolver_drum_half_length` (the
///   drum's centre): [0] the rear frame box, [1] the top and [2] the bottom strap box, [3] the
///   square barrel box at `up = R` from the drum's front face `f + k_revolver_drum_half_length`
///   to `E.forward`, [4] the drum cylinder on the envelope axis at `forward = f`, radius
///   `k_revolver_drum_radius`. Only the drum reaches beyond `k_revolver_frame_half_width` in
///   `right`.
[[nodiscard]] constexpr std::array<WeaponPart, 5> revolverParts();

// WeaponPart and WeaponPartPose: no `dark` member.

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

/// (addWeaponPart / drawWeaponPartRect) every part in the given colour; no part is skipped.
```

### Blast radius

| Target | Header(s) | Dependents |
|---|---|---|
| `//unbound/modelling:weapon` | `weapon_geometry.hpp`, `weapon_part.hpp` | 633 |
| `//src/unbound/animation:weapon` | `weapon_motion.hpp` | 139 |
| `//src/unbound/render:entity_visual_tuning` | | 74 |
| `//src/unbound/render:entity_effects` | `.hpp` doc only | 23 |

- `reload_hand.*` are in `//src/unbound/animation:human_arm`; `renderer.cpp` is in `:backend_2d`.
- The edits are deletions and a table change. Callers take `weaponParts` as a span, and no call site uses `dark` except those listed, so the edits stay API-stable.
- Size: 9 source files, 3 modules (modelling, animation, render), about 30 coder turns. This sits at the size limit only through one-line deletions, so it stays one plan.

### Derived data

- Checked: no hold table, layout, baked map, kernel hash or snapshot version depends on part lists. Parts are visual. Envelopes, muzzles and holds are unchanged.
- Clearance and cover checkers see fewer solids. Both barrels grow by 1 mm to `E.forward`, which is still inside the envelope, so no margin shrinks.
- `docs/status/combat.md`: the pistol "dark bore" and the revolver "six dark chambers (dark parts: …)". The orchestrator rewrites these to "a square receiver and a round barrel" and "a round drum bulging out of the frame".
- `docs/PLAYTEST.md` P-WPN-88: the "Known: dark dashes … ISSUE 26-11-28-11" sentence. The orchestrator drops it.

## Acceptance criteria

- `grep -rn "dark" unbound/modelling/weapon/weapon_part.hpp` is empty.
- `grep -rn "k_weapon_part_dark_scale\|k_weapon_bore_relief\|k_weapon_bore_mark_half_length\|part\.dark\|\.dark\b" src unbound --include=*.hpp --include=*.cpp` is empty.
- `weaponParts(k_pistol).size() == 2` and `weaponParts(k_revolver).size() == 5`.
- Each side arm's barrel front face lies on `E.forward`, and every part of each lies inside its envelope.
- The revolver has exactly one cylinder, the drum, at index 4: on the envelope axis, radius `k_revolver_drum_radius`, and the only part reaching beyond `k_revolver_frame_half_width`.
- `revolverDrumSeat` equals the posed part 4's centre.
- During a drum reload with `p < 0.8`, `looseReloadParts` returns `count == 1`, a `k_cylinder`. At `p = 0` it equals the seated drum.
- For the revolver, `withoutSeatedReloadPart` returns `count - 1` without the drum.
- `docs/issues/low-26-11-28-11-revolver-drum-rear-dashes.md` and its `\todo ISSUE 26-11-28-11` link are deleted in the coder's commit.
- `tools/run_tests.sh` and the merge-gate scripts are green.

## Test contract

- Pistol `weaponParts`: count 2; [0] a box covering the envelope's rear; [1] a cylinder on the axis whose front face is on `E.forward`; both inside the envelope.
- Revolver `weaponParts`:
  - count 5;
  - exactly one cylinder (index 4), on the axis, with the drum radius;
  - the barrel's front face on `E.forward` and its rear on the drum's front face;
  - only the drum bulges past `k_revolver_frame_half_width`;
  - every part inside the envelope.
- Rewrite or delete every test that relies on dark parts or the old counts:
  - `weapon_geometry_test.cc`:
    - `RevolverHasTwelvePartsInsideItsEnvelope`;
    - `revolverDrum()` ("only non-dark cylinder" becomes "only cylinder");
    - `isRevolverChamber` and the six-chambers test;
    - `NoPartOfAnyOtherWeaponIsDark` (delete; the member no longer exists);
    - any pistol bore test.
  - `weapon_motion_test.cc`: around 2462 (`expected = … table[i].dark`), 2492, and 2565-2580 (the drum and chambers check). Keep the drum-inside-envelope part.
  - `sidearm_reload_test.cc`: around 387 and 413.
- `withoutSeatedReloadPart`:
  - revolver with `count >= 5` returns `count - 1`, entries 0..3 unchanged, no cylinder left;
  - pistol with the magazine engaged returns `count - 1`;
  - other weapons unchanged;
  - revolver `count < 5` is undefined (precondition); do not test.
- `looseReloadParts` drum reload:
  - `p = 0`: one part equal to the seated drum;
  - `0 < p < 0.8`: one cylinder with the drum's half extents;
  - `p >= 0.8`: none.
  - The pistol magazine is unchanged: one box.
- Smoke: over a full revolver drum reload, `withoutSeatedReloadPart(drawnWeaponParts(...))` plus `looseReloadParts` never contains two drum-sized cylinders.
- Do not test: millimetre values beyond the named relations, or colours.

## Playtest steps

- P-WPN-89 Side arms as plain solids (`./play --host` on `drop`, light and heavy suit, loadouts with the pistol and with the revolver).
  - (1) First person at eye level and 45 degrees down. (2) A bot holding each, side orbit at 2.5 m and from the front at 5 m. (3) Reload each.
  - Correct: the pistol is a square receiver plus a round barrel ending flat; the revolver is frame, straps, square barrel ending flat, smooth round drum; no dark disc, spot or line anywhere; the loose drum is a plain cylinder; the 2D view shows the same outlines as before.
  - Wrong: any dark patch at a muzzle or on the drum faces; a drum seated while another is in the hand.
  - Over: nothing to overdo.

## Sequencing

1. One commit, which must build on its own:
   - in `unbound/modelling`: the new tables, the `WeaponPart::dark` deletion, the two bore constants, the docs, the ISSUE link, and the issue file;
   - the index and `dark` changes in `weapon_motion.hpp` and `reload_hand.hpp`/`.cpp`;
   - in render: `entity_effects.cpp`/`.hpp`, `renderer.cpp` and `entity_visual_tuning.hpp`.

   Removing the member breaks every use at once, so this cannot be split. `bazel build //...` must pass.
2. The tests are the tester's.

Conflicts: any plan editing `weapon_motion.hpp`, `reload_hand.*`, `entity_effects.cpp` or `renderer.cpp`. The orchestrator checks `PLAN-RUNWAY-sidearms.md` and `PLAN-RUNWAY-visual-fidelity.md` before scheduling.

## Open questions

None.
