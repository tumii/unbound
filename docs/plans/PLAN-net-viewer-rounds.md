# PLAN-net-viewer-rounds: send a joined client only the rounds it uses, in every snapshot

Status: ready
Branch: feature/netcode-review
Pair: high
Backlog source: none; piece NR-5 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, finding B1 of `docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). L2 and the late-join rounds are the second half, `PLAN-net-round-listing.md`.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A joined client throws away every other player's round that a snapshot carries: it rebuilds those rounds from fire events.
After this plan the host does not send them, nor explosions, which a joined client does not use either.
The few rounds left are cheap enough to go into every snapshot, so the difference between full and lean snapshots and the "rounds base" go away.
This saves about 11 % of the downlink and removes the most intricate part of the host's delta rule.

## Scope

- In:
  - one rule, one function, that says which rounds a viewer is sent; host and client both use it;
  - every snapshot to a joined client carries the viewer's rounds and never explosions;
  - the full/lean cadence, its phase, the lean fallback and the rounds base are deleted, on the wire too;
  - the client keeps its predicted explosions across every snapshot;
  - the stress client takes rounds the way the real client does.
- Out:
  - rounds in flight when a client joins, and events a full outbox lost (`PLAN-net-round-listing.md`, next);
  - fewer agents per viewer (runway decision 2: no interest management);
  - the coding of an entry (NR-6) and the part header's other fields (NR-8);
  - local play with simulated ping: it keeps sending whole `k_snapshot` worlds (ISSUE 26-08-04-07);
  - removing `GameClient::applySnapshot`'s `full` parameter: callers in up to 19 test files pass it by position (see follow-ups);
  - replays, the delay stream and the record feed: they carry whole worlds and do not change.

## Current state

Read at `28b78dca0`, plus `PLAN-net-encode-groups.md` (NR-1), which lands first and changes the host side.
**Read the merged NR-1 code before step 2.** Where its names differ from the ones below, follow the code.

**Host today.** `GameHost::sendSnapshotTo` (`src/unbound/server/game_host.cpp:2483`) sends every fourth snapshot full and the others lean.
Full adds all projectiles and explosions of the world (`k_full_snapshot_period`, `game_host.hpp:696-747`).
A full snapshot on a base that was sent lean names a second base for its rounds, `SnapshotPartHeader::rounds_base_tick_ns` (flags bit 1).
A full one over 255 parts goes out lean, a lean one over 255 is skipped.

**Host after NR-1.** `sync/snapshot_groups.hpp` holds the shared part:
- `SharedSnapshot{tick_ns, full, lean_head, owners}`, made by `makeSharedSnapshot(state, viewers)`; the ring is a deque of them;
- `SnapshotDeltaBase{snapshot, full, viewer, rounds}`;
- `SnapshotGroups::parts(full, viewer, base, max_part_bytes)`, `nullopt` over `k_max_delta_parts`;
- `sync/record_delta_oracle.hpp` (test only) has `viewerRecords(snapshot, full, viewer)`.

**Client.** `GameClient::applySnapshot(authoritative, full, actions_received, complete)`, `src/unbound/client/game_client.cpp:492`.
The joined session sets `RemoteRoundSource::k_feed` on every client it builds (`client_session.cpp:436`, `:737`, `:924`).
`isRemoteAgentRound(round, local_id)` (`client/game_client.hpp`) is true when an agent minted the id and the owner is somebody else.
`isAgentMintedProjectileId` stands in `client/remote_projectile_reconstructor.hpp`.

What each viewer does with the rounds of a snapshot:

| Viewer | Rounds of other agents | Own rounds | Turret and flag rounds | Explosions |
|---|---|---|---|---|
| Joined, full, predicted tick in history | dropped; history's kept | replace history's | replace history's | replay starts from them, nothing reads them |
| Joined, full, tick not in history (first snapshot, after a Welcome, respawn, long stall) | dropped; the ones held before are put back | taken | taken | as above |
| Joined, lean or incomplete tick | history's or held ones kept | same | same, minus landed flags | kept from before |
| Joined without a body, dead, or watching | dropped (id is `k_unspawned_agent_id`, or its own id while dead) | taken while dead | taken | as above |
| Welcome in the same session (`mergeWelcomeWorld`) | none used | none used | none used | none used |
| Delayed spectator | gets no snapshot, its stream carries whole worlds | - | - | - |
| Listen host | renders the server's world | - | - | - |
| Local play, simulated ping (`local_session.cpp:732`) | from `k_snapshot`, always `k_full`, source `k_snapshots` | same | same | used |
| Client recording, kill cam, rewind | the drawn world: rounds from the prediction and `RemoteProjectileReconstructor`, blasts from `RemoteExplosionFeed` | same | same | same |
| Stress client (`tests/stress/stress_client.cpp:305`) | **adopted**: it never sets `k_feed` | taken | taken | taken |

Explosions: the world step reads only those spawned in the tick it produces (`physics/grapple_step.cpp:858`), so one from a snapshot never changes a replay.
The session draws blasts from `RemoteExplosionFeed` only (`client_session.cpp:1636`, `:1699`).

**Where the report differs from the code.**
- "Dropped on every path" holds for the session, not for the stress client, so the harness has been simulating rounds a real client does not take from snapshots.
- The report expects 5 Hz rounds to stay possible as an alternative. That needs the rounds base; see Decisions.

## Design

### The rule

A viewer is sent a round unless `isRemoteAgentRound(round, viewer)`.
So it gets its own rounds, every turret round (its own and others') and every flag round.
The viewer is the joiner's agent id, or `k_unspawned_agent_id` when it has none. A dead joiner keeps its id, so it still gets its rounds in flight.
Host and client call the same function. `isPredictableRemoteRound` stays a client matter: beams and hover mines of other agents are remote rounds and are not sent, as they are dropped today.

New leaf header `unbound/kinematics/remote_round.hpp`, target `//unbound/kinematics:remote_round`, deps `//unbound/game:deployable`, `//unbound/game:flag`, `//unbound/state:projectile`.
`isAgentMintedProjectileId` and `isRemoteAgentRound` move there; the second becomes `constexpr` and leaves `game_client.cpp`. The two old headers include the new one, so no caller must change.
Edges used: `sync -> kinematics` and `client -> kinematics`, both allowed in `scripts/dependency_rules.txt`.

