# PLAN-beam-hum-replay-jump: no beam hum in a scene whose rounds are about to be reset

Status: ready
Pair: low
Backlog source: ISSUE 26-12-18-02 (series `docs/plans/PLAN-RUNWAY-musical-sound-effects.md`, piece MS-5d; branch `feature/musical-sound-effects`)
Concept sources: none.

## Goal

Close ISSUE 26-12-18-02 ("Done when a backward replay jump publishes no beam hum the published view does not draw").
`SpoolPublisher::publish` builds its sound scene's beam hums from the previous publish's `ended_rounds` before step 4 resets the rounds. On a backward jump the old rounds' ages come out negative, and `beamFadeLevel` gives 1 for negative ages, so one scene hums beams the view no longer draws.

## Scope

- In: `src/unbound/session/session_feed.cpp` (the `beamHumLoops` call in `SpoolPublisher::publish`) and the step-3 "Scene" sentence of `publish`'s Doxygen in `session_feed.hpp`.
- Out: `beamHumLoops` itself and its negative-age rule (the renderer also draws negative ages full: a joiner's own rounds can be ahead of the rendered tick); the live publishers (client, host, local), which reset rounds only on map change, world reset or reconnect.

## Current state

- `session_feed.cpp` `SpoolPublisher::publish`: the scene is `collectSoundScene(world, tape, now_ns)` plus `beamHumLoops(*view->current().ended_rounds, world.tick)` (the line carries `// ISSUE 26-12-18-02 ...`), then loops cleared while paused, then published. Later in the same call, step 4: `tick_went_back = m_last_observed_tick && world.tick < *m_last_observed_tick`; `if (jumped || clock.percent() < 0 || tick_went_back) { view->resetRounds(); m_last_observed_tick.reset(); } else { observeRounds ... }`.
- `SpoolPublisher::publish` serves both the replay thread (`replay_thread.cpp`) and the client's rewind/spool path (`live_spool.cpp`), so one fix covers both paths the issue names.
- `session_feed.hpp` step 3's "Scene" sentence names `collectSoundScene` only; it does not mention the beam hums.

## Design

Compute the step-4 reset condition once, before the scene: `bool const resets_rounds = jumped || clock.percent() < 0 || (m_last_observed_tick && world.tick < *m_last_observed_tick);`. Append `beamHumLoops(...)` only when `!resets_rounds`; step 4 uses the same `resets_rounds`. Remove the ISSUE comment and delete `docs/issues/low-26-12-18-02-replay-jump-back-blips-beam-hums.md` (closing an issue deletes its file and every link).
In reverse play (`percent < 0`) every publish resets the rounds, so the view draws no ended beams and no hum sounds either: the hum matches the drawn beam.

### Public API sketch

No signature change. `session_feed.hpp`, `SpoolPublisher::publish` \detail, step 3's Scene sentence becomes:

```cpp
///      Scene (always published to `scene_queue`): `collectSoundScene(world, tape, now_ns)`, then,
///      unless step 4 resets the rounds in this call (jumped, a negative speed, or the world tick
///      earlier than the last one observed), the loops of `beamHumLoops(the view's ended_rounds
///      as last published, world.tick)` appended; its loops emptied while `clock.paused()`.
```

### Blast radius

`session_feed.hpp` (Doxygen only) and `session_feed.cpp`; the `session_feed` target's dependents recompile. Two files plus the issue file, about 10 coder turns.

### Derived data

None.

## Acceptance criteria

- The sketch's Doxygen in `session_feed.hpp`; the reset condition computed once and used for both the hums and step 4.
- `grep -rn 'ISSUE 26-12-18-02' src` is empty and the issue file is deleted.
- `bazel test //src/unbound/session:all` passes.

## Test contract

`SpoolPublisher::publish` (in `session_feed_test.cc`, reusing its replay fixtures), with a replay holding a railgun shot:
- Forward play past the shot, not jumped: the published scene holds one `k_beam_hum` loop while the beam is younger than hold + fade (the existing positive case, kept).
- Then a publish with `jumped` at a position before the shot: the scene holds no `k_beam_hum` loop.
- A publish at a negative speed after the shot: no `k_beam_hum` loop.
- A publish whose world tick is earlier than the last observed one, not jumped, positive speed: no `k_beam_hum` loop.
- After the jump, forward play past the shot again: the hum returns (one loop).
Do not test: the hum's level values (covered by `beamHumLoops`' tests).
Smoke: the forward-jump-forward sequence above as one test.

## Playtest steps

Held for the main merge. Extends P-AUD-27 rather than adding a step: append to P-AUD-27 "(4) In a replay of that match, scrub back to just before a rail shot and play: no hum before the shot, the hum with the beam after it."

## Sequencing

1. `session_feed.cpp` and `session_feed.hpp`; delete the issue file. `bazel build //src/unbound/session:session_feed`.

## Open questions

None.

## Ready checklist (planner)

- [x] No API change; the Doxygen change covers every fact the test contract pins.
- [x] Current state cited from `session_feed.cpp/.hpp`, `live_spool.cpp`, `replay_thread.cpp` at `75501a82e`.
- [x] No new dependency edge.
- [x] Open questions empty.
