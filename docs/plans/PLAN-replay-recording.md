# PLAN-replay-recording: record server and client replays (R1 of the replay series)

Status: ready
High pair: yes (new package with a binary file format, three thread mains, GameHost and the chat-command contract touched at once)
Backlog source: docs/backlog/add-replay-capabilities.md:
> server and clients shall be able to record a replay.
>
> the replay shall be able to reproduce the players view as exactly as possible
> since we have the snapshots, the play shall also be fast-fowardable, slowable, pausable, reversable and jumpable.
> [...]
> It could make sense to review the netcode/messages before this step, walk through all messages in the planning process and also judge the size of a replay and feasibility of the live stopping, spooling on client side as spectator.

Concept sources: `csvs/unbound - spectating.csv` rows
"demos, format: stream of events (player input + net input) with snapshots (for faster jumping back&forth)",
"saved where?: server side and client side => server-side demos can be "enriched" by client-side more dense input data",
"watched how?: external demo player [...] (including fast forward, rewind etc.)";
`csvs/unbound - core features.csv` "...being a spectator "e-sport"": "implies good observer/replay support";
`csvs/unbound - menus.csv` stats: "rewatch your last games from server-sided recordings using the web-based replay viewer".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## The series (decided with the developer 2026-09-29)

Only R1 is this plan. The later parts get their own plans from the same draft; do not build any of them here.

- **R1 (this plan): format + recording.** File format, recorder, server- and client-side recording, `/record` command, F9/F10 keys, config keys, the `replay_info` dump, the per-message census below.
- R2 `PLAN-replay-playback`: `./play --replay FILE`, seeking reader, interpolation, playback clock (−400 % … 400 %, pause, jump), tape-like sound.
- R3 `PLAN-spectator-cameras`: one camera controller for spectators, replays and F5 (graceful free fly, fly-to, top view, 1st/3rd/freelook, numpad keys, free cursor).
- R4 `PLAN-spectator-hud`: spectator HUD layout elements (team player lists, timeline, transport, speed dial), clickable.
- R5 `PLAN-replay-browser`: the configure panel's replays tab and minimap scrub preview.
- R6 `PLAN-live-spooling`: pause, rewind and catch-up for live spectators.

## Goal

A server and a joined client can write what happened to a replay file. The server writes what an all-seeing spectator would receive. The client writes the world it presented on screen (its predicted self and remote agents, reconstructed projectiles and explosions) plus what it was told (chat, events, scores), so its view is reproduced exactly and plays back like a server file. The format is built for R2's seeking, slow motion and reverse play (keyframes plus byte-deltas), and two fidelities keep everyday files small while allowing exact review. This is the foundation for the observer/replay support the concept calls for ("being a spectator e-sport").

## Decisions taken with the developer (do not revisit)

