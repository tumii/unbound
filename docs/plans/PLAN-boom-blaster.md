# PLAN-boom-blaster: the heavy's boom blaster fires a bouncing cluster of seven growing push spheres; the mortar becomes a rounded box; the shotgun's spread becomes symmetric

Status: ready
High pair: no (one new weapon on existing tables, one new projectile body with its own push pass, two fixed pellet patterns, one energy gate, one session rule, one width fit by existing gates, one new part shape drawn from existing primitives)
Backlog source: `docs/backlog/add-boom-blaster.md`, quoted in full:
> * add new unique heavy weapon:
>   * boom blaster, see csv.
>   * it is a force projection weapon, requiring a new projectile type: shockwave, expanding volume, short range, no damage per se but a lot of knockback.
>   * its color is charcoal black
>   * its a box flat box that is as broad we can fit into the constraints of the heavy arm holding it both in idle and all firing positions;
>   * redesigning the mortar during this plan as a box with rounded corners.

Concept sources:
- `guidance/unbound - numbers - weapons.csv`: ",boom blaster,l,expanding fast shockwave,250,medium,medium,special,energy,"heavy armor only, fades and grows with distance, exceptional knockback"" (columns: name, slot, payload, muzzle velocity [km/h], rof, dps, splash, magazine, note).
- `guidance/unbound - weapons - public summary.csv`: ",,(large),"boom blaster (special slowly expanding projectile of pure knockback, very loud)"" and ",control,no form of preventing enemy actions (e.g. stun/blind/energy drain) but pure damage/knockback to deny areas ...".
- `guidance/unbound - numbers - weapons.csv`: ",shotgun,sa,large projectile,3000,slow,low (high burst),-,tiny,fixed spread pattern,,"; `guidance/unbound - weapons - public summary.csv`: ",shotgun,"heavy fast projectiles (fixed spread pattern), singleshot"".
- `guidance/unbound - movement.csv`: ",general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits ..."".
- No existing `guidance/deviation-*.md` touches these rows. This plan adds one (B7).

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-19)

