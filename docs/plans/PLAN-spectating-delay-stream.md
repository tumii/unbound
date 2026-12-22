# PLAN-spectating-delay-stream: the host sends delayed joiners the past instead of the live match

Status: ready
Branch: feature/spectating
Pair: high
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decisions D1, D2, D3, D16, D17.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

With `spectator_delay_s` above 0, a delayed joiner's connection carries nothing of the match younger than the delay, so a modified client has nothing to leak. It gets the ring's batches instead of snapshots, events, scores and players' chat. A joiner that stops being delayed is live within one tick.

## Scope

- In: `GameHost` only.
  - feeding a `DelayRing`;
  - withholding every live match message from delayed joiners;
  - sending them due batches;
  - switching a joiner in both directions.
- Out:
  - The client (L3). Until L3 lands, a delayed joiner's screen stands still. That needs a delay above 0, which no default sets.
  - The out-of-band overview queries, still live (L4).
  - `ServerInfoData`, which is public.

## Current state (read at 2bfd44427 on `feature/spectating`)

All in `src/unbound/server/game_host.cpp`.

- L1c gives `joinerDelayed`. L2a gives `DelayRing`, `encodeDelayState` and the message types.
- **What reaches a joiner about the match today:**

| Send | Where |
|---|---|
| Hello answer: session info, Welcome (flags, own agent), match state, sim rules, roster, spawn markers; on a new stream also all loadouts and the recent chat | `onHello`, 1505 |
| Snapshots | `sendSnapshotTo`, called in `tick` at 2614 |
| Game events, match events, summaries, poll state, hit confirm, damage taken | `tick`, 2490 to 2580 |
| Loadout changes | `tick`, 2425 to 2437 |
| Chat | `deliverChat`, 583 |
| Voice | `routeVoiceCall`, 853 |
| Roster batches, stats batches (`m_link->broadcast`) | 2633, 2669 |
| Spawn marker batches | 2651 |
| Session info, match state, sim rules (`broadcastAndFeed`) | 2332, called at the end of `tick` |
| Map change: session info, Welcome, loadouts, match state | `changeMap`, 1127 |
| Restates after a full outbox: loadouts, team, summaries | `restateLostState`, 1465 |

- **The record feed:** `feedRecord` (2328) queues while `m_record_feed_enabled`. `feedConvergent` (2344) and the block at 2484 return early when it is off. The feed holds everything of the match, including players' team chat.
- **Reliable stream** (`net/reliable_stream.hpp`): 1024 seqs per joiner, about 1163 bytes each. A joiner whose oldest payload stays unacked for `k_client_timeout_ticks` is released.
- **Measured** (`probes/spectating-3/`, BASE 2bfd44427, 32 players): 64 to 78 seqs per second, at most 13 seqs per batch, 59 to 78 KB/s.

## Design

1. **The ring.** `setSpectatorDelay(seconds)` with `seconds > 0` creates `DelayRing(seconds * 100 + k_delay_ring_slack_ticks)`; with 0 it destroys it. `k_delay_ring_slack_ticks = 1000` (10 s) is what a slow connection may fall behind before it skips.
   - The new ring is given the convergent group at once. Split `feedConvergent` so that the group can go to the ring alone: the record feed gets nothing extra.
   - `feedRecord` also calls `ring->observe`. Its callers' early returns become "neither consumer is on".
   - At the end of `tick`, after every feed of the tick, `ring->tick(state, presentation, m_map_generation)`.
   - One exception: `deliverChat` gives a player-typed line whose sender is on `k_spectator_team` to the record feed but not to the ring, because delayed spectators already got it live.
