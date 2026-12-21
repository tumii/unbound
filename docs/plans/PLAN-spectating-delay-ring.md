# PLAN-spectating-delay-ring: the delayed stream's wire format and the server's ring

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md (untracked, deleted since; quoted here): "pure spectators: shall get all the information, BUT have a configurable spectator delay (default: 0s, competitive server config: 60s)"
Concept sources: guidance/unbound - spectating.csv row "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters". Runway `PLAN-RUNWAY-spectating.md` decisions D1, D2, D17.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

This plan adds the two pure parts of the delayed stream:
- the messages a delayed spectator receives, with the decoder that rebuilds the replay's world bytes from them;
- the server's ring, which records the match once and says which part is old enough to send.

Nothing sends them yet. L2b wires the ring into `GameHost`, L3 plays the stream on the client.

## Scope

- In:
  - message types `k_delay_batch` and `k_delay_state`;
  - `net/delay_stream.hpp`: codecs and `DelayWorldDecoder`;
  - `server/delay_ring.hpp`: `DelayRing`.
- Out:
  - `GameHost`, sessions and client behaviour. The two exhaustive type switches ignore the new types.
  - A game version cut (runway, "Branch end").
  - Snapshot format and kernel hash: no world layout changes.

## Measured facts

From `probes/spectating-2/` and `probes/spectating-3/` (BASE 2bfd44427): 32 clients, ctf, 120 s on each of two maps, every sanity line passed.

| | katabatic_ta | dangerous_crossing_ta |
|---|---|---|
| live client, KB/s | 48.2 | 40.1 |
| replay records sent as they are, KB/s | 170.8 | 129.5 |
| **record-delta batches (this plan), KB/s** | **77.7** | **59.0** |
| of that, messages | 17.6 | 17.8 |
| largest batch, bytes | 14690 | 11299 |
| encode, mean ms per tick | 0.041 | 0.044 |

- The rule fixed before the run was at most 2 times a live client and at most 128 KB/s. The replay's own byte delta fails it; the record delta passes (1.61 and 1.47 times).
- In 2400 of 2400 worlds per run, the decoded records joined back to the exact target.
- Two denser variants (`k_expiry_ticks`, `k_per_viewer`) save 3 to 12 % more but no longer give the replay's bytes. Not used.
- 300 s of batches is about 23 MB at 77.7 KB/s.

## Current state (read at 2bfd44427 on `feature/spectating`)

- **Recording** (`src/unbound/replay/recorder.hpp`): a `k_low` recording holds the world every `k_low_period_ticks` (5) ticks as `serializeWorldState(world, k_full | k_loadouts | k_presentation, &presentation)`, a key at least every `k_keyframe_period_ticks` (500) ticks, and after each key the convergent messages.
- **`replay::StreamMemory`** (`replay/stream_memory.hpp`, target `//src/unbound/replay:recorder`) keeps the latest datagram of each convergent type. `replay::isRecordedMessage(Role, MessageType)` says what a recording keeps.
- **Record delta:** `snapshotRecords` (`sync/serialization.hpp`), `encodeRecordDelta` and `decodeRecordDelta` with `AgentEntryCoding::k_fields` (`sync/record_delta.hpp`), `joinSnapshotRecords` (`sync/snapshot_records.hpp`): the join of `snapshotRecords(...)` equals `serializeWorldState(...)` with the same arguments.
- **Messages** (`src/unbound/net/messages.hpp`): `MessageType` is dense, `k_respawn_refused = 47` is the last. `messageType` rejects bytes from `k_num_messages` on. Exhaustive switches: `GameHost::handleDatagram` (`server/game_host.cpp:1950`) and `session/client_session.cpp:1103`.
- **Dependency rules:** `net -> sync`, `server -> net`, `server -> replay` and `server -> sync` are allowed (`scripts/dependency_rules.txt`).

## Design

