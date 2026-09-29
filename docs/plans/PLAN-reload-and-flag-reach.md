# PLAN-reload-and-flag-reach: placeholder pistol and shotgun reload animations, a longer flag reach-for

Status: ready
High pair: no
Backlog source: docs/backlog/fix-arms-part-deux.md:
> * flag grabbing animation is good, extend the "reaching for" range by an additional meter (pure visual, no extended grabbing reach)
> * add pistol reload animation (clip taken out, new clip pushed in, both with left hand) -- can be a simple placeholder (i.e., magazine can appear out of thin air and vanish into it)
> * add shotgun reload animation (tilt down both barrels, left arm moves there, tilt up both barrels) -- also placeholder, but something visual for the testers to enjoy as new.

and docs/backlog/side-fixes.md (folded in 2026-09-29, same function):
> * when grabbing the flag, always swing round the closer side to the back rather than moving the pole through the ego model

Concept sources: `csvs/unbound - weapons - public summary.csv` (pistol magazine, shotgun refire). Timings come from the weapon table: pistol `Magazine{12 rounds, 1 s reload}` (`unbound/common/weapon/magazine.hpp`), shotgun `cooldown = 900 ms` (`unbound/common/weapon/weapons.hpp`; the shotgun has no magazine, so its "reload" is the refire wait after every shot).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 4 of the draft. After PLAN-weapon-models (it uses the trigger box as the pistol's grip and the shotgun's two barrel parts) and PLAN-weapon-stow-and-equip (both edit `weapon_motion.hpp` and `human_arm_pose.hpp`).

## Goal

Two small, visible animations testers notice: the pistol's magazine comes out and a fresh one goes in with the left hand, and the shotgun breaks open after every shot while the left hand reloads at the breech. The utility arm also starts reaching for a flag a metre earlier, so the reach reads. All presentation only; no sim change.

## Scope

- In:
  1. `k_flag_reach_lead_mm` 1000 → 2000 (draft "+1 m"; the grab radius is unchanged).
  2. Pistol reload: a magazine box that slides out of the grip into the left hand, vanishes, reappears in the left hand and slides back in, over the magazine reload.
  3. Shotgun break: both barrel parts tilt down about a hinge at the rear of the envelope's bottom face and back up, over the refire wait; the left hand goes to the breech while it is open.
  4. Both play only for the current slot once its switch is complete, and are drawn in both backends (they are part poses and hand poses, which both backends already draw).
  5. The flag pull-in after a grab swings around the side of the body nearer the flag to the carry grip behind the back, instead of a straight line through the body.
- Out (do not add):
  - Reload animations for other weapons (the impaler keeps its fold-in, fold-out).
  - Any sim, timing or sound change.
  - First-person special handling (whatever the posed parts and arms show is what first person shows).

## Current state

