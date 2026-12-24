# PLAN-netcode-review-cleanup: the leftovers of the netcode review

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-12 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, section "Leftovers for the cleanup plan". Needs every other piece merged, `PLAN-net-datagram-tag.md` included.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**The boundary to the second plan:** nothing here changes what the stress harness measures (traffic, client load, tick time). What does is in `docs/plans/PLAN-netcode-review-cleanup-stress.md`, which starts only after the before-and-after harness runs of the branch end.

## Goal

The branch ends without loose threads: two client faults found by reading are fixed (a remote blast that can sound twice, remote players that stand still after a host restart during a map wait), a hostile server can no longer overflow the time of a game event in the client, and the tests and header texts the series left wrong are right.
The stress harness names its longest ticks, so the branch-end runs answer what the 8 to 14 ms ticks are, which matters for a Pi 5.

## Scope

- In: the rows marked "here" in the table below.
- Out: the rows marked otherwise, and any change of a wire format, a tuning number or the harness's traffic.

| # | Leftover | Decision |
|---|---|---|
| 1 | `full` parameter of `GameClient::applySnapshot`, and the word "lean" | Issue, text below. A public contract plus about 100 calls in about 23 test files; too large for this plan, and nothing is wrong at run time |
| 2 | Stress client: early ping, four steps per loop | Second plan |
| 3 | Flag that drops at tick 10 | Rule, not a fault, as far as reading shows ("The flag" below); here: one test |
| 4 | Comment in `client_uplink_acks_test.cc`; "Acks" in `client_session.hpp` | Here (tester; step 1) |
| 5 | ISSUE 26-12-24-00, ISSUE 26-12-24-03 | Here (steps 3, 4), both closed |
| 6 | `AReportCountsTheSameBeforeAndAfterTheSettleOfItsTick` | Here (tester; step 1) |
| 7 | No session test that another weapon's hit sends no `k_beam_hit` | Here (tester) |
| 8 | Unchecked `k_fire` tick | Here (step 2), in the decoder, which also covers the subtraction of two event times in `liveNetEventSounds`. The other times a server names (pong stamp, Welcome and snapshot ticks) sit in three other decoders: issue, text below |
| 9 | No client-thread test of a listing that ends a round | Here (tester) |
| 10 | Two rounds with one id after a match reset within 6 s | Dropped. Needs a reset within 6 s, the same launch number and late fires; the round still ends by itself, and only its picture is wrong |
| 11 | `entry_tables extract` | Here (step 5) |
| 12 | `ByteCodedPartsWithAChangedAgentDoNotRebuildTheTarget` | Here (tester deletes it). "lean" in the two other files goes with issue 1 |
| 13 | Inline comment in `encodeGameEventBatches` | Here (step 1) |
| 14 | `game_host.cpp`, "first sends, timeout resends, and the ack owed" | Dropped: that comment no longer exists |
| 15 | `game_host.hpp`, "Spawn refusal" | Here (step 1) |
| 16 | `AJoinerThatOnlyPingsTooOftenIsNotTimedOut` | Here (tester deletes it): `GameHost::poll` counts a ping as traffic before the ping limit is asked, so it cannot fail for its reason |
| 17 | The longest host tick | Here (step 6): the harness names it. No fix before it is named |
| 18 | The two-second broadcasts | Second plan |
| 19 | `entry_tables report`; the run with 128 clients | Orchestrator, at the branch end. Not for the coder |

### Issues the orchestrator files at merge

