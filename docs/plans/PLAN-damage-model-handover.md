# PLAN-damage-model-handover: planner handover for damage model parts 2 to 5

Status: draft (planner handover, **not a runnable plan**: the orchestrator does not hand this to a coder)
Owner: planner + developer. Delete this file when parts 2 to 5 exist as plans, or fold what is still useful into them.
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the planning session that produced `PLAN-damage-model-1-blasts.md`.

## Progress (planning session 2026-11-06/07)

- Landed: part 1 (`e676f12`), part 2 (`9e57e04`, kernel hash `0x7a0520dae15194a9`), 3a (`3e6cc14`, hash unchanged). 3b is `ready` (checked against `3e6cc14`; the one-shot rule is now a header contract, `k_no_one_shot_closing_speed` with a `static_assert` in `direct_hit.hpp`).
- Reviewer lesson (3a): word "nothing changes here" criteria as "no production change", so they cannot contradict a test the contract asks for.
- 3b landed (`196ac50`, kernel hash `0x180f6c0f73991707`). 3c is `ready` (checked against `196ac50`). New plan 3d (`PLAN-damage-model-3d-ball-nominal.md`, `ready`): the ball launcher's nominal figures follow its bounce, through one shared predicate `alwaysBouncesOffAgents`.
- 3c landed (`40e3b93`, hash unchanged). The ex-tip invariant in `explosion.hpp` is two-way now. 3d re-checked against `40e3b93`. It closes issue `low-26-11-07-00`: planner took option 1 (nominal = the bounce), display only; the developer may veto before 3d runs.
- 3d landed (`f24d63d`, hash unchanged at `0x180f6c0f73991707`); issue `26-11-07-00` is closed, and the choice of option 1 is open for the developer to confirm. Parts 1, 2 and 3a-3d have landed. `PLAN-damage-model-1-blasts.md` is kept trimmed (follow-ups only) until parts 4 and 5 exist as plans.
- Developer answers (2026-11-07):
  - Issue 26-11-07-00: "Shown numbers shall be the experienced ones". Option 1 (the ball shows its bounce) is confirmed.
  - Part 4: "everything goes contact rule". Rounds off terrain (`resolveImpactVelocity`) move too. The probe process was explained to the developer and is waiting for his answer.
  - Part 5: "melee round numbers are preferable (or a round base and an explainable delta)"; lance "yes, stay consistent".
  - Planner decision for part 5: the yield is each weapon's former figure (sword 200, baton 100, lance 100), and the push part κ·`hit_impulse` comes on top.
  - Part 5 is written as `PLAN-damage-model-5-melee-yields.md` and is `ready`.
  - Probe process: "Yes, do the extra (a and b)". The steps are:
    - 4a `PLAN-damage-model-4a-contact-probe.md` (`ready`, tool only): `course_dims` `landings` probe plus the `contact_probe` binary, with today's baseline in the commit message.
    - 4-probe `PLAN-damage-model-4-probe.md` (`ready`, after 4a): a throwaway branch `probe/damage-model-4` with the new rule (R1-R6), never merged; its results file `tools/course_dims/probe_results/part4.txt` goes to the planner.
    - 4b: the real change.
- 4a landed (`aabab7e`, hash unchanged). Today's baseline is in commit `1848be1`'s message.
- 5 landed (`3a48c76`, hash `0xde319081f9cae80e`). Nit: `melee_table_test` `SpeedLanceSwingsExactlyAsTheBlade` still says "same Melee".
- 4-probe round 1 is measured on branch `worktree-agent-a64e02b4157daf43d` (`6ac1d6f`, results `tools/course_dims/probe_results/part4.txt`). Findings:
  - Head-on landings (90°), today → new:
    | Speed | Today | New |
    |---|---|---|
    | 20 m/s | 3 % | 8 % |
    | 30 m/s | 11 % | 21 % |
    | 40 m/s | 34 % | 34 % |
    | 50 m/s | 81 % | 46 % |
    | 60 m/s | dead | 59 % |
  - Lethal head on: 91.2 m/s for every suit.
  - Shallow landings without ski cost more: 30°/60 m/s 21 %, 45°/40 m/s 19 %.
  - With ski up to 60°: 0 % and about 97 % speed kept. One tick-phase outlier: floor 60°/40 m/s costs 7 %.
  - A 90° drop with ski gets no turn (no heading on the first engaged tick).
  - Terrain runs: unchanged against today. Non-skiers stop by friction both today and new; ski runs are within 1 %.
  - Failing tests:
    - kernel hash;
    - `landing_test` (2);
    - the `physics_world_test` crash case (light 279 vs 234: closing-speed dead zone instead of per-body);
    - `surface_impact_test` and `game_server_test` fall deaths;
    - three tutorial pipe courses: skiers at about 9.4 m/s lose speed at segment seams.
