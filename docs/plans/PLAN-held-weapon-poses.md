# PLAN-held-weapon-poses: weapons held in the hands, fired by their carrier, pivoting at the shoulders

Status: ready
High pair: yes (a sim change — spawn points of every hand and shoulder weapon at non-level pitch, a new sidearm mount, fire-by-carrier; kernel hash moves; plus a new IK layer that three renderers' paths read)
Backlog source: `docs/backlog/weapons_are_held_and_stowed.md` (part 1 of 2; part 2 is `PLAN-weapon-carrier-arms.md`, which starts after this plan merges). Verbatim lines this plan answers:
```
All weapon handling in-game shall be physically plausible.
I.e., we need to place the weapons where they could be held and where the player sees them to properly aim down.
This plan will encompass finding the "final" positions, i.e., fireing positions, and resting positions for all equipped weapons.
The animation (how to come there), will be done in a follow up -- may only be done here if it helps with determining the possibilities.
Modify the arm positions for each weapon type such that they could be naturally held.Assume grip position for right trigger hand in the lower back third of the blocks and a steadying position for the left hand below the barrel forward somewhere for larger weapons.
For side-arms: they are held in one hand, stretched forward to enable aiming down them.
For shoulder-mounted weapons: they are attached and the weapon hand only aims the laser pointer with a stretched arm.
Melee weapons are held in hand, assume a sword as default weapon for grip and swing, adding the arm to the swing animation can be part of this plan, but is no must.
```
Concept sources: `csvs/unbound - armors - public summary.csv` rows "arm array: … when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it and pull the trigger.", "melee weapon: is attached to left arm such that it can be drawn at any time", "side arm: is attached to right arm with some mechanic that can snap it into the right hand at any time", "targeting laser: wrist mounted on left arm, thus also available at any time, even when holding any weapon (they are stabilized by the utility arms anyhow)"; `csvs/unbound - loadout.csv` rows "small (s) … medium (m) … large (l) heavy armors only", `csvs/unbound - weapons - public summary.csv` row "side arms … mounted to the right arm, always ready".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A held weapon sits where the suit's own two-segment arms can hold it: the right hand on the grip, the left hand under the barrel, a sidearm held out in the right hand at arm's length, and shoulder weapons aimed by the stretched left arm (its wrist laser). Rounds leave from the position of the carrier that holds the weapon (fire-by-carrier), and the held weapon swings about the shoulder line instead of the eye. Aiming down then stops pushing the gun into the chest, and the arms can reach it at every pitch. This makes weapon handling physically plausible (backlog) on the primitive body PLAN-suit-body-model landed, and first person shows the forearms and hands holding the gun.

## Scope

In:
1. `carrierClass`: a pure rule in `//unbound/game:loadout` that assigns each carried weapon to one of the suit's carriers (sidearm, small, medium, large, arm, melee). A smaller weapon may ride a larger carrier.
2. Fire-by-carrier (developer, 2026-09-28): `firingMountForSlot` keys on the carrier class, not on the weapon's own category. The sidearm carrier fires from a new `FiringMount::k_sidearm` (arm stretched forward). Small and medium carriers fire from `k_hand`, the large carrier from `k_left_shoulder`, the arm slot from `k_right_shoulder`.
3. Shoulder pivot (developer, 2026-09-28): `firingPoint` for every mount except `k_throw` rotates about the horizontal line through both shoulder joints instead of the eye. At level aim every point is unchanged.
4. The muzzle insets are re-derived under the pivot by their existing rule. The clearance contract now ranges over carriers and excludes the arm parts that hold the weapon.
5. Two-bone IK (`solveTwoBone`) and the posed human arms (`humanArmPoses`) per carrier class:
   - sidearm: right hand on the grip, left arm in the ready pose;
   - small and medium: right hand on the grip, left hand steadying under the barrel's left edge, or the ready pose if that edge is out of reach;
   - large and arm: left arm stretched along the aim (the CSV's wrist laser), right arm in the ready pose;
   - melee swing: left hand on the sword (developer, 2026-09-28);
   - weapon switch: hands move linearly from the ready pose to the target.
6. `posedBodyPartPoses`: the body with those arms. Both backends' third-person bodies use it.
7. The drawn melee blade runs from the left hand to the unchanged reach tip.
8. First person draws the ego's elbows, forearms and hands (body suit model only).
9. Five checked-in scene scripts for the art critic.

Out (non-goals and follow-ups):
- Carrier arms (the robotic arm pairs from the backpack), rest positions of stowed weapons, sidearm and melee resting on the forearms, and the utility arm's size, root and throw point: all in `PLAN-weapon-carrier-arms.md`. Idle positions stay exactly as they are now (hips, back stack, left-shoulder stow).
- Any transition animation beyond the linear hand blend during the 150 ms switch: follow-up (backlog line 4).
- Hands staying glued to a box during the switch: follow-up.
- The trajectory-preview marker laser (`markerLaserOrigin`, PLAN-trajectory-preview) leaving from the posed left wrist: follow-up; do not change `markerLaserOrigin` here.
- Drawing a laser beam for the laser arm: follow-up.
- A small weapon in the arm slot (the weapons CSV's "small weapon slot" arm alternative): `slotMeetsCapacity` forbids it today; follow-up, noted by the developer 2026-09-28.
- Changing the clearance range to downward pitches: the developer's 2026-09-28 decision "downward aims may clip" stays; the pivot only makes the clip shallower.
- Torso or head following the pitch; left-handed configuration; 2D drawing of first-person arms (the 2D view has no first person).

## Current state

- Firing positions: `unbound/modelling/suit/suit_geometry.hpp`:
  - `FiringMount {k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_count}`; `SuitGeometry::firing` holds one `FrameOffsetMm` per mount in the aim frame from the eye. Hand and shoulder rows are the developer-approved table (2026-09-27).
  - `firingMount(category)`: side arm/small/medium → `k_hand`, large → `k_left_shoulder`, arm → `k_right_shoulder`.
  - static_asserted row invariants (`detail::suitGeometryRowHolds`, `detail::firingGrowsWithSuit`).
- `src/unbound/physics/weapon_pose.hpp` (`physics:types`, header-only; sim and renderers read it):
  - `firingPoint(state, aim_dir, mount) = eye + aimBasis·o`, rigid about the eye.
  - `firingMountForSlot(slot, weapons)` keys on `weapon::describe(w).category` ("a large weapon in `k_weapon_1` fires from the left shoulder").
  - `firingWeaponPose` puts the muzzle anchor on the firing point. Its clearance contract (pitch 0…+45°, every body part) is enforced by `src/unbound/pose/weapon_clearance_test.cc`, and the per-weapon insets (`detail::weaponMuzzleInset`, `unbound/modelling/weapon/weapon_geometry.hpp`) are "the smallest 10 mm step that clears".
  - `muzzlePoint`, `throwOrigin`, `grappleMuzzlePoint`.
- Positions have no size: `//unbound/game:loadout` `capacityHolds` counts classes; a weapon may use a larger class's share (heavy with two mediums; medium with three pistols, kept by developer decision).
- Body: `unbound/modelling/suit/body.hpp` `buildBody` gives static ready-pose arms (upper arm hangs, forearm forward); `src/unbound/pose/body_pose.hpp` `bodyPartPoses(state, aim_dir)` places it by heading. 3D `render::addSuitBody` (`render/entity_effects.cpp`) and 2D `drawSuitBody` (`render/renderer.cpp`) draw it; the own body is hidden in first person (`render/renderer3d_impl.cpp` ~line 1225); weapon boxes and the utility arm are drawn in every view.
- `src/unbound/pose/arm_chain.hpp` (`:arm_chain`, core only): a three-segment FABRIK chain; no two-bone solver.
- `src/unbound/pose/weapon_motion.hpp` (`:weapon`): `slotSwitchProgress`, `meleeSwingProgress`, `meleeBladePose` (pivot `eye − k_melee_pivot_below_eye_mm`, blade from the pivot to `meleeOf(w).range`), `idleWeaponPose`, `weaponBoxPoses`. `render/melee_trail.cpp` draws past `meleeBladePose`s.
- STATUS "Modelling package, firing positions, switch gate", "Suits drawn as a primitive body", "Rounds leave the drawn barrel". ISSUES this plan closes or narrows:
  - "Held-weapon audit" (2) (hand weapons sink into the chest looking down: narrowed, not closed);
  - "Suit-body-model leftovers" (b) (held weapon floats 25–40 cm above the ready-pose fists: closed);
  - "Modelling-firing-positions leftovers" (a) (first person: now shows hands).
- `src/unbound/physics/kernel_identity_test.cc` pins `k_kernel_identity_hash`; a plan that changes sim behaviour edits it and names it in the commit.

## Design

### Carrier class (`//unbound/game:loadout`, `unbound/game/loadout.hpp`)

A carrier is a place on the suit that holds one weapon. Each suit has one carrier per unit of `suit::describe(suit).capacity`: `sidearm` (every suit 1), `small` (1), `medium` (medium and heavy 1), `large` (heavy 1). The melee slot's carrier is `k_melee`, the arm slot's is `k_arm`. `carrierClass` names a carrier by its size class, a `weapon::WeaponCategoryType`, so `game` needs no new type and no new dependency.

Assignment over the four numbered positions, deterministic:
- Take the occupied positions whose weapon category is sidearm, small, medium or large.
- Order them by category descending (large first), then by position ascending.
- Each takes the smallest class `c >= its own category` that still has a free carrier (`c` from its own category up to large).
- A position that finds none, or whose weapon is melee or arm category, gets its own category (reachable only for loadouts that fail `capacityHolds`).

Under `capacityHolds`, every position gets a class at least its own category and no class is used more often than its capacity. Largest-first with smallest fit meets the nested-count condition that `capacityHolds` checks.

### Firing mounts (`//unbound/modelling:suit`)

- `FiringMount` gains `k_sidearm`, appended before `k_count` so existing indices stay: `{k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_sidearm, k_count}`. `SuitGeometryInputs::firing` / `SuitGeometry::firing` get a fifth row.
- New sidearm rows (aim frame from the eye, right/forward/up, mm), light `(105, 710, −115)`, medium `(165, 740, −165)`, heavy `(230, 770, −205)`.
  - Source: planner computation, 2026-09-28. The pistol (the longest sidearm) with its grip (see "Grips") at 80 % of `upper_arm_length + forearm_length` from the right shoulder joint, `shoulder_half_width / 2` right of the axis, 30 mm above the shoulder, rounded to 5 mm. Result: 456/570, 502/630, 554/690 mm. The shortest-grip sidearm (shotgun) lands at 92–94 % of reach.
  - The muzzle sits 9° below and 8° right of the view centre (light), in first-person view.
- New static_asserted row invariants (add to `detail::suitGeometryRowHolds` and `detail::firingGrowsWithSuit`):
  - `firing[k_sidearm]`: `right > 0`, `up < 0`, `forward > firing[k_hand].forward`, `|right| < describe(type).radius`;
  - across rows light→medium→heavy, every sidearm component's magnitude is non-decreasing.
- `firingMount(category)`: side arm → `k_sidearm`; small, medium → `k_hand`; large → `k_left_shoulder`; arm → `k_right_shoulder`; melee, none, count → `k_hand` (placeholder, as today). Never `k_throw`.

### Shoulder pivot (`physics/weapon_pose.hpp`)

`firingPoint(state, aim_dir, mount)` for `mount != k_throw`:
```
pivot  = feet + (0, 0, p.shoulder_up)            p = suitGeometry(suit).body_proportions
o      = firingOffset(suit, mount)
result = pivot + b.right·o.right + b.up·(o.up + eye_height − p.shoulder_up) + b.forward·o.forward
```
with `b = detail::aimBasis(aim_dir)`. `k_throw` keeps the eye formula (its move is PLAN-weapon-carrier-arms).

Properties:
- At a level aim, the result equals the old `eye + (o.forward, −o.right, o.up)` for aim +x, so the approved table and every level-aim picture stay.
- `b.right` is horizontal and the pivot lies on the line through both shoulder joint centres, so the distance from each shoulder joint centre to the result is the same for every aim of one yaw.

`muzzlePoint`, `firingWeaponPose`, `grappleMuzzlePoint` and the authored-action launch bases all go through `firingPoint`, so rounds, casts and the drawn box move together. The server's recompute is the same function, so no wire change. `stepWorld` stays pure; the pivot is double arithmetic like the eye formula, rounded where it is today.

`firingMountForSlot(suit, slot, weapons)`: `k_arm` → `k_right_shoulder`; otherwise `firingMount(carrierClass(suit, weapons, slot))`. Update every caller to pass the suit: sim (`action_gate.cpp`, `projectile.cpp` and any other hit of `rg firingMountForSlot`) and tests.

Kernel identity: the scenario fires at non-level pitches, so `k_kernel_identity_hash` changes. Edit it in the commit that introduces the pivot and `k_sidearm` and name it there.

### Clearance contract and insets

`firingWeaponPose`'s clearance contract becomes:
- For every suit and every carrier class `c` that suit has, and every weapon `w` whose category ranks `<= c` (for `c = k_arm`: the railgun), held at the mount `firingMount(c)`, at every view pitch in [0, +45]° with the target on the view ray at least 10 m from the eye:
- no point of any part of `weaponPartPoses(pose, w, spin)` at any spin lies strictly inside any part of `bodyPartPoses(state, aim.frame)`, excluding kinds `k_upper_arm`, `k_elbow_joint`, `k_forearm`, `k_hand` (they hold the weapon).

To place such a weapon, the test builds a loadout where `carrierClass` returns `c` for `w`; that loadout exists for every pair, because larger weapons fill the smaller carriers first.

`detail::weaponMuzzleInset` is re-derived by its existing documented rule (smallest whole 10 mm step per weapon that keeps the contract on every suit and carrier allowed to hold it); its `\brief` gains "and carrier". Expect larger insets for the chaingun S/M and impalers, whose rear top edge now swings toward the helmet at +45°. Insets only grow the forward offset of the drawn box relative to the muzzle; the reach contract below bounds them.

### Grips and holds (`//src/unbound/pose:human_arm`, new, `pose/human_arm_pose.hpp`)

- Grips, on a held box `B` (half extents `x` right, `y` up, `z` forward):
  - right grip `= B.center − B.forward·(2/3·z) − B.up·y`: the centre of the rear third of the bottom face (backlog: "lower back third of the blocks").
  - The left steadying edge is the segment on the bottom-left edge from `A = B.center − B.forward·(2/3·z) − B.right·x − B.up·y` to `F = B.center + B.forward·(2/3·z) − B.right·x − B.up·y`. The steady point is its most forward point within `max_reach` of the left shoulder, or none. The left edge, not the centre line: the medium suit's 330 mm half-shoulder width puts a centre-line hold out of reach.
- Reach `R = upper_arm_length + forearm_length`. Shoulders, elbows and wrists of the ready pose are `suitBody`'s right/left `k_shoulder_joint`, `k_elbow_joint` and `k_hand` centres (`a`), placed with `detail::bodyPoint` at `headingBasis(aim.frame)`. These are the same points `bodyPartPoses` yields, but `:human_arm` computes them itself because `:body` depends on `:human_arm`.
- Hold per arm, from `c = carrierClass(state.suit_type, state.loadout.weapons, slots.current)` and `B = firingWeaponPose(state, aim, current)`:

  | `c` | right arm | left arm |
  |---|---|---|
  | `k_side_arm` | `k_grip` at right grip of `B` | `k_ready` |
  | `k_small`, `k_medium` | `k_grip` | `k_steady` at `leftSteadyPoint(B, left shoulder, R·19/20)`, else `k_ready` |
  | `k_large`, `k_arm` | `k_ready` | `k_laser` at `left shoulder + aim.frame · (R·49/50)` |
  | `k_melee`, `k_none` | `k_ready` | `k_ready` |

  While `meleeSwingProgress(state)` has a value below 1, the left arm is `k_melee` at `meleeHandPoint(state, progress)`, overriding the table.
- Switch blend: with `t = slotSwitchProgress(state, now) < 1`, every arm whose hold is `k_grip`, `k_steady` or `k_laser` aims at `ready_wrist + (target − ready_wrist)·t`.
- Solve: a `k_ready` arm is exactly the static ready pose (no IK). Every other arm is `solveTwoBone(shoulder, target, upper_arm_length, forearm_length, hint)`, with hint `heading.right − world_up` for the right arm and `−heading.right − world_up` for the left (elbow out and down).
- Engineering choices: 19/20 keeps a visible elbow bend on the steadying arm; 49/50 is "stretched" (backlog line 7) without the solver's straight-arm degeneracy.

### Melee hand and blade

- `meleeHandPoint(state, progress)`, in the swing's latched frame:
  - heading `h = headingBasis(aimDirFromYawPitch(yawFromQuantum(swing_yaw), 0))`;
  - left shoulder `feet − h.right·shoulder_half_width + up·shoulder_up`;
  - target `pivot + meleeSwingDirection(yaw, pitch, sweep(progress)) · forearm_length`, with `pivot = eyePoint − (0, 0, k_melee_pivot_below_eye_mm)` and `sweep` as `meleeBladePose` has it today;
  - result: the `solveTwoBone` effector with hint `−h.right − world_up`.
- `meleeBladePose(state, progress)`:
  - tip `= pivot + dir · range` (unchanged, so the drawn reach still equals the sim's `resolveMeleeHits` range); rear `= meleeHandPoint(state, progress)`;
  - `forward = normalize(tip − rear)`, `half_extents.z = |tip − rear| / 2`, `center` the midpoint;
  - `up` = `meleeSwingNormal` made orthogonal to `forward` and normalised (if shorter than 1e-6: `aimBasis(forward).up`), `right = cross(forward, up)`; x/y half extents as today.
- Sim melee is untouched. The trail (`render/melee_trail.cpp`) follows automatically.
- Forearm length (270/300/330 mm) as the grip distance is an engineering choice. At the arc's far right end the heavy's target is out of reach; the solver then stretches, and the blade still starts at the hand.

### Posed body (`pose:body`)

`posedBodyPartPoses(state, aim, now)`: `bodyPartPoses(state, aim.frame)` with, per side, `k_upper_arm` (capsule shoulder→elbow), `k_elbow_joint` (sphere at elbow), `k_forearm` (capsule elbow→wrist), `k_hand` (sphere at wrist) re-placed from `humanArmPoses`. Radii, kinds, sides and order are unchanged. `bodyPartPoses` itself is unchanged: the utility-arm clearance test and every existing body test keep reading the static body.

### Rendering

- 3D `render::addSuitBody` and 2D `drawSuitBody` take `WeaponAim const& aim, TickPoint now` instead of `aim_dir` and draw `posedBodyPartPoses`. Callers pass the aim and frame tick they already have (`renderer3d_impl.cpp` remote and ego paths; the 2D path).
- New `render::addFirstPersonArms(entity_renderer, state, aim, now, body_color, effect_color)` in `render/entity_effects.{hpp,cpp}`: the `k_elbow_joint`, `k_forearm` and `k_hand` parts of `posedBodyPartPoses`, drawn with `addBodyPart` and `bodyPartTone`. `renderer3d_impl.cpp` calls it for the ego when `s.view_mode == ViewMode::k_first && s.ego_has_body && s.suit_model == SuitModel::k_body`, next to `addWeaponBoxes`.

### Modules, dependencies, threads

New targets in `//src/unbound/pose`:
- `:weapon_progress` (`weapon_progress.hpp`): `slotSwitchProgress` and `meleeSwingProgress` moved verbatim from `weapon_motion.hpp`, which includes it so every includer keeps compiling. Deps: `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/game:loadout`.
- `:weapon_parts` (`weapon_parts.hpp`, moved out of `:weapon`'s `hdrs` unchanged, with its current deps: `//src/unbound/core`, `//unbound/common:weapon`, `//unbound/game:loadout`, `//unbound/modelling:weapon`). `:weapon` and `:pose` depend on it, and every other target that includes `weapon_parts.hpp` (`rg -l weapon_parts.hpp`) gets a direct dep. Needed because `:human_arm` reads `k_melee_pivot_below_eye_mm`.
- `:human_arm` (`human_arm_pose.hpp`, header-only). Deps: `:arm_chain`, `:body_frame`, `:weapon_progress`, `:weapon_parts`, `//src/unbound/core`, `//src/unbound/physics:types`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/modelling:suit`, `//unbound/modelling:weapon`, `//unbound/game:loadout`. It must not include `body_pose.hpp` or `weapon_motion.hpp`.

New target edges: `:body → :human_arm`, `:weapon → :human_arm`, `:weapon → :weapon_progress`, `:weapon → :weapon_parts`, `:pose → :weapon_parts`. `:arm_chain` stays core-only. No new package edge (pose→game, pose→physics, render→pose exist); run `scripts/dependency-graph.sh --check`. Render thread only; nothing new in the sim thread besides the `firingPoint` and `firingMountForSlot` change. No config key, no binding, no wire or map format change.

### Numbers and sources

| Number | Value | Source / where |
|---|---|---|
| sidearm firing rows | see above | planner computation 2026-09-28, `k_suit_geometries` |
| grip on the rear third, bottom face | 2/3·z behind centre | backlog line 5 |
| steadying reach | R·19/20 | engineering choice, `human_arm_pose.hpp` `k_steady_reach_fraction` |
| laser reach | R·49/50 | backlog line 7 "stretched arm"; `k_laser_reach_fraction` |
| elbow hints | ±right − up | engineering choice |
| melee grip distance | `forearm_length` | engineering choice |
| muzzle insets | re-derived | existing rule in `weapon_geometry.hpp` |

### Public API sketch

`unbound/game/loadout.hpp`:
```cpp
/// \brief Which of `suit`'s carriers holds the weapon in `slot`, named by the carrier's size
///   class: `k_melee` for an occupied `InventorySlot::k_melee`, `k_arm` for an occupied
///   `InventorySlot::k_arm`, `k_none` for an empty slot (`weapon::WeaponType::k_none`), and for an
///   occupied numbered position the class of the carrier assigned to it.
/// \pre `suit < suit::SuitType::k_count`; every entry of `weapons` a valid `weapon::WeaponType`.
/// \detail The suit has `describe(suit).capacity.sidearm/small/medium/large` carriers of each
///   class. The occupied positions `k_weapon_1..4` whose category is side arm, small, medium or
///   large are taken in order of category descending (large first), ties by position ascending;
///   each takes the smallest class `c >= its own category` (the `WeaponCategoryType` ranking of
///   `slotMeetsCapacity`) that still has a free carrier. A position that finds none, or whose
///   weapon has another category, gets its own category. Consequences: when `capacityHolds(suit,
///   weapons)`, every occupied position gets a class at least its own category and no class is
///   returned for more positions than its capacity; when every weapon's category has a carrier
///   of its own, the result is the weapon's own category. Examples: heavy with `chaingun_m`,
///   `disc_launcher_m` in positions 3 and 4 → `k_medium` for position 3, `k_large` for position 4;
///   medium with a pistol in positions 1..3 → `k_side_arm`, `k_small`, `k_medium`. Pure,
///   constexpr.
[[nodiscard]] constexpr weapon::WeaponCategoryType carrierClass(suit::SuitType suit,
                                                                SlotWeapons const& weapons,
                                                                InventorySlot slot);
```

`unbound/modelling/suit/suit_geometry.hpp`:
```cpp
/// \brief Where a round, grapple cast or thrown item leaves the suit. `k_hand`: two-handed hold
///   in front of the right chest (small and medium carriers); `k_left_shoulder`: over the left
///   shoulder (large carrier); `k_right_shoulder`: over the right shoulder (arm slot, grapple
///   cast); `k_throw`: the utility arm's release point; `k_sidearm`: the right hand stretched
///   forward (sidearm carrier).
enum class FiringMount : U8 { k_hand, k_left_shoulder, k_right_shoulder, k_throw, k_sidearm, k_count };

/// \brief The firing mount of a carrier of class `category`: side arm -> `k_sidearm`; small,
///   medium -> `k_hand`; large -> `k_left_shoulder`; arm -> `k_right_shoulder`; melee, none, count
///   -> `k_hand` (placeholder; a melee weapon is never fired). Never `k_throw`.
[[nodiscard]] constexpr FiringMount firingMount(weapon::WeaponCategoryType category);
```
(`k_suit_geometries`' `\detail` gains the `k_sidearm` invariants and its source line; `firingOffset` is unchanged in shape.)

`src/unbound/physics/weapon_pose.hpp`:
```cpp
/// \brief The firing mount of the weapon in `slot` of a `suit` loadout: `k_right_shoulder` for
///   `InventorySlot::k_arm` whatever it holds; otherwise `firingMount(carrierClass(suit, weapons,
///   slot))` -- keyed on the carrier that holds it, not on the weapon's own category: a medium
///   weapon riding the heavy's large carrier fires from the left shoulder, a pistol riding the
///   small carrier fires from `k_hand`.
/// \pre `suit` valid; `slot < k_inventory_slot_count`.
[[nodiscard]] constexpr FiringMount firingMountForSlot(suit::SuitType suit, InventorySlot slot,
                                                       SlotWeapons const& weapons);

/// \brief The world point a round, cast or throw of `state`'s suit leaves from at `mount`.
///   `k_throw`: `eyePoint(state) + b.right*o.right + b.up*o.up + b.forward*o.forward`. Every other
///   mount: `pivot + b.right*o.right + b.up*(o.up + e - s) + b.forward*o.forward` with `pivot =
///   feet + (0, 0, s)`. Here `b = detail::aimBasis(aim_dir)`, `o = firingOffset(state.suit_type,
///   mount)`, `e = eyeHeightMm(state.suit_type)`, `s =
///   suitGeometry(state.suit_type).body_proportions.shoulder_up`.
/// \pre `aim_dir` unit; `mount != FiringMount::k_count`; `state.suit_type` valid.
/// \detail For a level aim along world +x every mount gives `eye + (o.forward, -o.right, o.up)`.
///   For every non-throw mount the point turns about the horizontal line through both shoulder
///   joint centres (`(+-shoulder_half_width, 0, shoulder_up)` in the body frame): for two aims of
///   the same yaw and pitches in (-90, +90) degrees, the distance from either shoulder joint
///   centre to the result is the same. `k_throw` is rigid about the eye (`|result - eye| ==
///   |o|`). Translating `state.body.position` translates the result by the same vector.
[[nodiscard]] inline Vec3<Length> firingPoint(PlayerState const& state,
                                              Vec3<double> const& aim_dir, FiringMount mount);
```
`firingWeaponPose`'s `\detail` replaces its clearance paragraph with the contract in "Clearance contract and insets" (carrier classes, arm parts excluded). `muzzlePoint`, `heldWeaponPose`, `grappleMuzzlePoint` and `throwOrigin` keep their signatures and relations.

`src/unbound/pose/arm_chain.hpp`:
```cpp
/// \brief A solved two-segment limb: `root` (shoulder), `joint` (elbow), `effector` (wrist).
struct TwoBonePosture {
    Vec3<Length> root;
    Vec3<Length> joint;
    Vec3<Length> effector;
};

/// \brief The two-segment limb from `root` with segment lengths `first` and `second` that puts
///   its effector on `target`, bending toward `bend_hint`.
/// \pre `first > 0`, `second > 0`; `bend_hint` non-zero.
/// \detail With `d = |target - root|`: `|joint - root| == first` and `|effector - joint| ==
///   second` (relative 1e-9) always. If `|first - second| <= d <= first + second`, `effector ==
///   target` (within 1e-6 mm). If `d > first + second`, the limb is straight toward `target`
///   (`effector = root + unit(target - root) * (first + second)`). If `d < |first - second|`,
///   the limb folds with `effector = root + unit(target - root) * |first - second|`. If `d` is
///   below 1e-6 mm, `unit(bend_hint)` stands in for the direction. The joint lies in the plane of
///   `target - root` and `bend_hint`, on `bend_hint`'s side: with `n` the part of `bend_hint`
///   orthogonal to `target - root`, `dot(joint - root, n) >= 0`. If `bend_hint` is parallel to
///   `target - root`, any unit vector orthogonal to it is used (deterministic: the cross product
///   with world +z, or with world +x if that is shorter than 1e-9). Pure, deterministic.
[[nodiscard]] TwoBonePosture solveTwoBone(Vec3<Length> const& root, Vec3<Length> const& target,
                                          Length first, Length second,
                                          Vec3<double> const& bend_hint);
```

`src/unbound/pose/weapon_progress.hpp` (new; `slotSwitchProgress`, `meleeSwingProgress` moved verbatim, Doxygen unchanged).

`src/unbound/pose/human_arm_pose.hpp` (new):
```cpp
/// \brief What a human arm does: `k_ready` the static ready pose of `suitBody`; `k_grip` right
///   hand on the held weapon's grip; `k_steady` left hand under the held weapon's left edge;
///   `k_laser` left arm stretched along the aim (the wrist laser); `k_melee` left hand on the
///   sword.
enum class HandHold : std::uint8_t { k_ready, k_grip, k_steady, k_laser, k_melee };

/// \brief One posed human arm in world space: shoulder joint centre, elbow, wrist (the hand
///   sphere's centre), and what it holds.
struct HumanArmPose {
    Vec3<Length> shoulder;
    Vec3<Length> elbow;
    Vec3<Length> wrist;
    HandHold hold = HandHold::k_ready;
};

/// \brief Both human arms.
struct HumanArmPoses {
    HumanArmPose left;
    HumanArmPose right;
};

/// \brief Fraction of the arm's reach inside which the left hand may steady a weapon.
inline constexpr double k_steady_reach_fraction = 19.0 / 20.0;

/// \brief Fraction of the arm's reach the laser arm stretches to.
inline constexpr double k_laser_reach_fraction = 49.0 / 50.0;

/// \brief The right hand's grip on `box`: the centre of the rear third of its bottom face,
///   `box.center - box.forward * (2/3 * half_extents.z) - box.up * half_extents.y`.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] Vec3<Length> rightGripPoint(WeaponBoxPose const& box);

/// \brief Where the left hand steadies `box`: the most forward point of the bottom-left edge
///   segment from `A = box.center - forward*(2/3 z) - right*x - up*y` to `F = box.center +
///   forward*(2/3 z) - right*x - up*y` (x, y, z = `box.half_extents`) whose distance to
///   `left_shoulder` is at most `max_reach`; `nullopt` if no point of the segment is that close.
/// \pre `box`'s axes unit and orthogonal; `max_reach > 0`.
/// \detail `F` itself when `|F - left_shoulder| <= max_reach`; otherwise the point of the
///   segment's reachable interval nearest `F` (exactly at distance `max_reach`, within 1e-6 mm);
///   `nullopt` when the interval is empty.
[[nodiscard]] std::optional<Vec3<Length>> leftSteadyPoint(WeaponBoxPose const& box,
                                                          Vec3<Length> const& left_shoulder,
                                                          Length max_reach);

/// \brief The left wrist at swing `progress` of `state`'s latched melee swing, in the swing's
///   own frame (heading from `state.melee.swing_yaw`, pitch 0).
/// \pre `progress` in [0, 1]; `state.suit_type` valid.
/// \detail Target `pivot + meleeSwingDirection(yaw, pitch, h - 2*h*progress) * forearm_length`
///   with `pivot = eyePoint(state) - (0, 0, k_melee_pivot_below_eye_mm)`, `h` the melee half
///   angle (as `meleeBladePose`), `yaw`/`pitch` the latched swing angles; the result is the
///   `solveTwoBone` effector from the left shoulder joint centre at that heading (`upper_arm_length`,
///   `forearm_length`, hint `-right - up`). Its distance to that shoulder never exceeds
///   `upper_arm_length + forearm_length`; it equals the target whenever the target is within
///   reach.
[[nodiscard]] Vec3<Length> meleeHandPoint(PlayerState const& state, double progress);

/// \brief Both human arms of `state` for `aim` at `now`.
/// \pre `aim.frame` unit; `state.slots.current < k_inventory_slot_count`; `state.suit_type` valid.
/// \detail `R = upper_arm_length + forearm_length` of the suit; shoulders are the `suitBody`
///   `k_shoulder_joint` centres placed by `detail::bodyPoint` at `detail::headingBasis(aim.frame)`
///   (the points `bodyPartPoses(state, aim.frame)` yields). Holds from `c =
///   carrierClass(state.suit_type, state.loadout.weapons, current)` and `B =
///   firingWeaponPose(state, aim, current)`: `k_side_arm` -> right `k_grip` at
///   `rightGripPoint(B)`, left `k_ready`; `k_small`/`k_medium` -> right `k_grip`, left `k_steady`
///   at `leftSteadyPoint(B, left shoulder, R * k_steady_reach_fraction)` or `k_ready` when that is
///   `nullopt`; `k_large`/`k_arm` -> right `k_ready`, left `k_laser` at `left shoulder +
///   aim.frame * R * k_laser_reach_fraction`; `k_melee`/`k_none` -> both `k_ready`. While
///   `meleeSwingProgress(state)` is a value `q < 1`, the left arm is `k_melee` at
///   `meleeHandPoint(state, q)` instead. With `t = slotSwitchProgress(state, now) < 1`, a
///   `k_grip`/`k_steady`/`k_laser` target `T` becomes `ready_wrist + (T - ready_wrist) * t`. A
///   `k_ready` arm is exactly the ready pose: `elbow`/`wrist` equal the `k_elbow_joint`/`k_hand`
///   centres of `bodyPartPoses(state, aim.frame)`. Every other arm is `solveTwoBone(shoulder,
///   target, upper_arm_length, forearm_length, hint)` with hint `heading.right - up` (right arm) or
///   `-heading.right - up` (left arm), `heading = detail::headingBasis(aim.frame)`. Hence
///   `|elbow - shoulder| == upper_arm_length` and `|wrist - elbow| == forearm_length` for every
///   non-ready arm, and the wrist is on its target whenever the target is within reach. Pure.
[[nodiscard]] HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                          TickPoint now);
```

`src/unbound/pose/body_pose.hpp`:
```cpp
/// \brief `bodyPartPoses(state, aim.frame)` with the human arms posed by `humanArmPoses(state,
///   aim, now)`: per side, `k_upper_arm` is the capsule shoulder -> elbow, `k_elbow_joint` the
///   sphere at the elbow, `k_forearm` the capsule elbow -> wrist, `k_hand` the sphere at the
///   wrist. Radii, kinds, sides, order and every other part are `bodyPartPoses`'.
/// \pre as `bodyPartPoses` and `humanArmPoses`.
/// \detail When both arms are `k_ready` the result equals `bodyPartPoses(state, aim.frame)`.
[[nodiscard]] BodyPartPoses posedBodyPartPoses(PlayerState const& state, WeaponAim const& aim,
                                               TickPoint now);
```

`src/unbound/pose/weapon_motion.hpp`:
```cpp
/// \brief The sword at swing `progress` in [0, 1]: from the left hand to the reach tip.
/// \pre `progress` in [0, 1].
/// \detail `tip = pivot + meleeSwingDirection(swing_yaw, swing_pitch, h - 2*h*progress) *
///   meleeOf(w).range` (pivot and `h` as today: `eyePoint - (0, 0,
///   k_melee_pivot_below_eye_mm)`, the half angle of `meleeOf(w).half_angle_cos`); `rear =
///   meleeHandPoint(state, progress)`; `forward = unit(tip - rear)`; `center = (tip + rear)/2`;
///   `half_extents = (x, y, |tip - rear|/2)` with x/y from `weaponBoxHalfExtents` of the melee
///   slot's occupant; `up` = `meleeSwingNormal(swing_yaw, swing_pitch)` minus its `forward`
///   component, normalised (if shorter than 1e-6: `detail::aimBasis(forward).up`); `right =
///   cross(forward, up)`. The tip is exactly where the old blade's tip was, for every progress.
[[nodiscard]] inline WeaponBoxPose meleeBladePose(PlayerState const& state, double progress);
```

`src/unbound/render/entity_effects.hpp`:
```cpp
/// \brief `state`'s suit as posed by `posedBodyPartPoses(state, aim, now)` (body model), or
///   the capsule (`SuitModel::k_capsule`); tones from `bodyPartTone`.
void addSuitBody(render3d::EntityRenderer& entity_renderer, PlayerState const& state,
                 WeaponAim const& aim, TickPoint now, SuitModel model, SDL_FColor body_color,
                 SDL_FColor effect_color);

/// \brief The first-person arms of `state`: the `k_elbow_joint`, `k_forearm` and `k_hand` parts
///   of `posedBodyPartPoses(state, aim, now)`, both sides, drawn as `addSuitBody` draws them.
void addFirstPersonArms(render3d::EntityRenderer& entity_renderer, PlayerState const& state,
                        WeaponAim const& aim, TickPoint now, SDL_FColor body_color,
                        SDL_FColor effect_color);
```

## Acceptance criteria

1. `carrierClass` exists in `//unbound/game:loadout` with the documented rule; `//unbound/game` still depends only on `//unbound/common` (`check_structural_deps.sh` assertion 7).
2. For every suit and every loadout that passes `capacityHolds`, every occupied numbered position gets a class at least its own category and no class is returned more often than that suit's capacity for it. For each suit's `defaultLoadout`, every slot's class equals its weapon's own category.
3. `firingMountForSlot(suit, slot, weapons)` returns `firingMount(carrierClass(...))` for every numbered slot, and `k_right_shoulder` for `k_arm`.
   - A heavy with `chaingun_m` and `disc_launcher_m` fires the second from `k_left_shoulder`.
   - A medium with three pistols fires them from `k_sidearm`, `k_hand`, `k_hand`.
4. `FiringMount::k_sidearm` exists with the three sidearm rows. The static_asserts cover its sign, forward-of-hand and growth invariants.
5. For every suit and every non-throw mount, `firingPoint` at a level aim equals `eye + (o.forward, −o.right, o.up)` (aim +x). The distance from each shoulder joint centre to it is the same at every pitch in [−80, +80]° for one yaw. `k_throw` is unchanged.
6. Rounds still leave `muzzlePoint`, and a single-muzzle round still flies along the drawn box's forward (existing relations hold).
7. The clearance contract holds, as re-stated, for every suit × carrier class the suit has × weapon whose category ranks ≤ that class (railgun for `k_arm`) × pitch in [0, +45]°. Every inset is the smallest 10 mm step that achieves it.
8. Reach: for every suit × carrier class in {side arm, small, medium} × weapon whose category ranks ≤ that class × pitch in [−45, +45]°, `|rightGripPoint(firingWeaponPose) − right shoulder| ≤ upper_arm_length + forearm_length`.
9. `humanArmPoses` holds per the table, for every suit.
   - Every non-ready arm keeps its segment lengths (1e-6 relative).
   - A `k_grip`, `k_steady` or `k_laser` wrist is on its target (0.01 mm) after the switch completes, whenever the target is within reach.
   - A `k_ready` arm equals the static ready pose.
   - During a switch the targets move linearly from the ready wrist.
10. A melee swing moves the left wrist along `meleeHandPoint`. The drawn blade starts at that wrist, and its tip equals the pre-plan tip for every progress.
11. `posedBodyPartPoses` equals `bodyPartPoses` when both arms are ready, and replaces exactly the eight arm parts otherwise.
12. 3D and 2D third-person bodies draw the posed arms. First person draws the ego's elbows, forearms and hands in the body suit model, and nothing new in capsule mode.
13. `k_kernel_identity_hash` is updated in the commit that introduces the pivot, with the change named in that commit message. `bazel test //...` is green. `scripts/dependency-graph.sh --check` passes.
14. The five scene scripts below exist and run.

## Test contract

The tester writes from the headers and this contract only. Never pin: firing-table numbers beyond the relations here, inset values, the reach and hint fractions' numeric values beyond "≤ R", colours, pixel positions.

- `carrierClass`:
  - Classes: melee slot occupied or empty; arm slot occupied or empty; empty numbered position.
  - Every legal loadout per suit: enumerate every assignment of `k_none` or any sidearm/small/medium/large weapon to the suit's present positions that passes `validateLoadout`; assert the count and rank properties of criterion 2.
  - Weapon categories each with their own carrier give their own category.
  - The two documented examples.
  - An illegal loadout (light with a large weapon): that position returns the large category (fallback).
  - Ties by position: two pistols; the lower position gets `k_side_arm`.
  - Do not pin the iteration order beyond these observables.
- `firingMount`: each category → documented mount; never `k_throw`.
- `firingMountForSlot`: every slot of every default loadout; the heavy two-mediums and medium three-pistols examples; `k_arm` whatever it holds.
- `firingPoint`:
  - Classes: each mount; level vs pitched aim; the vertical aims `(0, 0, ±1)` stay finite.
  - Assert the level-aim equality, shoulder-distance invariance over pitch −80…+80 at fixed yaw for non-throw mounts, and `|result − eye| == |o|` for `k_throw`.
  - Assert translation equivariance.
  - Do not pin coordinates.
- `firingWeaponPose` clearance: extend `pose/weapon_clearance_test.cc` to the re-stated contract. Pitch sweep 0…+45 in 5° steps, spin at 0 and one non-zero value.
- Reach (criterion 8): sweep −45…+45 in 5° steps and four yaws.
- `solveTwoBone`:
  - Classes: `d` inside the annulus; exactly `first + second`; beyond it; below `|first − second|`; `d = 0`; `bend_hint` parallel to `target − root`; equal and unequal lengths.
  - Assert segment lengths, effector on target inside the annulus, straight or folded outside, the joint on the hint side, determinism (two calls, identical bits).
- `rightGripPoint`: an axis-aligned box and a rotated box; the point lies on the bottom face at 1/6 of the length from the rear face.
- `leftSteadyPoint`:
  - Classes: `F` within reach → `F`; only part reachable → a point at exactly `max_reach`, on the segment, nearer `F` than any other reachable point; nothing reachable → `nullopt`; `A` alone reachable at the boundary.
- `meleeHandPoint`:
  - Within `R` of the latched-frame left shoulder for progress 0, 0.5, 1 and swing pitches −45, 0, +45.
  - Equals the target whenever the target is within reach (construct a case, e.g. light at progress 0.5).
- `humanArmPoses`: per suit and carrier class (use loadouts from the `carrierClass` examples plus defaults):
  - the hold table;
  - lengths;
  - wrist on target at `slotSwitchProgress == 1` when reachable;
  - ready-pose equality;
  - melee override while `meleeSwingProgress < 1`;
  - linear blend at `t = 0.5`: the target is the midpoint.
  Build states through `stepWorld` or direct `PlayerState` fields (`slots.current`, `slots.switched_at`, `melee.cooldown_remaining`) as the headers document.
- `posedBodyPartPoses`: equality with `bodyPartPoses` when ready (melee slot current, no swing); otherwise exactly the eight arm parts differ, and each arm part's endpoints are the `humanArmPoses` points.
- `meleeBladePose`:
  - Tip equals `pivot + dir·range`, recomputed from the documented formula, for progress 0, 0.5, 1.
  - Rear equals `meleeHandPoint`; `forward`, `right`, `up` orthonormal.
- Smoke (end to end through the app's entry points):
  - A heavy with `melee, shotgun, chaingun_s, chaingun_m, disc_launcher_m, none` steps through `stepWorld`: switch to position 4, wait out the switch, fire at view pitch +30°.
  - The spawned round's position equals `muzzlePoint` of the `k_left_shoulder` mount (rounded as `spawnFromBasis` documents).
  - `humanArmPoses` on that state has the left arm `k_laser` and the right arm `k_ready`.
- Existing tests the coder updates, not the tester: those asserting the eye-rigid `firingPoint` for hand/shoulder mounts, `firingMountForSlot`'s two-argument form, and the clearance test's body set (`physics/weapon_pose_test.cc`, `physics/weapon_aim_test.cc`, `physics/muzzle_alignment_smoke_test.cc`, `pose/weapon_clearance_test.cc`, `modelling/suit/suit_geometry_test.cc`). Rewrite each as the new relation; never loosen to "near".

## Playtest steps

Settings: `./play --host`, `graphics suit_model = body`, flat or testbed map; third person with `Z`, side view with `X`.

1. Light, default loadout, `1` (pistol).
   - Correct: right arm nearly straight forward, pistol in the right hand ahead of and below the right eye; left arm in the ready pose. Look up and down fully: arm and pistol swing about the shoulder; the pistol never enters the body.
   - Wrong: pistol away from the hand, or elbow bent backward or up.
   - Over-corrected: arm locked dead straight with the hand past the pistol grip.
2. Same, `2` (disc launcher S), first person.
   - Correct: both forearms and hands visible holding the launcher, right hand under its rear, left hand under its left edge further forward.
   - Wrong: hands floating below the gun, or forearms slicing through the camera.
3. Heavy, default loadout, `4` (mortar), side view.
   - Correct: mortar on the left shoulder, left arm stretched along the aim at every pitch, right arm in the ready pose.
4. Heavy loadout `melee, shotgun, chaingun_s, chaingun_m, disc_launcher_m` (loadout screen), `4`.
   - Correct: the medium disc launcher sits on the left shoulder like a large weapon (fire-by-carrier) and its discs leave from there.
   - Wrong: it is held in the hands.
5. Medium, any gun, melee (`E`) in third person.
   - Correct: the left hand carries the sword through the arc and the blade tip reaches as far as before.
   - Wrong: blade starting at the chest centre with no hand on it.
6. Any suit, chaingun M or impaler M, look fully down.
   - Known and accepted (developer 2026-09-28): the gun's rear may dip into the chest at steep downward aims, visibly less deep than before.
   - Report which suit/weapon still clips at −20°.

## Scene scripts (coder adds, art critic judges)

Checked in under `tools/scene_viewer/scenes/`, each with the header comment convention (what is correct, what is wrong, "Run `bazel build //tools/scene_viewer` first"):
- `hands_a_pistol_pitch.sh`: `--suit light --weapons melee,pistol,disc_launcher_s,none,none,none --camera side --distance 3500 --size 1280x720 --do "switch:1@0,look:0,-45@300,look:0,45@600" --at 250,550,850`
- `hands_b_two_handed_front.sh`: `--suit medium --weapons melee,pistol,chaingun_s,chaingun_m,none,none --camera front --size 1280x720 --do "switch:3@0" --at 300`
- `hands_c_two_handed_first.sh`: the same with `--camera first`
- `hands_d_mortar_laser.sh`: `--suit heavy --weapons melee,shotgun,chaingun_s,disc_launcher_m,mortar,none --camera side --size 1280x720 --do "switch:4@0,look:0,30@300" --at 250,550`
- `hands_e_melee_left.sh`: `--suit medium --weapons melee,pistol,chaingun_s,none,none,none --camera top --size 1280x720 --do "fire@100" --at 150,220,300` (current slot 0 is melee at spawn, as `melee_pitch_a.sh` relies on)

## Sequencing

Each step builds and tests green on its own.

1. `game`: `carrierClass` in `unbound/game/loadout.hpp` plus its unit test in the existing loadout test target. No sim change.
2. `pose:arm_chain`: `TwoBonePosture`, `solveTwoBone` in `arm_chain.{hpp,cpp}` plus tests. No caller yet.
3. `pose`: split `slotSwitchProgress`/`meleeSwingProgress` into `:weapon_progress` (`weapon_motion.hpp` includes it) and `weapon_parts.hpp` into `:weapon_parts`; BUILD deps. Pure move.
4. Sim change, one commit (tree must stay green, so these land together):
   - `FiringMount::k_sidearm` and its rows and static_asserts;
   - `firingMount` mapping;
   - `firingMountForSlot(suit, …)` and every caller;
   - the pivot in `firingPoint`;
   - the re-stated clearance test and re-derived insets;
   - updated existing tests;
   - `k_kernel_identity_hash`.
   The commit message names the hash change.
5. `pose:human_arm`: `human_arm_pose.hpp` (`rightGripPoint`, `leftSteadyPoint`, `meleeHandPoint`, `humanArmPoses`), BUILD target.
6. `pose:body`: `posedBodyPartPoses`; `pose:weapon`: `meleeBladePose` from the hand (`:weapon → :human_arm`).
7. `render`: `addSuitBody`/`drawSuitBody` take aim and now and draw the posed body; `addFirstPersonArms` and its call in `renderer3d_impl.cpp`.
8. Scene scripts.
9. `scripts/dependency-graph.sh --check`; MAP.md lines for `:human_arm`, `:weapon_progress` (orchestrator writes docs on merge).

Parallelism:
- Not in parallel with `PLAN-trajectory-preview` (both edit `physics/weapon_pose.hpp`, `render/entity_effects.hpp`, `unbound/modelling/suit/suit_geometry.hpp`); run after it merges, or before it starts. If it has landed, leave `markerLaserOrigin` as it is.
- Disjoint from `PLAN-server-commands`.
- `PLAN-weapon-carrier-arms` starts after this plan merges.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`:human_arm` reads nothing from `:weapon`; progress functions split out first).
- [x] Simulation invariants in GUIDELINES.md hold (`firingPoint` stays a pure function of state and aim; no new state, no wire change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