### Sections

Every cadence snapshot to a joiner has the sections `k_projectiles | k_deployables | k_per_viewer | k_expiry_ticks`, from the first one on.
`k_explosions` is never set. There is one kind of snapshot; the words full and lean leave `GameHost`.

### The shared snapshot (`sync/snapshot_groups`)

- `SharedSnapshot::full` becomes `records`: every agent public, projectiles only those no agent minted, in world order.
- `lean_head` goes. `own_rounds` is new: per viewer, the records of its own rounds (agent-minted id and `spawn.owner == viewer`), in world order. A viewer without rounds has no entry. A viewer without a body has one if it has rounds.
- Cut the state once with `snapshotRecords`, then distribute the projectile records. They stand in `state.projectiles` order, one each, so record `i` belongs to `state.projectiles[i]`. Do not copy the `WorldState`.
- An agent-minted round whose owner is no viewer (a bot, the listen host) is dropped: nobody is sent it.

`SnapshotGroups::parts` loses `full`; `SnapshotDeltaBase` loses `full` and `rounds`.
- The projectile block no agent minted is shared like deployables: encoded once per base snapshot. There is no separate rounds block any more.
- When the target has own rounds for the viewer, build that call's projectile section as a copy of the shared block with the viewer's entries appended, and hand it to `packDeltaParts`. The cutter does not change. The shared block is a few entries, so the copy is cheap.
- An own round is encoded against the record with its key in the **base viewer's** own rounds of the base snapshot, else against nothing. The base viewer is the id the joiner had when that snapshot was sent, as for the owner record.
- An own round that is gone writes nothing: section keys come from the target, so the client drops it.

### GameHost