- **What is recorded:** the spectator stream (wire messages plus world snapshots), not inputs for a re-simulation. The reason: GameServer does far more than `stepWorld` (spawns, deaths, modes, commands, bots), so a re-simulation would have to reproduce all of it. Snapshots make seeking and reverse play direct.
- **Two fidelities.** `low` (default): the world every 5 ticks (20 Hz, the live snapshot cadence). `high`: the world every tick (100 Hz), plus inputs. On the server, the inputs are every agent's applied `WorldInput`. On a client, they are its own controls and actions every tick. The fidelity period applies to both roles.
- **A client records its presented world** (`render_world` in `runClientThread`: `client->state()` with the remote reconstructor's projectiles, its own predicted shots and the explosion feed; planner amendment 2026-09-29, reported to the developer). That is exactly the player's view, it plays back with the same code as a server file (no projectile reconstruction during playback), and the raw received snapshots add nothing a server file lacks.
- **Triggers:** config auto-record (server domain on by default, client off by default), a `/record` chat command for anyone (like `/map`), and rebindable local keys: F9 toggles recording, F10 saves the in-memory "last minute" ring as a high-fidelity file. The ring is off by default (`replay_ring`).
- **Where:** dedicated server, listen host (server-side recording; its viewer is its own ego) and joined client. **Local play does not record** (no GameHost, no wire stream). The keys are inert there. This is logged as a follow-up.
- One file per map: a change of map name rolls to a new file. `/restart` and `/mode` keep the file.

## Scope

- In:
  1. New package `src/unbound/replay/` (namespace `unbound::replay`): format leaf, file codec, delta-chain decoder, stream memory, recorder, ring, summary, recording session, `replay_info` binary.
  2. `GameHost`: a record feed (the datagrams an all-seeing spectator would receive), `lastAppliedInput()`, and the recording status for `/record`'s replies.
  3. `/record` chat command (`RecordCommand` in `ServerCommand`), executed by the dedicated server and the listen host.
  4. Recording wired into `runDedicatedServer`, `runHostThread` and `runClientThread`: auto-record, roll on map change, F9 toggle, F10 ring save, status published to the render thread.
  5. Config keys `record_replays` and `replay_fidelity` (server domain); `client_record_replays`, `client_replay_fidelity` and `replay_ring` (player domain); bindings `bind_replay_record` (F9) and `bind_replay_save_ring` (F10).
  6. A `REC low`/`REC high` label and a 3 s `SAVED <file>` label under the time-scale label.
  7. `replays/` added to `.gitignore`; `docs/KEYS.md` rows for the two bindings and the `/record` command.
- Out (do not add; later plans or ISSUES follow-ups):
  - Any playback, seeking reader, `--replay` flag, spectator camera or HUD work (R2–R4), the browser replay list or preview (R5), live spooling (R6).
  - Recording local play (follow-up: "Replay: local play does not record").
  - Retention caps, compression beyond byte-deltas, a keyframe index footer, and merging server and client files (the CSV's "enriched" server demos).
  - Admin gating of `/record` (comes with an admin concept for every command).
  - Recording `k_action_verdicts`, pings, handshakes or out-of-band queries (see the census).

## Current state

- Wire protocol: `src/unbound/net/messages.hpp` (`MessageType` 1–39, encoders/decoders). `net/game_events.hpp`: `NetGameEvent`, `toNetEvents`, and `encodeGameEvents(events, map_generation)` (at most `k_max_game_events_per_message` = 255 events per message). `net/reliable_stream.hpp` unwraps `k_reliable` envelopes into inner datagrams.
- Serialization: `src/unbound/sync/serialization.hpp`: `serializeWorldState(world, sections)` / `deserializeWorldState`, `SnapshotSections` (`k_full` = projectiles | explosions | deployables, `k_loadouts` separate), `serializeWorldInput`, `serializePlayerControls`, `k_snapshot_format_version` (53). Field order is fixed, so equal values encode to equal bytes. `sync/byte_delta.hpp`: `encodeByteDelta(base, target)` / `decodeByteDelta`. The model is aligned and schema-agnostic.
- Server: `server/game_host.hpp` `GameHost`. `tick()` (`game_host.cpp:866`) serializes `k_full` and a lean world every `snapshot_period_ticks` (5 = `100 / k_snapshot_hz`, `app/session.cpp:82`). It broadcasts roster and spawn markers on change and every `k_roster_rebroadcast_ticks` (200). Stats, session info, match state and sim rules go out every 200 ticks, and sim rules also on a phase flip. Match events, agent-loadout changes, game events (batched per snapshot cadence) and chat lines (`deliverChat`) go out per joiner through its reliable stream. `GameServer::history().newest().input` (`sync/state_history.hpp` `HistoryEntry`) is the `WorldInput` the last tick applied. Commands: `server/server_command.hpp` (`ServerCommand` variant), `server/chat_commands.hpp` (`CommandContext`, `runChatCommand`), executed in `app/session.cpp` `executeHostCommand` (`HostCommandTarget`) by `runDedicatedServer` (`session.cpp:480`) and `runHostThread`.
- Client: `runClientThread` (`session.cpp`, loop at ~2289). It unwraps reliable datagrams and then dispatches on `messageType`. `apply_authoritative` (~2244) is the single place a snapshot world (full or delta-reconstructed) is accepted, after the staleness filter. The `k_welcome` case (~2306) adopts `local_id` and the world. The predict loop (~2758) calls `client->predict(input)` 0..N times per loop iteration, and each call returns `PredictedTick{controls, actions}`.
- Keys: `config/game_config.hpp` `Binding`s, `config/game_config_fields.cpp` field table (`BoolField`, `IntField`, `EnumField{member, choices}`), resolved in `app/main.cpp` (~475, as `bind_time_*`). F9, F10 and F12 are unused (`docs/KEYS.md`). `app/main.cpp:243` `drawTimeScaleLabel` draws centred at `k_time_scale_label_top_px = 64`.
- Paths: `platform/paths.hpp` `resolveRuntimePath(rel)` returns the first root holding `rel`, else `rel` unchanged (the working directory).
- Size facts (from `sync/serialization.cpp` `putPlayer`/`putProjectile`): about 430 B per agent and 150 B per projectile in a raw world. A byte-delta of a moving agent against the previous snapshot is about 100–120 B (≈12–15 changed runs at 4 B op overhead each), roughly independent of whether the base is 1 or 5 ticks old. **Estimate** for 8 players and ~20 rounds in flight: low ≈ 2 MB/min, high ≈ 5–6 MB/min (20-minute match ≈ 40 MB / 110 MB). A playtest step measures it (the planner cannot run binaries).
- ISSUES "Netcode polish": "Unified simulation buffer + future positioning" names replay scrolling as a future consumer of a keyframe + roll-forward engine. R1's chain decoder is the seed of it and does not close that entry.

## Design

### Message census (the netcode walk the draft asks for)

| # | Type | Direction | Server file | Client file | Why |
|---|---|---|---|---|---|
| 1 | k_hello | c→s | – | – | handshake |
| 2 | k_welcome | s→c | – | its id as `k_viewer` | the world is superseded by the presented world |
| 3 | k_inputs | c→s | as `WorldInput` (high) | as own controls (high) | |
| 4 | k_snapshot | s→c | as world records | – (presented world instead) | recorder's own delta chain |
| 5 | k_spawn_request | c→s | – | – | effect visible in world and spawn markers |
| 6/7 | k_ping/k_pong | both | – | – | transport |
| 8 | k_snapshot_ack | c→s | – | – | transport |
| 9 | k_delta_snapshot | s→c | as world records | – (presented world instead) | its base is per-joiner; the recorder re-deltas |
| 10 | k_player_info | c→s | – | – | roster covers it |
| 11 | k_roster | s→c | yes, convergent | yes, convergent | names and colours |
| 12/13 | server info | oob | – | – | browser query |
| 14 | k_stats | s→c | yes, convergent | yes, convergent | scoreboard |
| 15 | k_session_info | s→c | yes, convergent | yes, convergent | clamp, map, respawn delay |
| 16 | k_hit_confirm | s→one c | – | yes | own hit marker (player's view) |
| 18 | k_spawn_markers | s→c | yes, convergent | yes, convergent | |
| 21/22 | k_reliable/ack | both | – | – | inner datagrams are recorded after unwrap |
| 23 | k_match_state | s→c | yes, convergent | yes, convergent | mode, phase clock, scores |
| 24 | k_sim_rules | s→c | yes, convergent | yes, convergent | |
| 25 | k_team_request | c→s | – | – | effect in snapshot |
| 26 | k_chat | c→s | – | – | the routed line is recorded |
| 27 | k_chat_line | s→c | yes, every routed line once, all scopes | yes | one-shot |
| 28 | k_match_event | s→c | yes | yes | one-shot |
| 29 | k_join_refused | s→c | – | – | |
| 30 | k_suicide_request | c→s | – | – | effect in snapshot |
| 31 | k_team_assigned | s→one c | – | yes | own team moves |
| 32–35 | overview | oob | – | – | R5 derives them from worlds |
| 36 | k_agent_loadouts | s→c | yes | yes | loadout changes (worlds also carry loadouts) |
| 37 | k_actions | c→s | inside `WorldInput` (high) | own actions (high), as `k_message` | |
| 38 | k_action_verdicts | s→one c | – | – | prediction bookkeeping |
| 40 | k_spawn_release (PLAN-kill-cam, if it lands first) | c→s | – | – | effect in snapshot (the hold flag) |
| 39 | k_game_events | s→c | yes, one batch per tick | yes, as received | playback sounds (projectiles and explosions are already in the worlds) |

"Convergent" = the six types the host restates on cadence: roster, spawn markers, stats, session info, match state, sim rules. A keyframe restates the latest of each, so a seek never has to look before its keyframe.

### Live spooling feasibility (for R6, recorded here as the judgement the draft asked for)

A spectating client already receives the full stream. Keeping a client-role low-fidelity recording in memory for a whole match costs about 2 MB/min (≈ 40 MB for 20 min), and deltas decode far faster than 100 Hz, so live pause, rewind and catch-up (faster than 1× only while behind live) are feasible on top of R1's ring and R2's seeking. Nothing in R1 depends on this.

### File format (`.ubreplay`, little-endian, unversioned in dev per GUIDELINES; the version byte only rejects other builds' files)

- Header: `u32 magic 0x50524255 ("UBRP") | u8 k_replay_format_version (1) | u8 k_snapshot_format_version | u8 role | u8 fidelity | i64 started_unix_s | u8 stem_length | stem bytes`.
- Then records until end of file: `u8 kind | i64 time_ns | u32 payload_length | payload`. `time_ns` is recording time (ns since the recording's first tick, advanced one `k_physics_tick_ns` per recorded tick, never the world tick, which resets on `/restart`), non-decreasing in file order.
- Record kinds and payloads:
  - `k_world_key` / `k_world_delta`: `serializeWorldState(world, k_full | k_loadouts)` / `encodeByteDelta(previous world bytes, those bytes)`. Server: the authoritative world. Client: the presented world.
  - `k_input_key` / `k_input_delta`: `serializeWorldInput(applied)` (server, high) / its delta.
  - `k_own_controls`: `serializePlayerControls(controls)` of one client loop iteration (client, high).
  - `k_message`: one complete wire datagram, verbatim.
  - `k_viewer`: `u64 agent_id` (the agent whose view the file follows).
- **Chains.** World and input are two independent delta chains. A delta's base is the full bytes of the previous record of the same chain in file order. A record is a key when it is the first of its chain in the recording, or the first of its chain at or after a keyframe boundary (a tick index that is a multiple of `k_keyframe_period_ticks`) since that chain's last key.
- **Keyframe group.** Right after every `k_world_key`, at the same time, the recorder writes the latest datagram of each convergent type it knows (`k_message`, in `MessageType` order), then `k_viewer` when a viewer is known.
- **Crash tolerance.** No footer and no index. A reader drops an incomplete trailing record and reports `truncated`. The writer flushes at least once per second of recording time, so a killed dedicated server loses at most the last second.

### Package layout and dependency direction

`src/unbound/replay/` (new, `//src/unbound/replay`), namespace `unbound::replay`:

| Target | Files | Deps |
|---|---|---|
| `:format` (leaf) | `replay_format.hpp/.cpp` | `//unbound/common:units`, `//src/unbound/physics:types` (for `k_physics_tick_ns`) |
| `:codec` | `replay_codec.hpp/.cpp` | `:format`, `//src/unbound/sync:byte_delta`, `//src/unbound/sync:serialization` |
| `:recorder` | `stream_memory.hpp/.cpp`, `recorder.hpp/.cpp` | `:format`, `//src/unbound/net:messages`, `//src/unbound/sync:serialization`, `//src/unbound/sync:byte_delta`, `//src/unbound/physics:types` |
| `:ring` | `ring.hpp/.cpp` | `:format` |
| `:summary` | `summary.hpp/.cpp` | `:format`, `:codec`, `//src/unbound/net:messages`, `//src/unbound/sync:serialization` |
| `:recording_session` | `recording_session.hpp/.cpp` | `:format`, `:codec`, `:recorder`, `:ring` (std::filesystem, std::ofstream) |
| `:replay_info` (cc_binary) | `replay_info_main.cpp` | `:summary` |

New allowed edges in `scripts/dependency_rules.txt`: `replay -> common`, `replay -> physics`, `replay -> sync`, `replay -> net`, `server -> replay` (`server:server_command` and `server:game_host` name `replay::Fidelity` from `:format` only). `app -> *` covers the app side. No edge from `replay` to `server`, `client`, `app` or render; no cycle (`net` never reaches `replay`). Add a `docs/MAP.md`-style comment line above the new rules naming this plan.

### Threads and ownership

- A `replay::RecordingSession` is owned by exactly one session thread (dedicated server loop, host thread or client thread) and is only touched there. File I/O happens on that thread; one record batch per tick is a few KB.
- The render thread publishes `ReplayRequest`s through a new `SnapshotBuffer<ReplayRequest>` (request-id edge, like `ChatRequest`). Session threads publish `replay::Status` through `SessionView` (new field `replay_status`, set by `SessionViewBuilder::setReplayStatus`).
- Wall-clock time (`std::chrono::system_clock`, whole seconds since the Unix epoch) is read in `app/session.cpp` and passed in; nothing in `replay/` reads a clock. The simulation is untouched (`stepWorld`, `GameServer` unchanged).

### Config and bindings

| Key | Domain | Field | Default | Source |
|---|---|---|---|---|
| `record_replays` | server | `IntField{0, 1}` (server-domain style, as `upnp`) | 1 | developer: server auto-record on |
| `replay_fidelity` | server | `EnumField{"low","high"}` | `low` | developer: low is the default |
| `client_record_replays` | player | `BoolField` | false | developer: client off |
| `client_replay_fidelity` | player | `EnumField{"low","high"}` | `low` | as above |
| `replay_ring` | player | `BoolField` | false | developer: ring optional, off |
| `bind_replay_record` | input | `Binding` | `F9` | developer |
| `bind_replay_save_ring` | input | `Binding` | `F10` | developer |

The dedicated server (`./play --serve`, `server_main`) and the listen host read the server-domain pair. The listen host and joined client read `replay_ring`, and the joined client reads the `client_*` pair. The dedicated server has no ring. Directory: `platform::resolveRuntimePath("replays")`, created with `std::filesystem::create_directories` on the first file open.

### Numbers

| Constant | Value | Lives in | Source |
|---|---|---|---|
| `k_low_period_ticks` | 5 | `replay_format.hpp` | 20 Hz = `k_snapshot_hz` (`app/session.cpp:82`), developer's "20 Hz default" |
| high period | 1 tick | (fidelity rule) | 100 Hz physics (TARGET) |
| `k_keyframe_period_ticks` | 500 (5 s) | `replay_format.hpp` | engineering: a seek decodes ≤ 500 deltas (high) or ≤ 100 (low); a key costs one raw world per 5 s (≈ 7 KB for 8 players, < 5 % of the stream) |
| `k_ring_span_ticks` | 6000 (60 s) | `replay_format.hpp` | draft: "save the last minute" |
| `k_flush_period_ticks` | 100 (1 s) | `recording_session.hpp` | engineering: a killed server loses ≤ 1 s |
| `k_saved_label_ms` | 3000 | `app/main.cpp` | engineering: long enough to read a file name |
| REC label colour | `IM_COL32(255, 64, 64, 255)` | `app/main.cpp` | engineering: red is the universal "recording" cue |

### Public API sketch

```cpp
// src/unbound/replay/replay_format.hpp  (//src/unbound/replay:format)
namespace unbound::replay {

/// \brief How densely a recording samples: `k_low` records the world every k_low_period_ticks ticks;
///   `k_high` records it every tick plus inputs (see Recorder).
enum class Fidelity : std::uint8_t { k_low = 0, k_high = 1 };
inline constexpr std::uint8_t k_fidelity_count = 2;

/// \brief Whose stream a recording holds: the authoritative host's spectator stream, or one joined
///   client's presented world and received messages.
enum class Role : std::uint8_t { k_server = 0, k_client = 1 };
inline constexpr std::uint8_t k_role_count = 2;

/// \brief One record's kind; the payload of each is stated in PLAN-replay-recording's file format and
///   repeated in `Recorder`'s Doxygen.
enum class RecordKind : std::uint8_t {
    k_world_key = 0, k_world_delta = 1, k_input_key = 2, k_input_delta = 3,
    k_own_controls = 4, k_message = 5, k_viewer = 6,
};
inline constexpr std::uint8_t k_record_kind_count = 7;

inline constexpr std::uint32_t k_replay_magic = 0x50524255;  ///< "UBRP" read little-endian
/// \brief Rejects files of other builds; there is no backward-compat reader (GUIDELINES).
inline constexpr std::uint8_t k_replay_format_version = 1;
/// \brief Low fidelity samples the world every this many ticks (20 Hz, the live snapshot cadence).
inline constexpr std::int64_t k_low_period_ticks = 5;
/// \brief Every chain writes a key at the first record at or after each multiple of this tick index.
inline constexpr std::int64_t k_keyframe_period_ticks = 500;
/// \brief How much recording time the ring keeps (the "last minute").
inline constexpr std::int64_t k_ring_span_ticks = 6000;

/// \brief A file's fixed facts. `map_stem` is the catalogue stem (no path, no extension), at most
///   255 bytes; `started_unix_s` is the wall-clock second the file was opened (UTC).
struct Header {
    Role role = Role::k_server;
    Fidelity fidelity = Fidelity::k_low;
    std::string map_stem;
    std::int64_t started_unix_s = 0;
};

/// \brief One record: its kind, its recording time (ns since the recording's first tick, never the
///   world tick) and its payload bytes.
struct Record {
    RecordKind kind = RecordKind::k_message;
    NanosecondI64 time{};
    std::vector<std::byte> payload;
};

/// \brief "low" or "high".
[[nodiscard]] std::string_view fidelityName(Fidelity fidelity);
/// \brief "server" or "client".
[[nodiscard]] std::string_view roleName(Role role);
/// \brief The fidelity named `text`, ASCII case-insensitive ("LOW", "High"); nullopt for anything
///   else, including "" and names with surrounding spaces.
[[nodiscard]] std::optional<Fidelity> parseFidelity(std::string_view text);
/// \brief The record kind's name: "world_key", "world_delta", "input_key", "input_delta",
///   "own_controls", "message", "viewer".
[[nodiscard]] std::string_view recordKindName(RecordKind kind);

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/replay_codec.hpp  (//src/unbound/replay:codec)
namespace unbound::replay {

/// \brief The header bytes: `u32 k_replay_magic | u8 k_replay_format_version |
///   u8 k_snapshot_format_version | u8 role | u8 fidelity | i64 started_unix_s | u8 stem length |
///   stem bytes`, little-endian.
/// \pre `header.map_stem.size() <= 255`.
[[nodiscard]] std::vector<std::byte> encodeHeader(Header const& header);

/// \brief One record's bytes: `u8 kind | i64 time in ns | u32 payload length | payload`.
/// \pre `record.payload.size() <= UINT32_MAX`.
[[nodiscard]] std::vector<std::byte> encodeRecord(Record const& record);

/// \brief A whole file: its header, its complete records in file order, and whether an incomplete
///   trailing record was dropped.
struct DecodedReplay {
    Header header;
    std::vector<Record> records;
    bool truncated = false;
};

/// \brief Decodes `encodeHeader` followed by any number of `encodeRecord`s.
/// \detail Throws std::runtime_error on: fewer bytes than the fixed header part, a wrong magic, a
///   format version other than k_replay_format_version, a snapshot version other than
///   k_snapshot_format_version, a role byte >= k_role_count, a fidelity byte >= k_fidelity_count,
///   a stem cut short, a record kind byte >= k_record_kind_count, or a record time smaller than
///   the previous record's. A trailing record with fewer than 13 header bytes, or with fewer
///   payload bytes than its length says, is dropped and sets `truncated`; everything before it is
///   returned. A header with no records decodes to an empty `records`, `truncated == false`.
[[nodiscard]] DecodedReplay decodeReplay(std::span<std::byte const> bytes);

/// \brief Which delta chain a key or delta record belongs to.
enum class Chain : std::uint8_t { k_world = 0, k_input = 1 };

/// \brief Rebuilds the full serialized bytes of the world and input chains, fed the records of
///   one file in file order.
class ChainDecoder {
   public:
    /// \brief For a `k_*_key` record: its payload. For a `k_*_delta` record: `decodeByteDelta` of
    ///   the payload against the last full bytes of the same chain; the result becomes that chain's
    ///   new base. `nullopt` for every other kind, and for a delta whose chain has had no key yet
    ///   (an orphan -- a ring file may start with one; counted, never an error).
    /// \throws std::runtime_error when a delta does not decode against its base (decodeByteDelta).
    [[nodiscard]] std::optional<std::vector<std::byte>> feed(Record const& record);
    /// \brief Deltas skipped as orphans so far.
    [[nodiscard]] std::size_t orphanDeltas() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/stream_memory.hpp  (//src/unbound/replay:recorder)
namespace unbound::replay {

/// \brief The six message types the host restates on a cadence (roster, spawn markers, stats,
///   session info, match state, sim rules); true for exactly those.
[[nodiscard]] bool isConvergentMessage(MessageType type);

/// \brief Whether a received or fed datagram of `type` is written to a `role` recording.
/// \detail Both roles: the six convergent types, k_chat_line, k_match_event, k_agent_loadouts,
///   k_game_events. k_client only, in addition: k_hit_confirm, k_team_assigned. False for every
///   other type (including k_welcome, k_snapshot and k_delta_snapshot, which become world records,
///   and k_actions, which a client records only through Recorder::recordOwnTick).
[[nodiscard]] bool isRecordedMessage(Role role, MessageType type);

/// \brief What a recording that starts now needs from before it started: the latest datagram of
///   each convergent type, and the viewer.
/// \detail Fed by its owner for the whole session, recording or not.
class StreamMemory {
   public:
    /// \brief A convergent datagram replaces the stored one of its type; anything else, and any
    ///   datagram `messageType` rejects, is ignored.
    void observeMessage(std::vector<std::byte> const& datagram);
    void setViewer(std::optional<std::uint64_t> agent_id);
    /// \brief The stored convergent datagrams, at most one per type, in ascending MessageType order.
    [[nodiscard]] std::vector<std::vector<std::byte>> convergentMessages() const;
    [[nodiscard]] std::optional<std::uint64_t> viewer() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/recorder.hpp  (//src/unbound/replay:recorder)
namespace unbound::replay {

/// \brief Turns one role's per-tick stream into records (file format in PLAN-replay-recording).
/// \detail Recording time starts at 0 on the first tick call (`recordServerTick` or
///   `beginClientTick`) and advances by k_physics_tick_ns on each later one; every record carries
///   the time of the tick call that precedes it. Tick index n = number of tick calls - 1.
///   Chains: a world or input record is a key when it is its chain's first record, or its
///   chain's first record at or after a tick index that is a multiple of k_keyframe_period_ticks
///   since the chain's last key; otherwise it is `encodeByteDelta` against the previous record of
///   its chain. After every k_world_key the recorder writes, at the same time, one k_message per
///   `memory.convergentMessages()` entry (in that order), then a k_viewer (`u64` agent id) when
///   `memory.viewer()` is set.
class Recorder {
   public:
    Recorder(Role role, Fidelity fidelity);

    /// \brief Server role, once per host tick after `GameHost::tick`: advances the clock, then
    ///   writes, in order: the world (when n is a multiple of the fidelity's period: every tick for
    ///   k_high, every k_low_period_ticks for k_low; payload `serializeWorldState(world,
    ///   k_full | k_loadouts)`), the input (k_high only, when `applied_input` is non-null; payload
    ///   `serializeWorldInput`), then each datagram of `messages` for which
    ///   `isRecordedMessage(k_server, type)` holds, as a k_message in the given order (others and
    ///   undecodable ones are skipped).
    /// \pre Constructed with Role::k_server.
    void recordServerTick(WorldState const& world, WorldInput const* applied_input,
                          std::span<std::vector<std::byte> const> messages,
                          StreamMemory const& memory);

    /// \brief Client role: advances the clock by one tick. Call once per client loop iteration,
    ///   before that iteration's other calls.
    /// \pre Constructed with Role::k_client.
    void beginClientTick();
    /// \brief Client role, once per loop iteration after the world is composed: writes the
    ///   presented world when n is a multiple of the fidelity's period (every tick for k_high, every
    ///   k_low_period_ticks for k_low), payload `serializeWorldState(world, k_full | k_loadouts)`.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordPresentedWorld(WorldState const& world, StreamMemory const& memory);
    /// \brief Client role: a k_message of `datagram` when `isRecordedMessage(k_client, type)`;
    ///   otherwise, and for an empty or unrecognised datagram, nothing.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordReceivedMessage(std::vector<std::byte> const& datagram);
    /// \brief Client role: a k_viewer record for `agent_id`.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordViewer(std::uint64_t agent_id);
    /// \brief Client role, once per loop iteration after its predict steps: for k_high one
    ///   k_own_controls (`serializePlayerControls(controls)`, when non-empty) and k_actions
    ///   k_messages (`encodeActions`, at most k_max_actions_per_message each, in order, when
    ///   non-empty); for k_low nothing.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordOwnTick(std::span<PlayerControls const> controls,
                       std::span<AgentAction const> actions);

    /// \brief The records written since the last call, in write order.
    [[nodiscard]] std::vector<Record> takeRecords();
    /// \brief The current recording time (0 before the first tick call).
    [[nodiscard]] NanosecondI64 now() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/ring.hpp  (//src/unbound/replay:ring)
namespace unbound::replay {

/// \brief The most recent span of a record stream, cut only at world keys, so the kept records
///   always start with a keyframe group once the span is exceeded.
class Ring {
   public:
    /// \pre `span > 0`.
    explicit Ring(NanosecondI64 span);
    /// \brief Appends `records` (non-decreasing times, continuing the ones already held), then
    ///   finds the last k_world_key whose time is <= newest time - span and drops every record
    ///   before it in order. Nothing is dropped while no such key exists.
    void push(std::vector<Record> records);
    void clear();
    [[nodiscard]] std::deque<Record> const& records() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/summary.hpp  (//src/unbound/replay:summary)
namespace unbound::replay {

struct Tally {
    std::size_t count = 0;
    std::size_t bytes = 0;  ///< record bytes including the 13-byte record header
};

/// \brief What `replay_info` prints about one file.
struct Summary {
    Header header;
    NanosecondI64 first_time{};  ///< of the first record, 0 when there is none
    NanosecondI64 last_time{};
    std::size_t file_bytes = 0;
    bool truncated = false;
    std::array<Tally, k_record_kind_count> kinds{};  ///< indexed by RecordKind
    std::map<std::uint8_t, Tally> messages;           ///< k_message records by type byte
    std::size_t decoded_chain_records = 0;  ///< key/delta records whose bytes deserialized
    std::size_t orphan_deltas = 0;
};

/// \brief Decodes `file`, runs every record through a ChainDecoder, and deserializes each rebuilt
///   world (`deserializeWorldState`) and input (`deserializeWorldInput`).
/// \detail Throws std::runtime_error with what `decodeReplay`, `ChainDecoder::feed` or a
///   deserializer throws. `decoded_chain_records` + `orphan_deltas` equals the number of key and
///   delta records.
[[nodiscard]] Summary summarize(std::span<std::byte const> file);

/// \brief One `key: value` line each, in this order: `role: <server|client>`,
///   `fidelity: <low|high>`, `map: <stem>`, `duration_s: <(last_time - first_time) in s, one
///   decimal>`, `bytes: <file_bytes>`, `bytes_per_min: <file_bytes * 60 / duration in s, integer,
///   0 when the duration is 0>`, `truncated: <yes|no>`, `orphan_deltas: <n>`; then
///   `kind <recordKindName>: <count> records, <bytes> bytes` for each kind with count > 0 in
///   RecordKind order; then `message <type byte>: <count> records, <bytes> bytes` for each type in
///   ascending order. Lines end with '\n'.
[[nodiscard]] std::string formatSummary(Summary const& summary);

}  // namespace unbound::replay
```

```cpp
// src/unbound/replay/recording_session.hpp  (//src/unbound/replay:recording_session)
namespace unbound::replay {

/// \brief Flush the open file at least this often, in recording ticks.
inline constexpr std::int64_t k_flush_period_ticks = 100;

struct Settings {
    Fidelity fidelity = Fidelity::k_low;  ///< used by start() without an explicit fidelity
    bool record_on_start = false;         ///< auto-record: the first beginMap opens a file
    bool ring = false;                    ///< keep a k_high Ring of k_ring_span_ticks
    std::filesystem::path directory;      ///< created on the first file open
};

/// \brief What the render thread shows: the fidelity being recorded (none when idle), a counter
///   that rises by one on every saved file (stop or ring save), and that file's name.
struct Status {
    std::optional<Fidelity> recording;
    std::uint32_t saves = 0;
    std::string last_saved;
};

/// \brief `<YYYYMMDD-HHMMSS>-<stem>-<role>-<fidelity>[-ring].ubreplay`, the time being
///   `header.started_unix_s` in UTC; every stem byte outside [A-Za-z0-9_-] becomes '_', and an
///   empty stem becomes "map". `-ring` exactly when `ring_save`.
[[nodiscard]] std::string replayFileName(Header const& header, bool ring_save);

/// \brief One session thread's recording: a StreamMemory fed for the whole session, an optional
///   file recording and an optional ring, both fed from the same calls.
/// \detail "Wanted" starts as `settings.record_on_start`; start() sets it (with the fidelity it
///   used) and stop() clears it. A file is open exactly while wanted and a map has begun. Each feed
///   call updates the memory first, then forwards to the file Recorder (if open) and the ring
///   Recorder (if `settings.ring`, always k_high), appends the file recorder's records to the file,
///   and flushes it once k_flush_period_ticks recording ticks have passed since the last flush.
///   Every opened file gets a fresh Recorder (time 0) and a header with this role, the file's
///   fidelity, the current map stem and the `now_unix_s` of the call that opened it. A name that
///   already exists in `directory` gets "-2", "-3", ... before ".ubreplay".
class RecordingSession {
   public:
    RecordingSession(Role role, Settings settings);
    /// \brief Closes the file.
    ~RecordingSession();

    /// \brief The first call begins the session's first map (opening a file when wanted). A later
    ///   call with a different stem closes the open file, clears the ring and, when wanted, opens a
    ///   new file; the same stem again changes nothing.
    void beginMap(std::string const& map_stem, std::int64_t now_unix_s);
    /// \brief Starts recording at `fidelity` (settings.fidelity when unset) and returns the new
    ///   file's name; while already recording, returns the open file's name and changes nothing.
    /// \pre beginMap was called.
    /// \throws std::runtime_error when the directory or file cannot be created; wanted stays false.
    std::string start(std::optional<Fidelity> fidelity, std::int64_t now_unix_s);
    /// \brief Closes the open file and returns its name (Status::saves rises, last_saved is it);
    ///   nullopt when not recording.
    std::optional<std::string> stop();
    /// \brief Writes the ring's records under a k_high header with `-ring` and returns the name
    ///   (Status::saves rises).
    /// \throws std::runtime_error when `settings.ring` is false ("replay ring is off"), when the ring
    ///   holds no world key yet ("replay ring is empty"), or on an I/O failure.
    std::string saveRing(std::int64_t now_unix_s);

    /// \brief Server role: the memory observes every datagram of `messages`, then
    ///   Recorder::recordServerTick on each recorder.
    void serverTick(WorldState const& world, WorldInput const* applied_input,
                    std::span<std::vector<std::byte> const> messages);
    /// \brief Server role: the viewer written after each world key (the listen host's ego).
    void setServerViewer(std::optional<std::uint64_t> agent_id);
    /// \brief Client role: Recorder::beginClientTick on each recorder.
    void clientTick();
    /// \brief Client role: Recorder::recordPresentedWorld on each recorder.
    void clientWorld(WorldState const& world);
    /// \brief Client role: the memory observes it, then Recorder::recordReceivedMessage.
    void clientMessage(std::vector<std::byte> const& datagram);
    /// \brief Client role: sets the memory's viewer, then Recorder::recordViewer.
    void clientViewer(std::uint64_t agent_id);
    /// \brief Client role: Recorder::recordOwnTick on each recorder.
    void clientOwnTick(std::span<PlayerControls const> controls,
                       std::span<AgentAction const> actions);

    [[nodiscard]] Status status() const;
};

}  // namespace unbound::replay
```

```cpp
// src/unbound/server/game_host.hpp  (additions)

/// \brief Turns the record feed on or off (off at construction).
/// \detail Turning it on queues, at once, one copy of each convergent datagram as the host would
///   broadcast it now: k_roster, k_spawn_markers, k_stats, k_session_info, k_match_state,
///   k_sim_rules. While on, the feed also gets: every datagram `tick()` broadcasts to all peers
///   (whether or not any peer is connected); per `tick()`, each k_agent_loadouts message it builds,
///   one k_match_event per `matchEvents()` entry, and the tick's `toNetEvents(events())` as
///   k_game_events batches (at most k_max_game_events_per_message each, stamped with the current
///   map generation; none for a tick without events); one k_chat_line per line `deliverChat`
///   routes, whatever its scope or recipients (private command replies never); and the
///   k_session_info `changeMap` sends. Turning it off discards what is queued.
void setRecordFeed(bool enabled);
/// \brief The queued feed datagrams, oldest first; the queue is empty afterwards.
[[nodiscard]] std::vector<std::vector<std::byte>> takeRecordFeed();
/// \brief The WorldInput the most recent `tick()` applied (`GameServer::history().newest().input`);
///   nullptr before the first tick.
[[nodiscard]] WorldInput const* lastAppliedInput() const;
/// \brief What `/record` replies are built from: the fidelity of the recording running now (unset
///   when idle) and the configured fidelity. Handed to runChatCommand through CommandContext.
void setRecordingStatus(std::optional<replay::Fidelity> recording, replay::Fidelity configured);
```

```cpp
// src/unbound/server/server_command.hpp  (addition; the variant grows by one alternative at the end)

/// \brief Start or stop the server's replay recording (`/record`).
struct RecordCommand {
    enum class Action : std::uint8_t { k_start, k_stop };
    Action action = Action::k_start;
    std::optional<replay::Fidelity> fidelity;  ///< k_start only; unset = the configured one
};
```

```cpp
// src/unbound/server/chat_commands.hpp  (CommandContext grows; runChatCommand's \detail gains)
struct CommandContext {
    // ... existing fields ...
    std::optional<replay::Fidelity> recording;             ///< unset when not recording
    replay::Fidelity replay_fidelity = replay::Fidelity::k_low;  ///< the configured one
};
///   - "record": no args: "recording (<low|high>)" while `recording` is set, else "not recording".
///     "start" (case-insensitive) with at most one more arg, which must parse with
///     replay::parseFidelity: while recording, "already recording (<f>)" and no command; else
///     RecordCommand{k_start, parsed or unset} and "starting a <f> recording", <f> being the parsed
///     fidelity or `replay_fidelity`. "stop" (case-insensitive) with no further args: not recording,
///     "not recording" and no command; else RecordCommand{k_stop} and "stopping the recording".
///     Anything else (unknown first arg, a bad fidelity, extra args):
///     "usage: /record [start [low|high] | stop]".
```

```cpp
// src/unbound/app/session.hpp  (additions)
enum class ReplayRequestKind : std::uint8_t { k_toggle_recording, k_save_ring };
/// \brief One press of a replay key; a session thread acts once per new request_id (0 = none).
struct ReplayRequest {
    std::uint64_t request_id = 0;
    ReplayRequestKind kind = ReplayRequestKind::k_toggle_recording;
};
// ServeSettings gains `replay::Settings replay;` (runDedicatedServer, runHostThread).
// runHostThread and runClientThread gain `SnapshotBuffer<ReplayRequest>* replay_buffer`;
// runClientThread gains `replay::Settings replay_settings`.

// src/unbound/app/replay_label.hpp  (//src/unbound/app:replay_label, header-only, deps replay:recording_session)
/// \brief The label under the time-scale label: "SAVED <status.last_saved>" when `show_saved`;
///   otherwise "REC low" / "REC high" while `status.recording` is set; otherwise "".
[[nodiscard]] std::string replayLabel(replay::Status const& status, bool show_saved);
```

### App wiring (behaviour the coder implements; no new public API beyond the above)

- **Dedicated server (`runDedicatedServer`)** builds `RecordingSession(k_server, serve_settings.replay)` (ring forced off). It calls `host.setRecordFeed(true)` before the first tick and `beginMap(map_stem, now)` before the loop. After every `host.tick()` it calls `serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed())`. A `RecordCommand` in `executeHostCommand` (`HostCommandTarget` gains `replay::RecordingSession& replay` and the clock) calls `start`/`stop` and privately replies "recording to <name>", "recording failed: <what>" or "saved <name>" through `deliverPrivateChat`. A successful `ChangeMapCommand` calls `beginMap(new stem, now)`. After every change it calls `host.setRecordingStatus(status().recording, settings fidelity)`, and it does this once at start as well. The start-up log prints `[serve] recording replays to <dir> (<fidelity>)` when auto-record is on.
- **Listen host (`runHostThread`)** does the same with `ring = config.replay_ring`, plus `setServerViewer(k_ego_agent_id)`. On a new `ReplayRequest`: toggle = `stop()` when recording, else `start(nullopt)`; save ring = `saveRing`. Replies go to the host's own chat through `deliverPrivateChat(k_ego_agent_id, …)`, as in the command path. It publishes `status()` in every `SessionView`.
- **Joined client (`runClientThread`)** builds `RecordingSession(k_client, {client_replay_fidelity, client_record_replays, replay_ring, dir})`. It calls `clientTick()` once at the top of each loop iteration. For every unwrapped datagram, before the switch: `clientMessage(datagram)`. On an adopted `k_welcome`: `clientViewer(new_local_id)`. After the predict loop: `clientOwnTick(<this iteration's predicted.controls>, <this iteration's predicted.actions>)`. After `render_world` is composed (projectiles and explosions replaced, just before `session_view.setWorld`): `clientWorld(render_world)`. Iterations without a `client` (awaiting a map Welcome) record no world. On every adopted `k_session_info` whose map name differs from the last one: `beginMap(stemOfMapPath(map_name), now)`; the first announced map begins the session's first map. `ReplayRequest`s are handled as on the host; results are printed as `[replay] …` lines, and the status is published in `SessionView`.
- **Render thread (`app/main.cpp`)** resolves the two bindings like `bind_time_*` and publishes a `ReplayRequest` with a fresh id on each press (ignored while a text field has focus or chat is open). Each frame it draws `replayLabel(view.replay_status, show_saved)` centred, one ImGui text line below the time-scale label, in red for REC and in the time-scale amber for SAVED. `show_saved` is true for `k_saved_label_ms` after `saves` changes.
- `config/game_config.hpp`/`game_config_fields.cpp`: the seven fields in the config table above. `server_main.cpp` and `main.cpp` fill `ServeSettings::replay` and the client settings from the config.
- `.gitignore`: add `replays/`. `docs/KEYS.md`: two rows in the rebindable table ("Replay: start/stop recording (hosts and joined clients; inert in local play)" F9; "Replay: save the last 60 s ring (needs player setting `replay_ring = true`)" F10) and `/record` in the chat-command list.

## Acceptance criteria

1. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` are green (the last one up to the pre-existing render-edge failures named in ISSUES "Test-and-deps-hygiene leftovers" (a); no new violation).
2. For each role (server, client) and each fidelity (low, high): a recording decodes with `decodeReplay` and the chain decoder rebuilds every world record (no orphan in a file recording). Each rebuilt world deserializes to a world that re-serializes (`k_full | k_loadouts`) to the same bytes as the world the recorder was given (the authoritative world for the server role, the presented world for the client role).
3. Both roles at low record a world exactly on tick indices that are multiples of `k_low_period_ticks`, and at high on every tick. For the same host session over the same ticks, the low file is smaller than the high file.
4. Every chain's first record is a key, and a key of each present chain appears at or after every multiple of `k_keyframe_period_ticks` within one period of it. Every `k_world_key` is followed at the same time by the memory's convergent datagrams in `MessageType` order, then the viewer when one is set.
5. A server recording started after a host has run for any number of ticks contains, in its first keyframe group, all six convergent types.
6. A client file contains only message types `isRecordedMessage(k_client, ·)` allows, plus own `k_actions` in high. A server file contains only types `isRecordedMessage(k_server, ·)` allows.
7. `/record`, `/record start [low|high]`, `/record stop` and malformed forms reply exactly as `runChatCommand`'s `\detail` states; start and stop take effect on the dedicated server and the listen host.
8. F9 on a listen host and on a joined client toggles recording; F10 with `replay_ring = true` writes a `-ring` file whose duration is at least `k_ring_span_ticks` ticks once the session has run longer than that (and less than span + one keyframe period); F10 with the ring off writes nothing and reports why.
9. A map-name change rolls to a new file (new stem in header and name). `/restart` and `/mode` do not.
10. A file whose process was killed decodes with `truncated` true or false and loses at most `k_flush_period_ticks` of recording time.
11. `replay_info FILE` prints `formatSummary` for a valid file and exits 0. For an invalid file it prints `replay_info: <file>: <reason>` to stderr and exits 1.
12. The REC/SAVED label is legible and overlaps neither the score element nor the announce line at 1280×720 and 1920×1080, with and without a time-scale label shown.
13. No change to `stepWorld`, `GameServer` behaviour, `k_snapshot_format_version` or any existing wire message.

## Test contract

The tester works from the headers and this section. Name relations and constants, never literal sizes.

- **`parseFidelity` / `fidelityName` / `roleName` / `recordKindName`**: each enum value round-trips through name and parse; mixed case parses; "", " low", "medium" and "lowx" give nullopt.
- **`encodeHeader` / `encodeRecord` / `decodeReplay`**:
  - Round trip: header fields and records (kinds, times, payloads including empty ones) are identical; `truncated == false`.
  - Boundaries: a header with no records; a stem of exactly 255 bytes; an empty stem; a zero-length payload.
  - Truncation: cutting the byte stream anywhere inside the last record drops just that record and sets `truncated`. Cutting inside the fixed header throws.
  - Rejections (throw): wrong magic; format version +1; snapshot version ≠ `k_snapshot_format_version`; role byte = `k_role_count`; fidelity byte = `k_fidelity_count`; kind byte = `k_record_kind_count`; a record time lower than its predecessor. Equal consecutive times are accepted.
  - Undefined (do not test): `encodeHeader` with a stem over 255 bytes.
- **`ChainDecoder::feed`**: key → payload; key then deltas → each equals the original full bytes; chains are independent (interleaved world/input records each rebuild correctly); a delta before any key of its chain → nullopt and `orphanDeltas()` + 1, and a later key restarts that chain; a delta encoded against different bytes than the chain's base → either throws or yields bytes ≠ original (only "no out-of-bounds, no hang" is promised; assert it does not crash). Non-chain kinds → nullopt, no count change.
- **`isConvergentMessage` / `isRecordedMessage`**: exhaustive over every `MessageType` value 1..`k_num_messages`-1 that `messageType` accepts. The sets are exactly the ones in the Doxygen; the client set equals the server set plus `k_hit_confirm` and `k_team_assigned`.
- **`StreamMemory`**: a newer convergent datagram of a type replaces the older, and different types coexist; `convergentMessages()` is ordered by type; non-convergent and garbage datagrams leave it unchanged; the viewer can be set and cleared.
- **`Recorder`** (build worlds with the existing `testing/` fixtures or small hand-built `WorldState`s, and datagrams with the `messages.hpp` encoders):
  - Time: first tick call → 0; each later tick call advances by `k_physics_tick_ns`; records inherit the preceding tick call's time.
  - Server low over `2 × k_keyframe_period_ticks + 1` ticks: world records exactly at multiples of `k_low_period_ticks`; keys exactly at 0 and at the multiples of `k_keyframe_period_ticks`; each key followed by the convergent group and the viewer (set and unset cases). No input records.
  - Server high: a world every tick; input records only when `applied_input` is non-null; chains decode (via `ChainDecoder`) to `serializeWorldInput` / `serializeWorldState(…, k_full | k_loadouts)` of the inputs given.
  - Messages: allowed types are recorded in the given order, disallowed and garbage ones skipped.
  - Client: `recordPresentedWorld` writes at low only on multiples of `k_low_period_ticks` and at high on every tick, and the chain rebuilds the given worlds (keys as for the server role); `recordReceivedMessage` applies the client whitelist; own controls and `k_actions` only at high and only when non-empty; more than `k_max_actions_per_message` actions split across messages that decode back to the same actions in order.
  - `takeRecords` returns each record once.
  - Precondition violations (wrong role, client call before `beginClientTick`) are undefined: do not test.
- **`Ring`**: nothing dropped until a world key is older than the span; after that, the first held record is a `k_world_key` whose time is ≤ newest − span, and no later key satisfies that; `clear` empties it. Keys are the only cut points (records between keys are never split out).
- **`replayFileName`**: the time is formatted in UTC (use a known epoch second such as 0 → `19700101-000000`); the substitution of disallowed stem bytes; empty stem → `map`; `-ring` suffix only for ring saves; role and fidelity names.
- **`RecordingSession`** (use `testing::TempDir()`-style scratch directories):
  - No file before `beginMap`, or while not wanted. `record_on_start` + `beginMap` opens exactly one file; `stop` returns its name and `status().saves` rises by one; a second `stop` → nullopt.
  - `start` while recording returns the same name and creates no file. `start(k_high)` writes a high header regardless of `settings.fidelity`.
  - `beginMap` with the same stem changes nothing; with a new stem it closes the file and, when wanted, opens a second file with the new stem.
  - Name collision: two files opened in the same second on the same stem get distinct names (the second with `-2`).
  - Directory creation: a non-existent nested directory is created. An unwritable path makes `start` throw and leaves `status().recording` unset.
  - `saveRing` throws with the ring off and on an empty ring. With the ring on, after more than `k_ring_span_ticks + k_keyframe_period_ticks` server ticks it writes a decodable high file whose first record is a world key and whose time span is ≥ span and < span + keyframe period.
  - Flush: after `k_flush_period_ticks` server ticks, reading the file from disk (while still open) decodes at least one world key.
- **`summarize` / `formatSummary`**: counts and bytes per kind and per message type add up to the file size minus the header; `decoded_chain_records + orphan_deltas` equals the key+delta count; the line order and formats are as documented (duration with one decimal; `bytes_per_min` 0 for a single-tick file); a corrupted delta makes `summarize` throw.
- **`GameHost` feed** (existing `game_host_test` fixtures over `LoopbackLink`):
  - Off by default: `takeRecordFeed()` is empty after ticks.
  - Enabling queues the six convergent types once, even with no joiner.
  - Ticks produce the cadence broadcasts, `k_game_events` only on ticks with events (all decode with the current map generation), `k_match_event` per match event, and `k_agent_loadouts` on loadout changes.
  - A chat line (team scope included) appears once. A command's private reply never appears.
  - `changeMap` adds a `k_session_info`.
  - Disabling discards the queue.
  - `lastAppliedInput()` is null before the first tick and afterwards equals `serializeWorldInput`-wise the input the tick applied (a known `setInput` for the ego shows up in it).
- **`runChatCommand` "record"**: every branch of the `\detail` (status idle and recording; start with none, low, HIGH, bad token, extra arg; start while recording; stop idle and recording; unknown sub-command; extra args to stop). Replies are exact strings. The command is present exactly in the accepted branches.
- **`replayLabel`**: the three cases, with SAVED winning over REC.
- **Smoke scenario (one test, `server/replay_recording_smoke_test`, in `server/` because a `replay → server` edge is not allowed; deps server:game_host, replay:recording_session, replay:summary, net, testing)**: a `GameHost` with two bots and one joiner over `LoopbackLink`, and a low `RecordingSession` (server role, `record_on_start`) fed as `runDedicatedServer` does. Run `2 × k_keyframe_period_ticks + k_low_period_ticks` ticks, with the joiner spawning (its `k_player_joined` match event) and one chat line, then `stop`, then `summarize` the file. It is decodable and not truncated; there are 3 world keys; `k_chat_line` and `k_match_event` messages are present, and `k_game_events` messages are present exactly when the host produced events in those ticks. The last rebuilt world re-serializes equal to `serializeWorldState(host.state(), k_full | k_loadouts)` at the last recorded tick. A second run of the same session at high over the same ticks produces a larger file.
- **Do not test:** literal file sizes or byte counts, the numeric values of the constants (use the names), `bytes_per_min` values, flush timing below the stated bound, the label's pixel position, config defaults (tests of the field table already exist), anything about the render thread's key handling.

## Playtest steps

1. `./play --host` with server config `bots = 4` (defaults otherwise). Expect: "REC low" in red under the time-label position within a second; after 60 s, `replays/<date>-<map>-server-low.ubreplay` exists and grows. Wrong: no label, or no file.
2. Press F9. Expect: "SAVED <name>" in amber for about 3 s, then no label; the file stops growing. Press F9 again: "REC low" and a new file with a later timestamp.
3. In chat: `/record` → "recording (low)"; `/record stop` → "stopping the recording", then "saved <name>"; `/record start high` → "starting a high recording", then "recording to <name>" and "REC high"; `/record start` → "already recording (high)"; `/record fast` → the usage line.
4. `bazel run //src/unbound/replay:replay_info -- $PWD/replays/<file>` for the low and the high file of about 60 s each with 4 bots plus you. Report `bytes_per_min` for both to the orchestrator for STATUS (the size judgement; the estimate is ≈ 2 and 5–6 MB/min at 8 players). Wrong: an error, `truncated: yes` on a cleanly stopped file, or `orphan_deltas` > 0.
5. Second machine or second instance: player config `client_record_replays = true`, then `./play --connect <host>`. Play 60 s, quit. Expect a `-client-low` file; `replay_info` shows `kind world_key`/`world_delta`, `kind viewer`, and `message 16` after you hit someone.
6. Player config `replay_ring = true`; host, play at least 90 s, press F10. Expect "SAVED …-server-high-ring.ubreplay"; `replay_info` duration between 60 and 65 s. With `replay_ring = false`, F10 prints "replay ring is off" in chat and writes nothing.
7. `./play --serve` (auto-record on); join, play 30 s; kill the server with Ctrl-C. Expect `replay_info` to read the file, with a duration within 1 s of the recorded time. `truncated` may be either.
8. `/map <another map>` while recording: a new file with the new map's stem starts; `/restart` keeps writing the same file.
9. Check the label at 1280×720 and 1920×1080, alone and together with a TIME label from the time-scale keys: both readable, neither overlapping the score or announce line.

## Sequencing

Each step builds and tests green on its own. Steps 1–5 touch only the new package and can run in parallel with any plan that does not edit `scripts/dependency_rules.txt`. Steps 6–10 touch `server/game_host.*`, `server/chat_commands.*`, `app/session.*`, `app/main.cpp` and `config/`, so they must not run in parallel with another plan editing those files.

1. `replay/BUILD.bazel` with `:format` (+ `replay_format_test`) and the new `dependency_rules.txt` lines (`replay -> common`, `replay -> physics`; add the others in the step that first uses them).
2. `:codec` (header/record codec, `ChainDecoder`) + `codec_test`; rules `replay -> sync`.
3. `:recorder` (`StreamMemory`, `isConvergentMessage`, `isRecordedMessage`, `Recorder`) + tests; rule `replay -> net`.
4. `:summary` + the `:replay_info` binary + `summary_test`.
5. `:ring` and `:recording_session` (file I/O, naming, start/stop/beginMap, flush, ring save) + tests.
6. `GameHost`: `setRecordFeed`, `takeRecordFeed`, `lastAppliedInput`, `setRecordingStatus` + feed tests; rule `server -> replay`; `server:game_host` gains `//src/unbound/replay:format`.
7. `RecordCommand` in `server_command.hpp`, `CommandContext` fields, the "record" branch of `runChatCommand` + chat-command tests (GameHost fills the two context fields from `setRecordingStatus`). Commands still do nothing when executed: `executeHostCommand` gets a no-op `RecordCommand` branch so the `std::visit` stays exhaustive.
8. Config fields, bindings, `ServeSettings::replay`, `ReplayRequest`, the new thread-main parameters (passed through from `main.cpp`/`server_main.cpp`, not yet used beyond construction), `.gitignore`, `docs/KEYS.md` rows.
9. Server-side wiring: `runDedicatedServer` and `runHostThread` (feed, auto-record, `RecordCommand` execution, map roll, requests, status publish) + `server/replay_recording_smoke_test`.
10. Client-side wiring in `runClientThread`; `app/replay_label.hpp`; the render-thread key handling and label in `main.cpp`.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`replay` → common/physics/sync/net; `server` → replay:format).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change; no clock in `replay/`; recording time is its own tick count).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
