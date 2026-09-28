# PLAN-folding-weapons: impaler limbs fold at rest and on reload, hands on the impaler's spine, a folded sword that extends into the swing

Status: ready
High pair: no
Backlog source: docs/backlog/fix-arms.md, the two notes: "note regarding impaler: it is always grabbed at its thin main box. Maybe add an idle form where the extensions are folded in, to not clutter. we can use this pose and the folding also as reload animation (fold in and out)" and "note regarding melee: model shall also be \"folded in\" while idle (maybe 200mm) and extend only shortly before the swing."
Concept sources: csvs/unbound - weapons - public summary.csv rows ",impaler,\"arrow projectile(s) (low arc, medium velocity); ... high rof but long reload; best at burst damage\"" and "melee weapons are mounted to left arm, always ready"; csvs/unbound - armors - public summary.csv row ",melee weapon,is attached to left arm such that it can be drawn at any time"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A resting impaler and a strapped sword stop cluttering the silhouette:
- **Impaler.** The crossbow limbs fold back along the spine whenever the impaler is not in hand. They fold in and out again during the magazine reload, which gives the long reload a readable animation. The hands hold the thin spine, not the limbs' bounding box.
- **Sword.** It is strapped as a 200 mm stub and extends to full reach in the first moment of the swing.

The folded envelope also shrinks the impaler rest boxes, which PLAN-utility-arm-rig's hang-angle and pair-length rules are computed from (developer 2026-09-28: this plan lands first).

## Scope