Delete: `k_full_snapshot_period`, `Joiner::snapshots_sent`, `Joiner::full_phase`, `SentSnapshot::full`, `SentSnapshot::acked`, the rounds base search, the lean fallback, `snapshotsSentLeanForSize()` and its counter.
Keep: the ring of 64, the ack rule, `SentSnapshot::viewer`, `rtt_sampled`, and the skip over 255 parts with `snapshotsSkippedForSize()`. Its one line reads "[net] a snapshot needed over 255 parts; skipped it".
The delta rule moves, rewritten, to the class Doxygen (text below).

### GameClient

- `full` keeps its meaning, stated as "the snapshot carries the viewer's rounds". The session and the stress client pass `hasSection(received.sections, SnapshotSections::k_projectiles)`.
  For the snapshots the host sends before step 3 this gives the same answer as today's test for `k_full`: a lean one has no projectile section, a full one has it. So the clients change first and the host after them.
- With `k_feed`, `state()`'s explosions after any call are those of `state()` before it. In code: also save and restore them when `full && feed`. Without this, a predicted blast that spawned at or before the snapshot tick would vanish.
- With `k_snapshots` nothing changes.

**What "absent" means now.** In a complete snapshot, a round of the viewer, a turret or a flag that is missing has ended.
Today that is true for one snapshot in four, and the other three say nothing about rounds.
An incomplete tick still says nothing about rounds: `applySnapshot` treats it as today.
No other production code relies on an empty section of a lean snapshot: `SnapshotIntake` and `SnapshotBaselines` look only at keys, and `lastSnapshot()` is read for agents, deployables and patches (`mergeWelcomeWorld`, `withSnapshotLoopFields`).

### Wire

- `SnapshotPartHeader::rounds_base_tick_ns` goes. Flags bit 1 names no field, so a decoder rejects it, as the header rule already says for undefined bits: the known-bits mask in `readSnapshotPartHeader` (`messages.cpp`) goes from 7 to 5, and its check "rounds base without a base" goes. Bit 2 stays the uplink slack; do not renumber.
- `k_snapshot_part_header_max_bytes` loses one varint: `1 + 1 + 3 * k_max_varint_bytes + 1 + 1 + 5 + 2`.
- `withRoundSections` and both agreement checks on the field go.
- `k_snapshot_format_version` is **not** raised: no record and no head changes its layout. NR-6 raises it. The game version is cut at the branch end.

### Numbers

No new constant. Price, from `/ai/unbound/probes/netcode-review-1/run_32_60_0.txt` (32 clients, 30 s, tally line): 4684.4 KB of projectile and 446.5 KB of explosion entries, so 4.88 + 0.47 = 5.35 KB/s per client.
At 5 full snapshots a second that is about 1000 B of rounds each. The run's log shows 11.3 live rounds on average.
The estimate below does not use the size of one round (the report says 49 to 53 B, this run gives more). It uses only that every round in this run belongs to one of 32 players, so a player owns 1/32 of the bytes.

| | Rounds per client | Saved of 42.5 KB/s |
|---|---|---|
| Today | 5.35 KB/s | - |
| Only own rounds, every 4th snapshot (split kept) | about 0.16 KB/s | about 12 % |
| Only own rounds, every snapshot (this plan) | about 0.62 KB/s | about 11 % |

1/32 of about 1000 B is about 31 B per snapshot, 20 times a second. These are **estimates**. Turret and flag rounds are not in them, since no probe counted those; step 6 measures the total.

### Public API sketch

`unbound/kinematics/remote_round.hpp`:

```cpp
/// \brief True iff `projectile_id` is minted by an agent: neither k_deployable_projectile_id_flag
///   (a turret round or a mine blast) nor k_flag_projectile_id_flag (a flag round) is set. Pure.
[[nodiscard]] constexpr bool isAgentMintedProjectileId(std::uint64_t projectile_id);

/// \brief True iff `round` is a remote agent's round for `viewer`: its id is agent-minted
///   (isAgentMintedProjectileId) and `round.spawn.owner != viewer`. Pure.
/// \detail A joined client is sent every round for which this is false and rebuilds the others
///   from fire events. A viewer without an agent passes an id no agent has.
[[nodiscard]] constexpr bool isRemoteAgentRound(ProjectileState const& round, std::uint64_t viewer);
```

