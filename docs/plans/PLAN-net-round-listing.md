# PLAN-net-round-listing: tell a client which rounds are in flight when it joins or missed events

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none; second half of piece NR-5 of `docs/plans/PLAN-RUNWAY-netcode-review.md`: finding L2 and the late-join note of B1 in `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). Needs `PLAN-net-viewer-rounds.md` and `PLAN-net-unordered-events.md` (NR-3) merged.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A joined client knows other players' rounds only from their fire events.
So a mortar shell already in the air when it joins is invisible to it, and still hurts.
And when the host drops a tick's events because the client's outbox is nearly full, a lost end leaves a round flying on that client.
After this plan the host sends one list of the live rounds in both cases, and the client brings its own list in line with it.

## Scope

- In:
  - one reliable, ordered message with every round the client rebuilds from events, as it is now;
  - sent after a join, after a reconnect, after a delayed spectator turns live, and after lost events;
  - the client adds rounds it does not know and ends rounds the list no longer holds;
  - the client keeps its known rounds when it gets its first body.
- Out:
  - lost explosions, sounds and melee swings are not sent again: they are over;
  - loss on the wire: the reliable stream and NR-3 deal with that;
  - own rounds: every snapshot corrects them;
  - recordings: the message is not recorded, since the client records the rounds it draws;
  - local play with simulated ping (ISSUE 26-08-04-07), a refused map change (ISSUE 26-12-11-06);
  - any change of the event format (NR-7).

## Current state

Read at `28b78dca0`. NR-1, NR-3 and `PLAN-net-viewer-rounds.md` land before this plan. What NR-3 brings is cited from its plan, not from code. **Read its merged code before step 2**; where names differ, follow the code. From NR-3:
- `k_game_events` payloads may be delivered early, ahead of anything still missing. An ordered payload is delivered only after everything sent ahead of it, events included (its decision 2).
- The reconstructor remembers an attach or end whose round is not tracked (`Unmatched`), for `k_remote_unmatched_event_retention`. An end of a tracked round is not remembered.
- At the first real agent id the session calls `forget_remote_entities(keep_unmatched = true)`, which calls `restartAs(id)`: it keeps the unmatched events and drops every tracked round.

- **Events.** `GameHost::tick` (`src/unbound/server/game_host.cpp:2870-2908`) queues the tick's `k_game_events` batches for every joiner that is not delayed. A joiner whose `outboxRoom()` is at most `k_event_outbox_reserve` (256 of 1024) gets none of them; `m_event_batches_shed` counts it. A `send` that is refused or throws loses events too.
- **Hello.** `onHello` (`:1805`) restarts the joiner's stream when the nonce is new (`restarts_stream`). The joiner then gets the events of later ticks only. `turnLive` (`:939`) does the same for a delayed spectator, ending with the reliable live sequence.
- **End of the tick.** For each joiner `restateLostState`, then `drainOutgoing` (`:3070`).
- **The reconstructor.** `RemoteProjectileReconstructor` (`src/unbound/client/remote_projectile_reconstructor.{hpp,cpp}`).
  - `ingest` turns a `k_fire` of another owner into a tracked round, seeded one tick before its fire tick. It does not check whether the id is already tracked.
  - `step` catches up from there with `stepProjectile`. Turret rounds of other players are tracked too.
  - `newRounds()` hands predictable rounds to `GameClient::addRemoteRounds`.
- **The session.** `client_session.cpp:1172` ingests a batch of the current map generation and calls `GameClient::endRound` for each end event of an own or remote agent-minted round.
  At a Welcome, `forget_remote_entities` (`:698`) makes a new reconstructor after a reconnect, a map change, **and at the first real agent id** (`:968`). A joiner gets its id at its first spawn, so everything known before it is lost there. A list sent at the Hello would be lost too.
- **Fire ticks lie in the past.** While the host's newest world is W, it accepts a shot of tick W - 19 or later (`actionPastLateWindow`) and makes its round at W + 1. The `FireEvent` carries the action's tick (`physics/world_step.cpp:567`, `:661`). So an event the host makes at tick U can name any tick from U - 20 to U.
- Thrown flags emit no fire event (`physics/flag_step.hpp:46`), and their rounds are in every snapshot.

## Design

### What the list carries: the round's state, not its fire event

An old fire event sent again would make the client fly the round again from its muzzle.
That is wrong for some rounds and slow for all:
- a round that bounced off or stuck to an agent, or met a deployable that is gone, cannot be flown again from the event, since the client has no past worlds;
- a grenade's countdown, a shockwave's hit list and its bounces are not in the event;
- `step` catches up at most 500 ticks in one call.

So the list holds each round's full present `ProjectileState`, coded as a world is coded. There is no round whose state it cannot carry.
The codec and its checks of hostile input exist (`serializeWorldState`, `deserializeWorldState`).

### Which rounds

`isReconstructedRound(round, viewer)`: `round.spawn.owner != viewer`, the id has no `k_flag_projectile_id_flag`, and `should_despawn` is false.
So: rounds of every other agent, beams, mines in flight, and turret rounds placed by others.
It stands beside `isRemoteAgentRound` in `unbound/kinematics/remote_round.hpp`. Host and client both use it.
A joiner without an id is listed with `k_unspawned_agent_id`.

A list is complete: a round it could hold and does not has ended. This is how missed ends are covered.

### When a missing round has ended

The client may only draw that conclusion for rounds old enough that the host must have made them before the list.
The rule exists: `actionPastLateWindow(fire_tick, T)` (`unbound/kinematics/late_window.hpp:21`), true for `fire_tick <= T - 20` ticks.
It is the server's own test for refusing an action as too late. So once the host's world is at T, no round with such a fire tick can still be made; one with tick T - 19 can.

The host makes the rule sufficient: after lost events it waits until `k_action_late_window_ticks` ticks have passed since the **last** tick whose events that joiner lost.
Then every round whose end was lost was made at T - 20 or before, so its fire tick is too, and the list decides it.
Every end after that was sent as an event.

### Host

`Joiner` gets `bool rounds_owed` and `std::optional<std::uint64_t> events_lost_at` (`m_ticks_since_start`).

| Event | Effect |
|---|---|
| Hello that restarts the stream, joiner not delayed | owed, `events_lost_at` reset |
| `turnLive` | owed, `events_lost_at` reset |
| A tick's events were not queued completely (shed, refused, threw), joiner not delayed | owed, `events_lost_at` = now |
| `changeMap` | not owed, reset |
| The joiner becomes delayed: in `turnDelayedWhereDue`, or by a Hello in `onHello`, one that keeps its stream included | not owed, reset |

New function `sendOwedRounds(Joiner&)`, called in the last joiner loop of `tick()`, before `restateLostState`, inside the same `try`. It does nothing unless all hold:
- owed and not delayed;
- `events_lost_at` is empty or at least `k_action_late_window_ticks` ticks ago;
- `outboxRoom() >= k_round_listing_min_room`.

Then it encodes the list from `m_server.state()`.
A list longer than `k_max_message_bytes` can never be sent: it is no longer owed; print one line once per host. At about 165 bytes per round that is over 400 rounds.
**Check the length before `reliable.send`.** A refused send counts in `refusedSends()`, and `restateLostState` answers that with the "network hiccup" line and a restate of everything.
If `reliable.send` takes the list, it is no longer owed; otherwise it stays owed for the next tick.
An empty list is sent too: it ends the rounds the client still has.
It is not part of `restateLostState`, which would print and send the "network hiccup" line.

By then the tick's own events are queued. The list is an ordered message, so the client has read every event it was sent for T and before when it reads the list.
A round fired in tick T may thus be known already. Only events made **after** T can have come early.

### Client

`RemoteProjectileReconstructor::adoptListing(rounds, tick)`:
1. A listed round that is not tracked and is not known to be over becomes a tracked round in the listed state, stepped to T. It counts as published, so an end event removes it at once and it never appears in `unseenEnded()`. It is drawn at its true place, never from the muzzle (no `CatchUpClock`), and keeps its listed `owner_team`.
   - In `Tracked`: `stepped_to` = T, `muzzle` = `spawn.origin`, `published` = true, `warp_decided` = true, `warped` = false. Without `warp_decided`, the next `step()` would treat it as a fresh shot: decide a warp and take the team from its own world.
   - Known to be over: an unmatched end is remembered for the id, or the reconstructor stopped tracking that id within `k_remote_unmatched_event_retention`. The second needs a new private map from id to the tick it was removed, filled wherever a tracked round is removed and pruned like the unmatched events. Without it, a round that ended just before a late list arrived would come back and never end.
   - An unmatched attach with a tick after T is applied to the new round, as NR-3 does for a late fire; an older one is already in the listed state and is dropped.
2. A tracked round that is listed stays as it is. One exception: it is listed as `k_attached`, and the tracked one sticks but is not attached or finished. It then takes the listed agent, offset and countdown, as `ingest` does for a `k_attach`.
3. A tracked round that is not listed, and for whose fire tick `actionPastLateWindow(fire tick, T)` holds, ends as by a `k_despawn` at T.
4. It returns the ids of 3, and the session calls `GameClient::endRound(id, T)` for them, under `if (client)` as for events: a client that has no world yet has no `GameClient`.

`ingest` does not change. A fire event read after the list was made after T, so its round is not in the list.

Session:
- `k_round_listing` is handled next to `k_game_events`; a list of another map generation is dropped by the same `acceptsGameEvents`.
- At a Welcome, `forget_remote_entities` runs only on `was_reconnect || was_map_change`. For `first_real_id` alone, call `remote_reconstructor.setLocalAgent(id)`. A new id owns no round yet, so nothing tracked can be its own. Fix the comment above it.
  - The other things `forget_remote_entities` clears (`led_explosions`, `own_blast_leads`, `kill_positions`, `remote_explosions`) then stay at the first spawn too. That is intended: the match goes on, and a blast on screen should finish.
  - `relist()` in the Welcome path stays. It hands all tracked rounds to the new `GameClient`.
- So NR-3's `restartAs` and the `keep_unmatched` parameter have no caller left. `setLocalAgent` replaces `restartAs`; delete both.
- `HeldGameEvents` does not need to know the list: it is ordered, so it comes after the Welcome of its world.

Everything else follows: `newRounds()` lists adopted rounds once they are stepped to the client's tick, and the prediction takes them.

### Message

`MessageType::k_round_listing`, the next free value, server to client, reliable and ordered (not among NR-3's unordered types).
New leaf `src/unbound/net/round_listing.{hpp,cpp}`, deps `:messages`, `//src/unbound/sync:serialization`, `//unbound/common:units`, `//unbound/state:projectile`, `//unbound/state:world`. No new package edge. The reconstructor's target gains `//unbound/kinematics:late_window` and `//unbound/kinematics:remote_round`, where it does not have them yet.
Every `switch` over `MessageType` without a default gets the case: `game_host.cpp:2311` (ignored), `stress_harness.cpp` (name). `isRecordedMessage` keeps returning false.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_round_listing_min_room` | 512 | `server/game_host.hpp` | engineering choice: half the outbox (1024), twice the shed limit, so a list is not sent into an outbox about to shed again |
| late window | `k_action_late_window_ticks` (20) | `unbound/state/controls.hpp` | exists |

Cost: at 32 players 11.3 live rounds on average (the `projs=` samples in `/ai/unbound/probes/netcode-review-1/run_32_60_0.txt`), at about 165 bytes each about 2 KB, once per join. No shedding occurred in any probe run.

### Public API sketch

`unbound/kinematics/remote_round.hpp`:

```cpp
/// \brief True iff a client seen as `viewer` rebuilds `round` from fire events, so a round listing
///   holds it: `round.spawn.owner != viewer`, its id is no flag round's
///   (k_flag_projectile_id_flag), and `round.live.should_despawn` is false. Pure.
[[nodiscard]] constexpr bool isReconstructedRound(ProjectileState const& round,
                                                  std::uint64_t viewer);
