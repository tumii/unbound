# PLAN-RUNWAY-sidearms: the pieces of the side-arm work

Status: runway (not implementable; no coder reads this as a task)
Backlog source: docs/backlog/sidearm-improvements.md
Design rows: guidance/unbound - numbers - weapons.csv (pistol, heavy pistol), guidance/unbound - weapons - public summary.csv (side arms), guidance/unbound - armors - public summary.csv (side arm)
Owner: planner + developer.

This file cuts the draft into plan-sized pieces, records the decisions taken with the developer, and lists what each detailed plan still has to settle or probe.
Each piece becomes its own `PLAN-<slug>.md` in the template's shape; this file is trimmed as pieces land.
Sizes and pairs are estimates from reading the code, not measurements.

## How to use this file

- **Planner after a reset:** read this file whole, then the "Handover" section at the bottom; it names the next action. Do not re-ask a numbered decision.
- **Orchestrator:** "Order and hand-offs" says which plan may start when and when to wake the planner. A plan is implementable only when its own `PLAN-*.md` says `Status: ready`; this runway never is.

## Decisions taken with the developer (2026-11-27)

1. **Names.** `k_pistol` / token `"pistol"` / display "Pistol" stays and becomes the light pistol (the CSV's "light pistol"). The heavy pistol is new: `k_revolver` / `"revolver"` / "Revolver". The names differ from the CSV only in name, the design is kept, so no `guidance/deviation-*.md` is needed (developer).
2. **Numbers: both pistols keep today's sustained DPS.** Rule `sustained = m * d / ((m - 1) * c + r)` (m rounds, d damage per round, c cooldown, r reload; the reload starts on the last round, `stepMagazine`), d = contact damage + row yield (`game/direct_hit.hpp`), contact about 2 for a light bullet.

   | | yield | d | cooldown | auto | rounds | reload | sustained | burst |
   |---|---|---|---|---|---|---|---|---|
   | today's pistol | 53 | ~55 | 100 ms | no | 12 | 1.0 s | ~314 | 550 |
   | pistol (light) | 31 (the chaingun rows') | ~33 | 66.7 ms (chaingun S's) | yes | 16 | 0.7 s | ~311 | 495 |
   | revolver | 64 | ~66 | 150 ms | no | 6 | 0.5 s | ~317 | 440 |

   SA-1 recomputes `d` with the production `contactHitpoints` and states the acceptance as "within 3 % of today's pistol's sustained DPS", not as the literals.
3. **Light pistol size.** 200 mm long (today every side arm is 230 mm), barrel a round 40 mm section; the trigger box (the grip) unchanged. The envelope is sim-visible (muzzle anchor), so it is in a sim plan (SA-2), the round drawn barrel in the model plan (SA-5).
4. **Heavy bullet.** A new projectile body `k_bullet_heavy`: same speed, radius, mass and drag as `k_bullet_light`, colour a darker shade of the light bullet's `{255, 230, 51}`. More punch comes from the revolver row's yield only.
5. **Default loadouts unchanged.** Every default slot keeps `"pistol"` (now the light automatic pistol); the revolver is reached through the loadout screen.
6. **Revolver drum: classic and bulging.** The drum holds six full-size drawn rounds (`k_bullet_draw_radius` 12 mm), about 82 mm across, wider than the 48 mm square body. The revolver's envelope grows with it, so its grip, trigger box and muzzle move: sim-visible, settled in SA-2. The body stays square with a square hole the drum sits in; on a reload the drum is ejected to the right and the left hand puts a new one in.
7. **Side-arm draw 50 ms.** `k_sidearm_switch_divisor` (`game/loadout.hpp`) 10 -> 3: 150 ms / 3 = 50 ms on every suit (today 20 ms). Five ticks, still near instant in play; the draw animation is mainly for slow-motion replay. The put-away (150 ms, presentation) carries the visible work. Sim change (switch gate), in SA-1.
8. **One arm pose for every side arm** (draft: "same arm pose applies to all side-arms"): the hold rows are per class already (`k_hold_curves[suit][k_side_arm]`); SA-3 and SA-4 keep it that way.

Decided by the planner from the guidance and the code (the developer may overrule):

9. **The supporting left hand yields.** The laser (guidance: "targeting laser ... available at any time, even when holding any weapon"), the reload and every other left-hand rule take precedence over the support. The support is a pose only; it is not part of `leftHandBusy` (`kinematics/left_hand.hpp`), so it never stops the laser.
10. **The revolver's drum swap occupies the left hand** like the pistol's magazine change: `leftHandReloading` covers the revolver (a sim-read rule: `leftHandBusy` stops the laser). Until SA-7 the revolver's reload shows the pistol's magazine placeholder path.
11. **The ring keeps today's two-joint kinematics.** The draft's ring (rectangular back through the forearm between ulna and radius on its back, round front end around the grip's lowest rearmost point) is a link with a pin at the back and the grip turning in its round front end. That is today's `sidearmSnapPose` model (the attach point arcs about the pin, the gun's axes blend); SA-6 moves the pin from the armour ridge into the forearm and replaces the strap box by a ring.

Settled while writing SA-1a to SA-1c (planner):

12. **Light pistol reload 650 ms, not 700 ms.** A slot cooldown decays per 10 ms tick, floored at 0 (`physics/hand_weapons.cpp`), so 66.7 ms fires every 70 ms. With 0.7 s the in-play rate would be 302 hp/s (-3.9 %); 0.65 s gives 320 nominal (`nominalDps`, +1.9 %) and 311 in play (-1.1 %). The target is documented as `k_magazine_sidearm_target_dps` 314.5, tolerance 3 % (`game/weapon_rating.hpp`), static_asserted per pistol.
13. **SA-1 split in three** (developer declined the test-breakage probe and chose to split): SA-1a pistol numbers and draw, SA-1b revolver on today's light bullet, SA-1c heavy bullet body. The automatic pistol matches `kernel_identity_test`'s "first automatic light-bullet row" chaingun predicate; SA-1a tightens it.
14. **Revolver row:** profile `k_direct_impact`, fire sound `pistolFire()`, tutorial booth on the side-arm floor after the pistol's (every `WeaponType` gets a booth, `tutorial/course.hpp` `booths()`). Snapshot version 83 (the enum shift).
15. **Heavy bullet:** colour `{204, 184, 41}` (the light bullet's times 0.8); one predicate `weapon::isBullet` in `projectile_type.hpp`; no hash or snapshot change (the body is not serialized). The placeholder magazine draws in the reloading weapon's colour.

## Design rows the pieces derive from

- numbers - weapons.csv: `pistol,sa,small projectile,3000,fast,low,-,medium` and `heavy pistol,sa,large projectile,3000,medium,low+,-,small`.
- weapons - public summary.csv: `light pistol,"small fast projectile, high rof, medium magazine"`, `heavy pistol,"heavy fast projectile, medium rof, small magazine"`, side arms `general,"... side arms are mounted to the right arm, always ready"`.
- armors - public summary.csv: `side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time`.
- No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows. Decision 2 keeps both pistols at one sustained DPS where the CSV says "low" and "low+"; the developer chose it (draft: "dps kept in range").

## What the code says today

- **Rows** (`unbound/common/weapon/weapons.hpp`): `k_pistol` side arm, `k_bullet_light`, cooldown 100 ms, 833'333 mm/s, lifetime 1.5 s, yield 53, `k_sustained`, not automatic. Chainguns s/m/l: yield 31, cooldown 66.7 / 50 / 40 ms, automatic. Magazines (`magazine.hpp`): pistol 12 rounds, 1.0 s. Side arms: pistol, shotgun, thumper, ball launcher, wrist crossbow, wrist crossbow ex.
- **Bullet** (`weapon/projectiles.hpp`): `k_bullet_light` colour `{255, 230, 51}`, radius 60 mm, mass 0.04 kg, drag 5e-8/mm; drawn radius `k_bullet_draw_radius` 12 mm (`modelling/weapon/round_size.hpp`). A live round stores its weapon (`state/projectile.hpp` `weapon`), its body is `projectile(weapon)`. Code naming `k_bullet_light` directly: `physics/projectile.hpp` (lines 131, 266), `render/entity_visual_tuning.hpp`, `render/visuals.hpp`, `audio/sound_cues.cpp`, `audio/voice.cpp`, `modelling/weapon/round_size.hpp`, `common/weapon/projectile_properties.hpp`. Switches naming `k_pistol`: `audio/sound_cues.cpp`, `game/weapon_rating.hpp`.
- **Left-hand reload** (`kinematics/left_hand.hpp` `leftHandReloading`): `k_pistol` while its magazine reloads, `k_shotgun` while its cooldown runs; read by the sim through `leftHandBusy` (laser) and by `animation/weapon_progress.hpp` `ReloadKind` (`k_pistol_magazine`, `k_shotgun_break`). Magazine path `animation/reload_hand.hpp` (`pistolMagazineCenter`, magazine box `k_pistol_magazine_half_extents` (10, 20, 30) inside the trigger box, static_asserted).
- **Envelope** (`modelling/weapon/weapon_geometry.hpp`): side-arm class target (48, 115, 54) half extents; the pistol's box is the class rule (24, 115, 24); trigger box (15, 25, 40) under the grip's rear third (`weaponTriggerBox`). The wrist crossbows' spine is `classRuleHalfExtents(k_pistol)` and two static_asserts say the crossbow is never longer or wider than `weaponBoxHalfExtents(k_pistol)`: shrinking the pistol breaks them (SA-2 re-anchors them on the class rule). Parts: the pistol is one box (ISSUE 26-09-29-03 (d), nit 26-11-14-12).
- **Draw** (`game/loadout.hpp`): a switch to the side-arm carrier takes `slot_switch_duration / k_sidearm_switch_divisor` rounded up to 10 ms = 150 / 10 = 20 ms; the put-away is presentation, 150 ms (`slotStowProgress`). Snap shares in `animation/sidearm_hand.hpp` (`k_sidearm_reach_end` 1/2, `k_sidearm_swing_end` 9/10 of the draw; `k_sidearm_open_end` 1/15, `k_sidearm_swing_back_end` = `k_tube_in_end` 13/30 of the put-away); their Doxygen quotes "10 ms", "18 ms of 20".
- **Hold** (`modelling/suit/hold_table.hpp`): one `k_side_arm` curve per suit, 7 keys at pitches -89..89, e.g. light at 0 degrees grip (right 90, forward 380, up 20) mm in the hold frame; derived by `bazel run //tools/arm_layout:search -- --hold` and its `--report` (cover <= 0.30, gun share >= 0.008, aim error, reach, clip; `tools/arm_layout/hold_search.hpp`). The hold places the muzzle anchor the sim fires from (`kinematics/weapon_pose.hpp` `heldGunMuzzleAnchor`): changing a side-arm row or envelope changes the kernel hash. `k_hold_cover_residuals` lists per-weapon side-arm residuals (the heavy's pistol at -89..-80).
- **Wrist:** no wrist angle is measured or limited anywhere; joint limits cover shoulder and elbow directions only (`animation/joint_limits.hpp`). The hand's `hand_forward` (wrist to knuckles) is the held gun's barrel, `hand_up` the gun's right (`sidearmInHandBox`).
- **Left hand with a side arm:** `k_ready` (`human_arm_pose.hpp`, "Holds from c_class: k_side_arm -> right k_grip ..., left k_ready"); ISSUE 26-09-19-01 (h): the free arm points forward at waist height with an open hand.
- **Snap:** `sidearmPivot` puts the pin on the right forearm armour's ridge, equidistant from the grip's lower back at rest and in a straight-wristed hand; `sidearmSnapPose` arcs the attach point about it, the strap is a box (`k_sidearm_strap_section`). ISSUE 26-10-26-07 asks for this rework, 26-10-26-08 for the snap clearances, 26-10-26-11 for a tighter in-hand test.
- **Versions:** snapshot 82, replay 9, kernel `0x1335b2af8fe7ef6` (STATUS "Current versions").

## Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l`, 2026-11-27:

| Target | Dependents | Pieces |
|---|---|---|
| `//unbound/common:weapon` (weapons, magazine, projectile and weapon types) | 1208 | SA-1a, SA-1b, SA-1c (data only) |
| `//unbound/game:loadout` | 964 | SA-1a (one constant) |
| `//unbound/modelling:weapon` (envelope and parts, one header) | 618 | SA-1c (`round_size.hpp`), SA-2 (envelope), SA-5 (parts) |
| `//unbound/modelling:suit` | 603 | SA-6 only if a ring section constant lands in `forearm_mounts.hpp` |
| `//unbound/modelling:hold_table` | 522 | SA-1b, SA-2 (residuals regenerated), SA-4 (rows) |
| `//unbound/game:weapon_rating` | 254 | SA-1a, SA-1b |
| `//src/unbound/animation:forearm_mount` | 183 | SA-6 |
| `//src/unbound/animation:human_arm` (hand rules, snap, reload) | 181 | SA-1a (Doxygen), SA-2 (magazine placeholder), SA-3, SA-6, SA-7 |
| `//unbound/common:projectile_palette` | 111 | SA-1c reads it, no edit |

The wide `common:weapon` header changes only by data across the SA-1 plans; SA-2 owns the envelope half of `modelling:weapon`. Everything after SA-2 works inside `//src/unbound/animation`, `//src/unbound/render` and `tools/arm_layout`, apart from SA-5's parts table.

## The pieces

### SA-1a Pistol numbers and the 50 ms draw: `PLAN-sidearm-pistol-numbers.md` (ready)

Pair: normal. Pistol automatic, yield 31, 66.7 ms, magazine 16 / 650 ms, `k_sidearm_switch_divisor` 3, 16 HUD pips, `magazineSidearmOnTarget`, `kernel_identity_test` predicate; kernel hash if reported. Most of its turns are rewrites of existing tests that assumed a semi-automatic pistol.

### SA-1b The revolver: `PLAN-sidearm-revolver.md` (ready)

Pair: normal. Needs SA-1a. `k_revolver` on `k_bullet_light`, yield 64, 150 ms, 6 / 500 ms; left hand busy during its reload, magazine placeholder; snapshot 83, kernel hash; side-arm residuals regenerated; tutorial booth.

### SA-1c The heavy bullet: `PLAN-sidearm-heavy-bullet.md` (ready)

Pair: normal. Needs SA-1b. `k_bullet_heavy`, `isBullet`, every bullet rule through it, revolver fires it, magazine colour per weapon. No hash or version change.

### SA-2 Side-arm envelopes (sim)

`PLAN-sidearm-envelopes.md`. Pair: normal. Needs SA-1b (SA-1c may land before or after; it does not touch the envelope).
- The magazine placeholder (`detail::pistolMagazineCenter`, `pistolMagazinePose`, the call in `human_arm_pose.cpp`) uses `triggerGripPoint(held, k_pistol)` for the revolver too; SA-2 makes it read the reloading weapon's own trigger box, since the envelopes diverge here (until SA-7 replaces the revolver's placeholder).
- Light pistol: 200 mm long, 40 mm round section (half extents (20, 100, 20)), an exception to the side-arm class rule like the thumper's length; trigger box unchanged.
- Revolver: drum section for six drawn rounds (decision 6); the envelope covers the drum.
- Wrist crossbows keep their spine: the two static_asserts re-anchored on `classRuleHalfExtents(k_pistol)` / the class target.
- Hold residuals regenerated; muzzle anchors move: kernel hash.
- To settle: the drum rule (ring radius from `2 R sin(pi/6) >= 2 * k_bullet_draw_radius + gap`, drum radius `R + k_bullet_draw_radius + k_weapon_bore_wall`); where the bore sits relative to the drum axis (classic: the barrel in line with the top chamber, the drum axis below the bore) and what that does to the envelope's centre, since `heldGunMuzzleAnchor` and `weaponTriggerBox` assume the bore on the envelope axis; whether the revolver's grip still lies under its rear third; cover and gun-share residuals of the bigger revolver (heavy at -89..-80 already residual); the muzzle move per suit (probe: `heldGunMuzzleAnchor` before and after at pitches -89, 0, 89).

### SA-3 The supporting left hand

`PLAN-sidearm-support-hand.md`. Pair: normal. Independent of SA-1 and SA-2 (may run beside them).
- New left-hand hold for a settled side arm: the left hand wraps the right hand from below and in front (the classic two-handed pistol grip); a new `HandHold` value and grip (or `k_cradle`); presentation only, no hash.
- Precedence (decision 9): laser, reload, melee, lance, buckler, switches, carry and throws keep their rules; the support takes the left arm only where it would be `k_ready` today with a settled side arm.
- To settle: the support point and hand axes relative to the right hand (thumb over thumb, palm under the right fingers); reach and joint limits of the left arm at every pitch -89..89 and body motion (probe over real poses: `humanArmPoses` with every suit, the current side-arm rows, pitches every 5 degrees, airborne, skiing, crouched); clearance against the wrist crossbows' open limbs and the shotgun; the blend into and out of the support at switch start and end (`hand_follow.hpp` follows target jumps); first-person cover of the left hand.
- Fixes ISSUE 26-09-19-01 (h) first item.

### SA-4 Straighter side-arm hold

`PLAN-sidearm-hold.md`. Pair: high (a new hard rule in the hold search plus a re-derived table). Needs SA-1, SA-2, SA-3.
- A wrist measure (the forearm direction in the hand frame: deviation about the gun's right axis, flexion about its up axis) and a bound on it, a hard rule of `tools/arm_layout` `--hold` for the side-arm class; the side-arm rows re-searched (grip further forward, wrist straighter) with the left support's reach as a further hard rule; residuals regenerated; kernel hash.
- Probe first: today's wrist angles per suit and pitch (the baseline that "would break the wrist"), then the bound to propose to the developer; search run time (`k_hold_search_budget`-style, seconds per suit and class).
- To settle: the bound (proposal after the probe); conflict with cover <= 0.30 and gun share >= 0.008 when the gun moves forward (the draft wants it further forward); body no-clip and joint-limit promises re-run (`held_arm_model.hpp` A4, body_no_clip A7); `look_pitch_view_test`'s crossbow limb rule (ISSUE 26-11-04-04 (a): a hold further under the view lets the limbs grow; not in scope, note it).

### SA-5 Side-arm models

`PLAN-sidearm-models.md`. Pair: art-ultra (judged by how it looks). Needs SA-2. May run beside SA-3 and SA-4.
- Pistol: round barrel (cylinder part), magazine a box in the grip, smaller in section but longer, its bottom a few cm out of the grip (`k_pistol_magazine_half_extents` and its static_assert change: it no longer fits inside the trigger box).
- Revolver: square body with a square hole, the drum a cylinder of six chambers in it (decision 6).
- Heavy bullet colour drawn (data from SA-1).
- Module: `modelling/weapon/weapon_geometry.hpp` parts (618 dependents: parts and envelope share the header, see follow-ups) and the render draw of parts if a new shape is needed.
- Fixes ISSUE 26-09-29-03 (d), part of 26-11-04-04 (c), nit 26-11-14-12 first item.

### SA-6 The ring link

`PLAN-sidearm-ring-link.md`. Pair: normal (geometry and look; the art-critic reviews the pictures). Needs SA-4 (the held pose it reaches) and SA-5 (the grip and magazine it holds).
- The pin moves from the armour ridge into the forearm, between ulna and radius on its back, still equidistant from the attach point at rest and in the (new, straighter) hand (decision 11); the strap box becomes a ring: rectangular back through the forearm, round front around the grip's lowest rearmost point.
- Draw (50 ms, decision 7): the hand opens, the gun turns from its rest (unchanged, `sidearmRestBox`) into the open palm, the hand closes; a final settle from the ring's pose into the held pose is accepted (draft).
- Put-away (150 ms): the hand straightens the gun, the ring takes it back, the hand already reaches for the next gun.
- To settle: the pin construction (bisector plane of the two attach points meets the forearm's interosseous line); ring length and section; the axle direction; clearance of gun and ring against forearm, hand, upper arm, body and first-person view during the arc (ISSUE 26-10-26-08's side-arm items); the new shares replacing `k_sidearm_*`.
- Closes ISSUE 26-10-26-07, the side-arm part of 26-10-26-08; touches 26-10-26-11.

### SA-7 Reload animations

`PLAN-sidearm-reloads.md`. Pair: normal. Needs SA-3 (the support pose the reload starts from) and SA-5 (magazine and drum parts).
- Pistol: the longer magazine slides out and back along the grip (`pistolMagazineCenter` distances follow the new magazine).
- Revolver: the drum is ejected to the right out of the square hole and falls away; the left hand brings a new drum and puts it into the hole; a `ReloadKind` of its own.
- To settle: drum path and timing inside the 0.5 s equipped reload (1.0 s off hand; the animation plays only equipped); the left hand's path and clearance; what remote viewers see (presentation from state only).

## Order and hand-offs

```
SA-1a ──> SA-1b ──> SA-1c
            └─────> SA-2 ──> SA-5 ──┐
SA-3 ──────────────┐                ├──> SA-6
            SA-2 ──┴──> SA-4 ───────┘
SA-3 + SA-5 ──> SA-7
```

- SA-1a, SA-1b, SA-1c one after the other (each rebuilds the 1208 dependents of `common:weapon`; none beside another plan editing `common/weapon`). SA-3 may run beside any of them (animation only; SA-1b edits `weapon_progress.hpp` and `left_hand.hpp`, not `human_arm_pose.cpp`).
- SA-2 after SA-1b (both rewrite `k_hold_cover_residuals`); SA-2 and SA-1c touch different files but both rebuild `modelling:weapon`, run them one after the other. SA-5 after SA-2, beside SA-4.
- SA-4 after SA-2 and SA-3. SA-6 after SA-4 and SA-5. SA-7 after SA-3 and SA-5; not beside SA-6 (both edit the right and left hand rules in `human_arm_pose.cpp`).
- **Orchestrator, wake the planner** when a piece is merged whose successor has no ready plan, and when a reviewer or tester finding contradicts a decision above.

## Plans written

- SA-1a: `PLAN-sidearm-pistol-numbers.md` (ready, normal). P-WPN-84.
- SA-1b: `PLAN-sidearm-revolver.md` (ready, normal). P-WPN-85.
- SA-1c: `PLAN-sidearm-heavy-bullet.md` (ready, normal). P-WPN-86.

## Out of scope / follow-ups

- `weapon_geometry.hpp` mixes the sim-visible envelope with the drawn parts (1334 lines, 618 dependents): every drawn-part change rebuilds the sim. Splitting the parts into a leaf header of their own is an architecture follow-up for the developer, not part of this series.
- A sound of its own for the heavy bullet (SA-1 reuses the light bullet's cue unless the developer asks).
- The hand-carry raise (ISSUE 26-11-08-01) gets longer with the 50 ms draw but is not addressed.
- ISSUE 26-11-04-04 (a) (crossbow limbs capped by the light side-arm hold): may profit from SA-4, not a goal.

## Handover

- 2026-11-27: runway written with decisions 1 to 11; SA-1a, SA-1b, SA-1c written ready (decisions 12 to 15). Playtest IDs used: P-WPN-84..86 (P-ARM-71 is taken by `PLAN-handover-large-hang.md`; the next arm step is P-ARM-72).
- Next action: plan SA-3 (support hand; needs a probe over real poses: left-arm reach and joint limits to a support point on the right hand, every suit, pitches -89..89 every 5 degrees, zero and airborne/skiing/crouched motion, current side-arm rows) and SA-2 (envelopes; decide the drum's bore placement with the developer first, then a probe of the muzzle move and residuals). Read first for SA-3: `animation/human_arm_pose.hpp` "Holds from c_class" and the `k_steady` target, `animation/steady_hold.hpp`, `animation/hand_follow.hpp`, `animation/human_arm_types.hpp` (`HandHold`, `HandGrip::k_cradle`), `animation/joint_limits.hpp`, `app/hand_pose_test.cc` and `app/human_arm_pose_test.cc` for how poses are sampled in tests.