`src/unbound/sync/snapshot_groups.hpp` (changed declarations):

```cpp
/// \brief The sections of every cadence snapshot a joined client is sent.
inline constexpr SnapshotSections k_joined_snapshot_sections =
    SnapshotSections::k_projectiles | SnapshotSections::k_deployables | k_network_sections;

/// \brief The records of one viewer's own rounds, in world order; never empty.
/// \detail An own round has an agent-minted id (isAgentMintedProjectileId) and `viewer` as its
///   `spawn.owner`.
struct ViewerRounds {
    std::uint64_t viewer = 0;
    std::vector<SnapshotRecord> records;
};

/// \brief One cadence snapshot's records, shared by every viewer.
/// \detail The records of viewer V are `records` with the agent record of key V replaced by the
///   record of key V in `owners`, and with V's `own_rounds` records appended to the projectile
///   section; unchanged where V is empty or has no such entry. For an empty V, and for every V in
///   makeSharedSnapshot's `viewers`, they equal
///   `snapshotRecords(w, k_joined_snapshot_sections, nullptr, V)`, w being the state with only
///   these projectiles: first those no agent minted, then V's own rounds (ViewerRounds; none when
///   V is empty), each group in world order.
struct SharedSnapshot {
    std::int64_t tick_ns = 0;
    /// Every agent in public form; projectiles: those no agent minted; no explosions; empty tail.
    SnapshotRecords records;
    /// Owner-form agent records; every key is the key of an agent record in `records`.
    std::vector<SnapshotRecord> owners;
    /// At most one entry per viewer; also for a viewer whose agent is not in the world.
    std::vector<ViewerRounds> own_rounds;
};

/// \brief The shared records of `state` for `viewers`.
/// \detail An id that is no agent of `state` adds no owner record; one without own rounds
///   (ViewerRounds) adds no `own_rounds` entry. Agent-minted rounds of owners not in `viewers` are
///   left out. Pure.
/// \pre agent ids in `state.agents` are unique, and so are the ids in `viewers`.
[[nodiscard]] SharedSnapshot makeSharedSnapshot(WorldState const& state,
                                                std::span<std::uint64_t const> viewers);

/// \brief The snapshot a viewer acked, as it was sent.
struct SnapshotDeltaBase {
    SharedSnapshot const& snapshot;
    /// The viewer it was sent to then.
    std::optional<std::uint64_t> viewer;
};

// SnapshotGroups::parts
/// \brief The delta parts of the target for `viewer`, each decodable alone against the base;
///   nullopt when they would be more than k_max_delta_parts.
/// \detail T: the viewer's records of the target; B: the base viewer's records of the base
///   (SharedSnapshot), SnapshotRecords{} without a base. The parts decoded against B with
///   `decodeRecordDelta(B, part, AgentEntryCoding::k_fields)` and joined by joinRecordParts are T;
///   part i is `encodeRecordDelta(B, S[i], k_fields)`, S[i] holding T's head and the entries
///   packDeltaParts puts into part i. The bytes do not depend on earlier calls. Strong guarantee:
///   after an exception, later calls give the same bytes as without it.
[[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> parts(
    std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base,
    std::size_t max_part_bytes);
// entriesEncoded(), documented sum per call: every shared entry of the target (agents, projectiles,
// deployables, flags, rubber patches) on the first call with this base snapshot; 1 per own round of
// `viewer`; the owner entries as before.
```

The oracle's `viewerRecords` becomes `viewerRecords(SharedSnapshot const&, std::optional<std::uint64_t> viewer)`.

`GameHost`, class Doxygen, replacing the text at `k_full_snapshot_period`:

```cpp
///   - Snapshots: every joiner that is not delayed gets one snapshot per cadence tick, as the
///     k_snapshot_part datagrams of its delta parts in index order. Decoded, the snapshot of tick T
///     is `viewedBy(w, id)`. id is the joiner's agent id at send time; without one every agent is
///     public, and k_unspawned_agent_id stands for it in the next rule. w is state() at T without
///     explosions and without the rounds for which isRemoteAgentRound(round, id) holds; those no
///     agent minted come first, then the joiner's own, each group in world order. Its sections
///     are k_joined_snapshot_sections, from the first snapshot after a Hello on.
///   - Delta rule: an ack counts only when its tick is one of the last 64 cadence snapshots sent to
///     that joiner since its Hello or the last changeMap, and is newer than its current acked tick.
///     The base is the newest counted ack's snapshot as that joiner was sent it, while its tick is
///     among the host's last 64 cadence ticks; otherwise the parts name no base.
///   - A snapshot that needs over 255 parts is not sent and not recorded (snapshotsSkippedForSize());
///     the first one prints one line to stdout. tick() does not throw.
```

`GameClient::applySnapshot`, changed sentences:

```cpp
/// \param full Whether `authoritative` carries the viewer's rounds (SnapshotSections::k_projectiles).
///   A round it could carry and lacks has ended. false: it says nothing about rounds.
/// \detail With RemoteRoundSource::k_feed, state()'s explosions after any call are those of
///   state() before it, and `authoritative.explosions` has no effect.
```

In the equivalence paragraph for `k_feed`: `authoritative` may also differ in its explosions.

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each row before the first build and puts the numbers into the first commit message. They do not change the plan.

| Header | Target | Direct dependents, counted in the BUILD files |
|---|---|---|
| `net/messages.hpp` | `//src/unbound/net:messages` | 135; most of the tree, edited only in step 5 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 69 |
| `client/game_client.hpp` | `//src/unbound/client:game_client` | 30 |
| `client/remote_projectile_reconstructor.hpp` | same name | 12 |
| `net/snapshot_baselines.hpp`, `net/snapshot_intake.hpp` | same names | 12, 8 |
| `sync/snapshot_groups.hpp` | new with NR-1 | `game_host` and tests |

Size: 18 production files with BUILD files, in `kinematics`, `sync`, `server`, `client`, `net`, `session` and the stress client; about 120 coder turns.
That is over the usual dozen files and three modules. It stays one plan because every step leaves a working game: first the clients (step 2), which then work with the old and the new host; then the host (step 3); then seven files that only lose code (step 5).

### Derived data

- Snapshot version, kernel hash, replays, maps, tables: unchanged.
- Game version: cut at the branch end, because old and new builds no longer understand each other.
- The stress harness numbers in the runway change; step 6 measures them.

## Decisions taken for this plan

The developer delegated these; each is binding for the coder.

1. **Rounds in every snapshot; the split goes.** It costs about 0.46 KB/s per client against keeping it, about 1 %. It buys: own rounds corrected 20 times a second instead of 5; no second base; no phase; no fallback; about 250 production lines and a 518-line test file less. NR-6 and NR-9 then work on one kind of snapshot.
2. **Turret rounds of other players are sent.** The prediction uses them (they push and hurt), and they do not come through `addRemoteRounds`. A protector fires only at grenades within 10 m, in short bursts, so they are few.
3. **Flag rounds are sent.** A lean snapshot rebuilds a missing one from the flag's state, but that loses its owner and spawn tick. One or two entries during a throw are cheap.
4. **Explosions never.** Nothing on a joined client reads them.
5. **The rule lives in `kinematics`.** The server must not depend on `client`, and the function reads only state and id flags.
6. **The stress client switches to `k_feed`.** It then takes from a snapshot what a real client takes. It has no reconstructor, so it no longer flies other players' rounds at all, which a real client does. Its CPU numbers are not comparable with the report's; its byte numbers are.
7. **The snapshot format version stays.** See "Wire".

## Acceptance criteria

1. For every cadence snapshot, the decoded world equals the one `GameHost`'s class Doxygen describes, for a joiner that is alive, dead, without a body.
2. `isRemoteAgentRound` is defined once, in `unbound/kinematics/remote_round.hpp`; `sync/snapshot_groups.cpp` and `client/game_client.cpp` both use it or `isAgentMintedProjectileId`, and no other production file spells the rule out for a `ProjectileState`. (`client_session.cpp` tests a `NetGameEvent`, which has no round state. That line stays.)
3. `grep -rn "k_full_snapshot_period\|full_phase\|rounds_base\|withRoundSections\|snapshotsSentLeanForSize\|lean_head" src tests` finds nothing.
4. A `k_snapshot_part` datagram with flags bit 1 set is rejected.
5. An exact prediction stays bit-identical: `state()` is the same before and after a snapshot that agrees with it, explosions included, though the snapshot carries none.
6. `k_snapshot_format_version` and the kernel hash are not in the diff.
7. The production part of step 5's commit holds only removals and the edits they force.

