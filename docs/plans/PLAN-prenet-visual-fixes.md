# PLAN-prenet-visual-fixes: spawn zones back in 3D, rail pips green, beam from the muzzle, magazine reload overlay

Status: ready
High pair: no
Backlog source: docs/backlog/minor-fixes-before-net-test.md (items 1, 2, 3, 4 of 7; items 5-7 are PLAN-prenet-identity-and-blast)
Concept sources: none. All four items are presentation defects against already-landed plans (PLAN-night2-color-redesign, PLAN-night4-weapon-pips-pistol-magazine, PLAN-rail-beam-visibility, PLAN-spawn-funnel); no `csvs/` row changes or is newly derived.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft lines covered, verbatim:

> * bug: spawn zones not drawn anymore on spawn-picker view
> * rail magazine still orange (not bright green)
> * rail trail sometimes not spawning from ego/firing position but some meters ahead
> * reload for magazine based weapons shall get animated like charging the arm -> overlay bar and then all blibs are full (except: keep shotgun as is (where 2 parallel blibs reload), it is only a "visually" magazine-based weapon and the current style reflects that perfectly)

## Goal

Four things the developer saw wrong before the first internet test, each with a root cause found by reading the code. They are fixed together because they share `render/` and one review. None changes the simulation, the wire or a config key.

## Scope

- In:
  1. The 3D spawn picker draws spawn zones again (local, host and joined).
  2. The arm row's pips for `ArmItem::k_weapon` (the railgun) take the railgun's own colour (`weaponColor(WeaponType::k_railgun)`, the bright yellow-green rail hue), not the arm-throw orange.
  3. The 3D rail beam starts at the true muzzle regardless of which tick the renderer first sees the round.
  4. A magazine weapon's pip row, while reloading, shows its pips unchanged plus a translucent white progress bar over the whole row (the look of the arm row's charge overlay); when the reload ends all pips are full. The shotgun keeps its two parallel filling pips.
- Out (non-goals and follow-ups):
  - The 2D backend's beam: it already back-extrapolates to the muzzle in `seedTrail` (`render/renderer2d_impl.cpp`); do not touch it.
  - A magazine weapon held in the ARM slot still shows no round count (ISSUES "Night4 leftovers" (b)); not this plan.
  - Pip width / numerals for 12 pips (Night4 leftovers (c)); ego-beam near-camera clipping (Arm-alternatives (a2)); beam vs grid overlay (Rail-beam-visibility (a)).
  - No new HUD element, config key or colour literal.

## Current state

1. **Spawn zones.** `render/spawn_zone_renderer.cpp` builds its pipeline from the ENTITY shaders (`k_entity_vert_spv`/`k_entity_frag_spv`) but has its own private `VertUniforms {mvp[16], model[16]}`. Commit `2e52fa6` (PLAN-chaingun-tracer, 2026-09-19) added `vec4 radius_range` to `entity.vert`'s `VertParams` and multiplies `in_position.xy` by it; `entity_renderer.cpp`'s struct got the field, `spawn_zone_renderer.cpp`'s did not. The zone pass pushes 128 bytes into a 144-byte block, `radius_range` reads as zero, every vertex collapses onto x=y=0. 2D is unaffected (`drawSpawnZonesBirdsEye`). The scene gate (`app/main.cpp` `scene.show_spawn_zones`) and the draw call (`renderer3d_impl.cpp`, `if (map_select && s.show_spawn_zones)`) are intact. Only two files use the entity shaders: `entity_renderer.cpp`, `spawn_zone_renderer.cpp`.
2. **Rail pips.** `render/hud.cpp` `draw_arm_row`: `pip_item_color` is `imColorForGrenadePayload(...)` for `k_grenade`, else `imColorForWeapon(WeaponType::k_arm_throw)` (orange) for every other arm item including `k_weapon`. The active-slot outline a few lines below already uses `imColorForWeapon(WeaponType::k_railgun)`. ISSUES "Arm-alternatives leftovers" (c) is the same finding.
3. **Beam origin.** `renderer3d_impl.cpp` `updateBeamTrail`: on first sight, `age_ns = s.snapshot_ns - spawn_timestamp`; `if (age_ns <= k_physics_tick_ns || firer == nullptr) muzzle = p.prev_position; else muzzle = beamMuzzlePoint(*firer, p.velocity)`. A fired round is spawned from `next.agents[i]` whose `timestamp` is already `next.tick` (`physics/world_step.cpp`: spawn loop; `projectile.cpp`: `out.spawn_timestamp = state.timestamp`) and takes its first `stepProjectile` in that same tick. So in the snapshot of tick T (age 0) `prev_position` is the muzzle; in the snapshot of tick T+n, `prev_position == muzzle + velocity * n * tick` (rail slug: no gravity, no drag, `projectile_properties.hpp`). The `<=` accepts n = 1, where `prev_position` is one tick of flight downrange (metres at rail speed). `updateTrails` only runs on a NEW `snapshot_ns`, and the render loop samples a 100 Hz sim at display rate, so most shots are first seen at n >= 1: "sometimes right, mostly some metres ahead". For n >= 2 the fallback uses the firer's CURRENT pose, which is wrong by the firer's own motion.
4. **Reload look.** `render/weapon_pips.hpp` `weaponRowPipFills`: magazine + reloading -> every pip reads `clamp(p * magazine - i, 0, 1)` (a left-to-right sweep through the pips). ISSUES "Night4 leftovers" (a): "A reloading row and a partly spent row look alike". The arm row's charge overlay is `AddRectFilled(bar_origin, {bar_origin.x + bar_w * fraction, bar_end.y}, IM_COL32(255, 255, 255, 90))` (three copies in `draw_arm_row`).

