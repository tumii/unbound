# PLAN-net-unordered-events: a lost packet holds back only itself

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none. Runway `PLAN-RUNWAY-netcode-review.md`, piece NR-3; finding F1 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`.
Concept sources: none (transport; no design row is touched).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a joined client, one lost datagram today holds back every later shot, blast, hit confirm and damage cue until the resend arrives. After this plan those messages are used the moment they arrive, and only the lost one is late. This is the first goal of the runway: smooth fights under loss.

The entry layout on the wire does not change. The simulation does not change.

## Scope

In:
- The joined client's `ReliableStream` returns whole `k_game_events`, `k_hit_confirm` and `k_damage_taken` payloads on arrival, exactly once. Every other message stays in strict send order.
- Every client consumer that needs a fire before its end copes with the other order: `RemoteProjectileReconstructor` (live) and `ReplayRoundQueue` (replays, live buffer, kill-cam).
- Batches of a world the client does not hold yet wait for its Welcome instead of being dropped.
- The stress harness prints how many payloads came early.

Out, do not add:
- Selective acks, loss detection, resend timing (NR-4, `PLAN-net-selective-acks.md`).
- A second copy of an event batch on lossy links (decision 9).
- Unordered delivery on the host. Its receive half stays ordered.
- A changed event encoding (NR-7), `net/game_events.hpp`, `net/reliable_bundle.hpp`, `net/messages.hpp`.
- `docs/plans/PLAN-hit-cue-lane.md`. This plan resolves it: its confirms and damage cues no longer wait. The orchestrator deletes it at merge. The coder's branch does not touch it.
- ISSUE 26-12-11-09 (the predicted hit cue can repeat after a replay). It stays open; it is about prediction, not transport.

## Current state

Read at `28b78dca0`. `feature/physics-exact` changes no file in `net`, `client`, `session` or `tests/stress`, and in `server` only adds a test, so these names hold after the merge of `main`.

- `src/unbound/net/reliable_stream.{hpp,cpp}`: `onBundle` applies the ack, buffers every entry in `m_reorder_buffer`, then runs the in-order entries through `takeInOrder`. A gap holds everything behind it.
- Chunks: `send` cuts a payload larger than one chunk; every chunk but the last has `more`. Seen alone, the last chunk looks like a whole payload.
- Live event batches are never chunked: `GameHost` cuts them to `k_live_game_events_max_bytes`, which is `k_reliable_chunk_bytes` (`net/game_events.hpp`).
- `src/unbound/session/joiner_link.cpp` `joinedClientReliableConfig()` is the stream config of the joined session and of the stress client. The host uses its own `hostJoinerStreamConfig()`.
- `src/unbound/session/client_session.cpp`: a receive loop unwraps the bundles into `datagrams`, then a dispatch loop calls `replay.clientMessage(datagram)` and switches on the type.
- `k_game_events` there: dropped when `acceptsGameEvents` says the map generation differs, else fed to `remote_reconstructor.ingest`, `remote_explosions.ingest`, `liveNetEventSounds`, `own_blast_leads.hold` and `client->endRound`.
- `RemoteProjectileReconstructor::ingest`: an attach or end for an untracked id is ignored. If the fire then came later, the round would fly on with no end. Ends for untracked ids are normal, not a sign of loss: an explosive round ends with a `k_explosion` and a `k_despawn` of the same id, and a round that ended by itself in the reconstructor still gets its server events.
- `GameClient::endRound` does not protect against a late fire: `applySnapshot` forgets the entry at the first snapshot at or after the end tick. So the guard belongs in the reconstructor.
- `ReplayRoundQueue::addEvents` ignores an end read before its fire.
- `GameHost::changeMap` sends session info and Welcome plainly and through the stream, and relies on the order "old batches, Welcome, new batches". `turnLive` queues `k_delay_state{false}`, session info and Welcome, then batches follow.
- Host ticks without an ack: a joiner whose oldest unacked seq was first sent more than `k_client_timeout_ticks` (500) ago is released.

Consumers that need no change, each read for this plan:

| Consumer | Why order does not matter |
|---|---|
| `RemoteExplosionFeed` | One blast per id, needs no fire. |
| `liveNetEventSounds`, `LedExplosions` | One sound per event. A late fire still sounds. |
| `own_blast_leads`, `client->endRound` | Keyed by id; an unknown id does nothing. |
| `k_hit_confirm`, `k_damage_taken` | Each message stands alone. |
| Kill feed, scoreboard | Use ordered messages. |
| Round ledger | Takes `presentedProjectiles()`, `unseenEnded()` and own rounds, not events. |
| `replay/round_backfill`, `replay/highlights`, `replay/playtest_facts`, `playbackSoundEvents` | Whole-file maps, counts, or one sound per event. |
| `fatalShotTime` (`session_feed`) | A fire recorded after its death falls back to the death time, as today for a lost fire (ISSUE 26-10-11-05). |
| Delayed spool | Fed by `k_delay_batch`, which stays ordered. |
| Host recordings | Come from the record feed, not from a stream. |
| Stress client | Counts events. |

What the report leaves out, and this plan covers: the last-chunk ambiguity, batches that overtake a Welcome, a watcher going live, `ReplayRoundQueue`, and flag round ids that repeat (decision 5).

Measured (report, BASE `d9eb06fec`, `/ai/unbound/probes/netcode-review-1/hol_1.txt` to `hol_4.txt`; `ubd_drop`, 12 clients, 25 s). Event batches held behind a gap:

| Ping / jitter / loss | Held | Mean hold | p95 |
|---|---|---|---|
| 60 / 5 / 1 % | 8.6 % | 57 ms | 50 ms |
| 60 / 5 / 3 % | 22.1 % | 66 ms | 90 ms |
| 120 / 10 / 1 % | 14.4 % | 87 ms | 110 ms |
| 120 / 10 / 3 % | 36.5 % | 100 ms | 160 ms |

## Design

### Decisions

1. **Unordered types: exactly `k_game_events`, `k_hit_confirm`, `k_damage_taken`.** Reason: each is complete in itself or its consumers cope (table above and decision 5). Welcome, session info, match, chat, verdict, loadout and delay messages build on each other and stay ordered.
2. **An unordered payload is only ever early, never late.** An ordered payload is delivered only when every lower seq has arrived. So no ordered message overtakes an event that was sent before it. Only events can overtake ordered messages. The plain (unreliable) Welcome of a map change can overtake old batches, as today.
3. **The stream stays payload-agnostic.** `ReliableStreamConfig::unordered` is a function pointer, null by default. Only `joinedClientReliableConfig()` sets it. The host keeps an ordered receive half, so a hostile client gains nothing.
4. **A chunked payload ends with an empty entry without `more`; every data chunk has `more`.** So a non-empty entry without `more` is always a whole payload. Cost: one more seq per chunked payload. The entry layout is unchanged, and an old receiver would reassemble it correctly.
5. **The reconstructor remembers ends and attaches that came before their fire.** A late fire is not dropped: it plays as fire, attach and end of one batch would, so its sound, trail or beam is not lost. A remembered event counts only when its tick is at or after the fire's tick.
   - Agent round ids never repeat in a world (`GameServer` seeds each new body from the agent's round counter, agent ids are never reused). Deployable ids only grow.
   - Flag round ids do repeat: `GameServer::resetFlags` restarts `launches` at a match reset, with no map change. The tick rule covers this.
   - Lifetime 6 s: the host releases a joiner after 5 s without an ack (`k_client_timeout_ticks`), plus 1 s for the last copy's way. A fire cannot come later.
   - Cost: about 310 ends per second at 32 players, so below 2000 small entries.
6. **If the blast was already on screen when the fire comes, nothing flies after it.** "Already on screen" means a `step()` ran between the two. Such a round gets no warp clock and reports no detonation. Its trail comes through `unseenEnded()`.
7. **Batches of a newer map generation, or that arrive while delayed, are held until the Welcome.** Without this they would be lost for good, because their seq already counts as received. They are recorded when they are dispatched, so they land in the new map's recording.
8. **Recordings keep arrival order.** Nothing is sorted. `ReplayRoundQueue` becomes independent of the order instead.
9. **No second copy of a batch on lossy links.** Only the lost batch itself still waits about one round trip. A copy costs bytes exactly where the link is bad. Judge it again after NR-7 makes events smaller.
10. **No stale rule for confirms.** A late confirm is still true, so it plays when it arrives.

### Modules and files

| File | Change |
|---|---|
| `src/unbound/net/reliable_stream.{hpp,cpp}` | `unordered`, delivery on arrival, the closing entry, `earlyDeliveredCount` |
| `src/unbound/net/unordered_delivery.hpp` (new, header only), `net/BUILD.bazel` | `deliversOnArrival` |
| `src/unbound/client/remote_projectile_reconstructor.{hpp,cpp}` | memory of unmatched events, `restartAs` |
| `src/unbound/session/replay_rounds.{hpp,cpp}` | an end may be read before its fire |
| `src/unbound/session/held_game_events.{hpp,cpp}` (new), `session/BUILD.bazel` | held batches |
| `src/unbound/session/joiner_link.{hpp,cpp}` | sets `unordered`; its Doxygen names it |
| `src/unbound/session/client_session.{hpp,cpp}` | holds and releases batches; `restartAs`; thread-contract text |
| `tests/stress/traffic_tally.{hpp,cpp}`, `stress_client.cpp`, `stress_harness.cpp` | one printed line |

New BUILD targets: `//src/unbound/net:unordered_delivery` (dep `:messages`) and `//src/unbound/session:held_game_events` (no first-party deps). `session:joiner_link` gains the first, `session:client_session` the second. Module edges `session -> net` exist already. No new edge, no thread, no config key, no format change.

