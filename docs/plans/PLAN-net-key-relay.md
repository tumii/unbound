# PLAN-net-key-relay: tell clients about key changes before the next snapshot

Status: draft (decided: not built; no coder reads this as a task. Complete and without open questions: `ready` starts it. "When to reopen" names the measurement that would change the decision)
Branch: its own `feature/net-key-relay`
Pair: high
Backlog source: none; finding F3 of `docs/reports/2026-12-22-netcode-review.md`. The probe sources and outputs named below under `probes/` are only in the developer's checkout, since git ignores them; the results the plan needs are in "Probe result". What it needs is on `main`: the beam counter (called NR-11 below) and the compact datagrams (NR-8).
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Decision: not built

The report's rule for F3 was: replay with key changes known 5 ticks earlier, and drop the idea if the 95th percentile at 150 ms does not fall by about a third. With every change known at once it falls by 56 %. But a player gets a mix: some changes known at once, some 4 ticks later. That falls by 25 %, and by 29, 19 and 21 % in the three recordings. **What the player would get misses the rule**, and the cost is not small either. The two sides:

| Gain, an upper bound, measured before exact contact physics | |
|---|---|
| 95th percentile of the remote position error, 150 ms ahead (about 100 ms ping) | 0.222 to 0.166 m |
| the same, 100 ms ahead (about 50 ms ping) | 0.076 to 0.050 m |
| median, 150 ms ahead | 1 mm before and after |
| remotes within 10 cm, 150 ms ahead | 89 to 92 % |
| mean error, 150 ms ahead, worked out from the printed percentiles | about 4.2 to 3.4 cm |

A body is 0.6, 1.0 or 1.4 m wide. A mean of 8 mm less error changes the result of about one beam shot in 100, at most.

| Cost, lower bounds (see "Wire format" and "Cost") | |
|---|---|
| Downlink per client at 32 players | 0.7 KB/s, 3 % of about 23 KB/s; 1.3 KB/s if players change keys 5 times a second |
| Client | 5 to 11 ms of CPU a second, 0.5 to 1.1 % of a core |
| Host | nothing worth naming; 42 more reliable seqs a second per joiner |
| Code | a message, a watcher in the host, and a second way to step an agent inside `GameClient`, its most delicate class; about 20 source files |

The bytes alone would be acceptable. The lasting cost is the second stepping path, for a gain no player can point at. None of the runway's goals needs it.

**When to reopen.** Both must hold:
1. Prediction error costs hits: NR-11's line has at least 200 client hits (`both + client_only`) below 50 ms and 200 at 100 to 199 ms, and the share of `client_only` is at least 15 percentage points higher in the second group. At 200 hits each the difference is known to about 10 points. By NR-11's estimate that takes about 5 hours of play per group, summed over the players.
2. This relay would win them back: `net-key-relay-1`, repeated on recordings of the game version of that day, shows a fall of at least a third for the mix at 150 ms.

The first alone does not reopen it: the relay removes only a quarter of the error. If the developer wants the piece anyway, his word sets the status to `ready`, and step 6 still drops it when the real client gains too little.

## Goal

A client predicts other players with the keys and the view of the newest snapshot. A key change reaches it with the next snapshot, up to 40 ms later than it could.
After this plan the host sends the change in the tick it happens, and the client steps that one player again from there. Remote players stand slightly closer to where the server has them.

## Scope

- In:
  - a new reliable message `k_held_changes`: which agents changed their movement keys in a tick, with the new levels and the view;
  - the host sends it on ticks without a snapshot;
  - `GameClient::applyHeldChanges`: the change takes effect at its own tick;
  - both users of `GameClient` on a wire apply it: the joined client and the stress client;
  - a program that measures the drawn error of remote players in the real client.
- Out:
  - view changes without a key change, jumps, dashes, shots, fire and melee keys, the laser;
  - any change to `stepWorld`, to snapshots, to `RemoteCorrections`, to how a shot is judged;
  - the delayed stream and recordings;
  - local play with a simulated ping (`session/local_session.cpp`): it gets no such message.

## Probe result

`net-key-relay-1`, output and source in `/ai/unbound/probes/net-key-relay-1/`, `BASE` `e553d1e7d`, three playtest recordings of 120 s. Its sanity checks hold.
Fall of the 95th percentile at 150 ms. A = applied from the present on, B = from the change's own tick. 5 = all changes of the first 5 ticks after the snapshot known; mix = 0 to 4 ticks known in equal parts, which is what a player gets.

| | base | A5 | B5 | A mix | B mix |
|---|---|---|---|---|---|
| recording 1 | 0.333 m | 5.0 % | 56.1 % | 0.5 % | 28.7 % |
| recording 2 | 0.212 m | 3.6 % | 47.2 % | 0.0 % | 19.0 % |
| recording 3 | 0.136 m | 1.4 % | 48.7 % | 0.0 % | 20.6 % |
| pooled | 0.222 m | 5.7 % | 55.9 % | 1.1 % | 25.3 % |

- Hence variant B. Variant A, the report's proposal, gains nothing.
- It is an upper bound: the probe chose each change's tick by the best fit, it stepped the whole world again and not one agent, and it did not look at the easing of the drawn body.
- It ran on game version 2650C. The branch has exact contact physics since (2652C), so the percentages are not measured for today's simulation. Step 6 would measure them.
- Key changes: 1.7, 2.6 and 3.0 per agent and second, 2.4 pooled; the report says 3.4. **All are lower bounds:** they compare worlds 50 ms apart, so a shorter tap and a second change within 50 ms are not seen.