## Design

Modules touched: `render` only (`:backend_3d`, `:hud`, `:visuals`, `:weapon_pips`). No new dependency edge. No sim, wire, config or KEYS change.

1. **One uniform struct for the entity shaders.** New leaf `src/unbound/render/entity_shader_uniforms.hpp` (no deps, target `:entity_shader_uniforms`, deps of `:backend_3d`'s entity and spawn-zone sources): `EntityVertUniforms {float mvp[16]; float normal_matrix[16]; float radius_range[4];}`, `EntityFragUniforms {float color[4];}`, `k_entity_unit_radius_range = {1, 1, 0, 0}`, `static_assert(sizeof(EntityVertUniforms) == 144)` and `== 16`. Both `.cpp` files delete their private structs and use these. `SpawnZoneRenderer::render` sets `radius_range` to the unit constant. The header comment names `shaders/entity.vert`'s `VertParams` as the layout it mirrors, so the next shader change has one place to update.
2. **Rail pips.** In `draw_arm_row`, `pip_item_color` becomes: grenade -> payload colour (unchanged); `k_weapon` -> `imColorForWeapon(WeaponType::k_railgun)`; every other item -> unchanged. `arm_dead`/crossed-out greying is unchanged. The white cooldown overlay stays, which also resolves Arm-alternatives (c) ("two quantities, one colour").
3. **Beam muzzle from the flight, not from the firer.** New pure function in `render/visuals.hpp` (below `beamSegment`), `beamMuzzleFromFlight`. `updateBeamTrail` calls it unconditionally on first sight; the `age_ns <= tick` branch, the `findAgentState` lookup for beams and the `beamMuzzlePoint` call go. If `physics/weapon_pose.hpp`'s `beamMuzzlePoint` then has no caller left outside tests (`grep -rn beamMuzzlePoint src tools`), delete it and its tests; if `findAgentState` has no caller left, delete it too. This is the same arithmetic `renderer2d_impl.cpp`'s `seedTrail` already uses; do not refactor 2D onto it in this plan.
4. **Reload overlay.** `weaponRowPipFills` changes one class: magazine + reloading now returns the SAME fills as not reloading (first `magazine_rounds[slot]` pips 1, rest 0). New pure function `weaponRowReloadOverlay` in `render/weapon_pips.hpp`. In `hud.cpp`, the three duplicated white-overlay rectangles in `draw_arm_row` become one file-local helper `drawProgressOverlay(draw_list, bar_origin, bar_end, fraction)` (same colour literal, one place), and `draw_row` gains a trailing `std::optional<float> reload_overlay` parameter drawn with that helper after the pips. When the sim finishes the reload it refills `magazine_rounds`, so "then all pips are full" needs no render logic.

Numbers: overlay colour `IM_COL32(255, 255, 255, 90)` is the existing arm-row literal (engineering choice of PLAN-arm-alternatives), moved, not new. `k_physics_tick_ns` is the sim's own constant.

### Public API sketch

```cpp
// render/visuals.hpp

/// \brief The muzzle a beam-kind round (`isBeamTrailProjectile`) was fired from, recovered from
///   the round's own state in the snapshot where a renderer first sees it.
/// \detail Returns `prev_position - velocity * (n * k_physics_tick_ns)` with
///   `n = max(age_ns, 0) / k_physics_tick_ns` (integer division: whole ticks only). A fired round
///   is stamped with the tick of the snapshot it first appears in and takes its first step in
///   that same tick, so at age 0 `prev_position` IS the muzzle (n = 0, returned unchanged), and
///   at age n ticks `prev_position` is `n` ticks of straight flight downrange of it. Independent
///   of the firer's current pose, so it is equally right for the ego, a remote shooter and a
///   firer who has since died. A negative `age_ns` is treated as 0. Pure.
/// \pre The round's kind has no gravity and no drag (true for every `isBeamTrailProjectile`
///   kind), so its velocity has been constant since the muzzle. `velocity` may be zero (the
///   result is then `prev_position`).
[[nodiscard]] inline Vec3<Length> beamMuzzleFromFlight(Vec3<Length> const& prev_position,
                                                       Vec3<ExactSpeed> const& velocity,
                                                       std::int64_t age_ns);
```

```cpp
// render/weapon_pips.hpp

/// \brief Pip fill fractions for inventory slot `slot` of `state`, left to right, every value in
///   [0, 1].
/// \detail Size: the equipped weapon has a magazine (`hasMagazine`) -> its `magazine` capacity;
///   `WeaponType::k_shotgun` -> 2; anything else, and any magazine larger than
///   `k_weapon_row_max_pips`, -> an empty vector (the caller draws the plain reload bar).
///   Magazine, reloading or not: the first `magazine_rounds[slot]` pips are 1.0, the rest 0.0 --
///   the reload's progress is NOT in the pips, it is `weaponRowReloadOverlay`. Shotgun: both pips
///   read `clamp(1 - slot_cooldown_remaining[slot] / fire_cooldown, 0, 1)` (unchanged).
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::vector<float> weaponRowPipFills(PlayerState const& state, InventorySlot slot);

/// \brief The reload progress a weapon row draws as a translucent bar OVER its pip row, or
///   `std::nullopt` when there is nothing to overlay.
/// \detail A value in [0, 1], `1 - magazine_reload_remaining[slot] / magazine_reload`, exactly
///   when all of: the slot's weapon `hasMagazine`, its magazine is at most
///   `k_weapon_row_max_pips` (i.e. `weaponRowPipFills` is non-empty for it), and
///   `magazine_reload_remaining[slot] > 0`. `std::nullopt` for: a magazine weapon that is not
///   reloading, a magazine too large for pips (its plain bar already shows the reload via
///   `weaponRowFill`), the shotgun (its two pips carry its own reload), every non-magazine
///   weapon and an empty slot. Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::optional<float> weaponRowReloadOverlay(PlayerState const& state,
                                                          InventorySlot slot);
```

`entity_shader_uniforms.hpp` is data only (two PODs, one constant, two `static_assert`s); each gets a `\brief` naming the GLSL block it mirrors. No function.

## Acceptance criteria

- `spawn_zone_renderer.cpp` and `entity_renderer.cpp` contain no private uniform struct; both include `entity_shader_uniforms.hpp`; `SpawnZoneRenderer::render` pushes `radius_range == {1,1,0,0}`.
- `grep -rn "k_entity_vert_spv" src tools` lists only files that use `EntityVertUniforms`.
- 3D spawn picker shows zones on a map with zones, in local play, as host and as joined client (playtest; every checked-in map authors zones).
- Arm row pips with `ArmItem::k_weapon` are drawn with `imColorForWeapon(WeaponType::k_railgun)`; grenade, protector, grapple and flag rows are pixel-identical to before. Holds for all three suits (pip count is `armCapacity`, colour does not depend on suit).
- `updateBeamTrail` contains no age comparison and no firer lookup; the cached muzzle is `beamMuzzleFromFlight(prev_position, velocity, age_ns)`.
- For every magazine weapon whose magazine is `<= k_weapon_row_max_pips`: while reloading, pips equal the not-reloading pips for the same `magazine_rounds`, and the overlay is present; for a magazine above the limit and for the shotgun the overlay is absent and their drawing is unchanged.
- Arm-row charge/cooldown overlays look as before (same literal, now via `drawProgressOverlay`).
- `bazel test //...` green; `scripts/dependency-graph.sh --check` green.

## Test contract

`beamMuzzleFromFlight` (add to `render/visuals_test.cc`):
- age 0 -> returns `prev_position` exactly.
- age of exactly n ticks (n = 1 and a larger n) -> `prev_position - velocity * n ticks`, per component, for a velocity with three non-zero components of mixed sign.
- age between two ticks -> same result as the lower whole tick (floor).
- negative age -> same as age 0.
- zero velocity -> `prev_position` for any age.
- Relation to pin (the point of the fix): for a synthetic round with muzzle M and velocity V, feeding `prev = M + V * n * tick` and `age = n * tick` returns M for n in {0, 1, 2, 5}.

`weaponRowPipFills` (adjust `render/weapon_pips_test.cc`):
- magazine weapon, reloading, `magazine_rounds == r` -> identical vector to the same state with `magazine_reload_remaining == 0`; check r = 0, r = capacity, one r between. Delete the old sweep expectations.
- shotgun, non-magazine, oversized magazine, not-reloading classes: unchanged expectations.

`weaponRowReloadOverlay`:
- magazine (pip-sized), remaining == full reload -> 0; remaining == half -> 0.5 (relation to the row's `magazine_reload`, not a literal duration); remaining just above 0 -> below 1 and above the half value; remaining == 0 -> `nullopt`.
- shotgun mid-cooldown -> `nullopt`. Non-magazine weapon mid-cooldown -> `nullopt`. Empty slot -> `nullopt`. A magazine weapon whose magazine exceeds `k_weapon_row_max_pips` while reloading -> `nullopt`; if no catalogue row is that large today, skip this class rather than inventing a weapon.
- Precondition violation (slot out of range) is undefined; do not test.

Smoke: in `weapon_pips_test`, take a spawned state with a magazine weapon, set rounds 0 and a running reload: pips all 0 and overlay in (0,1); then set reload 0 and rounds = capacity: pips all 1, overlay `nullopt`.

Must not be tested: the overlay's colour/alpha, pip pixel geometry, the rail hue's RGB, tick length as a literal (use `k_physics_tick_ns`), magazine sizes or reload durations as literals (read the weapon row). The spawn-zone and arm-row-colour fixes have no unit test (GPU / ImGui draw); the `static_assert`s and the playtest cover them.

## Playtest steps

3D backend, 1280x720 and 1920x1080, map `cave` unless stated.

1. Spawn zones: `./play`, pick a team, reach the spawn picker. Correct: team-coloured zone fills on the terrain, own team bright, other dimmed. Wrong: bare terrain. Repeat with `./play --host` and a second client `./play --connect 127.0.0.1`; repeat on `rolling_hills_1600x1600`. Then fire the chaingun in play: the cone tracer must still taper (shared uniform struct).
2. Rail pips: loadout with the railgun in the arm slot, each of the three suits. Correct: pips bright yellow-green like the beam, white sweep while cycling, grey while overcharged. Wrong: orange pips. Over-corrected: grenade/protector/grapple pips changed colour.
3. Beam origin: ski fast across `rolling_hills_1600x1600` and fire the railgun 20 times, third and first person; then stand still and watch a second client do the same. Correct: every beam starts at the gun. Wrong: beam starts metres ahead of the muzzle, or (over-corrected) behind the shooter. Note any difference between own and remote beams: a remote round's state comes from `RemoteProjectileReconstructor`, which this plan assumes stamps rounds like the sim does (see "Checks not done").
4. Reload: empty the pistol and an impaler-class magazine weapon. Correct: pips stay as they were (empty), a white translucent bar grows left to right over the whole pip row, then all pips are full at once. Shotgun: unchanged, two pips filling in parallel. Wrong: pips still sweep one by one.

## Sequencing

Each step builds and passes on its own; one commit each. No parallel run is assumed. This plan shares no file with PLAN-prenet-identity-and-blast (that plan's HUD work is in `render/hud_common.cpp`, this one's in `render/hud.cpp`), so either order works.

1. `render/entity_shader_uniforms.hpp` + BUILD target; switch `entity_renderer.cpp` to it (no behaviour change).
2. Switch `spawn_zone_renderer.cpp` to it and push the unit `radius_range` (the fix).
3. `beamMuzzleFromFlight` + tests in `visuals_test`.
4. `updateBeamTrail` uses it; delete dead `beamMuzzlePoint`/`findAgentState` and their tests if no caller remains.
5. `weaponRowReloadOverlay` + the `weaponRowPipFills` reloading-class change + tests (one commit: the old sweep test dies with the behaviour).
6. `hud.cpp`: `drawProgressOverlay` helper replaces the three arm-row copies; `draw_row` draws the reload overlay; rail pip colour.
7. Update the comment block at the top of `weapon_pips.hpp` and `draw_arm_row`'s `\detail` to the new behaviour (GUIDELINES: Doxygen is the contract).

## Open questions

None.

## Checks not done

- I did not run the game or the scene viewer; all four root causes are from reading code and history. Cause 1 and 3 are arithmetic certainties given the code read; cause 3's claim for REMOTE rounds rests on `client/remote_projectile_reconstructor` stamping `spawn_timestamp` with the fire event's tick and advancing the round once per tick from the event's muzzle. The coder must confirm that in step 4 (read `ingest`/`step` there); if the reconstructor's first published state is already one step past the muzzle with age 0, say so in the run log and keep the fix for local rounds only, leaving remote on `prev_position` at age 0 semantics as found.
- Not checked: whether `tools/scene_viewer` can show the map-select screen for an agent-side picture of fix 1.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (new leaf has no deps).
- [x] Simulation invariants in GUIDELINES.md hold (render-only plan; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line (1 and 2 by playtest + static_assert, stated).
- [x] Open questions empty.
