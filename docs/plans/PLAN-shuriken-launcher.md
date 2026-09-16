# PLAN-shuriken-launcher: the direct-hit disc in s/m/l

Status: ready
High pair: no
Sequence: 3 of 8 from `misc-loadouts-weapons.md` (after PLAN-weapons-rating-baseline).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("add shuriken launcher (white-blue (i.e., very bright blue, almost white) disc that only does direct hit damage) in s/m/l")
Concept sources: csvs/unbound - numbers - weapons.csv rows "small shuriken launcher,s,perfect aerodynamic,500,medium,high-,-,none,shatters after 5[s] travel time" / "medium ... high" / "large ... high+"; csvs/unbound - weapons - public summary.csv "shuriken launcher: disc projectile (straight trajectory, medium+ velocity) ... does good direct-hit damage, but has no splash ... single-shot; medium reload; best alround", "(small)/(medium)/(large): all same characteristics ... only dps increase with size".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A second disc family that rewards aim: the shuriken flies exactly like a disc (no gravity, 500 km/h, straight) but has no splash and shatters silently on any contact or after 5 s, dealing all of its damage on a direct hit. Rated `k_direct_impact` (133 %) by PLAN-weapons-rating-baseline. TARGET.md horizon 7 "more weapons".

## Scope

- In: `ProjectileKind::k_shuriken` + palette row; three `WeaponType` rows `k_shuriken_launcher_s/m/l`; tokens, family, config choices (automatic through `installLoadoutChoices`); silhouettes; both renderers draw it as a flat disc; fire sound timbre; wire bump; tests; one viewer scene and one trace scene.
- Out: an explosive shuriken variant (the public summary mentions one; the draft asks for direct-hit only); shattering fragments (visual); crosshair authoring beyond one default line; balance beyond the rating rule.

## Current state

- `physics/projectile_kind.hpp`: 6 kinds, `k_projectile_kind_count = 6`, `projectileKindToken/Name/FromToken`; `world/projectile_palette.hpp` `k_projectile_hue_count = 6`, `projectileHue(byte)` switch.
- `physics/projectile_properties.hpp`: per-kind physics/yield rows (disc: 160 mm, 6 kg, no gravity, 1e-8/mm drag, 5 s lifetime, explosion 4500 mm / 500 hp).
- `physics/weapon_table.hpp`: `WeaponType` (18), `k_weapon_type_count`, `weaponConfigToken`, `weaponFamilyToken`, `weaponSpec`; `physics/weapon_shape.hpp` `weaponBoxHalfExtents`, `discRenderRadiusMm(weapon)` (disc s/m/l 100/130/160); `render/disc_pose.hpp` `discPose(p)`; `render/renderer3d_impl.cpp` draws `k_disc` as an oriented cylinder, every other non-beam kind as a sphere; `render/renderer.cpp` draws every kind as a swept capsule of the physics radius.
- `audio/sound.cpp` `fireTone(ProjectileKind)` switch.
- `sync/serialization.hpp` `k_snapshot_format_version = 26` (range checks read `k_projectile_kind_count`/`k_weapon_type_count`).
- `render/hud_layout.hpp` crosshair files select by `family:<token>` / `kind:<token>`.

## Design

Modules: `world` (palette), `physics` (`:types` data leaves; `projectile.cpp` needs no new branch -- a non-bouncing, non-exploding kind already despawns on contact like `k_chaingun_round`; verify `isSmall` stays false for it so it collides with other large projectiles like a disc), `render` (`weapon_shape`, `disc_pose` doc, both backends), `audio`, `sync` (version), `configs/default.*.cfg` untouched (choices come from the table). No new dependency edge.