- In:
  1. **Impaler limbs.** Each crossbow limb (a bar across the spine at radius `r`) is split into two half-limbs hinged at the bar's centre. Folding turns each half back along the spine about its radial axis; folded means lying along `-forward` from the hinge (developer 2026-09-28: "back along the spine").
  2. **Open fraction.**
     - 0 (folded) at rest.
     - Opens with the switch into the slot and closes with the switch away.
     - While held, it folds in over the first 20 % of a magazine reload, stays folded, and folds out over the last 20 %.
  3. **Folded envelopes.** `weaponFoldedHalfExtents` gives the folded envelope (impalers: the spine plus folded limbs at every roll; melee weapons: 200 mm long; every other weapon: its envelope). Every rest pose (small, medium, large, forearm straps) uses it.
  4. **Impaler grips.** Both hands take the impaler's spine box (`weaponGripHalfExtents`) instead of its envelope.
  5. **Melee blade.**
     - The strapped sword and shock lance are 200 mm long.
     - During a swing the drawn blade grows from 200 mm to the sim's reach over the first 20 % of the swing; after that the tip is exactly today's (the sim's range).
  6. Both renderers pass the fold to `weaponPartPoses`; the scene viewer gets two scenes.
- Out (non-goals and follow-ups):
  - The melee trail (`render:melee_trail`) during the 50 ms extension: it keeps the sim-range arc.
  - Folding any other weapon.
  - The limb spin (`crossbowSpinAngle`) is unchanged; folding is applied before the roll.
  - Collision of folded limbs with the hands during a reload while held (accepted).
  - PLAN-utility-arm-rig's two-stage switch (it later changes the open fraction for pair-carried slots; see its Design).

## Current state

- `unbound/modelling/weapon/weapon_part.hpp`: `WeaponPart {shape, offset, half_extents, spins, spin_axis_offset, roll}`.
- `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `weaponBoxHalfExtents` (impaler S (193, 220, 193), M (234, 260, 234), L (275, 300, 275); melee and shock lance (15, 350, 50)).
  - `detail::k_impaler_{s,m,l}_limb`: box, offset (0, 120/150/180, 60/70/80), half (180/220/260, 25, 8), spins. `k_impaler_*_parts` = spine box (30, 220/260/300, 30) + the limb rolled at 0/180 (S), 0/90/180/270 (M), 0..300 step 60 (L).
  - `weaponParts`, `k_weapon_part_max`, `crossbowLimbCount` (2/4/6, "equals `weaponParts(type).size() - 1`").
- `src/unbound/pose/weapon_motion.hpp` (`:weapon`): `weaponPartPoses(envelope, type, spin_rad)` (roll about `forward`, parts rolled by `part.roll + spin`), `crossbowSpinAngle`, `idleWeaponPose` (rests by carrier class, forearm straps), `blendWeaponPose` (half extents are `to`'s), `meleeBladePose(state, progress)` (tip at the sim's `meleeOf(w).range`), `weaponBoxPoses`.
- `src/unbound/pose/human_arm_pose.hpp` (`:human_arm`): `rightGripPoint(box)`, `leftSteadyPoint(box, shoulder, reach)`, `humanArmPoses` (B = `firingWeaponPose` of the current slot).
- `src/unbound/pose/weapon_progress.hpp`: `slotSwitchProgress`, `meleeSwingProgress`.
- Callers of `weaponPartPoses`: `render/entity_effects.cpp` ~259 (`addWeaponBoxes`) and ~341 (`addArmWeaponBox`, fold 0), `render/renderer.cpp` ~1173 and ~1309.
- `unbound/common/weapon/weapon_table.hpp` `magazineReload(type)`; `PlayerState::slots.magazine_reload_remaining[slot]`.
- The sim resolves a melee swing's whole arc on its commit tick (`physics_world.hpp` `melee_committed`), so the drawn blade is presentation only.
- ISSUES "Held-weapon-poses leftovers" (c) (hands below the impaler's spine) and "Weapon-carrier-arms leftovers" (c) (strapped sword across the chest).

## Design

### Modelling (`weapon_part.hpp`, `weapon_geometry.hpp`)

- `WeaponPart` gains `bool folds = false`. A folding part is a half-limb: its offset is `(±s, f, r)` with `half_extents.right = s`; its hinge is the part's inner end `(0, f, r)` (weapon frame, before roll).
- **Half-limb tables.** Each `k_impaler_*_limb` becomes two parts with `folds = true`: `offset.right = +s` and `−s`, `half_extents = (s, 25, 8)`, `s` = the old bar's half span / 2 (S 90, M 110, L 130), same `offset.forward`, `offset.up`, `spins`, `roll`.
  - Drawn open, the two halves cover exactly the old bar.
  - `crossbowLimbCount` is unchanged (bars) and its doc changes to `(weaponParts(type).size() - 1) / 2`.
  - `k_weapon_part_max` grows to fit L (1 + 12).
- **Folded bound.** For a folding part (hinge forward `f`, radius `r`, half-thickness `t = half_extents.up`, half-width `w = half_extents.forward`, half span `s`): folded, it spans forward `[f - 2s, f]` and lies within `sqrt((r + t)^2 + w^2)` of the axis at every roll.
  - static_assert: `f - 2s >= -spine.forward` (S 120 − 180 = −60 ≥ −220; M 150 − 220 ≥ −260; L 180 − 260 ≥ −300).
- `weaponFoldedHalfExtents(type)`:
  - Impalers: `(R, spine.forward, R)`, where `R` is the smallest integer mm with `R >= spine.right` and `R^2 >= (r + t)^2 + w^2` over its folding parts (planner values S 73, M 82, L 92; the static_assert checks the rule, not the values).
  - `k_melee`, `k_shock_lance`: `(15, k_melee_folded_length / 2, 50)`.
  - Every other weapon: `weaponBoxHalfExtents(type)`.
- `k_melee_folded_length = 200 mm` (draft "maybe 200mm").
- `weaponGripHalfExtents(type)`: impalers → the spine part's half extents (spine offset is 0, so the spine box shares the envelope's centre and axes); every other weapon → `weaponBoxHalfExtents(type)`.

### Pose (`weapon_motion.hpp`, `human_arm_pose.hpp`)

- **`weaponPartPoses(envelope, type, spin_rad, fold)`** (new `fold` in [0, 1], clamped; 0 open, 1 folded):
  - A folding part, in the unrolled weapon frame, with `σ = sign(offset.right)` and `α = fold * π/2`:
    - hinge `H = (0, f, r)`;
    - long axis `a = σ*right*cos α - forward*sin α`;
    - width axis `b = forward*cos α + σ*right*sin α`;
    - centre `H + a*s`;
    - the returned box has `right = a`, `forward = b`, `up` = the envelope's `up`, and `half_extents = (s, t, w)` along (right, up, forward).
  - The centre and all three axes are then rolled by `part.roll + spin_rad` about the spin axis, exactly as a non-folding part is today.
  - Non-folding parts are unchanged for every `fold`.
- **`weaponOpenFraction(state, now, slot)`**, with `t = slotSwitchProgress(state, now)`:
  - Slot is current: `t * reloadOpen`.
  - Slot is the just-left previous slot (`previous != current`, `t < 1`): `1 - t`.
  - Otherwise 0.
  - `reloadOpen` with `R = magazineReload(w)` and `e = R - magazine_reload_remaining[slot]` (only while `remaining > 0` and `R > 0`, else 1): `1 - e/(k_fold_reload_fraction*R)` for `e < k_fold_reload_fraction*R`; 0 in the middle; `(e - (1 - k_fold_reload_fraction)*R)/(k_fold_reload_fraction*R)` for the last part; clamped to [0, 1].
  - `k_fold_reload_fraction = 0.2`.
- **Renderers.** `addWeaponBoxes` and the 2D weapon draw pass `fold = 1 - weaponOpenFraction(state, now, slot)`; the arm-slot box passes 0.
- **`idleWeaponPose`.** Every case uses `weaponFoldedHalfExtents` instead of `weaponBoxHalfExtents` (rest placement and returned `half_extents`). Non-folding weapons (every weapon except impalers and melee) are therefore unchanged. The melee strap's hilt stays at the wrist, and the 200 mm blade lies back along the forearm.
- **`humanArmPoses`.** Grips and steadying use `G` = the held box `B` with `half_extents = weaponGripHalfExtents(w)` (same centre and axes): right `rightGripPoint(G_h)`, left `leftSteadyPoint(G_h, …)`.
- **`meleeBladePose(state, progress)`:**
  - `full = |tip - rear|` (today's tip at the sim's range).
  - Length `ℓ = lerp(k_melee_folded_length, full, min(1, progress / k_melee_extend_fraction))`.
  - `center = rear + forward*ℓ/2`, `half_extents.z = ℓ/2`; `forward`, `up`, `right` are today's.
  - `k_melee_extend_fraction = 0.2`: engineering. The sim resolves the arc on the commit tick, so the draft's "shortly before the swing" can only be drawn inside the swing: the first 50 ms of 250.
  - At `progress >= 0.2` the pose is exactly today's.

### Numbers

| Number | Value | Source |
|---|---|---|
| `k_melee_folded_length` | 200 mm | draft "maybe 200mm" |
| `k_melee_extend_fraction` | 0.2 of the swing | engineering (above) |
| `k_fold_reload_fraction` | 0.2 of the magazine reload at each end | engineering: long enough to read at the impaler's reload, leaves the middle 60 % folded |
| half-limb span `s` | S 90, M 110, L 130 mm | half of today's limb half spans (design data unchanged) |
| folded envelope `R` | rule above | derived |

### Public API sketch

```cpp
// unbound/modelling/weapon/weapon_part.hpp
struct WeaponPart {
    WeaponPartShape shape = WeaponPartShape::k_box;
    FrameOffsetMm offset{};
    FrameOffsetMm half_extents{};
    bool spins = false;
    FrameOffsetMm spin_axis_offset{};
    DegreeI32 roll{};
    /// A half-limb that folds back along the weapon: `offset = (±half_extents.right, f, r)`, its
    /// hinge the inner end `(0, f, r)` (`weaponPartPoses`' `fold`).
    bool folds = false;
};

// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief The strapped (idle) length of every melee weapon.
inline constexpr MilliMeterI32 k_melee_folded_length = 200 * mm;
/// \brief The envelope of `type` drawn folded (at rest): impaler / ex-tip impaler `(R,
///   spine.forward, R)` with `R` the smallest integer mm `>= spine.right` whose square is `>= (r +
///   t)^2 + w^2` for every folding part (`r = offset.up`, `t = half_extents.up`, `w =
///   half_extents.forward`), so every folded part lies inside at every roll; `k_melee` and
///   `k_shock_lance` `(15, k_melee_folded_length / 2, 50)`; every other type
///   `weaponBoxHalfExtents(type)`. Never larger than `weaponBoxHalfExtents(type)` on any axis.
[[nodiscard]] constexpr FrameOffsetMm weaponFoldedHalfExtents(weapon::WeaponType type);
/// \brief The box the hands hold on `type`: the impaler's spine part half extents (centred on the
///   envelope), `weaponBoxHalfExtents(type)` for every other type.
[[nodiscard]] constexpr FrameOffsetMm weaponGripHalfExtents(weapon::WeaponType type);
// weaponParts: impalers = 1 spine + 2 * crossbowLimbCount half-limbs (folds = true, pairs
// mirrored in offset.right); every other part folds = false. crossbowLimbCount doc:
// "(weaponParts(type).size() - 1) / 2 for those six weapons".
```

```cpp
// src/unbound/pose/weapon_motion.hpp
/// \brief How much of a magazine reload folds the impaler at each end.
inline constexpr double k_fold_reload_fraction = 0.2;
/// \brief How much of the swing the drawn melee blade takes to extend.
inline constexpr double k_melee_extend_fraction = 0.2;

/// \brief The parts of `type` placed in `envelope`, crossbow limbs rolled by `spin_rad`, folding
///   parts folded by `fold` (clamped to [0, 1]; 0 open, 1 folded).
/// \detail Non-folding parts: exactly today's poses for every `fold`. A folding part with
///   `offset (σ s, f, r)`, `σ = ±1`, `α = fold * π / 2`, before the roll: hinge `H = (0, f, r)`,
///   long axis `a = σ*right*cos α - forward*sin α`, width axis `b = forward*cos α + σ*right*sin
///   α`, centre `H + a*s`; the returned pose has `right = a`, `forward = b`, `up` the envelope's
///   `up`, `half_extents = (s, half_extents.up, half_extents.forward)` along (right, up, forward).
///   Then the centre and all three axes are rolled by `part.roll + spin_rad` about the spin axis
///   exactly as a non-folding part. So at `fold = 0` the two halves of a limb together cover
///   today's limb; at `fold = 1` each half lies along `-envelope.forward` from its hinge; the hinge
///   (the inner end, `centre - right*s`) never moves with `fold`. Axes unit and orthogonal.
/// \pre `envelope`'s axes unit and mutually orthogonal.
[[nodiscard]] WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope, weapon::WeaponType type,
                                              double spin_rad, double fold);