```

`src/unbound/net/round_listing.hpp`:

```cpp
/// \brief The rounds in flight at one tick that one client rebuilds from events.
struct RoundListing {
    std::uint32_t map_generation = 0;
    /// The world tick the states are of.
    TickPoint tick = tickFromNanos(0);
    std::vector<ProjectileState> rounds;
};

/// \brief A k_round_listing datagram: `u8 type | u32 map_generation (little-endian) |
///   serializeWorldState(w, SnapshotSections::k_projectiles)`, w being an empty WorldState with
///   `tick` and `rounds`.
[[nodiscard]] std::vector<std::byte> encodeRoundListing(RoundListing const& listing);

/// \brief The inverse of encodeRoundListing, for every field serializeWorldState writes of a
///   projectile.
/// \throws std::runtime_error on an empty datagram, another type byte, a truncated generation,
///   sections other than k_projectiles, a world with an agent, a flag or a rubber patch, and as
///   deserializeWorldState.
[[nodiscard]] RoundListing decodeRoundListing(std::vector<std::byte> const& datagram);
```

`unbound/kinematics/late_window.hpp`, one added sentence at `actionPastLateWindow`:

```cpp
/// \detail Also decides about a round listing (net/round_listing.hpp) of tick `world_tick`: a round
///   whose fire tick is `action_tick`, for which this is true and which the listing lacks, has
///   ended; for a younger one the server may have made the round after the listing.
```

`RemoteProjectileReconstructor`:

```cpp
/// \brief Takes over the server's rounds of `tick`: adds the unknown ones, ends the missing ones.
///   Returns the ids it ended, in tracked order.
/// \pre Every event the server sent this client for ticks up to `tick` was ingested before (the
///   listing is an ordered message). Violated: a round may be tracked twice.
/// \detail Listed and not tracked: tracked from now on in the listed state, stepped to `tick`. It
///   counts as published, gets no clock (drawn at its true state) and keeps its listed owner_team;
///   the next step() catches it up like any round, and newRounds() lists it by its usual rule. A
///   remembered k_attach with a tick after `tick` is applied to it. Not added: a round whose end
///   event was ingested, or that this object stopped tracking for any reason, less than
///   k_remote_unmatched_event_retention ago; one for which isReconstructedRound(round, local
///   agent) is false.
/// \detail Listed and tracked: unchanged, except that a round whose weapon sticks, that is listed
///   k_attached and is tracked neither attached nor finished, takes the listed attached agent,
///   offset and countdown as a k_attach would.
/// \detail Tracked, not listed, and actionPastLateWindow(its fire tick, `tick`): ended as by a
///   k_despawn at `tick`. A younger one stays.
/// \detail A `tick` below that of an earlier call changes nothing and returns nothing. reset()
///   forgets the earlier tick.
std::vector<std::uint64_t> adoptListing(std::span<ProjectileState const> rounds, TickPoint tick);