- Developer (2026-11-07):
  - "Ski turn at contacts": while skiing, each contact first turns the velocity up to 30° toward its face.
  - "Accept: falls hurt, rarely kill". Air drag caps a falling light at 81 m/s, a medium at 99, a heavy at 107; lethal is 91.
  - Round 2 plan: `PLAN-damage-model-4-probe-2.md` (`ready`, same branch). It adds `skiTurnVelocity`, R6′ (fallback to the view forward) and R7 (the turn at every contact while skiing).
- 4-probe round 2 (`1ae71d0`):
  - 90° ski landings now turn: floor 0/1/7/0/59 % at 20-60 m/s, wall up to 19 %. Every 15-60° ski row is 0 %.
  - The pipe courses still fail, identically to round 1 ("stopped at the 8/9 joint" is the test's fixed message, not a finding).
  - New failures: `volume_contact_test` cavern lift (2 cases) and `surface_impact_test` `HeadOnSkiIntoAWallAtThirty` (no damage). A tick can turn twice (R6′ + R7 = 60°).
  - Round 3 plan: `PLAN-damage-model-4-probe-3.md` (`ready`), diagnosis only: an ablation of the two turns and per-tick pipe traces on the branch and on main.
- 4-probe round 3 (`86bfa74`), diagnosis:
  - The pipe failures come only from the tick-start turn (R6/R6′). Inside the ski range it cancels gravity's push into the floor every tick, so the rider floats 0.3 m up, is never grounded, loses friction and speeds up (catch 9.45 → 16.8 m/s). No seam contacts happen.
  - The cavern lifts come only from the contact turn (R7).
  - The head-on ski wall hit loses its damage only with both turns.
  - Tool: `//src/unbound/tutorial:pipe_trace` on the branch.
- Developer (2026-11-07), on the ski field:
  - "I do not like the tick dependency/discreteness of the 30 deg."
  - The field acts only below the feet, or toward the attached face when attached; a head-on wall hit is not deflected.
  - "The faster you go, the more precise your landings must be to preserve the speed."
  - Decided: a field of fixed thickness (2 m to 0.5 m), turning at a fixed rate of 400°/s (30° at 20 m/s closing), scaled by facing `max(0, dot(n, feet_up))`, in continuous time, stateless. Nothing turns inside 0.5 m.
- Round 4 plan: `PLAN-damage-model-4-probe-4.md` (`ready`): R8 replaces R6′/R7 on the branch.
- 4-probe round 4 (`398c155`):
  - Now pass: the pipe catch and left-wall rides, the caverns and the head-on ski wall hit.
  - The float moved to the 0.5-2 m band: 4°/tick cancels gravity, so shallow or slow ski approaches never land. Five ski tests fail; the pipe dash overshoots.
  - Measured: 45°/40 m/s with ski 0 %, 38 m/s kept; 45°/60 17 %; 90°/60 58 %.
  - Round 5 plan (`PLAN-damage-model-4-probe-5.md`, `ready`). Planner decision: the field acts only while the closing speed is above `k_contact_safe_speed` and never turns it below that speed (R8′).
- 4-probe round 5 (`846b6a8`):
  - Every ski row lands, and capped rows arrive at exactly 15 m/s closing. 30°/60 m/s keeps 56.2 m/s. Round 4's ski tests pass again.
  - Only failure besides the expected retargets: `EverySuitDashesAcrossThePipeHole` for the heavy (light and medium pass; without any turn, variant A, all pass).
- Part 4b is split into three plans:
  - `PLAN-damage-model-4b1-surface-contacts.md` (`ready`): the contact rule for surfaces, crashes and rounds; no ski turn; closes 26-10-03-02.
  - 4b2: delete the old rules and their unit tests (pair low; to be written after 4b1 lands).
  - 4b3: the approach field R8′, after `PLAN-damage-model-4-probe-6.md` (`ready`, probe branch only) explains the heavy dash.
- 4-probe round 6 (`ab10b49`): the field turned the 42 m/s heavy against a short 27° face at the far end of the pipe hole, 1-1.4 m away, that it would have flown past. The heavy was sent up and out of the pipe. Cause: nearest-surface query, not path. Round 7 (`PLAN-damage-model-4-probe-7.md`, `ready`) adds R9: the field acts only when the ballistic contact point (t = d/w) lies on the same face (normal within 30°).
- 4-probe round 7 (`4bf2951`): R9 fixes the heavy dash; `tutorial_map_test` green. The ski matrix is identical to round 5. The suite fails only on 4b1's retargets.
- 4b3 written: `PLAN-damage-model-4b3-ski-approach-field.md` (`ready`, after 4b1). It has a new leaf `physics/ski_approach.hpp` (R8′ + R9). The planner re-checks its line numbers once 4b1 lands.
- Orchestrator notes for 4b2:
  - `k_structure_wall_max_normal_z` (`physics/constants.hpp:34`) has no reader after 4b1, tests included, so put it on 4b2's deletion list.
  - Projectile `bounced` lost its `wall` parameter in 4b1, so 4b2 also deletes any wall/slope classification in `projectile.cpp` (and in `body_contacts.cpp`'s `resolve_against_face`) that only fed the old split.
  - Order agreed: 4b1, then whichever of 4b3 or 4b2 is ready first, never two at once.
- 4b1 merged (`86a99e0`, hash `0xb3dac865516e2a2f`); 4b3 is in progress.
- 4b2 written: `PLAN-damage-model-4b2-delete-old-landing-rules.md` (`ready`, after 4b3; pair low). It moves the 26-10-01-09 link to `vitals_step.hpp`'s dash overcharge.
- Planner lesson (round 3): a turn that preserves speed must never act on a resting or hovering contact, or gravity's normal push becomes free tangential speed. Probe a rule's equilibrium cases (hover, rest), not only its impacts.
- Planner lessons (4a):
  - a "min over samples 1..last" can exceed the start sample (the slope run gains speed in tick 1), so state a relation only after checking it against the definition;
  - a criterion under a `\pre` that fixes the map ("does not depend on the floor") is untestable, so do not write one.
- Reviewer lesson (3d): a test contract that compares "hitpoints removed" states the split: shield first, then armor minus the suit's `armor_damage_reduction` per instance (`splitArmorHit`).
- Orchestrator lessons (3b):
  - steps whose tests couple (a sim test comparing the TTK table with the sim) go into one commit;
  - a `detail` namespace inside `inline namespace game` collides with `unbound::detail`, so use `unbound::detail`;
  - a smoke's closing speed must be measured, not assumed (a round may strike the capsule's side).
- Reviewer lesson (part 2): a tolerance on a velocity read back from state must cover per-component mm/s rounding (√3/2 mm/s per stored vector); derive tolerances from the rounding, not "1 mm/s".
- Written, `Status: draft (complete)` until checked. Each is set ready after a re-check against the predecessor that landed; the orchestrator pings the planner per merge.
  - `PLAN-damage-model-2-round-masses.md`
  - `PLAN-damage-model-3a-yields-and-contact.md`
  - `PLAN-damage-model-3b-direct-hits.md`
  - `PLAN-damage-model-3c-drop-hit-impulse.md`
- Decided this session:
  - Part 3 is split into 3a (`Firing::hit_yield` and `game/contact.hpp`, no behaviour change), 3b (sim, rating, TTK, info_stats) and 3c (delete `Firing::hit_impulse`).
  - A round that ends on an agent pushes and damages by the **normal component** of the closing velocity.
  - A round on a deployable uses its **full speed** (no face normal is kept; one documented exception).
  - Planner decisions inside 3b:
    - the shock throwables' direct hit *adds* `shockHitpoints` (the shock is its yield) instead of replacing the damage;
    - rating, TTK and info page use a nominal light target at rest at launch speed;
    - `projectileHitImpulse` / `projectileImpactDamage` are deleted.
- Corrections to the findings below:
  - The grapple hook never flies as a `ProjectileState`, so it never takes the direct-hit path. The question "should a grapple hit deal damage" is moot.
  - `loadout_stats.cpp:237,245` and `config_server.cpp:410-411` are **melee** readers (`meleeOf(t).hit_impulse`), part 5. The firing readers are `loadout_stats.cpp:160-161` (`nominalShotDamage` / `nominalShotImpulse`) and `info_stats.cpp:217-218` (`"hit_impulse"`, the info page's "force" column, `make_info_page.py:778`).
- Part 4 is not written yet. Blocked on the developer:
  1. **Probe process.** The rule can only be measured on a built tree with the rule in it, and the planner cannot build a modified tree.
     - Proposal: plan 4a = probe tooling only. `course_dims` `Sample` gains armor, and a `landings` probe mode prints armor lost and speed kept for 20 to 60 m/s at 0/30/45/60/90 degrees, ski held or not, plus one downhill run on a named map. It measures today's rule and merges.
     - Then a probe branch, which the orchestrator runs without merging, implements the rule and reruns the probe. Its numbers go into plan 4b.
     - The alternative is that the developer runs a branch himself.
  2. **Rounds off terrain.** `resolveImpactVelocity` (energy-redistributing, `physics_world.cpp:125`) is also the bounce of balls and grenades (`projectile.cpp:299-300`). Should rounds move to the contact rule (normal part reflected with restitution, tangential kept)?
- Part 4 findings to carry:
  - `body_contacts.cpp` accumulates `removed_speed_squared` through `resolve_wall` / `resolve_impact` (lines 40-58). It feeds `landingHitpoints` (`physics_world.cpp:867-868`) **and** the ski lock's `attach_work_mm_s` (`physics_world.cpp:746-751`). The new rule must keep a replacement for the latter, e.g. the removed normal speed.
  - Today's landing rule moves the removed normal energy into the tangent at every contact, including grounded ticks on curved terrain. Without it, non-skiers lose speed over crests and in the half pipe; the ski turn covers skiers only.
  - Crash damage today has a per-body Δv dead zone (`impactHitpoints`, `floor`). The decided rule is a closing-speed dead zone; use `llround` as in 3b.
- Part 5 is written (`PLAN-damage-model-5-melee-yields.md`, ready).
- Part 5 findings (folded into the plan): `Melee::hit_impulse` lives in `unbound/common/weapon/melee.hpp` (blade 200 N·s, baton 100, lance = blade). Readers: `damage.hpp:57-64` `meleeHitArmorDamage`, `physics_world.cpp:423-435`, `speed_lance.cpp:92`, `loadout_stats.cpp:237,245`, `config_server.cpp:410-411`, `weapon_ttk.cpp:129`. After 3c, `penetratingHitpoints` is read only by `meleeHitArmorDamage` and tests.

This file carries the developer's decisions and the code findings for the four plans that follow part 1, so the next planner does not re-open them. Everything marked **Decided** was settled with the developer; do not ask again. Everything marked **Verify** is a finding from code read on 2026-11-05/06 that must be re-read before it goes into a plan (main moves). Numbers marked **derived** were computed by hand from the formulas below. Re-compute them from the code's constants when writing each plan.

## The model (Decided)

- Every weapon damage = **push part + yield**.
  - Push part = `κ * J`, J the momentum the target actually receives.
  - Yield = flat hitpoints per hit or blast: the explosive yield, the kinetic yield per round, or the shock's energy share.
- **One κ for everything blunt**: blasts, shockwave parts, round hits, crashes, landings. κ = `k_hitpoints_per_newton_second` = **1/16 hp per N·s** (set by part 1).
  - It is fixed by two cornerstones: disc launcher S (4000 N·s, 500 hp: 250 push + 250 yield) and impulse grenade (2000 N·s, 125 hp, yield 0).
  - With every suit at 5 armor hp per kg, push damage costs **Δv / 80 m/s of armor for every suit**.
- **Few special rules.** Developer: "Ideally, we have as few as possible special rules."
  - Part 1 removes the boom blaster's damage share.
  - Part 3 removes the piercing factor for rounds.
  - Part 4 removes the quartic landing rule.
  - Part 5 removes the piercing factor entirely.
  - Specials that stay: the speed lance's quadratic closing-speed term, armor reduction per instance, melee and body contacts skipping the shield, the shock energy yield.
- **One contact rule** for every two-body contact (round vs agent, agent vs agent, agent vs terrain; terrain = infinite mass), introduced in part 3 and reused in part 4:
  - `J = μ (1 + e) w`, with μ the reduced mass `m_a m_b / (m_a + m_b)` (= the finite mass against terrain) and w the normal closing speed. Both bodies get ±J.
  - e = 0 for a round that ends its flight on the target (despawns, sticks, explodes); the round body's `restitution` for a bouncing round; `k_impact_bounce_fraction` (0.05) for agents.
  - Damage to each body = `κ μ (1 + e) max(0, w - w_safe)`, with w_safe = **15 m/s** (a dead zone on closing speed, not per-body Δv). Both bodies take the same hitpoints; the lighter one loses the larger share of its armor.
  - Developer on the dead zone: playtesters found "a heavy running into a wall gets damaged … I do not think without a dead zone this becomes better". With w_safe 15, a 10 m/s run and a jump landing (about 4.5 m/s) cost 0.

## State after part 1 (Verify when part 1 has landed)

`PLAN-damage-model-1-blasts.md` sets:
- κ = 0.0625;
- `k_penetration_factor` 8 -> 16 (keeps piercing at exactly 1 hp per N·s as an interim);
- all blast rows as push + yield;
- the boom blaster's `damage_percent` deleted;
- `payloadFactorPercent(k_impulse)` 42;
- the physics projectile classes reading the explosion table.

Interim effects it leaves for parts 3 and 4 to replace:
- crash damage halves (`impactHitpoints` reads κ: armor share `0.0125 (Δv - 15)`);
- the bouncing-contact rule halves;
- the blunt direct-hit branch of `directImpactHitpoints` halves (a disc's direct part 104 -> 52);
- landings unchanged (quartic, not κ).

Read part 1's diff and STATUS before starting part 2.

## Part 2: round masses (Decided values; scope suggestion)

Developer:
- "Light bullet weight is fine, I used the weight of the complete bullet before, not of the actually ejected part."
- "Rail slug mass may stay."
- "Discs and shurikens: body mass increases for both with size 4/5/6 kg."

| Round | Today | New |
|---|---|---|
| `k_bullet_light` (pistol, shotgun, chaingun S/M/L) | 0.15 kg | **0.04 kg** (body row) |
| `k_rail_slug` | 0.1 kg | 0.1 kg (unchanged) |
| Disc launcher S / M / L | `k_disc` 6 kg | **4 / 5 / 6 kg** |
| Shuriken launcher S / M / L | `k_disc` 6 kg | **4 / 5 / 6 kg** |

Findings (Verify):
- `k_disc` is one `ProjectileType` shared by six weapon rows (`unbound/common/weapon/weapons.hpp:205-270`). It is switched on in:
  - `render/visuals.hpp:140`, `audio/sound_cues.cpp:564`, `audio/voice.cpp:245`;
  - `modelling/weapon/weapon_geometry.hpp:267`, `modelling/weapon/round_size.hpp:51,65`;
  - `common/weapon/projectile_properties.hpp:59`, `physics/projectile.hpp:153`, `tools/scene_viewer/scene_viewer.cpp:514`.
  Three new `ProjectileType`s would touch all of them. Recommendation: a per-weapon mass, read through one helper (for example `weapon::roundMass(WeaponType)`, the body mass unless the row overrides it), stored as a per-row extension like `Explosion`. Ask the developer only if the helper's place (common vs kinematics) is unclear from MAP.
- Readers of a round's mass that must switch to the helper:
  - `physics/explosion.cpp:119` (blast push on a flying round);
  - `physics/projectile.cpp:907` (agent bounce), `:1103`, `:1117` (round pair pass);
  - `game/direct_hit.hpp:37` (blunt direct hit, until part 3 replaces it).
  The flag's mass readers (`flag_hit_volume.cpp:115`, `shockwave.cpp:58`, `grapple_step.cpp:732`, `kinematics/flag.hpp:53`, `game/flag.hpp:110-112`) read the `k_flag` and `k_grenade` bodies and are untouched.
- Flight does not change: a round's `air_drag` is a deceleration coefficient per mm (`ProjectileDescription::air_drag`), not divided by mass.
- What changes with mass in part 2 alone:
  - blast pushes on flying discs and bullets;
  - the round pair pass;
  - the blunt direct-hit damage of discs (S 4 kg deals 2/3 of today's direct part).
  Bullet mass does not change bullet damage until part 3 (bullets are on the `hit_impulse` branch).
- Derived data: kernel hash. Possibly `info_stats` if it prints masses (check). The protector shooting rounds down does not read mass (verify).
- Expected size: small. One common header plus the helper, about five physics/game call sites, tests. `//unbound/common:weapon` has about 890 of 1208 dependents: one commit.

## Part 3: direct hits through the contact rule (Decided values)

Developer:
- "All projectiles' direct hit push shall come from the same collision rules as player-player and player-geometry (infinite mass)."
- "It is fine with me that some weapons do not translate it fully (they pierce and do less damage by push), but they can be balanced by providing them also with a yield (flat damage per hit). That said, any blunt hit (e.g. by an unarmed grenade/mortar, or even by a disc before it explodes) shall be modelled correctly."
- "Kinetic delta speed scaling can go. Only what comes from the normal collision rule should be enough."
- "Impaler yields should stay their round numbers, the +2 from impact are fine."
- "Rail … yield to 250, slight increase in dps from playtesting okay."
- On the shuriken L: "if we can close the 1shot light issue with a super minor Y decrease, we can handle this directly in the plan … As long as it does not one shot under 150 delta v it is fine."

Rule:
- A direct hit's push = the contact J (e = 0, the round stops) and its damage = contact damage + the row's yield. A bouncing contact (ball, unarmed round) uses the round body's restitution and deals contact damage only.
- The piercing hit no longer pushes with a design `hit_impulse`; it pushes what its (part 2) mass delivers.
- Damage no longer scales with `relative_speed / launch_speed`; only the push part scales with w.

Yields (Decided). Totals **derived** for a light target at rest hit at launch speed, κ = 1/16, w_safe = 15:

| Row | Mass (part 2) | Launch speed | Push hp | Yield | Total (today) | Light Δv today -> new |
|---|---|---|---|---|---|---|
| chaingun S/M/L, shotgun pellet | 0.04 kg | 833.3 m/s | 2.0 | 31 | 33 (33) | 0.33 -> 0.33 |
| pistol | 0.04 kg | 833.3 m/s | 2.0 | 53 | 55 (55) | 0.55 -> 0.33 |
| rail | 0.1 kg | 5000 m/s | 31.1 | 250 | 281 (252) | 2.5 -> 5.0 |
| crossbow, impaler S/M/L | 0.3 kg | 104.2 m/s | 1.7 | 400 | 401.7 (400) | 4.0 -> 0.31 |
| ex-tip direct hit (crossbow_ex, impaler_ex S/M/L) | 0.3 kg | 104.2 m/s | 1.7 | 50 | 51.7 (50) | 0.5 -> 0.31 |
| shuriken S | 4 kg | 138.9 m/s | 29.8 | 635 | 664.8 (665) | 6.7 -> 5.3 |
| shuriken M | 5 kg | 138.9 m/s | 36.9 | 795 | 831.9 (831) | 8.3 -> 6.6 |
| shuriken L | 6 kg | 138.9 m/s | 43.8 | 950 | 993.8 (998) | 10.0 -> 7.9 |
| disc S/M/L direct part (then its blast) | 4/5/6 kg | 138.9 m/s | 29.8 / 36.9 / 43.8 | 0 | (104 at old κ, 0 push) | 0 -> 5.3 / 6.6 / 7.9 |
| mortar shell, unarmed bounce (e 0.15, 100 m/s) | 10 kg | | 55.5 | 0 | (~131) | 10.5 |
| grenade, impact chassis (explodes) | 1.2 kg | 41.7 m/s | 2.0 | 0 | (6) | 0.5 |
| launcher grenade, bounce (e 0.5) | 1.2 kg | 69.4 m/s | 6.0 | 0 | (10) | 1.2 |

Push hp = `κ μ (1 + e)(w - 15)` with μ against a 100 kg light (shuriken L: μ = 5.66 kg). Bullet, rail and bolt rows: μ ≈ round mass.

- **Shuriken L one-shot check (derived):**
  - A fresh light is 500 shield + 500 armor with reduction 1, so a one-shot needs 1001 hp in one instance (`splitArmorHit`, `unbound/game/armor_hit.hpp`).
  - 950 + 0.0625 × 5.660 × (w - 15) ≥ 1000.5 gives w ≥ 157.7 m/s: no one-shot below 150. This closes `docs/issues/high-26-11-03-02-decide-shuriken-l-one-shot.md`.
  - Re-check with the final masses.
- **Findings (Verify):**
  - `physics/projectile.cpp:723` `projectileHitImpulse` (row's `hit_impulse * relative / launch_speed`), `:735` `projectileImpactDamage` -> `directImpactHitpoints`, `:907-922` agent contact (bounce `llround(bluntHitpoints(agent mass * |Δv|))` at `:913`, direct hit at `:916-922`).
  - `game/direct_hit.hpp` `directImpactHitpoints` is shared with the TTK model (`game/weapon_ttk.cpp:81`).
  - `game/weapon_rating.hpp:82-112` `nominalShotDamage` / `nominalShotImpulse` read `hit_impulse` and `penetratingHitpoints`. The rating needs a nominal target for the push part: suggest a light at rest, hit at launch speed. Check every rated row (chaingun, shotgun, shuriken, impaler, ex-tip impaler) against `k_rating_tolerance`. The rail, pistol and crossbows are unrated.
  - Readers of `firing.hit_impulse` shown as "knockback":
    - `game/loadout_stats.cpp:237,245`;
    - `serve/config_server.cpp:411` (`"knockback_ns"`, also in `config_page.html` and `config_server_test.cc`);
    - `tools/info_stats/info_stats.cpp:217-218` (`"hit_impulse"` key, read by the info page script).
    These change contract: the field becomes the row's yield, and knockback becomes mass × launch speed.
  - `state/projectile.hpp:64` documents the use of `hit_impulse`.
  - The `common/weapon/explosion.hpp` static_assert `onlyTheExTipCrossbowsExplodeAndHitDirectly` keys on `hit_impulse > 0`; it needs the new field.
  - The grapple hook (`k_grapple`, payload `k_none`, no `hit_impulse`) takes today's blunt branch on a direct hit. Under the contact rule it pushes and damages by its mass; ask the developer whether a grapple hit should deal damage at all.
- **Size warning:** this is the largest part, spanning `common` (weapons table field), `game` (direct_hit, rating, ttk, loadout_stats), `physics` (projectile), `serve` (config JSON key and page) and `tools/info_stats` (JSON key and info page). Split it, for example 3a "contact function + physics direct hits + yields field" and 3b "panel, config page and info page readers", or keep the old JSON keys with new meanings in 3a and rename them in 3b. Decide with the developer.

## Part 4: body contacts and the ski turn (Decided rule; needs a probe)

Developer:
- "The landing vs geometry stop should be homogenized BUT if the player skis, the antigrav field TURNS the speed vector shortly before impact such that landing that would otherwise have held a lot of speed (and health) becomes manageable."
- On splatting: "splatting into a wall killing you half still matters".
- On the ski turn: "let's try it, but no gate, just be always rotated, the non-compensated part bleeds speed and hit points as usual."

Rule:
- Crashes and landings use the part 3 contact function: terrain = infinite mass, e = `k_impact_bounce_fraction` 0.05, w_safe 15.
- The landing contact removes the normal speed (except the 5 % bounce) and keeps the tangential speed.
- `landingHitpoints`, `landingKeptEnergyFraction` and the energy-redistributing `resolveLandingVelocity` / `resolveLandingWallVelocity` go.
- `resolveImpactVelocity` (used by rounds at `projectile.cpp:299-300`) is a separate energy rule. Verify whether rounds should move to the same contact rule; that is a decision for the developer.
- **Ski turn:** while the ski field is engaged and the body approaches its surface (`dot(v, n) < 0`), rotate v toward the surface plane by at most `θ_ski` per tick, keeping |v|. Start value: **30 degrees per tick**, a named constant. If v has no tangential component, turn toward the ski heading (`SkiStart::heading`). Apply it every engaged tick, with no speed gate. The part it does not turn hits the contact as usual.

Derived numbers (κ 1/16, e 0.05, w_safe 15). Head-on armor share `0.013125 (w - 15)`:

| w (m/s) | 10 | 20 | 30 | 40 | 53 | 60 | lethal |
|---|---|---|---|---|---|---|---|
| Wall head-on, today (quartic landing) | heavy 4 hp | 2 % | 10 % | 32 % | ~100 % | dead | 53 |
| Wall head-on, new | 0 | 6.6 % | 20 % | 33 % | 50 % | 59 % | 91 |
| Light into a heavy, new (light share / heavy share) | 0 | 6 / 1 % | 17 / 2.5 % | 29 / 4 % | 44 / 6 % | 52 / 7 % | |
| Same-suit pair, new | 0 | 3 % | 10 % | 16 % | 25 % | 30 % | |

Ski turn examples, θ_ski 30 degrees:

| Landing | No ski | Ski |
|---|---|---|
| 45 deg at 40 m/s | w 28.3: 17 % lost, 28.3 m/s kept | turned to 15 deg: w 10.4, 0 %, 38.6 m/s kept |
| Head-on at 40 m/s | 33 % | turned to 60 deg: w 34.6, 26 %, 20 m/s kept along the heading |

Findings (Verify):
- `physics/impact_damage.hpp`: `k_impact_safe_speed` 15 m/s, `k_landing_lethal_speed` 53 m/s, `landingKeptEnergyFraction`, `landingHitpoints`, `crashImpulse`, `impactHitpoints`.
- `physics/physics_world.cpp`: `:180-209` landing velocity, `:268-269` crash damage, `:359` crash impulse, `:868` landing damage via `AgentStepOutput::impact_hitpoints`.
- `physics/body_contacts.cpp:47,56`: the landing calls.
- `physics/constants.hpp`: `k_impact_bounce_fraction` 0.05.
- The ski field today:
  - `k_ski_range` 500 mm (surface search), `k_ski_layer` 100 mm, `k_ski_layer_ramp` 50 mm, `k_ski_layer_max_accel` g/2, `k_ski_layer_damping` 20/s (`physics/constants.hpp`, `kinematics/tuning.hpp`).
  - `skiLayerAccel` is a capped spring-damper along the normal (`physics/ski_field.hpp`); `skiMovementAccel` is in `physics/ski_step.hpp:125`.
  - At 30 m/s closing speed the 0.5 m range is crossed in about 17 ms (under two ticks). A force cannot do the turn (it would need about 900 m/s²), so the ski turn is a velocity rule in the ski phase, before `resolveBodyContacts`.
- Today every landing, skiing or not, already turns the velocity at the contact (`resolveLandingVelocity` keeps `1 - s^4` of the energy along the tangent). Non-skiers lose that in part 4. A non-skiing 45 degree landing at 40 m/s goes from about 2 % to 17 % armor.
- Risks: the turn acts on every engaged tick of ordinary skiing too, not only on hard landings, so it changes ski feel everywhere (the developer accepted that: "no gate"). "Downhill skiing is broken" and "wall steering too responsive" were fixed shortly before this. These must stay green:
  - the ski tests (`ski_step`, `ski_field`, physics_world ski cases);
  - the tutorial course tests (`//src/unbound/tutorial:map_test`, the pipe dash and ski-around routes);
  - the half pipe and the ski lock (`docs/issues/high-26-10-28-00-half-pipe-bowl-exit.md`, `low-26-10-01-07-ski-lock-behaviour.md`).
- **Probe before ready (required):** `runScripted` / `tools/course_dims` runs on a scripted build with the new rule, measuring:
  - landing armor and kept speed at 20 to 60 m/s, at 0, 30, 45, 60 and 90 degrees, ski held and not;
  - one downhill ski run's speed on a known map, before and after;
  - the tutorial courses.
  The planner sandbox could not build a modified tree (its hook blocks writing even a scratch copy), so the probe has to be a first coder step whose results come back to the planner before the rule ships, or the developer runs it. Say which in the plan.
- Related issues to read and close or retarget:
  - `low-26-10-01-09-impact-armor-cost-decisions.md`
  - `low-26-10-03-02-landing-hitpoints-contract.md`
  - `low-26-09-23-00-agent-collision-edge-cases.md`
  - `low-26-09-23-03-crash-credit-last-attacker.md`
  - `low-26-10-28-02-low-box-launches-walking-suit.md`
  - `low-26-09-02-01-walk-support-cos-ramp-and-sphere.md` (check its relevance)

## Part 5: melee onto push + yield (developer asked for it as part 5; values open)

- Today:
  - `meleeHitArmorDamage` (`game/damage.hpp:62-64`) = `llround(penetratingHitpoints(meleeOf(t).hit_impulse))`.
  - The sword's `hit_impulse` is 200 N·s (200 hp, push 2 m/s on a light). The shock baton's is 100 N·s (100 hp + `shockHitpoints`). The speed lance uses the sword row for its push (`physics/speed_lance.cpp:92`) and its own `speedLanceHitpoints` (base 100 + quadratic closing speed, `game/speed_lance.hpp`).
  - Melee is armor only (`applyArmorDamage`, `physics_world.cpp:423-432`).
  - Readers: `serve/config_server.cpp:410` (`"armor_damage"`), `game/loadout_stats.cpp:244`, `game/weapon_ttk.cpp:129`.
- Proposal to put to the developer: push stays `hit_impulse` (no mass to collide with; a swing is not a round), damage = `κ * hit_impulse + yield`, with the yield keeping today's totals:
  - sword 12.5 + 187.5 = 200;
  - shock baton 6.25 + 93.75 = 100, plus shock.
  Then `penetratingHitpoints` and `k_penetration_factor` can be deleted, because part 3 removed its last other reader (`direct_hit.hpp`, `weapon_rating.hpp:91`).
- Whether the speed lance's quadratic term becomes a yield (`speedLanceHitpoints` as its yield) is a naming decision for the developer; it stays a special either way.
- Small plan; `low` pair is possible if the values are settled.

## Cross-cutting

- Order: 2 -> 3 -> 4 -> 5. Part 3 needs part 2's masses. Part 4 reuses part 3's contact function. Part 5 deletes the factor after part 3.
- Every part re-pins `physics/kernel_identity_test.cc` and changes the info page numbers (built from the tables). None changes the snapshot layout unless a part adds a serialized field (check: a per-weapon mass is a table, not state).
- Flags: the developer said the flag shares (0.1 flying / 0.05 planted, `game/flag.hpp`) are "under tuning anyway, no special consideration".
- Conc'd flag drop distance: still open, outside this series. Findings are in `PLAN-damage-model-1-blasts.md` "Out of scope".
- Guidance: the "(kinetic) half damage, same knockback" row of `guidance/unbound - weapons - public summary.csv` no longer matches. A deviation file is human-owned; remind the developer if part 1 landed without it.
- Free playtest IDs at the time of writing: `P-WPN-64` and `P-MOV-25` onward; part 1 reserves `P-WPN-63` and `P-MOV-24`. Re-check `docs/PLAYTEST.md`.
- Tests that pinned values (issue `low-26-11-03-06-retune-coupled-tests`): each part's coder retargets those its change breaks; budget turns for it.
