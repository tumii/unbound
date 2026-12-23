# PLAN-net-compact-events: game events without what both sides already know

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; piece NR-7 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, finding B3 of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). Needs NR-3 (`PLAN-net-unordered-events.md`) and NR-5b (`PLAN-net-round-listing.md`) merged.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Game events are 27 % of a client's downlink. Much of an event repeats something the receiver already has: the tick, the place of a blast, the path of a round.
After this plan a tick's events take about 96 bytes instead of 119 at 32 clients, about 2.2 KB/s less per client. No information is lost, and nothing changes in what a player sees.

## Scope

- In:
  - a new layout of `k_game_events`: whole ticks against one header tick, the map generation as a varint, an explosion and the despawn of its round as one entry, a short form for the pellets of one shot;
  - a despawn's position on the live stream as a small offset from the round's launch line;
  - the three readers of a despawn's position (all of them read recordings) work it out from the round's fire event.
- Out:
  - `k_round_listing`, `k_hit_confirm`, `k_damage_taken`, the reliable bundle, the snapshot layout;
  - `unbound/state/events.hpp` and everything in the simulation;
  - bit-packed positions and velocities (see "Follow-ups");
  - a short form for turret and mine ids: they are rare, and the 10-byte varint carries them.

## Current state

Read at `8795d7398`, before NR-1 to NR-5b are built. **Where a name differs from the merged code, follow the code.** Taken from the earlier plans:
- NR-3: batches arrive out of order; an end may arrive before its fire. `ReplayRoundQueue` keeps an end that it read before its fire. `HeldGameEvents` and the session read the generation with `decodeGameEventsMapGeneration`.
- NR-4: `k_reliable_chunk_bytes` falls from 1163 to 1158.
- NR-5b: `GameHost` marks a joiner that lost a tick's events. The list it sends holds round states, not events, and does not change here.

The codec is `src/unbound/net/game_events.{hpp,cpp}`:
- Header: type, u32 map generation, u8 count: 6 bytes.
- Entry: kind, tick as the zigzag varint of the ns since the previous event (the first one absolute), owner, `id XOR (owner << 32)`, weapon, position, velocity.
- `encodeGameEventBatches` cuts a tick's events greedily by size. Each message starts afresh, so each decodes alone.

Users of the encoder:

| Encoder call | Stream |
|---|---|
| `GameHost::tick` (`server/game_host.cpp:2892`) | live, to every joiner that is not delayed |
| `recordedGameEventDatagrams` (`server/record_feed.cpp`) | host recordings and the delayed spectator stream |
| `deducedBounceDatagrams` (`session/session_feed.cpp:488`) | bounces a client adds to its own recording |

A joined client records the live datagrams as they arrive (`replay.clientMessage`).

**Who reads what of an end event.** Each consumer was read for this plan:

| Consumer | Explosion | Despawn | Despawn position |
|---|---|---|---|
| `RemoteProjectileReconstructor::ingest` | id, tick | id, tick; same branch as the explosion | not read |
| `GameClient::endRound` (session loop) | id, tick | id, tick; the earlier tick wins | not read |
| `RemoteExplosionFeed`, `liveNetEventSounds`, `own_blast_leads`, `playbackSoundEvents` | all | ignored | not read |
| Stress client, `playtest_facts` | - | ignored | not read |
| `fatalShotTime` (`session_feed.cpp`) | owner, id, weapon | same | not read |
| `ReplayRoundQueue::addEvents` | first end per id counts | same | **read, only with the round's fire** |
| `backfillRounds` (`replay/round_backfill.cpp`) | first end per id counts | same | **read, only with the fire** |
| `findHighlights` (`replay/highlights.cpp`) | first end per id counts | same | **read, only with the fire** |

So no live consumer uses a despawn's position. Only readers of recordings do, and each of them skips a round whose fire it does not have.

**Are all event times whole ticks?** Yes, in every event a host makes:
- `stepWorld` stamps explosions, despawns, swings, bounces and turret fires with the tick it produces.
- A fire or a throw carries its action's tick, which may be up to 20 ticks old. `decodeActionsBatch` rebuilds that tick as a count times `k_physics_tick_ns`, so a hostile client cannot send another.
- An attach in a late round's catch-up carries the catch-up tick (`catchUpLateRound`), also whole.
- Tests and hostile peers can encode anything, so the layout has an escape.

**What differs from the report:**
- The id does not repeat the owner: it is already written as `id XOR (owner << 32)`, 1 to 2 bytes. In a batch of 6 events a second event of the same owner is rare, except the pellets of one shot.
- "Every explosion comes with a despawn" holds for rounds only. A mine's blast has no despawn. A settled hover mine has a despawn without a blast.

