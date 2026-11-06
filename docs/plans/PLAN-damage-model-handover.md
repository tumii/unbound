# PLAN-damage-model-handover: planner handover for damage model parts 2 to 5

Status: draft (planner handover, **not a runnable plan**: the orchestrator does not hand this to a coder)
Owner: planner + developer. Delete this file when parts 2 to 5 exist as plans, or fold what is still useful into them.
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the planning session that produced `PLAN-damage-model-1-blasts.md`.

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