2. **The switch.** `Joiner::delayed` (bool) is the state everything below reads. `refreshDelay(joiner)` sets it from `joinerDelayed` and acts on a change. It runs for every joiner at the start of `tick` and right after `m_server.tick` (a rule or command may move a player), never per datagram.
   - Everything in this plan asks `joinerDelayed` and nothing else about who is delayed. Do not repeat its conditions or assume that a team pick ends the delay for good: the rule may get a time limit later (runway, piece L5), and `refreshDelay` then has to act on it with no change here.
   - **Not too often.** A joiner without an id may send team requests without a limit, and each switch to live costs a full Welcome. So a joiner switches to live at most once per `k_delay_live_switch_min_ticks = 100` (1 s); until then it stays delayed, and the next `refreshDelay` after that acts. The first switch of a joiner never waits, nor does one whose agent has a body in the world. A switch to delayed never waits.
   - **Every Welcome to a joiner while `Joiner::delayed` is set is the one point 3 describes** (no agents, no flags), whatever causes it. `applySpawnRequest` sends raw Welcomes with the live world at four places (1648, 1666, 1683, 1720 at 6a34b7824), also to a joiner that has not picked a team or whose request is refused. Build them through one helper that asks `Joiner::delayed`. A joiner that picks and spawns in one `poll` gets that Welcome with its new id, then the live sequence in the next `tick`.
   - A Hello that restarts the stream sets the state itself (point 3) and is no switch.
   - `starts_in_s` of every `k_delay_state{true}` is `ring->ticksUntilStart(delay)` in seconds, rounded up; with `false` it is 0.
   - **To delayed:** send `k_delay_state{true, delay_s}` reliably and clear `Joiner::next_batch`.
   - **To live:** send, all reliably and in this order: `k_delay_state{false, delay_s}`, session info, a full Welcome, match state, sim rules, all loadouts. Then reset the joiner's snapshot state as `changeMap` does (`last_acked_ns`, `sent`, `snapshots_sent`, `acked_at_produced`, `uplink_slack`, `last_poll`), and send it its spawn markers. The next cadence tick sends a full snapshot; the stats follow on their 2 s cadence.
3. **Hello.** `onHello` computes `delayed` first. A delayed joiner is answered with:
   - session info, as today;
   - a Welcome whose world has the tick and rules of the live state, but no agents and no flags;
   - the redacted match state (point 5) and the roster;
   - then `k_delay_state{true, delay_s}` reliably, with `next_batch` cleared.

   It gets no sim rules, spawn markers, loadouts or recent chat. A live joiner's answer is as today, and with a delay above 0 it is followed by `k_delay_state{false, delay_s}`.
4. **Withheld** while `delayed`: snapshots; game events; match events; summaries (none are owed either); poll state; hit confirms and damage; loadout changes; voice; stats; spawn markers; sim rules; and restates of loadouts and summaries. `changeMap` sends it session info and the redacted match state only.
   `m_link->broadcast` reaches every peer, so replace its uses for stats, match state and sim rules with a loop over live joiners.
5. **Still live** while `delayed`:
   - the roster, session info and `k_team_assigned`;
   - private lines (`deliverPrivateChat`, `sendServerLines`);
   - a chat line whose sender is on `k_spectator_team`, by today's `chatVisibleTo` rule;
   - the match state, redacted by `redactedMatchState`, for the team screen's mode, team counts and suit caps. Neither its content nor its arrival may tell when something happened, so it never goes out because the live one does. It is sent with the Hello answer, at a map change, on the tick that turns the joiner delayed, on a fixed cadence of host ticks, and when its own redacted bytes differ from the last ones sent to that joiner. Its `team_population` counts dead players too, since a bot's death would show in it otherwise.
6. **Sending.** At the end of `tick`, before the reliable streams are drained, for every delayed joiner:
   - without `next_batch`, take `ring->startFor(delay)`; nothing is due yet for a server younger than the delay;
   - when `next_batch` is older than `ring->oldest()`, set it to `oldest()`. That is a key, so the client's decoder restarts there;
   - send due batches from `next_batch` on, at most `k_delay_batches_per_tick = 2`, each only while `outboxRoom() > k_delay_outbox_reserve = 512`;
   - a batch larger than `k_max_message_bytes` is skipped; the client waits for the next key.

   A start is up to 5 s behind the delay (100 batches) and catches up in about 50 ticks. At the measured largest batch, 50 ticks could queue 1300 seqs, so it is the reserve that keeps room for chat and state.
