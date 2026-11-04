# PLAN-net-16-replicated-held-controls: every agent's held control levels as replicated state

Status: ready
Pair: normal
Backlog source: docs/backlog/carry-remote-presentation.md. Its "Decide first" ("keep neutral-input prediction of remotes and patch each visual, or carry each remote's authoritative presentation between snapshots as one rule") is answered by the developer:
- netcode review: "a remote is extrapolated to the present, as close to the truth as possible (its carried controls, not neutral input)";
- session 11-04g: carry the held control levels; a remote's view is held between snapshots, and its 20 Hz steps are judged in playtest.

Concept sources: guidance/unbound - netcode.csv rows "(user): local filter gets updated continuously with local input and as often as possible by server data" and "movement: no instantanious movement (warping) possible due to approach …". No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joined client predicts every other agent between snapshots with neutral controls (`GameClient::buildInput`, `game_client.cpp:42-53`). So:
- a jetting remote sags under gravity;
- a skiing remote brakes;
- a chaingun spins down while its owner holds fire (issue 26-10-17-03);
- ski dish, wall lock and attach visuals do not show (issue 26-10-29-17).

The view, aim point and laser bit are already replicated in `AgentLook`, because step() copies this tick's controls into it. This plan adds the remaining held levels the same way:
- move left, right, forward and back;
- jet;
- vertical thrust;
- ski;
- attach;
- fire;
- melee.

After this plan every snapshot, replay and kill-cam frame carries what each agent was holding. Net-17 then predicts remotes with those levels.

## Scope

- In:
  - `HeldControls` (new leaf `unbound/state/held_controls.hpp`) and `heldOf(PlayerControls)` / `withHeld(PlayerControls, HeldControls)` in `unbound/state/controls.hpp`;
  - `AgentLook::held`;
  - step() writing it;
  - serialization of it as one u16 in every agent record;
  - snapshot version 75 → 76 and the kernel hash.
- Out:
  - any client prediction change (net-17);
  - view extrapolation or smoothing (decided: hold);
  - remote round reconstruction (26-09-26-08);
  - the minimap heading nit (26-10-29-18).

## Current state

- `PlayerControls` (`unbound/state/controls.hpp:45-64`): `tick`; `move_left`, `move_right`, `move_forward`, `move_back`, `jet_held`; `std::int8_t thrust_z`; `ski_held`, `attach_held`, `laser_held`, `fire_held`, `melee_held`; `view_yaw`, `view_pitch`; `aim_target`. Target `//unbound/state:controls` (311 dependents). It includes only `common/units` and `common/vec3`, so `agent.hpp` may depend on a leaf it also uses without a cycle.
- `AgentLook` (`unbound/state/agent.hpp:39-67`) ends with `laser_mark`. It holds `view_yaw`, `view_pitch`, `aim_target` and `laser_on`, each "this tick's `PlayerControls` … replicated". Target `//unbound/state:agent` (517 dependents).
- step() writes the look from `input.controls` at the end of an agent's step (`src/unbound/physics/physics_world.cpp:1976-1983`). A spawn-held body is stepped with `heldInput(input)` (`:611-620`), which keeps only tick, aim target, slot selection, view and `laser_held`.
- Chaingun spin rises only while `input.controls.fire_held` (`:1664-1672`), so a remote predicted without `fire_held` spins down.
- `putLook`/`getLook` (`src/unbound/sync/serialization.cpp:782-806`) write `u16 view_yaw, i16 view_pitch, [aim target in owner form], bool laser_on, bool large_laser_off, i64 laser_warmup_ns, laser_mark presence (+ u64)`.
- `k_snapshot_format_version = 75` (`serialization.hpp`).
- `k_kernel_identity_hash = 0x3f8d16a57bd03d60` (`src/unbound/physics/kernel_identity_test.cc:50`), taken over each tick's `k_full | k_loadouts` serialization. Only a sim change or a serialization layout change may edit it, and the commit names which.
- STATUS "Current versions": snapshot 75; replays store the snapshot version, so a bump invalidates recordings, and the replay format (5) itself stays.
- net-11 at 32 clients: public entry 32.1 B. Agent records use field residuals (`k_fields`), so an unchanged field costs nothing in a delta.

## Design

### Data (`unbound/state`)

New leaf `unbound/state/held_controls.hpp`, target `//unbound/state:held_controls`, header-only, no deps:

```cpp
struct HeldControls {
    bool move_left, move_right, move_forward, move_back, jet_held;
    std::int8_t thrust_z;
    bool ski_held, attach_held, fire_held, melee_held;
};
```

All members default false or 0, with defaulted `==`.

- `AgentLook` gains `HeldControls held;` as its last member.
- `controls.hpp` gains `heldOf` and `withHeld`, and depends on `:held_controls`.
- `agent.hpp` depends on `:held_controls` only.

### Sim (`src/unbound/physics`)