1. **A batch** covers 1 to 5 consecutive host ticks: the world after its first tick, and the messages of all its ticks. A batch closes after `k_low_period_ticks` ticks, or early when the map generation changes, because the next tick must open a new batch with the new map's world.
2. **Keys.** A batch is a key when it is the first one, when its map generation differs from the previous batch's, or when at least `k_keyframe_period_ticks` ticks have passed since the last key's first tick. A key's world is encoded against empty records, any other against the previous batch's world. A key carries the convergent messages, at offset 0 and ahead of the tick's own.
3. **Time** is the ring's own tick count, starting at 0 and never reset, so it runs on across map changes.
4. **Encoded once.** The ring keeps each closed batch as its finished datagram, and every spectator is sent the same bytes.
5. **Due.** A batch is due at delay D when its last tick is at least D ticks before the newest tick. So no spectator ever gets anything younger than D.
6. **Retention.** The ring drops whole segments (a key and the batches up to the next key) from the front, as long as the following segment's key is already due at `retain_ticks`.

### Public API sketch

`src/unbound/net/messages.hpp`: two enumerators after `k_respawn_refused`:

```cpp
    k_delay_batch = 48,  ///< server -> a delayed joiner: one DelayBatch (reliable)
    k_delay_state = 49,  ///< server -> client: whether it watches delayed (reliable)
```

`src/unbound/net/delay_stream.hpp` (new, target `//src/unbound/net:delay_stream`; deps `:messages`, `//src/unbound/sync:record_delta`, `:serialization`, `:snapshot_records`, `:varint`):

```cpp
/// \brief The most ticks one DelayBatch covers.
inline constexpr std::uint8_t k_delay_batch_max_ticks = 5;
/// \brief The most messages one decoded DelayBatch may hold.
inline constexpr std::size_t k_max_delay_batch_messages = 4096;
/// \brief The sections of a delayed world: a replay world record's.
inline constexpr SnapshotSections k_delay_world_sections =
    SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_presentation;

/// \brief One datagram the host fed to the match's record, and the batch tick it belongs to.
struct DelayMessage {
    std::uint8_t tick_offset = 0;  ///< 0 = the batch's first tick
    std::vector<std::byte> datagram;
    bool operator==(DelayMessage const&) const = default;
};

/// \brief A run of 1 to k_delay_batch_max_ticks host ticks of the delayed match.
struct DelayBatch {
    std::uint64_t first_tick = 0;  ///< in the ring's ticks, which never restart
    std::uint8_t tick_count = 1;
    std::uint32_t map_generation = 0;
    bool key = false;
    /// The world after the first tick: encodeRecordDelta(base, records, k_fields), `records` being
    /// snapshotRecords(world, k_delay_world_sections, &presentation) and `base` empty for a key,
    /// else the previous batch's records.
    std::vector<std::byte> world_delta;
    std::vector<DelayMessage> messages;  ///< in feed order, tick_offset non-decreasing
    bool operator==(DelayBatch const&) const = default;
};

/// \brief A k_delay_batch datagram: the type byte, `varint first_tick`, `u8 tick_count`,
///   `varint map_generation`, `u8 key` (0/1), `varint` length and bytes of world_delta, `varint`
///   message count, then per message `u8 tick_offset`, `varint` length, bytes.
/// \pre 1 <= tick_count <= k_delay_batch_max_ticks; every tick_offset < tick_count, non-decreasing;
///   at most k_max_delay_batch_messages messages.
[[nodiscard]] std::vector<std::byte> encodeDelayBatch(DelayBatch const& batch);
/// \brief The inverse of encodeDelayBatch.
/// \throws std::runtime_error ("net message: ...") on another type byte, a truncated field, a
///   length past the end, a tick_count, key byte, tick_offset or message count outside the
///   precondition, a map_generation above UINT32_MAX, or bytes after the last message. Every
///   length is checked before it is allocated.
[[nodiscard]] DelayBatch decodeDelayBatch(std::vector<std::byte> const& datagram);

/// \brief Whether the recipient watches delayed, and by how much.
struct DelayStateData {
    bool delayed = false;
    std::uint16_t delay_s = 0;  ///< the server's spectator delay; also sent when not delayed
    /// Whole seconds (rounded up) until the first batch is due; 0 when one is due already or when
    /// not delayed. What the client counts down from while it has no picture.
    std::uint16_t starts_in_s = 0;
    bool operator==(DelayStateData const&) const = default;
};
/// \brief A k_delay_state datagram: the type byte, `u8 delayed` (0/1), `u16 delay_s`,
///   `u16 starts_in_s`, little-endian.
[[nodiscard]] std::vector<std::byte> encodeDelayState(DelayStateData const& state);
/// \throws std::runtime_error on another type byte, a size other than 6 bytes or a delayed byte
///   above 1.
[[nodiscard]] DelayStateData decodeDelayState(std::vector<std::byte> const& datagram);

/// \brief Rebuilds the recorded world bytes from batches fed in order.
class DelayWorldDecoder {
   public:
    /// \brief `batch`'s world as serializeWorldState(world, k_delay_world_sections,
    ///   &presentation) wrote it (a replay's k_world_key payload).
    /// \detail nullopt, with the state unchanged, for a non-key batch that does not continue the
    ///   last decoded one: before any key, or when its first_tick is not the last batch's
    ///   first_tick + tick_count. A key always decodes and starts the chain anew.
    /// \throws std::runtime_error when the delta does not decode (decodeRecordDelta); the state is
    ///   then unchanged.
    [[nodiscard]] std::optional<std::vector<std::byte>> feed(DelayBatch const& batch);

   private:
    std::optional<SnapshotRecords> m_records;
    std::uint64_t m_next_tick = 0;
};
```

