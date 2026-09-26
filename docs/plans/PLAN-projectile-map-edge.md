# PLAN-projectile-map-edge: rounds fly past the map edge and fade out

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - numbers - weapons.csv row "impact,explode on impact" (an edge is not a surface to impact); developer 2026-09-26 (this plan).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog line, quoted:

> * map edge detonates projectiles => shall move on for a short while, no need to render explosion etc. just let them fade out

## Precondition: runs after PLAN-client-actions and PLAN-projectile-pair-contacts

Both touch `projectile.cpp`, `world_step.cpp` and `sync/serialization.*`. **Step 0:** on that `main`, re-read `physics/projectile.hpp`, `sync/serialization.hpp` (`k_snapshot_format_version` and the projectile layout) and both renderers' projectile draw, and map names. Record any mapping in the first commit message. This plan may run before or after PLAN-flag-hit-volume-and-mass, but not in parallel with it.

## Goal

The map edge is an invisible wall for players, but a shot that reaches it should not explode against thin air. Every round except the flag flies on past the edge for one second without touching anything, then vanishes silently: no blast, no damage, fading out on screen. The flag keeps the wall, since it must stay retrievable.

## Scope

- In:
  1. `ProjectileState::left_map_at`: set on the tick a round's centre leaves the map rectangle, and carried on the wire.
  2. `stepProjectile`: the map edge is no longer a contact for non-`k_landing` rounds. A round whose tick segment leaves the map without an earlier contact gets its full, unclamped motion and the stamp. A stamped round flies under gravity and drag only: no contact, no bounce, no stick, no settle, no countdown, no fuse.
  3. `isProjectileExpired`: a stamped round expires `k_out_of_map_fade` after its stamp. The existing expiry path is silent (no blast, no event).
  4. `resolveProjectileCollisions`: stamped rounds take part in no agent, proximity, pair or (after PLAN-flag-hit-volume-and-mass) planted-flag pass.
  5. Both renderers fade a stamped round's head and trail by `outOfMapFade`.
