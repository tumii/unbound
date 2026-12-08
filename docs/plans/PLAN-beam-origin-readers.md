# PLAN-beam-origin-readers: the ledger and the overview read the stored origin

Status: ready, held: start after PLAN-projectile-origin and PLAN-replay-unseen-beams have merged (the first forks the advent videos when it merges; this plan then runs on `main` like any other).
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature ...", and the developer's direction that a round's origin always comes from its fire. Second of three plans: PLAN-projectile-origin, this one, PLAN-beam-3d-stateless.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ..."; guidance/unbound - hud.csv row 15 "minimap ... only known objects are shown."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With `ProjectileSpawn::origin` stored (PLAN-projectile-origin), the two readers that still reconstruct it switch to the stored value:
- `RoundLedger` (fire events where available, else `beamFireOrigin` or a point on the path);
- the overview's live beams (`beamFireOrigin`).

Every `EndedRound::muzzle` and every minimap beam start then is the fire position, on every path (host, server, client, loopback, replay) and in slice sessions. The fire-event parameter added to the ledger goes away.
One shared builder lists the beams of a frame, so the 3D beam (PLAN-beam-3d-stateless) and the minimap draw the same segments.

## Scope

- In:
  - `RoundLedger::observe` records `spawn.origin` of the first observed state as the muzzle, for every kind, and loses its `fires` parameter. So does `SessionViewBuilder::observeRounds`; the host and the local server stop passing fires.
  - New leaf `//src/unbound/overview:beams` with `RoundBeam` and `roundBeams`.
  - `buildOverviewFrame`'s beams come from `roundBeams`, live start = `spawn.origin`.
  - Docs of `EndedRound::muzzle` and `OverviewBeam`.
  - Closes ISSUE 26-12-07-11 and ISSUE 26-12-07-13.
- Out (non-goals and follow-ups):
  - The 3D beam, `beamFireOrigin`/`beamTravel` (still used by the reconstructor) and ISSUE 26-12-07-12: PLAN-beam-3d-stateless.
  - The 2D side view needs no change: it seeds trails from `EndedRound::muzzle` (`mergeEndedRound`), which becomes the true origin here.
  - Top views, browser and codec beams: follow-up named in PLAN-beam-3d-stateless.
  - Team tint: PLAN-projectile-team-tint.

## Current state

