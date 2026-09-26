# PLAN-tracer-visibility: every shot is drawn, bullet trails read at range, the boss keeps the shotgun for behind

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - armors - public summary.csv row "style ... all main thrusters leave a visible trail" (visible trails as a house style); csvs/unbound - weapons - public summary.csv row "shock rifle (energy-based, large range, highly visible trail ...)"; ISSUES "Investigate shotgun tracer visibility in the 2D view" (closed 2026-09-22, recurred in 3D).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog lines, quoted:

> * boss shotgun does still not draw pellets (at least not if within somewhat close distance) -> it is fired (even forwards, where it should not), but cannot be seen (starting point is the issue -> I guess the shot is fired and not drawn since the bullets already all have stopped existing at render time => maybe solvable with longer trail existance and check that all events where actually drawn that should?)
> * bullet trails shall be thicker/more visible, right now they are very thin (inconsistent thin in 2d)

## Precondition: runs after PLAN-client-actions

Client-actions changes `app/session.cpp`, `app/tutorial_boss.hpp` (`desired_slot` → `select_slot`) and adds `SessionView::agent_debug`. **Step 0:** on that `main`, re-read `app/session_view.hpp`, the `setWorld` call sites in `app/session.cpp`, `app/frame_scene.hpp`, `render/renderer_api.hpp`, both renderers' `updateTrails`/`seedTrail`, `render/visuals.hpp` "Trails" and `app/tutorial_boss.hpp`, and map names. Record any mapping in the first commit message.

## Goal

A pellet that spawns and hits within one sim tick lives in exactly one world and can fall between two rendered frames, so no trail is ever seeded for it. At close range most shotgun pellets do this. The render side will now learn of every round that existed, including those it never sampled, and draw each one from its muzzle to where it ended. Bullet trails also get a screen-space minimum width in both backends, so they read at range and look the same in 2D and 3D. Finally, the tutorial boss keeps its shotgun for targets behind it, as the developer intended.

## Scope

- In:
  1. `RoundLedger` (app): observes every stepped world and reports the rounds that ended, each with the muzzle it left from and where it ended, for the last `k_trail_history_retention_ns`.
  2. `SessionView::ended_rounds` and `FrameScene::ended_rounds`, published by every thread main.
  3. Both renderers seed or complete a trail from each ended round (`mergeEndedRound`), so every round that existed is drawn, beam kinds included.
  4. A shared minimum on-screen trail width `k_projectile_trail_min_px` for every non-beam projectile trail and head in both backends, and a larger bullet draw radius.
  5. The boss's in-front volley drops the shotgun.
- Out: sound; the rail beam's look; the ego jet trail; the art critic's older tracer findings (ISSUES "Chaingun-tracer leftovers"); the simulated-ping path's missing event channel.

## Current state

- `render/renderer3d_impl.cpp` `updateTrails(FrameScene)` (~573): for each projectile of the snapshot, when its trail is empty `seedTrail` back-extrapolates from `prev_position` along the velocity, then pushes the current position. Beams go through `updateBeamTrail`. `render/renderer2d_impl.cpp` ~291 does the same. Rounds never present in a rendered snapshot get nothing.
- `stepWorld` spawns and steps a new round in the same tick (`world_step.cpp`: the spawn loop, then the step loop), so the first world containing a round has `prev_position` == its muzzle. A round flagged `should_despawn` stays in that tick's world at its impact position and is dropped from the next.
- `app/session_view.hpp`: `SessionView`, `SessionViewBuilder::setWorld/publish`. `app/session.cpp` thread mains call `setWorld` once per loop iteration (local ~1257, host ~1624, client ~2492). The client's prediction may step more than one tick per iteration.
- `render/visuals.hpp`: `k_trail_history_retention_ns` (1.5 s), `trailWindowNsForProjectile`, `k_chaingun_round_draw_radius_mm = 8 mm`, `projectileHeadRenderRadiusMm`, `isBeamTrailProjectile`, the grapple's screen-space width pattern (`k_grapple_line_target_px`, `k_grapple_line_min_radius_mm`). `render/renderer.hpp` `sliceProjectileDrawRadiusMm(radius_mm, px_per_mm)` floors 2D heads at `k_min_slice_projectile_radius_px` (1.5 px).
- `app/tutorial_boss.hpp`: `k_boss_volley_slots = {4, 3, 2, 1}` (mortar, disc M, grenade S, shotgun); the behind-target branch alternates grenade throw and shotgun (`k_boss_sidearm_slot`).