7. **Hiccup line.** Withheld messages are not refusals: nothing in 4 may count in `refusedSends`.

### Public API sketch

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief How much longer than the delay the ring keeps the match, in ticks: what a slow
///   connection may fall behind before it skips to the oldest key held.
inline constexpr std::int64_t k_delay_ring_slack_ticks = 1000;
/// \brief The most k_delay_batch messages one tick queues for one delayed joiner.
inline constexpr int k_delay_batches_per_tick = 2;
/// \brief A delayed joiner gets no batch while its reliable outbox has at most this many free slots.
inline constexpr std::size_t k_delay_outbox_reserve = 512;
/// \brief Host ticks between two switches of one joiner from delayed to live.
inline constexpr std::uint64_t k_delay_live_switch_min_ticks = 100;

/// \brief `state` without what tells how the match stands: phase k_live, phase_ends_ns 0,
///   team_scores all 0, round_index 0, no zone owners, overtime k_none, empty shootout lines.
///   mode, queue, team_count, mode_changes, suit_cap_thirds and team_population are kept. Pure.
[[nodiscard]] MatchStateData redactedMatchState(MatchStateData state);
```

`setSpectatorDelay`'s Doxygen gains: "Above 0 the host records the match in a DelayRing from this call on." The class Doxygen gains this entry, which the tests are written from:

```text
///   - Delayed joiners (joinerDelayed): such a joiner receives nothing about the match younger than
///     spectatorDelay() seconds. It gets no snapshot part, k_game_events, k_match_event,
///     k_match_summary, k_poll_state, k_hit_confirm, k_damage_taken, k_agent_loadouts, k_voice_line,
///     k_stats_batch, k_spawn_markers_batch or k_sim_rules; its k_match_state is
///     redactedMatchState; every Welcome to it (to a Hello or a spawn request) holds no agents and
///     no flags. It gets
///     k_chat_line only for private server lines and for lines typed by an agent on
///     k_spectator_team that chatVisibleTo it. Roster, session info and k_team_assigned stay live.
///     In place of the rest it gets, reliably and in order, the k_delay_batch datagrams of the
///     DelayRing that are due at the delay, starting with a key batch, at most
///     k_delay_batches_per_tick per tick and only while its outbox has more than
///     k_delay_outbox_reserve free slots; one that fell behind the ring continues at its oldest key.
///     Lines typed by agents on k_spectator_team are not in the batches.
///   - Delay switch: k_delay_state goes out reliably after every answered Hello while
///     spectatorDelay() > 0, and on the tick() after joinerDelayed changed for a joiner. A joiner
///     that turned live by a switch less than k_delay_live_switch_min_ticks ago and was delayed
///     since stays delayed until that time has passed or its agent has a body. A joiner that turns
///     live gets, in this order on its reliable stream, k_delay_state{false}, k_session_info,
///     k_welcome with the live world, k_match_state, k_sim_rules and every loadout; its next
///     snapshot is full. With spectatorDelay() 0 no k_delay_state is ever sent.
///     Its starts_in_s is the whole seconds, rounded up, until the first batch is due.
```

### Blast radius

`//src/unbound/server:game_host`: 93 dependents. Files: `game_host.hpp`, `game_host.cpp`, `server/BUILD.bazel` (dep `:delay_ring`, `//src/unbound/net:delay_stream`). Three files, but the largest class of the server: about 100 to 130 coder turns.

### Derived data

None. With delay 0, every byte to every joiner is as before (criterion 1).

## Acceptance criteria

