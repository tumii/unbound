# PLAN-rail-beam-visibility: a remote railgun shot always leaves its beam; 1.3 s full, 0.2 s fade

Status: ready
High pair: no
Sequence: 1 of 12 from `polishing-and-overcharge.md` (after the `misc-loadouts-weapons.md` series, i.e. PLAN-loadout-screen-v2, has merged; line numbers below are from `d06d3c0` and may have drifted). No parallel runs.
Backlog source: docs/backlog/polishing-and-overcharge.md ("rail trail not visible on connected machine (should be highly visible and trail shall remain for the fully visible for 1.3s, then fade over the next 200ms)")
Concept sources: csvs/unbound - weapons - public summary.csv row "shock rifle (energy-based, large range, highly visible trail ...)" (the only "highly visible trail" wording in the CSVs; the railgun's beam follows it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On a joined client another player's railgun shot shows no beam at all. The beam is the railgun's whole readability (who shot from where), so a remote shot must always draw it, and it must stay fully bright for 1.3 s and then fade out over 0.2 s, on every machine.

## Scope

- In: `RemoteProjectileReconstructor` keeps a finished beam-kind round in its output for a short linger so the renderer always sights it; the beam alpha curve becomes hold-then-fade (1.3 s + 0.2 s) in `render/visuals.hpp`; both backends read that one curve.
- Out: beam width/colour changes, the ego-beam near-camera clip (ISSUES "Arm-alternatives leftovers" a2/a3), agent hits ending the remote beam early (the reconstructor does not collide with agents; the beam runs to terrain/structure/lifetime — accepted), any wire change.

## Current state

- Root cause (read, not guessed): `client/remote_projectile_reconstructor.cpp` `step()` runs the whole catch-up loop inside `std::erase_if` and drops a round the moment it despawns or `isProjectileExpired`. A `k_rail_slug` lives 100 ms (`physics/projectile_properties.hpp`, 10 ticks at 5000 m/s); the fire event arrives RTT late, so the slug is born and erased inside one `step()` call and never appears in `projectiles()`. `ingest()` also erases on `k_despawn`/`k_explosion`, which for a slug usually arrives in the same batch as its `k_fire`.
- The 3D backend only creates a `BeamCache` for a round it sees in `FrameScene::projectiles` (`render/renderer3d_impl.cpp` `updateTrails` -> `updateBeamTrail`), and `drawProjectiles` draws a live beam round's cache, `drawProjectiles`' tail loop (L~1300) draws caches of rounds no longer live. The cache is retained `k_trail_history_retention_ns` (1.5 s).
- `render/visuals.hpp`: `isBeamTrailProjectile`, `trailWindowNsForProjectile(k_rail_slug) = 1.5 s`, `beamTrailAlpha(kind, age_ns)` = linear from `trailHeadAlphaForProjectile` (1.0) to 0 over the window, `beamSegment`. The 2D backend (`render/renderer.cpp` `drawTrailTube`) takes the head alpha and window per entry and fades linearly.
- Host and local play see the slug directly in `WorldState::projectiles`; they are not broken but share the alpha curve.
- `app/session.cpp` L2455-2468 copies `remote_reconstructor.projectiles()` into the render world every client tick; `SessionView` is latest-only, so a one-tick sighting can be missed by a slow frame — hence a linger, not a single tick.

## Design

Modules: `client` (reconstructor), `render:visuals` (alpha curve + constants), `render:backend_2d`/`backend_3d` (read the curve). New include `client -> render`? No: the linger constant lives in the reconstructor header; the beam test is `isProjectileExpired`-independent and uses a new pure predicate in `physics/projectile_properties.hpp` (`:types`), so `client` gains no edge.

- `physics/projectile_properties.hpp`: `isBeamProjectile(ProjectileKind)` (true only for `k_rail_slug`). `render/visuals.hpp`'s `isBeamTrailProjectile` becomes a forwarding call to it (one source).
- Reconstructor: `Tracked` gains `std::optional<TickPoint> finished_at`. In `step()`, a beam-kind round that despawns or expires during catch-up is NOT erased: its state is frozen as stepped (position = last stepped position, `should_despawn = false` in the output copy), `finished_at = ` the tick it ended. It is erased once `now_tick - finished_at >= k_remote_beam_linger` (200 ms, engineering: > 3 frames at 20 fps). In `ingest()`, `k_despawn`/`k_explosion` for a tracked beam-kind round does not erase; it sets a `despawn_requested` flag, and `step()` finishes that round's catch-up to its own end first (the slug's own collision/lifetime decides the end point), then marks it finished. Non-beam kinds behave exactly as today.
- Alpha: `k_beam_hold_ns = 1'300'000'000`, `k_beam_fade_ns = 200'000'000` in `render/visuals.hpp` (draft numbers). `trailWindowNsForProjectile(k_rail_slug)` returns `k_beam_hold_ns + k_beam_fade_ns` (still 1.5 s, so `k_trail_history_retention_ns` stays valid). `beamTrailAlpha` becomes hold-then-linear-fade. 2D: `drawTrailTube`'s alpha for an entry whose kind is a beam kind calls `beamTrailAlpha(kind, age)` instead of its linear ramp.
- Threads: reconstructor runs on the client session thread only; no new sharing.
- No config, key, wire or map change.

