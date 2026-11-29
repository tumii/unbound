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
15. **Heavy bullet:** colour `{204, 184, 41}` (the light bullet's times 0.8); one predicate `weapon::isBullet` in `projectile_type.hpp`; no hash or snapshot change (the body is not serialized). The placeholder magazine draws in the reloading weapon's colour. After SA-1c the revolver row has no colour of its own: SA-1b's interim `Color{200, 160, 30, 255}` is deleted (the info page refuses three weapons with one colour in one column). `color(k_revolver)` is then the heavy bullet's `{204, 184, 41}`, which no other weapon in column SA uses.

Settled while preparing SA-2 and SA-3 (planner, Benjamin away; he may overrule):

16. **Revolver drum, classic layout** (draft: "like a classic revolver drum"): the barrel continues the top chamber; the drum axis lies one chamber-ring radius below the bore. Six chambers of the drawn round's radius (`k_bullet_draw_radius` 12 mm), 2 mm apart: ring radius `R = 2 * 12 + 2 = 26` mm (six on a ring: neighbour distance `2 R sin 30 = R`); drum radius `D = R + 12 + 3` (3 mm outer wall) = 41 mm, 82 mm across. Envelope centred on the drum axis: half extents right 41, up `R + 12 + k_weapon_bore_wall` = 43 (the barrel's top above the drum axis), forward the class length 115. The muzzle sits `up = R = 26` above the envelope centre, the way a chaingun's top barrel does (`weaponMuzzleSet`, `topSpinningPartUp`), so no new mechanism. Trigger box rule unchanged (under the grip's rear third, below the envelope's bottom face).
17. **Light pistol envelope** (20, 100, 20): an exception to the side-arm grip floor (24, 24), which exists for the hand and is not needed by the separate trigger box; bore 17 fits.
18. **The support hand** (SA-3) is the side-arm counterpart of the small/medium steady: a new `HandHold::k_support`; its target mirrors the right hand's grip on the trigger box's left face, pushed out by the right fingers' thickness (`2 * digit half_thickness`), the fingers turned 25 degrees forward-up (thumbs-forward grip, the support wrist below the strong one), back of the hand to the gun's left, `k_fist`; eased by `steadyWeight` of its reach margin and `steadyPitchWeight` of a searched interval in `k_steady_pitch_intervals` (side arms get entries; `search --steady` stops skipping them). Laser, reload, melee, switches keep precedence. Probe `sidearm-support-1` measures the intervals.

Probe `generated/probe/sidearm-support-1/` (BASE `ea1d20d`, no fixes; sanity passed for light and medium, failed for heavy because six committed heavy rows are stale, see below): support intervals per side arm, light pistol, shotgun, ball launcher and both crossbows -80..80 and thumper -80..85; medium pistol and wrist crossbow -40..50, the others -89..50; heavy empty for every side arm. A second round (`sidearm-support-2`) finds why the heavy fails and measures cover and test breakage.

Found by the probe, outside this series: `k_steady_pitch_intervals` (`modelling/suit/steady_pitch.hpp`) is stale for the heavy. Today's `search --suit heavy --steady` on an unmodified tree prints lower `min_deg` for six rows (chaingun s -85 not -75, m -89 not -80; disc launcher s -85 not -75, m -89 not -80; shuriken launcher s -85 not -70, m -89 not -80). Nothing checks the table against the search.

Decisions 19 to 24 are recorded under SA-5, SA-4 and the 2026-11-28 handover entries. Settled with the developer for SA-4b (2026-11-28, evening):