## Design

### Ledger (app, pure)

`app/round_ledger.{hpp,cpp}`, a new `cc_library` in `//src/unbound/app` (deps: `physics:types`, `render:api` for `EndedRound`, `//unbound/common:weapon`). `EndedRound` is a data leaf `render/ended_round.hpp` in `render:api` (app → render:api is already allowed). Every thread main calls `session_view.observeRounds(world, now)` after **every** world it steps (local, host and client prediction, including catch-up ticks). `setWorld` does not observe. `publish` copies the ledger's current list into `SessionView::ended_rounds`. `main.cpp` copies `view.ended_rounds` into `FrameScene::ended_rounds`.

The ledger tracks each non-flag round id it has seen: its muzzle (the `prev_position` of the first observed state), `spawn_timestamp`, weapon, and its latest position and tick. When an observed world lacks a tracked id, that round ended at its latest position and tick: it moves to the ended list. Ended rounds older than `k_trail_history_retention_ns` (measured from their end tick to the latest observed tick) are dropped. A round whose first observation is not its spawn tick (a remote round reconstructed late) keeps the `prev_position` of its first observation as its muzzle.

### Renderers

Each backend, per frame, after sampling `s.projectiles`, calls `mergeEndedRound(m_projectile_trails[r.id], r)` for every `r` in `s.ended_rounds` whose end tick is newer than the trail's newest entry or whose trail is empty. Beam kinds instead create their beam trail from `r.muzzle` to `r.end_position` when none exists for that id. `mergeEndedRound` is pure and lives in `render/visuals.hpp` (or a new `render/trail_merge.hpp` in the target that owns `TrailEntry`):
- empty trail → `[{r.spawn_tick − 1 tick, muzzle}, {r.end_tick, end_position}]`;
- non-empty trail whose newest timestamp is older than `r.end_tick` → append `{r.end_tick, end_position}`;
- otherwise unchanged.
Trails then fade over their kind's window as today.

### Width

- `k_projectile_trail_min_px = 3.0` (full on-screen width), `render/visuals.hpp`. Engineering value: the grapple line is 2.5 px, and a bullet should read a little bolder than a rope.
- `k_chaingun_round_draw_radius_mm` 8 → 12 mm (developer "thicker"; the art critic judges).
- 3D: every non-beam trail sample, streak piece and head uses `projectileTrailRadiusMm(kind, camera_distance_mm, viewport_px_per_radian)` = `max(projectileHeadRenderRadiusMm(kind), (k_projectile_trail_min_px / 2) × camera_distance_mm / viewport_px_per_radian)`. The px-per-radian value is what the grapple line already computes (`grapple_line_viewport_px_per_radian`).
- 2D: `k_min_slice_projectile_radius_px` becomes `k_projectile_trail_min_px / 2`, and the 2D trail tube (not only the head) draws with `sliceProjectileDrawRadiusMm`.

### Boss

`k_boss_volley_slots = {4, 3, 2}` (mortar, disc M, grenade S); its `\brief` and `tutorialBossInput`'s `\detail` say "three actions" and "the shotgun only at a target behind". The behind branch is unchanged. Any `k_boss_volley_slots.size()` use keeps working.

### Public API sketch