1. With `spectator_delay_s = 0`, no joiner receives a message it did not receive before, and the record feed is unchanged for any delay.
2. A delayed joiner receives none of the withheld types, over a match with kills, a flag grab, chat, a voice call, a vote, a map change and a phase flip.
3. Every batch a delayed joiner receives is at least the delay old. Decoded, the batches give the host's worlds of those ticks, starting with a key and without gaps on a link that acks.
4. Within one tick of a team pick, an admin login or `forceTeam`, the joiner gets the live sequence in the documented order, and a full snapshot on the next cadence tick. A joiner that alternates team picks and spectate requests gets the live sequence at most once per `k_delay_live_switch_min_ticks`, and no live match message in between while delayed.
5. Within one tick of `forceSpectate`, a live joiner gets `k_delay_state{true}` and no further live match message. Payloads already queued on its reliable stream may still arrive.
6. A delayed joiner that stops acking for less than the liveness timeout loses no private chat line, and afterwards continues with the next batch, or with a key if the ring moved on.
7. A map change reaches a delayed joiner in its batches, one delay later.
8. `bazel test //...` is green.

## Test contract

- **Withheld and kept types:** criterion 2, by collecting every message type each joiner receives. A live joiner in the same match gets them all.
- **Spawn requests while delayed:** without a team pick, reserve-only and not, and from a spectator with an id: every Welcome they bring has no agents and no flags. A pick and a spawn request sent together lead to a live joiner with its body, also right after an earlier switch.
- **Hello:** a delayed Hello's Welcome has no agents and no flags, and there is no recent chat. A Hello with delay 0 brings no `k_delay_state`.
- **Chat:** a player's all and team lines, a delayed spectator's own line, a line from an admin on the spectator team, and a private reply. Each arrives at once or only in a batch as documented, never both.
- **Switching:** Hello undecided, then a team pick; spectate, then `/admin`; `forceSpectate`, then `forceTeam`; a mode change to duel (nobody delayed). Check the order of the live sequence. An id-less joiner that alternates `k_join_team` and `k_spectate` every tick for 3 s: criterion 4's limit; ending on the pick, it is live once the interval has passed.
- **`redactedMatchState`:** each cleared field, each kept field.
- **Timing:** no batch one tick before the first is due; the first is a key. A server younger than the delay sends none, and its `starts_in_s` is within one second of when the first batch arrives.
- **Slow joiner:** criterion 6.
- **Record feed:** the same script with delay 0 and delay 2 gives equal `takeRecordFeed` results.
- **Smoke:** delay 2 s, a player and a spectator over `LoopbackLink` for 20 s with a kill and a map change; the spectator's batches, decoded, equal the host's worlds 2 s earlier; it then picks a team and gets a full live snapshot.
- **Must not be tested:** the four tuning constants' values, or batch sizes.

Use a delay of a few seconds in tests, not 60.

## Playtest steps

None here; until L3 a delayed client shows nothing. L3 carries the steps.

## Sequencing

1. The ring: created, fed and ticked, with nothing sent. `bazel test //src/unbound/server/...`.
2. `Joiner::delayed`, `refreshDelay`, `redactedMatchState`, `k_delay_state`, the switch sequences and the Hello answer.
3. Withholding: the table's rows, one after the other.
4. Sending batches.
5. `bazel test //...`.

Steps 2 to 4 leave delayed joiners without a picture; every default server has delay 0, so the tree stays green after each.
It needs L1c, L1d (`PLAN-spectating-delay-picks.md`, same file) and L2a merged. L1b only sets the value, so the order between them does not matter.

## Out of scope / follow-ups

- A joiner that picks a valid team and never spawns is live: the rule's gap, not this plan's (runway, piece L5).
- The roster stays live, so a delayed spectator sees at once who joins or leaves. Accepted: `ServerInfoData` tells any stranger the player count.
- A player with a body, and a dead one, still receives the whole live world (runway follow-up "Server-side knowledge").
- An outbox that overflows on a map change is ISSUE 26-12-11-06, unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function has `\brief`.
- [x] Numbers: 2 batches per tick is 10 times the stream's own rate of 20 per second; the reserve is half the outbox; the slack is 10 s, planner's choice.
- [x] Every "Current state" claim is cited from code read at 2bfd44427; L1c and L2a from their plans.
- [x] Probes `spectating-2` and `spectating-3` are cited with their BASE.
- [x] No playtest step.
- [x] New edges stay inside `server` and `server -> net`.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
