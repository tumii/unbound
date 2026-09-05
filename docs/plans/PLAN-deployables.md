# PLAN-deployables: destructible placed boxes in the simulation

Status: in-progress (coder live since 2026-09-05 from main `17b7ae9`, night mode, alone)
Backlog source: docs/backlog/add-tutorial-map.md (the "destructible (1hp) blocks" and "blocks with shields" the 2D course needs; the developer's decision 2026-09-04: "new type, deployable -> we need this type anyway, it also has a volume, hitpoints, potentially shields, the grenade-type 'mine' could also be handled as one")
Concept sources: csvs/unbound - numbers - weapons.csv rows "deployables", "makerturret (needs at least 3 gren slots) marks opponent in LoS within X[m]", "protectorturret (needs at least 5 gren slots) shoots down all slow projectiles/grenades within small radius"; csvs/unbound - gameplay.csv row "regeneration / middle ground: players will have a (small amount of) regenerating ""shield"" as well as ""hitpoints"", which do not regenerate"; csvs/unbound - weapons - public summary.csv row "(mine) stays where it is (does hover), no friend or foe detection, explodes on contact or damage"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Sequenced before PLAN-tutorial-map.md (which places five of these and reads their destruction events). No other plan touches `physics/world_step.cpp`, `sync/serialization.cpp` or `physics/surface_contact.hpp` today.

## Goal

The sim gets a second kind of damageable body beside the agent: a **deployable** — a placed, static, yawed box with hitpoints, an optional regenerating shield and a team, that blocks agents and projectiles exactly like a map structure, takes direct-hit, splash damage, and is pruned when its hitpoints reach 0. It is what the tutorial's destructible blocks are, and it is the shape the CSV's deployables (turrets) and the mine chassis will grow from. Nothing about how a deployable is *placed by a player* is in this plan; the server gains a between-ticks `addDeployable` and that is the only producer.

## Scope

- In:
  - `DeployableState` in `WorldState::deployables`; fixed-point, deterministic, serialized (new snapshot section, format bump).
  - Deployables are solids: every alive one is a `StructurePrimitive` box for `step()` (agents are pushed out of it, stand on it, ski it) and `stepProjectile` (rounds impact/bounce/explode on it).
  - Damage: a projectile's structure impact on a deployable applies the same direct-hit damage an agent hit would; an explosion applies its distance-based damage (no impulse — deployables never move); shield-first, armor overflow, `last_damage` gate, regen to `shield_max` with the agents' rate; pruned at `hitpoints <= 0`.
  - Events: `DeployableDamageEvent`, `DeployableDestroyedEvent` in `WorldStepEvents` (stats ignore them).
  - `GameServer::addDeployable` / `removeDeployable` (between ticks, ids minted server-side).
  - Client: full snapshots carry them; a lean snapshot keeps the client's current list; the remote-projectile reconstructor collides against them.
  - Render: both backends draw them (2D slice quad + hitpoint/shield bars, 3D oriented box + translucent shield shell), colour by hitpoint fraction, shield outline blinking while regenerating.
- Out (non-goals and follow-ups):
  - Player placement (arm-slot deployables), turrets' own behaviour, the mine chassis becoming a deployable — follow-ups; this plan only makes them possible.
  - Melee damage to deployables (`resolveMeleeHits` stays agents-only).
  - Minimap/overview symbol, sounds, reliable-stream events to remote clients (a remote client learns via the 5 Hz full snapshot).
  - Non-box shapes; deployables affecting jet ground effect (`world/jet_clearance` reads map structures only).
  - A broad phase for solids (ISSUES "Structure queries have no broad phase" — counts stay tiny).

## Current state

- `physics/world_state.hpp`: `WorldState{tick, slice, constraint, phase, friendly_fire, agents, projectiles, explosions}`; `stepWorld(prev, input, map, timing_out, events_out)` pure.
- `physics/world_step.cpp`: agents via `stepAnySuit` (switch over `SuitType` calling `step<Suit>(state, input, map, suit, constraint)`), fire spawns, `stepProjectile(projectile, map, next.tick, constraint)` per round, `resolveMeleeHits`, `resolveProjectileCollisions(&agents, tick, &projectiles, damage_out, friendly_fire)`, `resolveAgentCollisions`, explosions via `applyExplosionForce(explosion, peak_impulse, peak_damage, owner, &agents, &projectiles, damage_out, friendly_fire)`, `erase_if(agents, armor <= 0)`.
- Structures reach the kernel only through `map.structures` (`physics/physics_world.cpp` lines ~958–1000, `physics/projectile.cpp` lines ~394–440) via `physics/surface_contact.hpp`: `queryStructureContacts(std::vector<StructurePrimitive> const&, bottom, top, radius)`, `sweptStructureContacts(structures, bottom_start, top_start, bottom_end, top_end, radius, double* hit_t)`, `classifyStructureSupport(structures, ...)`, `nearestStructureSurface(structures, point, max_distance)`. `SurfaceContact{normal, penetration, point}` names no structure.
- Direct-hit damage lives inline in `resolveProjectileCollisions` (`projectile.cpp` ~684–696): `max(1, llround((k_damage_per_joule * impact_joules + weaponSpec(weapon).flat_hit_damage) * damage_percent/100))`. Splash: `explosionDamageAtDistance(explosion, peak_damage, position)` (`explosion.cpp`), then `applyDamage(PlayerState&, damage, now)` (`physics_world.hpp`: shield first, armor overflow, `last_damage` touched when damage > 0). Team rule: `damageLands(source_agent, source_team, target, friendly_fire)` (`physics_world.hpp` ~200).
- Shield regen: `shieldRegenRateHpPerSecond(seconds_since_gate_opened)` (`physics_world.hpp` ~174), gate `k_shield_regen_delay` (`sim_constants.hpp`), clamp at `k_shield_max_hitpoints` (`physics_world.cpp` ~1227).
- `sync/serialization.cpp`: `k_format_version = 10`; `SnapshotSections {k_agents_only=0, k_projectiles=0b01, k_explosions=0b10, k_full=0b11}`; `serializeWorldState(state, sections)` writes magic, version, sections, tick, slice, agents, projectiles, explosions with `checkedCount` guards; `putOptTick`/`getOptTick` encode `last_damage`; `checkedSuit`/team checks reject bad bytes.
- `client/game_client.cpp` `applySnapshot` (~66–98): on a lean snapshot the client's own `projectiles`/`explosions` are preserved across the apply. `client/remote_projectile_reconstructor.cpp` line 48: `stepProjectile(t.state, map, next, constraint)`.
- `server/game_host.cpp` ~623: full snapshot `SnapshotSections::k_full`, lean `k_agents_only`.
- `app/session.hpp`: `publishWorld(world, local_id, state_buffer, bots_buffer, projectile_buffer, explosion_buffer, ...)`; `app/frame_scene.hpp` `FrameSceneInput{..., projectiles, explosions, ...}` → `FrameScene`.
- Render: `render/renderer.cpp` `drawStructureSlices(renderer, camera, GameMap const&, slice)` (fills `k_structure_slice_fill`, outlines `k_structure_slice_outline`), `drawCapsuleStatusBars(...)`; `render/renderer3d_impl.cpp` draws agents via `m_entity->addCapsule(...)` (~607, ~625); `render/entity_renderer.hpp` `addOrientedBox(center, half_extents, forward, right, up, color)` and `addTranslucentOrientedBox(...)`; `render/visuals.hpp` `k_shield_border_color{0.3,0.6,1.0,1}`, `k_shield_bar_color`, `k_health_fill_color`, `k_shield_blink_half_period_ns`; `render/shield_regen.hpp` `shieldRegenerating(PlayerState const&)`.
- STATUS.md "Simulation core", "Game-event stream", "Netcode / Two-tier snapshots"; ISSUES.md "Weapons-balance follow-ups (c) deployables (turret/sensor chassis)", "(e) mines detonating on damage" (this plan is their foundation, it closes neither), "Structure queries have no broad phase".

## Design

### Data (`physics/deployable.hpp`, target `physics:types`, data leaf)

```cpp
/// \brief One placed, static, destructible box: the element type of WorldState::deployables.
/// \detail Fixed-point like PlayerState: `center` is an exact-mm affine point, `half_extents`
///   exact mm (> 0 on every axis), `yaw` a quantized turn (core/angle.hpp, 65536 units per
///   circle) about world +z. `hitpoints` never regenerates; `shield` regenerates toward
///   `shield_max` on the agents' own gate/rate (physics/deployable_step.hpp). `shield_max == 0`
///   means "no shield at all" -- `shield` stays 0 and never regenerates. `team_id` follows
///   world/game_mode.hpp (0 = no team). `owner` is the agent that placed it, 0 for a world-owned
///   one. `id` is server-minted (GameServer::addDeployable), stable, never 0 inside a world.
struct DeployableState {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    Vec3Point<ExactLength> center;
    Vec3<ExactLength> half_extents;
    std::uint16_t yaw = 0;
    std::int32_t hitpoints = 1;
    std::int32_t hitpoints_max = 1;
    std::int32_t shield = 0;
    std::int32_t shield_max = 0;
    std::optional<TickPoint> last_damage;
};

/// \brief The solid a deployable presents to the kernel: a StructureKind::k_box at `center`,
///   half extents and yaw (yawFromQuantum) copied over, every arc field left default.
/// \detail Pure, exact (int mm -> double mm). This is the ONLY bridge between a deployable and
///   the structure queries; nothing else in physics reads DeployableState's geometry.
[[nodiscard]] StructurePrimitive deployableSolid(DeployableState const& deployable);
```

`WorldState` gains `std::vector<DeployableState> deployables;` after `explosions`. `ProjectileState` gains one transient (never serialized, reset to -1 by `stepProjectile` at entry): `std::int32_t impact_solid = -1;` — the index into the solids span of the structure the round impacted this tick (see below).

### Solids (`physics/surface_contact.hpp`, `physics/physics_world.hpp`, `physics/projectile.hpp`)

- `SurfaceContact` gains `std::size_t solid_index = 0;` — index into the span the query was given. Every query function below fills it.
- `queryStructureContacts`, `sweptStructureContacts`, `classifyStructureSupport`, `nearestStructureSurface` change their first parameter from `std::vector<StructurePrimitive> const&` to `std::span<StructurePrimitive const>` (a vector converts implicitly; no call site changes). Doxygen `\detail` of each gains: "`solid_index` is the element's index in `solids`; contacts are returned in ascending index order".
- `step<Suit>` gains an overload with a trailing `std::span<StructurePrimitive const> solids` (no default; the existing five-argument signature forwards `map.structures`). Inside, every read of `map.structures` becomes `solids`.
- `stepProjectile` gains the same trailing-`solids` overload; the four-argument form forwards `map.structures`. When the tick registers a structure impact (the code path in `projectile.cpp` ~400–440 that today counts a map impact / bounces / stops the round) it sets `impact_solid` to the earliest swept contact's `solid_index` (or, on the already-overlapping query path, the first contact's).
- `physics/deployable_step.hpp` (target `physics:sim`):

