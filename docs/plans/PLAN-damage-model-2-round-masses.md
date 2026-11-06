# PLAN-damage-model-2-round-masses: a round's mass per weapon, lighter bullets, discs by size

Status: ready
Pair: normal (small data change plus one helper, but it changes sim behaviour and re-pins the kernel hash)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning" (impulse grenade item), and the damage model series decided with the developer (`PLAN-damage-model-1-blasts.md`, "Out of scope / follow-ups", part 2).
Concept sources: none of the guidance CSVs states a projectile mass. `guidance/unbound - weapons - public summary.csv` row `,chaingun,"heavy fast projectiles, high rof, small spinup time, no reload, best at continuous damage",` ("heavy" relative to other bullets; the developer set the mass, see below). No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**Runs after `PLAN-damage-model-1-blasts.md` has landed.** Both edit `src/unbound/physics/projectile.hpp` and re-pin the kernel hash; the numbers below assume part 1's κ = 1/16 hp per N·s.

Developer decisions (planning session):
- "Light bullet weight is fine, I used the weight of the complete bullet before, not of the actually ejected part." Bullet body 0.15 -> **0.04 kg**.
- "Rail slug mass may stay." Rail slug stays **0.1 kg**.
- "Discs and shurikens: body mass increases for both with size 4/5/6 kg." Disc launcher and shuriken launcher S / M / L fire **4 / 5 / 6 kg** rounds.

## Goal

A round's mass becomes a property of the weapon that fires it, so the six launchers that share the disc body can differ by size, and the bullet's mass becomes the ejected projectile's. This is part 2 of the damage model series: part 3 derives every direct hit's push and damage from the round's mass through one contact rule, so the masses have to be right first.

## Scope

- In:
  1. New leaf header `unbound/common/weapon/round_mass.hpp`: extension `weapon::RoundMass`, its table, and `weapon::roundMass(WeaponType)`: the row's mass if the weapon has one, else its body's `weapon::describe(projectile(w)).mass`.
  2. `k_projectiles` body rows: `k_bullet_light` mass 0.15 -> 0.04 kg; `k_disc` mass 6 -> 4 kg (the S round).
  3. `RoundMass` rows: `k_disc_launcher_m` and `k_shuriken_launcher_m` 5 kg, `k_disc_launcher_l` and `k_shuriken_launcher_l` 6 kg.
  4. `ChaingunRound::mass()` and `DiscProjectile::mass()` (`src/unbound/physics/projectile.hpp`) read the body table; their literal `k_mass` members go.
  5. Every reader of a flying round's mass reads `weapon::roundMass(p.spawn.weapon)`: the agent contact and pair pass of `resolveProjectileCollisions`, the blast push on free rounds in `applyExplosionForce`, and the blunt branch of `directImpactHitpoints`.
- Out:
  - Direct-hit damage and push of penetrating rows (bullets, shurikens, bolts, rail): they stay on `hit_impulse` until part 3. Bullet and shuriken mass change no damage in this plan.
  - The contact function, yields, `k_penetration_factor`: part 3.
  - Flag, grenade, mortar, ball, bolt, rail slug, mine, shockwave bodies: unchanged. The flag's mass readers (`physics/flag_hit_volume.cpp:115`, `physics/shockwave.cpp:58`, `physics/grapple_step.cpp:732`, `kinematics/flag.hpp:53`, `game/flag.hpp:110-112`) read `k_flag` / `k_grenade` bodies by type and stay as they are.
  - New `ProjectileType`s for the disc sizes (rejected: `k_disc` is switched on in render, audio, modelling, the scene viewer and `projectile_properties.hpp`; a per-weapon mass touches none of them).
  - Making the other entity classes' masses (`TestBall`, `GrenadeProjectile`, `MortarShell`) read the table (issue `low-26-09-19-14` item (a)); only the two whose value changes are converted here.
  - Capping the blast push on small rounds (see "Out of scope / follow-ups").

## Current state

