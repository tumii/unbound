# PLAN-beam-3d-stateless: the 3D rail beam draws from the stored origin, with no cache

Status: ready, held: start after PLAN-beam-origin-readers has merged (the chain starts after video 05, with the advent fork at PLAN-projectile-origin).
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature ...", and the developer's direction that a round's origin always comes from its fire and that the 3D beam joins the unification. Third of three plans: PLAN-projectile-origin, PLAN-beam-origin-readers, this one.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ..."; guidance/unbound - weapons - public summary.csv row 69 "railgun, ... shots special reeeealy fast projectile".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The 3D renderer still remembers every beam in `BeamCache` and recovers its muzzle with `beamMuzzleFromFlight`. To keep that recovery right, the client's reconstructor publishes beam rounds with a special `prev_position` (`beamPublishedPrevPosition` via `beamTravel`).
With the origin stored, the 3D beam can draw each frame's `roundBeams` (the minimap's builder) directly. The cache, the muzzle recovery, the segment correction, the special publishing and `unbound/kinematics/beam_origin.hpp` all go. The minimap and the world then draw the same segment from the same data, and ISSUE 26-12-07-12 closes with the function it describes.

## Scope

- In:
  - `renderer3d_impl.cpp` draws beams from `roundBeams(s.projectiles, s.ended_rounds)` at `s.pose_ns`.
  - Deleted:
    - in `renderer3d_impl.cpp`: `BeamCache`, `m_beam_trails`, `updateBeamTrail`, `addEndedBeamTrail`, `toPhysicsVec3` if unused;
    - in `render/visuals.hpp`: `BeamSegment`, `beamSegment`, `beamMuzzleFromFlight`;
    - in the reconstructor: `beamPublishedPrevPosition` and the beam `prev_position` override;
    - all of `unbound/kinematics/beam_origin.hpp` and its target.
  - Closes ISSUE 26-12-07-12.
- Out (non-goals and follow-ups):
  - Beam timing, radius and colour are unchanged (`beamTrailAlpha`, `describe(kind).radius`, `roundKindColor`).
  - `k_remote_beam_linger` stays: a lingering live copy and its ended entry give one beam (`roundBeams`: live wins), so it does no harm, and removing it would change what the reconstructor publishes.
  - The reconstructor's one-tick-early seeding (the spawn-tick convention for all rounds) stays; only the beam override of `prev_position` goes.
  - The 2D side view keeps its trail-based beam: it already starts at `EndedRound::muzzle`.
  - Follow-up plans named for the developer:
    - **top views and browser**: the 2D bird's-eye (`render/renderer.cpp:291`) and the 3D map-select/top view (`render/renderer3d_impl.cpp:1466`) draw `frame.beams` instead of rail dots. Browser beams need `OverviewBeam` on the overview wire and a `RoundLedger` on the serving side (`session/host_session.cpp:201`, `session/dedicated_server.cpp:134`, `serve/config_server.cpp:1099` pass no ended rounds today).
    - **team tint**: PLAN-projectile-team-tint.

## Current state

(As of PLAN-beam-origin-readers merged: `ProjectileSpawn::origin` is the fire position; `EndedRound::muzzle == spawn.origin`; `//src/unbound/overview:beams` provides `RoundBeam` and `roundBeams(projectiles, ended_rounds)`; nothing in overview or session uses `beamFireOrigin`.)

- `render/renderer3d_impl.cpp`:
  - `struct BeamCache` (around line 1151; muzzle, start, end, spawn_ns, kind, owner, owner_team); `std::map<std::uint64_t, BeamCache> m_beam_trails` (around 2853).
  - `updateTrails` (around 1165) updates the cache for live beam-kind rounds (`updateBeamTrail`: `beamMuzzleFromFlight`, `beamSegment`) and adds ended ones (`addEndedBeamTrail`). It also erases entries older than `k_trail_history_retention_ns` and clears the map on a new `round_epoch`.
  - The projectile loop (around 2509) draws a live beam-kind round from its cache and `continue`s, so a beam has no head, light or tracer. The loop after the tracers (around 2649) draws the cache entries whose id is not live.
  - `drawBeamTrail(BeamCache const&, palette, sim_now_ns)` (around 2267): `alpha = beamTrailAlpha(kind, sim_now_ns - spawn_ns)`; skip at 0 or zero length; `addTranslucentOrientedCylinder(mid, dir, describe(kind).radius mm, length/2, roundKindColor(...) with alpha, glowForAlpha(k_glow_beam_trail, 1))`. `sim_now_ns = s.pose_ns` (line 2490).
  - `clearTrails` (around 2787) clears `m_beam_trails`.