step() adds `out.live.look.held = heldOf(input.controls);` beside the other look writes (`physics_world.cpp:1976-1979`). `input` there is the input the step used, so a spawn-held body records all levels false and thrust 0. Nothing in the sim reads `held`. `stepWorld` stays pure and deterministic; the field is output state.

### Wire (`src/unbound/sync`)

`putLook`/`getLook` write `held` right after `laser_on`, in both owner and public forms, as one u16:

| Bits | Field |
|---|---|
| 0 | `move_left` |
| 1 | `move_right` |
| 2 | `move_forward` |
| 3 | `move_back` |
| 4 | `jet_held` |
| 5 | `ski_held` |
| 6 | `attach_held` |
| 7 | `fire_held` |
| 8 | `melee_held` |
| 9-10 | thrust: 0 → 0, 1 → +1, 2 → −1 |
| 11-15 | zero |

The decoder throws `std::runtime_error` on thrust code 3 or any bit 11 to 15 set. The encoder writes thrust_z values other than −1, 0 and +1 as 0; the sim only produces those three. `k_snapshot_format_version` becomes 76, and `serializeWorldState`'s Doxygen documents the layout. `agentRecordLayout` sees one more width-2 field automatically.

### Cost

- Raw records grow by 2 B: a 64-client join of about 23 KB grows about 0.5 %.
- In a delta the field costs 0 while unchanged, and a token plus 1 to 2 literal bytes when a key changes.
- Estimate: about +1 B per public entry on average (bots and players change keys a few times per second against 20 snapshots per second). That is about +3 % agent bytes, inside net-15's parts.

### Public API sketch

`unbound/state/held_controls.hpp`:

```cpp
/// \brief The held control levels of one tick: PlayerControls without its tick, view, aim target
///   and laser level (those travel as AgentLook's view_yaw, view_pitch, aim_target and laser_on).
/// \detail Replicated in AgentLook::held so every viewer can step an agent with the levels it was
///   holding. thrust_z is -1, 0 or +1 in any state the sim produces.
struct HeldControls {
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool jet_held = false;
    std::int8_t thrust_z = 0;
    bool ski_held = false;
    bool attach_held = false;
    bool fire_held = false;
    bool melee_held = false;
    bool operator==(HeldControls const&) const = default;
};
```

`unbound/state/controls.hpp` (additions):

```cpp
/// \brief The held levels of `controls`: each HeldControls member copied from the PlayerControls
///   member of the same name. Pure.
[[nodiscard]] HeldControls heldOf(PlayerControls const& controls);

/// \brief `controls` with every HeldControls member replaced by `held`'s; tick, view, aim target
///   and laser_held kept. `heldOf(withHeld(c, h)) == h` for every c and h. Pure.
[[nodiscard]] PlayerControls withHeld(PlayerControls controls, HeldControls const& held);
```

`unbound/state/agent.hpp` (`AgentLook`, appended):

```cpp
    /// This tick's held control levels (heldOf of the controls step() applied: all false and
    ///   thrust 0 while the body is spawn-held), replicated so every viewer can step this agent
    ///   with what it was holding. Nothing in the sim reads it.
    HeldControls held;
```

`src/unbound/physics/physics_world.hpp`: step()'s contract gains one clause beside the look writes: "`out.live.look.held = heldOf(input.controls)` for the input the step used (heldInput's while spawn-held)".

`src/unbound/sync/serialization.hpp`:
- `k_snapshot_format_version = 76`;
- `serializeWorldState`'s `\detail` gains: "Every agent record (owner and public form) writes `look.held` right after `laser_on` as one `u16`: bit 0 move_left, 1 move_right, 2 move_forward, 3 move_back, 4 jet_held, 5 ski_held, 6 attach_held, 7 fire_held, 8 melee_held, bits 9-10 thrust_z (0 for 0, 1 for +1, 2 for -1; any other thrust_z is written as 0), bits 11-15 zero. deserializeWorldState throws std::runtime_error on thrust code 3 or a set bit 11-15."
- `deserializeWorldState`'s `@throws` gains the same.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/state/agent.hpp` | `//unbound/state:agent` | 517 |
| `unbound/state/controls.hpp` | `//unbound/state:controls` | 311 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 126 |
| `unbound/state/held_controls.hpp` | `//unbound/state:held_controls` (new) | new |

`agent.hpp` and `controls.hpp` change in step 1 alone: additive and API-stable, one tree-wide rebuild.

Size:
- files: 8 (`held_controls.hpp` new, `unbound/state/BUILD.bazel`, `agent.hpp`, `controls.hpp`, `physics_world.hpp/.cpp`, `serialization.hpp/.cpp`) plus the kernel hash constant in `kernel_identity_test.cc`;
- modules: 3 (state, physics, sync);
- about 60 to 80 coder turns.

### Derived data

