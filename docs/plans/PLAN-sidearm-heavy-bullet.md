# PLAN-sidearm-heavy-bullet: the revolver's heavy bullet

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md ("heavy bullet is a bit darker shade of light bullets, same speed, same size for now, just more punch")
Concept sources: guidance/unbound - numbers - weapons.csv row "heavy pistol,sa,large projectile,3000,medium,low+,-,small"; guidance/unbound - weapons - public summary.csv row "heavy pistol,"heavy fast projectile, medium rof, small magazine""; no deviation or under-playtest file touches them. Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-1c, decision 4).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The revolver fires a body of its own, the heavy bullet: it flies, hits and sounds exactly like the light bullet but is drawn a darker yellow, so a player reads a revolver round apart from pistol and chaingun fire. Its "more punch" is the revolver row's yield, already in place. Every rule that today names the light bullet but means "a bullet" reads one shared predicate, so a missed site cannot make the two bodies behave differently.

## Scope

- In:
  - `ProjectileType::k_bullet_heavy` directly after `k_bullet_light`; its row in `k_projectiles`: the light bullet's numbers, a darker colour.
  - `isBullet(ProjectileType)` in the enum's leaf header, true for both bullet bodies.
  - Every production site that compares with or switches on `k_bullet_light` for a bullet rule reads `isBullet` (or lists both cases): physics `isSmall`, drawn round radius, trail window, head radius, cone tracer and its alpha and tail, fly-by sound (cue and voice), `referenceWeapon`.
  - The revolver row fires `k_bullet_heavy`.
  - The reload placeholder magazine is drawn in the colour of the weapon being reloaded (2D and 3D), not always the pistol's.
  - Doxygen that lists the light bullet's weapons (`projectile_type.hpp`, `countsMidair`, `round_size.hpp`, `visuals.hpp`, `entity_visual_tuning.hpp`, `sound_cues.hpp`, the `renderer3d_impl.cpp` comment).
- Out:
  - Any change in mass, radius, drag, speed or midair rule of either bullet (draft: "same speed, same size for now").
  - A sound of its own for the heavy bullet.
  - `physics/projectile.hpp`'s `ChaingunRound` class (it names the light body for its own tests; untouched).
  - The revolver's model, envelope and drum reload (later pieces).

## Current state

- `unbound/common/weapon/projectile_type.hpp` (target `//unbound/common:weapon`): `enum class ProjectileType : U8 { k_none = 0, k_ball, k_bullet_light /* pistol, shotgun, chaingun */, k_disc, ... k_count }`. Not serialized: a live round stores its weapon (`state/projectile.hpp` `weapon`) and its body is `weapon::projectile(weapon)` (`sync/serialization.cpp` reads `WeaponType` only).
- `unbound/common/weapon/projectiles.hpp` `k_projectiles` (keyed by index, static_asserted): `k_bullet_light` `{.name = "bullet_light", .display_name = "Light Bullet", .color = Color{255, 230, 51, 255}, .radius = 60.0 * mm, .mass = 0.04 * kg, .air_drag = 5e-8 / mm}` (`midair` false by default).
- Sites naming `k_bullet_light` in production code (from `grep`):
  - `src/unbound/physics/projectile.hpp` `isSmall` (`== k_bullet_light || == k_rail_slug`: small-vs-small pairs never collide);
  - `unbound/modelling/weapon/round_size.hpp` `drawnRoundRadius` (`case k_bullet_light: return k_bullet_draw_radius`);
  - `unbound/common/weapon/projectile_properties.hpp` `referenceWeapon` (`k_bullet_light -> k_chaingun_s`);
  - `src/unbound/render/visuals.hpp` `trailWindowNsForProjectile` (100 ms) and `projectileHeadRenderRadiusMm`;
  - `src/unbound/render/entity_visual_tuning.hpp` `tracerHeadAlphaForProjectile` (0.55), `tracerTailRadiusScaleForProjectile` (0.0), `usesConeTracer`;
  - `src/unbound/render/renderer3d_impl.cpp` line 2200 (comment);
  - `src/unbound/audio/sound_cues.cpp` `hasFlyby` (and its Doxygen in `sound_cues.hpp`), `src/unbound/audio/voice.cpp` fly-by synthesis `case k_bullet_light`.
