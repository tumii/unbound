# PLAN-replay-unseen-beams: replays draw the beam rounds their world records missed, at the beam's own tick

Status: ready
Pair: normal
Backlog source: none (developer request in planning, 12-07: "we need to fix this issue", the advent 04 rail shot that draws no beam). Found by probes `generated/probe/advent-rail-1` to `-4`.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ..."; guidance/unbound - weapons - public summary.csv row 69 "railgun, ... shots special reeeealy fast projectile". No deviation touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A low-fidelity replay saves the world every `k_low_period_ticks` (5 ticks, 20 Hz; `replay/replay_format.hpp:60`). A rail round lives one to a few ticks, so most rail shots fall between two world records and no replay reader ever sees them: the replay draws no beam, in the viewer, in captures and in the minimap.
The file does hold every shot as game events (`k_fire`, then `k_despawn` or `k_explosion`, in `k_game_events` messages). This plan makes replay playback rebuild each missed beam round from those events and hand it to the round ledger as an ended round at the tick the round ended, so the beam is drawn where and when it was fired.

## Scope

- In:
  - New leaf `//src/unbound/session:replay_beams` (`replay_beams.hpp/.cpp`): `k_replay_beam_lookahead_ns` and `ReplayBeamQueue`.
  - `SpoolPublisher` (`session/session_feed.hpp/.cpp`) owns one `ReplayBeamQueue`. When it observes rounds, it reads the game events up to the lookahead ahead of the playback position and adds the due beam rounds through `SessionViewBuilder::addEndedRounds`. The doc of `publish` step 4 and of `reset` say so.
  - `docs/status/network.md` replay bullet (line 24): one sentence.
- Out (non-goals and follow-ups):
  - The muzzle of a beam round that a world record did hold. It stays as `RoundLedger::observe` computes it today, and the held chain PLAN-projectile-origin → PLAN-beam-origin-readers → PLAN-beam-3d-stateless replaces it with the stored origin. ISSUE 26-12-07-11 stays open: it covers observed rounds on the replay, loopback and snapshot paths.
  - Non-beam rounds. `backfillRounds` (`replay/round_backfill.hpp`) already fills those at open.
  - Server recordings without game events. HEAD's server recorder writes them (`GameHost::setRecordFeed` doc, `game_host.hpp:825-830`; the 12-01 server file holds 22 `k_game_events` batches). The 12-02 host's file holds none (`replay_info`: no message 39), which was the host's build, not HEAD. Nothing to change.
  - Remote look stepping at 20 Hz in client recordings (issue 26-10-29-16).
  - Beams before a seek target: after a jump, beams whose events lie at or before the new position are not rebuilt (the queue restarts empty, as the ledger does).

## Current state

- `SpoolPublisher::publish` (`session/session_feed.cpp:302`, doc `session_feed.hpp:121-165`) step 4 (`session_feed.cpp:367-374`) calls `view->resetRounds()` when jumped, when the speed is negative or when the tick went back, and `view->observeRounds(world)` otherwise. `ReplayCaptureFeed` (`session/replay_capture_feed.hpp:57,94`), `runReplayThread` (`replay_thread.cpp:93`) and live spooling (`live_spool.hpp:40`) all publish through it.
- `ReplayReader::oneShotsBetween(from, to)` (`replay/reader.hpp:92-96`) returns the non-convergent k_messages with time in (from, to], in file order, when from < to.
- `NetGameEvent` (`net/game_events.hpp:42-53`) has kind, tick, owner, projectile_id, weapon, position and velocity. `decodeGameEvents` (`:140`) throws `std::runtime_error` on a bad datagram. `messageType` is in `net/messages.hpp:602`.
- `EndedRound` (`unbound/state/ended_round.hpp:22`) has id, weapon, muzzle, spawn_tick, end_position, end_tick, owner and owner_team. `SessionViewBuilder::addEndedRounds` (`session_view.cpp:159`) forwards to `RoundLedger::addEnded` (`round_ledger.hpp`: inserted keeping ascending end_tick, dropped by the usual retention).
- The 3D renderer draws an ended beam round through `addEndedBeamTrail` (`render/renderer3d_impl.cpp:1270`), from `muzzle` to `end_position`, timed from `spawn_tick`. It keeps an existing beam trail for that id unchanged (`try_emplace`).
- `isBeamProjectile` is in `unbound/common/weapon/projectile_properties.hpp:91` (target `//unbound/common:weapon`).
- A client recording stamps a message at its receive time. In the presented world the own shot was predicted earlier, at its own tick. In the 12-02 arx file, tumi's kill shot (projectile 4294967438) has fire tick 669040 ms and end tick 669050 ms, and its message arrives at recording 256890 ms. The presented world reaches tick 669050 at recording 256820 ms, 70 ms earlier (probe `advent-rail-4`).

