# PLAN-weapon-readiness: a grey "not ready" overlay, 0.5 s arm deploys, stows decoupled from draws

Status: ready
High pair: yes (sim draw time and grapple spin-up; the switch contracts of five pose functions change)
Backlog source: `docs/backlog/playtesting-findings-10-01.md`, "spinup":
- "hud re-design: spinning up shall look as follows (apply also to arm priming a throw etc.) grayed out overlay over selected weapon, when fire is held (throw is charged), the overlay clears from left to right (inverse from the current charge overlay). chaingun now behaves like other weapons reload-wise (quickly back and forth of yellow bar, but that is accepted)"
- "spinup for rail/grapple/arm slot weapons: weapon deployment takes 0.5s (animation from idle to ready position) => decouple that from the stow away animation of the other weapon, that shall work as normal. => apply same for faster side-arm draw: stowing the actual weapon is played with normal speed, just the side-arm hand let's go of the weapon "immediately" and does the quick weapon setup."

Concept sources:
- `csvs/unbound - numbers - weapons.csv` rows "small chaingun ... spinup 0.25[s]", "medium chaingun ... spinup 0.5[s]", "large chaingun ... spinup 0.75[s]".
- `csvs/unbound - numbers - weapons.csv` row "... Weapon switching will be almost instantaneously ..." (the stow stays the suit's 150 ms).
- `unbound/game/arm.hpp` `k_arm_spinup_ns` (backlog "needs spinup of .5s") is the 0.5 s this plan reuses for the grapple.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-03, planning session):
- W1 The grey overlay shows only spin-ups and the 0.5 s deploys:
  - on the **current** chaingun's row until it is spun up (fully grey at rest);
  - on the arm row during the arm-slot weapon's 0.5 s deploy;
  - on the arm row while a throw, placement or grapple charges toward its spin-up.

  Ordinary hand-weapon draws (150 ms, 20 ms side arm) show nothing.