- `src/unbound/pose/arm_pose.hpp`: `k_flag_reach_lead_mm = 1000 mm` (reach weight `clamp((k_flag_grab_radius_mm + lead - d) / lead, 0, 1)`).
- `src/unbound/pose/weapon_motion.hpp`: `weaponPartPoses(envelope, type, spin_rad, fold)` (+ the trigger part after PLAN-weapon-models), `weaponOpenFraction` (the impaler's reload fold, `k_fold_reload_fraction`), `crossbowSpinAngle` (reads `magazine_reload_remaining`, `cooldown_remaining`, clamps the cooldown fraction because a switch may leave it above `spec.cooldown`).
- `unbound/modelling/weapon/weapon_part.hpp` `WeaponPart{shape, offset, half_extents, spins, spin_axis_offset, roll, folds}`; after PLAN-weapon-models the shotgun is two barrel boxes at `right = ±envelope.right / 2` filling the length.
- `src/unbound/pose/human_arm_pose.hpp`: `HandHold{k_ready, k_grip, k_steady, k_laser, k_melee}`; the pistol's carrier (side arm) holds right `k_grip`, left `k_ready`.
- State: `slots.magazine_reload_remaining[slot]` (> 0 while a magazine refills), `slots.cooldown_remaining[slot]` (the refire wait), `slots.current`, `slotSwitchProgress`.
- The render backends draw every part of `weaponPartPoses` and the posed human arms; no backend change is needed for new part poses or hand targets.

## Design

### Progress

`reloadMotion(state, now)` (pose, new), for the current slot `s` when `slotSwitchProgress(state, now) >= 1`:
- pistol with `R = magazineReload(pistol) > 0` and `magazine_reload_remaining[s] > 0`: `{k_pistol_magazine, p = clamp(1 - remaining / R, 0, 1)}`;
- shotgun with `C = describe(shotgun).cooldown > 0` and `cooldown_remaining[s] > 0`: `{k_shotgun_break, p = clamp(1 - remaining / C, 0, 1)}` (clamped as in `crossbowSpinAngle`);
- otherwise `nullopt`. Keyed on the weapon type, not the carrier (a pistol on any carrier animates).

### Pistol magazine (placeholder)

Magazine box `k_pistol_magazine_half_extents = (10, 20, 30)` (right, forward, up; engineering: fits inside the trigger box `(15, 25, 40)`, which is the grip). Seated pose: the trigger box's centre and axes. Out pose: seated moved along the weapon's `-up` by `2 * 30 + 20 = 80 mm` (below the grip). Schedule over `p` (fifths):
- `[0, 0.2)`: the magazine slides from seated to out; the left hand moves from ready to the magazine's centre.
- `[0.2, 0.4)`: the hand (with the magazine) drops 150 mm further along world `-z`; at `p >= 0.4` the old magazine is gone.
- `[0.4, 0.6)`: a new magazine appears in the hand at that dropped point and rises back to the out pose.
- `[0.6, 0.8)`: it slides from out to seated.
- `[0.8, 1]`: the magazine is seated (drawn as part of the gun, i.e. not drawn separately); the hand returns to ready.
Positions between the named points are linear in `p` within each fifth. The magazine is drawn (in the weapon colour) exactly while `p < 0.8`. The left hand holds a new `HandHold::k_reload` at the magazine centre in `[0, 0.8)` and blends back to ready over `[0.8, 1]`.

### Shotgun break (placeholder)

`WeaponPart` gains `bool breaks = false`; the two shotgun barrel boxes set it. Hinge line: parallel to the weapon's `right`, through `(0, -z, -y)` (the rear edge of the envelope's bottom face; `(x, y, z)` the envelope half extents). `weaponPartPoses` gains a `break_rad` parameter: every `breaks` part is rotated about the hinge line by `-break_rad`, muzzles down (applied before spin and roll, which are zero for these parts). The trigger box (the grip) does not move. `k_shotgun_break_deg = 35` (engineering: visibly open, the muzzles below the grip line at any view pitch).
Schedule over `p`: `break = k_shotgun_break_deg * s(p)` with `s = p / 0.25` on `[0, 0.25)`, `1` on `[0.25, 0.75)`, `(1 - p) / 0.25` on `[0.75, 1]`. The left hand holds `k_reload` at the breech, the centre of the barrels' rear faces in their broken pose, for `p` in `[0.2, 0.8)`, and blends from and back to its normal hold over `[0, 0.2)` and `[0.8, 1]`.

The renderers pass `shotgunBreakRad(state, slot, now)` (0 except for the current shotgun slot during its break) to `weaponPartPoses`, next to the spin and fold arguments.

### Flag reach

`k_flag_reach_lead_mm = 2000 mm`. The arm starts reaching at 2 m beyond the grab radius and is fully reached at the grab radius. `flagTouches`, the grab radius and every sim rule are unchanged. Every test that reads the constant keeps reading it (relations, not literals).

### Flag pull-in around the side

Today `flagPullInGrip` moves the grip in a straight line from the grab point `G0` to the carry grip `G1` (behind the back). The pole hangs about 3 m below the grip, so it sweeps through the body. New path, with `h` the heading basis, `P` = `detail::bodyPoint`, `σ` = +1 when `dot(G0 - feet, h.right) >= 0` else -1 (the side nearer the flag; right on a tie), `R_c = describe(suit).radius + k_flag_pole_radius_mm + 100 mm` (the pole clears the capsule by 100 mm; engineering), `z_c` = `G1`'s height above the feet:
- `W1 = P(σ R_c, +R_c, z_c)` (beside the body, in front), used only when `G0` is in front of the body (`dot(G0 - feet, h.horizontal) > 0`);
- `W2 = P(σ R_c, -R_c, z_c)` (beside the body, behind);
- the grip follows the polyline `G0 → (W1) → W2 → G1` at constant speed along its length, over the unchanged `k_flag_pull_in_ns` (`s` = the arc-length fraction). Every point of the polyline between `W1` (or `G0`) and `G1` stays outside the capsule radius + pole radius horizontally, except the first leg's start, which is where the flag stood. Checked for every suit in the test.

`flagPullInGrip`'s Doxygen replaces "the flag travels straight" with this path; the start (`s = 0` → `G0`) and end (`s = 1` → `G1`) contracts stay.