## Current state

Read in the tree after NR-7. NR-11 and NR-8 come first; where a name differs, follow the merged code.

- **Prediction of remotes.** `GameClient::buildInput` (`client/game_client.cpp`) gives every agent but the local one the view, laser bit and `look.held` of its own state. `predict()` and the replay in `applySnapshot` both use it. `step()` writes the controls it used back into `look`, so a tick's result names the controls of that tick.
- **History.** `m_history` holds the agents and rounds of every predicted tick. After `applySnapshot` for tick S it holds `(S, now]`, not S itself. It is empty instead when it lacked S and the call was lean or incomplete, or was full while other agents' rounds were held. An agent that an incomplete snapshot does not cover is replayed like the others when the history held it at S. When not, it is replayed from its present and then set back, so its frames do not fit its state.
- **Session.** `session/client_session.cpp`: the messages of a loop are dispatched, then the newest snapshot is applied (`apply_authoritative`), then the client predicts. `RemoteCorrections::onReconcile` gets the positions around `applySnapshot`; the drawn body slides from the old to the new position with a half-life of 31 ms.
- **Host.** `GameHost::tick` sends each tick's `k_game_events` to every joiner that is not delayed and has more than `k_event_outbox_reserve` free outbox slots. A snapshot goes out when `m_ticks_since_start % m_snapshot_period_ticks == 0` (every 5th tick).
- **Delivery.** `deliversOnArrival` (`net/unordered_delivery.hpp`) lists the reliable messages a client may use ahead of a gap.
- **Recordings.** `isRecordedMessage` is a list of what is kept, so a new message type stays out of files without a change.
- **What the snapshot already tells.** Every joiner gets every agent, enemies included, with exact position, velocity, view and all held levels, fire and melee too (`putLook`). Only the aim point and two drain remainders are blanked (`publicAgentView`). ISSUE 26-12-22-30 describes that undetected enemies are sent.
- **Real client under test.** `LoopbackHarness` (`tests/loopback/`) runs `runHostThread` and any number of `runClientThread` behind an impaired relay. `view(0)` is the host's own view: `host.state()` without easing. `view(i)` is what client i draws, easing included. `play()` drives a player with the scene grammar.
- **What a step writes beside the body.** A step of the whole world also changes an agent through things that move nobody: `resolveFlagTouches` puts a grabbed flag into `live.arm`, the marker pass writes `look.laser_mark` of every agent. A carried flag whose holder's arm is not `k_flag` is dropped by the next step (`advanceFlags`). `setAgentLoadout` writes `spawn.loadout` into `state()` only, not into the history.
- **Agent record.** `serializeWorldState` with `k_agents_only` writes every field of an agent but `spawn.loadout`. `PlayerState` has no `operator==`. `client -> sync` is not an allowed edge (`docs/MAP.md`); `net -> sync` is.
- **Stress harness.** Its clients circle and change few keys, so it says nothing about this gain.

## Design

### Decisions

Made by the planner without asking the developer, who can overturn each. The same holds for "not built" above.

1. **A message of its own, not an entry of `k_game_events`.** All forms of the event head are in use, client recordings keep that message, and 67 files include its header. A message of its own costs about 5 bytes more per tick with a change, 0.2 KB/s, and touches no reader of events.
2. **On the reliable stream.** It rides in the tick's bundle for 2 bytes. A datagram of its own would cost 28 bytes of headers and the token. The price: a lost one is sent again, usually after the next snapshot made it useless. At 1 to 3 % loss that is under 30 B/s.
3. **Not sent on snapshot ticks.** The snapshot of that tick carries the same levels. This saves a fifth. If that snapshot is lost, the change waits for the next one, as today.
4. **Only movement levels start and fill an entry.** Fire and melee are left out: they move nobody, and the shot has its own event. So nobody learns of a pulled trigger sooner than today.
5. **The view comes along.** The walking and thrust direction follow it, and the probe relayed it.
6. **One agent is stepped alone, and only when that is exact.** The client first repeats the agent's old path alone and compares the whole agent, not only its place. If that does not give the kept history, something else acted on the agent (a push, a blast, a rope to another agent, a flag it grabbed). Then its present stays as it is until the next snapshot. This doubles the steps and needs no list of special cases. Two fields are not compared but kept as they are, because a lone step cannot know them: `look.laser_mark` and `spawn.loadout`.
7. **The host's work per tick is one comparison per agent**, and the message is encoded once for all joiners. So a joiner also gets its own agent's entry and ignores it.

### What a client may learn from it

Nothing that the snapshot of the same 50 ms does not tell: the same fields, of the same agents, to the same joiners, up to 40 ms earlier. If snapshots ever hide agents (ISSUE 26-12-22-30), this message needs the same filter; the class Doxygen of `GameHost` says so.

| Receiver | Gets it |
|---|---|
| Joiner with a body, dead, or watching live | yes; for a watcher every agent is a remote |
| New joiner | yes, from its Hello on. Before its Welcome it has another map generation and drops them; the first snapshot has all levels |
| Delayed joiner | no: the host skips it, and its client drops one that is still on its way |
| Joiner that turns live | from the next tick on |
| Host recording, delay ring, client recording | no. They hold whole worlds. A client's own recording gets the better positions through its predicted world |