### Receive half of the stream

`onBundle`, after the ack, takes the entries one by one in bundle order. For entry `e`, with `d` = `deliveredSeq()` as the earlier entries of this bundle left it:

1. `e.seq <= d`, or `e.seq` is buffered or already delivered early: duplicate, dropped.
2. `e.seq - d > receive_window`: dropped.
3. `e.seq == d + 1`: taken in order. Then every directly following seq is taken: a buffered entry through `takeInOrder`, an early-delivered seq by only advancing `deliveredSeq`.
4. Else, if `unordered` is set, `e` is not empty, has no `more`, and `unordered(e.bytes)` is true: the payload is returned now and its seq is noted in a `std::set<std::uint64_t>` (`m_delivered_early`). It uses no reorder bytes, so the byte cap does not apply.
5. Else it is buffered, if it fits `max_reorder_bytes`.

If a seq in `m_delivered_early` is reached while a chunked payload is unfinished (only a broken peer does this), the unfinished payload is thrown away and `m_discarding` ends. Buffer and set together never hold more than `receive_window` seqs.

The ack stays cumulative in this plan: an early seq is acked when the gap before it fills.

### Late fire in the reconstructor

`ingest` keeps a private map from round id to `Unmatched{optional attach event, optional end tick, tick of the first note, step count when the first end was noted}`. An attach noted earlier does not set that step count.