```cpp
/// \brief `map.structures` followed by `deployableSolid(d)` for every `d` in `deployables`, in
///   order -- the span every kernel call of one tick shares.
/// \detail Index `i < map.structures.size()` is a map structure; index `map.structures.size() +
///   k` is `deployables[k]`. Pure; allocates one vector per call (counts are tiny).
[[nodiscard]] std::vector<StructurePrimitive> worldSolids(
    GameMap const& map, std::vector<DeployableState> const& deployables);

/// \brief Applies `damage` to `deployable`: shield absorbs first, the overflow reaches
///   `hitpoints` (floored at 0); `last_damage` is set to `now` whenever `damage > 0`.
/// \pre None; every input is answered.
/// \detail Same contract as physics_world.hpp's applyDamage for a PlayerState: `damage <= 0`
///   is a no-op that returns 0 and leaves `last_damage` alone; a fully-wasted hit (already at
///   0/0) returns 0 but still touches `last_damage`. Returns the hitpoints actually removed
///   (shield + hitpoints). Pure with respect to everything but its first argument.
std::int32_t applyDeployableDamage(DeployableState& deployable, std::int32_t damage, TickPoint now);

/// \brief One tick of shield regeneration: the deployable with `shield` advanced toward
///   `shield_max`.
/// \detail Gate and rate identical to an agent's: no regen while `now - *last_damage <
///   k_shield_regen_delay`; otherwise `shield += shieldRegenRateHpPerSecond(seconds since the
///   gate opened) * k_physics_tick`, integrated in double and clamped to [0, shield_max] BEFORE
///   narrowing to int32 (same clamp-then-narrow rule as step()'s own shield line). A never-damaged
///   deployable regenerates from tick 0. `shield_max == 0` returns the input unchanged. Pure.
[[nodiscard]] DeployableState stepDeployableShield(DeployableState const& deployable, TickPoint now);
```

- `physics/projectile.hpp` gains the factored direct-hit formula, used by `resolveProjectileCollisions` (agents) and `stepWorld` (deployables) alike:

```cpp
/// \brief Hitpoints a direct hit by `projectile` deals at relative impact velocity
///   `relative_velocity`: `max(1, llround((k_damage_per_joule * 0.5 * mass * |v|^2 +
///   weaponSpec(projectile.weapon).flat_hit_damage) * projectile.damage_percent / 100))`, with
///   `mass` from physicsPropertiesForProjectile(projectile.kind).
/// \pre None.
/// \detail Exactly the expression resolveProjectileCollisions applied inline before this plan
///   -- pinned by a test comparing both paths on the same inputs. A zero relative velocity still
///   deals `max(1, flat_hit_damage * damage_percent / 100)`. Pure.
[[nodiscard]] std::int32_t projectileImpactDamage(ProjectileState const& projectile,
                                                  Vec3<Speed> const& relative_velocity);
