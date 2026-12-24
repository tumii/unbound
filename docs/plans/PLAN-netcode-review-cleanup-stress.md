# PLAN-netcode-review-cleanup-stress: spread broadcasts, and a stress client that joins like the game

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; second half of piece NR-12 of `docs/plans/PLAN-RUNWAY-netcode-review.md`. Needs `PLAN-netcode-review-cleanup.md` merged.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**Start condition.** Met: the before-and-after harness runs of the branch end with 32 clients are done and saved (runway, "Measured facts"). With 64 clients the harness's own client threads need more than the four threads this series may use, on the old build and the new one alike, so those runs wait for step 1 of this plan. Everything here changes those numbers. After it merges, one more set of "after" runs goes into the merge report as a third column and is the baseline from then on. The runs with 64 and 128 light clients follow it.

## Goal

Every two seconds the host sends seven kinds of messages to every client in one tick, on top of that tick's snapshots: about 75 KB at 32 clients, which takes 15 ms on a 40 Mbit/s uplink and delays the snapshots in it. After this plan the two large kinds have ticks of their own, and the largest burst is about half of that.
The stress client joins as the game does, so `late_inputs` in the harness measures the netcode and not the test client.

## Scope

- In: light clients for the harness (`--light`), so that 64 and 128 clients fit four threads; the ticks on which `GameHost` repeats the roster and the stats; the ping, the steps per loop and the map copy of `StressClient`; the harness's mark for a broadcast tick.
- Out:
  - Sending only changed rows. Row batches replace the whole list on the client (`RowBatchAssembler`), so lost rows would need a repair scheme of their own, for about 2 % of the downlink.
  - The period (`k_roster_rebroadcast_ticks`) and every send on change.
  - `session/local_record.cpp`, which has its own count.

## Current state

- `GameHost::tick` (`src/unbound/server/game_host.cpp`): on every tick whose count is a multiple of `k_roster_rebroadcast_ticks` (200) it sends roster, spectators, spawn markers, stats, session info, match state and sim rules, and each delayed joiner's redacted match state. Snapshots go out on multiples of the snapshot period (5), so each broadcast tick is also a snapshot tick.
- Size per client and broadcast at 32 clients, payload: stats 713 B, roster about 400 B, markers about 160, session info 89, spectators about 65, match state 57, sim rules 3; together 1.5 KB. With 28 B of IP and UDP header for each of the seven datagrams that is about 54 KB for 32 clients. The one-second windows of saved harness runs, which hold a broadcast every other time, differ by 47 to 49 KB of payload, which agrees. The snapshots of that tick add about 20 KB.
- Each kind already travels in datagrams of its own that can be lost or reordered alone, so every reader copes with any subset: the client's batch assemblers and session view, the record feed and its recorder and reader (latest of each kind), and the delay ring (one key per kind).
- `StressClient::run` (`tests/stress/stress_client.cpp`) pings only in `k_playing`, so its first inputs are stamped without a known round trip; it predicts at most two ticks per loop. The session pings from its first loop after the join (`last_ping_time` starts 60 s in the past) and predicts at most `k_max_predict_steps_per_loop` = 4.
- `StressClient` rebuilds its `GameClient` with `*m_config.map` at every Welcome, which copies the whole map; the session passes a shared one. All clients live in the host's process, so these copies load the machine the host is measured on.

## Design

### Broadcast ticks

Stats and roster go out at a fixed distance after the common tick. Both distances are no multiple of 5, so with the default snapshot period neither falls on a snapshot tick, and they lie about 50 ticks from each other and from the common tick. Engineering choice.

| Count modulo 200 | Sent | Burst at 32 clients, headers included |
|---|---|---|
| 0 | spectators, markers, session info, match state, sim rules, redacted match states, and the snapshots | about 16 + 20 KB |
| 52 | stats | about 24 KB |
| 102 | roster | about 14 KB |