- An attach, despawn or explosion with no tracked round is noted, unless its owner is the local agent. The earliest end tick wins; the first attach wins.
- A `k_fire` that starts tracking a round looks the id up and removes the entry. Remembered events with a tick before the fire's are ignored. The others are applied by the code paths that handle them today, attach first, then the end.
- If the end was noted before the latest `step()`, the tracked round is marked `ended_before_fire`. `advance` then adds nothing to `m_detonations` or `m_leadable` for it, and `decide_warp` returns null.
- `step(now_tick)` drops a whole entry whose first note is `k_remote_unmatched_event_retention` or longer ago. (The fire was sent before or with every other event of its round, so the first note is the right start.) An entry noted before the first `step()` counts from that step. If `now_tick` is below an entry's noted tick (the client was rebuilt at an earlier tick), the entry's noted tick becomes `now_tick`.

`forget_remote_entities` in the session takes a `bool keep_unmatched`. It is true only when `first_real_id` is the only reason (no reconnect, no map change): the stream goes on, so an end may already be here while its fire is not. Then it calls `restartAs(joiner_link.local_id)`. In every other case, `start_delay` included, it builds a new reconstructor as today.

### Held batches in the session

The dispatch loop becomes a loop over a `std::deque` that pops the front. In this order, inside the existing `try`:

1. The existing check that drops plain match messages while delayed.
2. For `k_game_events`: `held_events.hold(datagram, decodeGameEventsMapGeneration(datagram), joiner_link.map_generation, delay.delayed)`. When it returns true, go on with the next datagram.
3. `replay.clientMessage(datagram)` and the switch, as today.

After a `k_welcome` was dispatched, adopted or not, and `delay.delayed` is false: put `held_events.take(joiner_link.map_generation)` at the front of the deque, in order. "Adopted or not" matters: the stream's copy of a Welcome already adopted from the plain copy must still release. The release waits for the Welcome, not for `k_delay_state{false}`, because the Welcome may rebuild the reconstructor.

`held_events.clear()` runs where the receive loop calls `reliable.reset(epoch)`.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_remote_unmatched_event_retention` | 6 s | 5 s host release + 1 s way; `remote_projectile_reconstructor.hpp` |
| `k_held_game_event_batches` | 256 | about 2.5 s at one batch per tick, longer than a map load plus a resend; `held_game_events.hpp` |

### Public API sketch

`net/unordered_delivery.hpp`:

```cpp
/// \brief Whether a joined client may use the whole reliable payload `payload` before the payloads
///   sent ahead of it have arrived.
/// \detail True iff its first byte is k_game_events, k_hit_confirm or k_damage_taken. False for an
///   empty payload and for every other first byte, unknown ones included. Never throws. Pure.
[[nodiscard]] inline bool deliversOnArrival(std::span<std::byte const> payload);
```

`net/reliable_stream.hpp`, last field of `ReliableStreamConfig`, and the changed class contract:

```cpp
    /// \brief Which whole payloads onBundle returns on arrival, ahead of missing earlier ones.
    ///   Null (the default): none, every payload is returned in send order.
    /// \pre Does not throw, and gives the same answer for the same bytes.
    /// \detail Asked only for a non-empty entry without `more` that arrives out of order.
    bool (*unordered)(std::span<std::byte const>) = nullptr;

    /// \brief Queue one payload for reliable delivery to the peer.
    /// \detail The payload takes chunkCount(payload.size()) consecutive seqs. One that fits a chunk
    ///   (max_bundle_bytes - k_reliable_single_payload_overhead_bytes bytes) is one entry without
    ///   `more`. A larger one is cut into chunks of that size, the last holding the rest, all
    ///   flagged `more`, followed by one empty entry without `more` that closes it. So a non-empty
    ///   entry without `more` is always a whole payload. Returns false, queueing nothing and
    ///   counting one in refusedSends, when payload.size() > max_payload_bytes or outboxRoom() is
    ///   below that count.
    bool send(std::vector<std::byte> payload);

    /// \brief The seqs a payload of `payload_bytes` takes: 1 when it fits one chunk (0 bytes
    ///   included), else ceil(payload_bytes / chunk) + 1. Pure.
    [[nodiscard]] std::size_t chunkCount(std::size_t payload_bytes) const;

    /// \brief Ingest one k_reliable datagram; returns the payloads it made deliverable.
    /// \detail Epoch and ack: (existing text, unchanged).
    ///   Then each entry, in bundle order, each judged against the state the earlier ones left:
    ///   - at or below deliveredSeq, buffered already, or returned early already: a duplicate,
    ///     dropped;
    ///   - more than receive_window past deliveredSeq: dropped;
    ///   - deliveredSeq + 1: taken in order, and with it every directly following seq that is
    ///     buffered or was returned early. A payload that was returned early is not returned again;
    ///   - any other seq: when ReliableStreamConfig::unordered is set and true for its bytes, and it
    ///     is non-empty and without `more`, its payload is returned at once and its seq remembered.
    ///     It takes no reorder bytes. Otherwise it is buffered, unless that would push the buffered
    ///     bytes past max_reorder_bytes: then it is dropped.
    ///   The result lists the payloads in the order they became deliverable. Every payload is
    ///   returned at most once. Payloads `unordered` does not name are returned in send order among
    ///   themselves, and none is returned before a payload sent ahead of it, of either kind. With
    ///   `unordered` null, or with no gap, the result is in send order.
    ///   A chunked payload is returned when its last entry is taken in order. (Oversized payloads
    ///   and the ack debt: existing text, unchanged.) A seq returned early that is reached while a
    ///   chunked payload is unfinished discards that unfinished payload; only a broken peer sends
    ///   such a sequence.
    /// \throws std::runtime_error as decodeReliableBundle; a bundle that throws changes nothing.
    [[nodiscard]] std::vector<std::vector<std::byte>> onBundle(
        std::vector<std::byte> const& datagram);

    /// \brief Payloads onBundle returned ahead of a missing earlier seq, since construction (reset
    ///   keeps the count).
    [[nodiscard]] std::uint64_t earlyDeliveredCount() const;