Measured (report, `/ai/unbound/probes/netcode-review-1/`, BASE `d9eb06fec`, `ubd_drop`):

| Run | Ticks with events | Bytes | Fires | Explosions | Despawns | Bytes per batch |
|---|---|---|---|---|---|---|
| `me_32.txt`, 32 clients | 1096 | 130486 | 3387 | 154 | 3375 | 119.1 |
| `hol_1.txt`, 12 clients, 60 ms, 1 % loss | 2089 | 124496 | 2844 | 121 | 2840 | 59.6 |

In both runs every explosion had a despawn of the same id.

## Design

### Decisions

Nobody could be asked while this was written; the developer delegated these.

1. **A despawn's position is sent relative to the launch line, not to the flown path.** See the next section.
2. **One header tick per message**, the greatest whole tick of the tick's events. Nearly every event has it, so its tick costs nothing: it is a code in the head byte. A late fire writes how many ticks it is older.
3. **An explosion and its despawn are one entry on the wire and two events in memory.** `toNetEvents` puts the despawn directly behind its explosion, the encoder joins such neighbours, and the decoder gives both back in that order. So no consumer changes.
4. **No reference across messages.** Owner and id are never relative to an earlier batch, since NR-3 delivers batches in any order. Within a message, an entry may continue the one before it ("same shot").
5. **Recordings made by the host keep absolute positions.** They need no fire to be read. They use the same encoder, so they shrink too.
6. **The count byte stays**, so a message that was cut at an entry's end is still noticed.

### The position of a despawn

The report proposes a flag "the round ended where its undisturbed path is". Both sides would fly the round from its fire event. Checked case by case:

| Case | Does the flown path hold? |
|---|---|
| Round that hits terrain or a structure | yes: `stepProjectile` with the map gives the same mm |
| Late round (fired up to 20 ticks ago) | yes: the host steps it from its fire tick too |
| Round that hits an agent | no: it stops inside the tick, so a difference is needed |
| Bounce, sticky round | only where it met no agent, deployable or rubber patch |
| Round near a deployable or patch | no: the client does not know the past ones. The host would have to fly a second, map-only path; the live round's own path is not enough |
| Turret round | yes |
| Flag round | has no fire event and no path |
| Warped round | irrelevant: the warp changes only the drawing |
| Client without the fire (joined later, lost events) | cannot fly it |
| End that arrives before its fire (NR-3) | cannot fly it yet, but it is recorded at once |
| Delayed viewer | gets the host's recording feed, absolute |
| Replay | the readers have no map: `backfillRounds` gets the records only, `ReplayRoundQueue` only worlds |

The last four rows are holes for the only readers there are. Closing them needs a map in every reader, or a client that rewrites and delays its recording. The host would also step every round twice: 11.3 more `stepProjectile` calls per tick at 32 players (the `projs=` samples of `run_32_60_0.txt`), and the client as many.

**Chosen instead: the straight launch line.** Every reader that wants the position has the fire event: a point, a velocity and a tick. The end position is written as
- how far before the end of its tick the round stopped, in 1/128 of a tick, and
- what is left to the exact position, in mm.

This is integer arithmetic on fields of the fire. No map, no stepping, no deployables, the same on every machine, and exact for every path: a bounce, an agent, a late round or a round pushed by another one only makes the rest larger. When the offset is not shorter than the plain position, the host sends the plain position. That is the escape for bounced rounds, long arcs and rounds whose fire the host no longer has.

A client without the fire gets an end whose position it cannot work out. It never needs it: see the table above. The id, the tick, the owner and the weapon are always there.

Bytes, for a bullet at 833 m/s (the fastest non-beam row): one unit is 65 mm of flight, so the rest is at most 33 mm per axis plus gravity and rounding: 1 + 3 bytes. Today it is about 7 on `ubd_drop` and 9 on a large map. Gravity makes z take 2 bytes after about 11 ticks of flight.
**What this gives up against the flag:** at most the 4 bytes, and only for a round that ended on terrain or a structure. At 2.94 plain despawns per tick that is at most 12 bytes per batch, 1.2 KB/s or 3 % of the downlink at 32 players. For a round that hit an agent it gives up nothing, since the flag needs a difference too.

### Wire format

Varints are unsigned LEB128, "zigzag" is zigzag then LEB128 (`sync/varint.hpp`).

Header: `u8 type | varint map_generation | zigzag header_tick | u8 entry_count`. `header_tick` counts whole ticks (`k_physics_tick_ns`).

Entry: `u8 head`, then the parts the head asks for, in this order: tick, owner, id, weapon, the form's own fields.

