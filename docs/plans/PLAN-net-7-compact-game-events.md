# PLAN-net-7-compact-game-events: game events in varints, only the fields each kind carries

Status: ready (runs after `PLAN-net-6-varint.md` has merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04b; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "filter-based approach (server)": "server receives incremental updates (often) + state-snapshots (not so often)". No `guidance/deviation-*.md` touches it yet.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Seventh plan of the netcode series, the first part of "transport". It changes only how a `k_game_events` datagram is written and read; every producer and consumer keeps calling `encodeGameEvents` / `decodeGameEvents`.

## Goal

Every fire, explosion, despawn, attach and melee swing is sent reliably to every client, at 106 bytes each, most of them zeros. Written as varints with only the fields each kind uses, a typical event takes 12-24 bytes. In the planning probe the events were the largest share of a 32-player client's download after the snapshots (about 60 KB/s of 355, estimated by subtraction). This is the biggest cut left after net-2 (developer: 32 players now, nothing that blocks 64).

## Scope

- In:
  - A new `k_game_events` layout: the same 6-byte header, then per event `u8 kind`, the tick as a zigzag varint of its difference to the previous event's tick, the owner as a varint, then only the fields that kind carries, in varints (see "Format").
  - Fields a kind does not carry decode as zero (`k_none` for the weapon). That is what `toNetEvents` and `bounceNetEvents` already put there.
  - `k_game_event_wire_bytes` (106) becomes `k_max_game_event_wire_bytes` (92, the largest event the encoder can write), and `k_game_events_per_datagram` is computed from it (12 instead of 11).
  - `k_replay_format_version` 4 → 5: replay files store `k_game_events` datagrams.
- Out:
  - The host's batching by count (`game_host.cpp:1326-1335`) and the record feed's 255-event batches: unchanged. Packing batches by encoded size instead of by worst-case count is a follow-up.
  - New event kinds, merging a shotgun's pellets into one event, or any change to what is sent: unchanged.
  - Snapshots, fragments, the reliable stream: unchanged.

## Current state

- `src/unbound/net/game_events.hpp`:
  - `NetEventKind` (`:24`: fire 0, explosion 1, despawn 2, attach 3, bounce 4 (record-only), melee swing 5) and `NetGameEvent` (`:39`: kind, tick, owner, projectile_id, weapon, position, velocity, attached_agent, attach_offset);
  - `k_max_game_events_per_message = 255` (`:79`), `k_game_events_header_bytes = 6` (`:83`), `k_game_event_wire_bytes = 106` (`:85`), and `k_game_events_per_datagram = (k_max_whole_payload_bytes − k_reliable_envelope_header_bytes − k_game_events_header_bytes) / k_game_event_wire_bytes` (`:92`, = (1192 − 9 − 6) / 106 = 11);
  - `encodeGameEvents` (`:103`) writes every field of every event at a fixed width; `decodeGameEvents` (`:117`) checks the tag, truncation, kind, weapon and the coordinate and speed bounds (`k_max_wire_coordinate_mm` = `k_max_wire_speed_mm_s` = 2^31, `sync/serialization.hpp:50`, `:54`) and ignores bytes after the last event.
- What each kind fills (`game_events.cpp:17-79`, `:109-124`):
  - fire: tick, owner, projectile_id, weapon, position (muzzle), velocity;
  - explosion and despawn: tick, owner, projectile_id, weapon, position;
  - attach: tick, owner, projectile_id, attached_agent, attach_offset (weapon `k_none`, position and velocity zero);
  - melee swing: tick, owner, position (projectile_id 0, weapon `k_none`);
  - bounce (replay only): as fire.
  Every other field is zero.
- Projectile ids are `(owner << 32) | count` for rounds (`physics/world_step.cpp:297`); a thrown flag's id has bit 62 set (`flagProjectileId`, `physics/flag.hpp`), so ids cannot be assumed to start with the owner.
- Users, all through encode/decode: `server/game_host.cpp:1257` (record feed), `:1331` (live, batches of `k_game_events_per_datagram`); `app/session.cpp:3110-3111`, `app/sound_feed.cpp:367`, `app/session_feed.cpp:408`, `:489`; `tests/stress/stress_client.cpp:375-377`.
- Replay files record `k_game_events` datagrams in both roles (`replay/stream_memory.hpp:18-20`); `k_replay_format_version = 4` (`replay/replay_format.hpp:56`) rejects files of other builds.
- After net-6: `appendVarint`, `readVarint`, `appendZigzagVarint`, `readZigzagVarint` in `//src/unbound/sync:varint`.

## Design

### Format

Written into `encodeGameEvents`' Doxygen verbatim (see the API sketch); the tester may pin it.

- Header as today: `u8 type (k_game_events), u32 map_generation (little-endian), u8 count`.
- Per event, in order:
  1. `u8 kind`.
  2. `zigzag varint` of `tick_ns − previous_tick_ns`, the subtraction in two's-complement wrapping arithmetic; `previous_tick_ns` is the previous event's tick in this datagram, 0 for the first. The decoder adds it back the same way, so every tick round-trips.
  3. `varint owner`.
  4. Then by kind:
     - fire, bounce: `varint (projectile_id XOR (owner << 32))`, `u8 weapon`, position (3 zigzag varints, mm), velocity (3 zigzag varints, mm/s);
     - explosion, despawn: `varint (projectile_id XOR (owner << 32))`, `u8 weapon`, position;
     - attach: `varint (projectile_id XOR (owner << 32))`, `varint attached_agent`, attach_offset (3 zigzag varints, mm);
     - melee swing: position.
- The XOR makes a round's id one or two bytes (its count) and is exact for any id, a flag's included. The shift drops owner bits above 32 on both sides alike.
- Fields a kind does not carry decode as zero, or as `k_none` for the weapon.
- Decode checks (each throws `std::runtime_error`): a wrong type tag; a header cut short; any read past the end; a malformed varint (`readVarint`'s checks); a kind past `k_melee_swing`; a weapon byte at or past `k_count`; a position or attach_offset component beyond `k_max_wire_coordinate_mm`; a velocity component beyond `k_max_wire_speed_mm_s`. Bytes after the last event are ignored, as today.

### Numbers

- `k_max_game_event_wire_bytes = 92`: a fire or bounce whose varints all take 10 bytes, 1 + 10 + 10 + 10 + 1 + 3 × 10 + 3 × 10. The other kinds are smaller (attach 71, explosion and despawn 62, melee swing 51).
- `k_game_events_per_datagram` = (1192 − 9 − 6) / 92 = 12 (integer division), with the same formula as today. A batch of 12 worst-case events fits one whole datagram (6 + 12 × 92 + 9 = 1119 ≤ 1192), and 13 do not (1211).
- Typical sizes (a contract of the format, so the tester may pin them): with every coordinate and velocity component in (−2^20, 2^20), owner and attached agent below 128, the id's count below 2^14, and the same tick as the previous event:
  - fire and bounce at most 1 + 1 + 1 + 2 + 1 + 3 × 3 + 3 × 3 = 24 bytes;
  - explosion and despawn at most 15;
  - attach at most 1 + 1 + 1 + 2 + 1 + 3 × 3 = 15;
  - melee swing at most 12.
  A tick 10 ms after the previous event adds 3 bytes (zigzag of 10^7 takes 4 bytes instead of 1).

### Modules and files

- `src/unbound/net/game_events.hpp/.cpp`, `net/BUILD.bazel` (`:game_events` gains `//src/unbound/sync:varint`; edge `net -> sync` is allowed).
- `src/unbound/replay/replay_format.hpp`: `k_replay_format_version = 5`.
- Existing tests that pin the old fixed layout (`net/game_events_test.cc`: `k_event_bytes = 106`, the byte offsets at `:29-33`, the size check in `OneAndAFullBatchOfEachKindRoundTripEveryField`, the corruption tests that patch fixed offsets) follow the new contract; the coder updates them. Tests that compare round trips with non-zero values in fields a kind does not carry (`eventOf` fills every field for every kind) change to the documented zeros.

### Public API sketch

`src/unbound/net/game_events.hpp` (changed declarations and Doxygen):

```cpp
/// \brief The most bytes one event takes in a k_game_events datagram: a fire or bounce whose
///   varints all take their 10 bytes (see encodeGameEvents). Other kinds take less.
inline constexpr std::size_t k_max_game_event_wire_bytes = 92;

/// \brief The most events one live k_game_events batch carries: as many worst-case events as fit,
///   inside a reliable envelope, one unfragmented datagram.
/// \detail encodeReliable(seq, encodeGameEvents(events)) with this many events of any content is
///   at most k_max_whole_payload_bytes; with one more event of k_max_game_event_wire_bytes it is
///   not. GameHost sends each joiner's pending events in event order, in batches of at most this
///   many; the record feed keeps batches of up to k_max_game_events_per_message.
inline constexpr std::size_t k_game_events_per_datagram =
    (k_max_whole_payload_bytes - k_reliable_envelope_header_bytes - k_game_events_header_bytes) /
    k_max_game_event_wire_bytes;

/// \brief A complete k_game_events datagram: the type byte, `u32 map_generation` (little-endian),
///   `u8 count`, then per event: `u8 kind`; the zigzag varint of (tick_ns - the previous event's
///   tick_ns, 0 before the first), subtracted in wrapping arithmetic; `varint owner`; then by kind
///   -- fire and bounce: `varint (projectile_id XOR (owner << 32))`, `u8 weapon`, position as 3
///   zigzag varints (mm), velocity as 3 zigzag varints (mm/s); explosion and despawn: the id
///   varint, `u8 weapon`, position; attach: the id varint, `varint attached_agent`, attach_offset
///   as 3 zigzag varints (mm); melee swing: position. Varints are unsigned LEB128
///   (sync/varint.hpp). Fields a kind does not carry are not written. Values are written verbatim
///   (never clamped). At most k_max_game_event_wire_bytes per event.
/// \pre `events.size() <= k_max_game_events_per_message`.
/// \detail decodeGameEvents(encodeGameEvents(e)) == e for every event whose fields its kind does
///   not carry are zero (weapon k_none), which is what toNetEvents and bounceNetEvents produce.
[[nodiscard]] std::vector<std::byte> encodeGameEvents(std::vector<NetGameEvent> const& events,
                                                      std::uint32_t map_generation = 0);

/// \brief Decodes k_game_events; the fields an event's kind does not carry are zero (weapon
///   k_none).
/// \throws std::runtime_error on a wrong type tag, a header cut short, a read past the end, a
///   malformed varint (more than 10 bytes, or above UINT64_MAX), a kind byte past k_melee_swing,
///   a weapon byte at/past `toUnderlying(weapon::WeaponType::k_count)`, a position or
///   attach_offset component whose magnitude exceeds k_max_wire_coordinate_mm, or a velocity
///   component whose magnitude exceeds k_max_wire_speed_mm_s. Bytes after the last event are
///   ignored.
[[nodiscard]] std::vector<NetGameEvent> decodeGameEvents(std::vector<std::byte> const& datagram);
```

`NetEventKind`'s and `NetGameEvent`'s Doxygen: "Every field is encoded for every kind" becomes "only the fields a kind carries are encoded (encodeGameEvents); the others decode as zero".

### Blast radius

| Header | Target | Dependents (of 1121) |
|---|---|---|
| `net/game_events.hpp` (one constant renamed, one formula, Doxygen) | `//src/unbound/net:game_events` | 57 |
| `replay/replay_format.hpp` (one constant) | `//src/unbound/replay:format` | 121 |

- Size: 4 files (`game_events.hpp/.cpp`, `net/BUILD.bazel`, `replay_format.hpp`) plus the existing tests that follow the format (`game_events_test.cc`, and any test elsewhere that names `k_game_event_wire_bytes`: none outside `net` today). Two modules (net, replay). About 40-60 coder turns.
- The replay constant is its own last step (121 dependents).

### Derived data

- Replay format 4 → 5: every recording made before this plan is refused, as for any replay format bump. STATUS "Current versions": orchestrator.
- Snapshot version, kernel hash: unchanged.
- Wire: `k_game_events` layout changes; there is no protocol version, so a build before this plan and one after cannot play together.

## Acceptance criteria

- `decodeGameEvents(encodeGameEvents(e, g))` equals `e` field for field, and the map generation is `g`, for batches of each kind (1 event and 255 events) whose non-carried fields are zero, and for a mixed batch; ticks increasing, decreasing, equal and at INT64_MIN/INT64_MAX round-trip.
- Every event of `toNetEvents(events)` and `bounceNetEvents(bounces)`, for events from a stepped world with fires, attaches, explosions, despawns, melee swings and bounces, round-trips exactly.
- The typical-size bounds of "Numbers" hold for each kind, and worst-case events take exactly `k_max_game_event_wire_bytes` (fire, bounce).
- `k_game_events_per_datagram` worst-case events fit one whole datagram inside a reliable envelope and one more does not.
- Every malformed class of "Decode checks" throws `std::runtime_error`.
- `k_replay_format_version` is 5.
- Stress probe: `bazel-bin/tests/stress/stress_harness --clients 32 --duration 15 --map maps/drop.fpsmap`, before this plan and after, same machine; both summary lines in the commit message of the last step. No bound (the event share is estimated, not measured).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

`encodeGameEvents` / `decodeGameEvents`:
- Round trip per kind (fire, explosion, despawn, attach, bounce, melee swing) with the fields that kind carries set to: small values; values at the coordinate and speed bounds (±2^31); owner 0, 127, 128, UINT64_MAX; projectile ids `(owner << 32) | n` for n = 0, 127, 128, 2^32 − 1, a flag id (bit 62 set), and 0. Batches of 1 and 255.
- Non-carried fields: an event built with non-zero values there decodes with them zero (documented, not an error).
- Ticks: a batch whose ticks go up by 10 ms, stay equal, go down, and include INT64_MIN and INT64_MAX: all round-trip.
- Sizes: header 6 bytes; each kind's size at the typical bounds of "Numbers"; worst case 92 for fire and bounce; the 12 / 13 datagram relation.
- Map generation: 0 and UINT32_MAX round-trip; `decodeGameEventsMapGeneration` unchanged.
- Malformed (each throws): wrong tag; truncation at every byte offset of a small mixed batch; an 11-byte varint in the owner field; kind 6; weapon `k_count`; a position component 2^31 + 1 and a velocity component −(2^31 + 1); an attach_offset component beyond the bound.
- Trailing bytes after the last event: ignored.

Smoke: a stepped world with two agents firing a disc launcher and a shotgun, throwing a sticky grenade onto the other agent and swinging melee: `toNetEvents` of every tick, encoded in `k_game_events_per_datagram` batches and decoded, give the same events, and the total encoded bytes are at most a third of `106 × event count + 6 × batch count` (the largest smoke event is a fire whose tick differs from the previous event's: 24 + 4 = 28 bytes when the gap is under 2^34 ns, below 106 / 3).

Do not test: the stress numbers, performance, the varint helpers (net-6).

## Playtest steps

None of its own: P-NET-24 (delta snapshots on a real link) covers it; the orchestrator adds "sounds of remote shots and explosions arrive as before" to it.

## Sequencing

1. Before any edit, run the stress probe and keep its summary line.
2. `game_events.hpp/.cpp` and the `:game_events` dep on `//src/unbound/sync:varint`; update the tests that follow the format. Rebuilds the 57 dependents once.
3. `replay_format.hpp`: version 5 (rebuilds 121 dependents once). Run the stress probe again and quote both lines in this step's commit message.

Runs beside any plan that edits neither `net/game_events.*` nor `replay/replay_format.hpp`; it may run beside net-3, net-4 and net-5.

## Out of scope / follow-ups

- Host batching by encoded size instead of worst-case count: today about 3 datagrams of 300 bytes per cadence where one of 700 would do; about 50 bytes of headers saved per datagram. Small.
- The rest of transport: snapshots that fit independent datagrams (26-10-26-03), projectiles out of snapshots, raw snapshot sizes. To plan after a stress probe on `main` with net-2 to net-7 merged shows what is left.
- Remote extrapolation with carried controls (`carry-remote-presentation.md`). To plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (92 = 1 + 10 + 10 + 10 + 1 + 30 + 30; 12 = 1177 / 92; 1119 and 1211 for 12 and 13 events; typical sizes from 3-byte varints below 2^21 zigzag.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry; the event share is an estimate, the per-event sizes are exact.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
