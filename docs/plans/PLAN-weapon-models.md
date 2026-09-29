# PLAN-weapon-models: class-sized weapon envelopes that fit their rounds, a trigger box for the fist, compact chainguns, held grenades and deployables drawn as themselves

Status: ready
High pair: yes (moves every held weapon's muzzle, so the sim's firing points and the kernel hash; re-derives three documented tuning rules; touches pose, modelling and both backends)
Backlog source: docs/backlog/fix-arms-part-deux.md, "weapon models":
> * the size of the weapons shall be somewhat normalized, i.e., the bounding boxes (without extensions (e.g., impaler arms)) should be _roughly_ the same AND must be bounded so the weapons fit and are not clipping.
> * each weapon must have a trigger point (somewhere where the natural arm could grip them and fire them) which could be modelled as an additional box that fits into the first of the suit
> * each weapon must physically fit the projectiles it shoots but should not be much larger. The chainguns could be more compact (medium chaingun seemed too large in the tests)
>   => this should help with a) the clipping and b) the viewmodel issues
> * held items shall be modelled like they appear later (so when throwing a grenade, it shall be "in hand", when placing a turret, it shall be "in hand" rather than a large box...)

Concept sources: `csvs/unbound - weapons - public summary.csv` (weapon classes side arm / small / medium / large / arm, read through `weapon::describe(t).category`; the projectile each weapon fires, `weapon::describe(t).projectile`). No CSV gives sizes; every size below is a developer decision (2026-09-29) or a stated rule.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 4 from the draft. Depends on PLAN-suit-pack-and-arms being merged (it re-derives the same constants on top of the new pack and arm). PLAN-weapon-stow-and-equip builds on the envelopes defined here.

## Goal

Weapons of one class look like siblings instead of a random pile of boxes: one length per class, a cross-section that is the class's or, where the round is bigger, just big enough for the round. Chainguns shrink to a tight ring of barrels. Every gun gets a small trigger box under its rear third, which the right fist closes around. That fixes the "hand under the gun" read, and it is the grip the equip animations of the next plan hand over at. Grenades and deployables in the utility arm's hand are drawn as the thing that will fly or stand, not as a generic box.

## Scope

- In:
  1. Weapon envelopes by class: one target per class (side arm, small, medium, large); each weapon's envelope is the class target, raised per axis to the weapon's bore floor; the length is the class length. The arm railgun keeps its envelope.
  2. Bore floors from the drawn round: every bore is at least the round's drawn radius + 5 mm wall (developer 2026-09-29).
  3. Part tables rebuilt by stated constructions inside the new envelopes: chaingun rings (compact), shotgun barrels, impaler spine and limbs; the drawn round radii move into `//unbound/modelling:weapon` so the rule can read them.
  4. A trigger box per gun below its grip box, drawn in both backends, and the right hand's grip moved onto it.
  5. Re-derivation of the muzzle insets, `idle_hang_back` and the pair segment lengths by their existing documented rules.
  6. Held placeables (protector, marker, ground mine) drawn in 3D with the same model as the placed deployable, in the held frame.
  7. A grenade or hover mine drawn in the utility arm's hand through the windup and the swing (3D).