Numbers:
- `ProjectileKind::k_shuriken` = index 6 (appended; `k_projectile_kind_count = 7`, `k_projectile_hue_count = 7`). Token `"shuriken"`, name `"shuriken"`.
- Palette row 6: `{0.85f, 0.95f, 1.0f}` (draft "white-blue, very bright blue, almost white").
- Physics: radius 140 mm, mass 4 kg, restitution 0, drag 1e-8/mm (CSV "perfect aerodynamic" = the disc's), `affected_by_gravity false`. Yield: lifetime 5 s (CSV "shatters after 5[s]"), `bounces_on_impact false`, `has_explosion false`, zeros.
- Weapons: `k_shuriken_launcher_s/m/l` inserted right after `k_disc_launcher_l` (`k_weapon_type_count = 21`; `k_arm_throw`/`k_none` stay last). `SlotCategory` small/medium/large; kind `k_shuriken`; cooldown `500'000'000 ns` (engineering: "medium" like the disc but a hair faster so the large row's per-hit damage stays under a full light's 1000 hp -- CSV "no one-shotting"); launch speed `138'888.89` mm/s (CSV 500 kp/h); `automatic false`; `damage_percent 100`; `pellets 1`; `flat_hit_damage` seeded 498 / 623 / 748 so `nominalDps` hits the rating targets 1000 / 1250 / 1500 (the kinetic term at 138.9 m/s and 4 kg is ~2.2 hp; the coder adjusts `flat_hit_damage` until `weapon_rating_test` passes); `profile k_direct_impact`. Names "Shuriken Launcher S/M/L"; tokens `shuriken_launcher_s/m/l`; family `shuriken_launcher`.
- Silhouettes (`weaponBoxHalfExtents`): `{85, 20, 190}`, `{100, 25, 240}`, `{115, 30, 290}` mm -- the disc launcher's shape one step thinner (its rows are 90/22/200, 105/27/250, 120/32/300), so the two families read alike but distinct.
- Drawn disc radius: `discRenderRadiusMm` gains 90 / 115 / 140 mm for the three rows (physics radius 140 is the cap).
- Sound: `fireTone(k_shuriken)` = a short bright tone one octave above the disc's fire tone with the same duration/amplitude (engineering; state the disc's numbers in the comment).
- Wire: `k_snapshot_format_version = 27`.

### Public API sketch

```cpp
// physics/projectile_kind.hpp
enum class ProjectileKind { ..., k_rail_slug, k_shuriken };
inline constexpr std::size_t k_projectile_kind_count = 7;
// projectileKindToken(k_shuriken) == "shuriken"; projectileKindName == "shuriken".

// world/projectile_palette.hpp
inline constexpr std::uint8_t k_projectile_hue_count = 7;   // case 6: {0.85, 0.95, 1.0}

// physics/weapon_table.hpp
enum class WeaponType : std::uint8_t { ..., k_disc_launcher_l, k_shuriken_launcher_s,
    k_shuriken_launcher_m, k_shuriken_launcher_l, k_grenade_launcher_s, ... };
inline constexpr std::size_t k_weapon_type_count = 21;

// physics/weapon_shape.hpp
/// \brief The drawn radius of a `k_disc` or `k_shuriken` launched by `weapon`: disc s/m/l
///   100/130/160 mm, shuriken s/m/l 90/115/140 mm, 160 mm for any other weapon. Never above
///   the kind's physics radius.
[[nodiscard]] constexpr MilliMeterF64 discRenderRadiusMm(WeaponType weapon);

/// \brief Whether `kind` is drawn as a flat disc (`discPose`): `k_disc` or `k_shuriken`.
[[nodiscard]] constexpr bool isDiscLikeProjectile(ProjectileKind kind);

// render/disc_pose.hpp: discPose(p) doc gains "the caller asks for isDiscLikeProjectile kinds".
```

Both backends: 3D replaces `bool const is_disc = p.kind == ProjectileKind::k_disc` with `isDiscLikeProjectile(p.kind)` and uses `discRenderRadiusMm(p.weapon)` for the streak radius as it already does for discs; 2D keeps the swept capsule but with `discRenderRadiusMm(p.weapon)` for disc-like kinds (today it uses the physics radius; making both backends agree is a one-line change, do it).

Crosshair: `defaultCrosshairLines()` -- if it carries a `family:disc_launcher` selector line, add a `family:shuriken_launcher` line with the same shape in a slightly thinner stroke; if it has no per-family lines, add nothing.

## Acceptance criteria

