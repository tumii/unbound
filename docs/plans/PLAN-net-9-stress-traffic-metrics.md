# PLAN-net-9-stress-traffic-metrics: stress harness link conditions and traffic split

Status: ready
Pair: low
Backlog source: docs/backlog/LATER-revisit-event-handling.md (the netcode review's wire budget; see PLAN-runway.md "Netcode review")
Concept sources: none (test tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The next snapshot cut has three candidates: agent deltas against extrapolation, independent snapshot datagrams, or rounds out of snapshots. Which one wins depends on how the download splits. Today only the total is known. The developer's 64-player rule (no fragmented snapshot) also needs a measured 64-client snapshot size, and issue 26-10-26-03 needs a loss run. The stress harness can give none of these: it prints totals only, and its `--ping`, `--jitter` and `--loss` flags are parsed and then ignored. This plan makes those flags work and prints the split. The game and the wire do not change.

## Scope

- In:
  - a link conditioner in `tests/stress` that delays and drops each stress client's incoming and outgoing messages per `--ping`, `--jitter` and `--loss`;
  - per-client traffic tallies: messages and bytes per message type, snapshot sizes per kind with their datagram counts, and the longest gap between applied snapshots;
  - behind a `--tally` flag: the bytes each delta spends per section and per agent entry;
  - the harness summary prints them merged over all clients;
  - four probe runs whose output goes into the last commit message.
- Out:
  - any change under `//src` or `//unbound`;
  - the CSV report columns;
  - closing 26-10-26-03 (the planner proposes it from the loss run's numbers);
  - fixing 26-10-01-18 (light loadout) or 26-09-26-11.

## Current state

- `tests/stress/stress_harness.cpp`:
  - `parseArgs` (`:49-70`) reads `--map`, `--clients`, `--duration`, `--port`, `--ping`, `--jitter`, `--loss`, `--report`, `--spectate`;
  - `:158-160` copies ping, jitter and loss into `StressClientConfig::artificial_ping_ms`, `artificial_jitter_ms`, `artificial_loss_pct`;
  - the summary (`:233-250`) prints duration, tick times, the server link's total in and out bytes, clients, deaths, total snapshots and the worst RTT.
- `tests/stress/stress_client.hpp:30-32` declares the three `artificial_*` fields. Nothing in `stress_client.cpp` reads them, so all three flags are no-ops. Checked: a 16-client run with `--loss 5` received exactly as many snapshots (4640) as one without.
- `StressClient` (`stress_client.hpp/.cpp`):
  - owns a `UdpChannel m_link` connected to the host;
  - `processDatagrams` (`stress_client.cpp:224-405`) unwraps each received message through `ReliableStream::unwrap` and dispatches on `messageType`;
  - snapshots (`:309-349`) decode through `SnapshotBaselines::decode` and are applied, remembered and acked when their tick is newer than `m_server_tick_ns`;
  - every send is a direct `m_link.send` (`:174`, `:180`, `:204`, `:213`, `:221`, `:243`, `:251`, `:339`);
  - `StressClientMetrics` (`stress_client.hpp:43-54`) counts snapshots, delta snapshots, events, bytes and RTT.
- `UdpChannel::receive` returns whole messages, with fragments reassembled and the 8-byte token stripped (`net/udp_channel.hpp:23-31`). `fragmentPayload(payload, id).size()` (`net/fragment.hpp`) is the number of wire datagrams a payload takes: 1 up to `k_max_whole_payload_bytes` = 1192, else ceil(size / 1185).
- `encodeRecordDelta` format (`sync/record_delta.hpp`): `body(head)`, six sections each `varint count` + per entry `varint key, body`, then `body(tail)`. An empty part costs 1 byte, so the delta of two empty `SnapshotRecords` is 8 bytes.
- Planning probe on `main` at `66884b7` (32 clients, 15 s, `bazel-bin/maps/drop.fpsmap`): server in 19,307.6 KB, out 21,222.6 KB, 9,280 snapshots. 16 clients: out 5,425.6 KB. That is about 44 KB/s out per client at 32 and 22.6 at 16. How it splits between snapshots and events is unknown, and estimating it is this plan's purpose.
- `tests/stress` is not covered by `scripts/dependency_rules.txt` (only `//src/unbound` and `//unbound` packages are). `unused_deps.py` does check its deps.

## Design

All new code lives in `tests/stress`. The `//tests/stress:stress_client` target has two dependents (`stress_harness`, `stress_test`).

### Link conditioner (`tests/stress/link_conditioner.hpp/.cpp`, target `:link_conditioner`, deps `//src/unbound/net:fragment`)

- `LinkConditions{ping_ms, jitter_ms, loss_pct}`. One-way delay is ping/2 plus a uniform draw from [0, jitter] ms per message, so the round trip grows by ping plus up to 2·jitter. Each message is dropped with probability 1 − (1 − loss_pct/100)^k, where k = `fragmentPayload(message, 0).size()`. A message arrives only if all k wire datagrams do, so this equals per-datagram loss for whole-message delivery. Draws use `std::mt19937` seeded per client (`input_seed`), so a run is reproducible up to thread timing.
- Released messages leave in release-time order (ties in push order). Messages can therefore be reordered when jitter > 0, as on a real link.
- `StressClient` holds two conditioners: down (every message `m_link.receive()` returns passes through it before unwrap) and up (every send is pushed, and each loop iteration ends by sending everything released). The client loop runs every 10 ms, so delays resolve to the loop period. That is the documented resolution, not a defect.
- `StressClientConfig`'s three `artificial_*` fields are replaced by `LinkConditions link`; the harness fills it from the flags.

### Traffic tally (`tests/stress/traffic_tally.hpp/.cpp`, target `:traffic_tally`, deps `//src/unbound/net:messages` (`MessageType`), `//src/unbound/sync:serialization` (`SnapshotSections`), `//src/unbound/sync:record_delta`, `//src/unbound/sync:snapshot_records`; each only as far as the code includes it, per `unused_deps.py`)

`TrafficTally` per client (in `StressClientMetrics::traffic`), merged by the harness after the threads join, so no sharing between threads.

- `by_type[b]`: messages and bytes of every message the down conditioner releases, keyed by its first byte (`k_reliable` envelopes counted as `k_reliable`).
- `inner_by_type[b]`: the same for each datagram `unwrap` produces from a `k_reliable` envelope, keyed by the inner type. It shows what the reliable stream carries without counting it twice.
- `snapshot_sizes[kind]` (a vector of byte sizes) and `snapshot_datagrams[kind]` (the sum of k). Kinds:
  - `k_raw_full`, `k_raw_lean`, `k_delta_full`, `k_delta_lean`: decoded, full when `(sections & k_full) == k_full`;
  - `k_undecoded`: `decode` returned nullopt (no base) or threw.
- `snapshots_applied`, and `max_snapshot_gap_ms`: the longest steady-clock time between two consecutive applied snapshots of this client.
- With `--tally` only (it costs client CPU):
  - `delta_part_bytes[0..7]` summed over every decoded delta snapshot (head, the six sections in `RecordSection` order, tail);
  - `owner_entry_count/bytes` and `public_entry_count/bytes` over agent entries. The owner entry is the one whose key equals `ReceivedSnapshot::owner`.
  - The client keeps its own map of tick to `snapshotRecords(world, sections, nullptr, owner)` for every snapshot it remembers, at most 64, the same set `SnapshotBaselines` holds. The base of a delta is the entry for `decodeDeltaSnapshotBaseTick`.
- `deltaPartBytes` and `deltaEntryBytes` are pure. Implementation hint, not contract: a part of `encodeRecordDelta(b, t)` costs `encodeRecordDelta(b', t').size() − 7`, where b' and t' keep only that part (other sections empty, head and tail empty). An entry costs that minus 1, with t' holding the one target record and b' the whole base section.

### Harness summary (text, read by people and the planner; not a test contract)

After the existing lines, print:

```
Link: ping=<P> ms jitter=<J> ms loss=<L> %
Received payload by type (all clients): one line per type with messages > 0, sorted by bytes:
  <type number> <name> messages=<n> KB=<x.x> share=<y.y>%
Inside reliable envelopes: same format, keyed by inner type
Snapshots <kind>: count=<n> mean=<B> p50=<B> p95=<B> max=<B> datagrams/snapshot=<x.xx> multi-datagram=<y.y>%
Snapshot gaps: applied=<n> worst max gap=<ms> mean max gap=<ms>
Delta parts (with --tally): head=<KB> agents=<KB> projectiles=<KB> explosions=<KB> deployables=<KB> flags=<KB> rubber=<KB> tail=<KB>
Agent entries (with --tally): owner mean=<B> n=<n>  public mean=<B> n=<n>
```

Type names come from a local switch over the `MessageType` values the server sends (snapshot, delta_snapshot, reliable, reliable_ack, pong, welcome, roster, stats, session_info, hit_confirm, spawn_markers, match_state, sim_rules, chat_line, match_event, join_refused, team_assigned, agent_loadouts, action_verdicts, game_events, damage_taken, voice_line, server_info); any other byte prints as `?`. Percentiles use `nearestRankPercentile`.

### Public API sketch

```cpp
// tests/stress/link_conditioner.hpp

/// \brief Artificial link conditions for one direction of a stress client's link.
struct LinkConditions {
    int ping_ms = 0;        ///< round-trip delay added in total; each direction adds ping_ms / 2
    int jitter_ms = 0;      ///< each message adds a uniform extra delay in [0, jitter_ms] ms
    double loss_pct = 0.0;  ///< per wire datagram, in percent
};

/// \brief The probability that a message of `datagrams` wire datagrams is lost when each datagram
///   is lost independently with probability loss_pct / 100: 1 - (1 - loss_pct / 100)^datagrams.
/// \pre 0 <= loss_pct <= 100.
/// \detail 0 for datagrams == 0 or loss_pct == 0; 1 for loss_pct == 100 and datagrams >= 1. Pure.
[[nodiscard]] double messageLossProbability(double loss_pct, std::size_t datagrams);

/// \brief Delays and drops whole messages as LinkConditions describe, for one direction.
/// \detail Not thread-safe; one per direction per client.
class LinkConditioner {
   public:
    using Clock = std::chrono::steady_clock;

    /// \pre conditions.ping_ms >= 0, conditions.jitter_ms >= 0, 0 <= conditions.loss_pct <= 100.
    LinkConditioner(LinkConditions conditions, std::uint32_t seed);

    /// \brief Offers one message at `now`. It is dropped with probability
    ///   messageLossProbability(loss_pct, fragmentPayload(message, 0).size()); otherwise it is
    ///   held until now + ping_ms / 2 (integer ms) + a uniform whole number of ms in
    ///   [0, jitter_ms].
    /// \detail With loss_pct == 0 nothing is dropped; with loss_pct == 100 every message is. The
    ///   same seed and the same calls give the same drops and delays.
    void push(Clock::time_point now, std::vector<std::byte> message);

    /// \brief Removes and returns every held message whose release time is at or before `now`,
    ///   ordered by release time, ties in push order. With all conditions 0, a message pushed at
    ///   t is released by release(t).
    [[nodiscard]] std::vector<std::vector<std::byte>> release(Clock::time_point now);

    /// \brief The number of messages held (pushed, not dropped, not yet released).
    [[nodiscard]] std::size_t held() const;
};
```

```cpp
// tests/stress/traffic_tally.hpp

/// \brief How a received snapshot datagram arrived and decoded.
enum class SnapshotKind : std::uint8_t { k_raw_full, k_raw_lean, k_delta_full, k_delta_lean,
                                         k_undecoded };
inline constexpr std::size_t k_snapshot_kind_count = 5;

/// \brief The kind of a snapshot datagram of type `type` (k_snapshot or k_delta_snapshot) whose
///   decode gave `sections`, or nullopt when it did not decode: full when
///   (sections & k_full) == k_full, else lean; k_undecoded for nullopt. Pure.
/// \pre type is MessageType::k_snapshot or MessageType::k_delta_snapshot.
[[nodiscard]] SnapshotKind snapshotKind(MessageType type, std::optional<SnapshotSections> sections);

/// \brief Messages and bytes counted for one key.
struct MessageTally {
    std::int64_t messages = 0;
    std::int64_t bytes = 0;
};

/// \brief One stress client's received traffic, as the stress harness summary reports it.
struct TrafficTally {
    std::array<MessageTally, 256> by_type{};        ///< every received message, by its first byte
    std::array<MessageTally, 256> inner_by_type{};  ///< datagrams inside k_reliable envelopes
    std::array<std::vector<std::size_t>, k_snapshot_kind_count> snapshot_sizes{};
    std::array<std::int64_t, k_snapshot_kind_count> snapshot_datagrams{};
    std::int64_t snapshots_applied = 0;
    double max_snapshot_gap_ms = 0.0;
    std::array<std::int64_t, k_record_section_count + 2> delta_part_bytes{};  ///< --tally only
    std::int64_t owner_entry_count = 0;   ///< --tally only
    std::int64_t owner_entry_bytes = 0;   ///< --tally only
    std::int64_t public_entry_count = 0;  ///< --tally only
    std::int64_t public_entry_bytes = 0;  ///< --tally only

    /// \brief Adds `other` into this: every count, byte sum and part sum added, size vectors
    ///   appended, snapshots_applied added, max_snapshot_gap_ms the larger of the two.
    void merge(TrafficTally const& other);
};

/// \brief The bytes encodeRecordDelta(base, target) spends on each part: index 0 the head body,
///   1 + s for RecordSection s (its count varint and its entries), k_record_section_count + 1
///   the tail body.
/// \detail The parts sum to encodeRecordDelta(base, target).size(). A part depends only on the
///   same part of base and target, so changing one section of target changes only its entry.
///   Pure.
/// \pre base and target satisfy encodeRecordDelta's precondition.
[[nodiscard]] std::array<std::size_t, k_record_section_count + 2> deltaPartBytes(
    SnapshotRecords const& base, SnapshotRecords const& target);

/// \brief The bytes encodeRecordDelta(base, target) spends on each entry of `section`, in
///   target order: the entry's key varint and its body.
/// \detail The varint length of the section's record count plus the sum of these equals
///   deltaPartBytes(base, target)[1 + section]. An entry equal to the first base record with its
///   key costs varint length of the key + 1. Pure.
/// \pre as deltaPartBytes.
[[nodiscard]] std::vector<std::size_t> deltaEntryBytes(SnapshotRecords const& base,
                                                       SnapshotRecords const& target,
                                                       RecordSection section);

/// \brief The nearest-rank q-quantile of `values`: the value at 1-based rank ceil(q * n) of the
///   sorted values (rank 1 for q == 0); 0 for empty `values`. Pure.
/// \pre 0 <= q <= 1.
[[nodiscard]] std::size_t nearestRankPercentile(std::vector<std::size_t> values, double q);
```

`StressClientMetrics` gains `TrafficTally traffic;`. `StressClientConfig` replaces the three `artificial_*` fields with `LinkConditions link;` and gains `bool tally = false;`. The harness gains `--tally` and passes it on. Each new `traffic_tally.hpp` field carries a one-line `///<` comment saying what it counts; the struct-level `\brief` above names no plan.

### Blast radius

No `//src` or `//unbound` header changes. `//tests/stress:stress_client` has 2 dependents. Files: 8 (`link_conditioner.hpp/.cpp`, `traffic_tally.hpp/.cpp`, `stress_client.hpp/.cpp`, `stress_harness.cpp`, `tests/stress/BUILD.bazel`), one module, about 60 coder turns.

### Derived data

None. MAP's `tests/stress` line gains "link conditions and a traffic split" (orchestrator).

## Acceptance criteria

1. `--ping`, `--jitter`, `--loss` reach `LinkConditioner`; with all three 0 a run behaves as before (every message passes in the loop iteration that received it).
2. `messageLossProbability`, `LinkConditioner`, `snapshotKind`, `TrafficTally::merge`, `deltaPartBytes`, `deltaEntryBytes`, `nearestRankPercentile` behave as their Doxygen states (tests in `tests/stress`).
3. The harness summary prints the lines of the Design's summary block. The `--tally` lines appear only with `--tally`.
4. The last step's commit message holds the full summary output of these four runs, each `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15` plus:
   a. `--clients 32`;
   b. `--clients 32 --tally`;
   c. `--clients 64 --tally`;
   d. `--clients 16 --loss 5 --ping 60 --jitter 10`.
   Run c may report a tick budget above 100 %. It is recorded as it is, not tuned.
5. Run d's summary shows the link conditions took effect: "Worst RTT" at least 60 ms, and fewer snapshots applied per client than run a's per-client count.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`messageLossProbability`:
- loss 0 → 0;
- loss 100 with 1 and 9 datagrams → 1;
- 0 datagrams → 0;
- loss 5 with 1 datagram → 0.05 and with 9 datagrams → 1 − 0.95^9 (compare within 1e-12);
- monotone in datagrams.
- Precondition violations (negative, above 100) are undefined and not tested.

`LinkConditioner`:
- All 0: push at t, release(t) returns it; several pushes come back in push order.
- ping 60: nothing at t + 29 ms; everything at t + 30 ms.
- jitter 10, ping 0: each message is released at a time in [t, t + 10 ms]. Over 1000 messages, release order is by release time and some pairs are reordered relative to push order.
- loss 100: every message is dropped, `held()` stays 0.
- Loss 5, one-datagram messages: 10,000 messages, dropped count in [413, 587] (500 ± 4σ, σ ≈ 21.8).
- Loss 5, 9-datagram messages: 10,000 messages of 9 × 1185 bytes, survivors in [6,109, 6,496] (0.95^9 = 0.6302, so 6,302 ± 4σ, σ ≈ 48.3).
- Same seed and calls: identical results; different seeds: the drop patterns differ.

`snapshotKind`:
- the four decoded combinations;
- sections with `k_full` plus `k_per_viewer | k_expiry_ticks` count as full;
- `k_projectiles` alone counts as lean;
- nullopt → `k_undecoded`.

`TrafficTally::merge`:
- counts and bytes add;
- size vectors append;
- the max gap is the larger;
- merging an empty tally changes nothing.

`deltaPartBytes` / `deltaEntryBytes`:
- Parts sum to `encodeRecordDelta(base, target).size()` for: empty records; equal records; one changed agent; added and removed projectiles; head change; tail change.
- Equal records: head 1, tail 1, section part = varint(count) + Σ(varint(key) + 1).
- Changing one record of one section changes only that section's part and only that entry.
- Entries sum with the count varint to the section part.
- An entry with no base record costs more than the same entry against an equal base.

`nearestRankPercentile`:
- empty → 0;
- {5} → 5 for q 0, 0.5, 1;
- {1..100}: q 0.5 → 50, q 0.95 → 95, q 1 → 100;
- unsorted input gives the same results.

Smoke (`stress_test`, existing UDP fixture):
- One `StressClient` against a `GameHost` for 300 ticks with default conditions: `traffic.by_type` holds snapshot or delta-snapshot bytes; `snapshots_applied > 0`; `snapshot_sizes` holds as many entries as `snapshots_received`.
- A second run with `link.ping_ms = 200` and nothing else: the client's `avg_rtt_ms` is at least 200, while the first run's is below 200. Each direction adds at least 100 ms, so this holds whatever the thread timing. Loss is covered by the unit cases above: a lossy UDP smoke would need retries to connect and would be flaky.

Must not be tested: the harness's printed text, exact byte sizes of real snapshots, probe numbers.

## Playtest steps

None (tooling only; the probe runs are the check).

## Sequencing

1. `link_conditioner.hpp/.cpp` and the `:link_conditioner` target.
2. `traffic_tally.hpp/.cpp` and the `:traffic_tally` target.
3. `StressClient`: `LinkConditions link` and `bool tally` in the config (the three `artificial_*` fields go), both conditioners on every receive and send, `TrafficTally` filled; `:stress_client` gains the two deps. The harness still builds because its three assignments are switched to `cfg.link` in this step.
4. Harness: `--tally`, merged tallies, the summary lines.
5. The four probe runs; their summaries in this step's commit message (an empty commit is acceptable).

Runs beside any plan, net-8 included (disjoint files; net-8's probe and this plan's run a measure different directions).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (σ = sqrt(n·p·(1−p)) for n = 10,000 with p = 0.05 and p = 0.95^9), and every criterion was recomputed.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data: none.
- [x] No playtest; no issue closed; no "with tests" in coder steps.
- [x] No dependency rule applies to `tests/stress`; deps are first-party targets the code includes.
- [x] Blast radius filled in; no shared header.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