In `tick()`: the roster block uses its own condition in place of `convergent_tick`; the stats block uses its own in place of the literal modulo; the block with session info, match state and sim rules uses `convergent_tick` in place of its literal modulo. Sends on change, `m_stats_dirty` after `stageAgentStats` or a role change, the answer to a Hello and the order inside the tick stay as they are.
Each kind still goes out at least once in any 200 consecutive ticks.

### Stress client

- Ping: at the end of each loop, outside the `switch`, when the state is neither `k_connecting` nor `k_done` and `k_ping_interval` has passed. `m_last_ping` starts at `m_start_time - k_ping_interval`, so the first ping leaves in the loop that takes in the first Welcome. The ping code in `k_playing` goes.
- Steps: at most `k_max_predict_steps_per_loop` = 4 per loop, a constant of `stress_client.cpp` whose Doxygen says that it is the session's bound. The comment above the loop follows.
- Map: `m_client.emplace(m_config.map, ...)`.

### Light clients

`StressClientConfig::light` (default false) and the harness flag `--light`, which sets it on every client and is named in the harness's start line. A light client predicts only its own agent: every other agent is taken out of the world its `GameClient` is built from (after `mergeWelcomeWorld`) and out of the world given to `applySnapshot`. Everything else stays: it decodes every snapshot, acks, authors its actions, fires, respawns and counts as before. The host sees the same kinds and numbers of datagrams.
The cost of a stress client is its prediction: about 340 steps per second (100 Hz and a replay of about 12 ticks at 20 Hz) of a world with all agents. With its own agent alone that no longer grows with the number of clients. Contacts with other agents are not predicted; the snapshots correct them.
Without the flag nothing changes, so runs with 32 clients stay comparable.

### Harness

The `broadcast` mark of a "Longest" line is replaced by three, by the count modulo `k_roster_rebroadcast_ticks`: `broadcast` (0), `stats` and `roster` (the two offsets).

### Public API sketch

```cpp
// server/game_host.hpp

/// \brief The period of the convergent re-broadcasts (2 s at the 100 Hz sim): `tick()` sends
///   k_spectators, k_spawn_markers, k_session_info, k_match_state and k_sim_rules on every tick
///   whose count since construction (that tick included) is a multiple of this, the stats
///   k_stats_broadcast_offset_ticks and the roster k_roster_broadcast_offset_ticks after such a
///   multiple (the first ones on the ticks with those counts), so every one of the seven goes out
///   at least once in any window of this many consecutive ticks (...)
inline constexpr std::uint64_t k_roster_rebroadcast_ticks = 200;

/// \brief Ticks from a multiple of k_roster_rebroadcast_ticks to the tick that repeats the stats.
/// \detail Apart from the other broadcasts and, with a snapshot period of 5, from the snapshots, so
///   that no single tick sends them all.
inline constexpr std::uint64_t k_stats_broadcast_offset_ticks = 52;

/// \brief The same for the roster.
inline constexpr std::uint64_t k_roster_broadcast_offset_ticks = 102;
```

The rest of the first block (batches, sets, the record feed) keeps its text. Where the header speaks of "the cadence" for stats or roster (`stageAgentStats`, `setAgentRole`, `setLocalIdentity`, `setRecordFeed`, the class entries on delayed joiners), it must hold for the new ticks; "a tick on the cadence sends them once" becomes "a tick that repeats the stats anyway sends them once".

### Blast radius

