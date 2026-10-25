# PLAN-rubber-patch-sim: the rubber payload and its patch in the simulation and on the wire

Status: ready
Pair: normal
Backlog source: none (draft given by the developer in the planning session; first of two plans, before `PLAN-rubber-patch-render.md`)
Concept sources:
- `guidance/unbound - weapons - public summary.csv`: ",,(rubber),makes one patch of the environment bouncy (100% return of kinetic energy) for short time"; ",general,grenades are built from a chassis and a payload; all fly the same trajectory,"
- `guidance/unbound - numbers - weapons.csv`: ",rubber,make environment patch bouncy for a short periode of time"; "Grenades have some different payloads and some different types, freely combinable."
- `guidance/unbound - loadout.csv` row 27: "grenades in unbound are built modular from a chasis and the payload … various payloads ranging from pure damage to high utility."
- No `guidance/deviation-*.md` touches these rows. Rubber combines with every chassis, mines included, as the CSV says.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Rubber becomes a fifth grenade payload, combinable with every chassis (impact, bouncy, sticky, hover mine, ground mine). It bursts like any payload: an ordinary `Explosion` of 2 m radius with no push and no damage. The burst leaves a rubber patch: for 5 s, every environment surface inside the burst sphere that faces the burst point is rubber. Agents and bouncing rounds that hit it come back at full speed (the CSV's "100% return of kinetic energy"), and agents take no landing damage there. The patch is part of `WorldState`: deterministic, predicted by clients, corrected by every snapshot.

## Scope

- In:
  - `weapon::PayloadType::k_rubber`.
  - Five rubber arm-throwable rows with `Fuse` rows equal to their chassis siblings and `Explosion` rows (2 m, no push, no damage).
  - The payload in the loadout screen, the browser tab and the config through the existing chassis × payload machinery.
  - The rubber readout line.
  - `RubberPatch`, `WorldState::rubber_patches`, spawned by the explosion pass for every rubber explosion (thrown, fired from a mine, mine chain).
  - The contact rule and the elastic response in agent contacts (`step`, `stepAuthored`) and round bounces (`stepProjectile`, `catchUpLateRound`).
  - Prune after 5 s.
  - Patches ride every snapshot; snapshot version incremented.
  - The client's remote round reconstructor sees the patches.
- Out (non-goals and follow-ups):
  - Drawing the patch (`PLAN-rubber-patch-render.md`). The burst's own explosion flash is drawn already, in the payload colour.
  - A dedicated rubber sound: the generic explosion cue at its minimum scale plays.
  - Trajectory preview and overlays ignore patches.
  - Occlusion: a surface that faces the burst behind another wall, inside the sphere, is rubber too.
  - HUD and minimap markers.
  - Kill credit for a fall after a bounce.
  - No rubber-specific direct-hit rule. A rubber grenade striking an agent deals what the momentum model gives every arm grenade (`projectileImpactDamage`; the rows carry no `hit_impulse`, so its floor of 1 hp; inside a bounce window the blunt bounce impulse).

## Current state

- Tables (`unbound/common/weapon/`):
  - `payload_type.hpp`, `payloads.hpp` (`k_payloads` keyed by index).
  - `weapon_type.hpp`, `weapons.hpp`: arm rows ~442-628 with `.family = "arm"`, `.category = k_arm`, cooldown 300 ms, `launch_speed 41'667 mm/s`. Grenade lifetime is 6 s for impact and sticky, 3 s for bouncy. Mines are `k_mine` body, behavior `k_hover` / `k_placed`, infinite lifetime.
  - `fuse.hpp`: impact `hard_fuse 5 s`; bouncy `bounce_window 1 s, hard_fuse 2 s, proximity 500 mm`; sticky `fuse_after_impact 2 s, hard_fuse 5 s`; mines have no fuse row.
  - `explosion.hpp` (`k_explosion_extensions`, `detail::payloadExplodes` with the `static_assert` "exactly the weapons with an exploding payload have an Explosion").
- `unbound/game/loadout.hpp`: `armThrowBehaviors()` / `armThrowPayloads()` (first appearance in `k_weapons`), the `static_assert` that every behavior × payload has a throwable, `armThrowFromNames`. A rubber row for every chassis keeps all of these true unchanged.
- `unbound/game/loadout_stats.cpp` `grenadePayloadDescription` (switch with `default`). `grenadeBlastLine` is generic over the `Explosion` row.
- Literal payload lists to extend: `src/unbound/serve/config_server.cpp` ~3091 (`"payloads"` literal `{explosive, impulse, shock}`), `src/unbound/config/game_config_fields.cpp` ~40-55 (`grenade_payload` choices). The loadout screen already iterates `armThrowPayloads()`.
- Agent contacts: `src/unbound/physics/physics_world.cpp` `step()` ~1013-1260.
  - Every surface contact goes through `resolve_wall(n)` / `resolve_impact(n)`, which add to `removed_speed_squared`. That becomes `output.impact_hitpoints` (~2006), the landing damage `stepWorld` applies as `DamageSource::k_environment`.
  - Call sites: map edge and slice chord, region walls, `resolve_against_face` (structures and deployables), ceiling, floor.
  - Declarations: `step` in `physics_world.hpp` ~462, `stepAuthored` in `action_gate.hpp` ~175.
- Round bounces: `src/unbound/physics/projectile.cpp` `stepProjectile(..., solids)` ~246.
  - Every surface response of a bouncing round goes through the lambda `bounced(v, n, wall)`.
  - Before it, `note_into_face(n)` sets `landed` for a `k_landing` round.
- `src/unbound/physics/world_step.cpp`:
  - `catchUpLateRound` ~91; the agent loop; the projectile loop ~512.
  - The explosion pass ~620-700, with one branch for despawning rounds (`Explosion` from `p.spawn.weapon`) and one for the mine chain (`mineBlastWeapon(payload)`, the hover row of the payload). Each branch builds an `Explosion`, pushes an `ExplosionEvent` and calls `applyExplosionForce`.
  - `kinematics/explosion.hpp` has `explosionRadius`, `explosionPayload`.
- Zero push is harmless downstream:
  - `unearthPlantedFlags` (`physics/flag_step.cpp` ~330) frees a flag only above a speed threshold, so a zero push frees none.
  - `audio/sound_cues.cpp` `explosionRecipe` clamps its scale to ≥ 0.25.
  - Debris adds no push.
- Wire: `src/unbound/sync/serialization.cpp`.
  - `serializeWorldState` / `deserializeWorldState` ~1080-1170. Flags ride every snapshot with no section bit. The lean snapshot is `k_agents_only | k_deployables` (`server/game_host.cpp` ~1057).
  - `checkedMinePayload` accepts `armThrowPayloads()`, so rubber mines decode with no change.
  - `k_snapshot_format_version = 65`.
- Client: `GameClient::applySnapshot` takes the authoritative world whole (keeping only its own projectiles and explosions across a lean snapshot). `RemoteProjectileReconstructor::step(now_tick, map, constraint, deployables, agents)` is called from `app/session.cpp` ~3258.
- Replay: `replay/interpolate.cpp` copies record `a`.
- Issue `docs/issues/low-26-09-03-20-unimplemented-arm-items.md` item (b) names emp and rubber. When this plan lands, the orchestrator rewords (b) and the title to emp and the sensor chassis only, and updates the link title in `unbound/game/arm_item.hpp`. The coder does not edit the issue.

## Design

Tables:
- `k_rubber` goes after `k_shockwave`, before `k_count`. Its row: `name "rubber"`, `display_name "Rubber"`, `color Color{255, 51, 204, 255}` (grapple pink: `render/visuals.hpp` `k_grapple_line_color {1.0, 0.2, 0.8}` × 255), `tints_projectile = true`.
- Five weapons, each right after its chassis' shock row (enum, `k_weapons`, and the extension tables in the same positions): `k_grenade_impact_rubber`, `k_grenade_bouncy_rubber`, `k_grenade_sticky_rubber`, `k_mine_rubber`, `k_ground_mine_rubber`.
  - Names `"grenade_impact_rubber"`, …, `"mine_rubber"`, `"ground_mine_rubber"`.
  - Display names `"Impact Grenade (Rubber)"`, `"Bouncy Grenade (Rubber)"`, `"Sticky Grenade (Rubber)"`, `"Mine (Rubber)"`, `"Ground Mine (Rubber)"`.
  - Every other field equal to the chassis' explosive row. Grenade `Fuse` rows equal the explosive sibling's.
- `Explosion` rows for all five: `{.radius = 2'000.0 * mm}` (peak impulse 0, explosive damage 0). `detail::payloadExplodes` returns true for `k_rubber`.
- The payload order of first appearance becomes explosive, impulse, shock, rubber.

New and extended files:
| file | target | content |
|---|---|---|
| `unbound/game/rubber_patch.hpp` (new) | `//unbound/game:rubber_patch` (deps common:units) | `k_rubber_patch_lifetime_ns`, `k_rubber_min_bounce_speed` |
| `unbound/state/rubber_patch.hpp` (new) | `//unbound/state:rubber_patch` (deps common:units, common:vec3, common:weapon) | `RubberPatch` |
| `unbound/state/world.hpp` | `:world` (+ `:rubber_patch`) | `WorldState::rubber_patches` |
| `unbound/kinematics/rubber_patch.hpp` (new) | `//unbound/kinematics:rubber_patch` | `rubberPatchActive`, `rubberPatchRadius` |
| `src/unbound/physics/rubber_patch.{hpp,cpp}` (new) | the `cc_library` holding `surface_contact.cpp` | `touchesRubberPatch`, `rubberBounce` |

All edges exist already (state → common and game, kinematics → state, physics → kinematics, sync → state, client → state). No new package edge; state keeps assertion 9.

Patch spawn: in both explosion branches of `stepWorld`, after `applyExplosionForce`, when `explosionPayload(explosion) == weapon::PayloadType::k_rubber`, `next.rubber_patches.push_back(RubberPatch{explosion.position, explosion.source_weapon, next.tick})`. A burst far from every surface still makes a patch; it touches nothing.

Per tick in `stepWorld`:
1. Right after the deployables are carried: `next.rubber_patches = prev.rubber_patches` minus every patch with `next.tick - spawn_tick >= k_rubber_patch_lifetime_ns`.
2. `next.rubber_patches` (span) goes to every `step` / `stepAuthored`, `catchUpLateRound` and the projectile loop's `stepProjectile`. Each tests activity with its own `now`.
3. The explosion pass appends.
- A patch spawned at tick T acts from T + 1 tick to T + lifetime − 1 tick and is pruned at T + lifetime.

Contact rule (one predicate for agents and rounds, and the render plan's shader uses the same test):
- A body touching the environment with outward unit normal `n` is on an active patch when both hold:
  1. its contact point `p` lies within the patch radius of the patch centre (`p` = the point of the body's axis segment closest to the centre, moved by `-n * body_radius`);
  2. the face faces the burst: `dot(n, centre - p) >= 0`.
- So a burst in a room corner covers the floor and both walls inside 2 m. A burst above a slab covers its top but not its underside. A thin wall's far side is not covered.
- On a patch, when the into-face speed is at least `k_rubber_min_bounce_speed`, the velocity becomes the mirror `v - 2 (v·n) n`.
  - The agent adds nothing to `removed_speed_squared` for that contact, so the patch deals no landing damage.
  - A slower contact resolves as off the patch, so standing and walking never hop.
- Agents: axis = upright capsule axis at the resolved pose (`suitCapsule(prev.spawn.suit_type)` at `new_pos`), radius = capsule radius. The hook covers both `resolve_wall` and `resolve_impact`, so every agent call site.
- Rounds: axis = centre (both ends), radius = body radius. Shockwave parts never consult patches. The hook is the `bounced` lambda. When the rubber response applies, `note_into_face` must not set `landed` for that contact: the thrown flag bounces instead of landing. Non-bouncing rounds never reach `bounced`: impact, sticky, and armed bouncy past its window.

Wire:
- After the flags, in every snapshot (no section bit): `u32 count`, then per patch the centre (`putPoint`), `source_weapon` (u8, as other weapon bytes), spawn tick (`putTick`).
- The decoder throws `std::runtime_error("deserialize: bad rubber patch")` for a weapon whose payload is not `k_rubber` or that has no `weapon::Explosion`. The count goes through `checkedCount`.
- `k_snapshot_format_version` + 1 (new section; weapon and payload counts change too).

Config and browser:
- `game_config_fields.cpp` gains the choice `rubber`.
- `config_server.cpp` `"payloads"` is built from `armThrowPayloads()` instead of the literal list. `"grenade_blasts"` picks up the rubber pairs on its own.
- The embedded page needs no change: it lists every `payloads` entry for every chassis.

Numbers:
| constant | value | source | lives in |
|---|---|---|---|
| rubber `Explosion::radius` | 2'000 mm | developer's draft ("2m radius") | `explosion.hpp`, five rows |
| `k_rubber_patch_lifetime_ns` | 5 s | developer's draft ("for 5s"); CSV "short time" | `unbound/game/rubber_patch.hpp` |
| `k_rubber_min_bounce_speed` | `1.0 * m / s` (`Speed`) | engineering: 10× one tick of gravity (0.098 m/s), so no hopping at rest; far below `k_impact_safe_speed` 15 m/s, so every hurting contact bounces | same |
| payload colour | `{255, 51, 204, 255}` | developer: "pink … like grapple" | `k_payloads` |
| rows' fuse, cooldown, speed, lifetime | equal to the chassis' explosive row | CSV "all fly the same trajectory" | `weapons.hpp`, `fuse.hpp` |

Threads: none; everything runs inside `stepWorld` and its client copies.

### Public API sketch

```cpp
// unbound/common/weapon/payload_type.hpp
    k_rubber,  ///< bursts with no push and no damage, leaving a rubber patch for
               ///< k_rubber_patch_lifetime_ns (unbound/game/rubber_patch.hpp)

// unbound/game/rubber_patch.hpp
/// \brief How long a rubber patch lasts from the tick its burst happens.
inline constexpr NanosecondI64 k_rubber_patch_lifetime_ns = 5'000'000'000 * ns;
/// \brief The least into-face speed a contact on an active rubber patch needs to bounce
///   elastically; a slower contact resolves as off the patch.
inline constexpr Speed k_rubber_min_bounce_speed = 1.0 * m / s;

// unbound/state/rubber_patch.hpp
/// \brief One rubber patch: where a rubber payload burst, whose burst it was and when. Every
///   environment surface within the burst's radius that faces `center` is rubber while the patch
///   is active (physics/rubber_patch.hpp `touchesRubberPatch`). Nothing about it is stepped.
/// \detail `source_weapon` is the weapon of the burst's `Explosion` (its payload is `k_rubber` and it
///   has a `weapon::Explosion`, whose radius is the patch radius).
struct RubberPatch {
    Vec3Point<ExactLength> center;
    weapon::WeaponType source_weapon = weapon::WeaponType::k_none;
    TickPoint spawn_tick = tickFromNanos(0);
};

// unbound/state/world.hpp, in WorldState
    /// Rubber patches, in spawn order: `stepWorld` appends one per rubber explosion and drops each
    /// at the first tick with `tick - spawn_tick >= k_rubber_patch_lifetime_ns`. Rides every
    /// snapshot, lean or full.
    std::vector<RubberPatch> rubber_patches;

// unbound/kinematics/rubber_patch.hpp
/// \brief Whether `patch` acts on contacts at tick `now`:
///   `0 < now - patch.spawn_tick < k_rubber_patch_lifetime_ns`. Pure.
[[nodiscard]] bool rubberPatchActive(RubberPatch const& patch, TickPoint now);

/// \brief The patch radius: the `weapon::Explosion::radius` of `patch.source_weapon`.
/// \pre `patch.source_weapon` has a `weapon::Explosion`.
[[nodiscard]] MilliMeterF64 rubberPatchRadius(RubberPatch const& patch);

// src/unbound/physics/rubber_patch.hpp
/// \brief Whether a body touching the environment with outward unit normal `n` touches a patch of
///   `patches` that is active at `now`.
/// \detail The body is the segment `axis_a`..`axis_b` swept by a sphere of `body_radius` (an
///   agent's upright capsule axis; a round passes its centre as both ends). Per patch with
///   `rubberPatchActive(patch, now)`: contact point `p` = (the segment's point closest to
///   `patch.center`) - `n * body_radius`; touched iff `|p - patch.center| <=
///   rubberPatchRadius(patch)` and `dot(n, patch.center - p) >= 0` (the face looks toward the
///   burst). False for an empty span. Pure.
/// \pre `n` is a unit vector; `body_radius >= 0`.
[[nodiscard]] bool touchesRubberPatch(std::span<RubberPatch const> patches, TickPoint now,
                                      Vec3<Length> const& axis_a, Vec3<Length> const& axis_b,
                                      Length body_radius, Vec3<double> const& n);

/// \brief The rubber response of velocity `v` against a face with outward unit normal `n`: the
///   mirror `v - 2 (v . n) n` when the into-face speed `-(v . n)` is at least
///   `k_rubber_min_bounce_speed`, nullopt otherwise (moving along or away, or slower).
/// \detail Keeps `|v|` and the tangential component exactly (before rounding). Pure.
/// \pre `n` is a unit vector.
[[nodiscard]] std::optional<Vec3<Speed>> rubberBounce(Vec3<Speed> const& v,
                                                      Vec3<double> const& n);

// src/unbound/physics/physics_world.hpp (changed)
/// \detail ... `rubber_patches`: every surface contact of this tick (map edge, region wall,
///   structure or deployable face, floor, ceiling) for which `touchesRubberPatch(rubber_patches,
///   now, capsule axis at the resolved pose, capsule radius, n)` holds and `rubberBounce(velocity,
///   n)` has a value takes that reflection instead of the ordinary resolution and removes no
///   speed, so it adds nothing to `AgentStepOutput::impact_hitpoints`. Every other contact resolves
///   as before. An empty span (the default) gives exactly the result without patches.
AgentStep step(PlayerState const& prev, AgentInput const& input, TickPoint now, GameMap const& map,
               MovementConstraint const& constraint, std::span<StructurePrimitive const> solids,
               std::uint8_t live_owned_placed_count = 0,
               std::span<RubberPatch const> rubber_patches = {});

// src/unbound/physics/action_gate.hpp (changed): forwards `rubber_patches` to `step`.
[[nodiscard]] AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                                     std::vector<AgentAction> actions, TickPoint now,
                                     GameMap const& map, MovementConstraint const& constraint,
                                     std::span<StructurePrimitive const> solids,
                                     std::uint8_t live_owned_placed_count,
                                     std::span<RubberPatch const> rubber_patches = {});

// src/unbound/physics/projectile.hpp (changed, the solids overload)
/// \detail `rubber_patches`: a round whose contact rule bounces this tick, on a face contact for
///   which `touchesRubberPatch(rubber_patches, now, centre, centre, body radius, n)` holds and
///   `rubberBounce(velocity, n)` has a value, takes that reflection instead of its restitution
///   response, and a landing round (`k_landing`) does not land on that contact. Rounds that do not
///   bounce and shockwave parts are unaffected. An empty span (the default) gives exactly the
///   result without patches.
ProjectileState stepProjectile(ProjectileState const& prev, GameMap const& map, TickPoint now,
                               MovementConstraint const& constraint,
                               std::span<StructurePrimitive const> solids,
                               std::span<RubberPatch const> rubber_patches = {});

// src/unbound/client/remote_projectile_reconstructor.hpp (changed)
/// \detail ... `rubber_patches` is the client's current world's (`GameClient::state()`), forwarded
///   to every `stepProjectile` catch-up call.
void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
          std::vector<DeployableState> const& deployables, std::vector<PlayerState> const& agents,
          std::span<RubberPatch const> rubber_patches = {});

// unbound/game/loadout_stats.hpp (doc of grenadePayloadDescription, added case)
/// \detail The rubber line is exactly "Rubber: no damage or push; for <T> s every surface within
///   its splash that faces the burst returns a bounce at full speed and deals no landing damage."
///   with <T> = `k_rubber_patch_lifetime_ns` in seconds formatted like `formatSecondsTrimmed`.

// src/unbound/sync/serialization.hpp (doc of serializeWorldState, added)
/// After the flags, every snapshot (no section bit) carries `u32` rubber patch count and per patch
/// its `center` (encoded like every other point), `source_weapon` (u8) and `spawn_tick` (encoded
/// like every other tick). The decoder throws `std::runtime_error` for a `source_weapon` whose
/// payload is not `k_rubber` or that has no `weapon::Explosion`.
```

`stepWorld`'s Doxygen gains one line: every rubber explosion leaves a `RubberPatch`, expired patches are dropped at the tick start, and the list goes to every agent and round step.

## Acceptance criteria

1. `armThrowPayloads()` is explosive, impulse, shock, rubber. Every chassis has a rubber row (the existing all-pairs `static_assert` holds).
   - Each rubber row's `Fuse`, cooldown, launch speed, lifetime, body and behavior equal its chassis' explosive row.
   - Each has an `Explosion` with no push and no explosive damage.
2. The loadout screen, the browser tab and the config offer Rubber for every chassis. `loadout_N_grenade_payload = rubber` loads the rubber row of the chosen chassis.
3. Every rubber burst produces exactly one `Explosion`, one `ExplosionEvent`, one patch at the burst point with `spawn_tick` = the burst tick, and no damage or push on anyone. This covers impact, bouncy and sticky triggers, a mine's detonation, a mine in a chain reaction, and a burst in mid-air.
4. For every suit (light, medium, heavy), an agent falling straight onto a floor inside an active patch, fast enough that the same fall outside it costs armor:
   - leaves the contact tick moving up at no less than its impact speed minus two ticks of gravity;
   - loses no armor and produces no `DamageSource::k_environment` event.
   Outside, the same fall loses armor and rebounds slower.
5. For every suit:
   - oblique onto a patch: tangential speed kept, normal speed reflected;
   - flying into a wall inside a corner burst's patch: horizontal speed reflected;
   - standing or walking for 200 ticks on a patch: never leaves the floor.
6. A burst above a slab leaves its underside unaffected. A burst on one side of a thin structure wall leaves the far side unaffected.
7. A bouncy round inside its bounce window falling onto a patch rebounds with no less than its impact speed minus two ticks of gravity; outside, slower. An impact round on a patch still bursts on contact. A sticky round still sticks.
8. A patch affects contacts from the tick after its burst. It is gone at the first tick 5 s after it; contacts there resolve normally.
9. Patches ride lean and full snapshots. A joined client falling onto a host's patch reconciles without a correction. Remote bouncing rounds on a joined client bounce on patches like the server's.
10. `stepWorld` stays deterministic: the replay test passes with rubber throws and bounces.

## Test contract

- Tables:
  - the relations in acceptance 1;
  - "every arm throwable with payload `k_rubber` has an `Explosion` whose push and explosive damage are 0";
  - `armThrowFromNames(chassis name, "rubber")` gives that chassis' rubber row for every chassis;
  - `grenadePayloadDescription(k_rubber)` equals the documented string built from the constant (never a literal "5").
  - Adjust existing tests that assume every explosion pushes or damages to the payload relation.
- `rubberPatchActive`: `now` = spawn (false), spawn + 1 tick (true), spawn + lifetime − 1 tick (true), spawn + lifetime (false), before spawn (false). `rubberPatchRadius` equals the source row's radius.
- `touchesRubberPatch`:
  - empty span: false; inactive patch: false;
  - point body on a floor with the centre above it, contact distance R − 1 mm: true; R + 1 mm: false;
  - floor below a centre placed under the floor (face looks away): false;
  - corner: centre 0.5 m from a wall and 0.5 m above the floor; wall and floor contacts within R both true;
  - capsule axis beside a wall patch where the closest axis point is mid-segment: true;
  - two patches, one matching: true.
- `rubberBounce`:
  - above the minimum: speed kept (relative error < 1e-9), tangential kept, normal flipped;
  - below the minimum: nullopt; moving away or along: nullopt; exactly the minimum: a value.
- `step()` (set velocities directly): acceptance 4 and 5 for each suit. Choose the "costs armor outside" setup by the relation `impact_hitpoints > 0` outside, not a literal speed. With an empty span every existing test holds.
- `stepProjectile`: acceptance 7. A flag round falling fast onto a patch stays `k_free` with upward velocity; falling slower than the minimum, it lands.
- `stepWorld` smoke (from the app's entry, `stepWorld` with inputs):
  - the ego throws an impact rubber grenade at the floor; when its round despawns, acceptance 3 holds and a second agent dropped onto the spot next tick bounces;
  - the same with a placed rubber ground mine detonated by an agent;
  - a rubber hover mine settled in mid-air far from every surface bursts and leaves a patch that changes no contact;
  - the patch has left `rubber_patches` at `spawn_tick + lifetime`.
- Late rounds: a late-applied bouncy round crossing an active patch bounces like an in-time one.
- Serialization:
  - 0, 1 and 3 patches round-trip through `k_agents_only`, `k_agents_only | k_deployables` and `k_full`, and through `byte_delta`;
  - a patch byte naming a non-rubber weapon throws;
  - a rubber mine deployable round-trips.
- Config server: `"payloads"` tokens are explosive, impulse, shock, rubber. `"grenade_blasts"` has a rubber entry for every chassis.
- Client and net: a `net_session_test` scenario where the joiner falls onto a host patch; its reconciled state equals the server's at the snapshot tick. `RemoteProjectileReconstructor::step` with patches matches `stepProjectile` with those patches tick by tick.
- Replay: extend the determinism scenario of `replay_test` with a rubber throw and a bounce.
- Do not test: the values of the radius, lifetime or min bounce speed (use the rows and constants), colours, enum ordinals, exact speeds beyond the stated relations, the snapshot version's value.

## Playtest steps

- P-CFG: loadout screen (1280x720 and 1920x1080) and browser tab: Rubber is listed for every chassis. The arm card shows the rubber line.
- P-WPN, rolling_hills, light suit, Impact + Rubber:
  - Throw at your feet: a pink flash, no push, no damage. Jet up about 30 m and fall onto the spot within 5 s. Correct: you bounce back to about the drop height, armor unchanged.
  - 4 m beside the spot: normal landing with armor loss.
  - Walking over the spot: no hopping.
  - Wrong: small bounce, armor loss on the spot, hopping. Over: higher than the drop.
- Same with the heavy suit.
- P-WPN, a room corner or a building's inside corner: Sticky + Rubber into the corner at floor height. Run into either wall at speed: you are thrown back. Fall onto the floor there: you bounce.
- P-WPN, Mine + Rubber: hover it 1 m above the ground, trigger it, fall onto the ground below: you bounce.
- P-WPN, bouncy explosive grenade onto a fresh spot: it keeps bouncing as high as it fell until its own trigger.
- P-NET, `--host` plus `--connect`: the joiner falls onto the host's patch: smooth bounce. Wrong: rubber-banding.

The patch itself is not drawn until `PLAN-rubber-patch-render.md`; the pink flash marks the burst.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Tables:
   - `k_rubber` and its payload row; the five rows with `Fuse` and `Explosion` rows; `payloadExplodes`;
   - `unbound/game/rubber_patch.hpp` with target; `grenadePayloadDescription` case;
   - `game_config_fields.cpp` choice; `config_server.cpp` payload list from `armThrowPayloads()`;
   - `k_snapshot_format_version` + 1 (counts changed);
   - fix switches that no longer compile; table, readout and config-server tests.
   - Rubber grenades now burst with a pink zero-push explosion and no patch.
2. `unbound/state/rubber_patch.hpp` with target, and `WorldState::rubber_patches` (unread).
3. `unbound/kinematics/rubber_patch.hpp` with target, and tests.
4. `src/unbound/physics/rubber_patch.{hpp,cpp}` in the kernel library, and tests.
5. The defaulted span parameter on `step`, `stepAuthored`, `stepProjectile` and `catchUpLateRound`; the hooks in `resolve_wall` / `resolve_impact` and `bounced` / `note_into_face`; step and projectile tests.
6. `stepWorld`: prune, forward, spawn in both explosion branches; smoke tests; replay test extension.
7. Serialization of the list and its tests. The version increment from step 1 covers it, because the plan merges as one branch.
8. `RemoteProjectileReconstructor::step` parameter, the `app/session.cpp` call with `client->state().rubber_patches`, client and net tests.
9. Merge gate: `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`. Code comments name no plan.

Parallel: none with `PLAN-rubber-patch-render.md` (it reads `RubberPatch`). Touches `physics_world.cpp`, `projectile.cpp`, `world_step.cpp`, `serialization.cpp`, `weapons.hpp`: no plan touching those may run at the same time.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold: pure `stepWorld`; fixed-point patch state (mm centre, weapon id, tick); only `TickPoint` differences.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
