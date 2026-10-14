# PLAN-hold-aim-fire: every gun held at every pitch, aimed along the view without covering more than 30 % of it, visible, and fired from where it is held

Status: draft (decisions of 2026-10-14 recorded below; open questions at the end; the API sketch and test contract are written when they are answered)
High pair: yes (sim change with a kernel re-pin across every mount, plus a search-backed hold table; the normal pair's two-round budget is too small for it)
Backlog source: docs/backlog/intervention.md, "general priorities and procedure", items 1-6, and "to stress the point: changing where the bullets spawn is natural part of this ... 1) hold gun, always 2) aim it in the best possible way (aligned with the view without blocking the view) 3) fire it (this is the result, not a precondition/constraint)".
Concept sources: `guidance/unbound - gunplay.csv` and `guidance/unbound - weapons - public summary.csv` (weapon sizes and slots; no row is changed); `guidance/unbound - loadout.csv` (carrier classes). Deviations touching these rows: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Plan 3 of 4 of the modelling intervention; runs after PLAN-review-cameras and PLAN-model-viewer (its review uses their free camera, F5 debug spectate and the model viewer). PLAN-core-tube-arms runs after it and takes its hand-over and grip points.

## Goal

The guns are drawn where the sim fires them from, but the sim's fire points are a fixed per-mount table plus a steep-aim standoff, and the hold is fitted to them afterwards: looking straight down or up the arm stays forward and the wrist breaks, the large chaingun fills almost half the first-person view, arm-slot guns are not visible at all, and grips leave the hand's reach. This plan inverts the order the developer set: first the gun is held (always, at every pitch), then it is aimed as well as the view allows (along the view, never covering more than 30 % of it), and the fire point is whatever the held gun's muzzle is. The kernel changes; that is expected.

## Scope

- In:
  - A hold model per suit and carrier class (sidearm, small, medium, large shoulder carrier, utility arm) that gives the gun's pose as a function of the aim pitch over the whole -89..+89 range, with the right hand (hand guns), the large carrier (L guns) or the utility arm (arm-slot guns) on its grip at every pitch.
  - Pitch-following arms: looking down the arm swings down with the gun, looking up it rotates up with it ("weapons like the chaingun would easily work if the weapon would not be held so far forward but just naturally rotated up with the arm").
  - One hand-gun hold per suit: sidearm, S and M guns fire from roughly the same position (the muzzle differs only by the gun's own length).
  - The utility-arm guns' fire point moved so the gun is visible in normal firing positions and gripped steadily; the utility arm's segment lengths may change.
  - The sim's `firingPoint`/`muzzlePoint` read the hold model, so rounds leave the drawn muzzle; kernel identity hash re-pinned; the steep standoff (`firingSteepStandoff`, `lookSteepStandoff`) and the fixed `firingOffset` table it replaces are removed where the hold model supersedes them.
  - A view-cover metric (ray grid) and tests that hold every suit x gun x pitch to the cover and visibility rules.
  - Weapon shapes and grip points may change where a rule needs it (e.g. a side bar on the chainguns for the left hand).
- Out (non-goals and follow-ups):
  - The stow, the hand-over and the carrier pairs (PLAN-core-tube-arms); this plan keeps today's switch motion working on the new hold points.
  - The left-hand steady beyond today's (nice to have; only if it falls out of the hold model for free).
  - The throw position and its animation (developer: out of this scope).
  - Melee swing, reload motions (PLAN-arm-actions is superseded; they keep today's behaviour on the new hold).
  - Balance: switch time stays 150 ms; damage, speeds and cooldowns unchanged.

## Decisions (developer, 2026-10-14)

- **L guns stay on the heavy's shoulder carrier** (chaingun L, disc L, shuriken L, impaler L/EX L, grenade launcher L, mortar). They follow the same hold, view and visibility rules from the left shoulder; they do not join the hand-gun fire position.
- **View rules are measured by a ray grid.** First person, the default FOV 90, 16:9, a 64x36 grid of view rays through pixel centres. Cover = share of rays whose first hit is the posed gun, either arm, either hand, the utility arm or the large carrier: at most 30 % for every suit x gun x pitch from -89 to +89 in 5-degree steps (and at ±89). Visible = at least 1 % of rays hit the gun itself for every pitch from -89 to +30, for hand guns, L guns and arm-slot guns; above +30 the gun may leave the view.
- **The switch stays 150 ms** (`slot_switch_duration`).
- **The kernel may change.** Fire origins follow the hold; `k_kernel_identity_hash` is re-pinned and the commit names the change. The snapshot format does not change (fire origins are derived, not serialized).

## Current state

- Sim fire origin: `spawnFiredProjectile` (`physics/projectile.cpp:1205`) -> `fireLaunchBasis` -> `muzzlePoint(author, aim, index)` (`physics/weapon_pose.hpp:615`) = `firingPoint(...)` (`:508`) plus the muzzle offset in the aim basis; `firingPoint` = `detail::mountPoint` (`:412`): pivot at the shoulder line plus `firingOffset(suit, mount)` (`unbound/modelling/suit/suit_geometry.hpp:1377`, rows in `k_suit_geometries` ~l.713/807/906) plus `lookSteepStandoff` (`physics/look_rig.hpp:396`) at steep aims. Mounts per carrier: `firingMount(carrierClass(...))` (`suit_geometry.hpp:1397`): sidearm `k_sidearm`, small/medium `k_hand`, large `k_left_shoulder`, arm `k_right_shoulder`. Aim frame: `weaponAim` (`weapon_pose.hpp:318`), blend 75-85 deg, cap 89 deg.
- Drawn gun: `firingWeaponPose`/`heldWeaponPose` (`weapon_pose.hpp:588/601`) share `firingPoint`, so muzzle and sim agree today; the gun rolls below -87 deg (issue 26-10-01-10).
- Hands: `animation/human_arm_pose.hpp` `settledHoldTargets` (`:830`), `settledHoldArms` (`:994`), `humanArmPoses` (`:1308`), two-bone `solvedArmPose` (`:359`); right hand releases above the gun's grip top (`unbound/modelling/suit/steady_pitch.hpp` `k_grip_pitch_tops`, 30-89 deg); left-hand steady intervals `k_steady_pitch_intervals`.
- Utility arm: `animation/arm_pose.hpp` `armPose`, `arm_ready_pose.hpp`, `rail_arm.hpp`; segments 200/200/400 mm (`suit_geometry.hpp:162-172`); arm gun at `firingOffset(suit, k_right_shoulder)`, unreached at most pitches (issue 26-10-12-00).
- Searches: `tools/arm_layout` (`layout_search`, `held_search_test`); `animation/arm_layout.hpp` judges mounts; `held_arm_model.hpp` asserts grip and no arm clip on the held set.
- First-person draw: `render/renderer3d_impl.cpp:1458-1500` (`addWeaponBoxes`, `addFirstPersonArms`, `addArmWeaponBox`, `addArm`, `addCarrierArms`). No cover metric exists; the view-ray checks in `weapon_pose.hpp` (~l.577) and `animation/look_pitch_view_test.cc` are the nearest proxies.
- Pinned origins: `physics/kernel_identity_test.cc:48` (`0x43d0248a44da0a3e`), `projectile_test.cc` `SpawnFiredProjectileTest`, `weapon_pose_test.cc`, `muzzle_alignment_smoke_test.cc`, `steep_aim_smoke_test.cc`.
- Issues this plan should close: high-26-09-28-01 (chaingun L fills first person), high-26-10-01-10 (gun roll below -87), low-26-09-28-13 (weapon arms cannot reach grips), low-26-10-06-02 (held arm in the view ray), low-26-10-12-00 (utility arm reach), low-26-09-16-11 (rounds leave below aim), low-26-10-03-04 (arm-slot pose art), low-26-09-28-12 (held box vs chest), low-26-10-12-04 (mount search ignores the view ray), low-26-10-12-07 (held grip release contracts), low-26-09-30-02 (gun covers a quarter of the screen); it touches high-26-09-03-22 (fire origin while moving: a netcode read-order question, not a hold question; stays open unless the coder finds it is the hold).

## Design (direction; detailed when the open questions are answered)

- **Hold table (data, `//unbound/modelling/suit`)**: per suit and carrier class, the gun's grip point and barrel axis in the look-posed body frame at keyed pitches (-89, -60, -30, 0, +30, +60, +89), interpolated in pitch (position linearly, axis by slerp). Keys are produced by a search (`tools/arm_layout --hold`) and checked in as rows, the pattern `k_suit_geometries` already follows; rows are static data, so the sim reads them deterministically.
- **Search objective**: for each key, minimise the angle between the barrel and the view ray through the crosshair, subject to: the grip reachable by its holder (hand: two-bone reach with `k_hold_reach_fraction`; carrier and utility arm: their chains), no clip with the body (`buildCoreBody`), cover <= 30 % and visibility >= 1 % (for keys <= +30) on the ray grid. The arm follows the pitch by construction because the grip moves with the key.
- **Sim**: `firingPoint` = the held gun's muzzle anchor from the hold table at the aim's pitch; `muzzlePoint` adds the per-barrel muzzle offset as today; rounds fly from the muzzle toward the aim target (`roundDirection`, unchanged). `firingOffset`'s non-throw mounts and the steep standoff are removed; `k_throw` keeps its eye-relative offset (the throw is out of scope).
- **View-cover metric (`//src/unbound/animation:view_cover`)**: pure; poses the first-person view (look rig head, FOV 90, 16:9), casts the 64x36 rays against the posed gun boxes, arm and hand capsules, the utility arm and the large carrier, returns cover and gun fractions. Used by the search and by the tests; no renderer involved.
- **Presentation**: `firingWeaponPose`, `settledHoldArms`, `armPose`/`railArmPose` read the same table so drawn, held and fired agree.

## Open questions

1. Visibility for L guns from the shoulder carrier: the decision says "hand guns, L guns and arm-slot guns" must show >= 1 % for -89..+30. The heavy's chaingun L today is at the left shoulder; holding it visible low-left at -89 may need the carrier to swing it under the arm. Keep the rule for L guns, or relax it to -60..+30?
2. Third person: the developer's rules are first-person rules. Is it acceptable that the third-person silhouette changes (gun lower at downward pitches, arm swung down) with no separate third-person rule?
3. One hand-gun hold per suit "roughly the same position": may S and M guns differ in their grip point along the barrel axis (so a longer M gun extends forward), with the muzzle the only thing that differs, or must the grip be identical?
4. The side arm: PLAN-sidearm-snap (parked) moves its rest to a forearm harness. Does the side arm follow this plan's hand hold when drawn (yes recommended), and is sidearm-snap re-planned on top afterwards?

## Ready checklist (planner)

- [ ] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [ ] Every number has a source.
- [ ] No new dependency edge violates MAP.md; no include cycle.
- [ ] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [ ] Acceptance criteria and test contract cover every "In" scope line.
- [ ] Open questions empty.
