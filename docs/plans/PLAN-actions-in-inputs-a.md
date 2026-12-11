# PLAN-actions-in-inputs-a: the host takes authored actions from `k_inputs`, each exactly once; compact controls; a seq floor in the Welcome

Status: ready
Pair: high (a second delivery path into the server's action intake; the dedupe rule must hold for reordered, duplicated, reconnecting, released and hostile senders)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §3 S3 ("Actions ride the input datagram: yes") and §4 S3 ("carries the unacked actions inside the per-tick input datagram ... The server dedupes by seq, and the snapshot's `actions_received` acts as the ack"); docs/reports/2026-12-10-netcode-16v16-audit.md finding #3 ("later piggyback unacked actions in `k_inputs`") and plan A step 2; finding #40 ("upstream input is 130-155 B x 100/s per client (8-deep controls batch) ... send entries after the newest applied tick, aim relative to a base"), whose codec half this part takes (the client half is part b).
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: `PLAN-timing-visibility-a` (its `k_inputs` slack sample in the private `GameHost::noteInputSlack`, which this part fences by map generation) and `PLAN-timing-visibility-b` (series order); `PLAN-wire-transport-a`, `-b`, `-c`, `-d` (`-b`'s Welcome layout with `stream_epoch`, its two `onHello` branches and `k_leave`; the others by file order in `net/messages.*` and `server/game_host.*`); `PLAN-wire-snapshot-a`, `-b` (file overlap in `net/messages.*` and `server/game_host.*` only). Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, `PLAN-wire-renumber.md`, `PLAN-lead-shedding.md`. Parts: **a** (this: wire codecs, the Welcome seq floor and the host intake), **b** (`PLAN-actions-in-inputs-b.md`: the joined and stress clients switch to it and trim the controls redundancy), **c** (`PLAN-actions-in-inputs-c.md`: per-tick game events and the uplink slack field); each leaves `main` green.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today every authored action (a shot, jump, dash, slot switch) travels on the client's one ordered reliable stream, so one lost chat line, team pick or ballot holds back every later shot behind it, and each action is a 107-byte payload resent up to 12 times. This series moves the actions into the per-tick `k_inputs` datagram that already goes out every tick, resent there until the snapshot's `actions_received` covers them. Part a builds the half that must be right first: the wire codec, a host that takes an action from either path (`k_inputs` or `k_actions`) exactly once whatever the order, duplication, reconnect or release, a Welcome that tells a client process the lowest seq the host will still take from it, and a smaller controls batch. The promise it serves (TARGET, "feels local at any ping"): a shot fires when and where it was pressed, and a lost unrelated message never delays it.

## Scope

- In:
  - `sync/actions_batch` (new leaf): the compact action-list codec carried in `k_inputs`, `wireActionFieldsValid` (the one field-range check shared with `decodeActions`), and `tickRuns`.
  - `sync/controls_batch`: the batch loses its leading format-version byte and codes ticks in whole ticks (audit #40, the codec half; the client half, a shorter batch, is part b).
  - `k_inputs` layout: the controls batch, then the client's map generation and its unacked actions (`encodeInputs` gains two defaulted parameters; `InputsMessage`, `decodeInputsMessage`; `decodeInputs` keeps its signature).
  - Welcome: a varint `action_seq_floor` after wire-transport-b's `stream_epoch`; `decodeWelcomeActionSeqFloor`.
  - `server/action_intake` (new leaf): `takeIfFresh` (the seq watermark rule) and `actionSeqFloor`.
  - `GameHost`: a per-joiner action watermark `Joiner::action_seq_taken`; every `k_inputs` action run and every `k_actions` list passes `takeIfFresh` before `queueActions`; `k_inputs` actions of another map generation are ignored; each snapshot part's `actions_received` is the joiner's watermark; every Welcome carries `actionSeqFloor` of the joiner's watermark; the one slack sample (`GameHost::noteInputSlack`) is taken only from a `k_inputs` of the host's map generation, and the `takeJoinerInputTimings` Doxygen says so.
- Out (non-goals and follow-ups):
  - Any client sending actions in `k_inputs`, adopting the Welcome floor or shortening its controls batch: part b. After part a the clients still send `k_actions` on the reliable stream, now deduped.
  - Removing `MessageType::k_actions` and the host's `k_actions` case: `PLAN-wire-renumber.md` (after part c). Until then it stays decodable and accepted (tests, `local_session.cpp:605-616` and a hostile sender use it).
  - Per-tick game events and the slack field: part c.
  - Any change to `GameServer::queueActions`, `stepWorld` or the late window: the server's judgement is untouched, so the kernel identity hash does not move.
  - Coding the first entry's aim against a base other than "none" (audit #40's "aim relative to a base"): a base both ends hold needs an acknowledged control, and an ack is at least a round trip old, so at internet ping every carried control is newer than any acked one and nothing is saved; the first entry stays absolute so that each datagram decodes alone.
  - An unordered lane for hit cues (S8, postponed), selective acks, the reliable bundles themselves (wire-transport).

## Current state

- `k_inputs` (`src/unbound/net/messages.hpp:344-346`, `messages.cpp:112-113`, `:196-198`): the type byte, then `encodeControlsBatch(controls)`. The joined client sends its last 8 stamped controls every loop (`src/unbound/session/client_session.cpp:500`, `:1316-1332`).
- Controls batch (`src/unbound/sync/controls_batch.hpp:14-62`): `u8 k_snapshot_format_version`, `varint n`, then per entry against its predecessor p (`PlayerControls{}` for entry 0) `u8 flags` and the changed fields; flag 0x01 tick: zigzag of `tick − p.tick` in ns (wrapping), clear when exactly `p.tick + k_physics_tick_ns`; any i64 tick is allowed. `k_max_controls_entry_bytes = 34` (= 1 flags + 10 tick + 2 levels + 3 yaw + 3 pitch + 3 × 5 aim). Only `k_inputs` uses the batch (`messages.cpp:113`, `:198`; no other caller in `src/`, `unbound/`, `tests/`, `tools/`).
- `GameServer::queueControls` drops a tag at/before the world tick and one more than `k_max_authored_lead_ticks` ahead (`src/unbound/server/game_server.cpp:832-844`); `authoredInput` applies only a tag exactly equal to the produced tick, so a tag that is not a whole tick is never applied.
- `k_actions` (`messages.hpp:813-829`, `messages.cpp:1564-1620`): `u8 count` (1..`k_max_actions_per_message` = 16), then per action `u8 kind, i64 tick_ns, u64 seq, u8 slot, u64 first_projectile_id`, basis `3 x i64` origin, `3 x i64` aim target, `3 x i64` velocity, `u16 yaw, i16 pitch`, `3 x i8` thrust: 105 bytes per action. `decodeActions` rejects kind ≥ `k_action_kind_count` (11, `unbound/state/controls.hpp:165`), seq 0, slot ≥ `k_inventory_slot_count` (6, `unbound/game/loadout.hpp:45`), thrust outside {-1,0,1}, pitch beyond ±`k_pitch_quarter_turn_units` (16384, `unbound/common/angle.hpp:21`), origin or aim beyond ±`k_max_wire_coordinate_mm` (2^31, `src/unbound/sync/serialization.hpp:55`), velocity beyond ±`k_max_wire_speed_mm_s` (2^31, `:59`).
- Client send: one `k_actions` per predicted tick that acted, on the reliable stream (`client_session.cpp:1322-1324`); the stress client the same (`tests/stress/stress_client.cpp:178-180`).
- Host intake (`src/unbound/server/game_host.cpp:1653-1673`): `k_inputs` → `queueControls` per control, only with `joiner->agent_id`; `k_actions` → one `queueActions(agent, list, actionsBlindWindow(...))`, only with an agent id. No dedupe anywhere: exactly-once comes from the ordered reliable stream alone. After timing-visibility-a the `k_inputs` case also adds one `inputArrivalSlackTicks` sample per datagram with an agent id and at least one control: inside `if (joiner->agent_id)`, `if (!controls.empty()) noteInputSlack(*joiner, <max controls.tick>);`, the one call of the private `GameHost::noteInputSlack`, the only place a slack sample is computed (`PLAN-timing-visibility-a.md`, Design "Collecting per joiner" and "The sample filter"). The `slack` bullet of the `takeJoinerInputTimings` Doxygen reads "one inputArrivalSlackTicks sample per k_inputs datagram that decoded to at least one control while the joiner held an agent id, from the largest `controls.tick` in it and the world tick at its poll".
- `GameServer::queueActions` (`src/unbound/server/game_server.hpp:401-436`, `game_server.cpp:846-940`) takes one tick's list; a list of mixed ticks is `k_gate_closed` as a whole; it raises `highestActionSeq(agent)` (`:448-453`) to the list's highest seq whatever the outcome; `highestActionSeq` survives `resetAgent`, while `removeAgent` and `resetWorld` clear it (`game_server.cpp:116`, `:567`). The per-tick cap is `k_max_authored_actions_per_tick` = `k_max_actions_per_message` (`game_server.hpp:83`).
- Projectile ids: a spawn whose id is below the running spawn count is refused `k_bad_projectile_id`; a later spawn with higher ids is accepted even when an earlier one is missing (`src/unbound/physics/action_gate.hpp:289-292`, `action_gate.cpp:154-196`). So an earlier shot that arrives after a later one was applied is refused; the ordered stream prevents that today.
- Ack: `sendSnapshotTo` stamps every part with `m_server.highestActionSeq(agent)` or `k_every_action_received` without an agent (`game_host.cpp:1924-1928`). `GameClient::applySnapshot` (`src/unbound/client/game_client.cpp:572-587`) replays a logged, verdict-less action at/before S with `seq > actions_received` as in flight.
- Welcome (`messages.hpp:332-343`, `messages.cpp:86-100`, `:170-195`): type, `u64 agent_id`, `u32 map_generation`, then the reduced world; wire-transport-b inserts `u32 stream_epoch` after the generation. All eight Welcome sends go to one joiner each (`game_host.cpp:324`, `:370`, `:1040`, `:1401`, `:1457`, `:1474`, `:1487`, `:1519`). The session builds its `GameClient` with `next_action_seq` at the handshake Welcome (`client_session.cpp:356-362`) and rebuilds it at every adopted Welcome (`:712-724`, after `next_action_seq = client->nextActionSeq()`); the stress client keeps `m_next_action_seq` (`stress_client.hpp:167`). `next_action_seq` starts at 1 per session thread (`client_session.cpp:207`).
- Joiner lifetime: a `Joiner` is created in `onHello` for an unknown peer (`game_host.cpp:1354-1370`). After wire-transport-b a later Hello of the same peer (outside `k_hello_repeat_min_ticks` = 25, `game_host.hpp:115`) either keeps the stream (same nonce) or resets it with everything owed (another nonce); both keep `agent_id`. `k_leave` naming the joiner's epoch releases it at once through `releaseJoinerByPeer` (`:1908-1923`), the timeout after `k_client_timeout_ticks` (500, `game_host.hpp:62`). `changeMap` bumps `m_map_generation` (`:1023`) and keeps every joiner.
- Hostile datagrams: `poll()` drops any datagram whose `handleDatagram` throws (`game_host.cpp:1847-1855`).
- STATUS: `docs/status/network.md` line 6 (the ack) and line 8 (one reliable stream per joiner; "each `k_inputs` datagram carries the client's last few stamped controls as one delta batch").

## Design

Modules: `sync` (new `:actions_batch`, `controls_batch.*`), `net` (`messages.hpp/.cpp`, `BUILD.bazel`), `server` (new `:action_intake`, `game_host.hpp/.cpp`, `BUILD.bazel`). New edges: `//src/unbound/net:messages -> //src/unbound/sync:actions_batch` (`net -> sync` allowed), `//src/unbound/server:game_host -> //src/unbound/sync:actions_batch` (`server -> sync`, `scripts/dependency_rules.txt:586`) and `-> //src/unbound/server:action_intake` (same package). `:actions_batch` deps: `:serialization`, `:varint`, `//unbound/common:angle`, `//unbound/common:units`, `//unbound/game:loadout` (for `k_inventory_slot_count`; `unbound/game/BUILD.bazel:391`), `//unbound/kinematics:tuning`, `//unbound/state:controls`. `:action_intake` deps: `//unbound/state:controls` only. No thread change: everything runs in `GameHost::poll()`.

### The delivery invariant this series relies on

Part b's client carries, in every `k_inputs` datagram, every action it has not seen acknowledged and that is not yet past the late window, oldest first, cut only at whole tick runs (and `encodeInputs` keeps at least the oldest run). So any datagram that delivers seq s also delivers every lower seq the server can still accept. Hence the host never needs to accept a seq below one it already took: a lower seq arriving later is a duplicate (or past the window, where `queueActions` would refuse it `k_too_late` anyway). The `k_actions` path is ordered by the reliable stream and keeps the same property. That makes a single watermark per connection both the dedupe key and the ack.

### Dedupe: one watermark per joiner

- `Joiner::action_seq_taken` (u64, 0 at creation): the highest seq the host passed to `queueActions` for this joiner.
- A run (a non-empty list of one tick's actions) is fresh when its lowest seq is above the watermark. A fresh run raises the watermark to its highest seq and goes to `queueActions` with its blind window (`actionsBlindWindow`, unchanged); a stale run is dropped whole, silently (no verdict: the first copy already earned one).
- `k_inputs`: `tickRuns(actions)` cuts the decoded list into maximal runs of equal tick, in order; each run passes `takeIfFresh`, then `queueActions`. `k_actions`: the whole decoded list is one run (no cut), so a hostile mixed-tick list is still refused `k_gate_closed` by `queueActions` as today.
- A joiner without an agent id takes nothing and raises nothing (as today, `game_host.cpp:1654`, `:1666`).
- The watermark is raised for every run passed to `queueActions` whatever its outcome (accepted, late, refused), as `highestActionSeq` is today.
- Why per joiner and not `GameServer::highestActionSeq`: `removeAgent` clears the server's value (team switch to spectator, elimination), after which a duplicate of an already applied action would look fresh again. The joiner's value lives as long as the joiner.

### Watermark lifetime and the Welcome seq floor

The client's seq space is per session thread: `next_action_seq` starts at 1 and is carried across every rebuilt `GameClient` (`client_session.cpp:207`, `:307`, `:712`, `:724`), so it only grows within one session, across respawns, reconnects and map changes.

- The watermark is 0 at `Joiner` creation (a peer the host does not hold, `game_host.cpp:1365-1369`) and is never reset afterwards: not in either `onHello` branch of wire-transport-b (same nonce: stream kept; another nonce: full reset, which happens at every reconnect and map-wait episode), not at `changeMap`. The coder must not put `action_seq_taken` into either reset block.
- Keeping it across a reconnect is what makes a stale copy of an already applied action, reordered behind the reconnect Hello by even a few milliseconds, a duplicate rather than a second application (a jump or dash has no projectile id that would refuse it).
- Seq floor: every Welcome to a joiner carries `actionSeqFloor(joiner.action_seq_taken)` = watermark + 1 (saturating at 2^64 − 1). Part b's clients set their next seq to at least the floor at every adopted Welcome, before building the client from it. So a new session (a restarted process, or a new session thread after a disconnect from the menu) on the address and port of a joiner the host still holds (crashed without a leave, inside the 5 s timeout) starts above the old watermark at its first Welcome: its Hello carries another nonce (the session seeds it from `std::random_device`, wire-transport-b), the host keeps the joiner and its watermark, and the answering Welcome names the floor. It sends no action before that Welcome, because it predicts nothing before it holds a client. Seqs stay small (the floor is the joiner's own count plus one), so `actions_received + 1` keeps its 1-3 varint bytes in wire-transport-c's part header and the first carried action's absolute seq takes 1-3 bytes.
- A released joiner (timeout, leave, kick) is gone with its watermark; the peer's next Hello creates a new `Joiner` at 0, whose Welcome names floor 1. Copies of the old connection's `k_inputs` that arrive after that Hello cannot be taken: the new joiner has no agent id until it spawns, and a `k_inputs` from a joiner without one adds no action and raises nothing. The spawn needs the Welcome to reach the client and its spawn request to come back (at least one round trip after the Hello), and the old session stopped sending before it sent its leave, so its copies travel the same path ahead of the new Hello; one arriving after the spawn needs a reorder by more than a round trip. After a timeout release the copies are at least 5 s old. If such a copy did arrive after the spawn, `queueActions` refuses it (`k_too_late`) and the watermark rises to its seq; the new session's actions are then dropped until its next adopted Welcome (its next respawn) raises its seqs to the floor. That bounded loss is accepted for an event that needs a reorder longer than a round trip.
- Between parts a and b the clients do not read the floor yet: a new session on a live joiner's address sends `k_actions` from seq 1, which the watermark drops until it passes the old one. A gap of one merge, for a case that needs a crash, a restart within 5 s and the same source port.
- So this part depends on wire-transport-b for file order (its `onHello` branches and Welcome layout), and on the stream epoch only for the `k_actions` path, whose bundles of an old epoch the stream drops before their payloads reach the host's dispatch.

### Map generation fence

`k_inputs` carries the sender's map generation (the generation of its adopted Welcome, `JoinerLink::map_generation`, `src/unbound/session/joiner_link.hpp:26`). The host ignores the action part (not the controls) of a `k_inputs` whose generation differs from `m_map_generation`: an action of the old map arriving after `changeMap` is neither applied to the new world nor raises the watermark. Controls stay unfenced, as today (their tags past `k_max_authored_lead_ticks` are dropped by `queueControls`; fencing them would change the behaviour every existing map-change test relies on). The slack sample is taken only from a `k_inputs` of the host's generation (its tags belong to the old world's clock otherwise): the guard of the one `noteInputSlack` call becomes `message.map_generation == m_map_generation && !message.controls.empty()` (inside the agent-id branch), and the `slack` bullet of the `takeJoinerInputTimings` Doxygen gains the same condition (API sketch). Part c feeds its wire window inside `noteInputSlack`, so both windows share this one filter.

### Compact controls batch (audit #40, codec half)

- No leading version byte: the Hello's version handshake already refuses a mismatched build, the batch rides only in `k_inputs`, and nothing records it.
- Ticks in whole ticks: entry i's tick field is the zigzag of `d = count(tick) − count(p.tick)` with `count(t) = toNanos(t) / k_physics_tick_ns` (entry 0 against count 0), present exactly when `d != 1`. Precondition: every tick is a whole, non-negative multiple of `k_physics_tick_ns` (the client stamps whole ticks; the host applies only whole ticks, Current state). Decode rejects a count outside `[0, INT64_MAX / k_physics_tick_ns]`.
- `k_max_controls_entry_bytes` becomes 30: the tick field shrinks from 10 to 6 bytes (`|d| <= INT64_MAX / 10^7 < 2^40`, zigzag below 2^41, 6 LEB128 bytes); the other fields are unchanged (1 + 6 + 2 + 3 + 3 + 15).
- Per datagram this saves the version byte and 3-4 tick bytes of entry 0 (an hour-long session's tick is about 4·10^12 ns, 7 zigzag bytes, against 360 000 ticks, 3 bytes), which pays for the `varint c`, generation and action count bytes `k_inputs` gains. The large saving is part b's shorter batch (4 entries instead of 8 on a clean link, about 40-50 bytes per datagram).

### Wire layout

`k_inputs`: `u8 type`, `varint c` (byte length of the controls batch), `c` bytes `encodeControlsBatch(controls)`, then `encodeActionsBatch(carried, map_generation)`.

`encodeActionsBatch`: `varint map_generation`, `varint n` (0..`k_max_actions_per_inputs` = 255), then n entries, each against its predecessor p (entry 0: tick count 0, seq 0); `last_pid` is the newest earlier entry's non-zero `first_projectile_id`, else 0:
- `u8 kind` (< `k_action_kind_count`);
- `varint dt`: entry 0 the absolute tick count `toNanos(tick) / k_physics_tick_ns`, later entries the count minus p's (ticks never decrease);
- `varint ds` = seq − p.seq, at least 1 (so seq 0 cannot occur and seqs strictly increase);
- `u8 slot` (< `k_inventory_slot_count`);
- `u8 fields`: bit 0 `first_projectile_id != 0`, bit 1 `basis != LaunchBasis{}`, bit 2 `thrust != {0,0,0}`; bits 3-7 zero;
- bit 0: zigzag of `first_projectile_id − last_pid` (wrapping 64-bit);
- bit 1: origin x, y, z as zigzag mm; aim target minus origin, x, y, z, zigzag mm (wrapping); shooter velocity x, y, z zigzag mm/s; `varint yaw`; zigzag pitch;
- bit 2: `u8` thrust codes, x in bits 0-1, y in bits 2-3, z in bits 4-5, code 0 for 0, 1 for +1, 2 for −1; code 3 and bits 6-7 rejected.

An action with neither pid, basis nor thrust, one seq after its predecessor in the same tick, is exactly 5 bytes. A fire takes about 35-45 bytes (a pid delta of 1-5 bytes, nine coordinates of 2-5 bytes, yaw and pitch 1-3 each; an estimate, no design rule depends on it) against 105 in `k_actions`.

`encodeInputs` keeps whole runs only: it carries the longest prefix of `tickRuns(actions)` whose datagram stays within `k_max_whole_payload_bytes` (1192, `src/unbound/net/fragment.hpp:21`) and holds at most `k_max_actions_per_inputs` actions, and always at least the first run (that datagram may then exceed one UDP payload and `UdpChannel` fragments it). 8 controls take at most 1 + 8 × 30 = 241 bytes, the header 1 + 2 + 5 + 2, leaving over 900 bytes, about 20 fires.

Welcome: `u8 type | u64 agent_id | u32 map_generation | u32 stream_epoch | varint action_seq_floor | world`. A varint keeps a fresh joiner's Welcome one byte longer (floor 1) and a long session's at most 3 bytes longer (floor below 2^21); the bound is 10 bytes.

Welcome size: every Welcome field but the floor is fixed width, so the size is counted from the encoders (`net/messages.cpp:86-110`; `sync/serialization.cpp` `snapshotRecords`, `putPlayer`, `putFlag`; `sync/snapshot_records.cpp` `joinSnapshotRecords`): 1 type + 8 agent id + 4 generation + 4 epoch + the floor (1-10) + head 78 + six section counts 24 + the recipient's owner-form record with loadout + 100 per flag. The record of `messages_test.cc`'s crowded recipient (all rope pivots live, no optional field present) is 471 B; each optional field present adds its payload (`vitals.last_damage` 8, `slots.switched_at` 8, `melee.deployed_at` 8, `look.aim_target` 24, `look.laser_mark` 8), 527 B with all five. So, with wire-transport-b's 5-flag bound on the one-datagram promise: the crowded Welcome at 5 flags and floor 2^64 − 1 is 1100 B of `k_max_whole_payload_bytes` (1192), 92 B margin; with all five optional fields present, 1156 B, 36 B margin. At 6 flags the same crowded Welcome would be 1200 B for floor 2^64 − 1 (1192 B for a floor below 2^14): 6 flags stay outside the promise. Today's 6-flag crowded Welcome counts to 1186 B, consistent with `WelcomeOfACrowdedWorldIsOneDatagramUpToSixFlags` passing on `main`. A map offers one team-0 flag or one flag per team 1 and 2 (`src/unbound/world/map_flag_modes.hpp:10-14`), and `seededFlags` (`src/unbound/server/flag_presence.cpp:61-69`) keeps one of the two layouts, so a real Welcome holds at most two flags.

### Decode order and hostile input

The host decodes the whole `k_inputs` (controls, generation, actions) before it queues anything; any throw drops the datagram whole (`poll()`'s catch). `decodeActionsBatch` checks `n` against the bytes left before allocating (every entry is at least 5 bytes), applies `wireActionFieldsValid` to each action, rejects a tick count above `INT64_MAX / k_physics_tick_ns`, a `ds` of 0 or a seq that wraps, and trailing bytes. A hostile client can push its own watermark to 2^64 − 1; it then loses its own actions, nobody else's, and its floor saturates instead of wrapping to 0.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_max_actions_per_inputs` | 255 | engineering bound: 1192 bytes / 5-byte minimum entry, rounded to the `u8` range used elsewhere |
| `k_max_controls_entry_bytes` | 30 | field widths above (1 + 6 + 2 + 3 + 3 + 15) |
| datagram budget | `k_max_whole_payload_bytes` (1192) | `net/fragment.hpp:21` |
| tick | `k_physics_tick_ns` (10 ms) | `unbound/kinematics/tuning.hpp:25` |

### Public API sketch

`src/unbound/sync/controls_batch.hpp` (changed; `<...>` marks existing Doxygen text kept word for word; the `\detail` of `decodeControlsBatch` stays as it is):

```cpp
/// \brief The most bytes one batch entry takes for a control whose view_pitch lies within
///   +-k_pitch_quarter_turn_units, whose aim components lie within +-k_max_wire_coordinate_mm and
///   whose tick meets encodeControlsBatch's precondition.
inline constexpr std::size_t k_max_controls_entry_bytes = 30;

/// \brief Encodes stamped controls (oldest first, ticks in any order) as a batch of per-control
///   deltas, each against the control before it.
/// \detail Layout: unsigned varint n = controls.size(), then n entries (<the existing varint and
///   zigzag sentence>). Entry i is written against its predecessor p (<the existing p
///   sentence>): `u8 flags`, then in this order and only when its flag bit is set:
///   0x01 tick: zigzag of d = toNanos(tick) / k_physics_tick_ns - toNanos(p.tick) /
///        k_physics_tick_ns (a count of ticks); when clear, the count is p's plus 1. Set exactly
///        when d != 1.
///   <the existing 0x02 levels, 0x04 view and 0x08 aim lines and "Bits 0x10..0x80 are 0".>
///   So an entry whose control equals its predecessor except one tick later is exactly 1 byte, an
///   entry is at most k_max_controls_entry_bytes, and the whole batch is (varint length of n) +
///   the sum of its entries' lengths. Deterministic.
/// \pre Every tick is a whole multiple of k_physics_tick_ns in [0, INT64_MAX] and thrust_z of
///   every control lies in {-1, 0, 1} (otherwise the bytes are unspecified, but memory-safe). A
///   view_pitch or aim component out of range encodes into bytes decodeControlsBatch rejects.
[[nodiscard]] std::vector<std::byte> encodeControlsBatch(std::span<PlayerControls const> controls);

/// \brief Decodes encodeControlsBatch: for every batch meeting its precondition, with
///   view_pitch within +-k_pitch_quarter_turn_units and aim components within
///   +-k_max_wire_coordinate_mm, returns controls equal to the input field by field, in order.
/// \throws std::runtime_error when `bytes` is empty; n exceeds the bytes left after it; a
///   decoded tick count lies outside [0, INT64_MAX / k_physics_tick_ns]; an entry has a flag bit
///   in 0x10..0x80; L has a bit above bit 12, or thrust code 3; flag 0x08 is set while the
///   entry's aim is absent; the yaw difference lies outside [-32768, 32767]; the pitch
///   p.view_pitch + d (exact) lies outside +-k_pitch_quarter_turn_units; an aim component lies
///   outside +-k_max_wire_coordinate_mm; a varint runs past the end or is malformed
///   (readVarint); bytes remain after the n-th entry.
[[nodiscard]] std::vector<PlayerControls> decodeControlsBatch(std::span<std::byte const> bytes);
```

`src/unbound/sync/actions_batch.hpp` (new, target `//src/unbound/sync:actions_batch`):

```cpp
/// \brief The most actions one k_inputs datagram carries (decodeActionsBatch rejects more).
inline constexpr std::size_t k_max_actions_per_inputs = 255;

/// \brief Whether every field of `action` is representable on the wire: kind below
///   k_action_kind_count, seq above 0, slot below k_inventory_slot_count, each thrust component in
///   {-1, 0, 1}, basis pitch within +-k_pitch_quarter_turn_units, every origin and aim_target
///   component within +-k_max_wire_coordinate_mm and every shooter_velocity component within
///   +-k_max_wire_speed_mm_s (bounds inclusive). The tick is not checked. Pure.
[[nodiscard]] bool wireActionFieldsValid(AgentAction const& action);

/// \brief Encodes `actions` (oldest first) and the sender's map generation as the action part
///   of a k_inputs datagram.
/// \pre `actions.size() <= k_max_actions_per_inputs`; seqs strictly increase; ticks never
///   decrease; every tick is a non-negative whole multiple of k_physics_tick_ns; every action
///   satisfies wireActionFieldsValid. A violation gives unspecified (memory-safe) bytes.
/// \detail Layout (varints are sync/varint LEB128, "zigzag" is zigzag then LEB128): `varint
///   map_generation`, `varint n`, then n entries against the predecessor p (entry 0: tick count 0,
///   seq 0); `last_pid` is the newest earlier non-zero first_projectile_id, else 0:
///   `u8 kind`; `varint dt` (entry 0: toNanos(tick) / k_physics_tick_ns; later: that count minus
///   p's); `varint ds` = seq - p.seq; `u8 slot`; `u8 fields` (bit 0: first_projectile_id != 0,
///   bit 1: basis != LaunchBasis{}, bit 2: thrust != {0,0,0}); with bit 0 the zigzag of
///   first_projectile_id - last_pid (wrapping 64-bit); with bit 1 origin x, y, z (zigzag mm),
///   aim_target - origin x, y, z (zigzag mm, wrapping), shooter_velocity x, y, z (zigzag mm/s),
///   `varint yaw`, zigzag pitch; with bit 2 one byte of thrust codes (x bits 0-1, y bits 2-3,
///   z bits 4-5; 0 for 0, 1 for +1, 2 for -1). An entry with fields 0, dt 0 and ds 1 is exactly
///   5 bytes. Deterministic.
[[nodiscard]] std::vector<std::byte> encodeActionsBatch(std::span<AgentAction const> actions,
                                                        std::uint32_t map_generation);

/// \brief The decoded action part of a k_inputs datagram.
struct ActionsBatch {
    std::uint32_t map_generation = 0;
    std::vector<AgentAction> actions;
    bool operator==(ActionsBatch const&) const = default;
};

/// \brief Decodes encodeActionsBatch: for every input meeting its precondition, returns the
///   same generation and actions equal field by field, in order.
/// \detail Hostile input is expected: n is checked against the bytes left (5 per entry) before
///   anything is allocated.
/// \throws std::runtime_error when the bytes are empty or end inside a field; a varint is
///   malformed (readVarint); map_generation exceeds 2^32 - 1; n exceeds k_max_actions_per_inputs
///   or the bytes left / 5; a kind byte is at/past k_action_kind_count; a tick count exceeds
///   INT64_MAX / k_physics_tick_ns; ds is 0 or the seq would exceed 2^64 - 1; a slot is at/past
///   k_inventory_slot_count; fields has a bit in 3..7; bit 0 decodes a first_projectile_id of 0;
///   a decoded action fails wireActionFieldsValid; yaw exceeds 65535; a thrust byte has code 3
///   or a bit in 6..7; bytes remain after the n-th entry.
[[nodiscard]] ActionsBatch decodeActionsBatch(std::span<std::byte const> bytes);

/// \brief `actions` cut into maximal runs of consecutive actions with equal tick, in order. An
///   empty list gives no runs; every run is non-empty; the runs' concatenation is `actions`. Pure.
[[nodiscard]] std::vector<std::span<AgentAction const>> tickRuns(
    std::span<AgentAction const> actions);
```

`src/unbound/net/messages.hpp` (changed):

```cpp
/// \brief One decoded k_inputs datagram.
struct InputsMessage {
    std::vector<PlayerControls> controls;
    /// The sender's map generation (the generation of the Welcome it holds).
    std::uint32_t map_generation = 0;
    /// The carried unacked actions, oldest first.
    std::vector<AgentAction> actions;
    bool operator==(InputsMessage const&) const = default;
};

/// \brief A k_inputs datagram: the type byte, `varint c`, c bytes of
///   encodeControlsBatch(controls) (the client's recent stamped controls, oldest first), then
///   encodeActionsBatch(carried, map_generation).
/// \pre `controls` meets encodeControlsBatch's precondition; `actions` meets
///   encodeActionsBatch's precondition except its size bound, and every run of equal tick holds
///   at most k_max_actions_per_message actions.
/// \detail `carried` is the longest prefix of whole tickRuns(actions) (sync/actions_batch) such
///   that the datagram stays within k_max_whole_payload_bytes and carries at most
///   k_max_actions_per_inputs actions, but always at least the first run when `actions` is not
///   empty. So a datagram that carries an action carries every earlier action of `actions`.
///   Defaults: no actions, generation 0.
std::vector<std::byte> encodeInputs(std::vector<PlayerControls> const& controls,
                                    std::span<AgentAction const> actions = {},
                                    std::uint32_t map_generation = 0);

/// \brief Decodes a whole k_inputs datagram.
/// \throws std::runtime_error on a type byte other than k_inputs, a malformed or overlong `c`,
///   c beyond the bytes left, whatever decodeControlsBatch rejects in the c bytes, or whatever
///   decodeActionsBatch rejects in the rest.
[[nodiscard]] InputsMessage decodeInputsMessage(std::vector<std::byte> const& datagram);

/// \brief The controls of a k_inputs datagram: decodeInputsMessage(datagram).controls (the
///   whole datagram is validated).
/// \throws as decodeInputsMessage.
std::vector<PlayerControls> decodeInputs(std::vector<std::byte> const& datagram);

/// \brief The Welcome: the type byte, `u64 agent_id`, `u32 map_generation`, `u32 stream_epoch`,
///   `varint action_seq_floor`, then the reduced world.
/// \detail <the existing layout sentences for agent_id, map_generation, stream_epoch and the
///   reduced world>. `action_seq_floor` is the lowest authored-action seq the host still takes
///   from the recipient (GameHost sends actionSeqFloor of the joiner's action watermark); a
///   client starts its next seq at no less than it. The Welcome is one datagram (at most k_max_whole_payload_bytes) for any world with
///   at most 5 flags, for every agent id, map generation, stream epoch and floor.
std::vector<std::byte> encodeWelcome(std::uint64_t agent_id, WorldState const& world,
                                     std::uint32_t map_generation = 0,
                                     std::uint32_t stream_epoch = 0,
                                     std::uint64_t action_seq_floor = 1);

/// \brief The action seq floor a Welcome names.
/// \throws std::runtime_error on a type other than k_welcome, a header cut short, or a malformed
///   floor varint.
[[nodiscard]] std::uint64_t decodeWelcomeActionSeqFloor(std::vector<std::byte> const& datagram);
```

`<the existing layout sentences ...>` stands for the `encodeWelcome` \detail as it reads before this part, kept word for word except that its one-datagram sentence is replaced by the one above. `decodeWelcomeWorld` reads the world after the floor; `decodeWelcomeAgentId`, `decodeWelcomeMapGeneration` and wire-transport-b's `decodeWelcomeStreamEpoch` keep their offsets. `decodeActions` keeps its contract; its field checks become `wireActionFieldsValid` (no behaviour change).

`src/unbound/server/action_intake.hpp` (new, target `//src/unbound/server:action_intake`):

```cpp
/// \brief The host's duplicate rule for one run of authored actions arriving on any path.
/// \detail Returns true, and raises `taken_seq` to the run's highest seq, when `run` is
///   non-empty and its lowest seq is above `taken_seq`; returns false and leaves `taken_seq`
///   unchanged otherwise (an empty run, or one whose lowest seq is at/below `taken_seq`: a copy
///   of a run already taken, or of one that can no longer be accepted). The seqs need not be
///   sorted. Pure apart from `taken_seq`.
[[nodiscard]] bool takeIfFresh(std::span<AgentAction const> run, std::uint64_t& taken_seq);

/// \brief The seq floor a Welcome names for a joiner whose action watermark is `taken_seq`:
///   `taken_seq + 1`, or 2^64 - 1 when `taken_seq` is 2^64 - 1 (no wrap). Pure.
[[nodiscard]] constexpr std::uint64_t actionSeqFloor(std::uint64_t taken_seq);
```

`GameHost` (`src/unbound/server/game_host.hpp`), the class Doxygen's poll() bullet (`:189-194`) and its snapshot and Welcome wording become:

```cpp
///   - k_inputs: with an agent id, decodeInputsMessage of the whole datagram (a throw drops it);
///     every control goes to queueControls; when the message's map_generation equals the
///     host's, the datagram adds one uplink slack sample (the sample takeJoinerInputTimings
///     reports) when it holds a control, and every tickRuns run of its actions that
///     takeIfFresh(run, the joiner's action watermark) accepts goes to queueActions with the
///     joiner's blind window for the run's tick.
///     k_actions: with an agent id, the whole decoded list is one run under the same rule. A run
///     takeIfFresh refuses is dropped without a verdict. The watermark starts at 0 when the host
///     admits a peer it does not hold and lives as long as that joiner: every later Hello of the
///     peer (whatever its nonce), respawn, removal of its agent and map change keeps it.
///   - Every Welcome to a joiner names actionSeqFloor(its action watermark).
///   - Every snapshot part of a joiner with an agent id carries that joiner's action watermark
///     as actions_received (k_every_action_received without an agent id), read after tick().
```

`GameHost::takeJoinerInputTimings`'s `slack` bullet becomes:

```cpp
///   - `slack`: one inputArrivalSlackTicks sample per k_inputs datagram that decoded to at least
///     one control while the joiner held an agent id and whose map generation equals the host's,
///     from the largest `controls.tick` in it and the world tick at its poll;
```

No other public declaration changes. `GameServer::highestActionSeq` stays (local play reads it, `local_session.cpp:640-642`).

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on main (1878 targets in `//...`): `//src/unbound/sync:controls_batch` 214, `//src/unbound/net:messages` 212 (142 of them tests), `//src/unbound/server:game_host` 64 (45 tests); `:actions_batch` and `:action_intake` are new leaves. `controls_batch.hpp` and `messages.hpp` are the widely included headers: their change is sequencing step 2 alone (`encodeInputs` gains defaulted parameters, `encodeWelcome` a defaulted last one, so no production caller changes). Size: 13 files (2 new leaves of 2 files each, `controls_batch.hpp/.cpp`, 3 BUILD files, `messages.hpp/.cpp`, `game_host.hpp/.cpp`), 3 modules (sync, net, server), about 100-110 coder turns. It stays one part because the codec without the host leaves an unused wire field, and the host without the codec has nothing to dedupe.

### Derived data

- Kernel identity hashes: unchanged (no `stepWorld`, `GameServer` or physics change).
- `k_snapshot_format_version` (86, `serialization.hpp:44`): unchanged (no `WorldState` layout change); the controls batch no longer carries it.
- Net message layout: `k_inputs` and the Welcome change. This breaks cross-build play: a build before this part misreads a new client's `k_inputs` (no version byte, `varint c` first) and a new Welcome (the world starts after the floor). No `k_game_versions` row is cut by this part: no playtest build is handed out until the wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md` (`docs/ORCHESTRATION.md` "Game version cut").
- Replay layout: unchanged (`k_inputs` is not recorded; the Welcome is not recorded).
- Relation test the floor touches: the crowded-Welcome relation of `messages_test.cc` (on `main` `WelcomeOfACrowdedWorldIsOneDatagramUpToSixFlags`, `:225-232`, `encodeWelcome(64, makeCrowdedWorld(flags), 1)` within `k_max_whole_payload_bytes` for 0, 2 and 6 flags; wire-transport-b turns it into `WelcomeOfACrowdedWorldIsOneDatagramUpToFiveFlags` over 0, 2 and 5 flags, its documented bound). Margins (Design "Wire layout", Welcome size): 6 B at 6 flags on `main` (1186 B of 1192), 2 B after wire-transport-b's epoch (1190 B); this part's floor adds 1-10 B, 10 B at 2^64 − 1, which puts the 6-flag case at 1200 B. In scope: the relation follows the documented 5-flag bound (wire-transport-b's `encodeWelcome` Doxygen) with floor 2^64 − 1 and epoch 2^32 − 1: 1100 B, 92 B margin, and 1156 B (36 B margin) with the recipient's five optional fields present (test contract, Welcome).
- `docs/status/network.md` lines 6 and 8 (the ack source, the controls batch): the orchestrator's, at merge.

## Acceptance criteria

1. `src/unbound/sync/actions_batch.hpp` declares `k_max_actions_per_inputs`, `wireActionFieldsValid`, `encodeActionsBatch`, `ActionsBatch`, `decodeActionsBatch` and `tickRuns` with the Doxygen above; `decodeActions` (`messages.cpp`) calls `wireActionFieldsValid` and has no field check of its own.
2. `controls_batch.hpp` states the layout above: no version byte, tick counts, `k_max_controls_entry_bytes` 30.
3. `encodeInputs`'s first parameter is unchanged and the two new ones are defaulted; `encodeWelcome` gains `action_seq_floor` last, defaulted to 1, and its Doxygen names the floor field and the 5-flag one-datagram bound for every floor; `decodeWelcomeActionSeqFloor` exists.
4. `src/unbound/server/action_intake.hpp` declares `takeIfFresh` and `actionSeqFloor`; `game_host.cpp` routes both `k_inputs` actions and `k_actions` lists through `takeIfFresh` before `queueActions`, and has no other path to `queueActions`.
5. `Joiner` has `action_seq_taken`; it is assigned only at joiner creation (its default) and by `takeIfFresh`. No branch of `onHello` and no line of `changeMap` touches it.
6. Every `encodeWelcome` call in `game_host.cpp` passes `actionSeqFloor(<the receiving joiner>.action_seq_taken)`.
7. `sendSnapshotTo` reads `actions_received` from the joiner's watermark; `game_host.cpp` no longer calls `highestActionSeq`.
8. A `k_inputs` whose map generation differs from the host's queues its controls, no action and no slack sample: the guard of the one `noteInputSlack` call in the `k_inputs` case compares `map_generation` with `m_map_generation`, `noteInputSlack` has no other caller, and the `slack` bullet of the `takeJoinerInputTimings` Doxygen reads as in the API sketch.
9. `kernel_identity_test` passes with the hashes unchanged; `unbound/common/game_version.hpp` is unchanged.
10. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`encodeControlsBatch` / `decodeControlsBatch` (the existing suite follows the new contract):
- Round trip for every case of today's suite whose ticks meet the new precondition; ticks 0, one tick, `INT64_MAX / k_physics_tick_ns` ticks; consecutive, equal, gapped and backward ticks (backward from the largest count to 0).
- Size: an entry equal to its predecessor except one tick later adds exactly 1 byte; a control at the range maxima after the opposite maxima (tick count 0 after the largest) fits `k_max_controls_entry_bytes`.
- Rejected: empty bytes; a decoded tick count of −1 and of `INT64_MAX / k_physics_tick_ns + 1` (each from a valid encoding mutated in the tick field); every rejection of today's suite except the version byte.
- Not tested: bytes for a tick that is not a whole tick (precondition).

`wireActionFieldsValid`: one valid action of every kind passes; each bound at its edge passes and one unit beyond fails (seq 1 / 0, slot 5 / 6, kind `k_action_kind_count - 1` / `k_action_kind_count` (constructed by cast), pitch ±16384 / ±16385, origin and aim components ±2^31 / ±(2^31 + 1), velocity ±2^31 / ±(2^31 + 1), thrust {-1,0,1} / ±2).

`encodeActionsBatch` / `decodeActionsBatch`:
- Round trip (decode of encode equals the input, generation included) for: no actions; one action of each kind; a fire with pid, basis and no thrust; a jump with thrust only; a slot switch with neither; several actions in one tick; runs over several ticks with gaps; seq gaps (ds > 1); a first seq near 2^63; pids that decrease between entries (wrapping delta); coordinates and velocities at ±2^31; aim target at −2^31 with origin at +2^31 (wrapping difference); yaw 0 and 65535; pitch ±16384; tick count 0 and `INT64_MAX / k_physics_tick_ns`; generation 0 and 2^32 − 1.
- Size: an entry with no pid, basis or thrust, in its predecessor's tick and one seq later, adds exactly 5 bytes.
- Rejected (throws), each from a valid encoding mutated in one place: empty bytes; cut short inside each field kind; n = 256; n larger than the bytes left / 5; kind byte 11; ds 0; seq wrap past 2^64 − 1; slot 6; fields bit 3 set; bit 0 with a pid that decodes to 0; thrust code 3; thrust bit 6 set; pitch 16385; an origin component 2^31 + 1; yaw 65536; generation 2^32; a tick count above `INT64_MAX / k_physics_tick_ns`; one trailing byte.
- Not tested: the byte size of a fire, the varint helper itself.

`encodeInputs` / `decodeInputsMessage` / `decodeInputs`:
- `decodeInputsMessage(encodeInputs(c, a, g))` gives `c`, `g` and the carried prefix; `decodeInputs` gives `c`; with `a` empty the actions are empty; defaults give generation 0.
- Truncation: with runs whose total exceeds the budget, the decoded actions are a prefix of whole runs, the datagram is at most `k_max_whole_payload_bytes` when more than one run is carried, and adding the next run would exceed the budget or 255 actions; a first run that alone exceeds the budget is still carried whole (datagram over the budget).
- Rejected: a wrong type byte; `c` beyond the bytes left; a controls batch the controls codec rejects; a valid controls batch followed by a malformed action part.

Welcome: `decodeWelcomeActionSeqFloor(encodeWelcome(id, world, g, e, f))` equals f for f in {1, 127, 128, 2^21, 2^64 − 1}; the default gives 1; agent id, generation, epoch and world decode as before for each f; a Welcome cut inside the floor throws. Relation (replaces the crowded-Welcome relation of `messages_test.cc`, which wire-transport-b leaves as `WelcomeOfACrowdedWorldIsOneDatagramUpToFiveFlags` over 0, 2 and 5 flags): `encodeWelcome(64, makeCrowdedWorld(flags), 2^32 − 1, 2^32 − 1, 2^64 − 1)` is at most `k_max_whole_payload_bytes` for flags in {0, 2, 5}, and also at 5 flags when the recipient (agent 64) additionally has `vitals.last_damage`, `slots.switched_at`, `melee.deployed_at`, `look.aim_target` (a point within ±`k_max_wire_coordinate_mm`) and `look.laser_mark` present. Not tested: any 6-flag world, the byte count itself.

`tickRuns`: empty → no runs; one action → one run; equal ticks → one run; ticks a, a, b, a → three runs (a,a), (b), (a); concatenation equals the input.

`takeIfFresh`: empty run → false, unchanged; lowest seq above → true, raised to the highest (also for unsorted seqs); lowest equal to the watermark → false; lowest below and highest above → false, unchanged; watermark 0 and seq 1 → true. `actionSeqFloor`: 0 → 1; 41 → 42; 2^64 − 2 → 2^64 − 1; 2^64 − 1 → 2^64 − 1.

`GameHost` (through `LoopbackLink`, as `game_host_test.cc` does; observable: rounds in the host world, verdicts on the joiner's reliable stream, `actions_received` in snapshot part headers via `decodeSnapshotPartHeader`, the floor via `decodeWelcomeActionSeqFloor` of received Welcomes, slack samples via `takeJoinerInputTimings`):
- The same fire run delivered three times in `k_inputs` and once as `k_actions`, in any order, spawns its rounds once, produces no verdict beyond what one copy produces, and the next snapshot's `actions_received` equals its seq.
- Reordered datagrams: one carrying runs A and B arrives before one carrying A alone: A and B each apply once.
- Head-of-line: a reliable payload from the joiner (a chat line), the bundle carrying it dropped by the link, followed by a fire in `k_inputs`: the fire applies at its own tick (no `k_applied_late` verdict), before the chat line's resend arrives.
- A `k_inputs` with another map generation: its controls apply, its actions do not, it adds no slack sample, and a later copy with the right generation applies the actions.
- A re-Hello of the same peer (past `k_hello_repeat_min_ticks`, with the same and, separately, with another nonce) after a jump was applied, then a copy of that jump within the late window: not applied again (the agent's velocity shows one jump), no verdict; the Welcome answering that Hello names the jump's seq + 1.
- Released joiner: a joiner applies actions up to seq n, sends `k_leave` naming its epoch, the same peer Hellos at once with a new nonce (its Welcome names floor 1), and a `k_inputs` copy of the old connection carrying seq n arrives before the new joiner's spawn: no round spawns and no verdict; after the spawn, an action with seq 1 applies.
- A run whose lowest seq is below the watermark (a raw `k_actions` sent after a later run): dropped, no verdict.
- A joiner without an agent id: its actions are not taken, `actions_received` is `k_every_action_received`, and its Welcome names floor 1.
- Smoke: a joiner predicting with `GameClient` holds the fire of its loadout's chaingun for 200 ticks (spin-up included; every chaingun row then fires at least 20 times: spin-up 0.25-0.75 s, cooldown 40-67 ms, `unbound/common/weapon/spinup.hpp:26-28`, `weapons.hpp:193-219`), each tick's `k_inputs` carrying every action not yet covered by a received snapshot's `actions_received` (as part b's client will), over a seeded `LoopbackLink` with 20 % loss both ways: every fire the client predicted spawns its rounds exactly once on the host (a `k_applied_late` verdict is allowed, at most one per seq); no `k_rejected` verdict of any reason.
- Not tested: the constant 255's value as such, the encoded size of a fire, internal `Joiner` fields.

## Playtest steps

None for part a: no client sends actions in `k_inputs`, reads the floor or shortens its batch until part b, and the `k_actions` path behaves as before. Part b folds its check into P-NET-56.

## Sequencing

1. `sync:actions_batch`: header, `.cpp`, BUILD target. Builds alone.
2. Shared headers, one commit: `controls_batch.hpp/.cpp` (no version byte, tick counts, entry bound 30); `messages.hpp/.cpp`: `InputsMessage`, the new `encodeInputs` parameters, `decodeInputsMessage`, `decodeInputs` through it, `decodeActions` through `wireActionFieldsValid`, the Welcome floor field with its defaulted parameter, its Doxygen (API sketch) and `decodeWelcomeActionSeqFloor`; net BUILD dep on `//src/unbound/sync:actions_batch`. Every production caller compiles unchanged. Existing tests that pin the old layout follow the new contract: in `controls_batch_test.cc` the version-byte tests (`FirstByteIsTheSnapshotFormatVersion`, `AnyOtherVersionByteIsRejected`, the `header()` helper) and the cases with ticks that are not whole non-negative ticks (`TicksAtTheI64ExtremesRoundTripNextToEachOther`, the two entry-bound cases, the random batch); any test that hand-builds `k_inputs` or Welcome bytes or decodes the world at a fixed offset (found by their failures). The coder lists them in the report.
3. `server:action_intake`: header, `.cpp`, BUILD target.
4. `GameHost`: `Joiner::action_seq_taken`; the `k_inputs` and `k_actions` cases through one private helper (`takeActionRuns(Joiner&, std::span<AgentAction const> run)` or similar) using `takeIfFresh` and `actionsBlindWindow`; the generation check on actions and in the guard of the one `noteInputSlack` call (`message.map_generation == m_map_generation && !message.controls.empty()`), with the `slack` bullet of the `takeJoinerInputTimings` Doxygen as in the API sketch; no reset of the watermark anywhere; `actions_received` from the watermark; `actionSeqFloor` in every Welcome; the Doxygen of Design. BUILD deps on `:action_intake` and `//src/unbound/sync:actions_batch`. If an existing `GameHost` test re-sends a seq and expects a second application, or rebuilds a `GameClient` for the same joiner with the default first seq, give it fresh seqs (pass the previous client's `nextActionSeq()`, as the session does). Grep found none: `game_host_test.cc:7557` builds one client per fixture, `:7581` and `:7716` send each seq once, and `net_session_test.cc` routes `k_actions` straight to `GameServer::queueActions` (`:69-72`), past the host.

Like every plan of the series it builds alone. Steps 2 and 4 share files with wire-transport, wire-snapshot and timing-visibility-a, hence after them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; the fire size is an estimate no rule depends on; the Welcome size is counted from fixed-width encoders (Design "Wire layout") and pinned by the relation of the test contract.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in with `bazel query` counts.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