- W2 The grapple gets the 0.5 s arm spin-up (`k_arm_spinup_ns`): a tap fires once the charge reaches 0.5 s (stepArm's existing tap rule). Its launcher hangs at rest and swings to ready over the charge. It stays ready while the cord is attached, and swings back over the last 400 ms (`Grapple::retract`) of a miss line or ground retract. A cord the player cuts returns the launcher to the hang on the next frame (one-frame snap, accepted).
- W3 Stow and draw are decoupled. The outgoing gun always stows over the suit's `slot_switch_duration` (150 ms). The incoming slot draws over `slotSwitchDuration` (side arm 20 ms, arm slot 500 ms, else 150 ms).
  - For a switch **to the side-arm carrier**, no human hand holds the outgoing gun: its robotic pair carries it from the first frame.
  - For a switch **to the arm slot**, the human hand still hands the outgoing gun over as today, on the stow's timing.

## Goal

A weapon that is not ready yet should look not ready: a grey veil on its HUD row that wipes away left to right as it gets ready. This applies to the chaingun's spin-up, the arm's priming, and the new 0.5 s arm deploys. The railgun, arm-slot guns and the grapple become a commitment (0.5 s to deploy from the arm), like the grenade already is. Putting a gun away no longer runs at the speed of the next gun's draw: a 20 ms side-arm draw no longer flings the rifle onto the back in 20 ms, and a 500 ms arm deploy no longer drags the stow out to 500 ms. This serves the weapon CSV's "switching almost instantaneously" and TARGET item 5's presentation fidelity.

## Scope

- In:
  1. `slotSwitchDuration` for the arm slot (`carrierClass` `k_arm`) is `k_arm_slot_draw_duration` (500 ms). The fire gate follows, as for every switch.
  2. `armSpinupNs(k_grapple)` = `k_arm_spinup_ns`.
  3. `slotStowProgress(state, now)`; every pose rule for the just-left previous slot reads it. Rules for the current slot keep `slotSwitchProgress`.
  4. The side-arm rule of W3 in `humanArmPoses` and `carrierArmPoses`.
  5. The grapple launcher's hang, deploy and return (W2) in `armWeaponBoxPose` and `armPose`.
  6. HUD:
     - `weaponRowFill` loses its spin case.
     - New `weaponRowReadiness` and `armRowReadiness`.
     - The grey overlay drawn by `render:hud`.
     - The arm row's white charge overlay is replaced by the grey one. Cooldown overlays (railgun cook, grapple cycle) stay white.
  7. Docs, tests, kernel hash re-pin if it moves, PLAYTEST steps.
- Out (follow-ups):
  - A grey overlay on ordinary draws (W1).
  - A smooth launcher return after a cut (W2).
  - Sounds for deploys.
  - Changing the chaingun spin-up rule, the 150 ms suit duration or the 20 ms side-arm draw.
  - The 2D view's poses beyond what the shared functions give (2D poses at zero body motion already).

## Current state

- `unbound/game/loadout.hpp`:
  - `slotSwitchDuration(suit, weapons, slot)` (~208): the side-arm carrier gets `slot_switch_duration / k_sidearm_switch_divisor` rounded up to 10 ms (20 ms); every other carrier, the arm slot included, gets the suit's 150 ms.
  - `carrierClass(..., k_arm)` returns `k_arm` (~157).
- `unbound/game/arm.hpp`: `k_arm_spinup_ns` = 500 ms; `armSpinupNs(item)` returns it for grenade, protector, marker and flag, and 0 for `k_grapple` and `k_weapon` (~129-146).
- `src/unbound/physics/physics_world.hpp` `stepArm` (~667): the charge, tap and launch rule. A tap shorter than `spinup` launches when the charge reaches `spinup`.
- `src/unbound/animation/weapon_progress.hpp` `slotSwitchProgress(state, now)`: the destination's duration. Its `\detail` states that the previous slot's put-away runs on it too ("switching ... to the side arm puts the gun away within the side-arm draw (20 ms)").

  Readers of the switch progress for the **previous** slot:
  - `weapon_motion.hpp` `weaponBoxPoses` (~620-660: previous blend, `unequipSwingPose`, `largeDrawBow(K, 1 − t)`) and `weaponOpenFraction` (~365);
  - `handover_pose.hpp` `unequipSwingPose` (~277, takes `t`);
  - `arm_pose.hpp` `armWeaponBoxPose` (~331-376, the arm-slot box's `arm_previous` branch) and `armPose` (~395, the `k_weapon` grip while previous);
  - `carrier_arm_pose.hpp/.cpp` `carrierArmPoses` (~75-110, the unequip windows);
  - `human_arm_pose.hpp` `humanArmPoses` (~667-712, "The outgoing gun" rules and the release blend).

  `reloadMotion` and the current-slot rules read it for the **current** slot.
- `armWeaponBoxPose` for `k_grapple`: always the firing pose (the muzzle on `grappleMuzzlePoint`), every phase. `armPose` for `k_grapple`: two segments on that box.
- `src/unbound/physics/state.hpp` `AgentGrapple`: `target` (`k_none` = no cord), `remaining_ns` (miss line 1 s, ground retract 400 ms, 0 on attach, decays), `grappleCordVisible(s)`. `unbound/common/weapon/grapple.hpp` `Grapple::retract` = 400 ms.
- HUD (`src/unbound/render/hud.cpp` ~840-910, `render/hud_bar_values.{hpp,cpp}`):
  - `weaponRowFill`'s first case is the chaingun spin (yellow fill rising).
  - The arm row draws `drawProgressOverlay` (translucent white, left to right) for the grenade charge, the railgun cook and the grapple cycle.
  - `HudState::now` is the frame's `TickPoint`.
- ISSUES "Weapon-warmup leftovers" (b): "A full HUD weapon-row bar means both a cold chaingun at rest and one at full spin". This plan closes it: the spin moves to the grey overlay.
- STATUS "Weapon warm-up" (~780) and "Weapon stows and equips" (~441). PLAYTEST §GR.

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_arm_slot_draw_duration` | 500 ms | backlog "weapon deployment takes 0.5s" | `unbound/game/loadout.hpp` (a whole multiple of `k_slot_switch_granularity`, static_assert) |
| grapple spin-up | `k_arm_spinup_ns` (500 ms) | W2, backlog "spinup for rail/grapple" | `armSpinupNs` |
| stow duration | `describe(suit).slot_switch_duration` (150 ms) | W3, weapons CSV "switching almost instantaneously" | read, not a new constant |
| `k_not_ready_overlay_color` | RGBA (70, 70, 70, 170) | engineering: "grayed out", the row's text still readable through it | `render/hud_overlay_tuning.hpp` |

### Sim (scope items 1, 2)

- `slotSwitchDuration`: a new branch returns `k_arm_slot_draw_duration` when `carrierClass(suit, weapons, slot) == k_arm`. Through the existing switch gate (`AgentSlots::cooldown_remaining` raised to the remaining switch time), an arm-slot weapon cannot fire until 500 ms after the switch.
- `laserWanted`'s use of `slotSwitchDuration` is unaffected: it matters only for the large carrier.
- `armSpinupNs(k_grapple)` returns `k_arm_spinup_ns`. `stepArm` is unchanged, so a release before 0.5 s launches at 0.5 s.
- No new state, so the snapshot format is unchanged. If `kernel_identity_test` fails, re-pin it and name the reason (arm-slot draw, grapple spin-up) in the commit.

### Stow progress (scope items 3, 4)

`slotStowProgress(state, now)` is like `slotSwitchProgress`, but its duration is `describe(state.suit_type).slot_switch_duration` whatever the slots.

Every rule that poses the just-left previous slot reads `t_out = slotStowProgress`. That covers:
- its box (the blend from firing to idle, `unequipSwingPose`, `largeDrawBow(K, 1 − t_out)`);
- `weaponOpenFraction` for the previous slot;
- the arm-slot box and grip as previous;
- the carrier pair's unequip windows;
- the human hand's outgoing-gun hold and its release blend.

The window condition "`previous != current` and `t < 1`" becomes `t_out < 1`. Every rule for the current slot reads `t_in = slotSwitchProgress`, as today. When both durations are equal (every switch except one to the side arm or to the arm slot), `t_in == t_out` and every pose is bit-identical to today.

The side-arm rule (W3): when the current slot's carrier is `k_side_arm`, `humanArmPoses` applies none of the outgoing-gun rules. Both hands follow the incoming slot's rules (right `k_grip` blending in over `t_in`, left `k_ready` or `k_laser`). In `carrierArmPoses`, the member that takes the gun at `t_out = 1/2` holds it from `t_out = 0`: the front member on the unequip path, or the aft member when `returnsBesideOwnFlank`. Its target is its end of the outgoing box for every `t_out < 1`, and where out of reach the chain points straight toward it (the solver's existing behaviour). Every other incoming carrier keeps today's hand-over on `t_out` (W3, arm slot included).

### Grapple launcher (scope item 5)

The ready weight is `w = grappleReadyWeight(state)`:
- charging (`arm.charge_ns > 0`): `clamp(charge / armSpinupNs(k_grapple), 0, 1)`;
- else the cord is attached (`grapple.target != k_none`): 1;
- else the cord is still drawn (`grapple.remaining_ns > 0`): `clamp(remaining_ns / Grapple::retract, 0, 1)`;
- else 0.

The box is `blendWeaponPose(hanging, held, w)`, where `hanging = hangingWeaponPose(state, aim.frame, +1, launcher half extents, motion)` and `held` is today's firing pose. The arm's grip parameter follows the `k_weapon` rule with `w` in place of `t`: `g = −z + (g* + z)·w`.

The sim casts from `grappleMuzzlePoint`. The launcher is at `held` exactly when the cast happens: the launch is on a tick with charge ≥ spin-up, so `w = 1`.

### HUD (scope item 6)

`weaponRowReadiness(snap, slot)` and `armRowReadiness(snap, now)` return the readiness `r` in [0, 1], or nullopt for "no overlay". `render:hud` draws a filled rect in `k_not_ready_overlay_color` over the row's bar from `x0 + w·r` to `x1`, so the grey clears from left to right as `r` rises. It draws after the bar and pips and before the overcharge pulse.

On the arm row, the grey overlay replaces the white charge overlay. The white cooldown overlays stay.

`weaponRowFill` for a chaingun becomes the ordinary cooldown fill (the yellow bar flickers at its rate of fire, accepted by the developer).

### Dependency edges

None new. `render:hud_bar_values` does not read `animation`. It computes the arm-slot draw from `snap.slots.switched_at`, `now` and `k_arm_slot_draw_duration` (`game:loadout`, reached through `physics:types`), and `armSpinupNs` from `game:arm`. If either is not yet a direct dep of `:hud_bar_values`, add it as a direct dep (existing package edges `render -> game`). `animation:pose` (`arm_pose.hpp`) needs `//unbound/common:weapon` for `weapon::Grapple`; it already reads the grapple extension through `grapple_pose`. Add the direct dep if `unused_deps`/the include checker asks.

### Public API sketch

```cpp
// unbound/game/loadout.hpp
/// \brief How long a switch TO the arm slot takes (developer playtest 2026-10-01: "weapon
///   deployment takes 0.5s"): the utility arm swings the railgun or arm-slot gun from its hang to
///   the firing pose. A whole multiple of `k_slot_switch_granularity`.
inline constexpr NanosecondI64 k_arm_slot_draw_duration = 500'000'000 * ns;

/// \brief The time a switch TO `slot` takes. `carrierClass(suit, weapons, slot)` decides:
///   `k_side_arm` -> `suit::describe(suit).slot_switch_duration / k_sidearm_switch_divisor`
///   rounded up to a whole multiple of `k_slot_switch_granularity` (150 ms -> 20 ms); `k_arm`
///   (the occupied arm slot) -> `k_arm_slot_draw_duration`; every other class (small, medium,
///   large, melee, an empty slot) -> `suit::describe(suit).slot_switch_duration`.
/// \detail The slot switched away from plays no part (its put-away is presentation only,
///   animation/weapon_progress.hpp `slotStowProgress`). Always > 0. Pure, constexpr.
/// \pre `suit` is a valid suit::SuitType; `slot` < `k_inventory_slot_count`.
[[nodiscard]] constexpr NanosecondI64 slotSwitchDuration(suit::SuitType suit,
                                                         SlotWeapons const& weapons,
                                                         InventorySlot slot);

// unbound/game/arm.hpp
/// \brief Spin-up before the arm launches `item`: `k_arm_spinup_ns` (0.5 s) for a grenade, the
///   protector, the marker, the flag and the grapple (developer playtest 2026-10-01: the grapple
///   deploys over 0.5 s; a shorter tap launches when the charge reaches it, stepArm); 0 for
///   `k_weapon` (fires through the hand-weapon path; its deploy is the arm slot's draw,
///   `k_arm_slot_draw_duration`). Pure, constexpr.
[[nodiscard]] constexpr NanosecondI64 armSpinupNs(ArmItem item);

// src/unbound/animation/weapon_progress.hpp
/// \brief Fraction of the CURRENT slot's draw elapsed at `now`: 1 when `state.slots.switched_at`
///   is empty; otherwise `clamp((now - switched_at) / slotSwitchDuration(state.suit_type,
///   state.loadout.weapons, current), 0, 1)`. Monotonically non-decreasing in `now`; 0 at `now ==
///   switched_at`.
/// \detail It reaches 1 on exactly the first tick the switch gate admits a fire of the new slot.
///   Only rules that pose the current slot read it; the just-left previous slot's put-away runs
///   on `slotStowProgress`.
/// \pre `now >= *state.slots.switched_at` when set.
[[nodiscard]] double slotSwitchProgress(PlayerState const& state, TickPoint now);

/// \brief Fraction of the just-left PREVIOUS slot's put-away elapsed at `now`: 1 when
///   `state.slots.switched_at` is empty; otherwise `clamp((now - switched_at) /
///   suit::describe(state.suit_type).slot_switch_duration, 0, 1)`, whatever the two slots
///   (developer playtest 2026-10-01: "stowing the actual weapon is played with normal speed").
/// \detail Equals `slotSwitchProgress` whenever `slotSwitchDuration` of the current slot is the
///   suit's duration; ahead of it for a switch to the arm slot (500 ms draw), behind it for a
///   switch to the side-arm carrier (20 ms draw). Monotonically non-decreasing. Pure.
/// \pre `now >= *state.slots.switched_at` when set.
[[nodiscard]] double slotStowProgress(PlayerState const& state, TickPoint now);

// src/unbound/animation/arm_pose.hpp
/// \brief How far the grapple launcher is swung from its hang to the ready pose, in [0, 1]:
///   charging (`arm.charge_ns > 0`) -> `clamp(arm.charge_ns / armSpinupNs(k_grapple), 0, 1)`;
///   else a cord attached (`grapple.target != k_none`) -> 1; else a cord still drawn
///   (`grapple.remaining_ns > 0`) -> `clamp(remaining_ns / Grapple::retract, 0, 1)`; else 0.
/// \detail So the launcher is ready from the tick the charge reaches the spin-up (the only ticks
///   a cast can happen on) for as long as the cord holds, swings back over the last
///   `Grapple::retract` of a miss line or ground retract, and is back in the hang the frame after
///   a cord ends without a drawn remainder (a cut). Read only for `arm.item == k_grapple`. Pure.
[[nodiscard]] double grappleReadyWeight(PlayerState const& state);

// armWeaponBoxPose's \detail, the k_grapple sentence becomes:
///   `k_grapple`: `blendWeaponPose(hanging, held, grappleReadyWeight(state))` with `hanging =
///   hangingWeaponPose(state, aim.frame, +1, L, motion)`, `L = weaponFrameVec(
///   k_grapple_launcher_half_extents)`, and `held` the firing pose: an `L` box, `forward =
///   roundDirection(grappleMuzzlePoint(state, aim.frame), aim)`, `right`/`up` from
///   `detail::aimBasis(forward, detail::headingBasis(aim.frame).horizontal)`, its muzzle end on
///   `grappleMuzzlePoint(state, aim.frame)` (so at weight 1 exactly today's pose).
// and the k_weapon sentences read `t = slotSwitchProgress(state, now)` for the arm slot as
// current and `t_out = slotStowProgress(state, now)` for the arm slot as the just-left previous
// slot (`previous == k_arm`, `previous != current`, `t_out < 1`).
// armPose's \detail: the k_grapple grip is `g = -z + (g* + z) * grappleReadyWeight(state)` with
// `z = B.half_extents.z` and `g* = firingGripParameter(state, aim.frame, +1, held)`; the k_weapon
// grip as previous reads `t_out`.

// src/unbound/animation/weapon_motion.hpp -- weaponBoxPoses / weaponOpenFraction \detail:
// every sentence about the just-left previous slot reads `t_out = slotStowProgress(state, now)`
// (window: `previous != current`, occupied, `t_out < 1`); every sentence about the current slot
// reads `t = slotSwitchProgress(state, now)`. unequipSwingPose is called with `t_out`.

// src/unbound/animation/carrier_arm_pose.hpp -- carrierArmPoses \detail, additions:
//   Equip windows read `t = slotSwitchProgress`, unequip windows `t_out = slotStowProgress`.
//   Side-arm draw (W3): when `carrierClass(current) == k_side_arm` and the previous slot is
//   pair-carried with `t_out < 1`, the member that takes the outgoing gun at `t_out = 1/2` under
//   the rules above (the front member on the unequip path; the aft member when
//   `returnsBesideOwnFlank(state, previous)`) targets its end of `boxes[previous]` for every
//   `t_out < 1` (from 0), reaching straight toward it where out of reach; the other member as
//   the rules above say.

// src/unbound/animation/human_arm_pose.hpp -- humanArmPoses \detail, additions:
//   The incoming slot's switch blends read `t = slotSwitchProgress`; "The outgoing gun" rules
//   (who holds it until 1/2, `k_outgoing_hand_pass`, the release blend toward the incoming target
//   with arrivals 1/2, 3/4, 1) read `t_out = slotStowProgress`, and apply only while `t_out < 1`.
//   When the current slot's carrier is `k_side_arm`, none of the outgoing-gun rules apply: no
//   human hand holds the outgoing gun at any `t_out` (its pair does, carrierArmPoses).

// src/unbound/render/hud_bar_values.hpp
/// \brief The weapon row's fill for `slot`: for a magazine weapon (`hasMagazine`) `1 -
///   magazine_reload_remaining[slot] / magazine_reload` while a reload runs, else 1; for every
///   other weapon (the chainguns included) `1 - slot_cooldown_remaining[slot] / fire_cooldown`
///   (1 at a cooldown of 0). Clamped to [0, 1]. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] float weaponRowFill(PlayerState const& snap, std::uint8_t slot);

/// \brief How ready the weapon in `slot` is to fire, for the grey overlay that covers the right
///   `1 - r` of its row; nullopt draws no overlay.
/// \detail `r = spin_ns / weaponSpinup(w)` (clamped to [0, 1]) when `slot ==
///   snap.slots.current`, its weapon `w` has `weaponSpinup(w) > 0` (the chainguns) and `spin_ns <
///   weaponSpinup(w)` -- so 0 (fully grey) for a current chaingun at rest. nullopt for every
///   other case: a spun-up chaingun, a chaingun that is not current, every weapon without a
///   spin-up, and every draw (developer W1: ordinary draws show nothing). Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] std::optional<float> weaponRowReadiness(PlayerState const& snap, std::uint8_t slot);

/// \brief How ready the arm is, for the grey overlay on the arm row; nullopt draws none.
/// \detail In order:
///   - `arm.item == k_weapon`, the arm slot current and its draw running (`switched_at` set and
///     `now - switched_at < k_arm_slot_draw_duration`): `(now - switched_at) /
///     k_arm_slot_draw_duration`;
///   - any other item charging (`arm.charge_ns > 0`) with `armSpinupNs(arm.item) > 0` and
///     `charge_ns < armSpinupNs(arm.item)`: `charge_ns / armSpinupNs(arm.item)`;
///   - otherwise nullopt (idle, charged past the spin-up, `k_weapon` drawn or not current).
///   Every value clamped to [0, 1]. Pure.
/// \pre `now >= *snap.slots.switched_at` when set.
[[nodiscard]] std::optional<float> armRowReadiness(PlayerState const& snap, TickPoint now);
```

`render/hud.cpp`: a file-local `drawNotReadyOverlay(draw_list, bar_origin, bar_end, readiness)` draws `[bar_origin.x + width·r, bar_end.x] × [bar_origin.y, bar_end.y]` in `k_not_ready_overlay_color`. It is called for every weapon row with `weaponRowReadiness` and for the arm row with `armRowReadiness(snap, hud_state.now)`. The arm row's `else if (snap.arm.charge_ns > 0)` white overlay branch is deleted.

## Acceptance criteria

1. `slotSwitchDuration` returns `k_arm_slot_draw_duration` for the occupied arm slot on every suit, and is unchanged for every other carrier.
2. In `step()`, an arm-slot railgun (and an arm-slot pistol) cannot fire before `switched_at + k_arm_slot_draw_duration`, and can on that tick.
3. A grapple tap (one held tick) launches on the tick the charge reaches `k_arm_spinup_ns`; a hold past it launches on release; a release before it launches at it.
4. `slotStowProgress` meets its Doxygen.
5. Every pose function in "Current state" meets its updated Doxygen. For every switch whose incoming draw equals the suit's duration, every pose is bit-identical to before (the existing pose tests pass unchanged).
6. For a switch to the side-arm carrier on every suit:
   - the right hand is on the side arm's grip from `t_in = 1` (20 ms) on;
   - no human hand holds the outgoing gun at any `t_out`;
   - the outgoing gun's box reaches its stow exactly at `t_out = 1` (150 ms);
   - the holding pair member targets the gun from `t_out = 0`.
7. For a switch from a hand gun to the arm slot:
   - the outgoing gun stows over 150 ms with today's hand-over on `t_out`;
   - the arm box blends from hang to held over 500 ms;
   - the box is at the firing pose exactly on the first tick the gate admits a fire.
8. The grapple launcher:
   - is at its hang (weight 0) when idle with no cord;
   - at the firing pose (weight 1) from the tick the charge reaches the spin-up and while attached;
   - blends back over the last `Grapple::retract` of a drawn remainder.
9. `weaponRowFill` of a chaingun is its cooldown fill (no spin case). `weaponRowReadiness` and `armRowReadiness` meet their Doxygen.
10. HUD:
    - a current chaingun at rest draws a fully grey row, and the grey clears from the left as it spins up;
    - the arm row is grey and clears over a grenade charge and over the 0.5 s arm-slot deploy;
    - an ordinary weapon switch draws no grey overlay.
11. `bazel test //...` is green; the kernel hash is unchanged or re-pinned with the reason.

## Test contract

- `slotSwitchDuration`: classes side arm / arm slot / small / medium / large / melee / empty slot, for each suit. Relations:
  - arm slot = `k_arm_slot_draw_duration`;
  - side arm = suit duration / divisor rounded up;
  - others = suit duration.
- `armSpinupNs`: grapple = `k_arm_spinup_ns`; `k_weapon` = 0; the rest unchanged.
- `step()`:
  - criteria 2 and 3, through public `step()` with `AgentInput` (deciding path);
  - for 2, also the in-time authored `k_fire`: gated like any switch.
- `slotStowProgress`:
  - empty `switched_at` → 1;
  - 0 at `switched_at`;
  - 1/2 at half the suit duration for a side-arm, an arm-slot and a small-carrier destination (the destination plays no part);
  - monotonic.
- `weaponBoxPoses`, `unequipSwingPose` callers, `weaponOpenFraction`, `armWeaponBoxPose`, `armPose`, `carrierArmPoses`, `humanArmPoses`:
  - equal-duration switches: the previous slot's pose at `now` equals today's (existing tests unchanged);
  - side-arm switch: criterion 6 at `t_out` in {0, 0.1, 0.25, 0.5, 0.75, 1} for every suit with a small and a medium outgoing gun (the light suit has no medium: small only);
  - arm-slot switch: criterion 7.
- `grappleReadyWeight`:
  - classes: idle no cord → 0;
  - charging at 0, half, full spin-up → 0, 1/2, 1 (clamped above);
  - attached → 1;
  - remainder `remaining_ns` ≥ retract → 1, half retract → 1/2, 0 → 0.

  `armWeaponBoxPose` grapple at weights 0 and 1 equals hang and firing pose (1e-9 mm).
- `weaponRowFill`: a chaingun mid-cooldown → the cooldown fraction; mid-spin with cooldown 0 → 1.
- `weaponRowReadiness`:
  - current chaingun at rest → 0;
  - mid-spin → the spin fraction;
  - spun up → nullopt;
  - not current → nullopt;
  - a non-spin-up weapon → nullopt;
  - mid-draw of a non-chaingun → nullopt.
- `armRowReadiness`:
  - railgun arm slot current mid-draw → the draw fraction;
  - after the draw → nullopt;
  - arm slot not current → nullopt;
  - grenade charge half → 1/2; charged past the spin-up → nullopt;
  - grapple charge half → 1/2;
  - idle → nullopt.
- Must not be tested:
  - the overlay colour;
  - the 500 ms / 150 ms / 20 ms literals (use `k_arm_slot_draw_duration`, `slot_switch_duration`, `slotSwitchDuration`);
  - exact joint positions beyond the stated relations.
- Smoke: three new scene scripts in `tools/scene_viewer/scenes/`, in the style of `hands_d_mortar_laser.sh` (they run the built binary; the orchestrator shoots them for the art critic). Slot indices are `InventorySlot` (melee 0, positions 1-4, arm 5); in these loadouts the pistol in position 1 is on the side-arm carrier and chaingun S in position 2 on the small one. All three invocations parse and run headless today (checked 2026-10-03). Use `scene_trace --out /dev/null ... --verify-determinism` on each as the headless check.
  - `readiness_a_sidearm_draw.sh`: `--suit medium --weapons melee,pistol,chaingun_s,disc_launcher_m,none,none --camera side --size 1280x720 --do "switch:2@0,switch:1@300" --at 300,305,320,350,400,450`.
  - `readiness_b_arm_deploy.sh`: `--suit medium --weapons melee,pistol,chaingun_s,disc_launcher_m,none,railgun --arm-item weapon --camera side --size 1280x720 --hud default --do "switch:2@0,switch:5@300" --at 300,450,550,800`.
  - `readiness_c_grapple.sh`: `--suit light --arm-item grapple --camera side --size 1280x720 --hud default --do "throw_hold:600@300" --at 300,550,800,1200`.

## Playtest steps

- `./play --host`, testbed.
- Heavy with chaingun L current, standing.
  - Correct: its row is fully grey; holding fire clears the grey from left to right over 0.75 s; releasing brings it back from the right; the yellow bar flickers while firing (accepted).
  - Wrong: the grey on a holstered chaingun's row.
- Light with a railgun in the arm slot: switch to it.
  - Correct: the arm row greys and clears over 0.5 s; the utility arm swings the railgun out over the same 0.5 s while the hand gun is on the back after ~0.15 s; the first shot only once the grey is gone.
  - Wrong: the hand gun lingering for 0.5 s.
- Any suit with a small or medium gun drawn: switch to the side arm.
  - Correct: the side arm is in the hand at once; the gun is carried to the back by the robotic arms over ~0.15 s with no hand on it, and no frame shows it hovering without a holder at normal speed.
  - Wrong: the gun snapping onto the back in 20 ms.
- Grapple:
  - Correct: tap the arm key and the launcher swings up and fires after 0.5 s; while attached it stays up; after a miss it sinks back over the last 0.4 s of the line; cutting an attached cord drops it to the hang at once (accepted).
  - Wrong: firing before 0.5 s.
- Grenade charge: the arm row greys and clears over 0.5 s (the white charge bar is gone).

## Sequencing

1. `game/loadout.hpp` `k_arm_slot_draw_duration` and the `slotSwitchDuration` branch; `game/arm.hpp` grapple spin-up; their tests; the step() tests (criteria 2, 3); the kernel re-pin if needed. Sim-complete and green.
2. `weapon_progress.hpp` `slotStowProgress` and its test. Additive.
3. Switch the previous-slot readers to `t_out`: `weapon_motion.hpp`, `handover_pose.hpp` call sites, `arm_pose.hpp` (`k_weapon` previous), `carrier_arm_pose`, `human_arm_pose`. Equal-duration tests must pass unchanged.
4. The side-arm rule in `humanArmPoses` and `carrierArmPoses`, with its tests (criterion 6).
5. `grappleReadyWeight`, the grapple branch of `armWeaponBoxPose` and `armPose`, and their tests.
6. HUD: `weaponRowFill`, `weaponRowReadiness`, `armRowReadiness`, the overlay in `hud.cpp`, the tuning colour, and the tests.
7. The three scene scripts; docs (MAP `animation`/`render` lines, by the orchestrator).

Each step builds green.

Parallel safety:
- This plan touches `game/` and the kernel hash, so it does not run in parallel with PLAN-landing-and-dash-balance or PLAN-ski-lock-lean-and-laser-range.
- It also edits `render/hud.cpp`, as PLAN-spawn-loop-and-death-camera does (a different function). They may run in parallel, but the second to merge rebases.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