Two files, each with the day of filing and the next free number of that day (`ls docs/issues/*-<YY-MM-DD>-*` first; the datagram tag's follow-up may have taken one).

`docs/issues/nit-<YY-MM-DD>-<NN>-apply-snapshot-full-parameter.md`, with a `\todo ISSUE` line at `GameClient::applySnapshot`:

```
# GameClient::applySnapshot has a parameter that no caller needs

Area: client, tests
Where: `src/unbound/client/game_client.hpp` (`applySnapshot`), its callers `session/client_session.cpp`, `session/local_session.cpp`, `tests/stress/stress_client.cpp`, and about 23 test files

Every snapshot of the host is complete in its sections or marked incomplete, so in the game `full` is false only when `complete` is false.
The header still describes "lean" snapshots as a kind of their own, and about 100 test calls pass `full` by position, some for a lean and complete snapshot that no host sends.
The words "lean", "full snapshot" and "two-tier" in the comments of `game_client.hpp`, `client/BUILD.bazel`, `game_client_test.cc`, `net_session_test.cc`, `remote_thrown_flag_test.cc`, `serialization_test.cc`, `record_delta_test.cc` and `deployed_at_wire_test.cc` go with it.
Done when `applySnapshot` takes only `complete`, its header describes complete and incomplete snapshots, and the tests that named lean snapshots use incomplete ones or are gone.
```

`docs/issues/low-<YY-MM-DD>-<NN>-client-takes-server-times-unchecked.md`, with an `// ISSUE` line above the subtraction in the `k_pong` case and above `target_ns = world_ns + ...` in the `k_welcome` case of `client_session.cpp`:

```
# A server can overflow the client's arithmetic with a pong stamp or a world tick

Area: net, session
Where: `src/unbound/session/client_session.cpp` (`k_pong` case; `k_welcome` case, `target_ns`; `target_ns` after the handshake), `src/unbound/client/input_lead.cpp` (`anchoredLeadTargetNs`), `src/unbound/net/messages.cpp` (`decodePong`, `decodeWelcomeWorld`, `readSnapshotPartHeader`)

`decodePong` returns any 64-bit value, and the client subtracts it from its own clock.
The tick of a Welcome's world and the tick of a snapshot have no upper bound, and the client adds its lead to them.
A server that sends extreme values causes a signed overflow, which is undefined behaviour; an honest one never does.
Found by reading; not reproduced.
`decodeGameEvents` and `decodeRoundListing` show the check: a time outside [0, 2^62] ns throws, and the client drops the datagram.
Done when a pong stamp and the ticks of a Welcome and of a snapshot part outside that range are refused, with decoder tests at the bounds.
```

## Current state

- `src/unbound/session/client_session.cpp`: `lead_detonations` plays and leads every detonation of the reconstructor's last step; the `k_game_events` case plays the server's explosions through `liveNetEventSounds` and holds only the client's own ones in `own_blast_leads`. So a remote blast whose server event came first can sound again.
- Same file, `k_welcome` case: `held_epoch` is `joiner_link.stream_epoch` before `adoptWelcome`; `snapshot_intake.clear()` runs only for `was_reconnect`. A declared outage always starts a Hello episode with a new nonce, and only a Welcome of that nonce is adopted (`session/joiner_link.cpp`), so "the epoch changed" holds for every reconnect and also for a Hello of a map wait.
- `src/unbound/net/game_events.cpp`: `readTick` gives any 64-bit time in form 2; `RemoteProjectileReconstructor::ingest` subtracts one tick from it. `net/round_listing.cpp` refuses a tick outside [0, 2^62] ns.
- `tools/entry_tables/main.cpp`: `parseSeconds` uses `std::stod` and ignores what follows the number; `extract` with a start past the recording's end writes a corpus of 0 frames.
- `tests/stress/stress_harness.cpp`: one thread runs `host.poll(); host.tick();` and prints the average and the longest of the two together. The clients run as threads of the same process. No test target covers the harness.
- `GameHost::tick(WorldStepTiming*)` fills the simulation step's time; the step reads the clock with or without the pointer.

### The flag (leftover 3)

A `k_carried` flag leaves its holder only by a rule: the holder is missing or dead, its arm item is no longer the flag, a capture, a throw, a forced drop (shock or impulse grenade, overcharge), or a reset (going live, end of a round, map or mode change). Nothing in the kernel depends on tick 10 or on a joiner's spawn.
The likely cause is the test's world: a flag with a holder whose agent does not have `ArmItem::k_flag` in its arm leaves the hand in the first step and lies on the ground some ticks later. This was found by reading; the drop itself has not been reproduced.
The game never starts a world like that. A player can see only the intended rule: a carried flag goes home when the match goes live.
The test below asks the question again with a complete carry. If it fails, the tester reports it and the orchestrator files an issue; it is not fixed in this plan.

### The longest tick (leftover 17)

The longest tick in the saved outputs of earlier runs, on a busy machine (load average 11 to 28):

| Runs | Longest tick |
|---|---|
| 32 clients, 30 s (45 runs) | 4.3 to 16.5 ms; 8 ms or more in 22 of them |
| 32 clients, 60 s (2 runs) | 3.4 and 4.4 ms |
| 32 clients, 5 s (2 runs) | 2.4 and 5.1 ms |
| 12 clients | 1.0 to 3.1 ms |

The map load is not it: it is over before the loop starts.
The harness also prints the cost of one tick a second. The `t` of such a line is its loop index, one below the host's count of ticks. Of the 1431 lines with 32 clients, 276 (19 %) are snapshot ticks, but 7 of the 10 over 3 ms are, and 20 of the 28 over 2 ms.
The greatest of them, 12.7 ms, is the first broadcast, at count 200. That tick was printed in 17 runs: 1.6 to 12.7 ms, median 2.1, three times over 3 ms.
So the first suspect is the host's sending, which step 6 counts under `rest`. Two others stay open: the host's thread losing its CPU, to other programs or to the client threads of its own process that its sends wake; and a join, which count 200 cannot tell apart from the broadcast, since the last clients have only just got their bodies there.
The longest tick itself was seldom among the printed ones. Step 6 makes the harness say which it is.

## Design

No new dependency edge, no thread, no config key, no wire or file format change, no game version change.

### Step 1: texts

- `client_session.hpp`, "Acks": an iteration without a `k_inputs` acks no snapshot; an owed reliable ack goes with the bundles of its own payloads, and only when none is due as a `k_reliable` without entries.
- `game_host.hpp`, "Spawn refusal": "as for any request that passed the team-pick check and the player-place check".
- `beam_shots.hpp`, `settle`: the last sentence of its `\detail` becomes the one in the sketch.
- `net/fragment.hpp`, `k_transport_trailer_bytes`: the reserve is for the admission token or the host tag.
- `net/udp_channel.hpp`, `bytesSent` and `bytesReceived`: both counts survive a move of the channel.
- `net/game_events.cpp`: the inline comment in `encodeGameEventBatches` goes; the Doxygen of `putEntry` gets "The first entry of a message continues no shot, so an entry that moves to a new message is encoded again with `previous` null."

### Step 2: event times

`decodeGameEvents` throws for an entry whose time is outside [0, 2^62] ns, checked once on what `readTick` returns. The existing checks of the header tick and of the tick count stay: they keep the multiplication inside 64 bits.
The bound is a constant in the unnamed namespace of `game_events.cpp`, `std::int64_t{1} << 62`, as in `round_listing.cpp`: a time in it can be shifted by a tick, and two of them subtracted, without overflow. The encoder is unchanged. The simulation's clock starts at 0, so no recording holds a refused time.

### Step 3: one sound per blast (ISSUE 26-12-24-00)

- `k_game_events` case: hold every delivered `k_explosion` in `own_blast_leads`; the owner condition goes.
- `lead_detonations`, first loop: skip a detonation for which `own_blast_leads.tryLead(detonation.projectile_id, now_ns)` is false, before the sound and before `led_explosions.lead`. The second loop (visuals) is unchanged.
- The class keeps its name. Its Doxygen and the comment at the variable say what it now holds.
- Delete `docs/issues/nit-26-12-24-00-remote-blast-can-sound-twice.md` and its code line.

### Step 4: a restarted host (ISSUE 26-12-24-03)

`if (was_reconnect) snapshot_intake.clear();` becomes `if (joiner_link.stream_epoch != held_epoch) snapshot_intake.clear();`. The host forgets a joiner's acked ticks at the same Hello, so no baseline that is still in use is lost. The comment above it says: a new stream or a new generation restarts what the host knows of us.
Delete `docs/issues/low-26-12-24-03-client-ignores-a-restarted-host-after-a-map-wait.md` and its code lines.

### Step 5: `entry_tables extract`

- `parseSeconds`: nullopt unless `std::stod` used the whole text.
- `extract`: throws `std::runtime_error` ("the recording ends before second <start_s>") when `from` is later than `reader.end()`, before anything is written.
- The comment on top names it under exit code 1.

### Step 6: the harness names its longest ticks

Only `tests/stress/stress_harness.cpp`. For every loop pass, one `TickCost`:

```cpp
/// \brief What one pass of the host cost its thread. Times in ms.
struct TickCost {
    /// The host's count of ticks after this one: the loop index plus one.
    int count = 0;
    double wall = 0.0;
    /// Shares of `wall`: GameHost::poll, the simulation step, the rest of GameHost::tick.
    double poll = 0.0;
    double step = 0.0;
    double rest = 0.0;
    /// Time the thread ran on a CPU, and how often it was taken off one.
    double cpu = 0.0;
    long switched_out = 0;
    long page_faults = 0;
    std::size_t agents = 0;
    std::size_t joiners = 0;
    std::uint64_t bytes_sent = 0;
};
```

- `wall` stays the time from before `poll()` to after `tick()`, so "Avg tick" and "Max tick" keep their meaning. One more clock read lies between the two calls. `step` is `WorldStepTiming::total_ns`; `rest` is `wall - poll - step`.
- `cpu` from `clock_gettime(CLOCK_THREAD_CPUTIME_ID)`, `switched_out` (`ru_nivcsw`) and `page_faults` (`ru_minflt + ru_majflt`) from `getrusage(RUSAGE_THREAD)`, `bytes_sent` from `server_link.bytesSent()`: read before the first and after the last clock read.
- Keep the five passes with the greatest `wall`; count the passes over 2 ms, and those of them whose `cpu` is under half of `wall`.
- Print after the "Avg tick" line, longest first; `snapshot` when `count` is a multiple of the harness's snapshot period, `broadcast` when it is one of `k_roster_rebroadcast_ticks`:

```
Ticks over 2 ms: 14, of them 11 less than half on the CPU
Longest: count=200 wall=12.74 poll=0.05 step=0.31 rest=12.38 cpu=1.90 ms switched_out=3 faults=0 agents=32 joiners=32 sent=75.2 KB snapshot broadcast
```

The numbers in the example are made up; the format is what counts.

How the orchestrator reads it at the branch end: `cpu` under half of `wall` means the thread did not run, so the machine and not the host is the cause, and nothing is done. Otherwise the greatest of `poll`, `step` and `rest` with the marks names it: `rest` on a broadcast tick is what the second plan spreads; `poll` with `joiners` or `agents` still rising is a join; anything else becomes an issue with the printed line in it.

### Public API sketch

```cpp
// net/game_events.hpp

/// encodeGameEvents, second \detail:
/// \detail decodeGameEvents(encodeGameEvents(e)) == e, order included, for every event whose time
///   is within [0, 2^62] ns, whose fields its kind does not carry are zero (weapon k_none,
///   from_launch empty) and, for a k_despawn with from_launch, whose position is zero.

/// decodeGameEvents, added to its \throws list: an entry whose time is outside [0, 2^62] ns.

// server/beam_shots.hpp, settle(): the last sentence of its \detail
///   clientHit() may come before or after the settle() of its tick, except in the tick that judges
///   the shot: a report after that settle() is one for a shot not fired.

// session/sound_feed.hpp

/// \brief The round blasts a joined client has led itself (shown or sounded ahead of the server),
///   or whose server event already arrived, so each is led at most once.
class OwnBlastLeads;
///   hold(): "... (then nothing changes): a delivered server blast of any round."

// session/client_session.hpp
///   Own cues: ... Every delivered k_explosion, of any owner, is held in the client's
///   OwnBlastLeads.
///   Remote rounds: ... every detonation it reports is led as a sound at once, unless the server's
///   k_explosion of that round has already arrived ...
```

### Blast radius

Files that include the header directly (counted with grep; no Bazel ran for this plan). The coder adds `bazel query 'rdeps(//..., <target>)' | wc -l` for each to the message of the commit that changes it.

| Header | Direct includers | Kind of change |
|---|---|---|
| `src/unbound/server/game_host.hpp` | 81 | one Doxygen line |
| `src/unbound/net/game_events.hpp` | 68 | Doxygen |
| `src/unbound/session/sound_feed.hpp` | 16 | Doxygen |
| `src/unbound/session/client_session.hpp` | 12 | Doxygen |
| `src/unbound/server/beam_shots.hpp` | 6 | Doxygen |

No signature changes. About ten source files, all edits small; well under 150 turns.

### Derived data

None. No snapshot version, game version, kernel hash, map or table changes. Recordings stay readable.

## Acceptance criteria

- `decodeGameEvents` has one check of the entry's time, on the result of `readTick`, and its header names the bound.
- No detonation of the reconstructor makes a sound or a lead for a round whose `k_explosion` the client has already taken in.
- In the `k_welcome` case `snapshot_intake.clear()` runs exactly when the adopted Welcome brought another stream epoch. The call in `switch_match` stays.
- The two issue files are gone, and `python3 scripts/check_docs_refs.py --check` passes.
- `entry_tables extract` with `12,5` prints the usage and exits with 2; with a start past the recording's end it exits with 1 and leaves no output file.
- The harness prints the count of ticks over 2 ms and five "Longest" lines in the format above. The system reads for them lie outside the span that "Avg tick" and "Max tick" measure.
- The diff of `tests/stress/` touches `stress_harness.cpp` only.
- `game_events.cpp` has no comment inside `encodeGameEventBatches`.

## Test contract

New:

- **Event times** (`game_events_test.cc`): an entry at 0 and at 2^62 ns decodes; one at -1 ns and at 2^62 + 1 ns throws, for the ns form; a header tick below 0, and a tick count that reaches below 0, throw. A refused entry behind good ones refuses the whole message.
- **One sound per blast** (`client_map_wait_test.cc`, real client thread):
  - The round must blow up on the map itself: a disc a bot shoots at the ground, away from every agent. A round that meets an agent is hidden and reports no detonation, so the test could not fail. Do not copy the round of `AnEndBeforeASecondWelcomeOfTheSameMapStillEndsItsRound`, which is aimed at a bot.
  - The client must take in the fire and the explosion within one loop, before a reconstructor step. An explosion that comes a step earlier than its fire gives no detonation either. So the channel cuts both entries out of the bundles until it has seen both, then sends the two in one `k_reliable` bundle, seqs ascending.
  - Exactly one `k_explosion` sound with that round's id comes out of the sound queue, also after some hundred ms more. Control: the events arrive as they are sent, and it is one as well.
  - The tester runs the test once with the `tryLead` condition of step 3 taken out (not committed). It must then show two sounds; the commit message says so. If it shows one, the test does not reach the case: change it. If no setup reaches it, report that to the orchestrator.
- **Restarted host** (same file):
  1. The old host runs for at least 3 s after the client has connected and before the map change. Only this time counts: it sets the newest tick the client holds, and neither snapshots of the new map nor the wait after the change raise it. Note the old world's tick.
  2. A map change, its Welcomes held back until the client has sent a Hello of the wait.
  3. The held Welcomes are thrown away (the channel needs a call for that; `release()` sends them), and a new host takes over the same link: generation 0, as the client held before the change, configured with the new map's name (`k_new_map`), and an agent that moves.
  4. The client shows that agent moving while the new host's tick is still below the one noted in 1. Without the fix it cannot. Compare ticks, not wall time.

  A map change without a restart still ends in play (existing tests).
- **A listing that ends a round** (same file, a fixture of its own beside `LateJoinClientTest`): use the recipe of `session/round_listing_smoke_test.cc`. Losing the end events alone does not make the host send another listing: it does so only after it has shed events for a full outbox.
  1. The start world holds pairs of discs that meet in the air, as `addMeetingDiscs` there makes them, meeting every 10 ticks up to 500 ticks after the start. The disc of `LateJoinClientTest` does not fit: it hits nothing, and a round that ends on the map the client ends by itself.
  2. The client joins and shows discs that the host still has.
  3. The channel throws away everything the client sends, since both `k_inputs` and `k_reliable` carry acks. The downlink stays open. `postLocalChat` lines, 6 per tick, fill the outbox until `gameEventBatchesShed()` rises; then some ticks more, so that further pairs end. Assert that the client shows a disc the host no longer has.
  4. The uplink opens again, less than 5 s after it closed (`k_client_timeout_ticks`, else the host releases the client). The discs the host no longer has leave the view.
  5. The number of Hellos is the same as before the stall: a Hello would make the client forget every round, and the test would prove nothing.
- **No report for other weapons** (`client_session_test.cc`, beside `BeamHitReportSmokeTest`): the same scene with a non-beam arm weapon that hits the host's ego sends no `k_beam_hit`, seen at the host's channel. The hit must be shown by the host's own events.
- **A full carry stays** (`snapshot_viewer_rounds_test.cc` or `game_server_flag_presence_test.cc`): a starting world in which the host's agent holds the enemy flag completely, with the values `GameServer::stageFlagCarry` sets; a joiner joins and spawns; the flag is carried by that agent in every tick of some hundred ticks in roam.
- **extract** (`entry_tables_cli_test.py`): numbers with characters left over (`12,5`, `1s`, `1 2`) print the usage. The start past the end has no test, since no recording is committed; the reviewer reads it.

Existing, changed by the tester:

- `game_events_test.cc`: `TicksRisingEqualFallingAndExtremeRoundTrip`, `TimesOnBeforeAndBetweenTheTicksRoundTrip` and `DecodeBoundsTheHeaderTickAndTheTicksBeforeIt` round-trip negative and extreme times; they keep the times inside the bound and expect a throw for the others. Tests that only encode stay.
- `beam_shots_test.cc`: `AReportCountsTheSameBeforeAndAfterTheSettleOfItsTick` becomes `AReportInTheTickBeforeItsShotIsJudgedCountsBeforeOrAfterSettle`.
- `client_uplink_acks_test.cc`, above `ASpectatorNamesSnapshotsOfTheNewMapAfterAMapChange`: "The Welcome of a map change comes twice, plain and reliable; without a body no spawn Welcome follows."
- Deleted: `ByteCodedPartsWithAChangedAgentDoNotRebuildTheTarget` with its comment (`snapshot_baselines_test.cc`; drop an include or dependency it alone used) and `AJoinerThatOnlyPingsTooOftenIsNotTimedOut` (`game_host_peer_limits_test.cc`).

Smoke scenario: the restarted host above, through `runClientThread` and a UDP channel.

Not tested: the harness's output, the retention time of a held blast, the wording of error messages.

## Playtest steps

None. The orchestrator changes the held step P-NET-60 of the runway: under "Wrong", "the same blast sounds twice" replaces "the same blast often sounds twice (now and then is ISSUE 26-12-24-00)".

## Sequencing

One commit per step; each builds alone and leaves the branch green, except step 2, whose named tests fail until the tester has changed them. The steps do not depend on each other. Edit all headers of a step before building, since `game_host.hpp` rebuilds much.

1. Texts: `client_session.hpp`, `game_host.hpp`, `beam_shots.hpp`, `net/fragment.hpp`, `net/udp_channel.hpp`, `net/game_events.cpp`.
2. Event times: `net/game_events.{hpp,cpp}`.
3. One sound per blast: `client_session.{hpp,cpp}`, `sound_feed.hpp`; closes 26-12-24-00.
4. Restarted host: `client_session.cpp`; closes 26-12-24-03.
5. `tools/entry_tables/main.cpp`.
6. `tests/stress/stress_harness.cpp`. Check it with one short local run (`bazel run -c opt //tests/stress:stress_harness -- --clients 4 --duration 10`) and put its new lines into the commit message.

For the orchestrator at merge:

- File the two issues above with their code links. Do not file the second follow-up of `PLAN-net-datagram-tag.md` (a host that restarts during a map wait): it is ISSUE 26-12-24-03, which step 4 closes.
- Change P-NET-60.
- `docs/status/presentation.md` names `OwnBlastLeads` for own blasts only: add that a remote blast is not sounded again once the server's event has come.
- `docs/status/network.md`, snapshots: "the session also clears it on reconnect" becomes "the session also clears it on every Welcome of a new stream (a reconnect, or a Hello of a map wait)".
- The branch-end runs come after this plan and before the second one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new public function).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (tree after NR-8a; NR-8b touches the transport and may move lines).
- [x] Geometric, manoeuvre or search premises: none. The tick-10 drop and both issues are from reading, not from a run.
- [x] Playtest steps hold only what a human must see: none new.
- [x] Issue IDs exist or are named as "next free"; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in by grep; the target counts are the coder's, since no Bazel command could run while this was written.
