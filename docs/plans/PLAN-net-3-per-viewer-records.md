# PLAN-net-3-per-viewer-records: an owner form and a public form for agent records

Status: ready (runs after `PLAN-net-2-delta-every-snapshot.md` has merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md (netcode review, planning session 11-04; decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "(user)": "local filter gets updated continuously with local input and as often as possible by server data". No `guidance/deviation-*.md` touches it yet (a draft for the developer is in the runway).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third plan of the netcode series. It adds the per-viewer record forms in `sync` and teaches the client's decode path (`net`) to read them. Nothing sends them yet; `PLAN-net-4-per-viewer-snapshots.md` makes the host send them.

## Goal

A snapshot can say "this agent is you" and send every other agent without the fields only its owner's own prediction reads. A remote's record gets smaller and its delta cheaper (each moving agent's `prev_position` changes every tick). (TARGET: server-authoritative multiplayer with snapshot correction; developer: 32 players now, nothing that blocks 64).

## Scope

- In:
  - A new section bit `SnapshotSections::k_per_viewer`: each agent record then starts with a form byte, 1 = owner form (the whole agent, as today), 0 = public form (the owner-only fields left out).
  - The owner-only fields: `live.body.prev_position`, `live.body.ski_lock_drain_millis`, `live.body.jet_drain_millis`, `live.look.aim_target`. A public record decodes with `prev_position = position`, both drains 0 and no aim target.
  - `publicAgentView` and `viewedBy` (the world as a viewer receives it), `ownerAgentRecord` (one agent's owner-form record, for the host's shared ring in net-4).
  - `serializeWorldState`, `snapshotRecords`, `deserializeWorldState` and `decodeSnapshot` gain the owner (an optional agent id): written in, reported out.
  - `ReceivedSnapshot` gains `owner`; `SnapshotBaselines::decode` fills it and `remember` re-encodes with it, so a client's baseline equals what the host sent.
- Out:
  - The host sending per-viewer snapshots (net-4).
  - Any other field leaving the public record. Timers, magazines and cooldowns stay public; net-5 makes running countdowns free in a delta. `projectiles_spawned` and `attach_work_mm_s` stay public (see "Field decisions").
  - Roster slot indices on the wire: dropped from the series (see "Out of scope / follow-ups").
  - Spectators or a kill-cam getting the followed agent's owner record.
  - Any change to the bytes written without `k_per_viewer`.

## Current state

- Agent record: `putPlayer` (`src/unbound/sync/serialization.cpp:799-812`) writes `u64 agent_id, u64 projectiles_spawned, u8 suit, u8 team, [loadout when k_loadouts]`, then `putBody` (`:615-630`: `position` and `prev_position` as three i64 each, `velocity`, `grounded`, `ski_normal`, `i32 ski_lock_drain_millis`, `i32 jet_drain_millis`, `jetting`, `jet_thrust_dir`, `skiing`, `ski_heading`, `ski_locked`, `u16 attach_work_mm_s`, `jump_cooldown_remaining`), vitals, slots, arm, grapple, melee, then `putLook` (`:774-783`: `u16 view_yaw`, `i16 view_pitch`, `aim_target` as a presence byte plus three i64 (`putOptionalPoint`, `:429-432`), `laser_on`, `large_laser_off`, `laser_warmup_ns`, `laser_mark`). `getPlayer` (`:814-829`) reads the same order.
- `SnapshotSections` (`sync/serialization.hpp:62-70`) uses bits `0b1` to `0b10000`; `deserializeWorldState` (`serialization.cpp:1203-`) reads the sections byte and does not reject unknown bits.
- `k_snapshot_format_version = 75` (`serialization.hpp:39`). The kernel identity hash is taken over `serializeWorldState(world, k_full | k_loadouts)` every tick (`physics/kernel_identity_test.cc:1-9`, `:400`).
- `decodeSnapshot(datagram, sections_out)` (`net/messages.hpp:521-522`) is `deserializeWorldState(payloadOf(datagram, 1 + 8), sections_out)` (`messages.cpp:149-152`).
- After net-2: `ReceivedSnapshot {world, sections, actions_received}` and `SnapshotBaselines::decode` / `remember(ReceivedSnapshot const&)` (`net/snapshot_baselines.hpp`). Both clients (`app/session.cpp`, `tests/stress/stress_client.cpp`) go through them, and "full" is decided by `(sections & k_full) == k_full`.
- Who reads the four owner-only fields (`grep` over `src` and `unbound`, tests excluded):
  - `prev_position`: written by `step()` from the pre-step position for every stepped agent (`physics/physics_world.cpp:1896`, `:2002`). `stepWorld` steps every agent first (`world_step.cpp:212-226`), and only then sweeps rounds against it (`resolveProjectileCollisions`, `:552`; `projectile.cpp:799`, `shockwave.cpp:125`). So the sim never reads the value a snapshot carries. Presentation lerps it (`shell/frame_scene.cpp:60`, `shell/follow_camera_pose.cpp:18`) on `GameClient::state()`, whose remotes have been stepped since the snapshot.
  - The drains: read and written only by `step()` (`physics_world.cpp:1339-1350`, `:1913-1914`), and changed only while jetting or ski-lock assisting. A remote on a joined client steps with default controls (`GameClient` class comment, `client/game_client.hpp:43-45`) and never does either.
  - `look.aim_target`: `step()` copies it from the controls (`physics_world.cpp:1978`; a held body through `heldInput`, `:612-615`); no sim rule reads the stored value. Presentation reads it through `weaponAimOf` / `effectiveAimTarget` (`unbound/kinematics/weapon_pose.hpp:228-236`, `:335-340`). With no aim target, that is the point `k_view_aim_distance_mm` (1000 m) along the view (`:224`). `GameClient` carries a remote's whole look from the newest snapshot (`game_client.hpp:140-158`), so a remote's aim target on a joined client is the snapshot's.
- Client-role replays record the presented world and some message types, never `k_snapshot` or `k_delta_snapshot` (`replay/stream_memory.hpp:18-23`). Server-role replays and the kill-cam ring record the host's world.

## Design

### Field decisions

- Owner-only (public form leaves them out): `prev_position`, `ski_lock_drain_millis`, `jet_drain_millis`, `look.aim_target`. These are exactly the fields that only the owner's own prediction, or no reader at all, needs from a snapshot (Current state).
- `projectiles_spawned` stays public. Every viewer computes the heavy's drawn ballistic tilt with the agent's next projectile id (`app/ballistic_tilt.hpp`, `drawnBallisticLaunch`). For a two-muzzle weapon its low half picks the barrel (`physics/action_gate.hpp:91-103`, `muzzleIndexForShot`). It changes only when the agent fires.
- `attach_work_mm_s` stays public. The attach hum of a remote is driven from the snapshot's value (`app/sound_feed.hpp:65-70`, the remote loop-input carry).
- Visible change for a viewer of a remote: its weapons pose toward its view point at 1000 m instead of its crosshair point (`effectiveAimTarget`). The barrels' toe-in toward a near crosshair point is lost; head, gun and laser direction are unchanged (all from the view angles). This applies to joined clients and their client-role replays; the host and server-role replays keep every field. The developer decided this in the planning session: "the live targeting direction is not as important"; the aim target is kept for the owner and in server recordings.

### Format

Written into `serialization.hpp`'s Doxygen (see the API sketch); the tester may pin it.

- `SnapshotSections::k_per_viewer = 0b100000`.
- Without `k_per_viewer`, nothing changes: no form byte, every agent whole, `owner` ignored.
- With `k_per_viewer`, each agent record is `u8 form` followed by:
  - form 1 (owner): the record exactly as without `k_per_viewer`. Written for the agent whose `agent_id` equals `owner`.
  - form 0 (public): the same fields in the same order, minus `prev_position` (24 bytes), `ski_lock_drain_millis` and `jet_drain_millis` (4 bytes each), and `look.aim_target` (its presence byte and, when present, its point). Written for every other agent, and for every agent when `owner` is empty or names no agent.
- Decoding a form-0 record gives `publicAgentView` of the agent: `prev_position = position`, both drains 0, `aim_target` empty, every other field as written.
- New decode checks (each throws `std::runtime_error`): a form byte other than 0 or 1; a second form-1 record in one snapshot.
- Size: the owner record is today's record plus the form byte. The public record leaves out 24 + 4 + 4 + 1 = 33 bytes when the agent has no aim target (the presence byte alone) and 57 with one (plus its 24-byte point). So it is 33 or 57 bytes shorter than the owner record, and 32 or 56 bytes shorter than today's record.

### Modules and files

- `src/unbound/sync/serialization.hpp/.cpp`: the bit, the forms, `publicAgentView`, `viewedBy`, `ownerAgentRecord`, the `owner` parameters and `owner_out`. `putPlayer`/`getPlayer` take the form; `putBody`/`putLook` (and their readers) take whether the owner-only fields are written.
- `src/unbound/net/messages.hpp/.cpp`: `decodeSnapshot` gains `owner_out`.
- `src/unbound/net/snapshot_baselines.hpp/.cpp` (net-2's): `ReceivedSnapshot::owner`; `decode` fills it (from `decodeSnapshot`'s `owner_out` for a raw datagram, from `deserializeWorldState`'s for a rebuilt one); `remember` uses `snapshotRecords(world, sections, nullptr, owner)`.
- No new target, no new dependency edge.

### Version and hash

- `k_snapshot_format_version` stays 75. Without `k_per_viewer` every byte is as before, so recorded replays decode unchanged and the kernel identity hash (over `k_full | k_loadouts`, no `k_per_viewer`) stays. Only network snapshots will carry `k_per_viewer` (from net-4), and the wire has no protocol version (STATUS "Current versions"); net-2 changed the delta payload the same way without a bump.

### Public API sketch

`src/unbound/sync/serialization.hpp`:

```cpp
enum class SnapshotSections : std::uint8_t {
    // ... k_agents_only .. k_presentation as today ...
    /// Per-viewer agent records: each agent record starts with a u8 form; 1 = owner form (the
    /// record as without this bit), 0 = public form (the owner-only fields left out, see
    /// publicAgentView). Only network snapshots set it.
    k_per_viewer = 0b100000,
};

/// \brief `agent` as a viewer other than its owner receives it in a per-viewer snapshot: every
///   field as given except the owner-only ones, which only the owner's own prediction reads:
///   `live.body.prev_position` = `live.body.position`, `live.body.ski_lock_drain_millis` = 0,
///   `live.body.jet_drain_millis` = 0, `live.look.aim_target` empty. Pure.
[[nodiscard]] PlayerState publicAgentView(PlayerState agent);

/// \brief `state` as a per-viewer snapshot for `owner` carries it: every agent whose `agent_id`
///   differs from `*owner` (every agent when `owner` is empty) replaced by its publicAgentView;
///   everything else as given. Pure.
[[nodiscard]] WorldState viewedBy(WorldState state, std::optional<std::uint64_t> owner);

/// \brief The owner-form record of the agent `agent_id` of `state` in a per-viewer snapshot with
///   `sections`: key `agent_id`, bytes the form byte 1 followed by the agent's record as written
///   without k_per_viewer (its loadout only when `sections` has k_loadouts); nullopt when no agent
///   of `state` has that id.
/// \detail Equals the agent's record in `snapshotRecords(state, sections | k_per_viewer, p,
///   agent_id)` (any presentation `p`), so a host can serialize the public records once and put
///   one owner record in per viewer. Takes the whole state, not the agent, because a record may
///   depend on more than the agent (the snapshot's tick).
[[nodiscard]] std::optional<SnapshotRecord> ownerAgentRecord(WorldState const& state,
                                                             SnapshotSections sections,
                                                             std::uint64_t agent_id);
```

`serializeWorldState`'s Doxygen gains a paragraph, and its signature and `snapshotRecords`' gain a last parameter `std::optional<std::uint64_t> owner = std::nullopt`:

```cpp
/// With `k_per_viewer` in `sections`, each agent record starts with `u8 form`: 1 for the agent
/// whose agent_id equals `*owner`, followed by the record as without k_per_viewer; 0 for every
/// other agent (every agent when `owner` is empty or names none), followed by the same fields in
/// the same order minus `prev_position`, `ski_lock_drain_millis`, `jet_drain_millis` and
/// `look.aim_target` (its presence byte and point). Without k_per_viewer, `owner` is ignored and
/// no form byte is written.
/// \pre agent ids in `state.agents` are unique.
std::vector<std::byte> serializeWorldState(WorldState const& state,
                                           SnapshotSections sections = SnapshotSections::k_full,
                                           WorldPresentation const* presentation = nullptr,
                                           std::optional<std::uint64_t> owner = std::nullopt);
[[nodiscard]] SnapshotRecords snapshotRecords(WorldState const& state,
                                              SnapshotSections sections = SnapshotSections::k_full,
                                              WorldPresentation const* presentation = nullptr,
                                              std::optional<std::uint64_t> owner = std::nullopt);
```

`deserializeWorldState` gains `std::optional<std::uint64_t>* owner_out = nullptr` as its last parameter. Its Doxygen gains: "With k_per_viewer, a form-0 agent decodes as publicAgentView of what was written (prev_position = position, drains 0, no aim target). If `owner_out` is non-null, writes the agent_id of the form-1 agent, or empty when there is none or the data lacks k_per_viewer." Its `@throws` list gains "an agent form byte other than 0/1, a second form-1 agent record".

`src/unbound/net/messages.hpp`:

```cpp
/// \brief Decodes a k_snapshot datagram's world (deserializeWorldState of the bytes after the
///   type byte and actions_received); `sections_out` and `owner_out` as deserializeWorldState's.
/// \throws std::runtime_error on a wrong type tag or whatever deserializeWorldState rejects.
WorldState decodeSnapshot(std::vector<std::byte> const& datagram,
                          SnapshotSections* sections_out = nullptr,
                          std::optional<std::uint64_t>* owner_out = nullptr);
```

`src/unbound/net/snapshot_baselines.hpp` (net-2's declarations, changed Doxygen):

```cpp
/// \brief One snapshot as the client received it: the world, the sections it carried, its
///   actions-received marker and, for a per-viewer snapshot, the agent written in owner form.
struct ReceivedSnapshot {
    WorldState world;
    SnapshotSections sections = SnapshotSections::k_agents_only;
    std::uint64_t actions_received = k_every_action_received;
    /// The agent_id of the snapshot's form-1 agent (deserializeWorldState's owner_out); empty
    /// without k_per_viewer or when every agent was public.
    std::optional<std::uint64_t> owner;
};

// decode: "... `owner` as deserializeWorldState's owner_out for the decoded bytes."
// remember: "... the baseline of its tick: `snapshotRecords(snapshot.world, snapshot.sections,
//   nullptr, snapshot.owner)`." Because a public record leaves out exactly the fields its decode
//   fills, these records equal the ones the snapshot was built from.
```

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1121) |
|---|---|---|
| `sync/serialization.hpp` (one enum value, three declarations, two defaulted parameters, Doxygen) | `//src/unbound/sync:serialization` | 113 |
| `net/messages.hpp` (one defaulted parameter, Doxygen) | `//src/unbound/net:messages` | 101 |
| `net/snapshot_baselines.hpp` (one struct member, Doxygen) | `//src/unbound/net:snapshot_baselines` | net-2's users: `app:session`, the stress client and their tests |

- Size: 6 changed files (`serialization.hpp/.cpp`, `messages.hpp/.cpp`, `snapshot_baselines.hpp/.cpp`), two modules (sync, net), about 60-80 coder turns. Every parameter is defaulted and `ReceivedSnapshot` gains its member last, so no existing caller or test has to change.
- The two shared headers each get a step of their own (steps 1 and 2).

### Derived data

- Snapshot version 75 and kernel hash: unchanged (see "Version and hash"). Replays: unaffected.
- Wire: unchanged in this plan (nothing sets `k_per_viewer` yet).
- STATUS "Netcode and prediction" and MAP's sync entry (the record forms): orchestrator, when net-4 lands.

## Acceptance criteria

- `serializeWorldState(s, m)` without `k_per_viewer` is byte for byte what it was before this plan, whatever `owner` is passed (all existing sync, replay and kernel identity tests pass unchanged; `kernel_identity_test` keeps its hash).
- For every mask `m` in {`k_full`, `k_agents_only | k_deployables`, `k_full | k_loadouts`} and every `owner` (empty, an agent's id, an id no agent has): `deserializeWorldState(serializeWorldState(s, m | k_per_viewer, nullptr, owner))` re-serialized without `k_per_viewer` equals `serializeWorldState(viewedBy(s, owner), m)`, and its `owner_out` is `owner` when an agent has that id, else empty.
- `snapshotRecords(s, m | k_per_viewer, nullptr, v)` equals `snapshotRecords(s, m | k_per_viewer)` with the agent record keyed `v` replaced by `*ownerAgentRecord(s, m, v)`; `ownerAgentRecord(s, m, id)` is nullopt for an id no agent has.
- A public record is shorter than the same agent's owner record by 33 bytes without an aim target and 57 bytes with one ("Format").
- A 32-agent world stepped 5 ticks with every agent moving, jetting and aiming at a point that moves with it: `encodeRecordDelta` between its per-viewer records with no owner (before, after) is strictly smaller than between its records without `k_per_viewer` (test in `serialization_test.cc` or `record_delta_test.cc`). The commit message of step 1 quotes both sizes.
- `SnapshotBaselines`: a per-viewer raw snapshot, decoded and remembered, is a base against which a per-viewer delta (owner record included) decodes exactly, and `decode` reports the owner.
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

Compare worlds by serializing them without `k_per_viewer` (every field); `worldSignature` does not see the owner-only fields.

`publicAgentView`:
- An agent with every owner-only field set to a non-default value (prev_position away from position, both drains in (0, 1000), an aim target): exactly those four change, to `position`, 0, 0 and empty; every other field compares equal.
- An agent that already has `prev_position == position`, zero drains and no aim target is returned unchanged.

`viewedBy`:
- Owner empty: every agent is its publicAgentView. Owner an agent's id: that agent unchanged, the others public. Owner an id no agent has: every agent public. Projectiles, deployables, flags, head fields: unchanged.

`serializeWorldState` / `snapshotRecords` / `deserializeWorldState` with `k_per_viewer`:
- Round trip as in the acceptance criteria, for each mask listed and each owner class, in worlds with: no agents; one agent; several agents with and without aim targets; an agent with a grapple rope (variable record length).
- Form bytes: each agent record's first byte is 1 for the owner and 0 for the others (read from `snapshotRecords`).
- Lengths: public record = owner record − 33 bytes (no aim target), − 57 bytes (aim target); owner record = the record without `k_per_viewer` + 1.
- `owner` without `k_per_viewer`: output equals the call without `owner`.
- `ownerAgentRecord` relation of the acceptance criteria, with and without `k_loadouts`.
- `owner_out`: the owner's id; empty when every agent is public; empty for data without `k_per_viewer`; null pointer accepted.
- Malformed (each throws `std::runtime_error`): a form byte 2 (edit one record's first byte); two agent records with form 1 (build by serializing with owner A and patching B's form byte to 1); a public record cut short.
- Delta relation of the acceptance criteria.
- Undefined, do not test: duplicate agent ids.

`decodeSnapshot`:
- `encodeSnapshot`-style datagram around `serializeWorldState(s, m | k_per_viewer, nullptr, v)` (`encodeSerializedSnapshot`): world as `viewedBy(s, v)`, sections with the bit, `owner_out` `v`. Without the bit: `owner_out` empty.

`SnapshotBaselines`:
- Raw per-viewer: `decode` reports `owner`, `sections` with `k_per_viewer`, the world as `viewedBy`.
- Round trip: `remember(*decode(raw per-viewer datagram of w0 for v))`, then `encodeDeltaSnapshot(tick of w0, encodeRecordDelta(snapshotRecords(w0, m | k_per_viewer, nullptr, v), snapshotRecords(w1, m | k_per_viewer, nullptr, v)), a)` decodes to `viewedBy(w1, v)` with owner `v`. Classes: same owner both sides; owner empty at w0 and `v` at w1 (a joiner's first spawn); owner `v` at w0 and `v`'s agent absent at w1 (death).
- Non-per-viewer snapshots: every net-2 case still passes with `owner` empty.

Smoke: two worlds 5 ticks apart from a 6-agent world stepped with movement, jets and aim targets. A raw per-viewer datagram for agent 3 at the first tick and a delta for agent 3 at the second go through `SnapshotBaselines::decode` and `remember`, as a client would. The decoded second world, re-serialized without `k_per_viewer`, equals `serializeWorldState(viewedBy(second, 3), m)`, and agent 3 keeps its `prev_position`, drains and aim target.

Do not test: exact delta sizes of real worlds (beyond "strictly smaller"), the internal put/get helpers, performance.

## Playtest steps

None: nothing reaches the wire in this plan (net-4 carries P-NET-25).

## Sequencing

1. `sync/serialization.hpp/.cpp`: `k_per_viewer`, the forms in `putPlayer`/`getPlayer` (and `putBody`/`putLook` and their readers), `publicAgentView`, `viewedBy`, `ownerAgentRecord`, the `owner` parameters, `owner_out` and the two decode checks. Rebuilds the 113 dependents once; `bazel test //src/unbound/sync/... //src/unbound/replay/... //src/unbound/physics:kernel_identity_test` green before going on.
2. `net/messages.hpp/.cpp`: `decodeSnapshot`'s `owner_out`. Rebuilds the 101 dependents once.
3. `net/snapshot_baselines.hpp/.cpp`: `ReceivedSnapshot::owner`, `decode` fills it, `remember` passes it.

Runs alone or beside any plan that does not edit `src/unbound/sync/` or `src/unbound/net/`. Net-4 starts after this one merges.

## Out of scope / follow-ups

The series after this plan (order decided in the planning session):
1. `PLAN-net-4-per-viewer-snapshots.md` (ready after this one): the host sends every joiner a per-viewer snapshot, its own agent in owner form.
2. `PLAN-net-5-wire-expiry-ticks.md` (ready after net-4): running countdowns written as their expiry tick, so they cost nothing in a delta. It replaces the former "facts as events plus a client fold" item (developer's choice); timers stay in the public form.
3. Transport: independent datagrams instead of fragments (26-10-26-03), projectiles out of snapshots, compact game events (106 bytes each today). To plan.
4. Remote extrapolation with carried controls (`carry-remote-presentation.md`). To plan. With it, a remote's drains feed its predicted energy; the snapshot's energy corrects it.
5. Later: countdowns to deadlines (its own series).

Dropped from the series: roster slot indices on the wire. With record deltas a u64 id that does not change costs nothing, and an agent's key is a varint of its id (one byte below 128, two below 16384). Only a raw snapshot pays the u64 widths; the transport plan revisits raw sizes.

Not planned, noted for the developer: a spectator (or a kill-cam on a joined client) following a player sees that player in public form, so its weapons pose toward the 1000 m view point. Sending the followed agent's owner record to a spectator would be a small follow-up on top of net-4.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Record sizes from `putPoint` = three i64, `putI32`, `putOptionalPoint` = presence byte + point.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (`snapshot_baselines.hpp` is net-2's API sketch; it does not exist on `main` yet.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry. The size gain is a relation test plus a quoted measurement, not an assumed number.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time). `stepWorld` is untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