| Head bits | Meaning |
|---|---|
| 0-2 | form: 0 fire, 1 explosion, 2 despawn, 3 attach, 4 bounce, 5 melee swing, 6 explosion and despawn, 7 despawn at a launch offset |
| 3-4 | tick: 0 = the header tick, nothing written; 1 = `varint n`, n ticks before the header tick; 2 = zigzag of the ns, absolute; 3 is invalid |
| 5 | same shot: owner, id and weapon are not written |
| 6-7 | 0; anything else is invalid |

| Form | Fields after the tick |
|---|---|
| fire, bounce | owner, id, weapon, position (3 zigzag, mm), velocity (3 zigzag, mm/s) |
| explosion, despawn, explosion and despawn | owner, id, weapon, position |
| despawn at a launch offset | owner, id, weapon, `varint back_off`, residual (3 zigzag, mm) |
| attach | owner, id, `varint` agent, offset (3 zigzag, mm) |
| melee swing | owner, position |

Owner is a varint, id is `varint (id XOR (owner << 32))`, weapon is one byte, as today.

**Same shot.** The entry before it in the message carries a weapon (any form but attach and swing), and this one does too, with the same owner and weapon and the id one higher (wrapping). When both are fires, the position is written as the difference from the previous one's (wrapping subtraction). A pellet then takes 13 bytes instead of 24.

**Which form the encoder writes** follows from the events alone:
- form 6 when a `k_explosion` is directly followed by a `k_despawn` with the same tick, owner, id, weapon and position, and without `from_launch`;
- form 7 for a `k_despawn` with `from_launch`;
- tick code 0 or 1 when the time is a whole tick, else 2;
- same shot whenever its rule holds.

Typical sizes, components of 3 bytes, owner 1, id 2:

| | Today | New |
|---|---|---|
| Header and the first event's time | 6 + 5 to 7 | 6 |
| Fire | 24 | 23 |
| Second to last pellet of a shot | 24 | 13 |
| Explosion with its despawn | 30 | 14 |
| Other despawn, live | 15 | 9 |

With the counts of `me_32.txt` and the smaller components of `ubd_drop` (about 7 bytes a position): 5.5 + 3.09 x 20.5 + 2.94 x 8.8 + 0.14 x 12 = about 96 bytes per batch, against 119. That is 19 % of the events and about 5 % of the downlink; the report estimated 8 %. The difference is mostly what decision 1 gives up.

### Host

`GameHost` owns one `RoundLaunches` (new, `src/unbound/server/round_launches.{hpp,cpp}`).
- `tick()`: directly after `toNetEvents`, `tick_events = m_round_launches.withLaunchOffsets(toNetEvents(m_server.events()), m_server.state().projectiles)`, every tick, joiners or not. Only the live batches use `tick_events`; the record feed builds its own from `events()`, as today.
- `changeMap()`: `m_round_launches.clear()`.

A launch is kept while its round is in the world. An expired round sends no despawn, so "still in `state().projectiles`" is the test, not an event. The memory is as large as the number of live rounds.

### Readers

All three call `endPosition(end, fire)` instead of reading `end.position`:
- `ReplayRoundQueue`: `Round` keeps its `k_fire` event in place of `fire_tick`, `muzzle`, `owner` and `weapon`. An end without a position is ignored, as if it had not been read; the round and a beam's fire stay remembered. An end that NR-3 keeps for a later fire is kept as an event, and worked out when the fire is read.
- `anchorOf` in `round_backfill.cpp`: the first end with tick >= T0 **that has a position**.
- `candidateOf` in `highlights.cpp`: no position, no candidate.

### Versions