Read on main at `e676f12` (part 1 landed: κ = 0.0625, `k_penetration_factor` 16; kernel hash `0x036f5fc9f508a1c8`).

- `unbound/common/weapon/projectiles.hpp` (`//unbound/common:weapon`): `k_projectiles`, one `ProjectileDescription` per `ProjectileType`. `k_bullet_light` `.mass = 0.15 * kg` (line 46), `k_disc` `.mass = 6.0 * kg` (line 54), `k_rail_slug` 0.1 kg, `k_bolt` 0.3 kg, `k_grenade` / `k_launcher_grenade` `k_grenade_mass` 1.2 kg, `k_mortar_shell` 10 kg, `k_ball` 5 kg, `k_flag` 10 kg, `k_grapple_hook` none (0).
- `unbound/common/weapon/weapons.hpp`: `k_disc` is the body of six rows: `k_disc_launcher_s/m/l` (lines 199-237, payload `k_explosive`, no `hit_impulse`, launch speed 138'889 mm/s) and `k_shuriken_launcher_s/m/l` (lines 238-280, payload `k_kinetic`, `hit_impulse` 665 / 831 / 998 N·s, same launch speed). `k_bullet_light` is the body of `k_pistol`, `k_shotgun` and `k_chaingun_s/m/l` (lines 80, 93, 160, 175, 190); the protector fires `k_chaingun_s` rounds (`protector.hpp`, `Protector::gun`).
- `unbound/common/extension.hpp`: the sparse per-row extension mechanism (`ExtensionEntry<Key, Ext>`, `ExtensionTable<Ext>` specialisation, `extension<Ext>(key)` returning a pointer or `nullptr`). `unbound/common/weapon/explosion.hpp` is the model to copy (table, registration after `namespace weapon`, `consteval` invariants with `static_assert`).
- `unbound/common/weapon/weapon_description.hpp:31-36`: `Firing::hit_impulse` Doxygen says a round of a row without `hit_impulse` "deals the blunt damage of its body's mass and relative speed (directImpactHitpoints in game/direct_hit.hpp)".
- `unbound/game/direct_hit.hpp` (`//unbound/game:direct_hit`, deps `:damage`, `//unbound/common:units`, `//unbound/common:weapon`): `directImpactHitpoints(w, relative_speed)`; the blunt branch is `bluntHitpoints(weapon::describe(weapon::projectile(w)).mass * relative_speed)` (line 37). Readers: `physics/projectile.cpp` `projectileImpactDamage`, `game/weapon_ttk.cpp:81` (`directHit`, read by `tools/info_stats` as `impact_hp`).
- `src/unbound/physics/projectile.cpp` (`//src/unbound/physics:sim`):
  - `resolveProjectileCollisions` copies `properties[i] = weapon::describe(projectileBody(p))` (line 757) and reads `properties[i].mass` in the bouncing agent contact (line 907) and the pair pass (lines 1103-1104 one-triggers, inelastic; 1117-1118 neither triggers).
  - A bullet triggers on contact, so in the pair pass it gives the other round (ball, flying flag, shuriken) the perfectly inelastic outcome with the bullet's mass; a flag then keeps `k_flag_impulse_scale` of that change (`scaledFlagVelocity`, line 152).
  - A bullet meeting an exploding round detonates it with no momentum exchange (lines 1060-1076).
- `src/unbound/physics/explosion.cpp:107-122` (`applyExplosionForce`): every free, armed, non-shockwave round gets `explosionVelocityDelta(..., properties.mass)` = `f * J / mass`, unbounded, with `properties = weapon::describe(projectileBody(p))` (line 113). The Doxygen at `src/unbound/physics/explosion.hpp:44-47` says "(the body's `weapon::describe` mass)".
- `src/unbound/physics/projectile.hpp` (`//src/unbound/physics:types`): entity classes with literal masses. `ChaingunRound::k_mass = 0.15 * kg` (line 142, with a comment block about its mass at 133-141 and a class `\detail` at 118-120 about "a much smaller/lighter round"), `DiscProjectile::k_mass = 6.0 * kg` (line 168). No production code calls `mass()`; `projectile_test.cc` compares them with the body table (`PhysicsPropertiesForProjectileTest.*`) and pins literals (`ChaingunRoundTest.MatchesChosenConstants` 0.15 kg, the disc test 6 kg). Doxygen of `resolveProjectileCollisions` says "radius/mass/restitution looked up via weapon::describe(projectileBody(p))" (line 528) and "masses from the bodies" (line 621).
- Air drag is a deceleration coefficient per mm (`ProjectileDescription::air_drag`, applied as `-air_drag * |v| * v` in `stepProjectile`), not divided by mass: flight paths do not change.
- `tools/info_stats`, `serve/config_server`, `game/loadout_stats`: print no round mass (only suit masses, `info_stats.cpp:100`). `info_stats`'s `impact_hp` follows `directHit` by itself.
- Issues: `nit-26-09-19-09-projectile-tracer-nits.md` item (c) ("`ChaingunRoundTest.MatchesChosenConstants` pins the literal 0.15 kg ... Single-source it") is closed by scope item 4. `low-26-11-03-06-retune-coupled-tests.md` lists tests that pin tuning values.
- `docs/PLAYTEST.md` P-WPN-08 says "chaingun hits nudge a 5 kg ball (~24 m/s per hit)".

## Design

New leaf header in `//unbound/common:weapon`; no new target, no new dependency edge (every reader already depends on `//unbound/common:weapon`). No wire or snapshot-layout change: masses are compiled tables, not state.

### Numbers

| Weapon rows | Round mass old -> new | Source |
|---|---|---|
| `k_pistol`, `k_shotgun`, `k_chaingun_s/m/l` (body `k_bullet_light`) | 0.15 -> 0.04 kg | developer (the ejected projectile, not the cartridge) |
| `k_railgun` (body `k_rail_slug`) | 0.1 kg | developer (unchanged) |
| `k_disc_launcher_s`, `k_shuriken_launcher_s` (body `k_disc`) | 6 -> 4 kg | developer |
| `k_disc_launcher_m`, `k_shuriken_launcher_m` (`RoundMass` row) | 6 -> 5 kg | developer |
| `k_disc_launcher_l`, `k_shuriken_launcher_l` (`RoundMass` row) | 6 kg | developer |
| every other row | its body's mass, unchanged | |

The `k_disc` body carries the S mass, so `referenceWeapon(k_disc)` (`k_disc_launcher_s`) and `DiscProjectile` stay consistent with the body table; only M and L need a row.

What changes (κ = 1/16 after part 1; recomputed from the masses):
- Blunt direct part of a disc (`directImpactHitpoints`, blunt branch, at launch speed 138.889 m/s): `llround(κ * m * 138.889)` = S 35, M 43, L 52 hp (after part 1 all three are 52). Its blast is unchanged.
- Blast push on a free round, `f * J / m`: disc S rounds and shuriken S rounds get 1.5x, M 1.2x, L unchanged; bullets 3.75x.
- Pair pass, a bullet triggering on another round: the other round's velocity change is `m_bullet / (m_bullet + m_other) * w_n` (perfectly inelastic). On a 5 kg ball at 833.3 m/s: 24.3 -> 6.6 m/s. On a flying 10 kg flag: 1.23 -> 0.33 m/s after the 0.1 flag share.
- Bouncing contact (ball, unarmed round on an agent) and pair pass of discs and shurikens: by their new masses.
- Unchanged: every damage and push of a direct hit by a bullet, shuriken, bolt or rail slug (they read `hit_impulse`); flight paths (drag is mass-free); explosions.

### Public API sketch

`unbound/common/weapon/round_mass.hpp` (new, added to `hdrs` of `//unbound/common:weapon` in `unbound/common/BUILD.bazel`; includes `unbound/common/extension.hpp`, `unbound/common/units.hpp`, `unbound/common/weapon/projectiles.hpp`, `unbound/common/weapon/weapons.hpp`):

```cpp
namespace unbound {
inline namespace common {
namespace weapon {

/// @brief The mass of the round a weapon fires, where it differs from its body's
///        (`ProjectileDescription::mass`): the body is shared by several weapon rows, the round's
///        mass is the weapon's.
struct RoundMass {
    KilogramF64 mass = 0.0 * kg;
};

/// @brief \ref RoundMass of every weapon whose round is heavier or lighter than its body
/// @details The disc launchers and shuriken launchers share the `k_disc` body, whose mass is the
///          S round's; the M rounds are 5 kg and the L rounds 6 kg. A disc launcher and a
///          shuriken launcher of the same size fire rounds of equal mass.
inline constexpr std::array k_round_mass_extensions =
    std::to_array<ExtensionEntry<WeaponType, RoundMass>>({
        {.key = WeaponType::k_disc_launcher_m, .value = {.mass = 5.0 * kg}},
        {.key = WeaponType::k_disc_launcher_l, .value = {.mass = 6.0 * kg}},
        {.key = WeaponType::k_shuriken_launcher_m, .value = {.mass = 5.0 * kg}},
        {.key = WeaponType::k_shuriken_launcher_l, .value = {.mass = 6.0 * kg}},
    });

}  // namespace weapon

/// @brief registers \ref weapon::k_round_mass_extensions
template <>
struct ExtensionTable<weapon::RoundMass> {
    static constexpr auto const& k_entries = weapon::k_round_mass_extensions;
};

namespace weapon {

/// \brief The mass of one round `w` fires: its \ref RoundMass row's mass if it has one, else its
///   body's, `describe(projectile(w)).mass`. 0 for a weapon whose body has no mass (`k_none`:
///   melee, placed items; `k_grapple_hook`). Pure, constexpr.
/// \pre `w` is a valid `WeaponType` (`toUnderlying(w) < toUnderlying(WeaponType::k_count)`);
///   violated: undefined (out-of-range table read).
/// \detail Every physics reader of a flying round's mass goes through this (the agent contact
///   and pair pass of `resolveProjectileCollisions`, the blast push on free rounds in
///   `applyExplosionForce`) and so does the blunt branch of `directImpactHitpoints`. A body's own
///   `ProjectileDescription::mass` is read directly only where the body, not a weapon, is meant
///   (the flag, the grenade body in `game/flag.hpp`).
[[nodiscard]] constexpr KilogramF64 roundMass(WeaponType w);

}  // namespace weapon
}  // namespace common
}  // namespace unbound
```

Invariants in the same header (`consteval` + `static_assert`, as in `explosion.hpp`):
- every `RoundMass` row has `mass > 0` and its weapon's body is not `ProjectileType::k_none`, message "every RoundMass row has a positive mass and a flying body";
- every `RoundMass` row's weapon fires `ProjectileType::k_disc`, message "only the disc-body launchers override their round's mass" (the only reason a row exists today; a new body class drops this assert in its own plan).

`unbound/common/weapon/projectiles.hpp`: `k_bullet_light` `.mass = 0.04 * kg`, `k_disc` `.mass = 4.0 * kg`. A `//` comment on the `k_disc` row: "mass: the S round's; the M and L launchers fire heavier rounds (round_mass.hpp)". A `//` comment on the `k_bullet_light` row: "mass: the ejected projectile, not the cartridge".

`unbound/common/weapon/weapon_description.hpp`, `Firing::hit_impulse` Doxygen: "...deals the blunt damage of its body's mass and relative speed" becomes "...deals the blunt damage of its round's mass (`roundMass`, round_mass.hpp) and relative speed".

`unbound/game/direct_hit.hpp`, `directImpactHitpoints` `\detail`: "Every other row is blunt: `llround(bluntHitpoints(weapon::roundMass(w) * relative_speed))`. 0 at `relative_speed == 0`, and 0 for a row whose round has no mass." Implementation reads `weapon::roundMass(w)`; include `unbound/common/weapon/round_mass.hpp`. Signature unchanged.

`src/unbound/physics/projectile.hpp`:
- `ChaingunRound::mass()` returns `weapon::describe(projectileKind()).mass`; `k_mass` and its comment block (lines 133-142) are deleted. The class `\detail` becomes: "Its 60 mm sphere is a hit volume sized to be seen and hit, not the bullet's size; its mass is the `k_bullet_light` body's, the ejected projectile's (`weapon::describe`)."
- `DiscProjectile::mass()` returns `weapon::describe(projectileKind()).mass` (the S round's); `k_mass` is deleted. Its `\brief` gains: "Its mass is the `k_disc` body's, the S launchers' round; the M and L launchers fire heavier rounds (`weapon::roundMass`)."
- `resolveProjectileCollisions` Doxygen: "radius/mass/restitution looked up via weapon::describe(projectileBody(p))" becomes "radius and restitution looked up via `weapon::describe(projectileBody(p))`, mass via `weapon::roundMass(p.spawn.weapon)`"; "masses from the bodies" (pair pass) becomes "masses `weapon::roundMass` of each round's weapon".

`src/unbound/physics/projectile.cpp`: after `properties[i] = weapon::describe(projectileBody(p));` set `properties[i].mass = weapon::roundMass(p.spawn.weapon);` with a `//` comment "a round's mass is its weapon's". Lines 907, 1103-1104, 1117-1118 then read the round mass unchanged.

`src/unbound/physics/explosion.cpp`: the free-round push passes `weapon::roundMass(p.spawn.weapon)` instead of `properties.mass`. `src/unbound/physics/explosion.hpp` Doxygen: "(the body's `weapon::describe` mass)" becomes "(`weapon::roundMass(p.spawn.weapon)`)".

### Blast radius

Tree: 1212 targets.

| Header | Target | Dependents | Step |
|---|---|---|---|
| `unbound/common/weapon/round_mass.hpp` (new), `projectiles.hpp`, `weapon_description.hpp` (Doxygen) | `//unbound/common:weapon` | 894 | 1 |
| `unbound/game/direct_hit.hpp` | `//unbound/game:direct_hit` | 343 (inside the 894) | 1 |
| `src/unbound/physics/projectile.hpp` | `//src/unbound/physics:types` | 233 (inside the 894) | 1 |
| `src/unbound/physics/projectile.cpp`, `explosion.cpp`, `explosion.hpp` | `//src/unbound/physics:sim` | 225 | 2 |

`//unbound/common:weapon` is included by most of the tree; step 1 adds one header and changes two values and one comment, so no dependent's API changes. Expected size: 9 production files (1 new) plus `BUILD.bazel`, 3 modules (`common`, `game`, `physics`), about 40 coder turns (two full rebuilds; retargeting the tests that pin 0.15 kg, 6 kg, the disc's direct damage or the chaingun push on a ball dominates).

### Derived data

- Kernel identity hash (`src/unbound/physics/kernel_identity_test.cc`): re-pin in each step whose run fails it; the commit message names the rule. The orchestrator copies the final hash into STATUS's version block.
- Snapshot version: unchanged (no serialized field). Old replays replay differently (dev only).
- Info page (`tools/info_stats`): `impact_hp` of the disc launchers follows `directHit` (S 35, M 43, L 52 after part 1); regenerated from the tables, no reference file to update.
- TTK model (`game/weapon_ttk`): disc S and M direct parts drop; follows by itself. Weapon rating: unaffected (`nominalShotDamage` reads the blast for discs and `hit_impulse` for shurikens and bullets).
- `docs/PLAYTEST.md` P-WPN-08 "(~24 m/s per hit)" becomes "(~7 m/s per hit)" (orchestrator, on landing).
- `docs/MAP.md` `//unbound/common` weapon line: add `round_mass` to the per-row extensions (orchestrator).
- `docs/issues/nit-26-09-19-09-projectile-tracer-nits.md`: item (c) deleted (orchestrator; the coder may not edit `docs/`). The issue's other items and its `\todo` link on `ChaingunRound` remain.
- No hold tables, layouts, baked maps or relation margins involve round masses.

## Acceptance criteria

1. `unbound/common/weapon/round_mass.hpp` exists with `RoundMass`, `k_round_mass_extensions` (exactly the four rows of the Numbers table), its `ExtensionTable` registration, the two `static_assert` invariants and `roundMass` as sketched; it is in `hdrs` of `//unbound/common:weapon`.
2. `k_projectiles`: `k_bullet_light` mass 0.04 kg, `k_disc` mass 4 kg, `k_rail_slug` 0.1 kg; every other body row unchanged.
3. `grep -n "k_mass" src/unbound/physics/projectile.hpp` shows no `ChaingunRound` or `DiscProjectile` member; both `mass()` return the body table's value.
4. `src/unbound/physics/projectile.cpp` sets each round's collision mass from `weapon::roundMass(p.spawn.weapon)`; `src/unbound/physics/explosion.cpp` passes `weapon::roundMass(p.spawn.weapon)` to the free-round push; `unbound/game/direct_hit.hpp`'s blunt branch reads `weapon::roundMass(w)`.
5. `grep -rn "describe(projectileBody(p)).mass\|properties.mass" src/unbound/physics/explosion.cpp` finds nothing.
6. Doxygen of `Firing::hit_impulse`, `directImpactHitpoints`, `applyExplosionForce` and `resolveProjectileCollisions` names `roundMass` as sketched.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` green.
8. `kernel_identity_test` re-pinned in the commits that change the sim; their messages name the change.
9. Retargeted tests assert relations to `roundMass`, the body table or `DiscProjectile::mass()` / `ChaingunRound::mass()`, not the literals 0.04, 4, 5 or 6 kg.

## Test contract

- `weapon::roundMass(w)`:
  - Class "has a `RoundMass` row" (`k_disc_launcher_m/l`, `k_shuriken_launcher_m/l`): equals `extension<RoundMass>(w)->mass`.
  - Class "no row, body with mass" (every other row with a flying body, e.g. `k_disc_launcher_s`, `k_shuriken_launcher_s`, `k_chaingun_s`, `k_railgun`, `k_grenade_launcher_m`, `k_mortar`, `k_ball_launcher`): equals `describe(projectile(w)).mass`. Sweep every `WeaponType` below `k_count` for the two classes.
  - Class "no mass" (`k_sword`, `k_protector`, `k_grapple`, `k_none`): 0.
  - Relations: for each size X in S, M, L, `roundMass(k_disc_launcher_X) == roundMass(k_shuriken_launcher_X)`; `roundMass(S) < roundMass(M) < roundMass(L)` for both families; `roundMass(k_disc_launcher_s) == describe(k_disc).mass`; the five `k_bullet_light` rows equal each other and `describe(k_bullet_light).mass`; `roundMass(k_railgun) == describe(k_rail_slug).mass`.
  - Usable in a constant expression (`static_assert`).
  - Precondition violation (`w >= k_count`): undefined; not tested.
- `directImpactHitpoints(w, v)` on the blunt branch (disc launchers): equals `llround(bluntHitpoints(roundMass(w) * v))`; at the same `v > 0`, L >= M >= S, and L > S at launch speed. Penetrating rows (shurikens, bullets): unchanged, `llround(penetratingHitpoints(hit_impulse * v / launch_speed))`, whatever `roundMass` says.
- `applyExplosionForce` on free rounds: a disc S round and a disc L round at the same offset from one blast (falloff equal) get velocity changes in the same direction whose magnitudes have the ratio `roundMass(L) / roundMass(S)` (S larger), within 1 mm/s rounding. A shuriken M round gets the same change as a disc M round.
- `resolveProjectileCollisions`, pair pass: a chaingun round (triggers) hitting a free, armed ball head on: the ball's velocity change along `n` is `roundMass(k_chaingun_s) / (roundMass(k_chaingun_s) + describe(k_ball).mass)` times the normal closing speed, within 1 mm/s (the ball, bouncy without a fuse, does not trigger; the bullet, impact, does).
- `ChaingunRound::mass() == describe(k_bullet_light).mass`, `DiscProjectile::mass() == describe(k_disc).mass`.
- Smoke (through `stepWorld`): an impact-chassis explosive grenade bursts on flat ground; on that tick a free disc S round and a free disc L round (owner far away, flying horizontally, away from each other and from every agent) sit at equal distance inside half the blast radius, mirrored about the centre. On the next state, the S round's velocity change has magnitude `roundMass(k_disc_launcher_l) / roundMass(k_disc_launcher_s)` times the L round's, within 1 mm/s, and points away from the centre.
- Must not be tested: the literals 0.04, 4, 5, 6 kg; the disc direct damages 35 / 43 / 52; the ball's 6.6 m/s; how far a flag moves under fire.

## Playtest steps

Next free IDs: `P-WPN-64` (part 1 reserves `P-WPN-63`, `P-MOV-24`).

The disc direct-hit change (S 52 -> 35 hp on top of a 500 hp blast) is too small to judge by eye; the tests carry it.

- P-WPN-64 Round masses (`testbed`, `bots 1`, tdm; 3D):
  - Ball launcher, then a chaingun stream at the flying ball: each hit nudges it a little (about 7 m/s), a stream still deflects it. Wrong: one hit shoves it away as before. Over-corrected: the ball ignores the stream.
  - Disc S and L in flight past a grenade blast: the S is thrown off course more than the L.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own and is one commit.

1. Data and the helper (one rebuild of most of the tree): new `unbound/common/weapon/round_mass.hpp` and its `hdrs` entry in `unbound/common/BUILD.bazel`; `projectiles.hpp` bullet and disc masses and row comments; `weapon_description.hpp` `hit_impulse` Doxygen; `unbound/game/direct_hit.hpp` blunt branch and Doxygen; `src/unbound/physics/projectile.hpp` `ChaingunRound` / `DiscProjectile` masses from the table and their Doxygen. Run `tools/run_tests.sh`; retarget every failing test that pinned an old mass or the disc direct damage as a relation (Test contract), and list them in the hand-off. Re-pin the hash if it fails. Commit "round masses: bullets 0.04 kg, disc body 4 kg, M and L rounds by weapon".
2. Physics readers: `src/unbound/physics/projectile.cpp` (`properties[i].mass` from `roundMass`), `src/unbound/physics/explosion.cpp` (free-round push), the Doxygen of `src/unbound/physics/explosion.hpp` and of `resolveProjectileCollisions` in `src/unbound/physics/projectile.hpp`. Run `tools/run_tests.sh`; retarget, re-pin the hash. Commit "physics reads a round's mass from its weapon".

Cannot run in parallel with `PLAN-damage-model-1-blasts.md` (shares `src/unbound/physics/projectile.hpp` and the hash) or any plan that re-pins the kernel hash. Shares no file with `PLAN-runway.md` or `PLAN-stress-host-profile.md` except possibly `kernel_identity_test.cc`.

## Open questions

None.

## Out of scope / follow-ups

- Part 3 (direct hits through one contact rule), part 4 (body contacts and the ski turn), part 5 (melee onto push + yield): see `PLAN-damage-model-handover.md` until each has a plan.
- A blast push on a small round is unbounded: an explosive grenade (1000 N·s after part 1) at full falloff gives a 0.04 kg bullet 25 km/s (250 m per tick), 3.75x today's already unphysical value. Candidate rule for the developer: skip `isSmall` rounds in the free-round push (they are in a blast for at most a tick), or cap the change. Related: `low-26-10-25-04` (a bursting round pushes itself).
- Issue `low-26-09-19-14` item (a): the remaining entity classes (`TestBall`, `GrenadeProjectile`, `MortarShell`) could read their masses from the body table the same way.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none: no geometry); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (no scenes); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
