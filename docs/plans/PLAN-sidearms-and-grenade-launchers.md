# PLAN-sidearms-and-grenade-launchers: a slim launcher shell for the thumper and the grenade launchers, rounded launcher boxes sized to it, and a pistol-sized ball launcher inside every rule

Status: ready
High pair: no (one new projectile body drawn like the bolt, three geometry rules, removed exemptions, regenerated residual and interval tables)
Backlog source: the developer's request in the planning session (2026-10-19), quoted:
> * Ball launcher model shall be minimized to a roughly pistol-sized cylinder with handle; it does not fit the ball, but it always pops up as blocker regarding sizes and is really just a dev tool
> * The box of all grenade launching guns shall be remodelled like the mortar: with rounded corners
> * The thumper shall get a special treatment: minimize the box size so it barely just holds the projectile (tall to the dev while planning if this is already the case)

Concept sources:
- `guidance/unbound - numbers - weapons.csv` and `guidance/unbound - weapons - public summary.csv`: the thumper ("sidearm grenade launcher") and the grenade launcher S/M/L rows. No number in them is touched; no `guidance/deviation-*.md` applies.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-19)

- G1 **The launchers get their own, slimmer round.** The planner reported that the thumper's cross-section already just holds its round: 70 mm radius plus the 5 mm bore wall. Its round is the hand grenade's body (`k_grenade`, 70 mm). The developer's answer: the launchers (thumper, grenade launcher S/M/L) fire a cylinder of 40 mm radius and 210 mm length. The thumper is sized to that round plus its trigger box ("bore + trigger box realistically"). The other launchers may get slightly smaller with it. Hand grenades and mines keep `k_grenade`.
- G4 **Grenade launcher sections: 100, 120 and 140 mm** (S, M, L), square, lengths unchanged. With G4 the developer approved the plan.
- G2 **Every grenade-launching gun's box gets rounded long edges like the mortar's:** thumper, grenade launcher S/M/L (the mortar already has them).
- G3 **The ball launcher becomes a pistol-sized cylinder with a handle.** It no longer fits its ball (a dev tool). Every exemption it holds only because of its size is removed: hold rules, held-arm model, tube stows, arm-slot gun set, body motion. It is checked like any side arm.

## Planner decisions