```

`deliveredSeq()` keeps its meaning: every seq up to it has arrived. It does not count early ones past a gap. `reorderedCount()` and `reorderedBytes()` count buffered entries only. `reset()` also forgets the early seqs. The class text "delivered whole in strict send order" gains "except those `unordered` names".

`session/joiner_link.hpp`: the Doxygen of `joinedClientReliableConfig` gains "`unordered` is deliversOnArrival (net/unordered_delivery.hpp)".

`client/remote_projectile_reconstructor.hpp`:

```cpp
/// \brief How long an end or attach event whose k_fire has not arrived is remembered. (Reason: 5 s
///   until the host releases a joiner that acks nothing, plus 1 s for the last copy's way.)
inline constexpr NanosecondI64 k_remote_unmatched_event_retention = 6'000'000'000 * ns;

    // ingest, new \detail:
    /// \detail Order: events of one round may arrive in any order, over several calls. A k_attach,
    ///   k_despawn or k_explosion for an id that is not tracked, and whose owner is not the local
    ///   agent, is remembered (the earliest end tick, the first attach). A later k_fire that starts
    ///   tracking that id applies the remembered events whose tick is at or after the fire's own
    ///   tick, attach first, exactly as if they followed the k_fire in its batch; earlier ones are
    ///   dropped (an id may repeat after a match reset). Each is used once.
    /// \detail When a step() ran between the end event and its k_fire, the round's blast may already
    ///   be drawn: the round then gets no clock (clocks()) and is in neither detonations() nor
    ///   leadableDetonations(). It still leaves its trail through unseenEnded(), or, a beam kind,
    ///   shows with its linger in projectiles().
    /// \detail The remembered events of a round are dropped together by the first step() whose
    ///   now_tick is k_remote_unmatched_event_retention or more after the now_tick of the latest
    ///   step() before the first of them was ingested (after the next step()'s when there was none).

    /// \brief reset(), then ignores the shots of `local_agent_id` instead, but keeps the remembered
    ///   events of rounds whose k_fire has not arrived (ingest).
    /// \detail For a client that learns its agent id while the same event stream and world go on.
    ///   Remembered events owned by `local_agent_id` are dropped. The round trip stays, as with
    ///   reset().
    void restartAs(std::uint64_t local_agent_id);
```

`reset()` also forgets every remembered event.

Existing Doxygen that becomes wrong is changed in the same step: `ingest` ("A `k_attach` for an untracked id ... is ignored"), and `step`, `clocks()`, `detonations()` and `leadableDetonations()`, which each name the exception for a round whose end came before its `k_fire` with a `step()` between.

`session/replay_rounds.hpp`, `addEvents`: replace "an end event before its fire is read, or with tick < T0, is ignored" and the beam part accordingly:

```cpp
    /// \detail Order: an end event (k_despawn, k_explosion) may be read before its fire. One whose
    ///   id is no remembered fire is kept, the first read per id. When a fire with that id is read
    ///   and the kept end's tick is at or after the fire's tick, the result is as if the end had
    ///   been read right after the fire; else the kept end is dropped. For a remembered round an end
    ///   with tick < T0 is ignored, and a second end is ignored.