/// \brief From now on `local_agent_id` is the local agent: ingest ignores its k_fire events. Tracked
///   rounds and remembered events owned by it are dropped; all others, the round trip and every
///   output stay.
/// \detail For a client that learns its agent id while the same event stream and world go on.
void setLocalAgent(std::uint64_t local_agent_id);
```

`GameHost`, class Doxygen, new entry after "Game events":

```cpp
///   - Round listing: a joiner that is not delayed is sent one k_round_listing on its reliable
///     stream, with every round of state() for which isReconstructedRound(round, its agent id, or
///     k_unspawned_agent_id) holds, in world order, and state()'s tick (a) in the tick() after a
///     Hello that restarted its stream, (b) in the tick() that turns it live, (c) after a tick whose
///     k_game_events were not all queued for it, in the first tick() at least
///     k_action_late_window_ticks ticks after the last such tick. Each waits until its outbox has
///     k_round_listing_min_room free seqs, and several owed ones are one. It follows that tick's
///     event batches on the stream. A map change drops an owed one: the new world has no rounds.
///     One longer than k_max_message_bytes is not sent. It owes no k_network_hiccup_line.
```

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each row before the first build and puts the numbers into the first commit message. They do not change the plan.

| Header | Target | Direct dependents, counted in the BUILD files |
|---|---|---|
| `net/messages.hpp` (one enum value) | `//src/unbound/net:messages` | 135; step 1 only |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 69 |
| `client/remote_projectile_reconstructor.hpp` | same name | 12 |
| `kinematics/remote_round.hpp` | same name | a few, new with the plan before |