## Test contract

Do not test: exact byte counts, the number of parts, private members, print texts, tuning values.

**1. `remote_round`** (new `unbound/kinematics/remote_round_test.cc`)
- `isRemoteAgentRound`: an agent-minted round of the viewer, of another agent, a turret round placed by the viewer and by another, a flag round; for a viewer without an agent.

**2. `makeSharedSnapshot`, `SnapshotGroups`** (`snapshot_groups_test`, against the oracle)
- The relation in `SharedSnapshot`'s Doxygen, for V: none; and, each listed in `viewers`: with a body and rounds; with rounds and no body; with a body and no rounds; with neither. In the world, V's rounds stand before, between and after turret rounds.
- An agent-minted round whose owner is not in `viewers` is in nobody's records.
- `parts` equals the oracle over: base none; base viewer the same, none, another; an own round that is new, changed, gone; a shared turret round that is new, changed, gone; the base being the target.
- Two viewers with rounds in one pass never get each other's, in either order of asking.
- `entriesEncoded()`: own rounds of a viewer count per call, shared rounds once per base snapshot.

**3. The host** (`snapshot_delta_test`, `snapshot_parts_test`, `snapshot_encode_oracle_test`, `game_host_test`)
- Criterion 1, with a joiner, a second joiner and the host's agent all firing, a protector firing, a flag thrown, and an explosion alive in the host's world.
- Every snapshot, the first included, has `k_joined_snapshot_sections`.
- A joiner's rounds stay in its snapshots after its death and until they end.
- More rounds of other agents than 255 parts could hold: the snapshot still goes out. More agents than fit: skipped and counted, no throw.
- The cases about phases, the lean fallback and the rounds base go.
- Cases that recognise a full snapshot by `k_full` ask for `k_joined_snapshot_sections` instead (`game_host_test`, `snapshot_delta_test`, `snapshot_parts_test`, `game_host_delay_stream_test`, `net_session_test`). With the old question they wait for a snapshot that never comes, or skip their checks and pass.
- `client_session_test`: `JoinerSeesHostDeployablesTest` withholds full snapshots to show that lean ones carry a marker. There is one kind now, so the withholding channel goes and the cases check the marker over the plain link.

**4. `GameClient::applySnapshot`** (`remote_round_feed_test`, `own_reconcile_test`)
- `k_feed`, history hit and miss, `full` true and false, `complete` false: explosions of `state()` are those from before the call.
- `k_feed`, `full`: an own round the snapshot lacks is gone afterwards; another agent's round that the snapshot lacks stays.
- An incomplete tick without the own round keeps it.
- `k_snapshots`: unchanged behaviour, explosions of the snapshot included.

**5. The header and the intake** (`messages_test`, `snapshot_baselines_test`, `snapshot_intake_test`)
- Flags bit 1 is rejected, alone and with bit 0. Round trip for the remaining fields. Delete the `WithRoundSections`, `SnapshotBaselinesRounds` and `SnapshotIntakeRounds` cases.

**Smoke scenario** (loopback, a real `GameHost` and a `GameClient` with `k_feed`, latency, jitter, loss): the client fires projectile weapons for some seconds while another agent fires too.
In every complete decoded snapshot of tick T the client's own rounds equal the host's rounds of that joiner at T, and no round of the other agent is in it.
After both stop firing and every round has ended on the host, `state()` holds none of them once a later snapshot is applied and the end events went through `endRound`.

## Playtest steps

None. What the wire carries is a test. Own shots at a real round trip are already P-NET-56, remote rounds P-NET-01 and P-NET-35; none of them is superseded.

## Sequencing