Probe results (BASE f8872e0, client file `replays/20261202-202000-arx_novena_ta-client-low.ubreplay`, tumi's first person, kill 256890; all sanity lines passed):

| probe | rule | first beam frame | kill-feed frame | beam |
|---|---|---|---|---|
| advent-rail-2 | today | none (150–300) | 205 | none |
| advent-rail-3 | add at end-event message time | 205 | 205 | drawn, but the camera had moved past the muzzle |
| advent-rail-4 | read 1 s ahead, add when `world.tick >= end_tick` | 180 | 208 | drawn from the arm muzzle (above right of the eye: the railgun is arm-only, `weapons.hpp:827`) to imot |

In advent-rail-4 the beam was emitted at `world_tick_ns=669050000000`, exactly its end tick. The muzzle (146843, −52493, 3203) sits 0.5 m beside and 2.1 m above the agent position at the fire tick (147186, −52075, 1115).

## Design

Module: session only. The new leaf depends on `//src/unbound/net:game_events`, `//unbound/state:agent`, `//unbound/state:ended_round`, `//unbound/state:world` and `//unbound/common:weapon`, all edges `session` already has (`scripts/dependency_rules.txt:633-656`). `session_feed` adds `:replay_beams`.

Lookahead `k_replay_beam_lookahead_ns = 1 s`: an engineering choice. It must exceed the client's input lead plus one round trip (70 ms measured here). One second covers pings up to several hundred ms, and a 1 s read per publish costs one `oneShotsBetween` call over at most 1 s of messages.

`SpoolPublisher::publish` step 4, else-branch, after `observeRounds(world)`:
1. `m_beams.noteWorld(world)`.
2. When a previous position is remembered and `p` is greater than it: `scan_to = min(p + k_replay_beam_lookahead_ns, clock.end())` and `scan_from = max(m_beam_scanned_to, previous position)` (just the previous position when nothing was scanned). When `scan_to > scan_from`, every `oneShotsBetween(scan_from, scan_to)` message whose `messageType` is `k_game_events` goes through `decodeGameEvents`. A datagram that throws is skipped, and its events go to `m_beams.addEvents(events, world.agents)`. Then `m_beam_scanned_to = scan_to`.
3. `due = m_beams.takeDue(world.tick)`; when non-empty, `view->addEndedRounds(due)`.

The reset branch (jumped, negative speed, tick back) and `SpoolPublisher::reset()` also call `m_beams.reset()` and clear `m_beam_scanned_to`. `clock.end()` bounds the scan, so live spooling never marks as scanned a time whose messages are not written yet.

### Public API sketch

```cpp
// src/unbound/session/replay_beams.hpp

/// \brief How far ahead of the playback position SpoolPublisher reads a replay's game events to
///   rebuild beam rounds (1 s): more than a client recording's input lead plus round trip, the
///   delay between a shot in the presented world and the arrival of its events.
inline constexpr std::int64_t k_replay_beam_lookahead_ns = 1'000'000'000;

/// \brief Rebuilds the beam rounds of a replay from its recorded game events, for the rounds no
///   world record held. Not thread-safe; one per publisher.
class ReplayBeamQueue {
   public:
    /// \brief Takes one decoded `k_game_events` batch, in event order.
    /// \detail A `k_fire` whose body is a beam kind (`isBeamProjectile(weapon::projectile(weapon))`)
    ///   is remembered by `projectile_id`; a later beam `k_fire` with the same id replaces it.
    ///   A `k_despawn` or `k_explosion` whose `projectile_id` is remembered queues one EndedRound
    ///   and forgets the fire. That round has: `id` = projectile_id, `weapon`, `muzzle` and
    ///   `spawn_tick` = the fire's weapon, position and tick, `end_position` and `end_tick` = the
    ///   end event's position and tick, `owner` = the fire's owner, and `owner_team` = `team_id` of
    ///   the agent in `agents` whose `agent_id` is that owner (0 when none is).
    ///   Every other event is ignored: non-beam fires, other kinds, and end events whose id is not
    ///   remembered. Queued rounds keep their queue order.
    void addEvents(std::span<NetGameEvent const> events, std::span<PlayerState const> agents);
    /// \brief Remembers the id of every projectile in `world.projectiles` as held by a world.
    void noteWorld(WorldState const& world);
    /// \brief Removes every queued round with `end_tick <= tick` and returns those whose id
    ///   `noteWorld` never saw, in queue order. Rounds whose id was seen are dropped, because the
    ///   ledger already observes them. Rounds with a later end_tick stay queued.
    [[nodiscard]] std::vector<EndedRound> takeDue(TickPoint tick);
    /// \brief Forgets remembered fires, queued rounds and seen ids, as if default-constructed.
    void reset();
};
```

```cpp
// src/unbound/session/session_feed.hpp, SpoolPublisher::publish doc, step 4 becomes:
///   4. Trails: `resetRounds()` when `jumped`, the speed is negative, or the world tick is
///      earlier than the last one observed since the last reset (the beam queue is reset with
///      it); otherwise `observeRounds(world)`, then the beam queue (ReplayBeamQueue) notes the
///      world, and, when a previous position is remembered and p is greater than it, reads the
///      `k_game_events` of `oneShotsBetween(from, min(p + k_replay_beam_lookahead_ns,
///      clock.end()))`, with `from` the later of the previous position and the end of the last
///      read. Undecodable batches are skipped. It then adds `takeDue(world.tick)` through
///      `addEndedRounds`, so a beam round no world record held is drawn as ended at its own end
///      tick, from its fire position.
// SpoolPublisher::reset doc gains "the beam queue and its read position".
```

### Blast radius

- `session/session_feed.hpp` (`//src/unbound/session:session_feed`): 41 dependents (`bazel query 'rdeps(//..., //src/unbound/session:session_feed)'`). Private members only, so the API is stable.
- New `//src/unbound/session:replay_beams`: 0 dependents before this plan.
- Size: 5 files (2 new, `session_feed.hpp/.cpp`, `session/BUILD.bazel`) plus `docs/status/network.md`. One module, about 40 coder turns.

### Derived data

None. There is no state, wire, replay-format, snapshot-version or kernel-hash change, and existing replays need no rewrite.

## Acceptance criteria

- `replay_beams.hpp` declares `k_replay_beam_lookahead_ns` and `ReplayBeamQueue` with the Doxygen above, and `session_feed.hpp` step 4 and `reset` read as above.
- `SpoolPublisher` holds one `ReplayBeamQueue`. Step 4 notes the world, reads ahead bounded by `clock.end()`, and adds `takeDue(world.tick)`. Both reset paths reset the queue and the read position.
- `bazel test //src/unbound/session/...` and `tools/run_tests.sh` pass, and `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- The capture of PLAN-advent-04-rail-pov (`generated/advent/04/gameplay_pov.mp4`) shows tumi's beam. That plan's acceptance names the stills.

## Test contract

`ReplayBeamQueue` (unit tests; build events with `NetGameEvent{...}` and worlds with `WorldState`):
- Beam fire then end, in one batch or in two: `takeDue(end_tick)` returns one round with every field as documented. `takeDue(end_tick − 1 tick)` returns none, and a later `takeDue` returns it.
- The end event is `k_explosion` instead of `k_despawn`: same result.
- A fire of a non-beam weapon (a disc) followed by its end: nothing is queued.
- An end event without a remembered fire: nothing.
- An owner present in `agents`: `owner_team` equals its `team_id`. An owner absent: 0.
- `noteWorld` with a world holding a projectile of that id, before `takeDue`: the round is dropped. A later `takeDue` does not return it either.
- Two rounds due at the same call: returned in queue order. One due and one later: only the due one, and the other stays queued.
- `reset()`: a remembered fire is forgotten (its end queues nothing), and queued rounds and seen ids are gone.
- A second beam `k_fire` with the same id before its end: the round carries the second fire's position.

Not to test: the value of `k_replay_beam_lookahead_ns`, and pixel output.

Smoke: covered by PLAN-advent-04-rail-pov's capture and its stills, and by playtest P-REP-53. No headless app-level test exists for `SpoolPublisher::publish`, and none is required.

## Playtest steps

P-REP-53 Rail beams in a replay (`./play --replay replays/20261202-202000-arx_novena_ta-client-low.ubreplay`, 1280x720; seek to 4:14, spectate tumi in first person, play at 25 %):
- Correct: at 4:16.8 tumi's rail beam appears from above his right shoulder (the arm muzzle) to imot as the shot lands, holds about 1.3 s and fades. The minimap shows the same line.
- Wrong: no beam; a beam that appears only when the kill feed line arrives, about 0.1 s later, with the camera already past its start; two beams for one shot.
- Over-corrected: beams for shots that missed nothing visible appear twice, or a beam appears before the shooter fires.

## Sequencing

1. Add `replay_beams.hpp/.cpp` and the `replay_beams` target (deps above). Builds alone.
2. `session_feed.hpp/.cpp`: include, member, step 4, both resets, and the docs; add `:replay_beams` to `session_feed`'s deps. Builds.
3. `docs/status/network.md` line 24: after the back-fill sentence, add "Playback also rebuilds each beam round no world record held from the file's fire and end events, read up to 1 s ahead, as an ended round at its own end tick (`session/replay_beams.hpp`)."

Disjoint from PLAN-advent-04-rail-pov's files. That plan's render step waits for this plan to merge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source (lookahead: engineering choice above the 70 ms measured lead).
- [x] Current-state claims are cited from code read for this plan.
- [x] The premise is probed: advent-rail-2/3/4, BASE f8872e0, sanity lines passed.
- [x] P-REP-53 is free; no scene shot times.
- [x] No new dependency edge.
- [x] Blast radius filled; one module, 5 files.
- [x] No sim change.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