25. **Side-arm gun floor 0.3 %.** The side-arm class gets its own visibility floor, `k_hold_side_arm_gun_min = 0.003` (`holdGunMin(cls)`); every other class keeps `k_hold_gun_min = 0.008`. Reason: a centred pistol held about 550 mm out is a small target in first person (0.35 to 0.7 % of the rays at -30..-20 and +15..+30 on the medium, probe `sidearm-hold-6`); 0.3 % at 720p is a patch of about 52x52 px.
26. **The heavy keeps its side-arm rows.** SA-4b re-searches the medium only; the heavy keeps today's rows, SA-4's support band -40..35 and no wrist rule (`holdWristRuled(heavy)` stays false). In the centred far stance its left hand falls up to 220 mm short of the support at -30 and its wrist breaks the bound at 35 samples (probe `sidearm-hold-6`). A follow-up records it.
27. **SA-4b ships with a recorded exception.** The medium's new side-arm rows (probe `sidearm-hold-12`) keep every hold rule. The only failures left are 8 driven cases: airborne at pitch -45, 40000 mm/s, directions 135 and 225, pistol and wrist crossbow, laser on and off. There the right arm leaves its limits, and twice the upper arm enters the abdomen by 2.3 mm. A4 and A7 list exactly those cases as a recorded deviation with an issue; every other case stays strict.
28. **The gun comes in for a side-arm reload** (Benjamin, 2026-11-28). During a pistol or revolver magazine reload the drawn gun and the right arm move to a reload pose that the left hand reaches on every suit and pitch, then go back. As planned after the probes, the pose is the settled side-arm hold at the view elevation clamped to a per-suit, per-weapon reload band, eased in over the reload's first fifth and out over its last. A gun cannot fire while reloading (`stepMagazine` `can_fire`), so the drawn pose may leave the firing pose without touching the simulation. Reason: probe `sidearm-reload-1` (BASE `67801b6`). In today's held pose the left hand cannot reach the magazine seat at 66 of 179 pitches on the light (up to 176 mm short at -60), 75 on the medium, 21 on the heavy (only near -89). The out and fetch points under the gun are worse. SA-7 splits: SA-7a the reload pose, SA-7b magazine and drum.
29. **The ring hands the side arm to a straight hand, then the hand turns it** (Benjamin, 2026-11-29). The gun's arc ends in an open hand fixed to the forearm (the reference hand of `sidearmPivot`, wrist straight, thumb up as at rest), so the arc is rigid with the forearm. On the draw the hand then closes while turning the gun into the held grip; on the put-away it first turns it back ("straighten the gun"). The turn is light 53 to 123 degrees, medium 42 to 86, heavy 140 to 149, mostly a roll, in 20 ms each (the hand-follow jump bound of 20 degrees/ms rules out shorter turns on the heavy). Reason: probes `sidearm-ring-1` and `-2` (BASE `690a4f0`). This arc touches neither the body nor the right arm on any case. An arc into the held grip (today's, with or without the new pin) cuts up to 28 mm through the forearm, and one into a wrist-straightened hand up to 31 mm. The pin lies on the forearm's dorsal line at half the core elbow radius.
30. **The ring shows only on the arc; the put-away hand waits for the gun** (Benjamin, 2026-11-29, SA-6 fix round 2). At rest a straight ring from the pin to the grip's lower back corner crosses the gun on every side arm, and a stadium wide enough to straddle it leaves the forearm (from 30 mm) and still cuts the thumper at 100 mm. The held 14 mm ring crosses the heavy's hand by up to 16 mm. So the ring is drawn only while the gun is on its arc. On the put-away the gun's arc back ends at 3/10 and the hand leaves at 7/30: this removes the palm's 14 to 16 mm cut on put-aways to a tube gun. A brush of at most 6 mm against the resting gun remains, which Benjamin accepted. Reason: probes `sidearm-ring-3` and `-4` (BASE `a3a5945`). A ring that reads at rest, the held ring, the open thumb on the shotgun and thumper, and the resting-gun contacts go to SA-6b.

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
- After SA-3: the envelope change moves the grip box, so SA-2 re-runs `search --steady` per suit and replaces the side-arm rows of `k_steady_pitch_intervals` with what it prints.
- Geometry decided: decisions 16 (revolver drum, envelope (41, 115, 43), muzzle up 26) and 17 (light pistol (20, 100, 20)). Analytic muzzle move relative to the trigger box centre: today's pistol muzzle is (0, 191, 64) mm from it (forward, up); light pistol (0, 166, 60), 25 mm back and 4 mm down; revolver (0, 191, 109), 45 mm higher. Probe still to run (stand-ins on today's tree: the pistol given each new envelope): hold report residuals and hard failures of the side-arm class, the side-arm snap relations (`sidearmPivot`'s pin between elbow and hull front), the support intervals, and test breakage.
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

`PLAN-sidearm-hold.md` (ready). Pair: high (a new hard rule in the hold search plus a re-derived table). Needs SA-1, SA-2, SA-3.
- As written (decisions 20 to 24):
  - the wrist rule (30/45/10 degrees) in the hold search for the light only;
  - the support-reach rule for every suit;
  - the light's new rows (probe `sidearm-hold-10`), centred two-handed;
  - the 4 mm support-hand gap (the heavy gains support -40..35);
  - kernel hash `0xef993b0f32a3d353`.
- Medium and heavy right-arm rows: SA-4b.
- The text below is the pre-probe sketch.
- A wrist measure (the forearm direction in the hand frame: deviation about the gun's right axis, flexion about its up axis) and a bound on it, a hard rule of `tools/arm_layout` `--hold` for the side-arm class; the side-arm rows re-searched (grip further forward, wrist straighter) with the left support's reach as a further hard rule; residuals regenerated; kernel hash.
- Probe first: today's wrist angles per suit and pitch (the baseline that "would break the wrist"), then the bound to propose to the developer; search run time (`k_hold_search_budget`-style, seconds per suit and class).
- To settle: the bound (proposal after the probe); conflict with cover <= 0.30 and gun share >= 0.008 when the gun moves forward (the draft wants it further forward); body no-clip and joint-limit promises re-run (`held_arm_model.hpp` A4, body_no_clip A7); `look_pitch_view_test`'s crossbow limb rule (ISSUE 26-11-04-04 (a): a hold further under the view lets the limbs grow; not in scope, note it).

### SA-5 Side-arm models

`PLAN-sidearm-models.md` (ready). Pair: art-ultra (judged by how it looks). Needs SA-2. Not beside SA-4: both regenerate the side-arm residuals.
- Decision 19 (planner): the shapes from the plan's Shapes tables.
  - Pistol: receiver box, round barrel (r 17), dark bore.
  - Revolver: rear frame 40 wide, straps flush with the envelope, square barrel on the top chamber's line, drum r 41 bulging 21 mm out of each side, six dark chambers.
  - New `WeaponPart::dark`: drawn at 0.3 of the gun colour in 3D, skipped in 2D.
  - Seated magazine (10, 20, 63), 46 mm out of the grip (heavy fist reaches 29 mm below it, probe `sidearm-models-1`), hidden while the loose one is drawn.
  - The reload seat moves to the seated magazine's centre.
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
- Written ready (decision 29):
  - pin on the dorsal line at depth share 0.5;
  - ring 14 mm wide, bar radius 3 mm, a 6-segment round front end through the attach point;
  - the arc ends in the link hand;
  - draw arc [3/10, 3/5), settle [3/5, 1);
  - put-away straighten [0, 2/15), open [2/15, 1/6), arc back to 13/30.
  The melee's shared draw shares stay unchanged.

### SA-7 Reload animations

`PLAN-sidearm-reloads.md`. Pair: normal. Needs SA-3 (the support pose the reload starts from) and SA-5 (magazine and drum parts).
- Pistol: the longer magazine slides out and back along the grip (`pistolMagazineCenter` distances follow the new magazine).
- Revolver: the drum is ejected to the right out of the square hole and falls away; the left hand brings a new drum and puts it into the hole; a `ReloadKind` of its own.
- To settle: drum path and timing inside the 0.5 s equipped reload (1.0 s off hand; the animation plays only equipped); the left hand's path and clearance; what remote viewers see (presentation from state only).
- Split by decision 28:
  - SA-7a `PLAN-sidearm-reload-pose.md` (ready): the reload pose.
    - The settled side-arm hold at the reload pitch, the view elevation clamped to a per-suit, per-weapon band, eased in over [0, 0.2) and out over [0.8, 1] by smoothstep.
    - Bands, pistol / revolver:

      | suit | pistol | revolver |
      |---|---|---|
      | light | -31..31 | -43..54 |
      | medium | -39..29 | -32..77 |
      | heavy | -7..82 | -64..67 |

    - A searched free hold sample (probes `-2`, `-3`) was dropped: the level hold already reaches the seat on every suit. The binding limits were SA-7b's path.
  - SA-7b `PLAN-sidearm-reloads.md` (ready):
    - Pistol: the magazine slides out to 10 mm below the right fist (101 / 110 / 119 mm) and back by 0.4 / 0.8, on the flat left palm, which stops 20 mm short of the seat. There is no fetch drop: every drop failed at level aim on the light (probe `-4`).
    - Revolver: `ReloadKind` `k_revolver_drum`. The old drum slides out right 71 mm (frame half width 20 + drum radius 41 + 10), flies on and falls 150 mm, gone at 0.4. The hand goes to 71 mm left of the seat, fetches 60 mm further left (no drop: a drop under the approach point hit the right hand) and slides the new drum in from the left, palm on its left side.
    - The seated part is hidden while a loose one is drawn. Closes ISSUE 26-11-28-10.
  - Probes `sidearm-reload-4` to `-6` measured the bands on these paths (BASE `019caa6`). Round 5's check of the magazine against the right hand while it slides through the fist was wrong: the shipped seated magazine already overlaps the right hand's boxes by 22-26 mm. Round 6 checks it only once it is out.
  - Probe `sidearm-reload-1` measured today's reload start and end: no elbow or wrist jump (0.00 mm, every suit, both side arms, pitches -60..60). It also measured the right fist's depth below the gun's bottom face (light 91, medium 100, heavy 109 mm).

## Order and hand-offs

```
SA-1a ──> SA-1b ──┬──> SA-1c
                  └──> SA-3 ──> SA-2 ──┬──> SA-5 ──┐
                                       └──> SA-4 ──┴──> SA-6
SA-3 + SA-5 ──> SA-7
```

- SA-1a, SA-1b, SA-1c one after the other (each rebuilds the 1208 dependents of `common:weapon`; none beside another plan editing `common/weapon`).
- SA-3 after SA-1b (both rewrite side-arm residuals); beside SA-1c is fine.
- SA-2 after SA-3 (it re-runs the support search and regenerates the residuals on top of SA-3's); SA-1c may be before or after it. SA-5 after SA-2; SA-4 after SA-5 or rebased on its residuals (both regenerate the side-arm residuals).
- SA-4 after SA-2 and SA-3. SA-6 after SA-4 and SA-5. SA-7 after SA-3 and SA-5; not beside SA-6 (both edit the right and left hand rules in `human_arm_pose.cpp`).
- **Orchestrator, wake the planner** when a piece is merged whose successor has no ready plan, and when a reviewer or tester finding contradicts a decision above.

## For the orchestrator

- 2026-11-27 (planner): SA-1a, SA-1b, SA-1c are ready, in that order. Benjamin is away; the planner decides the easy points and parks only questions that need him, as open points in the plan concerned (such a plan stays `Status: draft`). Next plans to expect: SA-3 `PLAN-sidearm-support-hand.md` (after SA-1b: both rewrite the side-arm hold residuals; may run beside SA-1c), then SA-2 `PLAN-sidearm-envelopes.md` (after SA-1b).
- 2026-11-27 (planner): `PLAN-sidearm-support-hand.md` (SA-3) is `ready` again after a re-measurement (`sidearm-support-3`): the support raises look-down cover, so the plan now also regenerates the side-arm residuals. Order of the ready plans: SA-1a, SA-1b, then SA-1c and SA-3 (in either order or side by side).
- 2026-11-28 (planner): `PLAN-sidearm-envelopes.md` (SA-2) is ready; run it after SA-1b and SA-3. `PLAN-sidearm-support-hand.md` gained a put-away rule and its expected test changes (still ready). Order now: SA-1a, SA-1b, then SA-1c and SA-3 (either order or side by side), then SA-2. Next from the planner: SA-5 (models, art-ultra, after SA-2), then the SA-4 wrist probe.
- 2026-11-27 (planner): please file an issue (area arms/animation): `k_steady_pitch_intervals` is stale for six heavy rows against today's `search --suit heavy --steady` (values under decision 18's probe note); no test compares the table with the search. Not part of the side-arm series.

- 2026-11-28 (orchestrator): SA-1b gave `k_revolver` an interim own colour, `Color{200, 160, 30, 255}` (dark yellow): with the light bullet's yellow on pistol, revolver and shotgun, `//src/unbound/serve:info_page` refused three weapons sharing one colour in column SA. So "the magazine colour equals the revolver's" no longer holds: the reload placeholder still draws the pistol's yellow. Please settle the revolver's colour in SA-1c (magazine colour per weapon), or tell me if another route is wanted.
- 2026-11-28 (orchestrator, by message): SA-1a, SA-1b, SA-1c and SA-3 are merged; SA-2 is with a coder. Points for later plans:
  - SA-3's medium revolver support row came out -89..50 from the search, not the pistol's -40..50.
  - The heavy's left elbow pops on a switch from a side arm into a steadied tube gun (ISSUE 26-11-28-07, pre-existing). Planner: goes to SA-4.
  - In flight the heavy bullet looks like the light one: the tracer brightening saturates the 20 % darker colour (ISSUE 26-11-28-06). Hue or shape is parked for Benjamin. Planner: not in SA-5, whose models are the guns.
- 2026-11-28 (planner): `PLAN-sidearm-models.md` (SA-5, art-ultra) is ready; run it after SA-2 merges. Not beside SA-4 (both regenerate side-arm residuals). Next from the planner: the SA-4 wrist probe and `PLAN-sidearm-hold.md` (pair high), which also takes ISSUE 26-11-28-07.
- 2026-11-28 (planner): SA-4 (`PLAN-sidearm-hold.md`) is being probed; not ready yet. ISSUE 26-11-28-07 no longer goes to SA-4 (decision 20): a small plan of its own after SA-4. Please run nothing that edits the side-arm rows of `hold_table.hpp` or `steady_pitch.hpp` until SA-4 has landed.
- 2026-11-28 (planner): `PLAN-sidearm-hold.md` (SA-4, pair high) is ready.
  - Run it alone against `hold_table.hpp`, `steady_pitch.hpp` and `steady_hold`; not beside SA-6, SA-7 or the elbow-pop plan.
  - It closes ISSUE 26-09-19-01 (h): the heavy now supports its side arm. Please tick or remove that item when it lands.
  - ISSUE 26-11-04-04 (a) (crossbow limb cap) is untouched, but the light's hold under it changes; `look_pitch_view_test` passes on the new rows.
  - Two plans to expect from the planner next:
    - SA-4b `PLAN-sidearm-hold-medium-heavy.md`: medium and heavy rows under the wrist rule. Not easy: the medium reached 8 hard failures (gun share), the heavy 80.
    - The elbow-pop plan for ISSUE 26-11-28-07, after SA-4.
  - SA-6 and SA-7 can be planned once SA-4 has landed.
  - Leftover probe worktrees: if `git worktree list` still shows `agent-ac4bc544380ba2efb` (probe round 2), it can be removed.
- 2026-11-28 (planner): settled in SA-1c (`PLAN-sidearm-heavy-bullet.md`, still ready). SA-1c deletes the interim row colour, so the revolver takes its colour from its body: the heavy bullet's `{204, 184, 41}`. Tracer, HUD row, magazine placeholder and info-page line then match. Column SA has pistol and shotgun on the light yellow (two, separated by the o marks) and the revolver on its own colour. Until SA-1c merges, keep the interim colour.
- 2026-11-28 (orchestrator): Benjamin settled two points: the heavy round may look like the light one in flight, a deeper sound is to tell them apart (ISSUE 26-11-28-06 closed); per-weapon support release pitches are accepted (ISSUE 26-11-28-09 closed).
- 2026-11-28 (orchestrator): SA-4 merged (kernel hash 0xef993b0f32a3d353 as predicted; ISSUE 26-09-19-01 (h) narrowed to outside the heavy's band). Points for later plans:
  - The put-away test ran at -45, not the plan's 60: at 60 the heavy's incoming chaingun_s (-75..40) does not steady; the test now derives its pitch from the rows.
  - `HoldSearchSmokeTest` asserts `hard_failures == 0` after a 0.7 s refinement, which `searchHold` does not promise for any budget (the plan's test contract asked for it); state it in the header or drop the assertion.
  - The `hold_table.hpp` sentence on the 2-degree aim-error slack tells the probe history; rephrase as current state when the table is next touched.
  - The art critic's picture leftovers (released hand in the first-person down view, half-released hand on the belly) are ISSUE 26-11-28-17.
- 2026-11-28 (planner): `PLAN-left-elbow-ready.md` (ISSUE 26-11-28-07, pair normal) is ready.
  - It fixes the left elbow jump of 145 to 172 mm on every suit, on switches out of the ready pose and at steady/support interval ends.
  - It regenerates `k_hold_cover_residuals`, so it must not run beside SA-4b (`PLAN-sidearm-hold-medium.md`, coming next) or beside SA-6/SA-7 (`human_arm_pose.cpp`). It may run before SA-4b; whichever runs second regenerates the residuals.
- 2026-11-28 (planner): `PLAN-sidearm-hold-medium.md` (SA-4b, pair normal) is ready.
  - Run it alone against `hold_table.hpp`: not beside the elbow plan; either order.
  - At merge, please file an issue for the 8 recorded airborne cases (medium side arm, pistol and wrist crossbow, airborne -45, 40000 mm/s, directions 135/225: right-arm limits, 2.3 mm abdomen overlap twice). Add its `\todo ISSUE` link to `heldArmRecordedDeviation`'s Doxygen (`held_arm_model.hpp`).
  - The new kernel hash goes into STATUS's version block.
  - After both plans: SA-7 (reloads) and SA-6 (ring link) can be planned; both need SA-4/SA-4b's held pose.
- 2026-11-28 (planner): SA-7 is split in two (decision 28); both plans are ready, run them in this order:
  1. `PLAN-sidearm-reload-pose.md` (SA-7a, normal, P-ARM-76): the side arm comes in to a reload pitch during its reload. A new leaf `animation/reload_pose.hpp`; no sim, hash or residual change.
  2. `PLAN-sidearm-reloads.md` (SA-7b, normal, P-ARM-77): the magazine on the palm and the revolver drum swap. Closes ISSUE 26-11-28-10; adds `ReloadKind::k_revolver_drum` (`weapon_progress.hpp`, 196 dependents, step 1 of its own).
  - Neither beside SA-6, nor beside the other: all three edit `human_arm_pose.cpp` and `weapon_motion.hpp`.
  - The art critic needs the reload shot times in each plan's Playtest steps: the reload starts on the press tick, `reload@100`.
- 2026-11-29 (planner): `PLAN-sidearm-ring-link.md` (SA-6, normal, P-ARM-78) is ready. It is uncommitted (the planner cannot commit); please commit it.
  - The pin moves into the forearm, the strap becomes a ring, and the gun arcs into a straight hand fixed to the forearm, which then turns it into the grip (decision 29).
  - It closes ISSUE 26-10-26-07. Its new header promise covers ISSUE 26-10-26-08's side-arm body and right-arm clip items; please trim 26-10-26-08 to what is left (first-person view, thrusters, tubes, another held gun, the body-mode sink, the melee items).
  - Presentation only: no hash, snapshot or residual change. Not beside a plan that edits `human_arm_pose.cpp`, `sidearm_hand.*` or `entity_effects.*`.
  - The art critic (`switch:1@100`): the draw's arc shows at 120, the gun in the link hand at 130, the settle at 140. The put-away's straightened hand shows at 320, the arc back at 340 and 350.
- 2026-11-29 (planner), answer to the hand-follow blocker on SA-6: the plan is amended in place; please pass it to the waiting coder as binding. It is uncommitted.
  - Timing:
    - draw arc [3/10, 3/5), settle and close [3/5, 1) (20 ms, the coder's verified window);
    - put-away straighten [0, 2/15) (20 ms), open [2/15, 1/6), arc back and leave from 1/6.
  - Side-arm-only shares, so the melee grab is untouched: `sidearmDrawArcShare`, `sidearmDrawGripOpenShare`. `weapon_motion.hpp` `sidearmHandShare` takes the arc share (one line).
  - `hand_follow_test` must pass unmodified (no exclusion, no threshold change).
  - The unexplained heavy put-away jumps at +54 to +62 ms: the coder re-runs after the timing change. If any remain, it reports hand, rule, per-ms angle and palm step, and both targets (Sequencing step 3) and changes nothing else.
  - Lesson for the planner: a plan that adds a fast hand turn must check it against `k_hand_follow_jump_rad_per_ms`.
- 2026-11-29 (planner), answer to the two art-critic blockers on SA-6 (fix round 2): the plan is amended in place ("Amendment 2", Sequencing step 4, decision 30). Please pass step 4 to the waiting coder as binding. It is uncommitted.
  - The ring is drawn only while the gun is on its arc (a gate in `sidearmHarnessDraw`); rest and held show none.
  - Put-away: `k_sidearm_arc_back_end` 3/10 ends the gun's arc and `k_sidearm_leave_start` 7/30 starts the hand's turn to the next gun. `k_sidearm_swing_back_end` now times only the left hand. `hand_follow_test` passed with exactly these values in probe `sidearm-ring-4`.
  - The critic's sword put-away was a graze (0 mm), not a cut; the real cut was the put-away to a tube gun (14 to 16 mm), now gone. The palm still brushes the resting gun by up to 6 mm at about 47 to 49 ms (accepted by Benjamin).
  - Art-critic shots: draw `switch:1@100`, ring visible at 120, gone at 130. Put-away `switch:0@300`: 330 the open hand waits while the gun swings back, 340 the gun almost down, 350 at rest without a ring. Tube case `--weapons sword,pistol,chaingun_s --do switch:1@100 --do switch:2@300 --at 330,340,350,360`.
  - Please file one issue for SA-6b with the plan's "Out of scope / follow-ups" list: a ring that reads at rest, the held ring crossing the hand, the open thumb cutting the shotgun and thumper, the resting-gun brushes (put-away and the settled small-tube hold), the folded wrist crossbows.
  - Lesson for the planner: a hand-over plan must measure the hand boxes against the gun's parts, not only the body and arm capsules.

## Plans written

- SA-1a: `PLAN-sidearm-pistol-numbers.md` (ready, normal). P-WPN-84.
- SA-1b: `PLAN-sidearm-revolver.md` (ready, normal). P-WPN-85.
- SA-1c: `PLAN-sidearm-heavy-bullet.md` (ready, normal). P-WPN-86.
- SA-2: `PLAN-sidearm-envelopes.md` (ready, normal). P-WPN-87. Probe `sidearm-envelopes-2` (BASE `ea1d20d`, pistol as stand-in): no hard failure, no residual inside [-30, 30], support intervals unchanged; light pistol shifts heavy gun-share residuals, the revolver geometry adds light cover residuals at -85/-80. Needs SA-1b and SA-3.
- SA-3: `PLAN-sidearm-support-hand.md` (ready, normal). P-ARM-72. Also gives the left hand a turn off the support on a side-arm put-away (it jumped; `hand_follow_test` 240 Hz caught it in probe `sidearm-envelopes-2`'s control run) and lists the six existing test targets that change. Probes `sidearm-support-1`, `-2`: light and medium get support intervals, heavy none (its left arm enters the body by up to 2 mm at every pitch from -65 up and meets joint limits at -70..-45; for SA-4 to fix). Cover (`sidearm-support-3`, the round `-2` cover and test claims were wrong, measured without the rows compiled in): look-down cover rises (light -60 0.247 -> 0.296, medium 0.260 -> 0.322, medium gains five residuals at -65..-60, light loses thumper -75), nothing inside [-30, 30], no hard failure. With the support rows in, the common baseline of later side-arm probes reads light "residuals 2", medium "residuals 5", heavy "residuals 14".
- SA-5: `PLAN-sidearm-models.md` (ready, art-ultra). P-WPN-88. Probe `sidearm-models-1` (BASE `6b935bd`; control C = SA-2's envelopes on main, P = C plus the parts):
  - Fist overhang below the grip: light 11, medium 20, heavy 29 mm.
  - P vs C: no hard failure, no residual inside [-30, 30], steady rows byte-identical.
  - The tests that change are listed in the plan.
  - Main's baseline at `6b935bd` (merged support hand, revolver): light 2 residuals, medium 6, heavy 17.

- SA-4: `PLAN-sidearm-hold.md` (ready, high). P-ARM-73 (free; the next arm step is P-ARM-74). Probes `sidearm-hold-1` to `-10`:
  - `-1`: wrist baseline;
  - `-2` to `-6`: rule and row searches;
  - `-7`: integration;
  - `-8` to `-10`: the light row repair. Its rows, intervals, residual counts, hash and expected test changes come from `-10` stage 2 (BASE `3290b47`).
- SA-4b: `PLAN-sidearm-hold-medium.md` (ready, normal). P-ARM-75 (the next arm step is P-ARM-76). Probes `sidearm-hold-11` to `-16`.
  - Rows: round 12's keys -60..+60 with keys -89 and +89 kept from today (probe `-16`).
  - Residuals 421 -> 412; steady rows unchanged.
  - Hash `0x7249197e28d0c224` (BASE `065af40`).
  - The 8 airborne cases go through `heldArmRecordedDeviation`.
- SA-7a: `PLAN-sidearm-reload-pose.md` (ready, normal). P-ARM-76. Probes `sidearm-reload-1` to `-6`; bands from `-6` (BASE `019caa6`).
- SA-7b: `PLAN-sidearm-reloads.md` (ready, normal). P-ARM-77. Paths from `-4` to `-6`.
- SA-6: `PLAN-sidearm-ring-link.md` (ready, normal). P-ARM-78 (the next arm step is P-ARM-79). Probes `sidearm-ring-1` (pin depths, arc into the link hand, BASE `690a4f0`) and `-2` (arcs into the held grip and into a wrist-straightened hand, both rejected).
- Elbow pop (ISSUE 26-11-28-07): `PLAN-left-elbow-ready.md` (ready, normal). P-ARM-74. Probes `elbow-pop-1` to `-4`. The fix is the left ready share with settled eased share `max(0, 1 - 2w)`, plus a residual regeneration. Green at BASE `065af40`; kernel hash unchanged.

## Out of scope / follow-ups

- `weapon_geometry.hpp` mixes the sim-visible envelope with the drawn parts (1334 lines, 618 dependents): every drawn-part change rebuilds the sim. Splitting the parts into a leaf header of their own is an architecture follow-up for the developer, not part of this series.
- A sound of its own for the heavy bullet (SA-1 reuses the light bullet's cue unless the developer asks).
- The hand-carry raise (ISSUE 26-11-08-01) gets longer with the 50 ms draw but is not addressed.
- ISSUE 26-11-04-04 (a) (crossbow limbs capped by the light side-arm hold): may profit from SA-4, not a goal.

## Handover

- 2026-11-27: runway written with decisions 1 to 11; SA-1a, SA-1b, SA-1c written ready (decisions 12 to 15). Playtest IDs used: P-WPN-84..86 (P-ARM-71 is taken by `PLAN-handover-large-hang.md`; the next arm step is P-ARM-72).
- 2026-11-27, later: Benjamin away, the orchestrator runs the series unattended and talks through `## For the orchestrator` only. SA-3 written ready (decision 18, probes `sidearm-support-1`, `-2`). Decisions 16, 17 (SA-2 geometry) taken by the planner. Probe `sidearm-envelopes-1` launched (pistol as stand-in for the light pistol envelope, variant L, and the revolver geometry, variant R, on top of the support patch: hold report, support intervals, tests). Next action: read `generated/probe/sidearm-envelopes-1/output.txt`, apply its decision rules, write `PLAN-sidearm-envelopes.md` (SA-2; also generalise the magazine placeholder to the reloading weapon's trigger box, re-run the support search, regenerate residuals; kernel hash). Then SA-5 (models, art-ultra), then SA-4's wrist probe.
- 2026-11-28: SA-3 corrected (cover from `sidearm-support-3`, put-away rule and six expected test changes from `sidearm-envelopes-2`'s control run); SA-2 written ready from `sidearm-envelopes-2`. Lesson for later probes: give a sanity line that proves table data is compiled in (a static_assert on a row), not only tool output. Next action: SA-5 `PLAN-sidearm-models.md` (art-ultra): read `modelling/weapon/weapon_geometry.hpp` `weaponParts` and the part shapes, `render/entity_effects.cpp` `addWeaponPart`, the 2D `drawWeaponPartRect`, `animation/weapon_parts.hpp`, `render/visuals.hpp` weapon colours, the scene viewer's weapon flags (`tools/scene_viewer/scene_script.hpp`), ISSUE 26-09-29-03 (d), 26-11-04-04 (c), nit 26-11-14-12; then the SA-4 wrist probe (wrist angles of today's side-arm holds per suit and pitch; the heavy's 2 mm left-arm overlap with the support).
- 2026-11-28, later: SA-1a, SA-1b, SA-1c and SA-3 merged; SA-2 with a coder.
  - The revolver colour was settled in SA-1c: it is the heavy bullet's.
  - SA-5 was written ready from probe `sidearm-models-1` (decision 19).
  - Next action: SA-4 `PLAN-sidearm-hold.md` (pair high), in this order:
    1. Wrist probe on main after SA-2 (or with SA-2's `probe-C.patch` from `generated/probe/sidearm-models-1/` as a stand-in): today's side-arm hold wrist angles per suit and pitch -89..89 every 5. Measure the forearm direction in the hand frame (deviation about the gun's right axis, flexion about its up axis), plus how far forward the grip sits from the shoulder.
    2. The heavy's left-arm overlap with the support (k_limb ≤ 2 mm from -65 up, k_limits at -70..-45).
    3. ISSUE 26-11-28-07: the heavy left elbow pop on a switch from a side arm into a steadied tube gun.
  - Read for it: `tools/arm_layout/hold_search.cpp` (hard rules, objective, `k_hold_search_budget`), `animation/held_arm_model.cpp` (violation kinds), `modelling/suit/hold_table.hpp` (`k_hold_curves` side rows), `animation/steady_hold.hpp` `supportHandTarget`, ISSUE 26-11-28-07, ISSUE 26-11-04-04 (a).
  - Propose the wrist bound from the probe. Benjamin is away, so the planner decides it and records it as a decision.
  - Probe lesson kept: give a sanity line that proves table data is compiled in.
- 2026-11-28, SA-4 in progress (SA-2 and SA-5 merged; HEAD `9fd3a5f`):
  - Probe `sidearm-hold-1` (BASE `9fd3a5f`, no fixes, sanity passed): today's right wrist in the settled side-arm hold.
    - Measure: `d = unit(wrist - elbow)` in the hand frame, `f` = barrel, `u` = gun right, `n = cross(u, f)` = gun up. Deviation `atan2(d.n, d.f)` (+ ulnar), flexion `atan2(d.u, d.f)` (+ flexion, - extension).
    - Light pistol at 0: deviation +70.8, flexion -73.7, reach 0.538. At [-60, 60] every suit sits at deviation +46..+86, flexion -61..-86: the arm folds to about 0.53 of its reach and the forearm comes up from out and below. Small and medium classes are as bad (total up to about 100 degrees); a follow-up, not SA-4.
    - Heavy support, forced on: the left hand touches the right hand (`bodySelfOverlaps` depth 2.0 at lattice 2) at every pitch. At -45 and below the left upper arm, elbow and forearm also enter the chest and abdomen (up to 23 mm at -60). Margins are positive everywhere (32 to 139 mm). The limits fail everywhere except -30, but the anatomy is ok, so they are greenlit wherever no trunk overlap exists.
  - Decision 20 (planner): ISSUE 26-11-28-07 (heavy left elbow pop into a steadied tube gun) leaves SA-4 for a small plan of its own after SA-4. It is a `human_arm_pose.cpp` rule unrelated to the hold rows, and SA-4 changes its starting pose (the heavy gains a support). SA-4 stays in `tools/arm_layout` plus the hold and steady data, plus one support-clearance constant in `steady_hold`.
  - Probe `sidearm-hold-2` launched. It adds two hard rules for the side-arm class to the hold search:
    - wrist: |flexion| <= 15, deviation in [-10, +20] at |pitch| <= 60;
    - support: margin >= 50 mm at |pitch| <= 30.
    It searches from today's rows (T) and from an analytic straight-wrist seed (A). The heavy gets a 4 mm support-hand clearance and provisional support rows [-40, 80]. Next: read `generated/probe/sidearm-hold-2/output.txt` and apply its rule (a variant with `hard 0` on all suits wins, then fewer residuals). Round 3 then pastes the chosen rows, re-runs `search --steady` for every suit and the full tests (breakage list).
  - Probe `sidearm-hold-2` result (BASE `9fd3a5f`, no fixes, sanity reproduced +70.8/-73.7): no variant reaches `hard 0`.
    - Seed A (forearm along the barrel, 0.9 of reach, elbow toward the gun's down) drops the gun about 240 mm below the shoulder: gun share 0 in the whole strict band. The light's left hand falls 28 to 50 mm short of the support margin, and the right arm leaves its limits.
    - Seed T (today's rows, 30 s search) reaches wrist about 17/-18 at the light's level aim, but only by turning the barrel 14 to 20 degrees off the aim. The depth weighs a wrist degree like an aim degree. In SA-4's search the aim excess must outweigh every other term, so the barrel is never traded.
    - Geometry: at shoulder height with 0.95 of reach the elbow still bends 37 degrees, so a forearm parallel to the barrel needs the bend horizontal (elbow inward). The comfort zone (15/20/10) is probably infeasible together with gun share, support reach and the limits.
  - Probe `sidearm-hold-3` launched on `sidearm-hold-2/probe.patch`. A feasibility grid per suit and key -60..60 of hand-built keys: reach 0.80..0.95 × bend direction -90..90 × target deviation -10..40 × flexion -40..20. It reports which wrist angles keep every other hard rule (`MAP`, `BEST`, `NONE` lines). Rule: the smallest wrist box (grid levels) with a `nonwrist 0` config at every suit and key becomes the bound; the `BEST` keys become the analytic seed of SA-4's search.
  - Probe `sidearm-hold-3` result (no fixes, sanity passed, rebuilt-key error 0.34 degrees, 33 s):
    - At level, +30 and ±60 every suit has keys that keep every other hard rule, with the wrist about 10..20 ulnar and 0..-20 flexion.
    - At -30 the light needs about 30 ulnar, the medium 40/-40, and the heavy has none: extended arms bring the gun onto the view axis, the hands cover it (gun share), and the left hand falls short.
    - Several best keys put the grip up to 16 cm left of the capsule axis (no lateral rule in the grid): a right-handed gun drawn left of the crosshair. SA-4 adds `grip.right >= 0`.
  - Decision 21 (planner; Benjamin away): the wrist bound depends on pitch. Ulnar deviation and |flexion| at most 20 degrees at pitch >= 0, widening linearly to 45 at -30 and staying 45 down to -60; radial deviation at most 10; no wrist rule beyond ±60. Today's rows sit at about 75. Inside the search the wrist is its own tier, after the unyielding failures and yields and before the depth, so the barrel is never traded for it.
  - Probe `sidearm-hold-4` result (no fixes, sanity passed): every suit still has hard failures (light 63, medium 22, heavy 98, mostly wrist). The grid picked each key's elbow bend direction on its own (light: out at -60 and +30, in at 0). The linear interpolation of grip and pole between such keys breaks the wrist between keys (-15, +15). Every key hit the 30 s budget.
  - Decision 22 (developer, 2026-11-28): the side arm sits centred in a two-handed stance, the gun at the bottom centre under the crosshair and never left of the body axis (grip `right >= 0`).
  - Decision 23 (developer, 2026-11-28; replaces decision 21's numbers): wrist bound 30 degrees (ulnar and |flexion|) at pitch >= 0, widening linearly to 45 at -30 and staying 45 down to -60; radial at most 10.
  - Probe `sidearm-hold-5` launched on `sidearm-hold-4/probe.patch`: one elbow bend direction per suit shared by the keys -60..60 (13 tried, scored over the whole curve at every check pitch), reach, deviation and flexion per key, then a 120 s search. Rule: `hard 0` on every suit means round 6 integrates the curve (paste, `search --steady`, full tests).
  - Probe `sidearm-hold-5` result (no fixes, sanity passed, 437 s):
    - Light: shared bend +30 (elbow out-down). After a search (87 s) the report reads `hard 0`, residuals 0, wrist deviation -1.0..+38.9, flexion -32.6..+4.5 in [-60, 60] (at level +21.1/+4.5), support min 50.2 in [-30, 30]. These rows go to SA-4: `generated/probe/sidearm-hold-5/output.txt`, `CURVE G light`.
    - Medium (hard 77) and heavy (hard 59) fail. A centred pistol about 600 mm out shows under 0.8 % gun share at level and up, and sinks out of view looking up. The heavy's left hand cannot reach the support at -30 and -45 (margin -158). One shared bend is too strict for the medium at -30.
  - Decision 24 (developer, 2026-11-28): if medium and heavy still fail after one more round, SA-4 is split. SA-4 ships the wrist rule (for the suits whose rows were re-searched), the light rows and the heavy's support clearance. SA-4b gets the medium and heavy rows.
  - Probe `sidearm-hold-6` launched on `sidearm-hold-5/probe.patch`, medium and heavy only: the bend may change by at most 30 degrees from key to key, every such sequence (about 6,000) is scored over the whole curve, then a 240 s search. Rule: a suit at `hard 0` joins the light in the integration round (round 7); otherwise decision 24 applies.
  - Probe `sidearm-hold-6` result: medium reaches `hard 8` (all gun share), heavy `hard 80`. Decision 24 applies: SA-4 ships the light only; medium and heavy rows go to SA-4b (`PLAN-sidearm-hold-medium-heavy.md`, not written; start from `generated/probe/sidearm-hold-6/output.txt`, medium `CURVE G`).
  - Probe `sidearm-hold-7` (BASE `3290b47`): integration of the light rows. The hold report reads `hard 0` on every suit and class; light side residuals 2 -> 0, medium 8 -> 11, heavy 18 -> 18 (421 entries). Side-arm support intervals:
    - light: pistol and wrist crossbow -40..80, the other five -70..80 (thumper -70..85);
    - medium: unchanged;
    - heavy: all seven -40..35. The 4 mm gap closes ISSUE 26-09-19-01 (h).
    Kernel `0xef993b0f32a3d353` (on that tree). Five failing targets:
    - support_hold_test (gap, heavy now supported) and held_arm_model `TheHeavySuitListsNoSideArm`: expected;
    - kernel hash: expected;
    - hold_table_test: barrels 2.02 degrees off the aim at -30 and 0. The search used the barrel inside its aim-error rule to lower the wrist tier.
    - body_no_clip A7 / held_arm_model A4: the light's extended arm enters the abdomen and pelvis airborne at -45.
  - Probe `sidearm-hold-8` launched on `sidearm-hold-7/probe.patch`. It clamps the light barrels to 1.9 degrees and tries 60 shifts of keys -60 and -30 against the barrel promise, the hold report, A4 and A7. The clean best is pasted, the light intervals and residuals regenerated, and every test re-run. Its output is the plan's data.
  - Probe `sidearm-hold-8`: a 1.9-degree barrel clamp leaves 5 barrel failures between keys. Shifting keys -60 and -30 together clears A4/A7 but breaks the hold report (hard 21 and up), because key -30 governs the support, gun-share and cover band.
  - Probe `sidearm-hold-9`: a 1.5-degree clamp clears the barrel promise (hard 0). Key -60 alone shifted right 120 clears A4/A7 but breaks reach at 7 samples. (90, -30, 30) keeps reach but leaves A4 4 / A7 2.
  - Probe `sidearm-hold-10` launched: a narrow grid of key -60 shifts (right 90..150, forward -120..0, up 0..90) with clamp 1.5, then stage 2 (paste, light `--steady`, residuals, every test). `PLAN-sidearm-hold.md` is drafted and waits for its numbers.
  - (Superseded) Probe `sidearm-hold-4` launched on `sidearm-hold-3/probe.patch`. It picks a grid-seeded key per key pitch -60..60 (grip `right >= 0`, finer grid), then runs a 30 s search with the wrist tier and the lateral rule, and reports `SUMMARY G` per suit. Rule: `hard 0` and `wrist 0` on every suit means the rows go into the plan and round 5 integrates them (paste, `search --steady`, tests).
- 2026-11-28, evening: SA-4 written ready (decisions 20 to 24, probes up to `sidearm-hold-10`). Next actions, in order:
  1. SA-4b `PLAN-sidearm-hold-medium-heavy.md`. Start from `generated/probe/sidearm-hold-6/output.txt` (medium `CURVE G`, hard 8, all gun share at +15..+30 and -30..-60) and from the probe method:
     - an analytic key grid per pitch;
     - a bend direction changing at most 30 degrees between keys;
     - then the search;
     - then a hand repair for airborne A4/A7 at -45 by shifting key -60 alone, and a 1.5-degree barrel clamp.
     The medium's gun share at a centred far stance is the blocker; ask Benjamin whether the side-arm gun-share floor may drop before probing further (he chose the split over lowering it so far). The heavy also needs its left support reach at -30.
  2. The elbow-pop plan for ISSUE 26-11-28-07 (small, `human_arm_pose.cpp`), after SA-4 lands.
  3. SA-7 (reloads), then SA-6 (ring link, needs SA-4's held pose).
  Probe lessons:
  - give a sanity line that reproduces the previous round's numbers;
  - patches stack (`probe.patch` of round N applies on round N-1's base); round 10's is cumulative against BASE.
  - The hold search must not trade the barrel: the wrist is a separate tier.
- 2026-11-28, night: SA-4 merged. Benjamin present: decisions 25 (side-arm gun floor 0.003) and 26 (the heavy keeps its rows; SA-4b is the medium only).
  - Probe `sidearm-hold-11` (BASE `0cfb6cb`, no fixes, S1/S2 passed).
    - Rule change: `k_hold_side_arm_gun_min`, `holdGunMin(cls)` in every gun-share test of `hold_search.cpp` and `search_main.cpp`, `holdWristRuled(medium)`.
    - Today's medium rows fail the wrist rule at 175 samples (deviation +46..+83).
    - Probe 6's medium `CURVE G`, as seed: hard 0 at the new floor (gun share at least 0.0035), barrel 3, A4 20/4, A7 24/2 (below/above level).
    - After the 1.5-degree clamp and a key -60 grid (best (-30, +30, +30)): barrel 0, hard 0, residuals 2, A4 12/4, A7 6/2. Not clean, so no stage 2.
  - Launched:
    - `sidearm-hold-12`: lists the failing cases, then a coordinate descent of grip and pole shifts over keys -60..+60; stage 2 if clean.
    - `elbow-pop-1`: per-suit first-tick left elbow jump on a switch into a steadied tube gun, the ready pose against a two-bone solve with the default or the ready hint, and the eased-edge jump across steady/support interval ends.
  - Probe `sidearm-hold-12` (rounds 11+12 patch, no number-moving fix, sanity passed):
    - The failing cases of round 11's curve are all airborne at 40000 mm/s with the pistol and wrist crossbow: the right arm out of its limits, plus abdomen against upper arm 0.9..4.5 mm or chest against elbow 2.2 mm.
    - A descent of grip and pole shifts over keys -60..+60 (466 evaluations) reached barrel 0, hard 0, residuals 1, A4 8/0, A7 2/0.
    - The 8 left are airborne at pitch -45, 40000 mm/s, directions 135 and 225, pistol and wrist crossbow, laser on and off: right-arm limits, and 2.3 mm abdomen against upper arm in the two direction-225, laser-off cases.
    - Its `CURVE` is the SA-4b row set.
  - Probe `sidearm-hold-13` (BASE `10ad882`): 452 of 3024 key -60 grip and pole shifts clear the 8 cases, but none of them improves the full evaluation. No clean curve.
  - Decision 27 (developer): SA-4b ships round 12's rows. The 8 cases become a recorded exception in held_arm_model A4 and the A7 no-clip test, with an issue filed. Probe `sidearm-hold-14` integrates them: paste, medium `--steady`, residuals, full tests, hash.
  - Probe `elbow-pop-1` (BASE `0cfb6cb`, no fixes, sanity passed):
    - The ready left arm against a two-bone solve toward its own ready target: elbow off by 144.7 / 158.2 / 172.1 mm (light / medium / heavy) with the default hint, 1.3 / 1.4 / 1.5 mm with `readyElbowHint`.
    - The first tick of a switch from the ready pose into a steadied tube gun (from a side arm below its support row, or from an empty slot) pops by that amount on every suit.
    - So does a settled hold at the ends of the steady and support intervals, where the weight leaves 0.
  - Probe `elbow-pop-2` (BASE `10ad882`): the "left ready share" rule. Every left target carries `r` (1 the ready target), `r` is linear in every turn or blend, and the solved left arm bends toward `blendedHint(readyElbowHint, H, 1 - r)`; in the settled eased band `r = 1 - w`.
    - Every pop drops to 1.5 mm or less.
    - The settled eased band breaks three targets: A4 with 7 left-limit violations at the `w = 1/2` cases, `held_search_test` (light steady intervals), and `hold_search_test` (23 cover residuals).
    - `elbow-pop-3` launched: variant A `r = max(0, 1 - 2w)`, variant B `r = 0` in the settled band.
  - Probe `sidearm-hold-14` (BASE `8105fbc`): integration of round 12's rows.
    - Steady intervals unchanged. Residuals 421 -> 406: medium side 11 -> 1, heavy side 18 -> 13 (the floor).
    - Hash `0x7249197e28d0c224`.
    - Failures:
      - the 8 A4 and 2 A7 exception cases;
      - `support_hold_test` medium-pistol easing (reach now releases before the row end);
      - three `hold_search_test` expectations of the old rule set (wrist-ruled set, medium measures the wrist, matrix floor `k_hold_gun_min` -> `holdGunMin(cls)`);
      - `weapon_pose_test` vertical-up fallback heading (key +89 barrel sideways -7);
      - `HoldContinuityTest` at -88 (key -89 barrel sideways -17: revolver 41 mm, thumper 33 mm, bound 30).
  - Probe `sidearm-hold-15`: barrels +-89 set to `{0, 18, +-1000}`. Key +89 fixes `weapon_pose_test`. Key -89 fixes the continuity but breaks the right-arm limits at -89 for all seven medium side arms (hard 7, A4 +14).
  - Probe `sidearm-hold-16` launched: a grid of key -89 barrels plus today's key -89, scored on hard, A4/A7 and the continuity (below 28 mm), then stage 2.
  - Probe `sidearm-hold-16`: of 28 key -89 barrels, only today's key -89 keeps hard 0, A4/A7 at the exception and the continuity (17.4 mm). Integration is green apart from the expected test changes; residuals 412; hash unchanged from probe 14.
  - Probes `elbow-pop-3` and `-4`: variant A (`max(0, 1 - 2w)`) fails only on stale heavy cover residuals; it is green with them regenerated (BASE `065af40`).
  - Written ready: `PLAN-left-elbow-ready.md` (P-ARM-74) and `PLAN-sidearm-hold-medium.md` (P-ARM-75). The SA-4 notes are folded into SA-4b: the smoke-test assertion is dropped, the slack sentence rephrased.
  - Next action: SA-7 `PLAN-sidearm-reloads.md` (pistol magazine path, revolver drum ejection, ISSUE 26-11-28-10), then SA-6 `PLAN-sidearm-ring-link.md`. Both after SA-4b's held pose is settled; planning may start now.
  - Leftover probe worktrees (the sandbox could not remove them): `agent-ac38cc2d820df7b30`, `agent-ac2d4a83dc8ee35ea`, `agent-ae852f5c2bb9718ca`, possibly `agent-a32e8bdb663626b05`.
- 2026-11-28, late: SA-4b and the elbow plan merged; SA-7 planned (decision 28).
  - Probe `sidearm-reload-1` (BASE `67801b6`): in today's held pose the left hand misses the seat at many pitches (light 66/179, medium 75, heavy 21). Benjamin chose "the gun comes in".
  - Probes `-2` and `-3`: a free reload-pose search in the hold frame found nothing at first; the diagnostics showed the path, not the pose, was binding. The level hold reaches the seat on every suit.
  - Probes `-4` to `-6` (BASE `019caa6`): SA-7b's paths and the per-suit bands.
  - Written ready: `PLAN-sidearm-reload-pose.md` (SA-7a, P-ARM-76) and `PLAN-sidearm-reloads.md` (SA-7b, P-ARM-77).
  - Lesson: a search probe prints its rejection reasons per criterion from the first round (round 2 cost a round for lack of them). A clearance check must not test a state the shipped model already has (round 5's magazine inside the fist).
  - Next action: SA-6 `PLAN-sidearm-ring-link.md`. Read `animation/sidearm_hand.hpp` (`sidearmSnapPose`, the shares `k_sidearm_*`), `animation/forearm_mount.hpp`, `modelling/suit/forearm_mounts.hpp` (pin and strap sections), ISSUE 26-10-26-07, -08 and -11. It needs a probe of the pin construction and the arc's clearance.
- 2026-11-29: SA-7a and SA-7b merged; SA-6 planned (decision 29).
  - Probe `sidearm-ring-1`:
    - depth share 0.5 keeps a 14 mm back bar 7.7 mm or more inside the core forearm (1.0 leaves it by up to 20 mm);
    - the arc into the forearm-fixed link hand is clear everywhere (today's arc reaches 27.7 mm into the forearm);
    - the posed wrist lies up to 1.5 mm from the bone-carried rest wrist.
  - Probe `-2`: arcs into the held grip (28.2 mm) or into a wrist-straightened hand that keeps its roll (31.4 mm) cut the forearm. Only an arc end fixed to the forearm clears.
  - Lesson: a probe whose decision rule names a variant must also measure the variant that isolates each factor. Round 1 changed pin and hand-over together, so round 2 was needed to tell which one cleared the forearm.
  - Next action: the series' remaining open items are follow-ups. Decision 26's heavy side-arm stance (the heavy keeps today's rows, its support band -40..35) could become SA-4c if Benjamin wants it; ISSUE 26-11-29-01 (first-person reload view) waits for his decision.
- 2026-11-29, later: SA-6's first fix round drew two art-critic blockers.
  - Probe `sidearm-ring-3` (BASE `a3a5945`): no stadium width clears the gun at rest; the held ring crosses the heavy's hand; the put-away to a tube gun cuts the pistol 14 to 16 mm; the open thumb cuts the shotgun and thumper.
  - Probe `-4`: arc back ending at 3/10 with the hand leaving at 7/30 (V2) removes the cut, leaving a brush against the resting gun of up to 6 mm. Benjamin accepted it (decision 30).
  - The plan is amended (step 4).
  - Next action: SA-6b once the orchestrator has filed its issue. It needs Benjamin first on how a ring can read at rest (pin beside the gun, or a different attach point), then probes of the hand boxes against the gun's parts.
- Superseded next action of the first handover entry: plan SA-3 (support hand; needs a probe over real poses: left-arm reach and joint limits to a support point on the right hand, every suit, pitches -89..89 every 5 degrees, zero and airborne/skiing/crouched motion, current side-arm rows) and SA-2 (envelopes; decide the drum's bore placement with the developer first, then a probe of the muzzle move and residuals). Read first for SA-3: `animation/human_arm_pose.hpp` "Holds from c_class" and the `k_steady` target, `animation/steady_hold.hpp`, `animation/hand_follow.hpp`, `animation/human_arm_types.hpp` (`HandHold`, `HandGrip::k_cradle`), `animation/joint_limits.hpp`, `app/hand_pose_test.cc` and `app/human_arm_pose_test.cc` for how poses are sampled in tests.