/// \brief How open the weapon in `slot` is drawn at `now`, in [0, 1] (0 folded): the current slot
///   `t * reloadOpen`, the just-left previous slot (`previous != current`, `t < 1`) `1 - t`, any
///   other slot 0, with `t = slotSwitchProgress(state, now)`. `reloadOpen` is 1 unless
///   `magazine_reload_remaining[slot] > 0` and `R = magazineReload(weapon) > 0`; then with `e = R -
///   remaining` and `k = k_fold_reload_fraction`: `1 - e/(kR)` for `e < kR`, 0 for `kR <= e <=
///   (1-k)R`, `(e - (1-k)R)/(kR)` above, clamped to [0, 1]. Defined for every weapon; only
///   folding parts show it. Pure.
/// \pre `slot < k_inventory_slot_count`; `now >= *state.slots.switched_at` when set.
[[nodiscard]] double weaponOpenFraction(PlayerState const& state, TickPoint now, InventorySlot slot);

// idleWeaponPose: every case places and returns the box with weaponFoldedHalfExtents(weapon).
// meleeBladePose \detail: blade length `lerp(k_melee_folded_length, |tip - rear|, min(1, progress
// / k_melee_extend_fraction))` from `rear` along `forward`; at progress >= k_melee_extend_fraction
// exactly the previous pose (tip on the sim's range).