### Wire format of `k_held_changes`

`u8 type | varint map_generation | varint tick | entries to the end`. `tick` counts whole ticks (`k_physics_tick_ns`); it is the tick whose result first shows the levels.
Entry: `varint agent_id | u16 levels | u16 view_yaw | i16 view_pitch`, the 16-bit fields little-endian.

`levels`: bits 0 to 6 left, right, forward, back, jet, ski, attach; bits 7 and 8 the thrust code (0 none, 1 up, 2 down); bits 9 to 15 are 0.

An entry takes 7 bytes for an id below 128, a message 5 bytes before the first entry (generation below 128, tick below 2^21, 5.8 hours) and 2 in the bundle. At 32 clients, 31 other agents, 80 ticks a second without a snapshot:

| Changes per agent and second | Entries/s | Messages/s | Bytes/s |
|---|---|---|---|
| 1.7 (lowest recording) | 42 | 33 | 521 |
| 2.4 (pooled) | 60 | 42 | 718 |
| 3.4 (report) | 84 | 52 | 955 |
| 5 (assumed) | 124 | 63 | 1309 |

The measured rates are lower bounds; the true one is unknown. At 5 it is still 6 % of the downlink, so bytes do not decide here.

### Host

`GameHost` owns a `HeldWatch` (new). In `tick()`, right after the block that queues the event batches:
- `changes = m_held_watch.update(m_server.state())`, every tick, joiners or not.
- Not a cadence tick and `changes` not empty: encode once; every joiner that is not delayed and has more than `k_event_outbox_reserve` free slots gets it on its reliable stream. A refused send is ignored: no round listing is owed, nothing is counted as shed. A throw goes to `countSendFailure`, as for events.

`changeMap()` calls `m_held_watch.clear()`. `handleDatagram` ignores a `k_held_changes`, like every other server message.

### Client: when a change takes effect

`GameClient` keeps the changes after the newest snapshot, per agent, sorted by tick.

- **In every step** `buildInput` asks: is there a change for this agent at the tick being produced? Then its movement levels and view replace the carried ones. Fire, melee and laser stay as carried. This serves the replay of a snapshot older than the change, and a change whose tick the prediction has not reached.
- **`applySnapshot(S)`** forgets every change at or before S, then replays as today.
- **`applyHeldChanges`** keeps the new changes and corrects the present, agent by agent:
  1. `first` = the earliest new change of that agent at or before the present. None: done.
  2. The old path: the agent in the frame of `first - 1`, and in every frame up to the present. The frame of S is a new member, the agents the last replay started from, taken before uncovered agents are appended. A missing frame, or a newest frame that is not `sameAgent` as the agent in `state()`: leave the present alone.
  3. For each tick from `first` to the present, step twice, alone: the old state with the controls the kept frame shows, and the new state with the changes. If the old step's result is not `sameAgent` as the kept frame, or the new one loses the agent: leave the present alone.
  4. All ticks done: write the new states into the frames and into `state()`. Each keeps the `look.laser_mark` and the `spawn.loadout` of the agent it replaces.

"Alone" is `stepWorld` on a world of that one agent with `state()`'s rules, deployables and rubber patches (without those younger than the tick before), and without rounds, explosions and flags. Its events are not used.
An agent that carried a flag before `first` is corrected like any other; the flag follows it in the next `predict()`.

Whatever step 2 or 3 leaves alone is corrected by the next snapshot, as today. The kept change still works in a replay.

**What it must not touch:**

| | Why it holds |
|---|---|
| The simulation | Nothing under `physics/` or `unbound/` changes. The server reads nothing that comes from this message |
| The own agent | `applyHeldChanges` never writes its state, frames, logs, actions or rounds. Later steps see the remotes at their new places, exactly as after a snapshot. So a push between the two, or an own round near a remote, can end differently on the client than without the message, and nearer to the server's result |
| Reconciliation | Without a change every path is the one of today, bit for bit. A change that names what the prediction already did changes nothing |
| Presentation | `presentation()` is not refolded: only the next `predict()` samples the new state, 10 ms later |

**Cost.** One change needs two steps for each tick from its own to the present: 8 to 13 ticks at 60 ms ping, up to 21 at 150 ms. A step alone was measured at 3.2 and 7.8 µs (`b2.txt`, `b1.txt` of `/ai/unbound/probes/netcode-review-1/`).
60 changes a second x 12 ticks x 2 x 3.2 to 7.8 µs = 4.6 to 11.2 ms a second. With 84 changes and 21 ticks at 7.8 µs it is 27.5 ms. One change then takes 0.33 ms of a 10 ms loop.
**These are lower bounds** until step 4's `us/step` is known: the times are from a world without deployables, which are solids here, and from before exact contact physics; the change rate is a lower bound too; `sameAgent` comes on top.
An agent with several changes in one loop is stepped again once. A hostile host cannot do more than that: one pass per agent and call, over at most the history.

### The two client loops