- After `PLAN-sidearm-revolver.md`: `k_revolver` exists, fires `k_bullet_light`, yield 64; its reload shows the pistol's magazine placeholder (`animation/weapon_motion.hpp` `pistolMagazinePose`), drawn by `render/entity_effects.cpp` (`color_for_weapon(unbound::weapon::WeaponType::k_pistol)`) and `render/renderer.cpp` (`weaponColor(weapon::WeaponType::k_pistol)`). This plan needs that plan merged.
- `weapon::color(w)` (`weapons.hpp`): a row with its own `.color` returns it; a row without one takes its body's colour (payload `k_none` does not tint).
- The revolver plan as merged gave the revolver row an interim own colour, `.color = Color{200, 160, 30, 255}`. It did so because `src/unbound/serve/info_page/make_info_page.py` `graph_marked` raises when a third graphed weapon repeats a (colour, column) pair: pistol, revolver and shotgun all had the light bullet's yellow in column SA. The rule is exact equality of the colour value.

## Design

### Numbers

| Value | Heavy bullet | Source |
|---|---|---|
| `name` / `display_name` | `"bullet_heavy"` / `"Heavy Bullet"` | naming like `bullet_light` |
| `color` | `Color{204, 184, 41, 255}` | draft "a bit darker shade": the light bullet's RGB times 0.8, rounded |
| `radius`, `mass`, `air_drag` | `60.0 * mm`, `0.04 * kg`, `5e-8 / mm` | equal to `k_bullet_light` (draft "same size") |
| `midair` | default (false) | equal to `k_bullet_light` |
| `referenceWeapon(k_bullet_heavy)` | `k_revolver` | the only weapon firing it |

**Revolver colour (decided).** This plan deletes the interim `.color` line from the revolver row. `weapon::color(k_revolver)` then derives from its body: `Color{204, 184, 41, 255}`, the heavy bullet's. The HUD row, crosshair, magazine placeholder and info-page line all follow the round. In column SA, pistol and shotgun keep sharing the light yellow (two weapons, so the o marks separate them), and the revolver is distinct. No other weapon or team colour equals `{204, 184, 41}` (checked by `git grep`). Do not keep a row colour beside the body colour: one source of truth.

Every bullet-specific render and audio value (trail window, tracer alpha, tail scale, cone tracer, head radius, fly-by) is the light bullet's for the heavy one.

### Physics

The heavy bullet's flight and hits are the light bullet's: equal mass, drag and radius, and `isSmall` true for both, so a revolver round passes through pistol and chaingun rounds like they pass through each other. The revolver's damage differs only by its row's yield (64 against 31), unchanged here. The kernel hash does not change (the identity scenario fires no revolver, and no shared rule changes behaviour); a reported change is a defect to find, not a value to rewrite. Snapshot and replay versions do not change (the body is not serialized).

### Public API sketch