```

`takeDue` also forgets kept ends whose tick lies more than `k_trail_history_retention_ns` before `tick`. `reset()` forgets them all.

`session/held_game_events.hpp`:

```cpp
/// \brief The most batches HeldGameEvents keeps.
inline constexpr std::size_t k_held_game_event_batches = 256;

/// \brief Event batches that arrived before the Welcome of the world they belong to. Not
///   thread-safe.
class HeldGameEvents {
   public:
    /// \brief Takes `batch` when the client cannot use it yet; returns whether it did.
    /// \param batch_generation The batch's map generation.
    /// \param held_generation The map generation the client holds.
    /// \param delayed Whether the client watches the delayed match.
    /// \detail True when `batch_generation` is newer than `held_generation` (the signed 32-bit
    ///   difference is above 0, so it holds across the wrap), or when they are equal and `delayed`
    ///   is true. False otherwise: the caller handles the batch now. With k_held_game_event_batches
    ///   batches kept, a further one is dropped and the result is still true.
    bool hold(std::vector<std::byte> const& batch, std::uint32_t batch_generation,
              std::uint32_t held_generation, bool delayed);

    /// \brief Removes and returns, in arrival order, the kept batches of `generation`; drops older
    ///   ones and keeps newer ones.
    [[nodiscard]] std::vector<std::vector<std::byte>> take(std::uint32_t generation);

    /// \brief Drops everything kept.
    void clear();