- `projectileKindFromToken("shuriken") == k_shuriken`; hue count static_assert passes.
- A shuriken fired at a standing agent 20 m away hits with `projectileImpactDamage ≈ flat_hit_damage` (within 5 hp) and despawns without an `ExplosionEvent`; it never bounces; it expires exactly at 5 s of flight with a `DespawnEvent`-free lifetime expiry (same rule as other lifetime expiries: not emitted).
- A shuriken's trajectory is straight (z constant at zero pitch after 200 ticks of flight, x/y speed within 1 % of launch after drag).
- `validateLoadout` accepts shuriken S in a light small slot, M in a medium slot, L only in a heavy large slot; `weaponFitsSlot` agrees.
- `weapon_rating_test` passes for the three rows.
- Both renderers draw a disc-like body of `discRenderRadiusMm` (3D: cylinder; 2D: capsule radius).
- `serialization_test` round-trips a `k_shuriken` projectile and a loadout with `k_shuriken_launcher_l`; format version 27.
- `weapon_token_test`/`weapon_test` cover tokens, family, config round trip (`weaponFromConfigToken`).
- Scenes: `scenes/weapons_g_shuriken_l_flight.sh` (heavy, `--weapons melee,pistol,chaingun_s,disc_launcher_m,shuriken_launcher_l`, `switch:4@0`, `fire@100`, `--at 120,300,600`, camera side); `scenes/trace_b_shuriken_hit.sh` (agent 1 light at x=15000, agent 0 heavy with shuriken L in slot 4, `aim_at:1@0 switch:4@0 fire@50 --until 1500 --trace - --verify-determinism`): the trace shows `event damage 0 1 <n>` with `n >= 700` and no `event explosion`.

## Test contract

- `projectile_kind_test`: token/name/from-token for `k_shuriken`; `projectileKindFromToken("shurikens") == nullopt`.
- `projectile_test`: (a) no gravity over 200 ticks; (b) contact with an agent -> `should_despawn`, damage in `[flat - 5, flat + 5]` at rest relative velocity ≈ launch speed; (c) contact with terrain -> despawn, no bounce (velocity unchanged direction until despawn, `bounces_on_impact false`); (d) lifetime: alive at 4.99 s, gone at 5.00 s; (e) a chaingun round sweeping through a shuriken does NOT trigger the "small vs exploding large" mutual-despawn rule (`has_explosion` false), it bounces off like any large non-exploding body.
- `loadout_test`: fit classes per size vs suit (accept/reject), `sanitizeLoadout` clears a shuriken L from a medium suit.
- `weapon_shape_test`: envelopes strictly positive and strictly increasing per size; `discRenderRadiusMm` shuriken 90/115/140 and `<=` physics radius.
- `disc_pose_test`: `discPose` for a `k_shuriken` with `weapon = k_shuriken_launcher_m` has radius 115 mm.
- `sound_test`: `synthesize` for `k_fire`/`k_shuriken` returns a tone distinct from the disc's (frequency differs) -- do not pin the number.
- `serialization_test`: round trip; a `WeaponType` byte 21 rejected, 20 (`k_none`) accepted.
- Smoke: the trace scene above run in `scene_trace_test` (as C++ args) asserts the damage event and the absence of explosion events.
- Must NOT be tested: the palette floats, silhouette literals, the fire tone's frequency.

## Playtest steps

PLAYTEST "Shuriken": `./play`, `roam`, `rolling_hills_1600x1600`, heavy loadout with shuriken L in slot 4. Confirm: (1) the disc is near-white with a blue tint and clearly distinct from the blue disc at 30 m; (2) it flies straight and vanishes silently on ground contact (no blast); (3) a direct hit on a light bot removes most of its health in one hit but not all; (4) after ~5 s of flight it disappears mid-air. Wrong: a blast or knockback on ground contact; over-corrected: the disc reading as pure white (no blue).

## Sequencing

1. `projectile_kind.hpp` + palette + `projectile_properties.hpp` rows + `serialization.hpp` version 27 + `projectile_kind_test`/`serialization_test`. Green.
2. `weapon_table.hpp` rows + tokens/family + `weapon_shape.hpp` envelopes/`discRenderRadiusMm`/`isDiscLikeProjectile` + `WeaponSpec::profile` + tests (`weapon_test`, `weapon_token_test`, `weapon_shape_test`, `loadout_test`, `weapon_rating_test`).
3. Both renderers + `disc_pose` doc + `sound.cpp` + `disc_pose_test`/`sound_test`; crosshair default line if applicable.
4. Scenes + `scene_trace_test` case; MAP.md (physics line lists the kind), KEYS.md unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Every number sourced (CSV speed/lifetime, draft colour, rating targets, engineering silhouettes/cooldown stated as such).
- [x] No new dependency edge.
- [x] `stepWorld` untouched except through data rows; determinism unaffected.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