| Item | Effect |
|---|---|
| Snapshot version | 75 → 76. |
| Kernel hash | Changes in step 3: serialization layout. The commit says so, and the coder writes the new value into `kernel_identity_test.cc` and STATUS's versions block is updated by the orchestrator. |
| Replays | Existing replays stop loading (header stores the snapshot version). Replay format 5 stays. |
| Wire | Old and new builds do not interoperate. |
| Stored test fixtures | Byte-exact record sizes: the coder retargets any test pinning an agent record's byte length to the documented relation (owner minus public stays 33/57 bytes). |
| STATUS | Versions block. |

## Acceptance criteria

1. `unbound/state/held_controls.hpp` and its target exist. `AgentLook::held` is the last member of `AgentLook`. `heldOf`/`withHeld` are in `controls.hpp`, all with the sketch's Doxygen.
2. step() writes `look.held` as specified. `physics_world.hpp` names it.
3. `serialization.cpp` writes and reads the u16 as specified in both forms; `k_snapshot_format_version` is 76.
4. `k_kernel_identity_hash` is updated in the step-3 commit, whose message says "serialization layout: look.held".
5. A commit message on the branch holds runs (a) `--clients 32 --tally` and (b) `--clients 64` of `bazel-bin/tests/stress/stress_harness --map bazel-bin/maps/drop.fpsmap --duration 15`, built with `bazel build //...` with nothing else building:
   - (a): the "Agent entries" line, with the public mean at most 35 B (net-11: 32.1 B, plus the estimated +1 B and run spread);
   - (b): Budget at most 36.2 % (net-12's 34.2 % plus spread).
6. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

**`heldOf` / `withHeld`**
- Each member copied: for each of the ten members alone set (thrust_z −1 and +1), `heldOf` carries exactly that one.
- `withHeld` keeps tick, view_yaw, view_pitch, aim_target and laser_held, and `heldOf(withHeld(c, h)) == h`.

**step()**
- After a `stepWorld` of an agent with given controls, `look.held == heldOf(controls)`. Cases: all false; every level held; thrust −1 and +1.
- A spawn-held agent (`spawn_hold_remaining_ns > 0`) holding every level records a default `HeldControls`.

**Serialization**
- `deserializeWorldState(serializeWorldState(w))` round-trips `held` in both forms, for all-false, all-true with thrust +1, and thrust −1.
- `agentRecordLayout` of a record has one more field than before at the documented place: the field after `laser_on` is width 2.
- Rejects: the held u16 patched to thrust code 3, and to bit 11 set. Locate the field through `agentRecordLayout`; do not hard-code offsets.
- A thrust_z of 5 is written as 0 and decodes as 0.

**Kernel identity:** the test keeps passing with the new constant (the coder's change).

**Must not be tested:** the hash value as anything but the pinned constant; the bit positions beyond the documented layout; byte sizes of whole records.

## Playtest steps

None here: the visible effect comes with net-17 (P-NET-30). This plan changes no behaviour a player sees.

## Sequencing

1. **State data:** `held_controls.hpp` and its BUILD target; `AgentLook::held`; `heldOf`/`withHeld` in `controls.hpp`; BUILD deps. Build `//...`, run `tools/run_tests.sh`, commit. This is the one tree-wide rebuild.
2. **Sim:** step() writes `look.held`; `physics_world.hpp` clause. Run tests, commit. The kernel hash is unchanged: the field is not serialized yet.
3. **Wire:** `putLook`/`getLook`, version 76, `serialization.hpp` Doxygen, kernel hash constant. Retarget any byte-length-pinning test. Run tests and gates, commit with the message named in acceptance 4.
4. **Probe:** runs a and b in an empty commit "stress: held controls probe".

Runs in parallel with net-15: disjoint files (net-15 is `game_host`, `session.cpp`, `tests/stress`). If net-15 merges first, the probe uses its parts summary unchanged. Net-17 needs this plan.

## Open questions

None.

## Out of scope / follow-ups

- net-17: remotes predicted with `withHeld(PlayerControls{view from look, laser from look}, look.held)`; carried-look code removed; remote dash and shield-block flashes stamped at the client's present tick (26-10-17-04).
- Forwarding a remote's future controls (the server holds them up to the client's input lead) for exact prediction of the first ticks: only if P-NET-30 shows held levels are not close enough.
- 26-10-29-18 (minimap heading of a followed remote) and 26-09-26-08 (remote round reconstruction): separate small plans.

## Ready checklist (planner)

- [x] Every declaration in the API sketch has `\brief`; no real preconditions (out-of-range thrust is defined).
- [x] Numbers sourced (net-11, net-12 probes; header and record facts read); cost recomputed.
- [x] "Current state" cited from code read for this plan.
- [x] No geometry or search premise. The size cost is an estimate, and acceptance 5 bounds it.
- [x] No playtest step needed; issues named exist; no "with tests" in coder steps.
- [x] New edges `state:agent -> state:held_controls` and `state:controls -> state:held_controls` stay inside `state`; no cycle (the leaf has no deps).
- [x] Blast radius filled in; the tree-wide header edit is its own step; at the module limit (state, physics, sync), with physics a one-line write.
- [x] Simulation invariants hold: pure `stepWorld`, fixed-point state, the new field is output only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