- B1 **A growing wave, launched along the aim** at the CSV's 250 km/h (69 444 mm/s). It grows with the distance flown, fades out at a short range, and pushes along its travel plus outward from its centre. It does not fall under gravity. "Fast" (numbers CSV) wins over "slowly expanding" (public summary): the wave grows fast with distance, and B7 records the summary's wording as a deviation.
- B2 **Energy per shot.** The CSV's "magazine: energy" is implemented: a shot costs a fixed share of the heavy's energy pool. A shot is refused without enough energy, gated like the shock lance.
- B3 **Targets.** It pushes enemies and teammates alike (with friendly fire off a teammate takes no damage but still feels the push, the existing blast rule). It gives the shooter recoil, and it pushes loose flags. It forces no flag drop.
- B4 **No damage per se** by default. The push deals no hitpoints unless B11's playtest rule is raised. Landing and crash damage from the flight it causes follow the existing rules unchanged. Why: the force-to-damage rule (`bluntHitpoints`, 0.125 hp per N·s) would deal 1 000 hp at the muzzle and 600 hp at 10 m. That one-shots a light out to about 12 m, twice a disc S's blast centre.
- B5 (backlog) Charcoal black. The boom blaster is a flat box, as broad as the heavy's large arm can hold in idle and in every firing position.
- B6 (backlog) The mortar's drawn shape becomes a box with rounded corners.
- B7 The deviations (the CSV keeps "dps medium" and "slowly expanding"). The orchestrator writes `guidance/deviation-boom-blaster-push-only.md` when the plan lands:
  - CSV: numbers row "dps medium"; summary "slowly expanding".
  - Code: push only by default (B11's rule at 0); the wave grows fast with distance.
  - Where: `unbound/common/weapon/shockwave.hpp`.
  - Why: the developer's backlog ("no damage per se but a lot of knockback"; "fast" from the numbers row).
  - Confirmed by the developer: yes.
- B8 **The wave bounces** off structures, terrain and region walls instead of ending there.
- B9 **The wave is a cluster of small spheres**, each a little less expanding than the whole, shot at small angles. Each bounces and pushes on its own, so the push scales naturally: a target in front is hit by all of them, one at the edge far out by one or two. The cluster has no gap in its cross-section and keeps a roughly circular outline. The developer offered 12 (8 in a ring, 4 in the centre) as a guess, open to a better number. The plan uses 7 (N2).
- B10 **Boom jumping.** A part that has bounced at least once may push its own shooter.
- B11 **A damage toggle for playtesting.** A server rule `shockwave_damage_percent` (0 to 100, default 0) applies that share of the force-to-damage rule to every push. 10 % is the developer's first candidate.
- B12 **The shotgun's pattern is made even in this plan.** Today's pattern is uneven (issue 26-07-19-06 (d): a mean bias of about 0.31° up-right). It is rebuilt with the boom blaster's construction (N17).

## Planner decisions

- N1 **Numbers** (engineering unless noted; all in the new `weapon::Shockwave` extension row of `k_boom_blaster`):
  - launch speed 69 444 mm/s (CSV 250 km/h);
  - range 25 000 mm ("short range"); lifetime 360 ms (69 444 × 0.36 = 24 999.84 mm);
  - part radius 150 mm at the muzzle, 1 650 mm at the range (linear in the nominal distance flown);
  - ring spread `k_shockwave_ring_tan` 1/10 (5.7°), so the cluster's outline radius is about 0.15 m at the muzzle and 4.15 m at the range (the ring's 2.5 m plus a part's 1.65 m);
  - peak push 8 000 N·s for the whole cluster at the muzzle, so each of the 7 parts carries 1/7 of it. It fades linearly to 0 at the range. "Exceptional": the mortar's blast-centre push is 9 600 N·s, the disc S's 4 000. All seven parts at 10 m give 48 m/s on the light (100 kg), 16 m/s on the medium (300 kg), 6.9 m/s on the heavy (700 kg);
  - recoil 2 000 N·s backward along the aim (2.9 m/s on the heavy);
  - energy 800 per shot, 1/5 of the heavy's 4 000 pool (regen 1 000/s);
  - cooldown 1 200 ms (CSV "rof medium"; the disc launchers are 667 ms, the mortar 1 800 ms).
- N2 **The pattern: 7 parts, one centre and a hexagonal ring of six.** Why 7 rather than 12: a hexagon is the arrangement whose gap-free condition is exact and simple. Every neighbour pair (centre to ring, ring to ring) is the same distance apart, `s(d) = d · k_shockwave_ring_tan`. Equal spheres of radius `r` cover the whole hexagon with no gap iff `r ≥ s / √3`, the circumradius of its triangles. The plan keeps `r(d) ≥ 0.64 · s(d)` at every `d` (> 0.577; the shipped row gives 0.66 at the range), a margin for the ring parts' slight lag (below). The 4 + 8 layout has no such single condition and covers less evenly.
  - The 7 parts are 7 rounds of one shot (`Firing::pellets = 7`), indexed 0 (centre) and 1–6 (ring).
  - Ring part `k` leaves along `unit(f + t·(cos a_k · right + sin a_k · up))` with `t = k_shockwave_ring_tan`, `a_k = 15° + (k − 1) · 60°` and `(f, right, up)` the launch basis. The 15° turn gives all seven parts distinct `up` components, so in a clamped (2D) session they stay seven distinct points on the slice line (the shotgun pattern's rule).
  - All parts start at the muzzle and fly at the launch speed along their own direction. The ring lags the centre by `d · (1 − cos 5.7°) ≤ 0.5 %` of `d`, 12 cm at the range, which the margin covers.
  - In formation (before any bounce), every point of the cluster's cross-section inside its outer ring of centres is inside some part.
- N3 **The nominal flight distance** is `d(age) = min(range, launch_speed · age)`, with `age = now − spawn_timestamp`. Every part's radius and push read `d`. So they are a pure function of the round's age, identical on every client re-simulating it, and unchanged by bounces or by the inherited shooter velocity.
- N4 **Bounces (B8).** Each part is a `k_bouncy` round with no fuse row, so it bounces for its whole life (`contactRule`) at its body's restitution 1.0 (speed kept, normal component reflected). Its contact with solids is its centre point (contact radius 0): a growing part would otherwise wedge into the floor as it grows. Consequence, accepted: a part visibly half-enters a wall before it turns. The map edge still ends a part (out-of-map fade). Bounces play no sound (seven parts would spam the bounce cue).
- N5 **One push per target per part.** Every part carries its own hit list: up to `k_shockwave_max_pushes` (16) agent ids and `k_max_teams` (4) flag round ids. Once a list is full, further targets of that kind are not pushed by that part. Each part also counts its bounces (saturating at 255). A part pushes:
  - every live, not spawn-held agent except its owner;
  - its owner only once its bounce count is ≥ 1 (B10, boom jumping).
  So a target is pushed at most 7 times by one shot, once per part.
- N6 **Push of one part** at an agent with capsule centre `c`, part centre `w` and unit part velocity `v̂`:
  - direction `unit(v̂ + unit(c − w))`, or `v̂` when `c == w` or the sum is shorter than 1e-6;
  - magnitude `J(d) = (peak / 7) · (1 − d / range)`, the Δv being `J / suit mass` added once;
  - a free flag round gets the same `J` and direction times `k_flag_impulse_scale` over the flag's mass; a planted flag counts that push toward the tick's unearth sum, exactly as a blast's would.
- N7 **Damage rule (B11).** `SessionRules::shockwave_damage_percent` (`U8`, 0 to 100). Each push of an agent also deals `percent / 100 · bluntHitpoints(J)` hitpoints when the percentage is above 0, through the ordinary path: `damageLands` (friendly fire, self always lands), `applyDamage` (shield first), a `DamageEvent` (source weapon `k_boom_blaster`, not melee, not midair) and the hit confirm. At 0, the default, nothing beyond the push happens.
  - Server config key `shockwave_damage_percent` (`ConfigSection::k_server`, `IntField` 0..100, default 0). It is carried to clients in `SimRulesData` next to `friendly_fire`, re-applied after every `applySnapshot`, and not serialized in snapshots.
  - Chat `/mode` keeps it like `friendly_fire`.
- N8 **The energy gate** follows the melee rule. `FireGateInputs::energy_covers` is the START-of-tick energy `>= fireEnergyCost(weapon)` (0 for every other weapon). A shot that fires pays the cost once (not per part) out of this tick's energy after regen and drain, re-clamped to `[0, pool]`. Overcharge does not block it (it blocks regen only). The deciding and the authored path call the same gate (`action_gate.hpp`).
- N9 **No explosion.** A new payload `k_shockwave` ("pushes"): no colour, no tint, `payloadExplodes` false, so no `Explosion` row. The parts take none of `resolveProjectileCollisions`' passes (direct hit, proximity, bounce, ball-vs-ball, planted flag); their own pass `applyShockwavePushes` runs right after it. The protector never targets them. They are not midair bodies.
- N10 **Colour.** The projectile row's colour is charcoal `{48, 48, 52, 255}` (B5). `weaponColor` reads it, so the weapon box, the parts, the HUD row and the feed tint are charcoal. Readability on dark scenes is the art critic's call (the existing contrast issues 26-09-15-02 and 26-10-18-01 apply).
- N11 **The width fit (B5).** The box is `(right = W, forward = 300, up = 40)` mm half extents: the large class's length; "flat" 80 mm thick, which holds the 20 mm grip minimum and sits on the 40 × 10 mm rail. `W` is the largest multiple of 10 mm in [130, 400] for which every gate G1–G5 holds, with the residual rows regenerated for that `W`:
  - G1 `HoldMatrixTest` (no `holdHardFailure` for the boom blaster);
  - G2 `HoldContinuityTest`;
  - G3 `FiringWeaponPoseClearanceTest`;
  - G4 `idleTiltViolations` empty (clause (b'), the utility arm clear of the hanging gun);
  - G5 the tube model's gun clearance with the widest large gun as its stand-in large gun (N12).
  - The procedure: bisection over [130, 400] in 10 mm steps, then a check that `W` passes and `W + 10` fails. Every trial goes in the run log. The heavy's large hold curve is not changed to make room.
- N12 **The tube model's stand-in large gun** becomes the large gun with the largest box `right` half extent (lowest `WeaponType` on ties) instead of the mortar, so a broader large gun is seen by the tube checks.
- N13 **The rounded box (B6).** A new `WeaponPartShape::k_rounded_box`, a box whose four edges along `forward` are rounded by `corner_radius` (a new `WeaponPart` field, 0 for every other shape). So the section is a rounded rectangle and the front and rear faces are flat. It is drawn from existing primitives (no mesh): two oriented boxes (`(right − r, forward, up)` and `(right, forward, up − r)`) and four oriented cylinders of radius `r` along `forward` at the section's corners. Every checker (view cover, held arm model, arm layout, hold search) treats it as its `k_box` envelope, which is conservative. The 2D renderer draws it as a box. The mortar's parts become one `k_rounded_box` equal to its envelope (155, 300, 155) with `corner_radius` 50 mm. Its envelope, rail and muzzle are unchanged.
- N14 **Sound.** A new fire family `boom_blaster`: a 60 Hz sine thump (350 ms) under 400 ms low-pass noise, gain 0.55. That is the loudest fire cue (the mortar is 0.32) and still under the explosion cap. It plays once per shot, not per part. "Very loud" beyond gain (a longer attenuation range per cue) is a follow-up. No fly-by, no bounce cue.
- N15 **Enum placement.** `WeaponType::k_boom_blaster` goes right after `k_mortar` (category order in pickers), `ProjectileType::k_shockwave` after `k_flag`, `PayloadType::k_shockwave` after `k_deployable_marker`. Raw bytes shift, so `k_snapshot_format_version` 62 → 63 (old replays are refused, as with every snapshot bump) and the kernel hash is re-pinned (the sim changes and the hit list is serialized).
- N16 **Pellet patterns per weapon.** `spawnFromBasis` today uses `k_shotgun_pattern[pellet_index]` for every multi-pellet weapon. A new `pelletMix(weapon, pellet_index)` returns `k_shotgun_pattern` (N17) for the shotgun, `k_shockwave_pattern` for the boom blaster (N2, baked as `{right_mix, up_mix}` = `t·(cos a_k, sin a_k)`, the centre `{0, 0}`), and `{0, 0}` otherwise.
- N17 **The shotgun's pattern (B12).** Six pellets: the centre `{0, 0}` and a regular pentagon on the ring of tangent `k_shotgun_ring_tan` 0.03. That keeps today's spread (its offsets reach 0.020 to 0.032), about 1.7° off the aim.
  - Ring pellet `k` (1..5) has angle `a_k = 9° + (k − 1) · 72°`, baked to 6 decimals: `{0.029631, 0.004693}`, `{0.004693, 0.029631}`, `{−0.026730, 0.013620}`, `{−0.021213, −0.021213}`, `{0.013620, −0.026730}`.
  - A regular ring around a centre averages to zero, so the bias is gone without dropping the centre pellet. The issue's "a symmetric set drops the centre pellet" does not hold.
  - The 9° turn keeps the six `up_mix` values distinct and none of the ring's at 0, so a clamped (2D) session still sees six pellets. An upright pentagon (90°) would pair two heights, and 0° would put one at the centre's height.
  - Pellet count, damage and rating are unchanged. Only the directions move: a sim change covered by this plan's kernel hash re-pin, with no wire change (the pattern is code; server, clients and the remote reconstructor share it).

## Goal

The heavy gets a control weapon in the Tribes spirit: a charcoal slab on the large arm that throws a wall of seven growing air spheres. They shove everything they reach within 25 m without a scratch of damage, and they ricochet around rooms and off the ground. Point-blank everything hits; at the fringe a part or two. Shot at the ground, the rebound lifts the shooter: a boom jump. The recoil and the energy cost make the shooter pay for it. A server rule lets playtests try a share of real damage. The mortar stops reading as a cube and gets rounded edges.

## Scope

- In:
  - `WeaponType::k_boom_blaster` (large, heavy-only by the capacity rule), `ProjectileType::k_shockwave`, `PayloadType::k_shockwave`, the `weapon::Shockwave` extension and `k_shockwave_pattern` (`unbound/common/weapon/shockwave.hpp`), `pelletMix`.
  - Each part's radius, push and bouncing flight (`unbound/kinematics/projectile.hpp`, `physics/projectile.cpp`), the push pass (`physics/shockwave.hpp/.cpp`), recoil at spawn, the energy gate, boom jumping.
  - `ProjectileLive`'s hit list and bounce count and their serialization; the snapshot version bump; the kernel hash.
  - `shockwave_damage_percent`: config key, `SessionRules`, `SimRulesData`, the damage path.
  - The weapon box (N11 width fit) and the residual rows; the tube model's stand-in (N12).
  - `k_rounded_box` and the mortar's part (N13).
  - Drawing the parts in 3D and 2D; trail window 0; the fire sound.
  - The rating exemption, the scene-viewer fixture, one scene script, the deviation note (B7).
  - The shotgun's even pattern (N17); closing issue 26-07-19-06 (d).
- Out:
  - Any change to existing weapons' numbers or behaviour (beyond the shotgun's pellet directions, N17; the mortar's sim is untouched, only its drawn shape changes).
  - Line of sight for a part's push (a target behind a thin wall inside a part's sphere is still pushed), pushing other rounds or deployables, kill credit for a death caused by a pushed flight, a HUD energy-cost readout, per-cue attenuation ranges, a bounce cue.
  - Mesh-mode weapon meshes; a rounded box for any other weapon.
  - The heavy's default loadout (the mortar stays), the tutorial boss.

## Current state

- Weapons are rows of `k_weapons` (`unbound/common/weapon/weapons.hpp`, `WeaponDescription`), bodies rows of `k_projectiles` (`projectiles.hpp`, `ProjectileDescription`: radius, mass, restitution, `affected_by_gravity`, colour, midair), payloads rows of `k_payloads` (`payloads.hpp`). Extension tables are keyed by `WeaponType` (`explosion.hpp`, `fuse.hpp`, `magazine.hpp`, `spinup.hpp`; `extension<Ext>(type)`). Static_asserts tie each table to its `k_count` and pin, among other things, that an `Explosion` row exists exactly for exploding payloads (`explosion.hpp:166`).
- Accessors: `unbound/common/weapon/weapon_table.hpp` (`launchSpeedMmPerSecond`, `k_shotgun_pattern`, `ShotgunPelletMix`). Derived views: `projectile_properties.hpp` (`yieldPropertiesForWeapon`, `referenceWeapon`, a switch with a default). Names and config tokens are read from the rows (`weaponFromName`), so `loadout_N_weapon_M`, `--weapons`, `/loadout_tables` follow automatically.
- `ProjectileState` (`unbound/state/projectile.hpp:151`): `spawn {id, owner, owner_team, spawn_timestamp, weapon}`, `live {position, prev_position, velocity, should_despawn, motion, armed_remaining_ns, attached_agent, attach_offset, left_map_at}`, `scratch {..., bounced_this_tick, ...}`. The body, behaviour and payload derive from the weapon (`unbound/kinematics/projectile.hpp`). The radius is a per-body constant read in `stepProjectile` (`projectile.cpp:272`).
- `contactRule` (`projectile.cpp:198`): `k_bouncy` without a `Fuse` row bounces for the whole life. The bounce reflects at the body's restitution. `bounced_this_tick` feeds the bounce sound (`audio/sound_cues.cpp` `bounceRecipe`).
- Spawning: `spawnFromBasis(author, action, pellet_index)` (`projectile.cpp:1196`) takes `k_shotgun_pattern[pellet_index]` for any index inside it; `projectileFromBasis` applies the mix.
- Step order (`src/unbound/physics/world_step.cpp`):
  1. carry forward and expire (`isProjectileExpired`, silent);
  2. spawn (`ballisticAimTarget` → `fireLaunchBasis` → `spawnFromBasis` per pellet, `FireEvent`);
  3. the protector;
  4. `stepProjectile`;
  5. the attached rounds;
  6. the mines;
  7. `resolveMeleeHits`, then `resolveProjectileCollisions` (`projectile.cpp:700`);
  8. the explosion pass with `applyExplosionForce` (`physics/explosion.cpp:146`).
  Blasts always deal blunt hitpoints (`bluntHitpoints(peak)·falloff`), so the parts cannot reuse `applyExplosionForce`. Flags get `flagBlastVelocityDelta` × `k_flag_impulse_scale`. `damageLands` (`physics_world.hpp:567`) gates damage only; pushes always apply.
- Fire gate: `FireGateInputs` / `fireGate` (`src/unbound/physics/action_gate.hpp`). The melee gate's energy rule (`physics_world.hpp:190-200`, `meleeGate`) is the model for N8. Heavy pool 4 000, regen 1 000/s, mass 700 kg; light 100 kg, medium 300 kg (`unbound/common/suit/suits.hpp`).
- Session rules: `SessionRules {slice, constraint, friendly_fire, flag_return_ns}` (`unbound/state/rules.hpp:79`). `friendly_fire` is not serialized; it travels in `SimRulesData` (`src/unbound/net/messages.hpp:239`, `k_sim_rules`) and is re-applied after every `applySnapshot`. Config field: `src/unbound/config/game_config_fields.cpp:484`.
- Ballistic aim (`physics/ballistic_aim.cpp:169`) applies only to gravity bodies, so the non-gravity parts are excluded automatically. The wrist laser still shows on the large carrier.
- Wire: `src/unbound/sync/serialization.cpp` `putProjectile`/`getProjectile` (`:769`/`:787`). The weapon is a raw U8, checked by `checkedWeapon` and `checkedProjectileWeapon`. `k_snapshot_format_version = 62` (`serialization.hpp:30`); `k_replay_format_version = 2` embeds it. `net/messages.cpp` sends `ProjectileType` raw in the overview frame (range-checked by `k_count`). Kernel hash: `src/unbound/physics/kernel_identity_test.cc:49`.
- Weapon geometry (`unbound/modelling/weapon/weapon_geometry.hpp`):
  - `weaponClassTarget(k_large)` (130, 300, 120); `weaponBoxHalfExtents` (`:333`); `weaponBoreHalfExtents` (`:203`, from the body radius + 5 mm wall);
  - the doc promise "every weapon's cross-section holds its round";
  - `weaponParts` (`:622`; empty means one box; the mortar has none); `weaponRail` (`:814`); `weaponMuzzleSet` (`:944`).
  - The mortar box is (155, 300, 155).
- Part shapes: `WeaponPartShape {k_box, k_cylinder, k_frustum}` (`unbound/modelling/weapon/weapon_part.hpp:16`), switched on in `render/entity_effects.cpp:117-143`, `render/renderer.cpp:1389` (2D), `animation/view_cover.cpp:165`, `animation/held_arm_model.cpp:193`, `animation/arm_layout.cpp:117-120`, `tools/arm_layout/hold_search.cpp:113`. Non-box checkers use radius `max(x, y)`. No rounded-box primitive in `render/entity_renderer.hpp`.
- Holding a large gun: `largeArmPose` = `armReadyPose(state, aim, -1, w, τ)`. The hang (`arm_rig.hpp:384`) has `right = chest.right`, `up = -chest.forward`: the width runs across the back. Hold curves are per suit and class (`k_hold_curves`). `k_hold_cover_residuals` (`hold_table.hpp:581`) has per-weapon rows that `search --hold --suit heavy --class large --report` regenerates; `HoldMatrixTest` requires them exactly. The tube model's stand-in large gun is the mortar (`src/unbound/animation/tube_layout.cpp:310`).
- Colour: `weaponColor` → `colorForProjectile` → `weaponHue` → `weapon::color`.
- Drawing rounds: 3D `drawProjectiles` (`render/renderer3d_impl.cpp:1675`; default head sphere, tracer); 2D `render/renderer.cpp:1844`. `trailWindowNsForProjectile` (`render/visuals.hpp:133`).
- Sound: `fireRecipe` (`src/unbound/audio/sound_cues.cpp:115`; mortar gain 0.32), `fireFamily` and its test (`sound_cues_test.cc:41`, families distinct `:116`), `hasFlyby` (`:495`), `bounceRecipe` (`:243`).
- Rating: `ratingApplies` (`unbound/game/weapon_rating.hpp:153`) and the exempt list in `weapon_rating_test.cc:195`.
- Fixtures: `tools/scene_viewer/scene_viewer.cpp:135`; `weapon_geometry_test.cc:77,148,739`.
- Issues touched:
  - 26-09-29-03 (b): the mortar reads as a cube; this plan rounds its edges, and the item is trimmed to what stays, tilt readability;
  - 26-10-18-10: first-person blocking by large guns; the boom blaster is measured by the same cover gate;
  - 26-10-18-12 (c): large guns are checked standing only; applies unchanged;
  - 26-07-19-06 (d): the shotgun pattern's bias; closed here (the coder deletes the item, and its `k_shotgun_pattern` mention in the issue's `Where:` line).
- `k_shotgun_pattern` today: `{0, 0}, {0.030, 0.010}, {−0.030, −0.010}, {0.010, 0.030}, {−0.010, −0.025}, {0.020, 0.020}`, with distinct `up_mix` by rule (its Doxygen). No test pins its values (the pellet test in `projectile_test.cc` checks relations only).

## Design

### 1. Data (`//unbound/common:weapon`)

- `weapon_type.hpp`: `k_boom_blaster` after `k_mortar`. `projectile_type.hpp`: `k_shockwave` after `k_flag`. `payload_type.hpp`: `k_shockwave` after `k_deployable_marker`.
- `weapons.hpp` row: `{.type = k_boom_blaster, .name = "boom_blaster", .display_name = "Boom Blaster", .family = "boom_blaster", .category = k_large, .projectile = k_shockwave, .behavior = k_bouncy, .payload = k_shockwave, .cooldown = 1'200'000'000 ns, .launch_speed = 69'444 mm/s, .lifetime = 360'000'000 ns, .firing = {.pellets = 7, .profile = k_none}}`. No `Fuse` row.
- `projectiles.hpp` row: `{.type = k_shockwave, .name = "shockwave", .display_name = "Shockwave", .color = {48, 48, 52, 255}, .radius = 150 mm (the muzzle radius), .mass = 1 kg (unread: never in a body collision), .restitution = 1.0, .air_drag = 0, .affected_by_gravity = false, .midair = false}`.
- `payloads.hpp` row: `{k_shockwave, "shockwave", "Shockwave", color none, tints false}`; `payloadExplodes(k_shockwave)` false.
- New `shockwave.hpp`:
  - `struct Shockwave { MilliMeterF64 start_radius, end_radius, range; MomentumF64 peak_impulse, recoil_impulse; I32 energy_cost; }`;
  - `k_shockwave_extensions` with one row (`k_boom_blaster`: 150, 1 650, 25 000 mm; 8 000 000, 2 000 000 kg·mm/s; 800);
  - `k_shockwave_ring_tan = 0.1`; `k_shockwave_pattern` (7 `ShotgunPelletMix`, N2); `k_shockwave_max_pushes = 16`;
  - `fireEnergyCost(w)`.
- Static_asserted:
  - a row exists exactly for weapons whose body is `k_shockwave`, and their `pellets` equals `k_shockwave_pattern.size()`;
  - `0 < start_radius < end_radius`, `range > 0`, `peak_impulse > 0`, `recoil_impulse >= 0`, `energy_cost >= 0`;
  - `|launch_speed · lifetime − range| < 1 mm`;
  - gap-free: `start_radius > 0` and `end_radius >= 0.64 · range · k_shockwave_ring_tan` (with both linear in `d` this holds at every `d`);
  - the pattern's 7 `up_mix` values are distinct and every ring entry's `right_mix² + up_mix²` equals `k_shockwave_ring_tan²` within 1e-12.
- `weapon_table.hpp`: `pelletMix(weapon, pellet_index)` (N16); `k_shotgun_ring_tan = 0.03` and the new `k_shotgun_pattern` (N17), its Doxygen stating the construction. Static_asserted: six entries, the shotgun's `pellets` equals its size, the centre `{0, 0}`, every ring entry's `right_mix² + up_mix²` within 1e-6 of `k_shotgun_ring_tan²`, the mean mix within 1e-6 of `{0, 0}`, distinct `up_mix`.
- `projectile_properties.hpp` `referenceWeapon(k_shockwave)` = `k_boom_blaster`.

### 2. Kinematics (`unbound/kinematics/projectile.hpp`)

- `shockwaveDistance(p, now)` = `min(range, launch_speed · age)` (N3).
- `projectileRadius(p, now)` = the body radius for every other body, `start + (end − start) · d / range` for a part.
- `shockwavePush(p, now)` = `(peak / pellets) · (1 − d / range)`.

### 3. Physics (`src/unbound/physics`)

- `spawnFromBasis`: reads `pelletMix(weapon, pellet_index)` (N16).
- `stepProjectile`: for a `k_shockwave` body, contacts with solids are swept with radius 0 (N4). The `k_bouncy` rule bounces at restitution 1.0, and each bounce increments `live.shockwave_hits.bounces` (saturating). `bounced_this_tick` is not set for a part (no bounce cue).
- `resolveProjectileCollisions`: skips `k_shockwave` rounds in every pass (N9). The protector's target rule skips them.
- New `shockwave.hpp/.cpp`, `applyShockwavePushes(projectiles, agents, flags, rules, now, damage_out)`, called in `world_step.cpp` right after `resolveProjectileCollisions`. Rounds are visited in ascending id order, and agents in ascending id order within a round (deterministic). For each live part not yet despawned, it pushes each target the sphere sweep reaches this tick and records it in the hit list:
  - agents: `sweptSphereCapsuleOverlap(prev_position, position, projectileRadius(p, now), capsule)`, under N5's owner rule, pushed by N6 and damaged by N7;
  - free flag rounds: the flag hit volume (`flag_hit_volume.hpp`);
  - planted flags: the unearth sum.
- Spawn: when a shot of a weapon with a `Shockwave` row spawns, the shooter's velocity gets `−recoil_impulse / mass · f` once per shot (not per part) in the same tick, after integration (like a blast written between ticks). `f` is the launch basis's forward.
- Energy: `FireGateInputs::energy_covers` (default true), set by `step()` per N8; `fireGate` requires it. The cost is paid once per shot in `physics_world.cpp` exactly as the melee commit pays.

### 4. State, rules and wire

- `unbound/state/projectile.hpp`: `ProjectileLive::shockwave_hits`, `struct ShockwaveHits { std::array<u64, k_shockwave_max_pushes> agents{}; U8 agent_count = 0; std::array<u64, k_max_teams> flags{}; U8 flag_count = 0; U8 bounces = 0; operator== = default; }`, empty for every other round.
- `serialization.cpp` `putProjectile`/`getProjectile`: after `left_map_at`, for a `k_shockwave` body only: `agent_count`, the ids, `flag_count`, the ids, `bounces` (all U8 counts). Decode rejects a count above its capacity. `k_snapshot_format_version` 62 → 63, its doc line naming the hit list.
- `unbound/state/rules.hpp`: `SessionRules::shockwave_damage_percent` (`U8`, 0), documented like `friendly_fire` (not serialized, announced, re-applied).
- `net/messages.hpp/.cpp`: `SimRulesData::shockwave_damage_percent` (one byte after `friendly_fire`; decode rejects > 100). The sender and `GameClient` re-apply it where they handle `friendly_fire`.
- Config: `game_config_fields.cpp` `{"shockwave_damage_percent", k_server, IntField{&GameConfig::shockwave_damage_percent, 0, 100}}`; `GameServer`/`ModeRules` carry it to `SessionRules` the way `friendly_fire` goes; `/mode` keeps it.

### 5. Weapon geometry (`unbound/modelling/weapon/weapon_geometry.hpp`, `weapon_part.hpp`)

- `weaponBoxHalfExtents(k_boom_blaster)` = `{.right = k_boom_blaster_half_width, .forward = 300 mm, .up = 40 mm}`, with `k_boom_blaster_half_width` the N11 result (start value 200 mm until step 7).
- `weaponBoreHalfExtents(k_boom_blaster)` = its box (the parts are not solid rounds). The "holds its round" promise is reworded to except the shockwave body.
- `WeaponPartShape::k_rounded_box`; `WeaponPart::corner_radius` (`MilliMeterI32`, 0 default). Static_asserted: a `k_rounded_box` part has `0 < corner_radius <= min(right, up)`; every other part has 0.
- `weaponParts(k_mortar)` = one `{.shape = k_rounded_box, .half_extents = (155, 300, 155), .corner_radius = k_mortar_corner_radius}`, with `k_mortar_corner_radius = 50 mm`.
- The four checker sites and the 2D draw: `k_rounded_box` → as `k_box` (N13).

### 6. Presentation (`src/unbound/render`, `src/unbound/audio`, `src/unbound/animation/tube_layout.cpp`)

- `addWeaponPart` (`entity_effects.cpp`): `k_rounded_box` → N13's two boxes and four cylinders, in the part's colour.
- 3D `drawProjectiles`: each part is a translucent sphere of `projectileRadius(p, now)` (interpolated `now`) at alpha `0.3 · (1 − d / range)`, in the round's colour, with no tracer (`trailWindowNsForProjectile` 0). Overlaps darken, so the cluster reads as a dense core with a softer rim. 2D: a filled circle (`appendArcFan`) of the radius in the slice at the same alpha.
- `fireRecipe`/`fireFamily`: the `boom_blaster` family (N14), once per shot. `hasFlyby` false.
- `tube_layout.cpp`: the stand-in per N12, with its Doxygen.

### 7. Rating, fixtures

- `ratingApplies(k_boom_blaster)` false; its Doxygen names it (a heavy-only push weapon); added to the exempt list of `weapon_rating_test.cc`.
- `scene_viewer.cpp:135` fixture lists gain `boom_blaster` where they list `mortar`. `weapon_geometry_test.cc`'s "no parts" lists drop the mortar.

### 8. Scene shot (art critic; 1280×720)

`tools/scene_viewer/scenes/boom_blaster_a_fire.sh`, output `generated/sv/boom-blaster/<model>/<camera>/`:
- heavy, `--weapons melee,chaingun_s,disc_launcher_m,pistol,boom_blaster,railgun`, `--suit-model body` and `mesh`;
- `--agent suit=light,x=<x>,y=<y>` 10 m ahead of the ego's spawn along its view (the coder reads the default spawn from `scene_script.hpp`);
- `--do "switch:4@0,fire@600"`, `--at 0,300,600,640,680,760,900` (hang, held, the cluster at 0/2.8/5.6/11/20 m, the light flying);
- cameras `side`, `front`, `back`; one first-person frame at 640.
- A second run: the ego looking 60° down (`--agent`'s or the ego's pitch key), `--do "switch:4@0,fire@600"`, `--at 600,620,640,660,700,800`: the cluster hitting the floor, bouncing, and the heavy lifting (boom jump).
- A third run: the mortar held and hung (`--weapons melee,chaingun_s,disc_launcher_m,pistol,mortar,railgun`, `--do "switch:4@0"`, `--at 0,600`) for the rounded edges.
- The header comment states correct and wrong (as `tubes_a_switch.sh`).

### Public API sketch

```cpp
// unbound/common/weapon/shockwave.hpp  (in //unbound/common:weapon)
/// \brief The push wave of a shockwave weapon: each of its parts (one round per pellet) grows
///   linearly from `start_radius` at the muzzle to `end_radius` at `range` of nominal flight; a
///   part's push of a target it reaches at nominal distance `d` is `peak_impulse / pellets *
///   (1 - d / range)`; the shooter gets `recoil_impulse` backward along the aim once per shot; a
///   shot costs `energy_cost` of the shooter's energy.
struct Shockwave { MilliMeterF64 start_radius; MilliMeterF64 end_radius; MilliMeterF64 range;
    MomentumF64 peak_impulse; MomentumF64 recoil_impulse; I32 energy_cost; };
/// \brief The tangent of the ring parts' angle off the aim (the hexagon's neighbour spacing per
///   distance flown).
inline constexpr double k_shockwave_ring_tan = 0.1;
/// \brief The seven parts' directions as right/up mixes of the launch basis: index 0 the centre
///   {0, 0}; index k = 1..6 `k_shockwave_ring_tan * (cos a, sin a)` with a = 15 + (k - 1) * 60
///   degrees (a hexagon turned so every `up_mix` is distinct).
inline constexpr std::array<ShotgunPelletMix, 7> k_shockwave_pattern = {/* N2 */};
/// \brief How many agents one part pushes at most; later ones are not pushed by it.
inline constexpr std::size_t k_shockwave_max_pushes = 16;
/// \brief The energy a shot of `w` costs: its `Shockwave` row's `energy_cost`, 0 without a
///   row. Pure, constexpr. \pre `w` valid.
[[nodiscard]] constexpr I32 fireEnergyCost(WeaponType w);

// unbound/common/weapon/weapon_table.hpp
/// \brief The direction mix of pellet `pellet_index` of `w`: `k_shotgun_pattern[i]` for the
///   shotgun, `k_shockwave_pattern[i]` for a weapon with a `Shockwave` row, `{0, 0}` for every
///   other weapon and for an index past its pattern. Pure, constexpr.
[[nodiscard]] constexpr ShotgunPelletMix pelletMix(weapon::WeaponType w, std::size_t pellet_index);

// unbound/kinematics/projectile.hpp
/// \brief The nominal distance a shockwave part `p` has flown at `now`:
///   `min(range, launchSpeedMmPerSecond(weapon) * (now - spawn_timestamp))`, whatever its
///   bounces; 0 for a round without a `Shockwave` row. Pure.
/// \pre `now >= p.spawn.spawn_timestamp`.
[[nodiscard]] MilliMeterF64 shockwaveDistance(ProjectileState const& p, TickPoint now);
/// \brief The contact radius of `p` against agents and flags at `now`: for a `k_shockwave` body
///   `start_radius + (end_radius - start_radius) * shockwaveDistance / range`, for every other
///   body its row's constant `radius`. Non-decreasing in `now`. Pure. \pre as
///   `shockwaveDistance`.
[[nodiscard]] MilliMeterF64 projectileRadius(ProjectileState const& p, TickPoint now);
/// \brief The push one shockwave part `p` gives a target it reaches at `now`:
///   `peak_impulse / pellets * (1 - shockwaveDistance / range)`; 0 for any other round.
///   Non-increasing in `now`, 0 at the range. Pure. \pre as `shockwaveDistance`.
[[nodiscard]] MomentumF64 shockwavePush(ProjectileState const& p, TickPoint now);

// unbound/state/projectile.hpp
/// \brief What a shockwave part has done: the agent ids it pushed (first `agent_count`), the
///   flag round ids it pushed (first `flag_count`), each once, and how many times it bounced
///   (saturating at 255). Empty for every other round. On the wire for shockwave parts only.
struct ShockwaveHits { std::array<std::uint64_t, k_shockwave_max_pushes> agents{};
    U8 agent_count = 0; std::array<std::uint64_t, k_max_teams> flags{}; U8 flag_count = 0;
    U8 bounces = 0; constexpr bool operator==(ShockwaveHits const&) const = default; };
// ProjectileLive: (changed) gains `ShockwaveHits shockwave_hits;`.

// unbound/state/rules.hpp
// SessionRules: (changed) gains `U8 shockwave_damage_percent = 0;  ///< share (0..100) of
//   bluntHitpoints a shockwave push also deals; not serialized, announced via k_sim_rules and
//   re-applied after every applySnapshot, like friendly_fire`.

// src/unbound/net/messages.hpp
// SimRulesData: (changed) gains `U8 shockwave_damage_percent = 0;` (one byte after
//   friendly_fire; decode throws on a value > 100).

// src/unbound/physics/shockwave.hpp
/// \brief Every shockwave part's pushes this tick. For each round with a `k_shockwave` body, not
///   `should_despawn`, in ascending id order, with `R = projectileRadius(p, now)`, `J =
///   shockwavePush(p, now)`, `w = p.live.position`, `v = unit(p.live.velocity)`:
///   - every live, not spawn-held agent not yet in the part's list, other than `p.spawn.owner`
///     unless `p.live.shockwave_hits.bounces >= 1`, whose capsule the sphere of radius `R` swept
///     from `prev_position` to `position` touches (`sweptSphereCapsuleOverlap`), in ascending
///     agent id order while the list has room: velocity += `J / mass * unit(v + unit(c - w))`
///     (`v` when degenerate, `c` the capsule centre), id recorded. When
///     `rules.shockwave_damage_percent > 0` it also deals `percent / 100 * bluntHitpoints(J)`
///     where `damageLands(...)` (shield first, a `DamageEvent` with source `k_boom_blaster`, not
///     midair); at 0 no hitpoints, no `DamageEvent`;
///   - every free flag round (body `k_flag`) the sweep touches by its hit volume, not yet in the
///     list, while it has room: the same direction, `J * k_flag_impulse_scale / flag mass`;
///   - a planted flag the sweep touches: that flag push adds to the tick's unearth sum once.
///   Rounds of any other body are untouched. Deterministic, pure in its arguments.
/// \pre every agent's mass > 0; `rules.shockwave_damage_percent <= 100`; `now` the tick being
///   stepped.
void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::vector<FlagState>& flags,
                          SessionRules const& rules, TickPoint now,
                          std::vector<DamageEvent>& damage_out);

// src/unbound/physics/action_gate.hpp
// FireGateInputs: (changed) gains `bool energy_covers = true;  ///< START-of-tick energy >=
//   fireEnergyCost(weapon)`. fireGate: (changed) also requires it.
// step(): (changed) a fire of a weapon with fireEnergyCost > 0 pays it once after this tick's
//   regen/drain, re-clamped to [0, pool]; on the spawn tick the shooter's velocity gets
//   -recoil_impulse / mass along the launch basis's forward, once per shot.
// stepProjectile: (changed) a k_shockwave part sweeps solids as a point, bounces at
//   restitution 1.0 for its whole life, counts its bounces, and never sets bounced_this_tick.

// unbound/modelling/weapon/weapon_part.hpp
// WeaponPartShape: (changed) gains k_rounded_box: a box whose four edges parallel to `forward`
//   are rounded by `corner_radius`; flat front and rear faces.
// WeaponPart: (changed) gains `MilliMeterI32 corner_radius{}`; > 0 and <= min(right, up) for a
//   k_rounded_box part, 0 for every other shape (static_asserted over the table).

// unbound/modelling/weapon/weapon_geometry.hpp
/// \brief The boom blaster's half width (right), the largest multiple of 10 mm in [130, 400]
///   that the large-gun hold, clearance, idle and tube gates admit.
inline constexpr MilliMeterI32 k_boom_blaster_half_width = /* N11 result */;
/// \brief The mortar's rounded section's corner radius.
inline constexpr MilliMeterI32 k_mortar_corner_radius = 50 * mm;
// weaponBoxHalfExtents(k_boom_blaster) = {k_boom_blaster_half_width, 300 mm, 40 mm};
// weaponBoreHalfExtents(k_boom_blaster) = that box; weaponParts(k_mortar) = one k_rounded_box of
//   its envelope with k_mortar_corner_radius.

// src/unbound/render/entity_effects.hpp
// addWeaponBoxes/addWeaponPart: (changed) a k_rounded_box part is drawn as two oriented boxes
//   (right - r, forward, up) and (right, forward, up - r) and four oriented cylinders of radius
//   r along forward through the section's corner centres (±(right - r), ±(up - r)), r =
//   corner_radius; the union is the rounded box.
```

## Acceptance criteria

- A1 The heavy can equip the boom blaster on its large carrier; no other suit can (`weaponFitsLoadout`); `loadout_N_weapon_M = boom_blaster` parses.
- A2 A shot spawns seven `k_shockwave` parts at the muzzle along N2's directions with the launch basis's velocity. In formation the cluster's cross-section has no gap at any distance (the static_asserted condition). Each part lives 360 ms or until it leaves the map.
- A3 Each part bounces off structures, terrain and region walls with its speed kept, as often as it meets them; its radius and push keep following its age.
- A4 Each part pushes each agent at most once by N6's Δv, enemies and teammates alike. With `shockwave_damage_percent` 0 it deals no hitpoints, no `DamageEvent`, no shield change.
- A5 A part pushes its own shooter only after it has bounced (boom jump). The shooter gets the recoil once per shot on the spawn tick.
- A6 Free flag rounds are pushed once per part by `J · k_flag_impulse_scale`; a planted flag counts it toward unearthing; no flag is force-dropped.
- A7 With `shockwave_damage_percent` p > 0, each push also deals `p/100 · bluntHitpoints(J)` through `damageLands` and the shield; clients predict it identically (the value arrives in `SimRulesData`).
- A8 A shot costs 800 energy once; with less START-of-tick energy the fire is refused on the deciding and the authored path alike.
- A9 `ballisticAimApplies` is false for the boom blaster (no gravity).
- A9b The shotgun's pattern is N17's: a centre and a regular pentagon of tangent 0.03, mean direction on the aim (within 1e-6), distinct heights; its pellet count, damage and rating are unchanged. Issue 26-07-19-06 (d) is deleted.
- A10 The width is N11's: `W` passes G1–G5, `W + 10 mm` fails one, every trial logged. `k_hold_cover_residuals` carries the regenerated rows. The heavy's hold curve is unchanged.
- A11 The mortar is drawn as a rounded box of its unchanged envelope; every checker result for the mortar is unchanged (a `k_rounded_box` checks as its box).
- A12 The parts draw as translucent charcoal spheres growing and fading in 3D, as circles in 2D, with no tracer and no bounce cue; the fire cue is the `boom_blaster` family, once per shot.
- A13 `k_snapshot_format_version` is 63; snapshots round-trip a part with full lists and a bounce count; a count above capacity is rejected; the kernel hash is re-pinned in a commit that says why.
- A14 `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass; the scene script runs at 1280×720.

## Test contract

Name relations, not literals: "the whole cluster's push at the muzzle equals the row's peak", not 8 000. The documented contract numbers are the CSV launch speed (250 km/h), the 7-part hexagon with its 15° turn, the gap-free factor, the [0, 100] range of the damage rule and N11's ranges.

- `Shockwave` table and pattern:
  - a row exactly for shockwave bodies with `pellets == 7`;
  - ranges; `launch_speed · lifetime` within 1 mm of `range`;
  - the gap-free condition; distinct `up_mix`; ring entries on the circle of `k_shockwave_ring_tan`, 60° apart.
- `fireEnergyCost`: the row's cost for the boom blaster, 0 otherwise.
- `pelletMix`: the shotgun's entries equal `k_shotgun_pattern`; the boom blaster's equal `k_shockwave_pattern`; `{0, 0}` elsewhere and past the end.
- `k_shotgun_pattern`: the centre `{0, 0}`; five ring entries on the circle of `k_shotgun_ring_tan`, 72° apart; mean within 1e-6 of `{0, 0}`; distinct `up_mix`. Fired shotgun pellets: the mean of the six launch directions equals the centre pellet's within 1e-6 rad; every ring pellet's angle off it is `atan(k_shotgun_ring_tan)` within 1e-6 rad. The existing relation test passes unedited.
- `shockwaveDistance`, `projectileRadius`, `shockwavePush`:
  - 0 / start radius / `peak / 7` at age 0; range / end radius / 0 at and after the lifetime; linear between; monotone;
  - unchanged by a bounce (same age, other velocity);
  - every other body's radius its row constant and push 0.
- Gap-free formation (geometric test): at sample distances 0.5, 5, 12.5, 25 m, every point of a grid over the hexagon of the six ring centres (at their actual positions after flight, lag included) lies inside some part's sphere.
- `applyShockwavePushes`:
  - one agent in reach of one part gets exactly N6's Δv; a second call adds nothing; an agent covered by all seven parts at the muzzle gets the peak in total;
  - the owner is not pushed by an unbounced part and is pushed once by a part with `bounces >= 1`;
  - teammates with friendly fire off are pushed; with damage percent 0 nobody loses hitpoints and no `DamageEvent` appears;
  - with percent p: hitpoints `p/100 · bluntHitpoints(J)` per push, shield first, gated by `damageLands`, `DamageEvent` source `k_boom_blaster`;
  - spawn-held and dead agents are skipped; the 17th agent of one part is not pushed by it;
  - an agent outside the sweep is untouched; direction straight along `v` for an agent dead ahead, tilted outward off-axis;
  - free flag rounds once per part with the flag scale; a planted flag's unearth sum gains it;
  - other bodies untouched; deterministic, including the order with equal distances.
- `stepProjectile` for a part:
  - no gravity;
  - bounces off a structure, the ground and a region wall with `|v|` kept and the normal component reversed, counting each bounce;
  - leaves the map; passes through agents;
  - `bounced_this_tick` stays false.
- `resolveProjectileCollisions`: a part passing through an agent leaves it unhurt and the part alive. The protector ignores parts.
- Fire:
  - the energy gate on both paths (just below cost refused; at cost fires once and leaves `energy − cost` after regen); overcharged still fires;
  - seven parts spawned with consecutive ids; recoil Δv once.
- Rules: `SimRulesData` round-trip with the new byte, > 100 rejected; the config key's range; the client re-applies it after `applySnapshot`.
- `ballisticAimApplies` false with the boom blaster on the large carrier.
- Serialization: round-trip with empty and full lists and a bounce count; overfull counts rejected; non-shockwave rounds carry no extra bytes; version 63.
- Geometry:
  - the boom blaster's box is `(k_boom_blaster_half_width, class length, 40)`, within [130, 400], on a rail;
  - the mortar's single part is a `k_rounded_box` equal to its envelope; the corner-radius static rules;
  - the checkers give a `k_rounded_box` the same result as the same `k_box`.
- Render:
  - `addWeaponPart` of a `k_rounded_box` emits two boxes and four cylinders whose union's bounding box is the part's box;
  - each part's head is one translucent sphere of `projectileRadius`, no tracer.
- Sound: `fireFamily(k_boom_blaster)` is `boom_blaster`, distinct; one fire cue per shot; `hasFlyby` false; no bounce cue for parts.
- Rating: `ratingApplies` false.
- Smoke (`stepWorld`, testbed):
  - Scenario 1: a heavy fires at a light 10 m ahead, a teammate medium 3 m to the side of the line and a free flag 15 m ahead. The light leaves along the documented direction with the sum of the parts that reached it and takes no damage. The medium is pushed only by the parts that reach it. The flag is pushed. The heavy recoils and pays the cost once.
  - Scenario 2 (boom jump): a standing heavy fires 60° down at the floor. Parts bounce, at least one comes back through the shooter, and the heavy's vertical velocity rises beyond the recoil's share alone.
  - Scenario 3: with `shockwave_damage_percent` 10, scenario 1's light takes 10 % of the rule's hitpoints per push.
  - Two runs give identical states, and a client re-simulating the parts sees the same radii and bounces.
- Must not be tested: the tuning values (radii, range, peak, recoil, cost, cooldown, ring tangent beyond the gap-free relation) beyond their stated relations, `W`'s value, the sound recipe's numbers, colours, alpha.

## Playtest steps

`./play --host`, testbed, `bots = 3`, `bot_team = 2`, you team 1 on the heavy with the boom blaster; `friendly_fire 0`; `shockwave_damage_percent 0` unless stated.

1. Fire at a bot 3 m away, then at one 20 m away, then at one standing 4 m off your line at 15 m.
   - Correct: a dark translucent cluster growing as it flies; the near bot is thrown far, the far one nudged, the off-line one clipped by a part or two and nudged sideways; no hit marker, no health loss; your heavy rocks back a little.
   - Wrong: damage numbers, a hit confirm, a hole in the cluster you could slip through.
   - Over-corrected: the near bot barely moves (not "exceptional"), or a light thrown across the map.
2. Fire at a wall 5 m away and into a corridor or room.
   - Correct: the parts ricochet off and spread through the room, pushing whoever they reach; they fade within about a third of a second.
3. Boom jump: stand, look about 60° down, fire.
   - Correct: the rebound lifts you clearly, more than the recoil alone; a running jump plus a boom jump gains height.
   - Wrong: no lift, or launched sky-high.
4. Fire five times in a row while jetting.
   - Correct: energy drops by a fifth each shot; with too little energy the gun does not fire.
5. Stand next to a teammate bot and fire past it, the cluster's edge brushing it.
   - Correct: the teammate is pushed by a part or two, unhurt.
6. CTF (`game_mode ctf`): fire at a dropped flag 10 m away and at an enemy carrier.
   - Correct: the loose flag slides or flies off; the carrier is thrown but keeps the flag.
7. Damage toggle: restart the host with `shockwave_damage_percent 10`, repeat step 1 at 3 m on a light bot.
   - Correct: roughly 90 hp at point-blank (10 % of the rule's 880 hp at 3 m, about a sixth of a disc S's blast centre), less far out; report whether 10 % feels right.
8. Look at the gun on the large arm at rest (third person back) and fire at −80, 0 and +80 view pitch; in first person at level aim.
   - Correct: a broad flat charcoal slab; it hangs across the back without touching the tubes or the utility arm; it never enters the head or blocks most of the screen at level aim.
9. Equip the mortar.
   - Correct: a box with rounded long edges; held and hung where it was.
10. Shotgun (any suit, side-arm slot): fire at a flat wall 10 m away, ten shots without moving.
    - Correct: six marks per shot in an even ring around one centre mark, centred on the crosshair.
    - Wrong: the group drifting up or to one side.
11. Listen from a second client 30 m away.
    - Correct: the loudest gun in the game; one boom per shot.

## Sequencing

1. **Enums and tables (green).**
   - The three enum values; the rows; `shockwave.hpp` (row, pattern, static_asserts); `fireEnergyCost`; `pelletMix`; the shotgun's new `k_shotgun_pattern` (N17) and its tests; `referenceWeapon`; `payloadExplodes`; `ratingApplies` and its test list; fixtures.
   - `weaponBoxHalfExtents`/`weaponBoreHalfExtents` cases with the start width 200 mm.
   - The snapshot version bump and the kernel hash re-pin.
   - Builds and passes alone.
2. **Kinematics and state (green).** `shockwaveDistance`, `projectileRadius`, `shockwavePush`; `ShockwaveHits` in `ProjectileLive`; its serialization; tests (incl. the gap-free formation test).
3. **Flight and pushes (green).**
   - `spawnFromBasis` through `pelletMix`; `stepProjectile`'s shockwave branch (point contact, bounce, count, no bounce cue); the skips in `resolveProjectileCollisions` and the protector;
   - `applyShockwavePushes` with damage percent fixed at 0 and its call; the owner-after-bounce rule; the recoil; the energy gate;
   - tests; smoke scenarios 1 and 2. Kernel hash re-pinned again if it moved.
4. **Damage rule (green).** `SessionRules`, `SimRulesData`, the config key, the server/client plumbing, the damage branch of `applyShockwavePushes`; tests; smoke scenario 3.
5. **Presentation (green).** The part draw (3D, 2D), the trail window, the fire cue.
6. **Rounded box (green).** `k_rounded_box`, `corner_radius`, the checker sites, the 3D and 2D draw, the mortar's part; tests.
7. **Width fit (green).**
   - N12's stand-in; N11's procedure; paste `k_boom_blaster_half_width`;
   - regenerate `k_hold_cover_residuals` (`bazel run //tools/arm_layout:search -- --hold --suit heavy --class large --report`); `--tubes --report` if the stand-in changed; all gates green.
8. **Picture and notes.** `boom_blaster_a_fire.sh`; trim issue 26-09-29-03 (b) to tilt readability; report the deviation text (B7) to the orchestrator.

Not parallel with any plan touching `unbound/common/weapon/`, `unbound/state/{projectile,rules}.hpp`, `src/unbound/sync/serialization.*`, `src/unbound/net/messages.*`, `src/unbound/physics/{projectile,world_step,action_gate,physics_world}*`, `unbound/modelling/weapon/`, `unbound/modelling/suit/hold_table.hpp`, `src/unbound/render/entity_effects.*` or `tools/arm_layout` (every plan bumping the snapshot version conflicts).

Stop conditions:
- (1) No `W` ≥ 130 mm passes G1–G5 (the class width already fails). Report the failing gate per trial; the developer decides between a thinner or shorter box and refining the heavy's large hold curve.
- (2) G5 fails for the boom blaster but not the mortar at every `W`. Report the tube clearance; the developer decides whether the tube keys are re-searched.
- (3) Smoke scenario 2 gives no lift because no part returns through the shooter (the point contact sends the rebound past the capsule). Report the parts' paths; the developer decides between widening the rebound (a contact radius) and accepting it.
- (4) Any existing test outside this plan's families fails after step 1 (an enum shift reaching a pinned value). Report it; do not edit the pin without saying why in the commit.

## Out of scope / follow-ups

- Line of sight for a part's push through thin walls.
- Kill credit for a death caused by a pushed flight; a "shoved" feed line.
- A HUD readout of the energy cost and of a refused shot.
- A per-cue attenuation range for "very loud" (N14); a soft bounce cue.
- Mesh-mode weapon meshes; rounded shapes for other guns; the mortar's tilt readability (26-09-29-03).
- Pushing other rounds and deployables.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - CSV: 250 km/h, heavy-only (large category), energy magazine, "rof medium" for the cooldown band;
  - developer: an even shotgun pattern; push only by default, a growing wave, energy per shot, teammates, recoil, loose flags, bouncing, a cluster of parts, boom jumping after a bounce, the 0..100 % damage rule, charcoal, flat and as broad as fits, rounded mortar;
  - engineering: the shotgun's pentagon of tangent 0.03 turned 9° (today's spread kept); 7 parts in a hexagon (exact gap-free rule), the ring tangent 0.1, the 15° turn, the 0.64 margin, range 25 m, part radii 0.15 → 1.65 m, peak 8 000 N·s, recoil 2 000 N·s, cost 800, cooldown 1.2 s, thickness 80 mm, width range [130, 400] in 10 mm, hit-list sizes, corner radius 50 mm, alpha 0.3, the sound recipe.
- [x] No new dependency edge violates MAP.md: `shockwave.hpp` inside `//unbound/common:weapon`; `pelletMix` in the same package; kinematics, state, physics, net and config read them as they read the existing tables and `friendly_fire`; render and audio as today.
- [x] Simulation invariants hold: every part's radius and push are pure functions of age; ordering fixed by ids; fixed-point state (ids and counts); `stepWorld` stays pure; the damage rule is session state announced like `friendly_fire`.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner:
- `W` itself; whether a broad slab passes the ±10° first-person cover gate at any width above the class's (stop condition 1).
- Whether a point-contact rebound reliably returns through the shooter for a boom jump (stop condition 3).
- Whether the 16-agent cap per part is ever reached.
- The planted-flag unearth sum's exact entry point (the coder follows the blast path's).