### Public API sketch

```cpp
// physics/projectile_properties.hpp
/// \brief Whether `kind` is drawn and reconstructed as a beam (one straight muzzle-to-end
///   segment): true only for `k_rail_slug`.
[[nodiscard]] constexpr bool isBeamProjectile(ProjectileKind kind);

// render/visuals.hpp
/// \brief A beam trail's alpha `age_ns` after the shot: `trailHeadAlphaForProjectile(kind)` for
///   `age_ns <= k_beam_hold_ns` (negative ages included), then linearly down to 0 at
///   `k_beam_hold_ns + k_beam_fade_ns`, exactly 0 at or beyond that, and 0 for every `kind` with
///   `!isBeamProjectile(kind)`.
[[nodiscard]] constexpr float beamTrailAlpha(ProjectileKind kind, std::int64_t age_ns);

// client/remote_projectile_reconstructor.hpp
/// \brief How long a finished beam-kind round stays in `projectiles()` at its final state.
inline constexpr NanosecondI64 k_remote_beam_linger = 200'000'000 * ns;

/// \brief (changed) Advances tracked rounds to `now_tick`. A round that hits a solid or outlives
///   its lifetime is removed, EXCEPT a beam kind (`isBeamProjectile`): it stays in
///   `projectiles()` frozen at its last stepped state (`should_despawn == false`, `position` its
///   end point, `velocity` its fired velocity, `spawn_timestamp` the fire tick) until `now_tick`
///   is `k_remote_beam_linger` past the tick it ended, then it is removed.
/// \detail A `k_despawn`/`k_explosion` event ingested for a tracked beam-kind round never removes
///   it directly; the round is stepped to its own end on the next `step()` and then lingers as
///   above. For every other kind the event removes the round immediately (unchanged).
void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
          std::vector<DeployableState> const& deployables);
```

## Acceptance criteria

- A `k_fire` for a remote `k_rail_slug` ingested 300 ms (30 ticks) late, followed by one `step(now)`, yields exactly one projectile in `projectiles()` with that id, `position != ` the fire position, and it is gone after `step(now + 200 ms)`.
- The same with `k_fire` and `k_despawn` in one `ingest()` batch.
- A non-beam kind ingested past its lifetime still never appears (unchanged).
- `beamTrailAlpha(k_rail_slug, t)` is 1.0 on [0, 1.3 s], strictly between 0 and 1 inside (1.3 s, 1.5 s), 0 from 1.5 s.
- `isBeamTrailProjectile` has no second definition of the kind list.
- `bazel test //...` green; `scripts/dependency-graph.sh --check` green.

## Test contract

- `isBeamProjectile`: every `ProjectileKind`; only `k_rail_slug` true.
- `beamTrailAlpha`: classes age < 0, 0, inside hold, exactly hold end, mid-fade (monotone decreasing: two samples), exactly window end, beyond; a non-beam kind at age 0 -> 0. Compare against `k_beam_hold_ns`/`k_beam_fade_ns` symbolically, never the literals.
- Reconstructor (`remote_projectile_reconstructor_test`, flat map from `testing/net_test_util.hpp`): late fire (older than lifetime) -> present once, removed after linger; fire+despawn same batch -> present; on-time fire -> present while flying, then lingers, then gone; own-owner fire -> never tracked; non-beam late fire -> absent; `reset()` clears a lingering round. Boundary: `now - finished == k_remote_beam_linger` -> removed.
- Smoke: `net_session_test`-style — server + client over `LoopbackLink` with 150 ms latency, remote agent fires the railgun; within the next 25 client ticks the client-side reconstructor output contained a `k_rail_slug` at least once.
- Do not test: the exact end position of the beam, the 200 ms linger literal, renderer internals (`BeamCache`).

## Playtest steps

1. `./play --host` on machine A, `./play --connect <A>` on B, both with `arm = weapon / railgun`. B watches A fire across open ground: a bright cyan beam from A's muzzle, solid for a bit over a second, then gone within a blink. Wrong: nothing (today), or a beam that starts fading at once. Over-corrected: beams stacking into a permanent lattice when A fires at the 1.5 s cadence (at most one full + one fading beam per shooter is correct).
2. Same from A's seat watching B, and B watching its own shot (predicted path): identical look.
3. 2D view (`F1` toggle per KEYS.md): the beam holds, then fades.

## Sequencing

1. `isBeamProjectile` + forward `isBeamTrailProjectile`; test. Green.
2. `k_beam_hold_ns`/`k_beam_fade_ns`, `beamTrailAlpha`, window; adjust `visuals` tests. Green.
3. 2D `drawTrailTube` reads `beamTrailAlpha` for beam kinds.
4. Reconstructor linger + deferred despawn; tests; smoke test.
Not parallel with anything (series is serial).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (1.3 s / 0.2 s draft; 200 ms linger engineering, stated).
- [x] No new dependency edge; `client` already depends on `physics`.
- [x] Simulation invariants untouched (no `stepWorld` change).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
- Not checked: whether the 2D backend's beam draw currently also misses late remote slugs for a second reason (it builds trails from `FrameScene::projectiles` as well, so the linger should cover it; confirm in playtest step 3).