```cpp
// render/ended_round.hpp (render:api, data leaf)
/// \brief A round that existed in the simulation and is gone, as the render side needs it to
///   draw its whole path: where it left, where it ended, and when.
struct EndedRound {
    std::uint64_t id = 0;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    Vec3Point<ExactLength> muzzle;         ///< prev_position of its first observed state
    TickPoint spawn_tick = tickFromNanos(0);  ///< its spawn_timestamp
    Vec3Point<ExactLength> end_position;   ///< position of its last observed state
    TickPoint end_tick = tickFromNanos(0);    ///< the world tick of its last observed state
};

// app/round_ledger.hpp
/// \brief Remembers every round seen across consecutive stepped worlds and lists those that
///   ended within the trail retention window. Not thread-safe; one per producing thread.
class RoundLedger {
public:
    /// \brief Records `world`'s projectiles (flag rounds excluded) and moves every tracked id
    ///   absent from `world` to the ended list with its last observed position and tick; drops
    ///   ended rounds whose `end_tick` is at least `k_trail_history_retention_ns` older than
    ///   `world.tick`.
    /// \pre `world.tick` is not earlier than the previous call's (a reset world restarts with
    ///   `reset()`).
    /// \detail A tracked id's muzzle is the `prev_position` of the first state observed for it,
    ///   its `spawn_tick` that state's `spawn_timestamp`. A round present and `should_despawn`
    ///   in one world ends on the next observation that lacks it, at that despawn position. An
    ///   id that reappears after ending is tracked afresh.
    void observe(WorldState const& world);
    /// \brief Forgets everything (map change, world reset, reconnect).
    void reset();
    /// \brief The ended rounds, oldest end first.
    [[nodiscard]] std::vector<EndedRound> const& ended() const;
};

// app/session_view.hpp
struct SessionView { /* ... */
    std::shared_ptr<std::vector<EndedRound> const> ended_rounds =
        std::make_shared<std::vector<EndedRound> const>();
};
/// \brief Feeds `world` to the builder's RoundLedger; call after every stepped world, not only
///   the published one. `publish` copies the ledger's `ended()` into `ended_rounds`.
void SessionViewBuilder::observeRounds(WorldState const& world);
/// \brief `RoundLedger::reset` on the builder's ledger.
void SessionViewBuilder::resetRounds();

// render/visuals.hpp (or the header that owns TrailEntry)
/// \brief Minimum on-screen full width, in pixels, of every non-beam projectile's head and trail
///   in both backends.
inline constexpr double k_projectile_trail_min_px = 3.0;
/// \brief The 3D draw radius of a `kind` head/trail sample `camera_distance_mm` from the camera:
///   `max(projectileHeadRenderRadiusMm(kind), (k_projectile_trail_min_px / 2) *
///   camera_distance_mm / viewport_px_per_radian)`.
/// \pre `camera_distance_mm >= 0`; `viewport_px_per_radian > 0`.
[[nodiscard]] MilliMeterF64 projectileTrailRadiusMm(weapon::ProjectileType kind,
                                                    double camera_distance_mm,
                                                    double viewport_px_per_radian);
/// \brief Completes `trail` (head-last, timestamps ascending) with `round`: an empty trail
///   becomes `{spawn_tick - one physics tick: muzzle}, {end_tick: end_position}`; a trail whose
///   newest entry is older than `end_tick` gains `{end_tick: end_position}`; otherwise unchanged.
///   Entries carry `round.weapon`. Pure.
void mergeEndedRound(std::deque<TrailEntry>& trail, EndedRound const& round);
```

## Acceptance criteria

1. Every round that exists in any stepped world is drawn in both backends for its kind's trail window, including a round that spawned and despawned within one tick (the close-range shotgun).
2. `RoundLedger`, `mergeEndedRound` and `projectileTrailRadiusMm` behave per their Doxygen.
3. Every thread main (local, host, client prediction including catch-up) calls `observeRounds` after each stepped world, and `resetRounds` on a world reset or map change (reviewer checks the diff).
4. A non-beam trail is never drawn narrower than `k_projectile_trail_min_px` on screen in either backend, at 720p and at 1080p.
5. The boss fires mortar, disc M and grenade S at a target in front and never the shotgun; behind it alternates grenade and shotgun as before.
6. `bazel test //...` green after each step; `scripts/dependency-graph.sh --check` unchanged (the new app target's edges are already allowed).

## Test contract

Names the tester may use: `k_trail_history_retention_ns`, `k_projectile_trail_min_px`, `projectileHeadRenderRadiusMm`, `k_physics_tick`, `k_boss_volley_slots`, `k_boss_sidearm_slot`.

- `RoundLedger::observe`: world A with rounds r1, r2, then world B with r2 only → `ended()` holds r1 with `muzzle == r1.prev_position` (as first observed), `end_position == r1.position` (in A), `end_tick == A.tick`; r2 is not listed. A round first observed with `should_despawn` in A and absent in B → ended at its A position. A flag round never appears. An ended round is dropped once a world `k_trail_history_retention_ns` later is observed, and kept one tick before that. `reset()` empties everything. The same id reappearing later is tracked afresh (its muzzle is the new first observation).
- Smoke (through `stepWorld` + ledger): an agent fires a shotgun at another agent standing right in front of the muzzle; observe every world. Every pellet id from the tick's `FireEvent`s appears in `ended()` within two observations, with `muzzle` equal to that `FireEvent`'s position.
- `mergeEndedRound`: empty trail → two entries with the documented timestamps and positions; a trail whose newest entry is older than `end_tick` → one appended entry; a trail already at `end_tick` → unchanged.
- `projectileTrailRadiusMm`: at distance 0 it equals the head radius; it is non-decreasing in distance; at large distance it equals `(k_projectile_trail_min_px / 2) × distance / px_per_radian`; for a kind whose head radius exceeds the floor at the given distance it equals the head radius.
- Tutorial boss: with the target in front, over one volley the selected slots are exactly `k_boss_volley_slots` and never `k_boss_sidearm_slot` when that is not in the list; with the target behind, the shotgun is still fired (the existing behind-volley test stays green).
- Do not test: pixel output, the 12 mm radius, the 3 px value (use the constant), alpha curves.

## Playtest steps

1. Tutorial boss phase: stand right behind the boss (within 3 m). Correct: every shotgun volley draws its pellets as short streaks from the barrel to you. Wrong: you take damage with nothing drawn.
2. Stand in front: the boss fires mortar, disc and grenade only.
3. 3D, `rolling_hills`: chaingun at a target 50 m away. Correct: a thin but clearly visible line all the way. Wrong: the trail vanishes after ~20 m. Over-corrected: fat ropes that hide the target.
4. Same in the 2D slice view: bullet trails are as wide as in 3D at comparable zoom and do not flicker between 1 and 2 pixels.
5. 720p and 1080p both.

## Sequencing

1. `EndedRound` leaf and `RoundLedger` with tests (no callers). Builds alone.
2. `SessionView::ended_rounds`, `observeRounds`/`resetRounds`, the thread-main calls, and `FrameScene` plumbing (no renderer use yet).
3. `mergeEndedRound` and both renderers consuming `ended_rounds` (beam kinds included).
4. `k_projectile_trail_min_px`, `projectileTrailRadiusMm`, the 12 mm bullet radius, and both backends' width floor.
5. Boss volley.

Runs after PLAN-client-actions. Parallel-safe with the sim plans (projectile pair, flag, dash) and with the loadout and view-policy plans. Not parallel with PLAN-projectile-map-edge step 3 or PLAN-hud-findings (both touch the renderers or `hud.cpp`/`visuals.hpp`).

## Open questions

None. Developer 2026-09-26: the shotgun only behind.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