- Out: play-bounds changes (deployables keep their bounds pass); the flag (keeps the wall and `advanceFlags`' clamp); any change to lifetime expiry of in-map rounds; sound.

## Current state

- `src/unbound/physics/projectile.cpp` `stepProjectile` ~lines 216–272: "Map edges are solid walls". The segment is scaled back to the first crossing of `[-w/2 + r, w/2 - r] × [-d/2 + r, d/2 - r]` (`map.width_m`, `map.depth_m`), `hit_something = true`, bounce if `rule.bounces`. A non-bouncing round therefore gets `should_despawn`, and an explosive one explodes at the edge.
- `isProjectileExpired` (projectile.hpp): false for infinite lifetimes, for non-`k_free` motion and for a running countdown; else age ≥ the weapon's lifetime. `stepWorld` drops expired rounds silently (`world_step.cpp`, the carry-forward loop: no `DespawnEvent`, no explosion).
- `ProjectileState` (projectile.hpp): no out-of-map state.
- Renderers: `render/renderer.cpp` `drawProjectiles`/`drawProjectileTrail` (2D), `render/renderer3d_impl.cpp` `updateTrails`/streaks and heads (3D). Head alpha comes from the kind; streak alpha comes from `ui::buildTracerStreak`.
- `sync/serialization.hpp`: `k_snapshot_format_version` (44 on 2026-09-26; client-actions bumps it).

## Design

### Rule

Let `R` = the map rectangle on centres: `|x| <= map.width_m * 500 mm`, `|y| <= map.depth_m * 500 mm` (edges inside). For a `k_free` round whose behavior is not `k_landing`:

- **Not stamped (`prev.left_map_at` empty):** compute the tick's unconstrained motion as today (`new_v`, `new_pos`). If `new_pos`'s centre is inside `R`, everything is as today, except the map-edge block no longer exists for this round (the centre test replaces it: a round inside `R` whose surface pokes over the edge is not a contact). If `new_pos` is outside `R`, let `t_exit` be the first crossing of `R`'s boundary along the segment. Run today's contact resolution (regions, ground and ceiling, structures, deployables) on the segment `prev_pos → prev_pos + (new_pos − prev_pos) × t_exit`:
  - Any contact there: the result is exactly today's result for that contact. The round stays inside and gets no stamp.
  - No contact: `position = new_pos`, `velocity = new_v` (unclamped), `left_map_at = now`, `should_despawn = false`.
- **Stamped:** `velocity = prev_v + (gravity if its body has it + drag) × tick`, `position = prev_pos + velocity × tick`, `prev_position = prev.position`, no contact of any kind, `motion` stays `k_free`, `armed_remaining_ns` unchanged, `should_despawn = false`, `impact_solid = -1`, `stuck_this_tick = false`, and no hard fuse. `k_landing` rounds keep today's edge wall exactly.

`isProjectileExpired(p, now)` additionally returns true when `p.left_map_at` is set and `now − *p.left_map_at >= k_out_of_map_fade`, whatever the other conditions (lifetime, countdown).

`resolveProjectileCollisions` skips every round with `left_map_at` set in every pass. Other rounds do not interact with it.

### Numbers

`k_out_of_map_fade = 1 s` (physics/projectile.hpp). Engineering choice for "move on for a short while": long enough to read the round flying on, short enough that nothing lingers.

### Wire

`ProjectileState::left_map_at` is serialized in every snapshot that carries projectiles: one presence byte, then the tick, written the way `spawn_timestamp` is. Bump `k_snapshot_format_version` by one and add one sentence to its version history. There is no back-compat reader (GUIDELINES "On-disk formats are unversioned in dev" applies to the wire the same way). Nothing else on the wire changes: remote rounds are reconstructed by clients through `stepProjectile`, so the stamp arises there too.

### Rendering

`outOfMapFade(p, now)` multiplies the head's alpha and the trail/streak alpha of that round in both backends (2D `renderer.cpp`, 3D `renderer3d_impl.cpp` and `entity_effects.cpp` if the head is drawn there). Beam trails (railgun) already have their own hold-and-fade and are left alone. The render clock passed as `now` is the snapshot tick each backend already uses for trails.

### Public API sketch

```cpp
// physics/projectile.hpp
/// \brief How long a round keeps flying after its centre left the map rectangle before it
///   expires silently (developer 2026-09-26, "move on for a short while ... let them fade out").
inline constexpr NanosecondI64 k_out_of_map_fade = std::int64_t{1'000'000'000} * ns;

struct ProjectileState {
    // ... existing fields ...
    /// The tick this round's centre left the map rectangle (`|x| <= width/2`, `|y| <= depth/2`),
    /// empty while it never has. Set once by stepProjectile, never cleared. Rides the wire.
    std::optional<TickPoint> left_map_at;
};

/// \brief Opacity factor for drawing `p` at `now`: 1 while `p.left_map_at` is empty, else
///   `1 - (now - *p.left_map_at) / k_out_of_map_fade` clamped to [0, 1]. Pure.
/// \pre `now >= *p.left_map_at` when it is set.
[[nodiscard]] double outOfMapFade(ProjectileState const& p, TickPoint now);
```

`stepProjectile` `\detail` gains (replace the map-edge sentences; the flag's are kept for `k_landing`):

```cpp
/// \detail Map edge (every behavior but `k_landing`): the edge is not a surface. A round inside
///   the map rectangle (centre `|x| <= width/2`, `|y| <= depth/2`) whose tick segment ends
///   outside it is resolved against every other contact on the part of the segment up to its
///   first crossing; with such a contact the result is the ordinary one and no stamp is set;
///   without one the round takes its full unconstrained motion, `left_map_at = now` and
///   `should_despawn` false. A round with `left_map_at` set flies under its body's gravity and
///   drag only: no contact of any kind, no bounce, stick, land or settle, `armed_remaining_ns`
///   unchanged, no hard fuse, `should_despawn` false, `impact_solid` -1, motion `k_free`.
///   `k_landing` rounds keep the map edge as a wall (see above).
```

`isProjectileExpired` `\detail` gains: "Also true when `left_map_at` is set and `now − *left_map_at >= k_out_of_map_fade`, regardless of lifetime, motion and countdown."

`resolveProjectileCollisions` `\detail` gains: "A round with `left_map_at` set takes part in no pass (agent, proximity, pair, planted flag) and no other round meets it."

`serializeWorldState`/`deserializeWorldState` `\detail`: name the new projectile field and its encoding.

## Acceptance criteria

1. For every weapon row with a projectile whose behavior is not `k_landing`: a round that reaches the map edge with no earlier contact is never `should_despawn` because of it, yields no `ExplosionEvent`, `DamageEvent` or `DespawnEvent`, and is present in the world of every tick `T` with `T − left_map_at <= k_out_of_map_fade` and absent from every later tick (`stepWorld` drops a round whose `isProjectileExpired` held at the previous tick).
2. A contact before the crossing on the same tick still wins (ground at the edge, a structure at the edge).
3. A thrown flag still stays inside the map.
4. `left_map_at` round-trips through the snapshot codec, with and without a value; the format version is bumped once.
5. Both renderers draw a stamped round with `outOfMapFade` applied to head and trail; nothing is drawn after it expires.
6. `bazel test //...` green after every step; dependency check unchanged.

## Test contract

Names the tester may use: `k_out_of_map_fade`, `outOfMapFade`, `isProjectileExpired`, `left_map_at`, the map's `width_m`/`depth_m`. Build a flat map (or the test builders' empty map) with known width/depth.

- `stepProjectile`, parameterised over every weapon with a projectile except `k_landing` (at least one each of impact, bouncy with Fuse, sticky, hover, the bullet, the beam):
  - a round 1 tick from the +x edge moving +x, above flat ground with no structures: after one step `position.x > width/2`, `left_map_at == now`, `should_despawn` false, velocity equal to the free-flight velocity (gravity and drag only);
  - the same round placed so its segment hits the ground before the crossing: today's ground result, no stamp;
  - a stamped round placed below ground height outside the map: after a step it is still `k_free`, not despawned, lower than before (gravity), no stamp change;
  - a stamped bouncy round with an expired hard fuse: `should_despawn` false;
  - a stamped sticky round with `armed_remaining_ns > 0`: countdown unchanged.
- `k_flag_throw` round moving over the edge: stays inside (today's wall), no stamp.
- `isProjectileExpired`: stamped at T → false at T + fade − 1 tick, true at T + fade, true for an otherwise infinite-lifetime weapon and for a loose round with a countdown.
- `outOfMapFade`: 1 without a stamp; 1 at the stamp; 0.5 at half the fade; 0 at and after the fade; monotone non-increasing.
- `resolveProjectileCollisions`: a stamped round overlapping an agent capsule and another round: no hit, no despawn, no velocity change on either.
- Serialization: a world with one stamped and one unstamped round round-trips equal; truncation inside the new field throws like other truncations.
- Smoke (through `stepWorld`): a disc fired from 10 m inside the edge toward it: over the following ticks there is no `ExplosionEvent` and no `DespawnEvent` for its id, and it is present on every tick whose age since its stamp is at most `k_out_of_map_fade`, and absent on every later tick.
- Do not test: the fade length's value (use the constant by name), render pixels.

## Playtest steps

1. Local, `rolling_hills`, walk to a map edge. Fire a disc, a mortar, the chaingun and a grenade over the edge. Correct: each flies on, fades within about a second, and never explodes. Wrong: a flash at the edge.
2. Fire a disc at the ground right at the edge: it still explodes on the ground.
3. Throw the flag at the edge: it stays in.
4. 2D slice view, same test along the slice: rounds leave and fade.

## Sequencing

1. `ProjectileState::left_map_at`, `k_out_of_map_fade`, `outOfMapFade`; serialization and version bump with round-trip tests. The field is never set yet, so behaviour is unchanged. Builds alone.
2. `stepProjectile` rule and `isProjectileExpired`; `resolveProjectileCollisions` skip; tests; update tests that expected edge detonation (report each).
3. Rendering fade in both backends.

Serial after PLAN-projectile-pair-contacts; not in parallel with PLAN-flag-hit-volume-and-mass. Parallel-safe with the HUD, client-session, loadout and view-policy plans. Step 3 touches the renderers, as does PLAN-tracer-visibility, so do not run those two in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