```cpp
// unbound/common/weapon/projectile_type.hpp
    k_bullet_light,  ///< pistol, shotgun, chaingun s/m/l (the protector turret's rounds too)
    k_bullet_heavy,  ///< revolver: flies and hits as `k_bullet_light`, drawn darker
    k_disc,

/// \brief Whether `p` is a bullet body: `k_bullet_light` or `k_bullet_heavy`; false for every other
///   value, `k_none` and `k_count` included. Every rule about bullets (pair collisions, drawn
///   radius, tracer, fly-by) reads this instead of naming one body. Pure, constexpr.
[[nodiscard]] constexpr bool isBullet(ProjectileType p) {
    return p == ProjectileType::k_bullet_light || p == ProjectileType::k_bullet_heavy;
}

// src/unbound/physics/projectile.hpp

/// \brief Whether `kind` is a "small" projectile: a bullet (`weapon::isBullet(kind)`) or the
///   railgun slug (`k_rail_slug`), fast low-mass rounds whose collisions against another small
///   round are cut entirely (see resolveProjectileCollisions): two smalls pass through each other,
///   small-vs-large and large-vs-large pairs still meet by the pair rules there.
inline constexpr bool isSmall(weapon::ProjectileType kind);

// unbound/modelling/weapon/round_size.hpp
/// \brief The drawn radius of the round `type` fires, integer mm: `k_bullet_draw_radius` for a
///   weapon whose body is a bullet (`weapon::isBullet`); `discDrawRadius(type)` for a `k_disc`
///   weapon; otherwise the physics radius of its body rounded up to whole mm; 0 for a weapon
///   without a projectile.
[[nodiscard]] constexpr MilliMeterI32 drawnRoundRadius(weapon::WeaponType type);

// unbound/common/weapon/projectile_properties.hpp
/// referenceWeapon: `k_bullet_heavy -> k_revolver` (the plainest weapon firing it).

// src/unbound/render/visuals.hpp
/// trailWindowNsForProjectile: `k_bullet_heavy` shares `k_bullet_light`'s window.
/// projectileHeadRenderRadiusMm: `k_bullet_draw_radius` for a bullet (`weapon::isBullet(kind)`),
///   else `weapon::describe(kind).radius`.

// src/unbound/render/entity_visual_tuning.hpp
/// tracerHeadAlphaForProjectile, tracerTailRadiusScaleForProjectile: the bullet values for both
///   bullet bodies. usesConeTracer(kind): `weapon::isBullet(kind)`.

// src/unbound/audio/sound_cues.hpp
/// \brief Whether rounds of `weapon` have a fly-by loop: true when weapon::projectile(weapon) is a
///   bullet (`weapon::isBullet`), k_disc, k_bolt, k_grenade, k_launcher_grenade (as k_grenade),
///   k_mortar_shell or k_ball; false otherwise.
[[nodiscard]] bool hasFlyby(weapon::WeaponType weapon);
// voice.cpp: the fly-by synthesis for k_bullet_heavy is k_bullet_light's.

// unbound/common/weapon/weapons.hpp: revolver row `.projectile = ProjectileType::k_bullet_heavy`,
// and its interim `.color = Color{200, 160, 30, 255}` line deleted, so
// `color(k_revolver) == describe(k_bullet_heavy).color` (body colour, payload k_none);
// countsMidair Doxygen: "False for every weapon firing a bullet (`isBullet`: pistol, revolver,
// shotgun, chaingun s/m/l) or k_rail_slug (railgun), ...".

// render/entity_effects.cpp and render/renderer.cpp: the magazine placeholder's colour is
// `color_for_weapon(held)` / `weaponColor(held)` with `held =
// state.spawn.loadout.weapons[state.live.slots.current]` (the weapon whose reload shows it),
// and the Doxygen of `addWeaponBoxes` in entity_effects.hpp says so.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `common/weapon/projectile_type.hpp`, `projectiles.hpp`, `weapons.hpp`, `projectile_properties.hpp` | `//unbound/common:weapon` | 1208 |
| `modelling/weapon/round_size.hpp` | `//unbound/modelling:weapon` | 618 |
| `physics/projectile.hpp` | physics | rebuilt by the weapon change anyway |
| `render/visuals.hpp`, `render/entity_visual_tuning.hpp`, `audio/sound_cues.hpp` | render, audio | rebuilt by the weapon change anyway |

Size: 12 production files (`projectile_type.hpp`, `projectiles.hpp`, `weapons.hpp`, `projectile_properties.hpp`, `round_size.hpp`, `physics/projectile.hpp`, `visuals.hpp`, `entity_visual_tuning.hpp`, `renderer3d_impl.cpp` comment, `sound_cues.hpp`/`.cpp`, `voice.cpp`, `entity_effects.cpp`/`.hpp`, `renderer.cpp`), all one-line or few-line edits. Estimate 40 to 70 coder turns.

### Derived data

