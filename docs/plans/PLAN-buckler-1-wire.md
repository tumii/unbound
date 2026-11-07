# PLAN-buckler-1-wire: the deploy tick of a hold-to-deploy melee weapon on the wire

Status: ready
Pair: normal (a wire-format change; small and fully specified otherwise)
Backlog source: none. The developer asked for it in the planning session (draft quoted in `PLAN-buckler-3-deploy.md`).
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler,"no dmg, but absorbs frontal dmg at cost of energy""; guidance/unbound - weapons - public summary.csv row "buckler,energy-based shield that can absorb some frontal damage at the cost of energy". No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 5 of the buckler. Series: **1 wire** (this) -> 2 row (`PLAN-buckler-2-row.md`) -> 3 deploy (`PLAN-buckler-3-deploy.md`) -> 4 block (`PLAN-buckler-4-block.md`) -> 5 visuals (`PLAN-buckler-5-visuals.md`, draft).

## Goal

The buckler starts blocking 200 ms after it is raised and drains 20 energy per second while up. Both rules need the tick on which the deploy was committed. This plan adds that tick to `AgentMelee`, sets it on every hold-to-deploy commit (the speed lance's today), and carries it in every snapshot. Nothing reads it yet. Doing this as its own step keeps the edit to `state:agent` (581 dependents) small and stable, so plans 3 and 4 stay inside `kinematics` and `physics`.

## Scope

- In: `AgentMelee::deployed_at`; `MeleeTick::deployed_at`; a `TickPoint now` parameter on `takeMelee`; step() copies the field; the sync codec writes and reads it; `k_snapshot_format_version` + 1; the kernel identity hash re-pinned.
- Out: any reader of the field (plans 3 to 5); the buckler row (plan 2); any change to when a weapon deploys or retracts.

## Current state

- `unbound/state/agent.hpp` `struct AgentMelee` (line 297): `swing_remaining_ns`, `cooldown_remaining`, `swing_yaw`, `swing_pitch`, `bool deployed`. No doc block on the struct.
- `src/unbound/physics/melee_step.hpp`: `struct MeleeTick` (swing, cooldown, angles, swings, commits, deployed, locks_weapons) and `takeMelee(prev, input, held, current_slot, authored, late_energy_spent, energy)`. Its `\detail` defines commits on deciding steps (press plus `meleeGate`) and applied steps (late `k_melee_swing` actions in tick order, then the first in-time one, through `authored.forKind`). For a hold-to-deploy weapon (`holdsToDeploy`, `unbound/game/speed_lance.hpp`) a commit sets `deployed`, which then holds while the deploy level is held.
- `src/unbound/physics/physics_world.cpp` step(): `takeMelee` at line 606 (`now` is in scope; `stepShield(prev, now)` two lines above), the copies into `out.live.melee` at lines 690-694.
- `src/unbound/physics/authored_actions.hpp`: `lagOf(action)` is `now - action->tick`, 0 for nullptr or an in-time action.
- `src/unbound/sync/serialization.cpp`: `putMelee`/`getMelee` (lines 772-786) end with the `deployed` bool; `putOptTick`/`getOptTick` (lines 414-421) write a presence bool then the tick (as `vitals.last_damage` does). `putPlayer` writes the melee block in both the owner and the public form. `agentRecordLayout` (line 1577) cuts a record by replaying `getPlayer` through a field-recording `Reader`, so a new read adds its fields to the layout with no table edit. Melee countdowns are listed in `forEachAgentCountdown` for `k_expiry_ticks`; a tick is not a countdown and is not listed.
- `src/unbound/sync/serialization.hpp:42` `k_snapshot_format_version = 76`.
- `src/unbound/physics/kernel_identity_test.cc`: `k_kernel_identity_hash` folds every tick's `k_full | k_loadouts` serialized state. Its header says a plan that changes the wire layout re-pins it and names the change in the commit message.
- STATUS "Current versions": snapshot 76, kernel hash `0xb3dac865516e2a2f`; "A serialized-field change bumps the snapshot version, rewrites the kernel hash and invalidates replays".

## Design

- `AgentMelee` gains, after `deployed`, `std::optional<TickPoint> deployed_at;` with the doc below. Value-initialised to nullopt, so a fresh spawn (`makeSpawnState*`, `GameServer::resetAgent`) starts without one.
- `MeleeTick` gains `std::optional<TickPoint> deployed_at;` (`melee.deployed_at` after this tick).
- `takeMelee` gains `TickPoint now` between `current_slot` and `authored`. It starts `deployed_at` from `prev.live.melee.deployed_at`. When the melee slot's weapon `holdsToDeploy`, each commit overwrites it in the order commits are admitted: a deciding commit with `now`; each admitted late action with `now - authored.lagOf(&action)` (its own tick); an admitted in-time action with `now`. So the last admitted commit of the tick wins, the same way the latched angles do. A swung weapon never changes it. A retract never clears it.
- step() passes `now` and copies `melee.deployed_at` into `out.live.melee.deployed_at`.
- Codec: `putMelee` writes `putOptTick(b, melee.deployed_at)` after `putBool(b, melee.deployed)`; `getMelee` reads `getOptTick(r)` there. There is no extra range check: any tick `getTick` accepts is legal, including one that is not before the snapshot tick. Both forms carry it, because remote prediction and the drawn unfold both need it.
- `k_snapshot_format_version` 76 -> 77. Re-pin `k_kernel_identity_hash` in its own commit with the message "kernel identity hash: re-pinned for the snapshot wire-layout change (AgentMelee gains deployed_at)". If the setter step changes it again (only if the kernel scenario commits a speed lance deploy), re-pin it once more and name that in the message.
- No new dependency edge, config key or KEYS.md change. Replays recorded before this plan stop loading (the header stores the snapshot version); that is expected.

### Public API sketch

```cpp
// unbound/state/agent.hpp
struct AgentMelee {
    NanosecondI64 swing_remaining_ns = 0 * ns;
    NanosecondI64 cooldown_remaining = 0 * ns;
    std::uint16_t swing_yaw = 0;
    std::int16_t swing_pitch = 0;
    bool deployed = false;
    /// The tick of the latest committed deploy of a hold-to-deploy melee weapon (`holdsToDeploy`,
    ///   game/speed_lance.hpp), back-dated to a late action's own tick; nullopt in a freshly
    ///   spawned state. Kept after the weapon retracts, so it says when the current deploy began
    ///   only while `deployed` holds. Written by step() (`takeMelee`); rides every snapshot, in the
    ///   owner and the public form.
    std::optional<TickPoint> deployed_at;
};

// src/unbound/physics/melee_step.hpp
struct MeleeTick {
    // ... unchanged fields ...
    /// `melee.deployed_at` after this tick.
    std::optional<TickPoint> deployed_at;
};

/// (existing \brief and \detail kept; this paragraph is added to the \detail)
///   Deploy tick: `deployed_at` starts from `prev.live.melee.deployed_at`. When `holdsToDeploy(w)`,
///   every admitted commit overwrites it in admission order: a deciding commit with `now`, a late
///   `k_melee_swing` with `now - authored.lagOf(&action)` (the action's own tick), an in-time one
///   with `now`; the last admitted one wins. A refused press or action, a swung weapon's commit,
///   a held level and a retract leave it unchanged.
[[nodiscard]] MeleeTick takeMelee(PlayerState const& prev, PlayerInputState const& input, bool held,
                                  std::uint8_t current_slot, TickPoint now,
                                  AuthoredActions& authored, std::int32_t* late_energy_spent,
                                  std::int32_t* energy);
```

The codec is private to `serialization.cpp`; its contract is the existing one on `serializeWorldState`/`deserializeWorldState` and `snapshotRecords` (every agent field round-trips in both forms) and `agentRecordLayout` (a value for every record `snapshotRecords` writes).

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/state/agent.hpp` | `//unbound/state:agent` | 581 |
| `src/unbound/physics/melee_step.hpp` | `//src/unbound/physics:sim` | 232 |
| `src/unbound/sync/serialization.hpp` (version only) | `//src/unbound/sync:serialization` | 154 |

`state:agent` is included by half the tree. The edit there is one defaulted field with its doc, in a commit of its own. Size: 8 files (`agent.hpp`, `melee_step.hpp`, `melee_step.cpp`, `physics_world.cpp`, `serialization.cpp`, `serialization.hpp`, `kernel_identity_test.cc`, `melee_step_test.cc` call sites), 3 modules (state, physics, sync), about 40 coder turns.

### Derived data

- Snapshot version: 76 -> 77 (in scope). STATUS "Current versions" (orchestrator).
- Kernel identity hash: re-pinned (in scope). STATUS (orchestrator).
- Replays: older recordings stop loading (expected, no action).
- Hold tables, layouts, baked maps: none.

## Acceptance criteria

- `AgentMelee::deployed_at` exists with the doc above; `AgentMelee{}.deployed_at` is nullopt.
- `takeMelee` takes `TickPoint now` and its `\detail` carries the deploy-tick paragraph.
- In `physics_world.cpp`, step() passes `now` to `takeMelee` and copies `melee.deployed_at` into `out`.
- `serialization.cpp` `putMelee`/`getMelee` write and read `deployed_at` with `putOptTick`/`getOptTick` directly after `deployed`.
- `k_snapshot_format_version` is 77.
- `kernel_identity_test.cc` passes, and the commit that changed `k_kernel_identity_hash` says why in its message.
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `takeMelee` (the melee slot holding `k_speed_lance` unless stated):
  - Deciding step, `melee_pressed`, gate open: `deployed_at == now`. Gate closed (cooldown running): unchanged from `prev`, nullopt included.
  - Next tick with the level held: `deployed` stays true and `deployed_at` stays the commit tick. Level released: `deployed` false and `deployed_at` still the commit tick.
  - Applied step with one late `k_melee_swing` authored `k` ticks before `now` and admitted: `deployed_at == now - k ticks`. With one in-time action admitted: `deployed_at == now`. With a late action and an in-time action both admitted: `now`.
  - Melee slot holding `k_sword`, commit: `deployed_at` equals `prev`'s (set and nullopt both).
- Serialization: a world whose agents carry `deployed_at` nullopt and set (with `deployed` true and false) round-trips exactly through `serializeWorldState`/`deserializeWorldState` and through `snapshotRecords` with `k_per_viewer` in both the owner and the public form, full and lean. `agentRecordLayout` has a value for each such record, and its position and velocity indices still point at the agent's position and velocity.
- Smoke: `stepWorld` on `testing::flatFloor` with one agent whose melee slot holds `k_speed_lance`; tick T has `melee_pressed` and `melee_held`, tick T+1 has `melee_held`. After T+1, `deployed` is true and `deployed_at == T`, and the serialized-then-decoded world equals the stepped one.
- Do not test: the version's value, the hash's value, the field's byte offset.

## Playtest steps

None: nothing reads the field yet.

## Sequencing

1. `agent.hpp`: the field and its doc, in its own commit. `bazel build --config=quiet //...`.
2. Codec: `putMelee`/`getMelee`, version 77, kernel hash re-pinned (own commit, message as in Design). `tools/run_tests.sh`. Green: nothing sets the field yet, so it round-trips as nullopt.
3. `melee_step.hpp`/`.cpp`: `MeleeTick::deployed_at`, the `now` parameter, the rule; `physics_world.cpp` passes `now` and copies the field; existing `melee_step_test.cc` call sites gain the `now` argument. `tools/run_tests.sh`; re-pin the hash only if it moved (see Design).

Independent of every open plan except the buckler series: plans 2 to 5 need this one landed first (plan 2 also bumps the version).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (None in this plan.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