`src/unbound/server/delay_ring.hpp` (new, target `//src/unbound/server:delay_ring`; deps `//src/unbound/net:delay_stream`, `:messages`, `//src/unbound/replay:recorder`, `:format`, `//src/unbound/sync:record_delta`, `:serialization`, `:snapshot_records`, `//unbound/state:world`, `:agent_presentation`):

```cpp
/// \brief The match as delayed spectators get it: every host tick recorded once, as encoded
///   k_delay_batch datagrams numbered 0, 1, 2, ...
class DelayRing {
   public:
    /// \brief An empty ring that keeps at least `retain_ticks` of the past.
    /// \pre retain_ticks > 0.
    explicit DelayRing(std::int64_t retain_ticks);

    /// \brief Queues `datagram` for the coming tick() call. Kept only when
    ///   replay::isRecordedMessage(Role::k_server, type) holds; an empty or unknown one is
    ///   ignored.
    void observe(std::vector<std::byte> const& datagram);

    /// \brief Records one host tick: the world after it and the messages observed since the
    ///   previous call.
    /// \detail Opens a batch when none is open (its world is `world`), closes the open one before
    ///   that when `map_generation` differs from it, and closes the batch once it covers
    ///   k_delay_batch_max_ticks ticks. A batch is a key when it is the ring's first, when its map
    ///   generation differs from the previous batch's, or when its first tick is at least
    ///   replay::k_keyframe_period_ticks after the last key's. A key's messages start with the
    ///   latest datagram of each convergent type (StreamMemory::convergentMessages, this tick's
    ///   included). Then drops old segments: while the second-oldest key batch is due at
    ///   `retain_ticks`, every batch before it.
    void tick(WorldState const& world, WorldPresentation const& presentation,
              std::uint32_t map_generation);

    /// \brief The number of the newest key batch due at `delay_ticks`; nullopt when none is.
    /// \detail A batch is due at `delay_ticks` when it is closed and its last tick is at least
    ///   that many ticks before the newest recorded tick.
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::optional<std::uint64_t> startFor(std::int64_t delay_ticks) const;

    /// \brief The datagram of batch `number` when it is held and due at `delay_ticks`, else
    ///   nullptr. Valid until the next tick().
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::vector<std::byte> const* dueBatch(std::uint64_t number,
                                                         std::int64_t delay_ticks) const;

    /// \brief How many more ticks must be recorded until startFor(delay_ticks) has a value; 0 when
    ///   it has one. For an empty ring: delay_ticks + k_delay_batch_max_ticks.
    /// \detail Exact unless the ring's first batch closes early (a map change inside it).
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::int64_t ticksUntilStart(std::int64_t delay_ticks) const;

    /// \brief The number of the oldest held batch (always a key); nullopt while none is closed.
    [[nodiscard]] std::optional<std::uint64_t> oldest() const;

    /// \brief The summed size of the held datagrams.
    [[nodiscard]] std::size_t bytes() const;
};
```