- `k_game_events` has no version of its own, and gets none. No other message changes.
- The snapshot format version does not move for this plan: no snapshot byte changes. The branch raises it once, with the first snapshot layout change (NR-6 by the runway's order). The kernel hashes do not move for this plan.
- Recordings hold these datagrams verbatim. The replay header and record layout stay. A file is refused by its game version or its snapshot version. Between the merge of NR-6 and this one, both are equal, so a file recorded on the branch in that window opens but its events are unreadable. That is accepted: such files exist only on development machines.
- The rule in `docs/ORCHESTRATION.md` "Game version cut" demands a new row at the end of a series that changed a net message layout. This plan is such a change. The runway cuts the version at the branch end anyway; the coder does not touch `game_version.hpp`.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_game_events_max_header_bytes` | 13 | `net/game_events.hpp`, replaces `k_game_events_header_bytes` | 1 + 5 (u32 varint) + 6 (zigzag of at most 2^63 / 10^7 ticks) + 1 |
| `k_max_game_event_wire_bytes` | 92, unchanged | same | fire: head 1, ns 10, owner 10, id 10, weapon 1, position 30, velocity 30 |
| `k_game_events_per_datagram` | 12, unchanged | same | (1158 - 13) / 92, rounded down; with 1163 it is 12 too |
| `k_launch_units_per_tick` | 128 | `net/launch_offset.hpp` | engineering choice: a stop within the last tick takes 1 byte, and the rest of an 833 m/s round stays within 1 byte per axis |
| `k_max_launch_flight_ticks` | 2^20 (2.9 h) | same | keeps speed (2^31) x units (2^27) within 64 bits |

### Public API sketch

`src/unbound/net/game_events.hpp`:

```cpp
/// \brief Where a round ended, relative to the straight line it was launched on.
/// \detail Meaningful only with the round's k_fire event; see endPosition (net/launch_offset.hpp).
struct LaunchOffset {
    /// How far before the end of its last tick the round stopped, in 1 / k_launch_units_per_tick
    /// ticks of its launch velocity.
    std::uint32_t back_off = 0;
    /// The end position minus the point of the launch line, in mm.
    Vec3<ExactLength> residual{};
};

    // NetGameEvent, new last field:
    /// \brief Set only on a k_despawn whose position is given relative to the round's launch.
    ///   `position` is then zero and must not be read: endPosition(end, fire) gives the place.
    /// \detail Live batches use it, host recordings do not. Ignored by the encoder on other kinds.
    std::optional<LaunchOffset> from_launch;

/// \brief Convert a WorldStepEvents to a flat vector of NetGameEvents: fires, attaches, then every
///   explosion in order, each directly followed by the first despawn with its projectile id that
///   follows no earlier explosion, if there is one, then the other despawns in order, then the
///   melee swings (each event of `events` gives one NetGameEvent; one k_melee_swing per
///   MeleeSwingEvent, fields as NetEventKind documents). No event has from_launch.
[[nodiscard]] std::vector<NetGameEvent> toNetEvents(WorldStepEvents const& events);

/// \brief The most entries one k_game_events message carries (its count is one byte). An explosion
///   and the despawn of its round are one entry.
inline constexpr std::size_t k_max_game_events_per_message = 255;

/// \brief The most bytes before the first entry of a k_game_events datagram.
inline constexpr std::size_t k_game_events_max_header_bytes = 13;

/// \brief A complete k_game_events datagram.
/// \detail (the tables of "Wire format" above, in words: header, head byte, forms, same shot, and
///   the rules by which the encoder chooses). header_tick is the greatest time in `events` that is
///   a whole multiple of k_physics_tick_ns, in ticks; 0 when there is none. Values are written
///   verbatim (never clamped). At most k_max_game_event_wire_bytes per entry.
/// \pre `events.size() <= k_max_game_events_per_message`.
/// \detail decodeGameEvents(encodeGameEvents(e)) == e, order included, for every event whose fields
///   its kind does not carry are zero (weapon k_none, from_launch empty) and, for a k_despawn with
///   from_launch, whose position is zero.
[[nodiscard]] std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                                      std::uint32_t map_generation = 0);

/// \brief `events` cut into consecutive k_game_events messages, each as large as fits
///   `max_datagram_bytes`.
/// \detail Greedy in event order, by entries: an explosion and the despawn joined to it are never
///   parted. An entry joins the open message when the message stays at most `max_datagram_bytes`
///   bytes and k_max_game_events_per_message entries, else it opens the next one. Every message
///   decodes alone, and the decoded messages in order are exactly `events`. All messages carry the
///   same header tick, that of encodeGameEvents(events); so a message whose run holds an event at
///   that tick is byte-identical to encodeGameEvents of its run. With `max_datagram_bytes` =
///   k_live_game_events_max_bytes every message but the last holds at least
///   k_game_events_per_datagram events. Empty `events` gives no message. Pure.
/// \pre `max_datagram_bytes >= k_game_events_max_header_bytes + k_max_game_event_wire_bytes`.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeGameEventBatches(
    std::span<NetGameEvent const> events, std::uint32_t map_generation,
    std::size_t max_datagram_bytes);

/// \brief The map generation of a k_game_events datagram; throws std::runtime_error on a wrong
///   type tag, or a generation that is cut short, malformed or above UINT32_MAX.
[[nodiscard]] std::uint32_t decodeGameEventsMapGeneration(std::vector<std::byte> const& datagram);

