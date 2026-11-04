# PLAN-net-8-compact-input-batches: input batches as per-control deltas

Status: ready
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (the netcode review's wire budget; see PLAN-runway.md "Netcode review")
Concept sources: guidance/unbound - netcode.csv doctrine row (frequent small updates); no row names the input encoding.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every client sends its last 8 stamped controls 100 times a second, each written whole at 48 bytes. That is about 40 KB/s upload per client at any player count, about as much as the server sends it after net-1 to net-7. The batch becomes one full control followed by per-field differences to the previous control: identical bytes for loss recovery, a quarter of the size or less, and nothing a server cannot rebuild. Each datagram stays self-contained, so loss recovery is unchanged.

## Scope

- In: a new `sync` leaf `controls_batch` (encode and decode of a controls batch as per-control deltas); `encodeInputs`/`decodeInputs` (`net/messages`) write and read it; the Doxygen of `serializePlayerControls` names its remaining user (the replay's `k_own_controls`).
- Out: the redundancy count (8 stays); acking controls so fewer are resent; `serializePlayerControls` and `serializeWorldInput` bytes (replays keep them); snapshots; game events; any sim change.

## Current state

- `PlayerControls` (`unbound/state/controls.hpp:45-64`): `tick` (TickPoint), ten bools (`move_left`, `move_right`, `move_forward`, `move_back`, `jet_held`, `ski_held`, `attach_held`, `laser_held`, `fire_held`, `melee_held`), `thrust_z` (i8), `view_yaw` (u16), `view_pitch` (i16), `aim_target` (optional point, mm). No `operator==`.
- `serializePlayerControls` (`src/unbound/sync/serialization.cpp:1483-1490`): u32 magic `k_player_controls_magic`, u8 `k_snapshot_format_version`, u32 count, then per control `putControls` (`:442-458`): tick i64, the ten bools and thrust_z as eleven bytes, yaw u16, pitch i16, aim presence u8 and, when present, three i64. That is 48 bytes per control with an aim target, 24 without. `deserializePlayerControls` (`:1492-1503`, `getCheckedControls` `:481-502`) rejects a bad magic or version, count above remaining/8, truncation, thrust_z outside {-1, 0, 1}, pitch outside ±`k_pitch_quarter_turn_units` (16384, `unbound/common/angle.hpp:17`), an aim presence byte above 1, an aim component beyond ±`k_max_wire_coordinate_mm` (2^31, `serialization.hpp:51`; `checkedLen` `serialization.cpp:195-201`).
- `encodeInputs`/`decodeInputs` (`src/unbound/net/messages.cpp:58-60`, `:145-148`) are the type byte plus `serializePlayerControls`. Producers: `app/session.cpp:3414` (joined client, the deque of the last `k_input_redundancy = 8` controls, `:2720`), `session.cpp:1831` (listen loopback, one control), `tests/stress/stress_client.cpp:17`/`:174` (8), tests. Consumers: `GameHost` `server/game_host.cpp:863-871` (each control to `GameServer::queueControls`, duplicates collapse there), `session.cpp:1845`.
- Replays: `k_own_controls` records `serializePlayerControls` (`replay/recorder.cpp:117`, `replay/replay_format.hpp:33`); `k_inputs` datagrams are never recorded (`replay/stream_memory.cpp:22-34` lists the recorded message types). So the change touches neither replay format 5 nor snapshot format 75.
- Probe (planning session, `main` at `66884b7`, `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --clients 32 --duration 15`): server in 19,307.6 KB, out 21,222.6 KB in 15 s, so about 40 KB/s in and 44 KB/s out per client. 16 clients: in 9,715 KB, out 5,426 KB, so in per client does not depend on the player count. A stress input datagram is 1 + 9 + 8·48 = 394 bytes plus the 8-byte transport token, about 40 KB/s at 100 Hz.
- `sync -> kinematics` is an allowed edge (`scripts/dependency_rules.txt:551`), `net -> kinematics` is not, so the codec lives in `sync` (it needs `k_physics_tick_ns`, `unbound/kinematics/tuning.hpp:23`).

## Design

### Format

`encodeControlsBatch(c)` writes:

```
batch   := u8 version  varint n  entry*n          version = k_snapshot_format_version
entry   := u8 flags  [tick]  [levels]  [view]  [aim]
tick    := zigzag varint d_tick          present when flags & 0x01
levels  := varint L                      present when flags & 0x02
view    := zigzag varint d_yaw  zigzag varint d_pitch      present when flags & 0x04
aim     := zigzag varint d_x  d_y  d_z   present when flags & 0x08
```

Each entry is written against its predecessor `p`; the first entry's predecessor is `PlayerControls{}` (tick 0, every level false, thrust 0, yaw 0, pitch 0, no aim). Varints are `sync/varint` (LEB128, zigzag).

- Tick: `d_tick = tick - p.tick` in wrapping 64-bit arithmetic (as `uint64` subtraction, reinterpreted as `int64`). Bit 0x01 clear means `tick = p.tick + k_physics_tick_ns`. The encoder clears it exactly when `d_tick == k_physics_tick_ns`.
- Levels: `L` bits 0-9 are the ten bools in the order listed in Current state. Bits 10-11 are thrust_z: 0 for 0, 1 for +1, 2 for -1. Bit 12 is set when `aim_target` is present. Bit 0x02 clear means the levels equal `p`'s. The encoder clears it exactly when they do.
- View: `d_yaw` is the u16 difference `yaw - p.yaw` taken modulo 2^16 and read as i16 (in [-32768, 32767]). `d_pitch = pitch - p.pitch` (exact, in i32). Bit 0x04 clear means both equal `p`'s. The encoder clears it exactly when both are equal.
- Aim: base `b = p.aim_target`, or (0, 0, 0) when `p` has none. `d_axis = aim.axis - b.axis` in mm, in wrapping 64-bit arithmetic. Bit 0x08 is allowed only when the aim is present. When the aim is present and the bit is clear, the aim equals `b`. The encoder sets it exactly when the aim is present and differs from `b`.
- Bits 0x10-0x80 are reserved and always 0.

The decoder reads the version, n, then n entries. It rebuilds each control from its predecessor by the rules above and rejects:
- a version other than `k_snapshot_format_version`;
- n above the remaining byte count (every entry is at least one byte);
- a reserved flag bit;
- `L` with a bit above 12 set, or thrust code 3;
- bit 0x08 with the aim absent;
- a `d_yaw` outside [-32768, 32767];
- a pitch `p.pitch + d_pitch` (exact) outside ±`k_pitch_quarter_turn_units`;
- an aim component outside ±`k_max_wire_coordinate_mm`;
- truncation or a bad varint (`readVarint`);
- bytes left after the n-th entry.

It accepts non-canonical entries, for example a field bit set with a zero difference.

Sizes, from the format (for valid controls: pitch in range, aim components within ±2^31):
- An entry is at most 1 + 10 + 2 + 3 + 3 + 3·5 = 34 bytes = `k_max_controls_entry_bytes`. The tick varint is at most 10 bytes. `L` < 2^13 takes 2 bytes. Zigzag of an i16 or of a pitch difference up to 32768 takes 3 bytes. Zigzag of an aim difference up to 2^32 is below 2^33 and takes 5 bytes.
- An entry whose control equals its predecessor except a tick one `k_physics_tick_ns` later is exactly 1 byte.
- The old entry was 24 bytes without an aim and 48 with one; the new maxima are 19 and 34. The old header was 9 bytes after the type byte; the new one is 1 + varint(n). So every valid batch encodes strictly shorter than before.
- Typical real client (an engineering estimate, not a contract): first entry about 30 bytes (a tick near 10^12 ns takes 6 varint bytes, aim components 4-5 each), later ones 6-12 (mouse motion and a moving aim point). A batch of 8 is then about 95 bytes against 394, about 10 KB/s per client with the transport token. A stress bot has a fixed aim at the origin and constant levels for long stretches, so its batch is about 25 bytes.

### Placement

- New `src/unbound/sync/controls_batch.hpp`/`.cpp`, target `//src/unbound/sync:controls_batch`. Deps: `:varint`, `:serialization` (for `k_max_wire_coordinate_mm`), `//unbound/state:controls`, `//unbound/common:angle`, `//unbound/common:units`, `//unbound/kinematics:tuning`. Every edge is allowed (`sync -> state`, `sync -> kinematics`, `* -> common`, within `sync`).
- `net/messages.cpp`: `encodeInputs` = type byte + `encodeControlsBatch`; `decodeInputs` = `requireType` + `decodeControlsBatch(payload)`. `//src/unbound/net:messages` gains `//src/unbound/sync:controls_batch`. Call sites unchanged.
- `serializePlayerControls`/`deserializePlayerControls`: bytes and checks unchanged; only their Doxygen changes ("for the replay's `k_own_controls` record" instead of "for k_inputs").
- No version bump: an old peer's batch starts with the magic's low byte 0x46 (not 75), so the new decoder rejects it, and the old decoder rejects a new batch by its magic. No replay, snapshot or kernel change.

### Public API sketch

```cpp
// src/unbound/sync/controls_batch.hpp

/// \brief The most bytes one batch entry takes for a control whose view_pitch lies within
///   ±k_pitch_quarter_turn_units and whose aim components lie within ±k_max_wire_coordinate_mm.
inline constexpr std::size_t k_max_controls_entry_bytes = 34;

/// \brief Encodes stamped controls (oldest first, any order and any ticks) as a batch of per-control
///   deltas, each against the control before it.
/// \detail Layout: `u8 k_snapshot_format_version`, unsigned varint n = controls.size(), then n
///   entries (varints are sync/varint LEB128; "zigzag" is zigzag then LEB128). Entry i is written
///   against its predecessor p (controls[i-1]; PlayerControls{} for i = 0: tick 0, every level
///   false, thrust_z 0, yaw 0, pitch 0, no aim target):
///   `u8 flags`, then in this order and only when its flag bit is set:
///   0x01 tick: zigzag d = tick - p.tick in wrapping 64-bit arithmetic (decode adds it back the
///        same way); when clear, tick is p.tick + k_physics_tick_ns, also wrapping. Set exactly
///        when d != k_physics_tick_ns.
///   0x02 levels: varint L, bits 0..9 = move_left, move_right, move_forward, move_back, jet_held,
///        ski_held, attach_held, laser_held, fire_held, melee_held; bits 10..11 = thrust_z
///        (0 for 0, 1 for +1, 2 for -1); bit 12 = aim_target present. When clear, as p's. Set
///        exactly when they differ from p's.
///   0x04 view: zigzag of (view_yaw - p.view_yaw) mod 2^16 read as i16, then zigzag of
///        view_pitch - p.view_pitch. When clear, both as p's. Set exactly when either differs.
///   0x08 aim: with base b = p.aim_target or (0,0,0) when p has none, zigzag of x - b.x, y - b.y,
///        z - b.z in mm (wrapping 64-bit arithmetic). Only with the aim present; when clear and the
///        aim is present, the aim is b. Set exactly when the aim is present and differs from b.
///   Bits 0x10..0x80 are 0.
///   So an entry whose control equals its predecessor except a tick k_physics_tick_ns later is
///   exactly 1 byte, an entry is at most k_max_controls_entry_bytes for a control within the
///   ranges that constant names, and the whole batch is
///   1 + (varint length of n) + the sum of its entries' lengths. Deterministic.
/// \pre thrust_z of every control lies in {-1, 0, 1} (otherwise the bytes are unspecified, but
///   memory-safe). A view_pitch outside ±k_pitch_quarter_turn_units or an aim component outside
///   ±k_max_wire_coordinate_mm is no precondition violation: it encodes into bytes
///   decodeControlsBatch rejects.
[[nodiscard]] std::vector<std::byte> encodeControlsBatch(std::span<PlayerControls const> controls);

/// \brief Decodes encodeControlsBatch: for every batch of controls whose thrust_z lies in
///   {-1, 0, 1}, view_pitch within ±k_pitch_quarter_turn_units and aim components within
///   ±k_max_wire_coordinate_mm, returns controls equal to the input field by field (any i64 tick,
///   any yaw, aim present or absent), in order.
/// \detail Hostile input is expected; n is checked against the remaining bytes before anything
///   is allocated. Accepts non-canonical entries (a flag bit set with a zero difference) and
///   rebuilds them by the same rules.
/// \throws std::runtime_error when `bytes` is empty; its first byte is not
///   k_snapshot_format_version; n exceeds the bytes left after it; an entry has a flag bit in
///   0x10..0x80; L has a bit above bit 12, or thrust code 3; flag 0x08 is set while the entry's aim
///   is absent; the yaw difference lies outside [-32768, 32767]; the pitch p.view_pitch + d
///   (exact) lies outside ±k_pitch_quarter_turn_units; an aim component lies outside
///   ±k_max_wire_coordinate_mm; a varint runs past the end or is malformed (readVarint); bytes
///   remain after the n-th entry.
[[nodiscard]] std::vector<PlayerControls> decodeControlsBatch(std::span<std::byte const> bytes);
```

```cpp
// src/unbound/net/messages.hpp (changed Doxygen, same signatures)

/// \brief A k_inputs datagram: the type byte, then encodeControlsBatch(controls), the redundant
///   batch of the client's recent stamped controls (oldest first).
std::vector<std::byte> encodeInputs(std::vector<PlayerControls> const& controls);

/// \brief Decodes k_inputs: decodeControlsBatch of the bytes after the type byte.
/// \throws std::runtime_error on a type byte other than k_inputs or whatever decodeControlsBatch
///   rejects.
std::vector<PlayerControls> decodeInputs(std::vector<std::byte> const& datagram);
```

```cpp
// src/unbound/sync/serialization.hpp (changed Doxygen only)

/// \brief Encodes a controls batch (oldest first) for the replay's k_own_controls record
///   (replay/replay_format.hpp): magic, version, `u32 count`, then each PlayerControls ... (rest of
///   the layout sentence as today).
std::vector<std::byte> serializePlayerControls(std::vector<PlayerControls> const& controls);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `sync/controls_batch.hpp` (new) | `//src/unbound/sync:controls_batch` | 0 today; `messages` and its 105 after step 2 |
| `net/messages.hpp` (Doxygen only) | `//src/unbound/net:messages` | 105 |
| `sync/serialization.hpp` (Doxygen only) | `//src/unbound/sync:serialization` | 121 |

1133 targets in the tree. Both shared headers change only in comments, in one step. Files: 7 (`controls_batch.hpp`, `controls_batch.cpp`, `sync/BUILD.bazel`, `messages.hpp`, `messages.cpp`, `net/BUILD.bazel`, `serialization.hpp`), two modules (`sync`, `net`), about 50 coder turns.

### Derived data

None. No snapshot version (75 stays), no replay format (5 stays: `k_inputs` is not recorded, `k_own_controls` bytes are unchanged), no kernel hash, no map. STATUS "Netcode and prediction" gains one sentence on input batches, and MAP's sync entry lists `controls_batch.hpp` (orchestrator, on landing).

## Acceptance criteria

1. `encodeInputs(c)` is the type byte `k_inputs` followed by `encodeControlsBatch(c)`; `decodeInputs` decodes through `decodeControlsBatch` (`messages.cpp`).
2. For every batch within the documented ranges (thrust_z in {-1, 0, 1}, pitch in range, aim components within ±2^31), decode(encode(c)) equals c field by field, including ticks 0, negative, INT64_MIN and INT64_MAX, yaw 65535 next to 0, and aim appearing, vanishing and jumping from one range end to the other.
3. A control equal to its predecessor except a tick `k_physics_tick_ns` later adds exactly 1 byte (while n stays below 128).
4. Every entry of a batch within those ranges is at most `k_max_controls_entry_bytes` (34) bytes, so a k_inputs datagram of 8 such controls is at most 1 + 1 + 1 + 272 = 275 bytes (it was 394 with an aim target, 202 without).
5. `serializePlayerControls` bytes are unchanged (existing `serialization_test` and replay tests pass unedited); `k_snapshot_format_version` is 75 and `k_replay_format_version` is 5.
6. Stress probe, run before and after on the same machine: `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --clients 32 --duration 15`. The after run's "Server bandwidth: in" is at most a third of the before run's (planning probe: 19,307.6 KB). Both lines are in the step-3 commit message.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`encodeControlsBatch` / `decodeControlsBatch` (`sync/controls_batch.hpp`):
- Round trip (relation, every field compared):
  - empty batch;
  - one `PlayerControls{}`;
  - one control with every level set, each thrust_z of {-1, 0, 1}, yaw 0 and 65535, pitch -16384, 0 and +16384;
  - aim absent;
  - aim present at (0,0,0), and with each component at -2^31 and +2^31.
- Sequences:
  - consecutive ticks;
  - a gap, an equal tick, a backward tick;
  - ticks 0, -1, INT64_MIN, INT64_MAX next to each other (wrapping differences);
  - yaw 65535 then 0 then 65535;
  - pitch -16384 then +16384;
  - aim absent then present then absent;
  - aim from -2^31 to +2^31 on one axis;
  - each level toggling alone.
- Sizes (relations, never typical values):
  - the first byte is `k_snapshot_format_version`;
  - appending a copy of the last control with tick + `k_physics_tick_ns` grows the batch by exactly 1 byte (n below 128);
  - a batch of one control at the range maxima (tick needing 10 varint bytes, every level and thrust -1, yaw and pitch differences at their extremes, aim components at ±2^31) is at most 1 + 1 + `k_max_controls_entry_bytes`;
  - for random valid batches, size ≤ 1 + varint length of n + 34·n.
- Rejected (`std::runtime_error`), each from a valid batch with one change:
  - empty bytes;
  - version 74 and 76;
  - n one above the remaining byte count: version, varint 5, four zero bytes. The accepted twin is version, varint 4, four zero bytes, which decodes to four controls with ticks 1, 2, 3, 4 times `k_physics_tick_ns` and every other field default;
  - each reserved flag bit 0x10, 0x20, 0x40, 0x80;
  - L with bit 13 set;
  - thrust code 3;
  - flag 0x08 with bit 12 of L clear;
  - d_yaw 32768 and -32769 (32767 and -32768 accepted);
  - pitch 16385 and -16385 after the delta (16384 and -16384 accepted);
  - an aim component of 2^31 + 1 and -(2^31 + 1) (±2^31 accepted);
  - the batch cut one byte short;
  - one trailing byte;
  - an 11-byte varint.
- Non-canonical accepted: an entry with flag 0x04 and two zero differences decodes to the predecessor's view.
- Undefined, not tested: thrust_z outside {-1, 0, 1} on encode.

`encodeInputs` / `decodeInputs`:
- The type byte is `k_inputs`, and the bytes after it equal `encodeControlsBatch` of the same controls.
- A wrong type byte throws, as does any payload `decodeControlsBatch` rejects.

Smoke (`net`, through the entry points the app uses):
- `GameHost` with one joined client over `LoopbackLink`, 300 ticks. The client stamps its controls at least 3 ticks ahead of the host's tick, so a control's second copy arrives in time.
- The client predicts with a `GameClient` and sends, each tick, `encodeInputs` of its last 8 stamped controls. View yaw and pitch change every tick, the aim point moves, fire is held for a stretch, jet is toggled.
- Every 5th input datagram is dropped before the host sees it.
- Assert: for every tick the host applied, the joined agent's controls in `lastAppliedInput()` equal the controls the client stamped for that tick. The redundancy fills every dropped datagram.

Must not be tested: the typical sizes in Design (about 30 and 6-12 bytes), the probe numbers, internal helper names.

## Playtest steps

- P-NET-27 Compact input batches on a real link:
  - Setup: machine A runs `./play --host` on `drop` with `bots = 4`; machine B joins over the LAN, then over the Internet with the port forwarded.
  - On B, play 3 minutes as each suit: ski, jet up and down, strafe while turning the mouse fast, fire every weapon (a disc click and a held chaingun), grapple, throw.
  - Correct: B's movement, aim and shots feel as before. A sees B turn and fire where B aimed. No rubber-banding.
  - Wrong:
    - B snaps back after a turn or a jet (controls lost or misread);
    - B's shots on A leave from a wrong direction;
    - single clicks are lost (the redundancy no longer fills gaps).

## Sequencing

1. `sync/controls_batch.hpp`/`.cpp` and the `//src/unbound/sync:controls_batch` target with its deps. Nothing uses it yet; the tree builds.
2. `net/messages.cpp` encodes and decodes k_inputs through it; `//src/unbound/net:messages` gains the dep. The Doxygen of `encodeInputs`/`decodeInputs` (`messages.hpp`) and of `serializePlayerControls`/`deserializePlayerControls` (`serialization.hpp`) changes in the same commit. Rebuilds about 120 targets.
3. Stress probe before (on the parent commit) and after. Both "Server bandwidth" lines go into this step's commit message (an empty commit is acceptable when step 2 already holds the change).

Runs beside any plan that does not touch `net/messages.*`, `sync/serialization.hpp` or `sync/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; the size gain rests on the format (exact relations) and a before/after probe.
- [x] P-NET-27 is the next free ID; no issue named; no "with tests" in coder steps.
- [x] No new dependency edge violates the rules (`sync -> kinematics`, `sync -> state`, `net -> sync`).
- [x] Blast radius filled in; shared headers change only in Doxygen, in one step.
- [x] Simulation invariants untouched (no sim change).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