- `render/visuals.hpp`: `BeamSegment`, `beamSegment` (line ~300), `beamMuzzleFromFlight` (line ~344). Their only production user is `renderer3d_impl.cpp`. Tests: `render/visuals_test.cc` (sections from line ~405 and ~467); `client/remote_projectile_reconstructor_test.cc` (around lines 555–590, 1454–1470, 1735) uses them to check the publishing convention.
- `client/remote_projectile_reconstructor.cpp:23` `beamPublishedPrevPosition` (`muzzle + beamTravel(...)`) applied at line 205; header doc lines 95–102 and 142–149 describe the convention.
- `unbound/kinematics/beam_origin.hpp`: `beamTravel`, `beamFireOrigin` (ISSUE 26-12-07-12 link, line 43); target `//unbound/kinematics:beam_origin`; test `beam_origin_test.cc`. After PLAN-beam-origin-readers its remaining users are the reconstructor and tests.
- Rules: `render:backend_3d -> state` exists (rules line 143); `render:backend_3d -> overview` does not.
- In replays most beams reach the renderer only as ended rounds. A 20 Hz recording misses most rail rounds, and `ReplayBeamQueue` (PLAN-replay-unseen-beams, `session/replay_beams.hpp`) adds them through `addEndedRounds` at their end tick, with `muzzle` = the fire position. It drops ids a published world held, so `roundBeams` never sees one round both live and from the queue. Today `addEndedBeamTrail` draws them. After this plan `roundBeams(s.projectiles, s.ended_rounds)` must still draw an ended round that was never live: P-REN-146's replay check covers it.

## Design

- `scripts/dependency_rules.txt`: add `render:backend_3d -> overview` beside the other `render:backend_3d` lines (backend_2d already has `render:backend_2d -> overview`, line 108). `render/BUILD.bazel` `:backend_3d` adds `//src/unbound/overview:beams`.
- `renderer3d_impl.cpp`:
  - The projectile loop keeps `if (isBeamTrailProjectile(projectileBody(p))) continue;` (no head, no light, no tracer for a beam round), without the cache lookup.
  - The non-live cache loop is replaced by `for (RoundBeam const& beam : roundBeams(s.projectiles, s.ended_rounds)) drawBeamTrail(beam, palette, sim_now_ns);` at the same place in the draw order.
  - `drawBeamTrail(RoundBeam const&, ColorPalette const&, std::int64_t sim_now_ns)`: `alpha = beamTrailAlpha(beam.kind, sim_now_ns - toNanos(beam.spawn_tick))`; start/end as render `Vec3` mm from `beam.start`/`beam.end`. The rest is unchanged: zero length or zero alpha draws nothing, same radius, colour and glow.
  - `updateTrails` loses its two beam branches. Beam-kind rounds still skip `m_projectile_trails` and `mergeEndedRound`, as today.
  - `clearTrails` loses `m_beam_trails.clear()`. `BeamCache`, `m_beam_trails`, `updateBeamTrail` and `addEndedBeamTrail` are deleted; so is `toPhysicsVec3` if nothing else uses it.