/// \brief Decodes k_game_events; the fields an event's kind does not carry are zero (weapon
///   k_none, from_launch empty). An entry of explosion and despawn gives the k_explosion, then the
///   k_despawn, so the result may hold twice as many events as entries.
/// \throws std::runtime_error on a wrong type tag; a read past the end; a malformed varint; a
///   generation above UINT32_MAX; a header tick beyond +-(INT64_MAX / k_physics_tick_ns); a tick
///   count that leaves that range; tick code 3; head bit 6 or 7 set; "same shot" on an attach, a
///   swing, the first entry, or after an attach or a swing; a weapon at/past
///   `toUnderlying(weapon::WeaponType::k_count)`; a back_off above UINT32_MAX; a position,
///   attach_offset or residual component beyond +-k_max_wire_coordinate_mm (for a pellet the sum
///   with the previous position), or a velocity component beyond +-k_max_wire_speed_mm_s. Bytes
///   after the last entry are ignored.
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);
```

`src/unbound/net/launch_offset.hpp` (new):

```cpp
/// \brief LaunchOffset::back_off units in one tick of flight.
inline constexpr std::int64_t k_launch_units_per_tick = 128;
/// \brief The longest flight, in ticks, a LaunchOffset describes.
inline constexpr std::int64_t k_max_launch_flight_ticks = std::int64_t{1} << 20;

/// \brief Where the round of `fire` ended by the end event `end`.
/// \detail Without end.from_launch: end.position, whatever `fire` is. With it, per axis in whole
///   mm:
///     fire.position + (fire.velocity * u) / (k_launch_units_per_tick * ticks per second)
///       + residual,
///   u = k_launch_units_per_tick * n - back_off, n = (end.tick - fire.tick) in ticks + 1 (a round
///   takes its first step in its fire tick), and the division truncates toward zero. Integers only.
///   nullopt when from_launch is set and: `fire` is no k_fire or has another projectile_id;
///   end.tick is before fire.tick, or their difference is no whole number of ticks; n is above
///   k_max_launch_flight_ticks; back_off is above k_launch_units_per_tick * n; a component of
///   fire.position, residual or the result is beyond +-k_max_wire_coordinate_mm; or one of
///   fire.velocity is beyond +-k_max_wire_speed_mm_s. Defined for every pair of ticks, INT64_MIN
///   and INT64_MAX included (a recording can hold any). Pure.
[[nodiscard]] std::optional<Vec3Point<ExactLength>> endPosition(NetGameEvent const& end,
                                                                NetGameEvent const& fire);

/// \brief The LaunchOffset with which endPosition gives exactly end.position, when it takes fewer
///   bytes in a k_game_events entry than end.position does; else nullopt.
/// \detail nullopt also when `end` is no k_despawn, has from_launch already, or endPosition would
///   refuse the pair with that offset (a residual beyond its bound included, which
///   decodeGameEvents would reject). Which of several fitting offsets it returns is not promised.
///   Pure.
[[nodiscard]] std::optional<LaunchOffset> launchOffset(NetGameEvent const& end,
                                                       NetGameEvent const& fire);
```

`launchOffset` picks `back_off` by projecting the difference between the line's point at `back_off` 0 and the end position onto the velocity, rounded and clamped to `[0, units]`, and takes the residual from the truncating formula of `endPosition`. A zero velocity gives `back_off` 0.
Do the projection in `double`: the products leave 64 bits on a long flight. Its rounding is harmless, since the residual is computed afterwards in integers and makes the result exact for any `back_off`.
`endPosition` compares the two ticks before it subtracts them, and subtracts as `std::uint64_t`: a signed difference of two ticks from a broken file can overflow.

`src/unbound/server/round_launches.hpp` (new):

```cpp
/// \brief The k_fire events of the rounds in flight, to send a round's end relative to its launch.
///   Not thread-safe.
class RoundLaunches {
   public:
    /// \brief One tick's `events` (as toNetEvents gives them) with from_launch set, and position
    ///   zeroed, on every k_despawn that launchOffset can shorten.
    /// \param rounds The world's projectiles after that tick.
    /// \detail Every k_fire is remembered by its id, a later one with the same id replacing it. A
    ///   k_despawn stays as it is when no k_fire with its id was seen, in this call or an earlier
    ///   one, when launchOffset gives nothing, or when the event before it is the k_explosion of the
    ///   same id. All other events, and the order, are unchanged. Afterwards every launch whose id
    ///   no element of `rounds` has is forgotten.
    [[nodiscard]] std::vector<NetGameEvent> withLaunchOffsets(
        std::vector<NetGameEvent> events, std::span<ProjectileState const> rounds);

    /// \brief Forgets every launch.
    void clear();