### Blast radius

`bazel query 'rdeps(//..., <target>)'`:

| Changed header | Target | Dependents |
|---|---|---|
| `net/messages.hpp` (two enumerators) | `//src/unbound/net:messages` | 259 |
| `net/delay_stream.hpp`, `server/delay_ring.hpp` (new) | new targets | 0 |

Files: `messages.hpp`; `delay_stream.hpp`, `.cpp`; `delay_ring.hpp`, `.cpp`; `net/BUILD.bazel`; `server/BUILD.bazel`; and one case label each in `game_host.cpp` and `client_session.cpp`. That is 9 files, about 60 coder turns.

### Derived data

- The wire gains two types: the game version cut at the branch end covers it.
- `isRecordedMessage` and `isConvergentMessage` stay false for both new types.

## Acceptance criteria

1. A world fed through `DelayRing`, `decodeDelayBatch` and `DelayWorldDecoder` equals `serializeWorldState(world, k_delay_world_sections, &presentation)` byte for byte, for keys and deltas, across a map generation change.
2. No batch that `dueBatch` or `startFor` returns holds a tick younger than `delay_ticks`.
3. The ring never drops a segment needed to start at `retain_ticks`, and its size stops growing once more than `retain_ticks` plus one segment has been recorded.
4. A client from this commit ignores both new types; the host ignores them from a peer.
5. `bazel test //...` is green.

## Test contract

- **Codecs:** round trips of a key batch, a delta batch, 1 and `k_delay_batch_max_ticks` ticks, no messages, and an empty world delta. Every truncation length throws, and so does each out-of-range field of the `\throws` list. The same for the delay state with `delay_s` and `starts_in_s` at 0 and 65535.
- **`DelayWorldDecoder`:** key then deltas; a delta before any key; a delta after a gap; a key after a gap; a corrupt delta throws and the next good batch still decodes.
- **`DelayRing`:**
  - batch boundaries: a batch closes at its last tick, and early on a generation change;
  - keys at the first batch, at a generation change and at the period;
  - a key's convergent group comes ahead of its tick's messages; a non-recorded type is dropped;
  - `startFor` one tick before and at the moment the first key is due; `dueBatch` of a batch not yet due, not yet closed, dropped, and unknown;
  - `delay_ticks` 0;
  - `ticksUntilStart` on an empty ring, part way, one tick before the start and after it: recording exactly that many ticks gives `startFor` a value, one fewer does not;
  - retention, criterion 3.
- **Smoke:** a `GameHost` with two bots over `LoopbackLink`, run for 1200 ticks with its record feed on. Its feed, state and presentation go through a `DelayRing`; the batches from `startFor(300)` on decode to the host's worlds of those ticks.
- **Must not be tested:** encoded sizes and timings.

## Playtest steps

None.

## Sequencing

1. The enumerators and the two case labels (ignored). `bazel build //...`.
2. `net/delay_stream`.
3. `server/delay_ring`.
4. `bazel test //...`.

Each step builds on its own.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function has `\brief`, and `\pre` where real.
- [x] Numbers: 5 and 500 ticks are the recorder's constants; the message cap is about 40 times the measured messages per batch (about 5; 12109 messages in 2400 batches), a bound against hostile input only.
- [x] Every "Current state" claim is cited from code read at 2bfd44427.
- [x] Probes `spectating-2` and `spectating-3` are cited with their BASE.
- [x] No playtest step.
- [x] New edges `net:delay_stream -> sync` and `server:delay_ring -> net, replay, sync, state` are allowed by `scripts/dependency_rules.txt`.
- [x] Blast radius filled; the widely included header gets two enumerators in its own first step.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