- Out (do not add):
  - Stow positions, equip swings, the heavy rail, the wrist laser: PLAN-weapon-stow-and-equip.
  - Reload animations: PLAN-reload-and-flag-reach.
  - Any change to physics radii, projectile flight, damage or `weapon::describe` data.
  - Held items in the 2D slice view (the held placeable stays its box there; no held grenade in 2D). This is a follow-up.
  - New colours; the melee weapons (melee and shock lance keep their envelopes and get no trigger box).

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp`: `weaponBoxHalfExtents` (hand-set per weapon; e.g. pistol (25, 160, 35), chaingun M (155, 260, 155), disc S (90, 200, 22), mortar (100, 360, 100), railgun (60, 550, 60)); `weaponParts` (shotgun 2 boxes, chaingun blocks + spinning barrels of `k_chaingun_barrel_draw_radius = 30` with hand-placed ring offsets, railgun cylinder, impaler spine + folding half-limbs at `halfLimbs(half_span, forward, up)`); `k_weapon_part_max = 13`; `weaponFoldedHalfExtents`, `weaponGripHalfExtents` (impaler spine, else the envelope); `detail::weaponMuzzleInset` (hand-derived "smallest 10 mm step that keeps the held weapon out of its own body", `physics/weapon_pose.hpp` `firingWeaponPose` clearance contract); `weaponMuzzles`/`weaponMuzzleAnchor`. The `weaponBoxHalfExtents` doc promises per-family strict growth and "the pistol is longer and narrower than the shotgun".
- Drawn round sizes: `src/unbound/render/visuals.hpp` `k_chaingun_round_draw_radius_mm = 12` and `projectileHeadRenderRadiusMm` (every other kind its physics radius, `weapon::describe(kind).radius`: ball 150, grenade 70, mine 70, mortar shell 150, rail slug 40, bolt 40); `src/unbound/pose/weapon_parts.hpp` `discRenderRadiusMm` (disc S/M/L 100/130/160, shuriken S/M/L 90/115/140) and `k_disc_half_thickness_fraction = 0.12`.
- `src/unbound/physics/weapon_pose.hpp` `firingWeaponPose`/`muzzlePoint` read `weaponBoxHalfExtents` and `weaponMuzzleAnchor`: **the sim's spawn point moves with the envelope and the inset.** `src/unbound/physics/kernel_identity_test.cc` pins the kernel hash.
- `src/unbound/pose/weapon_motion.hpp` `weaponPartPoses` (returns `WeaponPartPoses` with `k_weapon_part_max` capacity), `weaponBoxPoses`, `idleWeaponPose`. `src/unbound/pose/human_arm_pose.hpp` `rightGripPoint(box)` (the centre of the rear third of the bottom face) and `humanArmPoses` (right wrist at `rightGripPoint(B_h)`, `B_h` the grip box lowered by one hand radius).
- Held items: `src/unbound/pose/arm_pose.hpp` `heldPlaceablePose` (a box of `deployableHalfExtents`, hung from the hand by its top-rear edge, pitched to the sight line); drawn by `render/entity_effects.cpp` `addHeldPlaceable` (one box, `deployableColor(1.0)`) and 2D `renderer.cpp` ~1312. The placed deployables are drawn inline in `render/renderer3d_impl.cpp` ~997-1110 (marker box + emitter sphere + barrel; mine disc + core plate or two hover discs; protector tower + dome + barrel). A thrown grenade in flight is a sphere of its head radius (`drawProjectiles`, renderer3d_impl.cpp ~1463); a hover mine the two-disc figure. Nothing is drawn in the hand before the release.
- `scripts/dependency_rules.txt` allows `render:entity_effects -> modelling`, `render:entity_effects -> render:visuals`, `render:entity_visual_tuning -> modelling`; not `render:visuals -> modelling`.
- ISSUES touched: "Held-weapon-poses leftovers" (c) (hands under the impaler), (d) (forearm into the box); "Modelling-firing-positions leftovers" (a) (first-person chaingun L blocks the view); "Weapon-muzzle-alignment leftovers" (a); "Utility-arm-rig leftovers" (c) (held protector covers 2/3 of the heavy's view). The art critic judges whether they close.

## Design

### Drawn round radii move to modelling

New header `unbound/modelling/weapon/round_size.hpp` (in `//unbound/modelling:weapon`):
- `k_bullet_draw_radius = 12 mm` (moved from `render/visuals.hpp` `k_chaingun_round_draw_radius_mm`, PLAN-tracer-visibility's value).
- `discDrawRadius(WeaponType)` (moved from `pose/weapon_parts.hpp` `discRenderRadiusMm`, same values, integer mm) and `k_disc_half_thickness_fraction` (moved).
- `drawnRoundRadius(WeaponType)`: the drawn radius of the round `type` fires (below).

`render/visuals.hpp` `projectileHeadRenderRadiusMm` reads `k_bullet_draw_radius`; `k_chaingun_round_draw_radius_mm` is deleted, and its users read the modelling constant. `pose/weapon_parts.hpp` loses `discRenderRadiusMm`/`k_disc_half_thickness_fraction`; `render:disc_pose` and the renderers include the modelling header. **New edge `render:visuals -> modelling`**, added to `scripts/dependency_rules.txt` under a `# PLAN-weapon-models` comment. modelling still depends on `common` only.

### Envelope rule

Class targets (half extents right, forward, up; mm; developer 2026-09-29 "per size class"; lengths are today's per-class median lengths, rounded to 10 mm; cross-sections an engineering choice):

| class | target (right, forward, up) |
|---|---|
| side arm | (40, 130, 45) |
| small | (80, 200, 80) |
| medium | (100, 250, 95) |
| large | (130, 300, 120) |

`weaponBoxHalfExtents(t)`, for every gun (category side arm, small, medium, large): `forward = target.forward`, `right = max(target.right, bore(t).right)`, `up = max(target.up, bore(t).up)`, with the impalers as the exception below. `k_railgun` stays (60, 550, 60). Melee, shock lance: unchanged. `k_none` and every other arm item: zero.

Bore floors `bore(t)` (`k_weapon_bore_wall = 5 mm`, `r = drawnRoundRadius(t)`):
- single round on the axis (pistol, thumper, ball launcher, grenade launchers, mortar, railgun): `(r + wall, r + wall)`.
- shotgun (two barrels side by side): `(2 * (r + wall), r + wall)`.
- disc and shuriken launchers (a flat slot): `(r + wall, r * 12 / 100 + wall)`, with `12/100` = `k_disc_half_thickness_fraction`.
- chainguns: the cluster construction below (`(cluster right, cluster up)`).
- impaler spine: `(r + wall, r + wall)`.

Resulting envelopes (for the reviewer; tests assert the rule): pistol and shotgun (40, 130, 45); thumper (75, 130, 75); ball launcher (155, 130, 155); chaingun S (80, 200, 80), M (100, 250, 95), L (155, 300, 120); disc S/M/L (105, 200, 80), (135, 250, 95), (165, 300, 120); shuriken S/M/L (95, 200, 80), (120, 250, 95), (145, 300, 120); grenade S/M/L the class targets; mortar (155, 300, 155).

Impalers: the spine (the grip box, `weaponGripHalfExtents`) follows the class rule: spine = `(max(target.right, bore.right), target.forward, max(target.up, bore.up))` = S (80, 200, 80), M (100, 250, 95), L (130, 300, 120). The limbs are the draft's "extensions": half-limb hinges at radius `spine.up + 10` (on the spine's surface) and forward `spine.forward * 3 / 5`, half spans unchanged (90/110/130), thickness unchanged. `weaponBoxHalfExtents` of an impaler stays "the envelope that bounds a limb at every roll" (`R = ceil(sqrt(e^2 + (r + t)^2))` per axis, `forward = spine.forward`), and the folding invariants (`foldedLimbsStayOnTheSpine`, `foldedRadius`) keep holding.

### Part constructions

- **Chaingun** (compact, draft): barrels of radius `k_chaingun_barrel_draw_radius` (30, unchanged: developer's visibility tune). `n` barrels per cluster (`chaingunBarrelCount`, 3/5/4) on a ring of radius `R_n` = the smallest integer mm with `2 R_n sin(pi / n) >= 2 * 30 + 5` (neighbouring barrels 5 mm apart): `R_3 = 38`, `R_5 = 56`, `R_4 = 46`. Cluster outer radius `R_n + 30` (68, 86, 76). S and M: one cluster on the axis, so the cluster floor is `(R_n + 30, R_n + 30)`. L: two clusters with axes at `right = ±(R_4 + 30 + 3)` (= ±79, 6 mm apart), so the floor is `(79 + 76, 76)` = (155, 76). Barrels: half length `forward * 3 / 5`, front ends at `+forward`, first barrel at the top of its ring (angle 0 = `+up`), the rest every `2 pi / n`, offsets rounded to whole mm. Rear block: a box from `-forward` to the barrels' rear end, half extents `(right, forward / 5, up)`, centred at `-forward * 4 / 5`. `detail::k_chaingun_l_ring_radius` becomes `R_4`.
- **Shotgun**: two barrel boxes at `right = ±envelope.right / 2`, half extents `(envelope.right / 2 - 2, forward, up - 5)`.
- **Railgun**: one cylinder filling the envelope (unchanged).
- **Disc, shuriken, grenade launchers, mortar, pistol, thumper, ball launcher**: no parts (one box = the envelope).
- Every existing static_assert on parts (inside the envelope, ring radius, folded limbs) stays and is re-satisfied.

### Trigger box

`k_weapon_trigger_half_extents = (15, 25, 40)` (right, forward, up). Engineering: the smallest hand sphere of any suit (light, `arm_radius * 6 / 5 = 60 mm`) contains the box, since `sqrt(15² + 25² + 40²) = 49.5 < 60`. A static_assert in `suit_geometry.hpp` states this: every suit's hand radius exceeds the box's half diagonal.

`weaponTriggerBox(t)`: for every gun and the railgun, a `k_box` `WeaponPart` with `half_extents = k_weapon_trigger_half_extents` at `offset = (0, -g.forward * 2 / 3, -(g.up + trigger.up))` with `g = weaponGripHalfExtents(t)`. That is directly below the grip box's bottom face, centred under its rear third, where `rightGripPoint` is today. `nullopt` for melee, shock lance, `k_none` and the zero-envelope arm items. It lies outside the envelope and is not part of `weaponParts`. The muzzle-inset clearance rule ignores it (it sits in the fist).

`weaponPartPoses` appends the trigger box (posed like a non-spinning, non-folding part) after `weaponParts`, so `count` is `weaponParts(t).size() + 1` (or 2 for a part-less gun) for a gun with a trigger; the capacity becomes `k_weapon_part_max + 1`. Both backends draw it through their existing part loops, in the weapon's colour.

Right hand: `rightGripPoint` is replaced by `triggerGripPoint(box, type)`, the trigger box's centre in world. `humanArmPoses` puts the right wrist (`k_grip`) exactly there (no longer one hand radius below the bottom face), for side arm, small and medium carriers; the left steady stays as today (on `B_h`).

### Re-derived constants (throwaway probes, results recorded in the Sources text)

- `weaponMuzzleInset`: per weapon, the smallest multiple of 10 mm satisfying its existing rule (held weapon out of its own body at level and upward aims on every suit and carrier allowed to hold it), with the new envelopes. Record the table in the function's Doxygen.
- `idle_hang_back` and the pair segment lengths: as in PLAN-suit-pack-and-arms, by their existing rules, recorded in `k_suit_geometries`' Sources.
- If a rule has no solution in its range, stop and report the weapon or suit and the failing clause.
- `k_kernel_identity_hash`: re-pin in the commit that changes the envelopes, naming "firing points moved by the class envelopes and re-derived insets".

### Held placeables and grenades (3D)

- The placed-deployable draw moves out of `renderer3d_impl.cpp` into `render/entity_effects` as `addDeployableModel(entity_renderer, deployable, frame, now_ns)`. `frame` is a `WeaponBoxPose` giving the model's centre and axes, where `up` is the deployable's own up (world up when placed). The placed call passes `{center, yaw forward, yaw right, world up, half_extents}`; the output for placed deployables is unchanged. Colours come from `render:visuals` (allowed edge) exactly as today.
- `addHeldPlaceable` calls `addDeployableModel` with `frame = heldPlaceablePose(...)` and a `DeployableState` from the new pure `heldDeployableState(state)` (pose): kind `armPlacedKind(state.arm.item)`, the arm weapon's payload, the holder's team, full hit points, not hovering, the turret aim equal to the frame's forward. The held pose's anchoring (top-rear edge at the hand) is unchanged.
- `heldThrowableCenter(state, aim, now)` (pose, arm_pose.hpp): engaged iff `state.arm.item == k_grenade`, `!armPlaces(item, state.arm.weapon)` and `armMotion(state).phase` is `k_windup` or `k_throw`; the value is the hand (`armPose(state, aim, now, {}).joint[3]`). New `addHeldThrowable` (entity_effects) draws the round `state.arm.weapon` throws at that centre exactly as `drawProjectiles` draws a live head of that weapon: a sphere of `projectileHeadRenderRadiusMm(kind)` in the projectile colour, or the two hover-mine discs for a hover chassis. The colour comes through a `color_for_weapon` pointer like `addWeaponBoxes`, and the hover-disc pose from `hoverMinePose(now_ns, 0)`. The renderer calls it for every agent where it calls `addArm`. On the release tick the in-hand draw ends and the live round begins at `throwOrigin`, where the hand is (existing contract, 1e-6 mm).

### Public API sketch

`unbound/modelling/weapon/round_size.hpp`:

```cpp
/// \brief The drawn radius of a live chaingun, pistol or shotgun round (`k_bullet_light`):
///   smaller than its physics radius so the tracer reads thin (PLAN-tracer-visibility).
inline constexpr MilliMeterI32 k_bullet_draw_radius = 12 * mm;

/// \brief A drawn disc's half thickness as a fraction of its drawn radius (12/100).
inline constexpr double k_disc_half_thickness_fraction = 0.12;

/// \brief The drawn radius of the disc or shuriken `weapon` launches: disc S/M/L 100/130/160,
///   shuriken S/M/L 90/115/140, 160 for any other weapon. Never above `k_disc`'s physics radius.
[[nodiscard]] constexpr MilliMeterI32 discDrawRadius(weapon::WeaponType weapon);

/// \brief The drawn radius of the round `type` fires, integer mm: `k_bullet_draw_radius` for a
///   `k_bullet_light` weapon; `discDrawRadius(type)` for a `k_disc` weapon; otherwise the
///   physics radius of `weapon::describe(type).projectile`, rounded up to whole mm; 0 for a
///   weapon without a projectile (`k_none`, melee, protector, marker).
[[nodiscard]] constexpr MilliMeterI32 drawnRoundRadius(weapon::WeaponType type);
```

`unbound/modelling/weapon/weapon_geometry.hpp`:

```cpp
/// \brief The wall every bore keeps around its drawn round.
inline constexpr MilliMeterI32 k_weapon_bore_wall = 5 * mm;

/// \brief The class target envelope (half extents) of `category`: side arm (40, 130, 45), small
///   (80, 200, 80), medium (100, 250, 95), large (130, 300, 120); zero for every other category.
///   Strictly increasing on every axis from side arm to large.
[[nodiscard]] constexpr FrameOffsetMm weaponClassTarget(weapon::WeaponCategoryType category);

/// \brief The smallest `(right, up)` half cross-section (`forward` is 0) that holds `type`'s drawn
///   round with `k_weapon_bore_wall` around it, by the constructions of this header: a single
///   axis bore `(r + wall, r + wall)`; the shotgun `(2 (r + wall), r + wall)`; a disc or shuriken
///   slot `(r + wall, r * 12 / 100 + wall)`; a chaingun its barrel clusters' outer bound
///   (`chaingunRingRadius(type) + k_chaingun_barrel_draw_radius`, the large chaingun's two
///   clusters side by side); an impaler its spine's bore. Zero for a weapon without a round.
[[nodiscard]] constexpr FrameOffsetMm weaponBoreHalfExtents(weapon::WeaponType type);

/// \brief The ring radius of `type`'s barrel cluster: the smallest integer mm `R` with
///   `2 R sin(pi / n) >= 2 * k_chaingun_barrel_draw_radius + 5 mm`, `n = chaingunBarrelCount(type)`;
///   0 for a non-chaingun.
[[nodiscard]] constexpr MilliMeterI32 chaingunRingRadius(weapon::WeaponType type);

/// \brief (replaced text) The weapon's box envelope ... For every weapon of category side arm,
///   small, medium or large except the impalers: `forward == weaponClassTarget(c).forward` and
///   per cross axis `max(weaponClassTarget(c), weaponBoreHalfExtents(t))`. Impalers: the envelope
///   bounding every half-limb at every roll around a spine of that rule (see `weaponParts`).
///   `k_railgun` (60, 550, 60). `k_melee`, `k_shock_lance` (15, 350, 50). Zero for `k_none` and
///   every other arm item. Within each s/m/l family every axis is non-decreasing with size and
///   `forward` strictly increasing; every weapon's cross-section holds its round
///   (`>= weaponBoreHalfExtents`).
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type);

/// \brief The trigger box every gun carries under its grip: half extents (right 15, forward 25,
///   up 40), small enough that the smallest suit's hand sphere contains it.
inline constexpr FrameOffsetMm k_weapon_trigger_half_extents{
    .right = 15 * mm, .forward = 25 * mm, .up = 40 * mm};

/// \brief The trigger box of `type` as a `k_box` part in the weapon frame: `half_extents =
///   k_weapon_trigger_half_extents`, `offset = (0, -g.forward * 2 / 3, -(g.up +
///   k_weapon_trigger_half_extents.up))` with `g = weaponGripHalfExtents(type)`. So its top face
///   touches the grip box's bottom face under the grip box's rear third, and it lies outside
///   `weaponBoxHalfExtents(type)` (below it). Engaged for every weapon of category side arm,
///   small, medium, large and for `k_railgun`; `nullopt` for every other type. Never spins or
///   folds.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(weapon::WeaponType type);
```

`weaponParts` Doxygen: the chaingun, shotgun and impaler constructions of Design replace the per-weapon numbers; every existing invariant sentence stays.

`src/unbound/pose/weapon_motion.hpp`:

```cpp
/// \brief ... (existing) ... Then, when `weaponTriggerBox(type)` is engaged, one more `k_box`
///   part: the trigger box posed like a non-spinning, non-folding part (its `offset` through the
///   envelope's axes, the envelope's basis, its own half extents). `count` is
///   `max(1, weaponParts(type).size()) + (trigger ? 1 : 0)`; the capacity is
///   `k_weapon_part_max + 1`.
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                                     weapon::WeaponType type, double spin_rad,
                                                     double fold);
```

`src/unbound/pose/human_arm_pose.hpp`:

```cpp
/// \brief The centre of `type`'s trigger box on `box` (a pose of `type`'s envelope, e.g.
///   `firingWeaponPose`): `box.center + box.right * o.x + box.up * o.y + box.forward * o.z` with
///   `o = weaponFrameVec(weaponTriggerBox(type)->offset)`.
/// \pre `weaponTriggerBox(type)` engaged; `box`'s axes unit and orthogonal.
[[nodiscard]] inline Vec3<Length> triggerGripPoint(WeaponBoxPose const& box,
                                                   weapon::WeaponType type);
```

`humanArmPoses` Doxygen: "`k_side_arm`/`k_small`/`k_medium` -> right `k_grip` at `triggerGripPoint(B, weapon)` with `B = firingWeaponPose(state, aim, current)`", with the rest as today. `rightGripPoint` is deleted.

`src/unbound/pose/arm_pose.hpp`:

```cpp
/// \brief The deployable a placing arm holds, as a `DeployableState` to draw: `kind =
///   armPlacedKind(state.arm.item)`, the payload of `state.arm.weapon` (ground mine), `team_id`
///   of `state`, `hitpoints == hitpoints_max` (the kind's own maximum), `mine_hovers == false`, id
///   0; every other field default. Engaged exactly when `heldPlaceablePose` is. Pure.
[[nodiscard]] std::optional<DeployableState> heldDeployableState(PlayerState const& state,
                                                                 WeaponAim const& aim,
                                                                 TickPoint now);

/// \brief Where the round being thrown sits in the hand: `armPose(state, aim, now, {}).joint[3]`
///   while `state.arm.item == ArmItem::k_grenade`, `!armPlaces(item, state.arm.weapon)` and
///   `armMotion(state).phase` is `k_windup` or `k_throw`; `nullopt` otherwise (idle, return,
///   placing, every other item). Pure.
/// \pre `aim.frame` unit.
[[nodiscard]] std::optional<Vec3<Length>> heldThrowableCenter(PlayerState const& state,
                                                              WeaponAim const& aim, TickPoint now);
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief One deployable's model (marker: box + emitter sphere + barrel along its aim; mine:
///   disc + payload core plate, or two hover discs when `mine_hovers`; protector: tower + dome +
///   barrel along its aim; box: one box), placed in `frame` (centre and axes; `frame.up` is the
///   model's up) at `now_ns` (blink and hover spin), coloured by hit points, team and payload as
///   the placed draw always was. The placed-deployable pass passes the deployable's own centre,
///   yaw axes and world up.
void addDeployableModel(unbound::render3d::EntityRenderer& entity_renderer,
                        unbound::DeployableState const& deployable,
                        unbound::WeaponBoxPose const& frame, std::int64_t now_ns);

/// \brief (replaced) The deployable held for placing: `addDeployableModel` of
///   `heldDeployableState(state, aim, now)` in `heldPlaceablePose(state, aim, now)`; nothing when
///   either is `nullopt`.
void addHeldPlaceable(/* unchanged parameters */);

/// \brief The round in the throwing hand: at `heldThrowableCenter(state, aim, now)`, the same
///   figure `drawProjectiles` draws for a live round of `state.arm.weapon` (a sphere of
///   `projectileHeadRenderRadiusMm` of its kind in `color_for_weapon(state.arm.weapon)`, or the
///   two hover-mine discs); nothing when `nullopt`.
void addHeldThrowable(unbound::render3d::EntityRenderer& entity_renderer,
                      unbound::PlayerState const& state, unbound::WeaponAim const& aim,
                      unbound::TickPoint now,
                      SDL_FColor (*color_for_weapon)(unbound::weapon::WeaponType));
```

## Acceptance criteria

1. For every gun, `weaponBoxHalfExtents` follows the envelope rule (length = class length, cross-section = max of class target and bore floor); the railgun and melee envelopes are unchanged.
2. For every weapon with a round, the bore floor holds its drawn round plus the wall (`weaponBoreHalfExtents >= drawnRoundRadius + wall` per construction), and the envelope holds the floor.
3. Chaingun S/M/L barrels lie on rings of `chaingunRingRadius`, neighbours at least 5 mm apart, the L clusters not overlapping; chaingun M's envelope is smaller on every axis than before the plan.
4. Every gun and the railgun have a trigger box as specified; it lies below the grip box and outside the envelope; every suit's hand sphere contains it (static_assert).
5. In `humanArmPoses`, for every suit, every side-arm, small and medium carrier and each weapon that carrier may hold, at pitches -45..+45° in 15° steps, the right wrist is at `triggerGripPoint` within 1e-6 mm whenever it is within the arm's reach, and within reach for every such case at level aim.
6. The muzzle insets, `idle_hang_back` and the pair lengths are re-derived by their rules (minimal, recorded); every existing pose clearance test passes without relaxing a bound; the firing pose clearance contract in `physics/weapon_pose.hpp` holds.
7. `drawnRoundRadius` and the moved constants live in `//unbound/modelling:weapon`; `render:visuals -> modelling` is the only new edge and is in the rules file; `scripts/dependency-graph.sh --check` passes.
8. The placed deployables draw exactly as before (same draw calls through `addDeployableModel`).
9. A placing arm in the windup draws the deployable's model (not a plain box) in 3D, for the protector, the marker and the ground mine on every suit.
10. A grenade or hover mine is drawn in the hand through the windup and swing of a throw, and disappears on the tick the live round appears.
11. `bazel test //...` green; the kernel hash re-pinned once, in the envelope commit, with the reason named.

## Test contract

`drawnRoundRadius`: per projectile family (bullet → `k_bullet_draw_radius`; disc and shuriken → `discDrawRadius`; ball, grenade, mine, mortar shell, rail slug, bolt → at least the physics radius and less than it + 1 mm); no-round types → 0. `discDrawRadius` never above `k_disc`'s physics radius.

`weaponClassTarget`: the four classes strictly increasing on every axis; zero for melee, arm, none.

`weaponBoreHalfExtents`: per construction class (single bore, shotgun, disc slot, chaingun, impaler), the relation to `drawnRoundRadius` and `k_weapon_bore_wall`; zero for no-round types.

`chaingunRingRadius`: minimal (the next lower integer violates the chord inequality) and satisfying it, for S, M, L; 0 otherwise.

`weaponBoxHalfExtents`: for every gun, the rule of criterion 1 (read the category from `weapon::describe`); same `forward` within a class (impalers: the spine's); per-family monotonicity; railgun and melee unchanged values (the documented contract); every part of `weaponParts` inside the envelope (existing test).

`weaponTriggerBox`: engaged exactly for guns and the railgun; its offset relation to `weaponGripHalfExtents`; it touches the grip box's bottom face and lies outside the envelope; its half diagonal is below every suit's hand radius.

`weaponPartPoses`: the trigger is the last part, `count` per the formula, posed through the envelope's axes (for a rotated envelope the trigger's centre equals `triggerGripPoint`); spin and fold never move it.

`triggerGripPoint`: equals the posed trigger centre; translation- and rotation-covariant with the box.

`humanArmPoses`: criterion 5 (the per-suit, per-carrier, per-pitch sweep), plus the existing left-hand steady tests.

`heldThrowableCenter`: classes item `k_grenade` with a thrown chassis × phases (idle → nullopt, windup → hand, throw → hand, return → nullopt); a ground-mine chassis (places) → nullopt; protector, marker, weapon, grapple, flag items → nullopt. On the release tick (`k_return` progress 0) nullopt, and the previous tick's centre is within 1e-6 mm of `throwOrigin` (existing hand-on-origin contract).

`heldDeployableState`: engaged iff `heldPlaceablePose` is; kind, payload, team, full hit points per class of arm item.

Smoke: scene viewer shots for the art critic: each suit holding each class (level, ±45°), a front close-up of each hand on its trigger, the chaingun S/M/L side by side at rest and held, first person with chaingun L, a protector and a marker in the windup, a grenade in the windup. `bazel test //...` runs the unit smoke.

Do not test: the literal envelope numbers in the Design's "resulting envelopes" line, the re-derived insets and lengths, colours, draw call counts.

## Playtest steps

`./play`, local, 3D. Loadout screen (N) to switch loadouts.

1. **Class look.** On a heavy, equip in turn a small, a medium and a large weapon of different families (e.g. chaingun S, disc M, mortar), third person from the side. Correct: weapons of one class have the same length; bigger class, bigger gun; the mortar and ball launcher are fat tubes that clearly hold their round. Wrong: a weapon visibly thinner than the round it fires (watch a disc leaving the disc launcher).
2. **Chainguns.** Medium, chaingun M; then a heavy with chaingun L in first person. Correct: a tight cluster of barrels, clearly smaller than before; chaingun L covers noticeably less of the first-person view. Over-corrected: barrels thinner than the tracers.
3. **Trigger.** Any suit with a pistol, then a small weapon, third person front and side at level aim. Correct: the right fist closes around a small block under the rear of the gun. Wrong: the fist floats below or beside the gun, or the block sits in the middle of the gun.
4. **Held deployables.** A heavy with the protector: hold F. Correct: a small turret (tower, dome, barrel) hangs from the hand in view, not a large grey cube. The same for the marker and ground mines (light or medium loadout with ground mines).
5. **Grenade in hand.** Any suit with grenades: hold F and release. Correct: the grenade is visible in the hand through the windup and swing and flies from exactly there. Wrong: a jump at the release, or a second grenade.
6. **Hitting what you aim at.** Fire every weapon of your loadout at a wall at 10 m. Correct: rounds leave from the drawn muzzle as before.

## Sequencing

Each step builds and passes `bazel test //...` on its own.

1. `round_size.hpp` with the moved constants; update `visuals`, `weapon_parts`, `disc_pose` and the renderers to read it; add the `render:visuals -> modelling` rule. No behaviour change.
2. `weaponTriggerBox`, `k_weapon_trigger_half_extents` + suit hand-radius static_assert; `weaponPartPoses` appends it (capacity + 1); `triggerGripPoint` replaces `rightGripPoint` in `humanArmPoses`; tests. The trigger is drawn under today's envelopes.
3. `k_weapon_bore_wall`, `weaponClassTarget`, `weaponBoreHalfExtents`, `chaingunRingRadius`, new `weaponBoxHalfExtents` and part constructions; re-derive the insets, `idle_hang_back` and the pair lengths; update the modelling and pose tests; re-pin the kernel hash. The sim change lands here.
4. `addDeployableModel` extracted (placed draw unchanged), `heldDeployableState`, the new `addHeldPlaceable`.
5. `heldThrowableCenter`, `addHeldThrowable`, the renderer call per agent.

Steps 4-5 are independent of 2-3 and can go in either order after 1. Not parallel with PLAN-suit-pack-and-arms (it must merge first) or PLAN-weapon-stow-and-equip.

## Out of scope / follow-ups

- Held items in the 2D slice view.
- A trigger box on the melee weapons.
- Per-suit weapon scaling (one model per weapon for every suit stays).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer class decision, draft wall rule, engineering rule stated).
- [x] One new edge, named (`render:visuals -> modelling`); modelling still reaches only `common`.
- [x] Simulation invariants hold: `stepWorld` unchanged; firing points move through modelling data (hash re-pin named).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