```

### The tick (`physics/world_step.cpp`)

Order inside `stepWorld`, new steps marked (+):

1. `next.deployables = prev.deployables;` (+)
2. `std::vector<StructurePrimitive> const solids = worldSolids(map, next.deployables);` (+)
3. Agents: `stepAnySuit(..., solids)`.
4. Fire spawns (unchanged).
5. Projectiles: keep the pre-step velocity `v0` of each round, then `projectile = stepProjectile(projectile, map, next.tick, constraint, solids)`. (+) If `projectile.impact_solid >= map.structures.size()`: `k = impact_solid - map.structures.size()`; if `damageLands(owner, owner's team read off next.agents (0 when the owner has no body), deployables[k].team_id, next.friendly_fire)`: `removed = applyDeployableDamage(next.deployables[k], projectileImpactDamage(projectile, v0), next.tick)`; push `DeployableDamageEvent{owner, id, removed}` when `removed > 0`.
6. Melee, projectile-vs-agent, agent-vs-agent (unchanged).
7. Explosions: `applyExplosionForce(..., friendly_fire, &next.deployables, &events.deployable_damage)` (+ see below).
8. Shield regen: `d = stepDeployableShield(d, next.tick)` for every deployable (+). Runs after damage so a hit this tick closes the gate this tick (same order as the agent path).
9. Prune: for every deployable with `hitpoints <= 0` push `DeployableDestroyedEvent{killer = the source_owner of the LAST DeployableDamageEvent this tick naming it, or 0 if none, id}` then erase (+). Agents prune as before.

`applyExplosionForce` gains two trailing parameters `std::vector<DeployableState>* deployables = nullptr, std::vector<DeployableDamageEvent>* deployable_damage_out = nullptr`. `\detail` addition: "For every deployable, the damage point is the nearest point of its solid to the blast centre (`nearestStructureSurface` over the one-element span `{deployableSolid(d)}` with `max_distance = explosion.radius_mm`; no point within the radius = no damage); damage = `explosionDamageAtDistance(explosion, scaled_peak_damage, that point)` through `applyDeployableDamage`; NO impulse is applied. `damageLands` with the deployable's `team_id` decides, exactly as for agents. `deployables == nullptr` skips the pass."

Events (`physics/events.hpp`, data leaf):

```cpp
/// \brief `source_owner` (attacker agent id) removed `amount` hitpoints (shield + hitpoints)
///   from deployable `deployable_id`.
struct DeployableDamageEvent { std::uint64_t source_owner = 0; std::uint64_t deployable_id = 0; std::int32_t amount = 0; };
/// \brief Deployable `deployable_id` reached 0 hitpoints this tick and was pruned; `killer` is the
///   owner of the last damage it took this tick (0 when unknown).
struct DeployableDestroyedEvent { std::uint64_t killer = 0; std::uint64_t deployable_id = 0; };
```
`WorldStepEvents` gains `std::vector<DeployableDamageEvent> deployable_damage; std::vector<DeployableDestroyedEvent> deployable_destroyed;`. `GameServer`'s stats accumulation ignores both (a deployable is not a player; `damage_dealt` stays player-only).

### Server (`server/game_server.hpp`)

```cpp
/// \brief Adds a deployable to the authoritative world and returns its id.
/// \pre Call between ticks (setConstraint's discipline). `state.half_extents` > 0 on every
///   axis, `state.hitpoints >= 1`, `0 <= state.shield <= state.shield_max`,
///   `state.hitpoints <= state.hitpoints_max`, `state.team_id` is 0 or in [1, k_max_teams]
///   (never k_spectator_team) -- a violation returns 0 and adds nothing.
/// \detail `state.id == 0` mints the next id (starting at 1, continuing past the highest id in a
///   pre-composed world); a nonzero `state.id` is kept, and replaces an existing deployable
///   with that id in place (same vector position). The returned id is what
///   DeployableDamageEvent/DeployableDestroyedEvent name.
[[nodiscard]] std::uint64_t addDeployable(DeployableState state);

/// \brief Removes deployable `id` without an event. Returns false when no such id exists.
/// \pre Between ticks.
bool removeDeployable(std::uint64_t id);
```
Private: `std::uint64_t m_next_deployable_id = 1;` set from `max(id) + 1` by the pre-composed-world constructor.

### Wire (`sync/serialization.hpp/.cpp`)

- `SnapshotSections::k_deployables = 0b100`; `k_full = 0b111`. `k_format_version` 10 → 11.
- `serializeWorldState`: after explosions, the deployables section in the same "count then records" shape the other two sections use (the same "absent section" convention they follow). Record: `id u64, owner u64, team u8 (same team check as a player's), center 3x i64 mm (the helpers `putPlayer` uses for `position`), half_extents 3x i32 mm, yaw u16, hitpoints i32, hitpoints_max i32, shield i32, shield_max i32, last_damage via putOptTick`. `deserializeWorldState` rejects: a half extent `<= 0`, `hitpoints_max < 1`, `hitpoints > hitpoints_max`, `shield_max < 0`, `shield < 0 || shield > shield_max` (`std::runtime_error`, same style as `checkedSuit`), and applies `checkedCount` to the count.
- `client/game_client.cpp` `applySnapshot`: a snapshot without `k_deployables` keeps `m_world.deployables` (the projectile/explosion precedent at ~66–98).
- `client/remote_projectile_reconstructor.cpp`: `stepProjectile(t.state, map, next, constraint, solids)` with `solids = worldSolids(map, deployables)` where `deployables` is a new parameter of the reconstructor's step entry point (the client passes `m_world.deployables`). Header doc: "reconstructed rounds collide with the deployables the client currently knows; a deployable destroyed between two full snapshots may stop a reconstructed round for up to one full-snapshot period".
- `server/game_host.cpp`: full snapshots already say `k_full` — now 0b111; no change beyond the enum.

### Session / app

- `app/session.hpp` `publishWorld` gains `SnapshotBuffer<std::vector<DeployableState>>* deployable_buffer` right after `explosion_buffer` (all three thread mains and `runDedicatedServer` are unaffected in behaviour; `main.cpp` owns the buffer like `explosion_buffer`).
- `app/frame_scene.hpp` `FrameSceneInput::deployables` (default empty) copied to a new `FrameScene::deployables` (`render/renderer_api.hpp`, after `explosions`). `tools/scene_viewer` is unaffected (defaults).

### Render

- `render/visuals.hpp`:
  ```cpp
  /// \brief A deployable's body colour by hitpoint fraction: linear from k_deployable_full_color
  ///   (fraction 1) to k_deployable_empty_color (fraction 0); `fraction` clamped to [0, 1]. Pure.
  [[nodiscard]] constexpr SDL_FColor deployableColor(double hitpoint_fraction);
  inline constexpr SDL_FColor k_deployable_full_color{0.55f, 0.58f, 0.62f, 1.0f};
  inline constexpr SDL_FColor k_deployable_empty_color{0.85f, 0.20f, 0.15f, 1.0f};
  inline constexpr float k_deployable_shield_shell_alpha = 0.35f;
  inline constexpr double k_deployable_shield_shell_inflate_mm = 150.0;
  ```
  (colours: engineering choice, "grey block turning red as it dies"; shell inflate/alpha: engineering choice matching the capsule shell's look.)
- `render/shield_regen.hpp`: add `[[nodiscard]] bool shieldRegenerating(std::int32_t shield, std::int32_t shield_max, std::optional<TickPoint> last_damage, TickPoint now);` — true iff `shield_max > 0`, `shield < shield_max` and the gate is open (never damaged, or `now - *last_damage >= k_shield_regen_delay`). The existing `PlayerState` overload calls it with `k_shield_max_hitpoints`.
- 2D (`render/renderer.cpp`): `drawStructureSlices` takes `std::span<StructurePrimitive const>` plus fill/outline colours and an outline thickness; the map call passes `map.structures` with today's constants. A new `drawDeployableSlices(renderer, camera, deployables, slice, now)` draws, per deployable, `deployableSolid(d)` through it with fill `deployableColor(hitpoints / hitpoints_max)` and outline `k_shield_border_color` when `shield > 0` (blinking on `k_shield_blink_half_period_ns` while `shieldRegenerating(...)`, the capsule rule), else `k_structure_slice_outline`; then a hitpoint bar (`k_health_fill_color`) 300 mm above the box top spanning the box's slice width, with the shield overlay (`k_shield_bar_color`, fraction `shield / shield_max`) when `shield_max > 0` — the same frame/fill/height as `drawCapsuleStatusBars`, factored so both call one bar drawer. Draw order: after structures, before agents.
- 3D (`render/renderer3d_impl.cpp`): per deployable `m_entity->addOrientedBox(center, half_extents, forward = (cos yaw, sin yaw, 0), right = (-sin yaw, cos yaw, 0), up = +z, deployableColor(...))`; when `shield > 0`, `addTranslucentOrientedBox` with half extents inflated by `k_deployable_shield_shell_inflate_mm`, colour `k_shield_border_color` at `k_deployable_shield_shell_alpha`, skipped on the blink-off half-period while regenerating. No bars in 3D (follow-up).

### Numbers

| number | value | source |
|---|---|---|
| format version | 11 | wire-layout change (GUIDELINES: bump, no back-compat) |
| section bit | `0b100` | next free bit |
| shield regen gate/rate | `k_shield_regen_delay`, `shieldRegenRateHpPerSecond` | agents' own (gameplay.csv "regenerating shield") |
| direct-hit damage | `projectileImpactDamage` | the existing agent formula, unchanged |
| splash damage | `explosionDamageAtDistance` at the nearest box point | existing falloff; nearest point = honest "how close did the blast get" |
| colours / shell | table above | engineering choices |

## Acceptance criteria

- `WorldState::deployables` exists; `stepWorld` with an empty list produces byte-identical results to before (replay_test's signature unchanged for its existing worlds).
- A light agent walking into a deployable box on flat ground is stopped by it (its x never crosses the box face + radius); an agent jumping onto it stands on its top (grounded, feet at top height).
- A `k_chaingun_round` fired into a 1-hp, 0-shield deployable removes it that tick: one `DeployableDamageEvent`, one `DeployableDestroyedEvent`, list shrinks by one; the round despawns as on a structure.
- A disc exploding 1 m from a 100-hp deployable removes `explosionDamageAtDistance` at the nearest point (not the centre): a 4 m wide box 1 m away takes full peak damage even though its centre is 3 m away.
- A deployable with `shield_max = 500`, `shield = 0`, never damaged, regenerates to 500 and stops; one with `shield_max = 0` never gains shield; damage closes the gate for `k_shield_regen_delay`.
- `friendly_fire = false`: a team-1 agent's round does no damage to a team-1 deployable but does to team 0 and team 2; `friendly_fire = true` damages all; owner == shooter is damaged (no self-exemption).
- `serializeWorldState(k_full)` → `deserializeWorldState` round-trips every field of every deployable; `k_agents_only` yields an empty list and `GameClient::applySnapshot` keeps the previous one; a record with `shield > shield_max` or a half extent 0 throws.
- `GameServer::addDeployable` mints 1, 2, 3…; a pre-composed world with ids {5, 9} mints 10 next; a precondition violation returns 0 and adds nothing; `removeDeployable` returns false for an unknown id.
- `RemoteProjectileReconstructor` stops a reconstructed round at a known deployable.
- Both backends draw deployables (2D: quad + bars; 3D: box + shell) — playtest.
- `scripts/dependency-graph.sh --check` passes; no new package edge (physics/sync/client/server/app/render only gain intra-package or already-allowed edges).

## Test contract

Do not test: exact colours, the regen curve's values, `k_deployable_*` constants, private id counters, ImGui/GPU output.

- `deployableSolid`: box kind; centre/half extents equal the ints; `yaw = 16384` gives `yaw_rad = pi/2` (within 1e-9); arc fields default.
- `applyDeployableDamage`: classes: damage ≤ 0 (no-op, returns 0, `last_damage` untouched); damage < shield (shield only, `last_damage == now`); damage spanning shield into hitpoints; damage beyond both (hitpoints floored at 0, return = shield + hitpoints removed); `shield_max = 0, shield = 0` (all to hitpoints). Boundary: damage == shield exactly.
- `stepDeployableShield`: never damaged → grows; `last_damage = now` → unchanged; `last_damage = now - k_shield_regen_delay` (inclusive boundary) → grows; at `shield_max` → unchanged; `shield_max = 0` → identity; result never exceeds `shield_max`, never below 0.
- `worldSolids`: size = structures + deployables, order, index mapping.
- `projectileImpactDamage`: equals the value `resolveProjectileCollisions` deals for the same projectile/velocity (pin by running both on one agent hit); zero velocity → `max(1, flat * pct/100)`; `damage_percent` scaling; minimum 1.
- `SurfaceContact::solid_index`: a two-box span, capsule touching only the second → index 1; both → ascending order.
- `stepProjectile` with solids: a round flying into a deployable box sets `impact_solid` to its index; into a map structure → that index; a miss → -1; the value is -1 again on the next tick (transient).
- `stepWorld` scenarios (fixture: flat `testing/map_fixtures.hpp` map): the acceptance criteria 2–6 above, plus determinism: two runs of 300 ticks with deployables, projectiles and explosions give identical `WorldState` (extend `replay_test`'s signature to fold deployables in).
- `applyExplosionForce` with deployables: nearest-point rule; `deployables == nullptr` skips; impulse never changes anything (deployables have no velocity to check — assert position/half extents unchanged); `damageLands` rule.
- Serialization: round trip of a 3-deployable world; each rejection class listed in Design throws `std::runtime_error`; a version-10 blob is rejected (version byte).
- `GameServer`: `addDeployable` id rules and precondition returns (each violated field one case); `removeDeployable`; `tick()` prunes a destroyed deployable and `events().deployable_destroyed` names it; `stats()` unchanged by deployable damage.
- `GameClient::applySnapshot`: lean keeps, full replaces.
- Reconstructor: one deployable in the path stops the round; none → unchanged behaviour.
- Smoke: `net_session_test`-style host + client over `LoopbackLink`: host adds a deployable, client's next full snapshot carries it; the client's own shot destroys it on the host; the client's list is empty after the following full snapshot.

## Playtest steps

Setup: `bots = 0`, any flat map, local play. There is no in-game placement yet: for the playtest the coder adds a temporary hidden `--debug-deployable` argument? **No** — instead the tutorial map plan is the playtest vehicle; the deployables plan's human checks are folded into PLAN-tutorial-map's playtest (blocks visible in 2D and 3D, bars, shield blink, blocking, destruction). The orchestrator copies nothing from here.

## Sequencing

1. `physics/deployable.hpp` (data) + `deployable_test.cc`; `events.hpp` structs; `world_state.hpp` field; BUILD (`physics:types` hdr, `physics:sim` src).
2. `surface_contact.hpp/.cpp`: span parameters + `solid_index`; tests.
3. `projectile.hpp/.cpp`: `projectileImpactDamage` (refactor `resolveProjectileCollisions` to call it), `impact_solid`, solids overload of `stepProjectile`; `physics_world.hpp/.cpp`: solids overload of `step`; tests.
4. `deployable_step.hpp/.cpp` (`worldSolids`, `applyDeployableDamage`, `stepDeployableShield`); `explosion.hpp/.cpp` deployables pass; tests.
5. `world_step.cpp` tick integration; `world_step`/`replay` tests.
6. `sync/serialization` (section, version 11) + tests; `client/game_client` lean-keep; `remote_projectile_reconstructor` solids; `server/game_server` add/remove + tests; net session smoke.
7. `app/session` `publishWorld` param + `main.cpp` buffer; `frame_scene`; `renderer_api` field.
8. `render/visuals`, `shield_regen` overload, 2D drawer, 3D drawer.
9. `scripts/dependency-graph.sh --check`; MAP.md line for `physics/deployable*` (orchestrator).

Every step leaves the tree green. Steps 7–8 are disjoint from PLAN-tutorial-map's files except `main.cpp` and `session.hpp` (that plan starts after this one merges).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`deployable.hpp` depends on core + world/structure_primitive, both already below physics).
- [x] Simulation invariants hold: `stepWorld` stays pure (solids are built from state + map each tick; no clock/RNG/I-O); state is int mm; `TickPoint` only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