`session/client_session.cpp`:
- `case MessageType::k_held_changes`: dropped while `delay.delayed`, without a `client`, or when `acceptsGameEvents(joiner_link, generation)` is false. Else its changes go into a vector of this loop. `HeldGameEvents` does not hold it: the Welcome and the first snapshot have the levels.
- After `apply_authoritative` and before the prediction, with changes in the vector: positions before, `client->applyHeldChanges(...)`, positions after, `remote_corrections.onReconcile(before, after, local_id)`. The order spares steps that the snapshot would redo. The scope name is `session.client_held_changes`.
- The vector is cleared wherever `client` is dropped or built anew (`adopt_session_info`, an adopted Welcome, `start_delay`) and in `end_delay`. So a change never reaches a client of another world, also when both arrive in one loop.

`tests/stress/stress_client.cpp` does the same without the easing, after `applySnapshotParts`; it clears at an adopted Welcome.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `MessageType::k_held_changes` | 52 | `net/messages.hpp` | the next free value after NR-8 moved `k_beam_hit` to 8 |
| `k_max_held_changes_per_message` | 64 | `net/held_changes.hpp` | 16 + 64 x 16 bytes at most = 1040, below `k_reliable_chunk_bytes` (1158) |
| `k_max_kept_held_changes` | 64 | `client/game_client.hpp` | per agent; a snapshot comes every 5 ticks, so more only comes from a broken host |

### Public API sketch

`src/unbound/net/held_changes.hpp` (new):

```cpp
/// \brief An agent's movement levels and view, from the tick on whose result first shows them.
struct HeldChange {
    std::uint64_t agent_id = 0;
    TickPoint tick = tickFromNanos(0);
    /// \brief The movement levels; fire_held and melee_held are false (movementLevels).
    HeldControls held;
    std::uint16_t view_yaw = 0;
    std::int16_t view_pitch = 0;
    bool operator==(HeldChange const&) const = default;
};

/// \brief `held` with fire_held and melee_held false: the levels that move the body. Pure.
[[nodiscard]] HeldControls movementLevels(HeldControls held);

/// \brief The most entries one k_held_changes message carries.
inline constexpr std::size_t k_max_held_changes_per_message = 64;

/// \brief One tick's `changes` as k_held_changes messages, in order, each of
///   k_max_held_changes_per_message entries but the last. Empty for no changes.
/// \pre All changes have the same tick, a non-negative whole multiple of k_physics_tick_ns, and a
///   thrust_z of -1, 0 or 1. Violated: undefined.
/// \detail `u8 type | varint map_generation | varint tick in k_physics_tick_ns`, then per entry
///   `varint agent_id | u16 levels | u16 view_yaw | i16 view_pitch` (little-endian) to the end.
///   Levels: bits 0-6 left, right, forward, back, jet, ski, attach; bits 7-8 thrust code (0 = 0,
///   1 = +1, 2 = -1); the others 0. fire_held and melee_held are not written. Each message is at
///   most k_reliable_chunk_bytes long.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeHeldChanges(
    std::span<HeldChange const> changes, std::uint32_t map_generation);

/// \brief A decoded k_held_changes message.
struct HeldChangesMessage {
    std::uint32_t map_generation = 0;
    std::vector<HeldChange> changes;
};

/// \brief Decodes one message of encodeHeldChanges; its changes come back equal, with fire_held and
///   melee_held false. A message without entries gives none.
/// \throws std::runtime_error on another type byte, a malformed varint, a generation above
///   UINT32_MAX, a tick above INT64_MAX / k_physics_tick_ns, a cut entry, a level bit of 9 to 15,
///   thrust code 3, a pitch beyond +-k_pitch_quarter_turn_units, or more than
///   k_max_held_changes_per_message entries.
[[nodiscard]] HeldChangesMessage decodeHeldChanges(std::vector<std::byte> const& datagram);
```

`src/unbound/net/same_agent.hpp` (new; in `net` because `client` may not depend on `sync`, as `snapshot_baselines.hpp` is):

```cpp
/// \brief Whether `a` and `b` are equal in every field but `look.laser_mark` and `spawn.loadout`.
/// \detail Compares their records of a k_agents_only snapshot (sync/serialization.hpp), so a field
///   added to the agent record is compared without a change here. Pure.
[[nodiscard]] bool sameAgent(PlayerState const& a, PlayerState const& b);
```

`src/unbound/server/held_watch.hpp` (new):

```cpp
/// \brief Finds the agents whose movement levels changed from one tick's world to the next.
///   Not thread-safe.
class HeldWatch {
   public:
    /// \brief One HeldChange per agent of `world`, in world order, that the previous call's world
    ///   held too, that is not spawn-held in `world` (live.vitals.spawn_hold_remaining_ns is 0),
    ///   and whose movementLevels(live.look.held) differ from the previous call's.
    /// \detail Its tick is world.tick, its levels and view those of live.look. Then the levels of
    ///   every agent of `world` are remembered and all others forgotten; so an agent that was
    ///   absent for a tick gives nothing on its return. A view that changed alone gives nothing.
    ///   Call it once for every tick.
    [[nodiscard]] std::vector<HeldChange> update(WorldState const& world);

    /// \brief Forgets every agent.
    void clear();
};
```

`GameClient`:

```cpp
/// \brief The most relayed key changes kept per agent (GameClient::applyHeldChanges).
inline constexpr std::size_t k_max_kept_held_changes = 64;

/// \brief What applyHeldChanges did since construction.
struct HeldChangeStats {
    std::uint64_t applied = 0;    ///< agents whose present was corrected, once per call
    std::uint64_t left_alone = 0; ///< agents with a change at or before the present that was not
    std::uint64_t steps = 0;      ///< single-agent steps taken
};

    /// \brief Takes other agents' key changes the host relayed ahead of the next snapshot.
    /// \detail Ignored: a change of the local agent; one of an agent state() lacks; every one
    ///   before the first applySnapshot; one at or before lastSnapshot()'s tick; a second one for
    ///   the same agent and tick; one beyond k_max_kept_held_changes kept for its agent. The order
    ///   within `changes`, and over calls, does not matter.
    /// \detail Every other change is kept until an applySnapshot at or after its tick. While it is
    ///   kept, the step that produces its tick, predicted or replayed, steps the agent with its
    ///   movement levels and view in place of the carried ones; fire, melee and laser stay as
    ///   carried. Later steps carry on from there.
    /// \detail An agent with a new change at or before state().tick is stepped again, once per
    ///   call, from the tick before the earliest such change to state().tick: alone, with the kept
    ///   changes, in a world of state()'s rules, deployables and rubber patches and no rounds,
    ///   explosions, flags or other agents. The result replaces the agent in state() and in the
    ///   predicted history, all but `look.laser_mark` and `spawn.loadout`, which stay. It is left
    ///   as it is when the history lacks the agent at one of these ticks, when its kept path is not
    ///   the one it takes alone (not sameAgent at any tick, net/same_agent.hpp: a push, a blast, a
    ///   grabbed flag), or when it dies on the way.
    /// \detail Nothing else changes: not the local agent, no other agent, no round, no log, not
    ///   presentation(), not lastSnapshot(). When the levels and the view are those the prediction
    ///   used at that tick, state() stays equal in every field.
    void applyHeldChanges(std::span<HeldChange const> changes);

    /// \brief The counts since construction.
    [[nodiscard]] HeldChangeStats const& heldChangeStats() const;
```

Changed Doxygen: `GameClient` (class entry on other agents, `predict`, `applySnapshot`: "the controls its own state carries, or a kept key change of that tick"; the equivalence paragraph gains "and no kept change after S differs from what the prediction used"). `GameHost`, new entry "Key changes": who gets them, when not, and the sentence on ISSUE 26-12-22-30. `deliversOnArrival`: the new type. `runClientThread`: one sentence.

`tests/loopback/remote_error.hpp` (new, testonly):

```cpp
/// \brief How far other players are drawn from where the host has them. Pure.
class RemoteErrorTally {
   public:
    /// \brief The host's view of one tick. A second view of the same tick changes nothing.
    void addTruth(SessionView const& view);
    /// \brief The watched client's view of one tick, likewise.
    void addShown(SessionView const& view);
    /// \brief One error in mm per tick and agent that both sides showed in `others`: the distance of
    ///   the two positions, sorted ascending. Left out: spawn-held on either side, and errors above
    ///   50'000 mm (a respawn).
    [[nodiscard]] std::vector<double> errorsMm() const;
    /// \brief Movement-level changes per agent and second in the host's views, counted between
    ///   views one tick apart.
    [[nodiscard]] double changesPerAgentSecond() const;
};

/// \brief "REMOTE <label> n=<n> exact=<%> p50=<mm> p90=<mm> p95=<mm> p99=<mm>"; "exact" is below
///   0.5 mm, a percentile the element at floor(f * (n - 1)). Zeros for no errors. Pure.
[[nodiscard]] std::string formatRemoteErrors(std::string_view label,
                                             std::vector<double> const& sorted_mm);
```

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each row before the first build and puts the numbers into the first commit message. They do not change the plan. Counts by `grep`:

| Header | Files that include it | Step |
|---|---|---|
| `net/messages.hpp` | 154 | 2, one enum value |
| `client/game_client.hpp` | 35 | 3 |
| `server/game_host.hpp` | 77 | 5 |

New targets: `net:held_changes` (deps `:messages`, `:reliable_bundle`, `//src/unbound/sync:serialization`, `//src/unbound/sync:varint`, `//unbound/common:units`, `//unbound/kinematics:tuning`, the target of `unbound/state/held_controls.hpp`), `net:same_agent` (deps `//src/unbound/sync:serialization`, `//unbound/state:agent`, `//unbound/state:world`), `server:held_watch`, `tests/loopback:remote_error` (binary) and `:remote_error_tally`. No new package edge: `client -> net`, `server -> net`, `net -> sync` and `net -> kinematics` exist.

Size: about 20 source files (10 new) in `net`, `server`, `client`, `session` and `tests/`; about 140 coder turns. Over the file limit because a message needs both ends and the measurement; step 1 can merge alone and is of use without the rest.

### Derived data

Wire: one new message; the game version is cut at the branch end anyway. Snapshot version, kernel hashes, replay format, maps, hold tables: untouched.

## Acceptance criteria