`src/unbound/server/game_host.hpp`: 81 files include it directly (counted with grep; no Bazel ran for this plan). The coder adds `bazel query 'rdeps(//..., //src/unbound/server:game_host)' | wc -l` to the message of the commit. Its edit is one step. Five files: `game_host.{hpp,cpp}`, `stress_client.{hpp,cpp}` (the header only if the member's comment needs it), `stress_harness.cpp`. Under 80 turns.

### Derived data

The harness numbers of the branch end, as said under "Start condition". No wire format, snapshot version, game version or recording changes.

## Acceptance criteria

- Without `--light` the harness and the stress client take the same path as before step 1.
- With `--light`, pinned to four threads, a run with 64 clients has an average tick under 5 ms, and one with 128 clients keeps to its real-time duration within 10 %. If 128 does not, say so with the numbers; it is not a reason to stop.
- At 32 clients, three interleaved runs of each kind: `out` per client with `--light` is within 5 % of `out` without it (median, `t` >= 300), so that light runs stand for real ones.
- `GameHost::tick` has no modulo with `k_roster_rebroadcast_ticks` outside the definitions of the three conditions.
- In any 200 consecutive ticks each of the seven kinds goes to a joiner that is not delayed at least once.
- With a snapshot period of 5 no snapshot leaves on a tick that repeats the stats or the roster.
- The stress client sends pings before its first spawn and has no copy of the map.
- `static_assert`s beside the constants in `game_host.hpp` state that both offsets are below the period, not 0, and differ.

## Test contract

New, in the host's tests:

- With nothing changing, over several periods: the stats arrive exactly on the counts that are k_stats_broadcast_offset_ticks past a multiple, the roster on k_roster_broadcast_offset_ticks, the other five on the multiples. The same for the record feed. Use the constants, never their values.
- A change of the roster still sends it on the next tick, and staged stats go out once on the next tick, on and off the stats tick.
- A delayed joiner gets the roster on the roster tick and none of the stats.

Existing tests that count ticks of the cadence, for the tester to go through:

- `game_host_stage_test.cc`, `alignNextTick`: it means the stats tick.
- `game_host_test.cc`, `pumpPastCadence`: it waits for a roster batch and stays right by itself; the tests that then count other kinds need a look.
- `game_host_delay_stream_test.cc` and `game_host_spectators_test.cc`, `runPastCadence`: the common tick; tests that count a stats or a roster datagram in the ticks after it need a look, and those that place a switch "around the cadence" (the loop over `offset`) also cover the stats and the roster tick.
- `game_host_record_feed_test.cc` (one window of the period) and `replay_recording_smoke_test.cc` should pass unchanged.

Stress client (`stress_test.cc`): a light client joins a host with several others, plays, fires (the host sees its rounds) and applies snapshots; its own agent moves. With a 200 ms link, the round trip is known when the client first plays, seen as few late inputs at the host relative to `ticks_played`; no exact number. `NoPongMeansZeroRtt`, `PingRaisesMeasuredRtt` and `SentMessagesAreCountedByTypeAndInputsCarryTheAcks` must pass unchanged.

Smoke scenario: the existing `EightClientsConnectPlayAndRespawn`.

Not tested: the values of the offsets, bytes per tick.

## Playtest steps

None. Scores, names and colours still heal within two seconds after a loss, and nothing else is visible.

## Sequencing

1. `stress_client.{hpp,cpp}`, `stress_harness.cpp`: light clients. One commit. Build the harness (`-c opt`), keep a copy of the binary for the orchestrator at `/tmp/claude-1000/s/990714128015/scratchpad/final/light1`, and run the checks of the criteria.
2. `game_host.{hpp,cpp}`: the constants and the three conditions. One commit.
3. `stress_harness.cpp`: the three marks. One commit.
4. `stress_client.cpp`: ping, steps, map. One commit.

For the orchestrator at merge:

- `docs/status/network.md`, match state: "on the roster cadence" becomes "on the common two-second tick (`k_roster_rebroadcast_ticks`; the stats follow 52 ticks after it and the roster 102)".
- The new "after" runs, same settings as the ones before.

## Open questions

None.

## Ready checklist (planner)

- [x] Every constant in the API sketch has `\brief`; no new function.
- [x] Every number has a source: sizes from saved harness runs and the encoders, the offsets are an engineering choice; the bursts were computed from the sizes, not measured.
- [x] Every "Current state" claim is cited from code read for this plan (tree after NR-8a).
- [x] Geometric, manoeuvre or search premises: none.
- [x] Playtest steps: none.
- [x] No "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in by grep; the target count is the coder's.