// src/unbound/pose/human_arm_pose.hpp
// humanArmPoses \detail: grips and steadying use `G` = `B` with half extents
// `weaponGripHalfExtents(weapon)` (same centre and axes) in place of `B`.
```

## Acceptance criteria

1. Impaler part tables: 1 spine + `2 * crossbowLimbCount` folding half-limbs, mirrored pairs; every other weapon's parts have `folds == false`; `crossbowLimbCount` unchanged.
2. `weaponPartPoses` at `fold = 0`: every non-folding part is identical to today. The two halves of each limb have centres at `±s` along the rolled bar axis and together span today's bar. This holds for every impaler at spins 0, 0.3, 1.
3. At `fold = 1` every folding part's `right` is `-envelope.forward` (1e-9) and its centre is `hinge - envelope.forward*s`. At every `fold` the hinge (`centre - right*s`) is fixed (1e-9 mm) and the axes are orthonormal.
4. `weaponFoldedHalfExtents`:
   - Every part of `weaponPartPoses(envelope, t, spin, 1)` has every corner inside the folded envelope (1e-6 mm) for impalers at 12 spins in [0, 2π).
   - Never larger than `weaponBoxHalfExtents` on any axis.
   - Equal to it for non-impaler, non-melee weapons.
   - Melee forward = `k_melee_folded_length / 2`.
5. `weaponGripHalfExtents` is the spine for impalers and the envelope otherwise.
6. `weaponOpenFraction` holds every documented class: at rest 0; current with `t` ∈ {0, ½, 1} gives `t`; previous gives `1 - t`; the reload ends and middle; `magazineReload == 0`.
7. `idleWeaponPose` returns folded half extents for every carrier class; for non-folding weapons the pose is bit-identical to before.
8. `humanArmPoses` with an impaler drawn: the right wrist is on `rightGripPoint` of the spine box lowered by one hand radius when in reach. Every suit and impaler size at pitch 0.
9. `meleeBladePose`: at progress 0 the length is `k_melee_folded_length`; at progress ≥ 0.2 the pose equals the previous formula (tip at the sim's range, 1e-9 mm); the length is non-decreasing in progress.
10. Both renderers draw folded impalers at rest and the fold/unfold during a switch and a reload (scenes below).
11. The existing weapon-clearance, rest-clearance and carrier tests stay green or move to the relation (rests got smaller).

## Test contract

- **Relations, not values.** Assert the folded bound (criterion 4) and the rule "smallest integer R" by checking `R` and `R - 1` against the inequality, not the planner's 73/82/92. Assert `k_melee_folded_length`, 0.2 and 0.2 only through their documented roles (lengths at progress 0, fraction breakpoints).
- **`weaponPartPoses`:**
  - Classes: non-impaler (fold has no effect), impaler at fold 0 / ½ / 1, fold outside [0, 1] clamped, spin 0 and non-zero.
  - Invariants: hinge fixed, orthonormal axes, count equal to `weaponParts(type).size()`, empty table → one box.
- **`weaponOpenFraction`:** rest / current / previous / reload classes; boundaries `e = kR` and `e = (1-k)R`; a reloading holstered impaler is 0.
- **`idleWeaponPose`, `humanArmPoses`, `meleeBladePose`:** criteria 7–9.
- **Do not test:** limb offsets, spine sizes, the planner's `R` values.
- **Smoke:** a light with an impaler S in its small slot (`stepWorld`):
  - At rest, `weaponBoxPoses` returns the folded envelope and `weaponOpenFraction` is 0.
  - After a switch into the slot completes, the fraction is 1.
  - After emptying the magazine, the fraction dips to 0 during the reload's middle and returns to 1 when the reload ends.

## Playtest steps

`bazel build //tools/scene_viewer`.