1. A joiner that is not delayed gets each movement-key change of a tick without a snapshot in that tick; a delayed one gets none.
2. No `k_held_changes` is sent on a cadence tick, and none reaches the record feed or a recording.
3. No entry carries a fire or melee level, an aim point or a laser bit.
4. `applyHeldChanges` corrects an agent that nothing else acted on to exactly the state that stepping it with those controls from the start gives.
5. It leaves the local agent, all other agents, all rounds, the logs and `presentation()` bit-identical.
6. Without a relayed change `state()` is bit-identical to today's in every step and after every snapshot.
7. A snapshot older than a kept change does not undo it.
8. In the joined client the easing takes up the correction: `remote_corrections.onReconcile` gets the positions around `applyHeldChanges`.
9. `src/unbound/physics`, `src/unbound/sync` and `unbound/` are not in the diff.
10. The lines of step 6 stand in the message of the last commit, with the outcome by its rule.

## Test contract

Do not test: the number 52, private members, byte counts of a real match, how long a step takes.

**1. `encodeHeldChanges` / `decodeHeldChanges`** (new `net/held_changes_test`)
- Round trip: no change, 1, 64, 65 and 129 (1, 2 and 3 messages, order kept); each level alone and all; thrust -1, 0, 1; yaw 0 and 65535; pitch at both quarter turns; agent id 0, 127, 128, UINT64_MAX; generation 0, 127, 128, UINT32_MAX; tick 0 and the largest whole tick.
- Fire and melee set on the way in come back false.
- Size: 64 entries with the largest ids, generation and tick stay within `k_reliable_chunk_bytes`.
- Hostile: every throw of the Doxygen; every prefix of a valid message throws or gives a prefix of its changes; 65 entries.
- `deliversOnArrival` is true for the type.
- `sameAgent` (new `net/same_agent_test`): true for equal agents, and for agents that differ only in `look.laser_mark` or `spawn.loadout`; false for a difference of 1 in position, velocity, `prev_position`, armor, `arm.item`, a cooldown, `look.held` or the grapple.

**2. `HeldWatch`** (new `server/held_watch_test`)
- First call: nothing. The same levels: nothing. Each movement level alone, on and off: one change with that tick and view. Fire, melee, view, laser alone: nothing.
- Absent for a tick and back, spawn-held, after `clear()`: nothing. Two agents at once: world order.

**3. `GameClient::applyHeldChanges`** (`client/game_client_test` or a file of its own)
- Reference: a world stepped with the true controls of a remote. The client starts from its snapshot at S, predicts to `now`, then gets the change. For a change at S + 1, S + 2, `now` and `now + 1`: the remote's position, velocity and `look` equal the reference's at `now` (the last one after one more `predict`). Walking, jetting, skiing, on flat ground and next to a structure and a deployable. Also with a flag the remote took before S: after the next `predict` the flag is still `k_carried`, at the corrected place.
- Kept fields: a remote whose laser rests on another agent keeps its `look.laser_mark` through a correction; a loadout set between the change's tick and the call is still in `state()`.
- Two changes in one call, in either order, and in two calls, the later one first: the same result.
- Bit-identical `state()` for: every ignored case of the Doxygen; a change that names what the prediction used, also with a laser mark and a newly set loadout; a client that never got one, over predict and snapshot steps.
- After a correction: a snapshot at S + 5 taken from the reference changes nothing; one at S again, or between S and the change, keeps the corrected present; one at or after the change's tick drops it.
- Left alone, and right after the next snapshot: a remote pushed by another agent after the change; one hit by a fed round's blast; one whose rope hangs on another agent; one that grabbed a flag after the change (the flag is still `k_carried` after the next `predict`); a moving one that an incomplete snapshot did not cover and the history lacked at that tick; any agent of a client whose history was emptied. `heldChangeStats()` counts them.
- An agent that an incomplete snapshot did not cover but the history held at that tick is corrected like any other.
- Untouched in every case: the local agent, its rounds, `presentation()`, `lastSnapshot()`, the other agents. A late own action replayed after a correction still applies.
- 65 changes for one agent: the 65th is ignored, no throw.

**4. `GameHost`** (loopback)
- An agent that presses a key in a tick without a snapshot: every live joiner, a watcher too, gets one entry in that tick with its levels and view. In a cadence tick: none, and the snapshot has them.
- None for a delayed joiner, and none on the record feed. After a map change the first tick sends none, and the generation is the new one.
- With an outbox at the reserve: none, and `gameEventBatchesShed()` and the round listing are as without it.
- A `k_held_changes` from a joiner is ignored.

**5. The joined client on its real thread** (`session/client_session_test`): while a remote changes keys, the published view's step per tick stays within the soak's bound of 300 mm. One of an older map generation, one while delayed, and one collected in the loop in which a new map's Welcome arrives, change nothing.

**6. `RemoteErrorTally`, `formatRemoteErrors`** (new `tests/loopback/remote_error_test`): equal views give 0; a known offset gives its length; ticks only one side has, spawn-held agents and errors above 50 m are left out; one just below counts; repeated views count once.

**Smoke scenario** (loopback, real `GameHost`, two clients of public parts): one agent walks, turns, jets with energy to spare and stops, on open ground. Its key changes are at least 30 ticks apart, on ticks without a snapshot, and every turn falls on the tick of a key change. From the arrival of a change until the tick of the next one, the position each client predicts for a tick is exactly the one the host has at that tick.
Then the agent turns while it walks, without a key change: no `k_held_changes` is sent, the predicted position differs from the host's, and it is exact again after the next snapshot.

## Playtest steps

None. The gain is too small to judge by eye; step 6 measures it. No existing step is superseded.