- P1 **The launcher shell, `ProjectileType::k_launcher_grenade`** (name `launcher_grenade`, display "Launcher Grenade"), appended before `k_count`:
  - physics: a 40 mm sphere, the same contact model as the bolt (a 40 mm sphere drawn as a long cylinder);
  - mass 1.2 kg, restitution 0.5 and air drag `1e-6 / mm` as `k_grenade` (flight, bounce and fuse behaviour unchanged except the smaller contact radius);
  - colour none (the payload's, as `k_grenade`), `affected_by_gravity` true, midair true;
  - drawn as a cylinder of radius 40 mm and half length `k_launcher_grenade_half_length` 105 mm along the velocity: `launcherGrenadePose`, the bolt's `boltPose` rule with these numbers.
  - The thumper and grenade launchers S/M/L switch their `projectile` to it. Payloads, behaviours, fuses, explosions, launch speeds, cooldowns and the rating are unchanged.
  - Wherever code branches on `k_grenade` for a fired grenade (trail window, bounce and fly-by sound, voice fly-by, `referenceWeapon`, the protector's target rule, `isSmall`), `k_launcher_grenade` takes the same branch, except the 3D head draw (P1's cylinder).
  - The legacy `GrenadeProjectile` class (`physics/projectile.hpp`, test-only) stays on `k_grenade`.
- P2 **Wire and replay.** A new `ProjectileType` and a sim change: `k_snapshot_format_version` 63 → 64 (old replays are refused, as with every bump). The kernel hash is re-pinned (its loadout contains a grenade launcher), in a commit that says why.
- P3 **Bore and boxes.** `drawnRoundRadius` of the launchers becomes 40 mm, so `weaponBoreHalfExtents` is `(45, 45)` by the existing single-bore rule (40 + `k_weapon_bore_wall`).
  - Thumper: the cross-section `(45, 45)` (above the side-arm grip floor 24). The half length `k_thumper_half_length` becomes 110 mm = the shell's half length 105 + the 5 mm wall. So the box is 90 × 220 × 90 mm (from 150 × 260 × 150) and holds the shell exactly with its wall; the 50 mm trigger box sits under it as on every gun.
  - Grenade launchers S/M/L (G4): half sections `k_grenade_launcher_half_section` 50, 60 and 70 mm, all above the 45 mm bore, so the boxes are `(50, 200, 50)`, `(60, 250, 60)` and `(70, 300, 70)` (from 75 mm half sections). The class lengths stay the size ladder; the sections now grow with size too. They are explicit cases of `weaponBoxHalfExtents`, not the class rule.
- P4 **One rounding rule.** `roundedCornerRadius(half_extents)` = `min(right, up) / 3`, rounded down to a multiple of 5 mm.
  - It gives the mortar's 50 mm unchanged (155 / 3 = 51.7 → 50) 15 mm for the thumper (45), and 15, 20 and 20 mm for grenade launchers S, M and L (50, 60, 70).
  - `weaponParts` of the thumper and grenade launchers S/M/L, like the mortar's, is one `k_rounded_box` filling the envelope with that corner radius. `k_mortar_corner_radius` is replaced by the rule (the value stays 50).
  - Every checker keeps treating `k_rounded_box` as its box (already the case).
- P5 **The ball launcher's body.**
  - `weaponBoreHalfExtents(k_ball_launcher)` = the side-arm grip floor `(24, 24)`, its muzzle, not its 150 mm ball.
  - So the class rule gives the pistol's envelope `(24, 156, 24)`, a 48 mm × 312 mm cylinder. `weaponParts` = one `k_cylinder` filling it. `weaponGripHalfExtents` = the envelope.
  - The trigger box under the grip, drawn for every gun, is its handle. The muzzle is the front face centre.
  - The constants `k_ball_launcher_muzzle_radius`, `k_ball_launcher_rear_radius` and `k_ball_launcher_half_length` and their special cases are deleted. The ball still spawns at the muzzle (its 150 mm sphere larger than the gun, by design).
- P6 **Exemptions removed (G3).** Every skip of `k_ball_launcher` that exists because of its size goes, with its Doxygen sentence:
  - `held_arm_model.cpp` (2), `arm_layout.cpp` (2), `tube_layout.cpp` `tubeSlotGuns`, `tools/arm_layout/hold_search.cpp` `holdGunSet`;
  - `tools/arm_layout/tube_search.cpp`'s extra ball-launcher entry (it becomes a regular tube gun);
  - the docs in `arm_layout.hpp`, `held_arm_model.hpp`, `body_motion_drive.hpp`, `steady_pitch.hpp`, `suit_geometry.hpp`, `tube_arms.hpp`, `tube_search.hpp` and `kinematics/weapon_pose.hpp`.
  - Kept: the rating exemption (`weapon_rating.hpp`, a dev tool, not a size reason), its sound family, the tutorial's use, `ProjectileSpawn`'s default.
  - The coder runs `grep -rn 'ball_launcher\|ball launcher'` and lists every remaining hit with its reason in the run log.
- P7 **Regenerated tables** (their tests require them to match exactly):
  - `k_hold_cover_residuals` for every suit and the side-arm, small, medium and large classes (`search --hold --suit S --class C --report`);
  - the steady intervals for every suit (`search --suit S --steady`; the ball launcher gains entries on small and medium carriers, the launchers' entries may move);
  - the tube residual report (`search --tubes --report`).
  - Hold curves, tube keys and suit geometry are not re-searched. If a gate fails, the stop conditions apply.
- P8 **Issues.** The coder trims or deletes:
  - 26-09-29-03: (c) deleted (no muzzle disc); (d) trimmed to the pistol's plain bar; (e) deleted (the thumper's length is now its shell plus wall, a rule rather than an exception);
  - 26-09-30-13 (c): the ball-launcher sentence;
  - 26-10-19-02 (c): deleted (the ball launcher is a tube gun);
  - 26-09-03-21 (d): the thumper sentence updated to 110 mm.
  - Each item's code links go with it.

## Goal

The thumper and the grenade launchers fire a shell that looks like a launcher round, not a hand grenade, and their bodies shrink to fit it with the mortar's rounded look. The ball launcher stops being the one oversized cone every arm, tube and hold rule has to step around: it becomes a pistol-sized tube checked like any side arm.

## Scope

- In:
  - `k_launcher_grenade` (row, branches, 3D cylinder head, 2D as a swept capsule like every round); the four launchers firing it.
  - `drawnRoundRadius`, `k_thumper_half_length`, `roundedCornerRadius`, the launchers' rounded parts, the mortar's corner via the rule.
  - The ball launcher's bore, envelope, part, grip; removing its constants and size exemptions.
  - The snapshot version bump and kernel hash; the regenerated tables; the issue edits.
- Out:
  - Hand grenades and mines (`k_grenade` unchanged), any payload or tuning number, the boom blaster.
  - A capsule-shaped physics contact for the shell (it stays a 40 mm sphere, as the bolt).
  - The pistol's look (26-09-29-03 (d) remainder), mesh-mode weapon meshes.
  - Re-searching hold curves or tube keys.

## Current state

- Rounds:
  - `unbound/common/weapon/projectiles.hpp`: `k_grenade` (70 mm, 1.2 kg, restitution 0.5, drag `1e-6/mm`, colour none, midair) and `k_bolt` (40 mm sphere);
  - `weapons.hpp`: the thumper (`:91`) and grenade launchers S/M/L (`:330-361`) fire `k_grenade`, as do the arm throwables (`:443+`);
  - `ProjectileType` (`projectile_type.hpp`) ends `k_flag, k_shockwave, k_count`;
  - drawing: `render/bolt_pose.hpp` `boltPose` (cylinder 15 × 200 mm along the velocity) and `isBoltProjectile`; the 3D head branch at `renderer3d_impl.cpp:1774`;
  - the `k_grenade` branches: `render/visuals.hpp:142`, `audio/sound_cues.cpp:251,506`, `audio/voice.cpp:250`, `common/weapon/projectile_properties.hpp:63`, `physics/projectile.hpp:186` (legacy class).
- Wire: `k_snapshot_format_version = 63` (`src/unbound/sync/serialization.hpp:31`); kernel hash in `src/unbound/physics/kernel_identity_test.cc` (its loadout picks a grenade launcher by `isGrenadeLauncher`).
- Geometry (`unbound/modelling/weapon/weapon_geometry.hpp`):
  - `k_thumper_half_length` 130 (`:60`); the ball launcher's constants (`:64-66`), bore special case (`:217`), envelope case (`:360`), frustum part (`:412`), grip case (`:736`);
  - `k_mortar_corner_radius` 50 (`:77`) and `k_mortar_parts` (`:420`); the corner static rule (`:896`);
  - `weaponBoreHalfExtents` (`:213`), `detail::classRuleHalfExtents`, `weaponParts` (`:660`), `weaponGripHalfExtents` (`:735`);
  - `drawnRoundRadius` (`unbound/modelling/weapon/round_size.hpp:58`) reads the body's radius.
  - Today: thumper (75, 130, 75); grenade launchers (75, 200|250|300, 75); ball launcher (140, 100, 140) with a 140 → 50 mm cone; pistol (24, 156, 24).
- Ball-launcher skips: `held_arm_model.cpp:536,548`, `arm_layout.cpp:561,701`, `tube_layout.cpp:132`, `tools/arm_layout/hold_search.cpp:306`, `tools/arm_layout/tube_search.cpp:162`, and the docs listed in P6.
- Tables: `unbound/modelling/suit/hold_table.hpp` `k_hold_cover_residuals`; `unbound/modelling/suit/steady_pitch.hpp` `k_steady_pitch_intervals` (39 entries); `unbound/modelling/suit/tube_arms.hpp` residual notes; generators in `tools/arm_layout/search_main.cpp` (`--hold`, `--steady`, `--tubes`).
- Issues: 26-09-29-03 (c), (d), (e); 26-09-30-13 (c); 26-10-19-02 (c); 26-09-03-21 (d).

## Design

1. **Round** (`//unbound/common:weapon`):
   - the enum value and row (P1);
   - `k_launcher_grenade_half_length = 105 mm` beside the row, documented as the drawn length's half;
   - the four weapon rows' `projectile`;
   - the branch additions (P1) and `referenceWeapon(k_launcher_grenade)` = `k_grenade_launcher_m`.
2. **Draw** (`src/unbound/render`):
   - `launcherGrenadePose(p)`, a second function beside `boltPose` in `bolt_pose.hpp`, with radius `drawnRoundRadius` (40) and half length 105;
   - the 3D head branch draws an oriented cylinder from it;
   - 2D unchanged (a swept capsule of the round's radius).
3. **Geometry** (`weapon_geometry.hpp`): P3 to P5:
   - `roundedCornerRadius` constexpr;
   - `k_launcher_parts(type)` built per launcher from its envelope;
   - the ball-launcher cases replaced by the class rule with the bore exception;
   - the header's promise lists (`weaponParts` `\detail`, bore list) updated.
4. **Exemptions** (P6) in animation, modelling and tools.
5. **Tables** (P7) regenerated and pasted.
6. **Wire** (P2).

### Public API sketch

```cpp
// unbound/common/weapon/projectile_type.hpp
// ProjectileType: (changed) gains k_launcher_grenade before k_count: "the launchers' shell (thumper,
//   grenade launcher s/m/l): a 40 mm contact sphere drawn as a 40 x 210 mm cylinder".

// unbound/common/weapon/projectiles.hpp
/// \brief Half the drawn length of the launcher shell (`k_launcher_grenade`), along its flight.
inline constexpr MilliMeterI32 k_launcher_grenade_half_length = 105 * mm;

// src/unbound/render/bolt_pose.hpp
/// \brief The drawn launcher shell for `p`: centre the position, `axis = normalize(velocity)`
///   (world +x below 1 mm/s), `radius_mm = drawnRoundRadius` of its weapon (40), `half_length_mm =
///   k_launcher_grenade_half_length`. Pure; the caller asks only for `k_launcher_grenade` rounds.
[[nodiscard]] BoltPose launcherGrenadePose(unbound::ProjectileState const& p);

// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief The thumper's half length: its shell's half length plus the bore wall,
///   `k_launcher_grenade_half_length + k_weapon_bore_wall` (110 mm), so the box holds the shell
///   end to end with the wall the bore keeps around it.
inline constexpr MilliMeterI32 k_thumper_half_length = /* 110 mm, derived */;
/// \brief The corner radius of a rounded box of `half_extents`: `min(right, up) / 3`, rounded
///   down to a multiple of 5 mm (the mortar's 155 -> 50, the thumper's 45 -> 15, the grenade launchers' 50 / 60 / 70 -> 15 / 20 / 20). > 0 for every
///   section of at least 15 mm. Pure, constexpr.
[[nodiscard]] constexpr MilliMeterI32 roundedCornerRadius(FrameOffsetMm const& half_extents);
// weaponBoreHalfExtents: (changed) k_ball_launcher -> k_weapon_side_arm_grip_min_half_section's
//   (right, up), its muzzle, not its ball; the launchers follow the single-bore rule with their
//   40 mm shell -> (45, 45).
/// \brief The grenade launchers' half cross-sections (right = up), S / M / L: 50 / 60 / 70 mm.
inline constexpr std::array<MilliMeterI32, 3> k_grenade_launcher_half_section{50 * mm, 60 * mm, 70 * mm};
// weaponBoxHalfExtents: (changed) k_thumper (45, 110, 45); k_ball_launcher by the class rule
//   (24, 156, 24); grenade launchers (50, 200, 50), (60, 250, 60), (70, 300, 70)
//   from k_grenade_launcher_half_section and their class lengths.
// weaponParts: (changed) mortar, thumper, grenade launcher s/m/l: one k_rounded_box filling the
//   envelope, corner_radius = roundedCornerRadius(envelope); ball launcher: one k_cylinder
//   filling the envelope.
// weaponGripHalfExtents: (changed) the ball launcher's special case removed (its envelope).
// Removed: k_ball_launcher_muzzle_radius, k_ball_launcher_rear_radius,
//   k_ball_launcher_half_length, k_mortar_corner_radius.
```

## Acceptance criteria

- A1 The thumper and grenade launchers S/M/L fire `k_launcher_grenade`; hand grenades and mines still `k_grenade`; every launcher's payload, fuse, explosion, speed and cooldown are unchanged.
- A2 A launcher shell hits as a 40 mm sphere and draws as a 40 × 210 mm cylinder along its flight in 3D.
- A3 Boxes: thumper (45, 110, 45); grenade launchers (50, 200, 50), (60, 250, 60), (70, 300, 70); each drawn as a rounded box with corners by the rule (thumper 15, launchers 15 / 20 / 20 mm); the mortar unchanged (50 mm by the rule).
- A4 The ball launcher is a (24, 156, 24) cylinder with the trigger box under it; no `k_ball_launcher` special case remains in geometry; no size exemption remains in animation, modelling or tools (the run log lists every kept hit and why).
- A5 Every gate that now covers the ball launcher and the slimmer launchers passes with the regenerated tables (hold matrix, held-arm model, arm layout, tube layout, body motion, steady intervals).
- A6 `k_snapshot_format_version` is 64; the kernel hash is re-pinned in a commit that says why.
- A7 The issue edits of P8 are made.
- A8 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- Projectile rows: `k_launcher_grenade` exists with radius 40 mm and the flight numbers equal `k_grenade`'s; the four launchers fire it; every arm throwable still fires `k_grenade` or `k_mine`.
- `launcherGrenadePose`: axis along the velocity (the +x fallback below 1 mm/s); radius equals `drawnRoundRadius` of a launcher; half length `k_launcher_grenade_half_length`.
- Branch coverage: the trail window, bounce cue, fly-by and protector target rule give `k_launcher_grenade` what they give `k_grenade` (one table-driven test per function).
- `roundedCornerRadius`: 50 for (155, _, 155), 15 for (45, _, 45), multiples of 5, `<= min(right, up) / 3`.
- Geometry: the A3 and A4 envelopes as relations:
  - the thumper's section equals its bore; its half length equals the shell's half length plus the wall;
  - the grenade launchers' sections equal `k_grenade_launcher_half_section` (each above the bore, increasing S to L); their lengths are their classes';
  - the ball launcher's envelope equals the pistol's;
  - each part as stated; the static corner rule holds; every part inside its envelope.
- `weaponBoreHalfExtents(k_ball_launcher)` equals the side-arm grip floor's section.
- The regenerated tables pass their exact-match tests; the ball launcher appears in `tubeSlotGuns`, `holdGunSet` and the held-arm cases.
- Smoke: a light fires the thumper at a wall 10 m away (the shell flies, bounces per its fuse rules, explodes as before); the heavy fires grenade launcher L; a light fires the ball launcher (the ball spawns at the muzzle and flies as before). Determinism across two runs.
- Must not be tested: colours, the exact residual values, pixel output.

## Playtest steps

1. Light with the thumper, third person side and first person: fire at a wall.
   - Correct: a compact rounded block in the hand, about a hand's length; a long slim shell flies out along its path.
   - Wrong: a fat sphere leaving the gun; the shell drawn sideways to its flight.
2. Medium and heavy with grenade launcher S/M/L: hold, stow on the tubes, switch, fire.
   - Correct: slim rounded boxes of three lengths, clear of the body and the tubes.
3. Light with the ball launcher in the side-arm slot, then in the arm slot.
   - Correct: a pistol-sized tube with a grip; the 30 cm ball pops out of the small muzzle (intended); no cone, no traffic cone behind the head.
4. Heavy with the mortar: unchanged rounded box.

## Sequencing

1. **Round (green).**
   - The enum value, row, branches, draw;
   - the four weapon rows switched;
   - the snapshot version bump and kernel hash re-pin; tests.
   - Builds alone (the geometry follows the 40 mm radius through `drawnRoundRadius`; the gates may fail until step 4, so the round and the geometry are one commit series run together through step 4 before pushing).
2. **Geometry (green after 4).** `roundedCornerRadius`, the launcher parts, the thumper length, the ball launcher's body; the header promises; geometry tests.
3. **Exemptions.** P6's removals and doc edits.
4. **Tables (green).** P7's regeneration; every gate green. This is the first point after step 1 where the whole tree is green, so steps 2–4 are one push.
5. **Issues and pictures.** P8; scene shots of the thumper, launchers and ball launcher for the art critic (any existing weapon-model script, e.g. the one behind 26-09-29-03's pictures).

Not parallel with any plan touching `unbound/common/weapon/`, `unbound/modelling/weapon/`, `unbound/modelling/suit/{hold_table,steady_pitch,tube_arms}.hpp`, `src/unbound/animation/{held_arm_model,arm_layout,tube_layout}*`, `tools/arm_layout` or the snapshot version.

Stop conditions:
- (1) A gate fails for the ball launcher after its exemptions go (most likely the tube stow or a body-motion promise). Report the case and depth; the developer decides between keeping that one exemption and a follow-up.
- (2) A launcher's steady interval or hold residuals change so much that a promised margin (26-09-30-13) is lost. Report it.
- (3) Any other test outside these families fails.

## Out of scope / follow-ups

- A capsule contact for long rounds (shell and bolt) so their tips meet walls.
- The pistol's look; mesh-mode weapon meshes.
- Re-searching hold curves or tube keys for the slimmer guns.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - developer: the 40 × 210 mm shell, rounded launcher boxes, the thumper's minimal box, the pistol-sized ball launcher, removing its exemptions;
  - inherited: the 5 mm bore wall, the class lengths, the side-arm grip floor, the grenade's flight numbers, the mortar's 50 mm corner;
  - engineering: the corner rule (a third, down to 5 mm), the bolt-style contact sphere.
- [x] No new dependency edge violates MAP.md: every change sits in packages that already read each other (common weapon tables → modelling → animation, render, tools).
- [x] Simulation invariants hold: the new body is a table row; contact stays a sphere; the snapshot version and kernel hash move with it.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner:
- whether every gate passes for the ball launcher without its exemptions (stop condition 1);
- how far the launchers' steady intervals move (stop condition 2).