Starts after NR-1 and NR-3 are merged. Not in parallel with any piece that touches `game_host.cpp` or `snapshot_groups`. 
Every step builds `//...`, tests included. Where a step deletes a symbol, the coder deletes or adapts the test code that names it, and no more. Cases that still build but fail because they describe the old behaviour are listed in the commit message for the tester.

1. **The rule.** Add `unbound/kinematics/remote_round.hpp` and its target; move the two functions; the old headers include it. No behaviour change.
2. **The clients.** The host still sends full and lean, and both clients work with that.
   - `applySnapshot` with `full && k_feed` keeps the explosions; its Doxygen.
   - `client_session.cpp:666` and `stress_client.cpp:305` pass `hasSection(..., k_projectiles)`.
   - The stress client calls `setRemoteRoundSource(k_feed)` right after the one place where it builds its `GameClient`.
3. **The host.** In one commit:
   - `snapshot_groups` as designed, with the oracle's `viewerRecords`;
   - `GameHost` as designed, with the class Doxygen above;
   - delete `snapshot_rounds_base_test.cc` and its target.
   - Tests that name a deleted symbol: `snapshot_delta_test`, `game_host_delay_stream_test`, `client_session_test`, and NR-1's `snapshot_groups_test` and `snapshot_encode_oracle_test`.
4. **Doxygen.** Remove the words full and lean where they mean the host's cadence: the rest of `game_host.hpp` (the tick bullet, the delay switch, `changeMap`, `snapshotsSkippedForSize`, `SentSnapshot`, `Joiner`) and the sentence on full snapshots in `remote_projectile_reconstructor.hpp`. Leave `unbound/state/world.hpp` and `physics/flag_step.hpp` alone (see Follow-ups).
5. **Remove the rounds base from `net`.** `messages.{hpp,cpp}`, `snapshot_baselines.{hpp,cpp}`, `snapshot_intake.{hpp,cpp}`, `StressClient::tallyDelta` with its Doxygen, and the words "lean or full" in `encodeSnapshotAck`'s Doxygen. One commit, removals only.
   - Tests that name a deleted symbol: `messages_test`, `snapshot_baselines_test`, `snapshot_intake_test`, `snapshot_encode_oracle_test`.
6. **Measure (orchestrator, at the merge, on a quiet slot).** The stress harness with `--clients 32 --duration 30 --ping 60 --jitter 5 --tally` on `ubd_drop`, once on the commit before step 3 and once on the tip. Both runs then use the same client.
   - Per client: (`projectiles` + `explosions`) / (32 x 30 s), from the "Delta parts" line.
   - Sanity: the run before gives 5.35 KB/s, within 20 %. Otherwise the setup differs from the report's; fix that first.
   - At most 1.0 KB/s after: as planned; the number goes into the runway's "Measured facts".
   - Above 1.0 KB/s: keep the merge, since it still saves most of it, and give the planner the live round counts before NR-6 starts.

For the orchestrator at the merge:
- Runway: NR-5 is two plans; add a row for `PLAN-net-round-listing.md`, needing this one.
- `docs/status/network.md`, "Snapshots" bullet, and the `docs/STATUS.md` line on lean and full snapshots; `docs/MAP.md`: `kinematics/remote_round.hpp`.

## Follow-ups

- `narrowedRecords` (`sync/serialization.hpp`) loses its last production caller. NR-6 edits that header anyway and deletes it.
- Comments in `unbound/state/world.hpp`, `physics/flag_step.hpp` and `sync/serialization.cpp` still say "lean or full". Most of the tree includes the first, so they wait for NR-6, which rebuilds it anyway.
- `applySnapshot`'s `full` is false in production only through `complete`. The cleanup plan can remove the parameter with its test callers.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan; what NR-1 will change is cited from its plan, not from code.
- [x] No geometric or search premise. The byte price is an estimate from saved probe output; step 6 measures it, with a sanity line and a rule for each outcome.
- [x] Playtest steps: none.
- [x] Issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [ ] Blast radius: direct dependents counted, transitive counts missing (no Bazel during planning; the coder adds them). The plan is over the usual file count; the reason is given.
- [x] Simulation invariants hold: `stepWorld` is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