## Sequencing

Not in parallel with a piece that touches `game_host.cpp`, `client_session.cpp` or `game_client.*`. Every step builds and leaves the tree green.

1. **The measurement, before anything it measures.** `remote_error_tally`, and the binary `remote_error TRACKS SECONDS`:
   - A `LoopbackHarness` on `maps/ubd_drop.map.ubd`, tdm, no bots. The first 12 lines of TRACKS are 12 clients on clean links, teams 1 and 2 in turn, suits in rotation; each spawns and `play()`s its line.
   - Three more clients watch with `spectate`: `near` with a clean link; `far` with 50 ms delay and 5 ms jitter each way; `lossy` as `far` with 1 % loss.
   - A thread reads `view(0)` and the three watchers every 1 ms into one tally each, as `SoakMonitor` does. At the end: three `REMOTE` lines and the changes per agent and second.
   - Commit. Then the baseline, when the orchestrator says the machine is free: keep a copy of the binary as `before`, and run it three times with 60 s from a directory that has the map under `maps/`.
   - TRACKS is `/ai/unbound/probes/net-key-relay-2/tracks.txt` (see "Tracks"). It must exist before this step.
   - Sanity: `changes` between 1.5 and 3.5; `far` p95 between 50 and 600 mm; `near` p95 below `far`'s. If one fails, the tracks or the sampling are wrong: stop and report.
2. **`net/held_changes`** and **`net/same_agent`**, the enum value, `deliversOnArrival`. `handleDatagram` ignores the type; every other `switch` over `MessageType` without a default gets the case.
3. **`GameClient`**: the kept changes, `buildInput`, the start frame of the replay, `applyHeldChanges`, the stats, all Doxygen. Nobody calls it yet.
4. **The two clients** take the message. The stress client also adds up the thread CPU time around `applyHeldChanges`, and the harness prints one line: `Held changes: applied=<n> left_alone=<n> steps=<n> us/step=<x>`.
5. **The host**: `server/held_watch`, the send, `clear()`, the class Doxygen.
6. **Measure and decide.** `before` and `after` of `remote_error` in turn, three times each, 60 s: about 8 minutes. Take medians. Then `bazel test //tests/loopback:soak_test`, and the stress harness at 32 clients, 60 ms, 5 ms jitter, without loss and with 1 %, once each on the build of step 1 and this one.

   **Gain** = 1 - p95 after / p95 before, of `far`: the position the player sees and aims at, about 150 ms ahead of the newest snapshot.

   | Outcome | Then |
   |---|---|
   | Gain at least 15 %, and all limits below hold | keep |
   | Gain below 15 % | drop: only step 1 merges, the orchestrator notes the numbers in the runway and deletes this plan |
   | Gain reached, a limit broken | a bug or a wrong estimate: find out which, once. Still broken: drop |

   Limits:
   - client: `us/step` is at most 14. At 60 changes a second and 12 ticks that is 20 ms a second; at 124 changes (5 per agent and second) 42 ms, 4 % of a core;
   - `left_alone` is at most a third of all, or the gain has another cause than planned;
   - `near`'s p95 is not higher than before by more than 5 %; the soak's bounds hold;
   - stress harness: `refused=0 events_shed=0`, entries/seq at most 0.02 above step 1's build.

   There is no limit on bytes: the tracks come from worlds 50 ms apart and lack the short taps, so their rate says nothing about a real match. The wire table has the estimate up to 5 changes a second.

   **Why 15 %.** The report's third is out of reach: the bound itself is 25 %. This table is only used when the developer has set that rule aside, so it asks something else: whether the build delivers what the probe promised. The single recordings gave 19 to 29 %, so a working build should reach 15 %. The tracks even flatter the relay: they hold no jumps, dashes or shots, whose errors it cannot help. 15 % of 0.222 m is 3.3 cm, a twentieth of the narrowest body. Less is not worth a second stepping path.

For the orchestrator at the merge: `docs/status/network.md` (remote prediction: the relayed key change, when it is left alone), `docs/MAP.md` (`net/held_changes.hpp`, `net/same_agent.hpp`, `server/held_watch.hpp`), ISSUE 26-12-22-30 (a filter must cover this message too).

### Tracks

A job for the `prober`, id `net-key-relay-2`, only when the piece is built. The recordings are of game version 2650C, which the branch cannot open, so it repeats the set-up of `net-key-relay-1`: unpack commit `e553d1e7d` into a directory of its worktree, add `pred_relay_probe.cpp` and `relay.build` from `/ai/unbound/probes/net-key-relay-1/`, build with 4 jobs, `BASE` = `e553d1e7d`, clean up the same way. Build up to 45 minutes, the run under 5.

It adds this function to the namespace of `pred_relay_probe.cpp` and calls it from `main` in place of `run` (which becomes unused: mark it `[[maybe_unused]]`):