    /// \brief How many launches are remembered.
    [[nodiscard]] std::size_t size() const;
};
```

Changed Doxygen elsewhere:
- `GameHost`, "Game events": "every joiner gets each tick's `toNetEvents(events())` ... through `RoundLaunches::withLaunchOffsets`: a `k_despawn` may carry its position relative to its round's `k_fire` (`endPosition`)". `setRecordFeed`: "positions absolute".
- `ReplayRoundQueue::addEvents`: "`end_position`" and "position pe" are `endPosition(end, the round's k_fire)`; "an end event for which that is empty is ignored".
- `backfillRounds`: "the first `k_despawn` or `k_explosion` in file order with that id, tick >= T0 and an `endPosition` for that fire (tick Ta, that position)".
- `findHighlights`: "the end position (`endPosition` with the fire; none: no candidate)".

### Blast radius

`bazel query` was not allowed while this plan was written. The coder runs `bazel query 'rdeps(//..., <target>)' | wc -l` for each row before the first build and puts the numbers into the first commit message. They do not change the plan.

| Header | Target | Counted by `grep` |
|---|---|---|
| `net/game_events.hpp` | `//src/unbound/net:game_events` | 54 files include it, 51 BUILD lines name it; steps 1 and 3 only |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 69 BUILD lines; step 4 only |
| `session/replay_rounds.hpp`, `replay/round_backfill.hpp`, `replay/highlights.hpp` | same names | a few each |

New targets: `//src/unbound/net:launch_offset` (deps `:game_events`, `//src/unbound/sync:serialization`, `//src/unbound/sync:varint`, `//unbound/common:units`, `//unbound/common:vec3`, `//unbound/kinematics:tuning`) and `//src/unbound/server:round_launches` (deps `//src/unbound/net:game_events`, `//src/unbound/net:launch_offset`, `//unbound/state:projectile`). `server:game_host` gains the second; the targets of the three readers gain the first. `net:game_events` gains `//unbound/kinematics:tuning`.

**One new package edge: `net -> kinematics`.** Whole ticks need `k_physics_tick_ns`, which lives in `unbound/kinematics/tuning.hpp`, and no library in `net` uses `kinematics` today (only its tests do). `scripts/dependency-graph.sh --check` fails without a rule.
- Add `net -> kinematics` to `scripts/dependency_rules.txt`, below `net -> game`, with a comment line above it: "net -> //unbound/kinematics:tuning: the game-event codec counts whole physics ticks."
- Do not copy the tick length into `net`: it has one source.
- The edge makes no cycle and adds no rebuild: `net -> sync -> kinematics` exists. `check_structural_deps.sh` has no assertion against it.

Size: 14 source files (4 new), 4 BUILD files and one rule line, in `net`, `server`, `session`, `replay`; about 90 coder turns. More modules than three, because a position needs a writer and its readers; each reader's change is a few lines. Not split: the branch is green after every step, and steps 1 to 3 could merge alone if the coder runs long.

### Derived data

- `k_game_events` datagrams in recordings: see "Versions". No recording is checked in.
- Snapshot version, kernel hashes, hold tables, maps, layouts: not touched.
- `static_assert(k_game_events_per_datagram >= 1)` still holds (12).

## Acceptance criteria

1. `decodeGameEvents(encodeGameEvents(e)) == e`, order included, for the events of every kind, whole ticks and others.
2. Each message of `encodeGameEventBatches` decodes without any other message.
3. A round's explosion and despawn of one tick take one entry, and decode as the `k_explosion` directly followed by the `k_despawn`.
4. For every live `k_despawn`, `endPosition(received event, its k_fire)` is the position of the host's `DespawnEvent`, exactly: for bullets, a beam, a late round, a bounced round, a turret round, and rounds that hit terrain, a structure and an agent.
5. Host recordings hold no `from_launch`.
6. `backfillRounds`, `ReplayRoundQueue` and `findHighlights` give the same results for a recording with live batches as for the same recording with absolute positions.
7. In `src`, a `k_despawn`'s position is read only through `endPosition`: `replay_rounds.cpp`, `round_backfill.cpp`, `highlights.cpp`.
8. The stress run of "Sequencing" step 5: `game_events` KB divided by messages is at least 15 % below the baseline of step 1 (expected 24 % at 12 clients), with `refused=0 events_shed=0`. Both runs stand in the message of the last commit.
9. `unbound/state/events.hpp`, `src/unbound/physics`, `src/unbound/sync` and `unbound/common/game_version.hpp` are not in the diff.
10. The probe code of step 1 is not in the branch.
11. `scripts/dependency-graph.sh --check` passes, and `net -> kinematics` is the only rule added to `scripts/dependency_rules.txt`.

## Test contract

Do not test: which `back_off` `launchOffset` picks, the value 128, private members, exact sizes of real batches.

**1. The codec** (`net/game_events_test`)
- Round trip of every kind; 0, 1 and 255 events; order kept.
- Ticks: all equal; some 1 and 20 ticks older; negative; not whole; INT64_MIN and INT64_MAX; a batch without any whole tick.
- Generation: 0, 127, 128, UINT32_MAX; decoded without the rest of the message.
- Explosion and despawn: neighbours that match are smaller by a whole event than two that do not; neighbours that differ in tick, owner, id, weapon or position, a despawn before its explosion, and one with `from_launch` all come back as they were.
- Same shot: eight fires with rising ids, one owner and weapon, equal and different positions; an id gap, another owner, another weapon, an attach between; ids that wrap at UINT64_MAX; ends with rising ids.
- `from_launch`: 0 and UINT32_MAX `back_off`; residual at +-`k_max_wire_coordinate_mm`.
- Sizes that are the documented contract: the head byte alone carries kind, header tick and "same shot"; an entry is at most `k_max_game_event_wire_bytes`, a header at most `k_game_events_max_header_bytes`; `k_game_events_per_datagram` worst-case events fit one bundle.
- Every throw in the Doxygen of `decodeGameEvents`; every prefix of a valid message throws or, cut inside ignored bytes, decodes the same.
- Batches: concatenation equals the input; no message above the bound; a matching pair at the cut stays together; byte identity as documented.
- Tests that pin the old layout change:
  - sizes: `TheHeaderIsSixBytes`, `EachKindWritesOnlyItsDocumentedFields`, `TypicalEventsStayWithinTheirPerKindSize`, `OnlyFireAndBounceReachTheWorstCaseSize`, `PerDatagramBatchFitsOneWholeDatagramAndOneMoreDoesNot`, and the file's `k_header`;
  - byte positions: `DecodeRejectsAWeaponAtOrPastTheWeaponCount`, `DecodeRejectsAnOwnerVarintLongerThanTenBytesOrAboveUint64Max`, `TheMeleeSwingWireTagIsFive` (a head byte of 6 is a valid form now; tick code 3 and bits 6 and 7 are the invalid ones), `TheMapGenerationRoundTrips` (3 bytes hold a whole small generation now; cut inside its varint);
  - batches: `MessagesAreTheReferenceEncodingOfConsecutiveRunsWithinTheBound` and `EveryMessageButTheLastIsFull`, because all messages of one call share a header tick, so a run without an event at that tick encodes differently alone;
  - `game_events_smoke_test` uses the removed `k_game_events_header_bytes`.

**2. `toNetEvents`**: two exploding rounds, one that does not explode, a mine's blast without a despawn, a settled mine's despawn, two explosions of one id with one despawn (it comes once): order as documented.

**3. `launch_offset`** (new `net/launch_offset_test`)
- `endPosition(launchOffset(e, f)) == e.position` over many fires and ends: speeds from 0 to `k_max_wire_speed_mm_s`, flights of 1, 2, 50 ticks, positions on, beside and far from the line, all signs.
- An end without `from_launch` gives its own position, for any fire.
- `endPosition` is empty for: another id, a fire of another kind, an end before the fire, a time between ticks, a flight above `k_max_launch_flight_ticks`, a `back_off` above the flight, a fire position, fire velocity, residual or result out of range. One inside and one outside each bound. Ticks INT64_MIN and INT64_MAX in both orders: empty.
- By hand: fire at tick 100 from the origin with 800'000 mm/s along x, end at tick 101, `back_off` 0, residual 0: x = 16'000 mm.
- `launchOffset` is empty for an explosion, and when the plain position is no longer than the offset (an end near the origin).

**4. `RoundLaunches`** (new `server/round_launches_test`)
- Fire and end in one call, and in two; an end without a fire; a despawn behind its explosion stays absolute; a fire whose id is not in `rounds` is forgotten; `clear`; `size` follows `rounds`.

**5. The host**: tests that compare received events with `toNetEvents(host.events())` compare despawns through `endPosition` with their fire (`game_host_test`, `game_host_live_events_test`, `game_host_hardening_test`). `EventRig::expectedBatches` in `game_host_live_events_test` compares whole datagrams: the rig keeps a `RoundLaunches` of its own, runs it once after every host tick from the first on, and encodes what it returns. The record feed test pins criterion 5. A joiner that comes after a round was fired still gets its end with id, tick, owner and weapon.

**6. The readers**: for each of the three, a round whose end is absolute and the same with `from_launch` give the same result; an end with `from_launch` that cannot be worked out counts as no end; for `ReplayRoundQueue` also with the end read before the fire.

**Smoke scenario** (loopback, real `GameHost`, the client side from public parts): agents with an automatic gun, a shotgun, a disc launcher and a beam fight near a structure and a placed mine while a client records. The recording has every `k_fire` and end of the host; every end's `endPosition` is the host's; the replay's rebuilt flights end there.

## Playtest steps

None. Every statement above is a test or a harness number. No existing step is superseded.

## Sequencing

Not in parallel with a piece that touches `game_host.cpp`, `net/game_events.*` or the replay readers. Each step builds.

1. **The offset, and a probe before anything depends on it.**
   - `LaunchOffset`, `NetGameEvent::from_launch` (the encoder still ignores it), `net/launch_offset.{hpp,cpp}` with its target, the `net -> kinematics` rule. Commit.
   - Then, uncommitted, in `GameHost::tick` behind `toNetEvents`: keep each fire by id in a function-local static struct; count ticks with events, fires, despawns with and without an explosion of the same id in that tick; add up the sizes of `encodeGameEventBatches(...)`. For each despawn without an explosion whose fire is known, add the varint bytes of its position to `absolute`, and to `offset` the bytes of `launchOffset`'s result, or of the position when it is empty. Count as `wrong` each case where `endPosition` does not give the position back. The struct's destructor prints all of it to stderr.
   - Run, about 30 s after the build:
     ```sh
     bazel build //tests/stress:stress_harness //maps:ubd_drop
     bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients 12 --duration 25 --port 7941 --ping 60 --jitter 5 --loss 1
     ```
   - Sanity: bytes per tick with events is 59.6, fires per such tick 1.36, despawns 1.36 (`hol_1.txt`), each within 10 %. If not, the setup differs from the report's: stop and report. `wrong` must be 0; else fix the functions.
   - Decision on `absolute / despawns - offset / despawns`:
     - at least 1.5 bytes (expected about 3): go on. 1.5 bytes are 1 % of the downlink at 32 players.
     - less: the launch offset is not worth its code. Remove `from_launch`, `launch_offset` and form 7 (the decoder then throws on it), leave out step 2 and `RoundLaunches`, and say so in the commit message. The `net -> kinematics` rule stays, since the codec needs it. Criteria 4 to 7 and the tests about them fall away, and criterion 8 asks for 10 %.
   - Save the run's `game_events` line (messages, KB): it is the baseline of criterion 8. Remove the probe.
2. **The readers.** `endPosition` in `replay_rounds`, `round_backfill`, `highlights`, with their Doxygen. No event has an offset yet, so nothing changes.
3. **The codec.** The new layout, `toNetEvents`' order, `k_game_events_max_header_bytes`, all Doxygen of `game_events.hpp`. Host recordings and live batches both change here. Two test files name `k_game_events_header_bytes` (`game_events_test.cc`, `game_events_smoke_test.cc`): put the new constant in its place so that they compile, and leave their expectations to the tester.
4. **The host.** `server/round_launches.{hpp,cpp}` with its target, the two calls in `game_host.cpp`, the class Doxygen.
5. **The measurement.** The command of step 1 again; both `game_events` lines and `refused=0 events_shed=0` go into the last commit's message.

For the orchestrator at the merge:
- `docs/status/network.md`: the bullets on the reliable stream (batch layout) and on replays (a live despawn's position needs the fire); `docs/MAP.md`: `net/launch_offset.hpp`, `server/round_launches.hpp`, and `net` in the list of who depends on `kinematics`.
- `docs/ORCHESTRATION.md`, "Game version cut": the rule finds a changed message layout by `net/messages.cpp` alone. `k_game_events` lives in `net/game_events.cpp`; name that file there too.
- `feature/visual-fidelity-opus-5-6` need not be told: `unbound/state/events.hpp` does not change.

## Follow-ups

- The positions and velocities of fires are now about half of a batch. The velocity is the launch speed along a direction plus the shooter's velocity. Coding it that way needs the shooter's exact state at the fire tick, which a joined client does not have. Not recommended now.
- `LaunchOffset` could add gravity for bodies that fall: 1 byte on z for flights above 11 ticks. Only if a real match shows many of them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan, except what NR-3, NR-4 and NR-5b bring: that is cited from their plans, since none is built.
- [ ] The size of a launch offset in real play is computed, not measured (no builds during planning). Step 1 measures it first, with a sanity line and a decision for each outcome.
- [x] Playtest steps: none.
- [x] No playtest or issue ids used; no scene shots; no "with tests" in coder steps.
- [x] One new package edge, `net -> kinematics`, with its reason and its rule line; no include cycle.
- [ ] Blast radius: direct dependents counted, transitive counts missing (no Bazel during planning; the coder adds them). A little above the file limit, with the reason.
- [x] Simulation invariants hold: `stepWorld` is not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