- `render/visuals.hpp`: delete `BeamSegment`, `beamSegment`, `beamMuzzleFromFlight`, and any include only they needed.
- Reconstructor: delete `beamPublishedPrevPosition` and its call; beam rounds publish their stepped state like every other round, apart from the frozen linger copy (`should_despawn = false`, as today). Rewrite the header doc paragraphs at 95–102 and 142–149: drop the beam `prev_position` convention, keep the seeding rule and its reason (the published state of a reconstructed round matches a local round's at the same age). Drop the BUILD dep on `//unbound/kinematics:beam_origin`.
- Delete `unbound/kinematics/beam_origin.hpp`, `beam_origin_test.cc` and their BUILD targets; delete `docs/issues/low-26-12-07-12-beam-origin-contract-gaps.md` (its link goes with the header).
- Tests that only exercise deleted functions are deleted in the step that deletes them, so each step builds: the `beamSegment`/`beamMuzzleFromFlight` sections of `visuals_test.cc`, the reconstructor test cases that check the beam `prev_position` convention, `beam_origin_test.cc`. A remaining test that used `beamTravel` only to build an input computes that input inline.
- Behaviour changes, intended:
  - (a) A beam's end is the round's stored `position`/`end_position`. `beamSegment` previously rebuilt it along the velocity direction; the difference shows only when a map-edge clamp bends the final position, by less than a rail tick's travel.
  - (b) A respawn no longer hides beams still inside their window; they fade on their own.
  - (c) The 3D beam and the minimap beam of a round have identical endpoints.

### Public API sketch

`renderer3d_impl.cpp` is not a public header; no declaration a tester reads changes there.
Deleted public declarations:
- `render/visuals.hpp`: `BeamSegment`, `beamSegment`, `beamMuzzleFromFlight`.
- `unbound/kinematics/beam_origin.hpp`: `beamTravel`, `beamFireOrigin`.

`client/remote_projectile_reconstructor.hpp`, `step`'s beam paragraph becomes:

```
///   A beam-kind round (`isBeamProjectile`) that hits or outlives its lifetime stays in
///   `projectiles()` frozen at its last stepped state, `should_despawn` false, until `now_tick` is
///   `k_remote_beam_linger` or more past its end. Every published round, beam or not, is its
///   stepped state; its `spawn.origin` is its `k_fire` position.
```

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `render/visuals.hpp` (deletions) | `//src/unbound/render:visuals` | 101 |
| `client/remote_projectile_reconstructor.hpp` (doc) | `//src/unbound/client:remote_projectile_reconstructor` | 15 |
| `unbound/kinematics/beam_origin.hpp` (deleted) | `//unbound/kinematics:beam_origin` | 382 today (through `overview`). After PLAN-beam-origin-readers only the reconstructor and tests depend on it; re-count before step 4. |

Files:
- `render/renderer3d_impl.cpp`, `render/visuals.hpp`, `render/visuals_test.cc`, `render/BUILD.bazel`
- `client/remote_projectile_reconstructor.{hpp,cpp}`, `client/remote_projectile_reconstructor_test.cc`, `client/BUILD.bazel`
- `unbound/kinematics/{beam_origin.hpp, beam_origin_test.cc, BUILD.bazel}`
- `scripts/dependency_rules.txt`, one issue file.

13 files, most of them deletions. Modules: render, client, kinematics. About 50 coder turns.

### Derived data

None. No format, kernel or wire change: the reconstructor's published `prev_position` for beam rounds is presentation-side and not serialized. STATUS's presentation line on beams: the orchestrator records that the 3D beam draws from `roundBeams`.

## Acceptance criteria

- `grep -rn 'BeamCache\|m_beam_trails\|beamMuzzleFromFlight\|beamSegment\|beamFireOrigin\|beamTravel\|beam_origin' src unbound tools` prints nothing.
- `renderer3d_impl.cpp` draws beams from `roundBeams(s.projectiles, s.ended_rounds)` with `beamTrailAlpha(kind, pose_ns - spawn)` (diff).
- The reconstructor publishes beam rounds' stepped `prev_position`; its remaining tests pass, and a beam round's `spawn.origin` equals the `k_fire` position (test).
- The ISSUE 26-12-07-12 file is deleted.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.
- The 3D rail beam is unchanged by eye at 720p (P-REN-146) and starts at the shooter's muzzle for remote and replayed shots.

## Test contract

- Reconstructor:
  - after `ingest` of a rail `k_fire` and steps through the linger, every published copy has `spawn.origin == e.position` and its stepped `prev_position`/`position`;
  - the linger rule (frozen, `should_despawn` false, removed at `k_remote_beam_linger`) keeps its tests.
- `roundBeams` already has its contract (PLAN-beam-origin-readers); nothing new.
- The 3D drawing has no unit seam. Its check is the playtest and the screenshot below.
- Do not test: cylinder radius or alpha values; `renderer3d_impl.cpp` internals.

## Playtest steps

P-REN-146 Rail beam in 3D without the cache (`./play --host`, 3D, 1280x720, `/force map ubdev_rolling_hills`, `/force mode tdm`; a second client `./play --connect 127.0.0.1` on team 2 with the railgun as arm weapon; then a replay of that session).
- On the second client fire at the ground about 150 m from the host's player, then into the sky; on the host do the same.
- Correct, on both clients and in the replay: the beam starts at the shooter's arm muzzle, runs straight to the hit (or 500 m into the sky), holds full brightness about 1.3 s and fades over about 0.2 s. The minimap line covers the same span at the same time.
- Also: die and respawn while a beam is visible. Correct: the beam keeps fading on its own.
- Wrong: a beam starting tens of metres ahead of the shooter, a beam that jumps when the shot ends, a beam missing in the replay, a beam ending at a different point than its minimap line.
- Over-corrected: beams that stay past about 1.5 s.

## Sequencing

1. Rule line and `:backend_3d` dep; `renderer3d_impl.cpp` draws from `roundBeams` and loses the cache, its helpers and its `clearTrails` line. Builds alone; `visuals.hpp`'s functions are now unused but still present.
2. Delete `BeamSegment`, `beamSegment`, `beamMuzzleFromFlight` from `visuals.hpp` with their `visuals_test.cc` sections.
3. Reconstructor: drop `beamPublishedPrevPosition`, the override and the BUILD dep; header doc; delete the convention test cases and replace `beamTravel` inputs inline.
4. Delete `unbound/kinematics/beam_origin.hpp`, its test and targets; delete the issue file. Check first with `bazel query 'rdeps(//..., //unbound/kinematics:beam_origin)'` that only its own test is left.

Held until PLAN-beam-origin-readers has merged. Conflicts with plans touching `renderer3d_impl.cpp`'s projectile drawing or the reconstructor.

## Open questions

None.

## Ready checklist (planner)

- [x] No new public API; deleted declarations are listed.
- [x] Every number has a source (hold and fade unchanged from `render/visuals.hpp`; rail range from the weapon row).
- [x] "Current state" cited from code; post-prerequisite facts marked.
- [x] No geometric premise left: endpoints are stored values; no probe.
- [x] P-REN-146 is free (highest P-REN is 145); issue 26-12-07-12 exists.
- [x] One new rule line (`render:backend_3d -> overview`), mirroring `render:backend_2d -> overview`; no cycle (overview does not depend on render).
- [x] Blast radius filled in; no tree-wide header edit beyond deletions in `visuals.hpp` (101).
- [x] Simulation invariants: presentation only; the reconstructor change does not touch the sim or the wire.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