```cpp
// One line of scene actions per agent: its movement keys and view, 60 s from each start time.
static void tracks(int argc, char** argv) {
    struct Tick { HeldControls held; double yaw = 0, pitch = 0; };
    using Pick = bool (*)(HeldControls const&);
    std::pair<char const*, Pick> const keys[] = {
        {"move:f", [](HeldControls const& h) { return h.move_forward; }},
        {"move:b", [](HeldControls const& h) { return h.move_back; }},
        {"move:l", [](HeldControls const& h) { return h.move_left; }},
        {"move:r", [](HeldControls const& h) { return h.move_right; }},
        {"jet", [](HeldControls const& h) { return h.jet_held; }},
        {"ski", [](HeldControls const& h) { return h.ski_held; }},
        {"attach", [](HeldControls const& h) { return h.attach_held; }},
        {"thrust_z:u", [](HeldControls const& h) { return h.thrust_z > 0; }},
        {"thrust_z:d", [](HeldControls const& h) { return h.thrust_z < 0; }}};
    for (int g = 1; g + 2 < argc; g += 3) {
        std::ifstream in(argv[g], std::ios::binary);
        std::vector<char> raw{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        std::memcpy(bytes.data(), raw.data(), raw.size());
        replay::ReplayReader reader(replay::decodeReplay(bytes));
        GameMap const map = loadMap(argv[g + 1]);
        std::int64_t const from = toNanos(reader.start()) + (std::int64_t)(atof(argv[g + 2]) * 1e9);
        std::vector<WorldState> w;
        for (int i = 0; i <= 1200; ++i) w.push_back(reader.worldAt(fromNanos(from + i * 50'000'000LL)));
        std::map<std::uint64_t, std::vector<Tick>> lines;
        for (PlayerState const& a : w[0].agents) lines[a.spawn.agent_id];
        Counts counts;
        for (std::size_t i = 0; i + 1 < w.size(); ++i) {
            WorldState start = w[i];
            start.rules.constraint = freeHeading();
            Changes const changes = findChanges(start, w[i + 1], map, counts);
            for (auto& [id, line] : lines) {
                PlayerState const *a = nullptr, *b = nullptr;
                for (PlayerState const& p : w[i].agents) if (p.spawn.agent_id == id) a = &p;
                for (PlayerState const& p : w[i + 1].agents) if (p.spawn.agent_id == id) b = &p;
                for (int s = 1; s <= 5; ++s) {
                    Tick t;
                    if (a == nullptr || b == nullptr) {
                        if (!line.empty()) { t.yaw = line.back().yaw; t.pitch = line.back().pitch; }
                    } else {
                        AgentLook const &from_look = a->live.look, &to = b->live.look;
                        auto const change = changes.find(id);
                        t.held = change != changes.end() && s >= change->second.tick ? change->second.held : from_look.held;
                        int const turn = (std::int16_t)(std::uint16_t)(to.view_yaw - from_look.view_yaw);
                        t.yaw = (from_look.view_yaw + turn * s / 5.0) * 360.0 / 65536.0;
                        t.pitch = (from_look.view_pitch + (to.view_pitch - from_look.view_pitch) * s / 5.0) * 360.0 / 65536.0;
                    }
                    line.push_back(t);
                }
            }
        }
        for (auto const& [id, line] : lines) {
            char const* comma = "";
            for (std::size_t k = 0; k < line.size(); k += 2) {
                std::printf("%slook:%.2f,%.2f@%zu", comma, line[k].yaw, line[k].pitch, k * 10);
                comma = ",";
            }
            for (auto const& [name, held] : keys)
                for (std::size_t k = 0; k < line.size();) {
                    std::size_t e = k;
                    while (e < line.size() && held(line[e].held)) ++e;
                    if (e > k) std::printf(",%s:%zu@%zu", name, (e - k) * 10, k * 10);
                    k = e + 1;
                }
            std::printf("\n");
        }
        std::fprintf(stderr, "%s: agents %zu, %.2f changes per agent-second\n", argv[g], lines.size(), 20.0 * counts.changed / std::max<std::size_t>(counts.seen, 1));
    }
}
```

Arguments: the three recordings, maps and start times of `net-key-relay-1` (1500, 300 and 200 s). stdout goes to `tracks.txt`, stderr to `output.txt`.
Sanity: at least 12 lines in all, and changes per agent and second within a third of 2.95, 2.64 and 1.69, which `net-key-relay-1` found over 120 s from the same starts. If not, the tracks do not count.

## Out of scope / follow-ups

- `RemoteCorrections` eases a correction with a half-life of 31 ms, so the drawn body trails the predicted one. Whether a shorter one would lower the drawn error more cheaply than this plan was not looked at. `remote_error` could tell.
- Relaying jumps and dashes the same way: they are part of the error that is left. Not measured.

## Open questions

None. The decision not to build is the planner's; the developer can overturn it by setting the status to `ready`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan, except what NR-8 and NR-11 bring: that is cited from their plans.
- [ ] Gain in the drawn position: unknown. The probe measured the predicted one. Step 6 measures it, with a rule for each outcome.
- [ ] That a single agent stepped alone repeats the whole step's result follows from reading `stepWorld`, not from a run. If it often does not, `left_alone` shows it.
- [ ] Whether 15 clients in one loopback process keep their pace on a quarter of the machine was not tried; the stress harness runs 32 lighter ones.
- [x] Playtest steps: none. No new playtest or issue ids used; ISSUE 26-12-22-30 exists. No "with tests" in coder steps.
- [x] No new dependency edge between packages; no include cycle.
- [ ] Blast radius: direct includers counted, transitive counts missing (no Bazel during planning; the coder adds them). Above the file limit, with the reason and a place to cut.
- [x] Simulation invariants hold: no kernel code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