- Kernel hash, snapshot version, replay version: unchanged (checked: the body is not serialized, flight numbers are equal).
- Hold residuals: unchanged (`drawnRoundRadius(k_revolver)` stays `k_bullet_draw_radius`, so the revolver's bore and envelope do not move).
- Info page and config server: read the tables, no edit. `//src/unbound/serve:info_page` must still build: the revolver's derived colour is unique in column SA.

## Acceptance criteria

1. `ProjectileType::k_bullet_heavy` directly follows `k_bullet_light`; `k_projectiles`' row matches the Numbers table; `weapon::projectile(k_revolver) == k_bullet_heavy`; the revolver row has no `.color` (`grep -n '200, 160, 30' unbound` finds nothing).
2. `isBullet` exists as sketched. In production code (`grep -rn 'k_bullet_light' src unbound tools --include=*.hpp --include=*.cpp`, tests excluded) `k_bullet_light` appears only in: the enumerator, its `k_projectiles` row, the `weapons.hpp` rows that fire it (pistol, shotgun, chainguns), `referenceWeapon`, `ChaingunRound`, `isBullet`, and `case` labels that sit directly beside a `case ...k_bullet_heavy:` label in the same `switch`.
3. `kernel_identity_test` passes without a hash change; `k_snapshot_format_version` unchanged.
4. A revolver reload draws its magazine in `weapon::color(k_revolver)`, a pistol reload in `weapon::color(k_pistol)` (read in the two render call sites).
5. `tools/run_tests.sh` passes; the three merge-gate scripts pass.

## Test contract

- `isBullet(p)`: true for `k_bullet_light` and `k_bullet_heavy`; false for every other enumerator from `k_none` to the last before `k_count` (loop).
- `weapon::describe(k_bullet_heavy)` against `describe(k_bullet_light)`: equal `radius`, `mass`, `air_drag`, `midair`; the colour differs and each of its R, G, B channels is at most the light bullet's (darker), alpha equal.
- `weapon::projectile(k_revolver) == k_bullet_heavy`; `referenceWeapon(k_bullet_heavy) == k_revolver`; `weapon::color(k_revolver) != weapon::color(k_pistol)`; `weapon::color(k_revolver) == weapon::describe(k_bullet_heavy).color` (the body's colour, as the `color` Doxygen states for a row without its own).
- `isSmall`: true for both bullets and the rail slug; false for `k_disc`.
- `drawnRoundRadius(k_revolver) == drawnRoundRadius(k_pistol)`.
- `usesConeTracer`, `tracerHeadAlphaForProjectile`, `tracerTailRadiusScaleForProjectile`, `trailWindowNsForProjectile`, `projectileHeadRenderRadiusMm`: equal values for `k_bullet_heavy` and `k_bullet_light`.
- `hasFlyby(k_revolver)` true.
- Flight equality (physics, through the public projectile step the sim uses): a round of `k_revolver` and a round of `k_pistol` spawned with equal position, velocity and owner over the same map follow equal positions every tick for 1.5 s (their lifetime) and end on the same tick; against an agent, each ends on the same tick and the revolver's direct-hit hitpoints exceed the pistol's by the yield difference (`directHitDemand(k_revolver, m, v) - directHitDemand(k_pistol, m, v) == hit_yield(k_revolver) - hit_yield(k_pistol)` for one target mass and speed).
- Must not be tested: the colour's exact value, the tracer numbers themselves.

## Playtest steps

P-WPN-86 (heavy bullet look), `./play --host` on `drop`, a loadout with the pistol and the revolver:
1. Fire the pistol, then the revolver, at a wall 30 m away in daylight: the revolver's tracer reads as a darker gold, the pistol's as today's yellow; both look like the same kind of round (cone tracer, same thickness). Wrong: the same colour, or the revolver drawn as a sphere streak. Over-corrected: so dark it reads brown or orange.
2. Reload the revolver: the placeholder magazine is in the revolver's darker colour, the same as its tracer and its HUD row.

## Sequencing

1. Leaf and predicate: `projectile_type.hpp` (enumerator and `isBullet`), `projectiles.hpp` row, `projectile_properties.hpp` case. Build. `k_bullet_heavy` is fired by no weapon yet; nothing reads it. Commit if `bazel test //...` is green (a test that every body is fired by some row would fail here: then fold step 2 into this commit).
2. Readers: `isSmall`, `drawnRoundRadius`, the render and audio sites, the Doxygen. Build, `bazel test //...` (no behaviour changes: every reader treats the new body like the light one, and nothing fires it). Commit.
3. Switch: the revolver row's `projectile`, delete its interim `.color`, the magazine colour in both renderers, `countsMidair` Doxygen. `bazel test //...`, update the tests that expected the revolver's body to equal the pistol's or its colour to equal `{200, 160, 30}`. Commit.
4. `tools/run_tests.sh` and the three merge-gate scripts.

Needs `PLAN-sidearm-revolver.md` merged. Not beside another plan editing `common/weapon`; may run beside `PLAN-sidearm-support-hand.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (no geometry; flight equality is a test).
- [x] Playtest and issue IDs are free or exist (P-WPN-86); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`isBullet` lives in the enum's leaf header every reader already includes through `weapons.hpp`).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