Size: 14 production files with BUILD files in `net`, `server`, `client`, `session`, `kinematics` and one line in the stress harness; about 80 coder turns. More than three modules, since a message needs a sender and a receiver; each one's change is small.

### Derived data

- Snapshot version, kernel hash, replays, maps, tables: unchanged. The message reuses the world layout and carries its version byte, so NR-6's raise covers it.
- Game version: cut at the branch end.

## Decisions taken for this plan

The developer delegated these; each is binding for the coder.

1. **State, not fire events.** The report suggests fire events. See "What the list carries".
2. **One message for the join and for lost events.** Same content, same handling.
3. **The host waits 20 ticks after the last lost event.** Without it the client would have to guess whether a young missing round has ended or is not yet made. A ghost thus lives at most until the outbox has recovered plus 0.2 s.
4. **Blasts are not repeated.** A late blast would show and sound at the wrong time.
5. **The reconstructor survives the first spawn.** Otherwise the list would have to be sent again there, and all rounds would vanish at the first spawn, as they do today.
6. **A list too long is dropped.** Over 400 rounds of others in flight is far beyond 64 players; splitting it would need a second rule for "complete".

## Acceptance criteria

1. A client that joins while a round of another agent is in flight has that round in `projectiles()` after its first list and one `step()`, at the server's position for that tick; for a round that has bounced, one that is attached, and one with a running countdown.
2. After a joiner lost a tick's events and its outbox recovered, its tracked rounds are the host's, and none stays that the host has ended.
3. A round made right after a list, with the oldest fire tick the host accepts, is not ended by that list.
4. `grep -n "first_real_id" src/unbound/session/client_session.cpp` shows no path from it to `forget_remote_entities`.
5. No list goes to a delayed joiner, and none is recorded or put into the record feed.
6. On a run without lost events, each joiner gets exactly one list per Hello that restarted its stream, and one per switch to live.
7. `isReconstructedRound` is defined once and used by the host and the reconstructor. The reconstructor judges fire ticks with `actionPastLateWindow` only.