1. `tools/scene_viewer/scenes/fold_a_impaler.sh`: `--suit medium --weapons melee,pistol,impaler_s,impaler_m,none,none --camera side --size 1280x720 --do "switch:2@100,fire@400,fire@450,fire@500,fire@550" --at 50,175,250,700,900,<reload midpoint>,<reload end>`.
   - Correct: at 50 both impalers rest with limbs folded back along their spines; the S unfolds while it comes to the hands; after the magazine is empty the limbs fold in, stay folded, then open again.
   - Wrong: limbs sticking out at rest; the hands below the spine; limbs popping.
   - The coder fills in the reload times from `magazineReload(k_impaler_s)`.
2. `tools/scene_viewer/scenes/fold_b_melee.sh`: `--suit light --camera side --size 1280x720 --do "switch:0@0,fire@300" --at 250,310,325,350,500` (the swing is fired from the melee slot, as in `hands_e_melee_left.sh`).
   - Correct: at 250 a short stub along the left forearm; from 310 to 350 the blade grows to full length, early in the swing.
   - Wrong: the full-length sword strapped on; the blade growing through the whole swing.
3. In a match: an impaler loadout, reload repeatedly, and watch a teammate's back at rest.

## Sequencing

Runs before PLAN-utility-arm-rig (developer 2026-09-28). May run in parallel with PLAN-ego-view-polish, PLAN-arm-aim-aids and PLAN-ctf-overtime (it touches different functions in `entity_effects.cpp` and `renderer.cpp`; small textual merges only). Each step builds and passes tests.

1. **Modelling:** `WeaponPart::folds`, half-limb tables, `k_weapon_part_max`, `crossbowLimbCount` doc, `k_melee_folded_length`, `weaponFoldedHalfExtents`, `weaponGripHalfExtents`, static_asserts; `weapon_geometry_test`. Add `fold` to `weaponPartPoses` in the same commit with every caller passing `0.0`, so the drawing is unchanged.
2. **Pose:** fold math in `weaponPartPoses`, `weaponOpenFraction`, `idleWeaponPose` on folded extents, `humanArmPoses` spine grips, `meleeBladePose` extension; update the existing tests to relations.
3. **Render:** `addWeaponBoxes` and the 2D weapon draw pass `1 - weaponOpenFraction`.
4. **Tests** (tester) and scenes `fold_a_impaler.sh`, `fold_b_melee.sh`.
5. **Write-back:** STATUS; ISSUES "Held-weapon-poses leftovers" (c) and "Weapon-carrier-arms leftovers" (c) narrowed if the art critic agrees; PLAYTEST; MAP `modelling:weapon` (`weaponFoldedHalfExtents`, `weaponGripHalfExtents`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (no new edges).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; the sim never reads these).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