(As of PLAN-projectile-origin merged: `ProjectileSpawn::origin` equals the round's `FireEvent` position, is carried by stepping, snapshots and replays, and equals `e.position` for reconstructed remote rounds.)

- `session/round_ledger.cpp:30–50`:
  - on first observation `muzzle = p.live.prev_position`;
  - for a beam kind, the matching `fires` entry's `position`, else `beamFireOrigin(...)` when not `should_despawn`, else `prev_position` (ISSUE 26-12-07-11 link at line 42).
  - `round_ledger.hpp` documents this in `observe`'s `\detail`; `observe(WorldState const&, std::span<FireEvent const> fires = {})`.
  - BUILD deps include `//unbound/kinematics:beam_origin` and `//unbound/state:events`.
- `session/session_view.hpp:123` `observeRounds(world, fires = {})`; callers:
  - `host_session.cpp:399` and `local_session.cpp:648` pass `.events().fires`;
  - `local_session.cpp:597`, `client_session.cpp:1147` and `session_feed.cpp` (`SpoolPublisher::publish` step 4) pass none.
- `unbound/state/ended_round.hpp`: `EndedRound::muzzle` documented as "prev_position of its first observed state". Target `//unbound/state:ended_round`.
- `overview/overview.cpp:40` `appendBeams`:
  - live beam-kind rounds first, `start = beamFireOrigin(prev_position, velocity, spawn_timestamp, now)`, `end = position`;
  - then ended beam-kind rounds whose id was not emitted live, `start = muzzle`, `end = end_position`;
  - each with `age_ns`, `kind`, `owner`, `owner_team`, `round_id`, capped at `k_overview_beam_cap`.
  - `OverviewBeam`'s `\brief` names `render::beamTrailAlpha` (ISSUE 26-12-07-13 link, `overview.hpp:85`). Overview BUILD deps include `//unbound/kinematics:beam_origin`.
- `client_session.cpp:487–493` lists the reconstructor's unseen ended rounds with `muzzle = r.muzzle`, the reconstructor's `k_fire` position, which equals `spawn.origin`.
- Replay playback (as of PLAN-replay-unseen-beams merged): `SpoolPublisher::publish` step 4 (`session/session_feed.cpp`) calls `observeRounds(world)` without fires. It then adds, through `addEndedRounds`, every beam round that no world record held, rebuilt by `ReplayBeamQueue` (`session/replay_beams.hpp`) with `muzzle` = its `k_fire` position, which equals `spawn.origin`. A 20 Hz recording misses most rail rounds, so these are most of a replay's beams. `addEnded`/`addEndedRounds` and the queue stay as they are: this plan removes only the `fires` parameter.

## Design

- `RoundLedger::observe(WorldState const& world)`: on first observation `muzzle = p.spawn.origin` for every non-flag round. The `fires` parameter, the beam branch, the `beamFireOrigin` include, the issue link and the BUILD deps `//unbound/kinematics:beam_origin` and `//unbound/state:events` go (keep `:events` if something else in the target still needs it; `unused_deps.py` decides).
- `SessionViewBuilder::observeRounds(WorldState const& world)`: the parameter goes, its doc paragraph on `fires` goes; `host_session.cpp:399` and `local_session.cpp:648` call it with the world only.
- New `src/unbound/overview/beams.{hpp,cpp}`, target `//src/unbound/overview:beams`, deps `//unbound/state:ended_round`, `//unbound/state:projectile`, `//unbound/kinematics:projectile` (`projectileBody`), `//unbound/common:weapon`, `//unbound/common:units`, `//unbound/common:vec3`.
  - It holds no algorithm beyond selection. Its placement in overview lets `render:backend_3d` reach it with one new rule line in the next plan.
- `overview.cpp`: `appendBeams` iterates `roundBeams(source.projectiles, source.ended_rounds)`, projecting to whole-mm x/y as today, `age_ns = toNanos(source.now) - toNanos(beam.spawn_tick)`, capped as today. Overview BUILD: `:overview` gains `:beams` and drops `//unbound/kinematics:beam_origin`.
- Docs:
  - `EndedRound::muzzle`: "its `spawn.origin` (where it was fired from)".
  - `OverviewBeam` `\brief`: `start` is the round's `spawn.origin` / `EndedRound::muzzle`; drawers fade by `beamTrailAlpha` (no `render::` prefix; closes 26-12-07-13).
  - `buildOverviewFrame`'s beams paragraph names `roundBeams`.
- Issues: delete `docs/issues/low-26-12-07-11-beam-muzzle-without-fire-events.md` and `docs/issues/nit-26-12-07-13-overview-beam-doc-names-render-namespace.md` and their links.

### Public API sketch

`src/unbound/overview/beams.hpp` (namespace `unbound`):

```cpp
/// \brief One beam-kind round (isBeamProjectile of its body), live or ended, as a world segment:
///   from where it was fired (`start`) to where it is or ended (`end`).
struct RoundBeam {
    std::uint64_t round_id = 0;
    Vec3Point<ExactLength> start;
    Vec3Point<ExactLength> end;
    TickPoint spawn_tick = tickFromNanos(0);
    weapon::ProjectileType kind = weapon::ProjectileType::k_rail_slug;
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
    friend bool operator==(RoundBeam const&, RoundBeam const&) = default;
};

/// \brief The beams of one frame: every beam-kind round of `projectiles` and `ended_rounds`.
/// \detail First one RoundBeam per `projectiles` entry with isBeamProjectile(projectileBody(p)),
///   in order: `start = p.spawn.origin`, `end = p.live.position`, `spawn_tick =
///   p.spawn.spawn_timestamp`, `kind = projectileBody(p)`, `owner`/`owner_team` from `p.spawn`.
///   Then one per `ended_rounds` entry `r` with isBeamProjectile(weapon::projectile(r.weapon))
///   whose `r.id` is not the id of a beam emitted from `projectiles`, in order: `start =
///   r.muzzle`, `end = r.end_position`, `spawn_tick = r.spawn_tick`, `kind =
///   weapon::projectile(r.weapon)`, `owner`/`owner_team` from `r`. Rounds of other kinds, flags
///   included, give nothing. No age filter and no cap (callers fade and cap). Pure.
[[nodiscard]] std::vector<RoundBeam> roundBeams(std::span<ProjectileState const> projectiles,
                                                std::span<EndedRound const> ended_rounds);
```

`session/round_ledger.hpp`:

```cpp
    /// \brief Records `world`'s projectiles (flag rounds, `projectileBody == k_flag`, excluded)
    ///   and moves every tracked id absent from `world` to the ended list with its last observed
    ///   position and tick; drops ended rounds whose `end_tick` is at least
    ///   `k_trail_history_retention_ns` older than `world.tick` (one kept exactly one tick short of
    ///   that age stays listed).
    /// \pre `world.tick` is not earlier than the previous call's (a reset world restarts with
    ///   `reset()`).
    /// \detail A tracked id's muzzle is the `spawn.origin` of the first state observed for it (where
    ///   it was fired from, whenever it is first observed), its `spawn_tick` that state's
    ///   `spawn_timestamp`, its `weapon` that state's `weapon`, its `owner`/`owner_team` that
    ///   state's `spawn.owner`/`spawn.owner_team`. A round present and `should_despawn` in one world
    ///   ends on the next observation that lacks it, at that despawn position and that world's
    ///   tick. An id that reappears after ending is tracked afresh; its earlier ended entry stays
    ///   listed until it ages out. Rounds that end in the same observation are appended in
    ///   ascending id order.
    void observe(WorldState const& world);
```

`session/session_view.hpp`: `void observeRounds(WorldState const& world);`, doc without the `fires` sentence.

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `unbound/state/ended_round.hpp` (doc) | `//unbound/state:ended_round` | about 282 (as `render:ended_round` before its move) |
| `overview/overview.hpp` (doc) | `//src/unbound/overview:overview` | 379 |
| `session/round_ledger.hpp` | `//src/unbound/session:round_ledger` | 50 |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | 48 |
| `overview/beams.hpp` (new) | `//src/unbound/overview:beams` | 0 today |

The two widely included headers change only in doc lines; they form step 1 on their own.
Files: `state/ended_round.hpp`, `overview/{overview.hpp, overview.cpp, beams.hpp, beams.cpp, BUILD.bazel}`, `session/{round_ledger.hpp, round_ledger.cpp, session_view.hpp, session_view.cpp, host_session.cpp, local_session.cpp, BUILD.bazel}`, plus two deleted issue files.
Modules: overview, session, state (doc). About 50 coder turns.

### Derived data

None. No format change (PLAN-projectile-origin did it). STATUS's minimap and network lines: the orchestrator notes that every path records the fire origin.

Existing tests that pin the old behaviour, for the tester to rewrite against the new contract:
- `session/round_ledger_test.cc` (fires, `beamFireOrigin` fallback, despawning first state);
- `overview/overview_test.cc` (live start from `beamFireOrigin`);
- `app/minimap_beam_smoke_test.cc` (the 1 mm live criterion: with `spawn.origin` the start is exact).

## Acceptance criteria

- `RoundLedger::observe` and `SessionViewBuilder::observeRounds` take the world only; no caller passes fires (`grep -rn 'observeRounds(.*fires' src` prints nothing).
- An ended round's `muzzle` equals its `spawn.origin` for every kind, including a round first observed n ticks late, a round first observed with `should_despawn`, and a round in a clamped (slice) session (tests).
- `roundBeams` exists as sketched; `appendBeams` uses it; a live beam's minimap start equals `spawn.origin` in x/y to the mm (tests).
- `grep -rn 'beamFireOrigin' src/unbound/overview src/unbound/session` prints nothing.
- The two issue files and their links are gone.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`roundBeams` (overview/beams_test):
- Kinds: a live rail round gives one beam, a live disc none, an ended rail one, an ended disc none, a flag none.
- Live: `start == spawn.origin` exactly, `end == position`, also when `origin` is off the slice line and when `should_despawn` is set.
- Ended: `start == muzzle`, `end == end_position`.
- Live wins: the same id live and ended gives one beam, from the live round.
- Order: live in `projectiles` order, then ended in `ended_rounds` order.
- Copied fields: `round_id`, `spawn_tick`, `kind`, `owner`, `owner_team`.
- Empty inputs give an empty result.

`RoundLedger`: first observation at age 0 and at age n (n ≥ 1): muzzle = `spawn.origin` in both, for a rail round and for a disc. A first state that is already `should_despawn` gives muzzle = `spawn.origin`. Other ledger rules (retention, ordering, reappearing ids, `addEnded`) keep their tests.

`buildOverviewFrame` beams: as before, with live start = `spawn.origin` (x/y whole mm); `age_ns` from `spawn_tick`.

Smoke (`app/minimap_beam_smoke_test`, rewritten):
- A rail shot through `stepWorld`.
- Each step is observed by `RoundLedger::observe(world)` and built with `buildOverviewFrame`.
- The single beam's start equals the shot's `FireEvent` position in x/y to the mm, while live and after it ended, until the round's age reaches `k_trail_history_retention_ns`.
- Repeat once with a late fire (fire tick before the stepped tick) and once in a clamped session.

Do not test: rail speed, tick or window values as literals; derive them from the weapon row and `k_physics_tick_ns`.

## Playtest steps

The existing P-HUD-60 covers it; after this plan its "the line starts at the shooter" check also holds in replays and in loopback play. No new step.

## Sequencing

1. Doc lines in `state/ended_round.hpp` and `overview/overview.hpp` (the `OverviewBeam` brief; the nit). Builds alone.
2. `overview/beams.{hpp,cpp}` and the target. Builds alone.
3. `overview.cpp` `appendBeams` through `roundBeams`; overview BUILD deps. Builds alone.
4. Ledger and `observeRounds` without `fires`, callers, BUILD deps, issue files and links.

Steps 2–3 and step 4 are independent. Held until PLAN-projectile-origin has merged.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch has `\brief` and `\detail`; no precondition.
- [x] Every number has a source.
- [x] "Current state" cited from code; post-prerequisite facts marked.
- [x] No geometric premise left: the start is a stored value; no probe.
- [x] Issue IDs exist (26-12-07-11, -13); no new playtest step.
- [x] No new dependency edge (overview -> state, kinematics; session -> state exist).
- [x] Blast radius filled in; widely included headers change in step 1 alone (docs).
- [x] Simulation invariants: presentation and session only.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