## Test contract

Do not test: print texts, the value 512, private members, message sizes.

**1. `isReconstructedRound`** (`remote_round_test`): an agent's round and a turret round, owner the viewer and another; a flag round; `should_despawn` set; a viewer without an agent.

**2. `round_listing`** (new `net/round_listing_test`)
- Round trip: no rounds; one per motion (free, stuck, attached), a shockwave with hits and bounces, a round with a countdown and `left_map_at`; generation 0 and UINT32_MAX.
- Throws: empty, another type, cut at every length of a small list, other sections, a world with an agent, a flag, a rubber patch.

**3. The reconstructor** (`remote_projectile_reconstructor_test`)
- `adoptListing` with an unknown round equals, after `step`, a reconstructor that got its fire event in time, for a round in free flight.
- An unknown round listed after a bounce, attached, and with a countdown continues from the listed state as `stepProjectile` does.
- A known round is unchanged by a list that holds it. A known sticky round becomes attached by one that lists it attached.
- A missing round: exactly at the late window (ended and returned), one tick younger (kept), one tick older (ended).
- An end event before the list, for a round never tracked and for one tracked until then: the listed round is not added. The same for a round that `step` itself ended. An end event after the list: removed at once, not in `unseenEnded()`.
- An attach event before the list, for an untracked listed round: applied when its tick is after the list's, ignored when not.
- A `k_fire` after the list with a fire tick inside the late window: a new round.
- An older list after a newer one changes nothing. The local agent's rounds and flag rounds in a list are ignored.
- `setLocalAgent`: tracked rounds and remembered events of others stay; later fires of the new id are ignored. The `restartAs` cases go.