    /// \brief How many batches are kept.
    [[nodiscard]] std::size_t size() const;
};
```

`tests/stress`: `TrafficTally::reliable_early` (summed rise of `earlyDeliveredCount` across each unwrap, added up by the merge) and one printed line directly after `Reliable host to clients: ...`:

```
Reliable early deliveries: early=<n> share=<early / payloads delivered from bundles, 3 decimals>
```

The denominator is the sum of `inner_by_type[*].messages`; 0 of 0 prints `0.000`.

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for the four targets first and puts the numbers into the message of the first commit. Counts by `grep` at `28b78dca0`:

| Header | Files that include it | BUILD lines naming its target |
|---|---|---|
| `net/reliable_stream.hpp` | 49, mostly server, net and session tests | 48 |
| `client/remote_projectile_reconstructor.hpp` | 14 | 12 |
| `session/joiner_link.hpp` | 8 | 6 |
| `session/replay_rounds.hpp` | 3 | 2 |

No header the whole tree includes is touched (`net/messages.hpp`, `net/game_events.hpp` stay as they are). `reliable_stream.hpp` changes in one step only.

Size: 15 files in `src` (2 BUILD files and 3 new files among them), 4 in `tests/stress`; modules `net`, `client`, `session`; about 120 turns. That is a little above the file guideline. It is not split, because turning delivery on without the consumers would lose rounds. The sequencing makes every step before the last one a no-op in the running game instead.

### Derived data

None. Snapshot version, kernel hash, replay format, hold tables and maps are untouched. The game version is cut once, at the branch end.

## Acceptance criteria

1. With `unordered` null, `onBundle` returns every payload in send order, chunked ones included.
2. With `joinedClientReliableConfig()`, a `k_game_events`, `k_hit_confirm` or `k_damage_taken` payload behind a missing seq is in the result of the `onBundle` call that brings it, and in no later result.
3. No payload of another type is ever returned before a payload sent ahead of it.
4. `hostJoinerStreamConfig()` in `game_host.cpp` does not set `unordered`.
5. A `k_fire` that arrives after its `k_despawn` or `k_explosion` never leaves a round flying: after the next `step()` at or past the end tick the round is not in `projectiles()` (non-beam), or is frozen for the linger (beam).
6. A batch of the next map generation that arrives before its Welcome is used after that Welcome. It is passed to `replay.clientMessage` only then, so it is never in the old map's recording.
7. `ReplayRoundQueue` gives the same `takeDue` and `applyGhosts` results for fire-then-end and end-then-fire.
8. The stress harness, run as in "Sequencing" step 7 at 120 ms / 10 ms / 3 %, prints `early=` above 0, `refused=0 events_shed=0`, and an `entries/seq` between 1.20 and 1.38 (baseline 1.29; this plan does not change resending). The numbers stand in the message of the last commit.
9. `docs/plans/PLAN-hit-cue-lane.md`, `net/messages.hpp`, `net/game_events.hpp` and `net/reliable_bundle.hpp` are not in the diff.

## Test contract

`deliversOnArrival`: true for an encoded message of each of the three types; false for an empty span, for a Welcome, a chat line, a match event, a delay state and a delay batch, and for an unknown byte (0xFE).

`ReliableStream`, receiver built with a predicate:
- Gap, then an unordered payload: returned at once; `deliveredSeq` unchanged; `reorderedCount` unchanged; `earlyDeliveredCount` rises by one.
- The gap fills: the missing payload is returned, the early one is not returned again, `deliveredSeq` passes both.
- Duplicates of an early seq, before and after the gap fills: nothing returned; an ack is still made due.
- Mixed: seqs 2 (ordered type) and 3 (unordered) with 1 missing: 3 at once, then 1, 2 when 1 arrives.
- Several entries in one bundle, with and without the gap filled in the middle of the bundle: order as documented.
- Window: at `receive_window` past `deliveredSeq` accepted, one further dropped, also for unordered payloads.
- Byte cap: a full reorder buffer does not stop an unordered payload.
- Chunks: the entry sequence `send` produces (data chunks with `more`, one empty closing entry); any out-of-order arrival of them returns the payload once and whole; a chunk whose bytes start with an unordered type byte is never returned early.
- An empty payload out of order is buffered, not returned early.
- Broken peer: an early seq inside an unfinished chunked payload: the unfinished payload is never returned, the next payload is.
- Epoch: a foreign bundle returns nothing and counts no early delivery. `reset()` forgets early seqs: the same seq number is taken again afterwards.
- Loss run: two streams, seeded 30 % loss and reordering, mixed types: every payload exactly once; for each payload of an ordered type, everything sent before it was returned before it.
- `chunkCount` at 0, 1, one chunk, one chunk + 1, two chunks, two chunks + 1: 1, 1, 1, 3, 3, 4.

Existing tests that change with decision 4: `ReliableStreamChunkTest.ChunkCountIsOneUpToAChunkThenOnePerStartedChunk`, `ASendTakesChunkCountSeqsAndEveryChunkButTheLastIsFlaggedMore`, `APayloadIsAcceptedWhenItsChunksFitTheRoomAndRefusedWholeOtherwise`, and any reassembly test that counts entries.

`RemoteProjectileReconstructor`:
- End (each of the two kinds) in one call, fire in the next, with no `step` between: same outputs after the next `step` as fire and end in one batch.
- The same with a `step` between: no clock for the id, not in `detonations()` or `leadableDetonations()`, listed in `unseenEnded()`; for a beam kind, in `projectiles()` until its linger ends.
- Attach before fire: the round rides the agent as fire and attach in one batch do. Attach, end, then fire: ended.
- Remembered end with a tick before the fire's tick: ignored, the round flies. Equal tick: applied.
- An end owned by the local agent is not remembered: after `restartAs` with another id, a fire with that round id flies.
- Retention: one tick below `k_remote_unmatched_event_retention` after the noting step the end still applies; at it, the round flies.
- `reset()` forgets, `restartAs()` keeps remembered events, forgets tracked rounds, and ignores the new local agent's fires.
- A remembered end is used once: after it ended one round, a second fire with the same id flies.

`ReplayRoundQueue`: end-then-fire equals fire-then-end for a beam and for a ghosted round, also over two `addEvents` calls; kept end older than the fire dropped; second end ignored; retention through `takeDue`; `reset`. `AnEndReadBeforeItsFireIsIgnored` changes its expectation.

`HeldGameEvents`: older, equal and newer generation, each with `delayed` false and true; the wrap (`0xFFFFFFFF` held, `0` arriving is newer); order kept; `take` with older, equal and newer batches inside; the capacity edge (256 kept, the 257th dropped but reported as taken); `clear`.

`joinedClientReliableConfig`: `unordered` is set, and answers as `deliversOnArrival` for one message of each kind.

Smoke scenario (in `session`, whose tests already use the host, the stream and the client): a `GameHost` with two fighting bots and one client stream with `joinedClientReliableConfig()` over a `LoopbackLink` with 10 % loss (as in `GameHostLiveEventsSmokeTest`, whose client keeps the default, ordered config). Every fire the host produced arrives exactly once. Feeding the arriving batches to a reconstructor and stepping it leaves no round in `projectiles()` once every round's end has arrived and one linger has passed. A session-level scenario: over a lossy link with a map change (`client_map_wait_test.cc` has the rig), shots fired right after the change are seen by the joined client.

Not to be tested: the internal containers, the two constants' values, log text, exact early counts.

## Playtest steps

- P-NET-60 (free at `28b78dca0`; other plans of this series claim P-NET-58) Shots of others on a lossy link. Machine or shell A: `./play --host`, config `bots = 7`, `game_mode = tdm`, map `drop`. B: `./play --connect 127.0.0.1` after `sudo tc qdisc add dev lo root netem delay 60ms 5ms loss 3%` (undo: `sudo tc qdisc del dev lo root`). Watch and fight for 5 minutes as B.
  Correct: the others' shots, trails, blasts and sounds come in a steady rhythm; now and then a single shot is late or shows only its trail; your hit sound follows each hit.
  Wrong: several blasts or hit sounds burst out together after a pause; a round flies on after its blast; a round hangs in the air or flies through the map; the same blast sounds twice; after a map change no remote shots appear.

Supersedes no step.

## Sequencing

Each step builds and leaves the game unchanged until step 6.

1. `session/replay_rounds`: ends before fires.
2. `client/remote_projectile_reconstructor`: remembered events, `restartAs`, retention. Then `forget_remote_entities(keep_unmatched)` in `client_session.cpp`.
3. `session/held_game_events.{hpp,cpp}` with its BUILD target; then the deque loop, `hold`, `take` and `clear` in `client_session.cpp`; the thread-contract text in `client_session.hpp`.
4. `net/reliable_stream`: the closing entry and `chunkCount`; per-entry `onBundle`; `unordered`; `earlyDeliveredCount`. The default stays null.
5. `tests/stress`: tally field, merge, printed line.
6. `net/unordered_delivery.hpp` with its BUILD target; `joinedClientReliableConfig()` sets it. This turns the feature on.
7. Measure, when the orchestrator says the machine is free (4 jobs at most, `.bazelrc.local`):
   ```sh
   bazel build //tests/stress:stress_harness //maps:ubd_drop
   bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients 12 --duration 25 --port 7941 --ping 120 --jitter 10 --loss 3
   bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients 12 --duration 25 --port 7941 --ping 60 --jitter 5 --loss 1
   ```
   Sanity line: `entries/seq` is the report's 1.29 and 1.06, within 0.09 and 0.03, because this plan does not change resending. If it is not, stop and report: either the harness setup differs from the report's or step 4 changed the send half.
   Expected `share`: near the held shares of "Current state" (0.37 and 0.09). They are not equal by definition, since `share` also counts confirms and damage and divides by all payloads. If `early=0`, the predicate is not installed in the stress client's stream; fix that. Any other value above 0 passes.

Not in parallel with NR-4 (same files), nor with the plans of this series that touch `client_session.cpp` or the reconstructor: `PLAN-net-peer-cap.md`, `PLAN-net-input-lead-raise.md`, `PLAN-net-round-listing.md`, `PLAN-net-viewer-rounds.md`. Parallel with NR-1 is fine.

Follow-ups, not in this plan: the second copy of a batch (decision 9), judged after NR-7.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan (no library behaviour is relied on).
- [x] Geometric, manoeuvre or search premises: none. The held shares come from `probes/netcode-review-1/`, BASE `d9eb06fec`. No probe ran for this plan; step 7 measures.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in from `grep`; the `rdeps` counts are the coder's first command; the plan is a little over the file guideline, with the reason.
- [x] Simulation invariants hold: no kernel code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