### Public API sketch

```cpp
// src/unbound/pose/weapon_motion.hpp
/// \brief Which placeholder reload plays and how far it is.
enum class ReloadKind : std::uint8_t { k_pistol_magazine, k_shotgun_break };
struct ReloadMotion { ReloadKind kind; double progress; };

/// \brief The current slot's reload animation at `now`, when its switch is complete
///   (`slotSwitchProgress(state, now) >= 1`): a pistol with its magazine refilling
///   (`magazine_reload_remaining[current] > 0`) -> `{k_pistol_magazine, clamp(1 -
///   remaining / magazineReload(pistol), 0, 1)}`; a shotgun in its refire wait
///   (`cooldown_remaining[current] > 0`) -> `{k_shotgun_break, clamp(1 - remaining /
///   describe(shotgun).cooldown, 0, 1)}`; `nullopt` otherwise (any other weapon, no timer, a
///   switch in progress, an empty slot). Pure.
/// \pre `state.slots.current < k_inventory_slot_count`; `now >= *switched_at` when set.
[[nodiscard]] std::optional<ReloadMotion> reloadMotion(PlayerState const& state, TickPoint now);

/// \brief The shotgun's break angle in radians for `slot`: `k_shotgun_break_deg * s(p)` (plan
///   schedule: up over the first quarter, held, down over the last) when `slot` is current and
///   `reloadMotion` is `k_shotgun_break` with progress `p`; 0 otherwise. In [0, 35 deg].
[[nodiscard]] double shotgunBreakRad(PlayerState const& state, InventorySlot slot, TickPoint now);

/// \brief The loose pistol magazine to draw, in world space, while `reloadMotion` is
///   `k_pistol_magazine` with progress `p < 0.8`, per the plan's fifths schedule (seated -> out
///   -> dropped with the hand -> gone at 0.4 -> new at the hand -> out -> seated); `nullopt`
///   otherwise, including `0.8 <= p` (seated again, part of the gun). Half extents
///   `k_pistol_magazine_half_extents`, axes the held pistol's (`heldWeaponPose`).
/// \pre `aim.frame` unit.
[[nodiscard]] std::optional<WeaponBoxPose> pistolMagazinePose(PlayerState const& state,
                                                              WeaponAim const& aim, TickPoint now);

/// \brief (changed) ... `break_rad`: every `breaks` part rotated about its hinge line (parallel to
///   the envelope's `right`, through `(0, -z, -y)` of the envelope) by `-break_rad` (muzzle down)
///   before any spin or roll; non-`breaks` parts and the trigger never move with it.
[[nodiscard]] inline WeaponPartPoses weaponPartPoses(WeaponBoxPose const& envelope,
                                                     weapon::WeaponType type, double spin_rad,
                                                     double fold, double break_rad);
```

`src/unbound/pose/human_arm_pose.hpp`: `HandHold::k_reload`; `humanArmPoses` Doxygen gains "while `reloadMotion` is engaged, the left arm holds `k_reload` at the pistol magazine's centre (`pistolMagazinePose`) or the shotgun breech (the centre of the broken barrels' rear faces) per the plan's schedule, blending from and to its normal hold at the ends". `human_arm_pose.hpp` must not include `weapon_motion.hpp` (existing rule): `reloadMotion` goes in `weapon_progress.hpp` instead (with `slotSwitchProgress`), the magazine and breech points are computed in `human_arm_pose.hpp` from the held box and the modelling data, and `pistolMagazinePose` in `weapon_motion.hpp` reads the same helper.

`unbound/modelling/weapon/weapon_part.hpp`: `WeaponPart::breaks` (doc: "a break-action barrel: rotates about the hinge at the rear of the envelope's bottom face by `weaponPartPoses`' `break_rad`"). `unbound/modelling/weapon/weapon_geometry.hpp`: `k_pistol_magazine_half_extents`, `k_shotgun_break_deg`; the shotgun's barrel parts set `breaks`; a static_assert that the magazine fits inside `k_weapon_trigger_half_extents`.

Render: both backends pass `shotgunBreakRad` to `weaponPartPoses` and draw `pistolMagazinePose` as one box in the weapon colour (3D `addOrientedBox`, 2D the box's face) for every agent.

## Acceptance criteria

1. `k_flag_reach_lead_mm` is 2000 mm; the sim grab rule is untouched (no physics file in the diff).
2. `reloadMotion` per its Doxygen for every class of state.
3. At `p` = 0, 0.2, 0.4, 0.6, 0.8 the magazine is at the documented named point; it is absent at `p >= 0.8` and outside a pistol reload; the left hand is on it within the arm's reach (1e-6 mm) in `[0.2, 0.8)` on every suit at level aim.
4. The shotgun's barrels are open by exactly `k_shotgun_break_deg` over `[0.25, 0.75)`, closed at `p = 0` and `p = 1`; the trigger box never moves; the hinge points of the barrels do not move with the angle.
5. The left hand is at the breech in `[0.2, 0.8)` of a shotgun break, on every suit at level aim, within reach.
6. No animation during a switch or for a non-current slot.
7. `bazel test //...` green; no new dependency edge.
8. For every suit and grab positions all around the body (every 45° of bearing at the grab radius), the pull-in grip path from `W1` (or `W2`) on keeps a horizontal distance from the capsule axis of at least `radius + k_flag_pole_radius_mm`, turns on the side of the flag (right for a flag on the right, left for the left), starts at `G0` and ends at `G1`.

## Test contract

`reloadMotion`: classes: pistol current with reload running (progress relation to the remaining time, clamped), pistol with a full magazine (nullopt), shotgun current in its wait (progress, clamped when the remaining time exceeds the cooldown), shotgun ready (nullopt), any other weapon with a timer (nullopt), a switch in progress (nullopt), a non-current pistol reloading (nullopt).

`shotgunBreakRad`: the schedule at `p` in {0, 0.125, 0.25, 0.5, 0.75, 0.875, 1}; 0 for any other slot or weapon.

`weaponPartPoses` with `break_rad`: `breaks` parts rotate rigidly about the hinge line (their distance to the line is invariant, the hinge point is fixed); `break_rad = 0` equals today's result; the trigger and other parts are unchanged for any `break_rad`.

`pistolMagazinePose`: the named points at the fifth boundaries; presence rule; axes equal to the held pistol's.

`humanArmPoses`: `k_reload` windows and the hand-on-target relation (criteria 3 and 5) over the three suits; the right hand unchanged by a reload.

Flag reach: the existing reach-weight tests pass reading the constant.

`flagPullInGrip`: criterion 8's sweep (suits × 8 bearings); `s = 0` → `G0`, `s = 1` → `G1`; constant speed (equal time steps give equal path steps within 1e-6 relative); a flag straight ahead turns right (the tie rule); a flag behind skips `W1`.

Smoke: scene viewer, a pistol emptying its magazine (fire held until the reload starts), shots at reload fifths; a shotgun shot followed by shots at the break's quarters; a flag at 2.5 m from the grab radius. For the art critic.

Do not test: the magazine and break sizes or angle as literals beyond the documented constants' own contract, colours.

## Playtest steps

`./play`, local, 3D, third person side view; PLAN-dev-time-scale at 25 % (Keypad - 15 times) to see the motions.

1. **Pistol.** Light suit with a pistol: empty the magazine (hold fire), or press R with a partial magazine. Correct: the magazine drops out of the grip into the left hand, the hand goes down and comes back with a new one and pushes it in. Wrong: the magazine floats away from the hand, or the right hand lets go of the pistol.
2. **Shotgun.** Any suit with a shotgun, fire once. Correct: both barrels tip down at the back of the gun, the left hand goes to the open breech, the barrels close; then it can fire again. Wrong: the whole gun tips (including the grip), or the animation plays while switching.
3. **Flag reach.** Walk toward a standing flag. Correct: the utility arm starts reaching about 2 m before you can grab it (1 m earlier than before) and grabs as before. Wrong: the grab itself now happens from farther away.
4. **Flag swing.** Grab a flag passing it on your left, then one on your right, in third person at 25 %. Correct: the flag swings around your left (right) side to your back; the pole never passes through your body. Wrong: the pole cuts through the torso or head.

## Sequencing

1. Flag reach constant (independent, trivially green); then the pull-in path + tests.
2. `reloadMotion` in `weapon_progress.hpp`; tests.
3. Shotgun: `WeaponPart::breaks`, `k_shotgun_break_deg`, `weaponPartPoses(..., break_rad)` (every caller passes 0 first, then the renderers pass `shotgunBreakRad`), left-hand breech hold; tests.
4. Pistol: magazine constants, `pistolMagazinePose`, `HandHold::k_reload` for the magazine, drawing in both backends; tests.

## Out of scope / follow-ups

- Reload sounds.
- Reload animations for the remaining magazine weapons.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge; `human_arm_pose.hpp` still does not include `weapon_motion.hpp`.
- [x] Simulation invariants hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