**4. The host** (new `server/round_listing_host_test`), over a loopback link
- Each of the class Doxygen's cases (a), (b), (c); the rounds and the tick equal the host's state; its place after the tick's events.
- A repeated Hello with the same nonce: no second list. A delayed joiner: none. A map change while owed: none.
- Lost events: a joiner that stops acking until its events are shed, with rounds ending meanwhile. No list while it is stalled, none sooner than the late window after the last shed tick, exactly one after it recovers.
  - Setup: shedding starts when at most 256 of the outbox's 1024 seqs are free, and a joiner that acks nothing is released `k_client_timeout_ticks` (500) ticks after its oldest unacked message. So its outbox must fill by more than 1.5 seqs per tick, and it must ack again before that. Fill it with several `postLocalChat` lines per tick, or with many shooting bots as in `game_host_live_events_test`; keep the live rounds under about 400, or the list is too long to be sent.
- No `k_network_hiccup_line` from a list alone.

**Smoke scenario** (loopback, a real `GameHost`, the client side built from the public parts): agents fire long-flying rounds; a client joins without a body, sees them, spawns, still sees them; its uplink then stalls until events are shed, and recovers before the host releases it (setup as in 4). At the end its rounds are the host's, and `GameClient::state()` holds no round the host has ended.

## Playtest steps

None. Every statement above is a test. No existing step is superseded.

## Sequencing

Needs `PLAN-net-viewer-rounds.md` and NR-3 merged. Not in parallel with a piece that touches `game_host.cpp`, `client_session.cpp` or the reconstructor. Each step builds and keeps the suite green.

1. **The message.** The enum value, the `switch` cases, `net/round_listing.{hpp,cpp}` with its target, `isReconstructedRound`. Nobody sends it.
2. **The reconstructor.** `adoptListing`, `setLocalAgent` and the memory of rounds it stopped tracking, with their Doxygen.
3. **The session.** Handle the message, call `endRound`, change the Welcome path, delete `restartAs` and `keep_unmatched`. With no sender yet, only the first spawn behaves differently: rounds stay.
4. **The host.** `rounds_owed`, `events_lost_at`, `sendOwedRounds`, the class Doxygen, the text at `gameEventBatchesShed` ("owes no restate" is no longer true: it owes a list).

For the orchestrator at the merge:
- `docs/status/network.md`: the reliable stream bullet (lost events, the list, the first spawn) and the message type range; `docs/MAP.md`: `net/round_listing.hpp`.
- Runway: L2 and the late join are done; NR-7 changes `k_game_events` only and leaves this message alone.

## Follow-ups

- ISSUE 26-12-11-06 (a refused map change or delay state) stays open. The list does not help there.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan, except what NR-3 and `PLAN-net-viewer-rounds.md` bring: that is cited from their plans, since neither is built.
- [x] No geometric or search premise; no probe needed.
- [x] Playtest steps: none.
- [x] Issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [ ] Blast radius: direct dependents counted, transitive counts missing (no Bazel during planning; the coder adds them).
- [x] Simulation invariants hold: `stepWorld` is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
