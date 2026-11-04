# PLAN-net-5-wire-expiry-ticks: running countdowns travel as the tick they expire on

Status: ready (runs after `PLAN-net-4-per-viewer-snapshots.md` has merged)
Pair: normal
Backlog source: docs/backlog/LATER-revisit-event-handling.md ("some more things could be events ... this should make the state leaner again"; netcode review, planning session 11-04, decisions in `docs/plans/PLAN-runway.md`, "Netcode review")
Concept sources: guidance/unbound - netcode.csv row "filter-based approach (server)": "server receives incremental updates (often) + state-snapshots (not so often)". No `guidance/deviation-*.md` touches it yet.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Fifth plan of the netcode series. It replaces the series' former item "facts as events plus a client fold": the developer chose this route in planning session 11-04b, because it saves the same bytes with no new events, no client fold and no sim change.

## Goal

A countdown that is running costs no bytes in a snapshot delta: the network snapshot writes it as the tick it will expire on, which stays the same while the countdown runs. Every viewer, spectators and the kill-cam included, still gets the exact value. Today every running countdown changes its low bytes on every snapshot (about 4 bytes each), and an active player has several running: the slot just fired, slots recovering, the arm, a jump.

## Scope

- In:
  - A new section bit `SnapshotSections::k_expiry_ticks`. With it, every listed countdown is written as 0 when it is 0, else as its expiry tick (`tick + k × remaining`, with k = 2 for the non-current slots' countdowns and 1 for every other). The decoder turns it back exactly.
  - The listed countdowns: the agent's 20 (`body.jump_cooldown_remaining`; `vitals.spawn_hold_remaining_ns`, `vitals.overcharge_remaining_ns`; `slots.cooldown_remaining[6]`, `slots.magazine_reload_remaining[6]`; `arm.cooldown_remaining`, `arm.refill_remaining_ns`; `grapple.remaining_ns`; `melee.swing_remaining_ns`, `melee.cooldown_remaining`), the deployable's 2 (`mine_arm_remaining_ns`, `fire_cooldown_remaining_ns`) and the flag's `return_remaining_ns`.
  - `GameHost` adds the bit to every network snapshot.
- Out:
  - Count-up timers (`arm.charge_ns`, `slots.spin_ns`, `look.laser_warmup_ns`): they sit at a cap or at 0 most of the time and change only while ramping; as "start ticks" they would change every tick at the cap. They stay raw.
  - Projectile `armed_remaining_ns`: a projectile record changes every tick anyway (position); the transport plan takes projectiles out of snapshots.
  - Shield regen and energy: continuous, not countdowns.
  - Any change to the sim, to `WorldState` or to bytes written without the bit. The sim-wide "countdowns to deadlines" refactor stays a later, optional series (code clarity only; its wire gain is this plan's).
  - Facts-as-events and the client fold of remote timers: dropped from the series by the developer.

## Current state

- Every listed countdown is written with `putNanos`/`putI64` as an i64 of nanoseconds (`src/unbound/sync/serialization.cpp`): agent body `:629`, vitals `:655-656`, slots `:678`, `:680`, arm `:696`, `:700`, grapple `:722`, melee `:758-759`; deployable `:934`, `:941`; flag `:1040`. `putSlots` writes `slots.current` first (`:676`).
- Decode range checks today: `checkedNonNegativeNanos` for jump cooldown, spawn hold, overcharge (`:646`, `:665-666`) and the flag return (`:1052`); `checkedGrappleRemainingNs` (`:746`); negative mine arm and fire cooldown rejected (`:984-987`, `:1010-1012`). Slot, magazine, arm and melee countdowns are read unchecked (`getNanos`).
- How each countdown moves, per tick (`dt` = `k_physics_tick_ns` = 10 ms):
  - Down by `dt`, floored at 0: jump cooldown (`physics/physics_world.cpp:859-860`), melee swing and cooldown (`:1468-1471`), overcharge (`:1947-1948`), arm cooldown (`stepArm`, `:448`), arm refill while running (`:1716-1730`), grapple while flying or retracting (`:1962-1963`), spawn hold down to its floor (`:2016-2017`; the floor is one tick while `hold_until_release` holds), mine arm (`physics/deployable_step.cpp:282-283`), turret fire cooldown (`:374-375`), flag return while dropped (`physics/flag_step.cpp:105-106`).
  - Slot cooldowns: down by `dt` for the slot that is current after the tick and by `dt / 2` for every other slot, floored at 0 (`physics_world.cpp:1530-1540`). Magazine reloads: the same rates (`stepMagazine`, `:477-485`, called with `equipped = i == new_current_slot`, `:1564`). `dt / 2` is exactly 5 ms.
  - Raised by events: a fire, swing, throw, jump, reload, switch, shock hit or dash sets a countdown, always as `max(current, X − lag)` or a fresh positive value (`:985`, `:1488-1490`, `:1587-1592`, `:1641-1643`, `:1815`, `:1938-1943`, `:421-422`). So a sim-produced countdown is never negative.
- `k_snapshot_format_version = 75`; the kernel identity hash is taken over `k_full | k_loadouts` (`physics/kernel_identity_test.cc:400`).
- After net-4, `GameHost` builds every network snapshot from one mask constant in `game_host.cpp` (`k_network_sections`, today `k_per_viewer`), and both clients re-encode a decoded snapshot with its own decoded sections (`SnapshotBaselines::remember`).

## Design

### Rule

Written into `serialization.hpp`'s Doxygen (see the API sketch); the tester may pin it.

- `T` = the snapshot's tick in nanoseconds (`toNanos(state.tick)`).
- For a listed countdown with value `v` (ns) and multiplier `k`:
  - written value `w = 0` when `v == 0`, else `w = T + k × v`, in the same i64 field;
  - read value `v = 0` when `w == 0`, else `v = (w − T) / k`.
- `k = 2` for `slots.cooldown_remaining[i]` and `slots.magazine_reload_remaining[i]` with `i != slots.current` (the record's own `current`); `k = 1` for every other listed countdown.
- Why it is free in a delta: while a countdown runs at the rate the sim gives it, `T + k × v` does not change from tick to tick. It changes when the countdown is raised (a fire, a reload start), when it does not run (spawn hold at its one-tick floor, a carried flag's return timer, a slot that became current), and when it ends (`w` becomes 0). Each change costs one field once, like an event would, but heals through the acked-baseline delta with no reliable channel.
- Exactness: for `v > 0` and `T >= 0`, `w = T + k × v > T >= 0`, so `w != 0`, and the read gives `v` back. The decoder rejects anything the writer cannot produce.

### Decode checks (each throws `std::runtime_error`)

With `k_expiry_ticks`:
- a negative snapshot tick;
- a countdown with `w != 0` and `w <= T`;
- a half-rate countdown with `(w − T)` odd.

The existing range checks apply to the read value `v`.

### Version and hash

`k_snapshot_format_version` stays 75, and the kernel hash and replays are unchanged. Without the bit every byte is as before; only network snapshots set it; the wire has no protocol version (net-3, "Version and hash").

### Modules and files

- `src/unbound/sync/serialization.hpp/.cpp`: the bit, the write and read rule in the agent's body, vitals, slots, arm, grapple and melee helpers and in the deployable and flag records, and the decode checks. The record helpers need `T` and, for slots, the record's `current`: pass the snapshot tick down (or post-process the decoded record) as the coder prefers; the bytes are what the rule says.
- `src/unbound/server/game_host.cpp`: `k_network_sections` becomes `k_per_viewer | k_expiry_ticks`. `game_host.hpp`: the per-viewer Doxygen paragraph names both bits.
- No client change: `SnapshotBaselines` re-encodes with the decoded sections, so the bit carries through.

### Public API sketch

`src/unbound/sync/serialization.hpp`:

```cpp
enum class SnapshotSections : std::uint8_t {
    // ... k_agents_only .. k_per_viewer as before ...
    /// Countdowns as expiry ticks: each countdown serializeWorldState lists is written as 0 when
    /// it is 0, else as the tick (ns) it expires on. Only network snapshots set it.
    k_expiry_ticks = 0b1000000,
};
```

`serializeWorldState`'s Doxygen gains:

```cpp
/// With `k_expiry_ticks` in `sections`, with T = toNanos(state.tick), each of these countdowns
/// is written in its usual i64 field as w = 0 when its value v is 0, else w = T + k * v:
/// the agent's body.jump_cooldown_remaining, vitals.spawn_hold_remaining_ns,
/// vitals.overcharge_remaining_ns, every slots.cooldown_remaining[i], every
/// slots.magazine_reload_remaining[i], arm.cooldown_remaining, arm.refill_remaining_ns,
/// grapple.remaining_ns, melee.swing_remaining_ns, melee.cooldown_remaining; a deployable's
/// mine_arm_remaining_ns and fire_cooldown_remaining_ns; a flag's return_remaining_ns. k = 2 for
/// slots.cooldown_remaining[i] and slots.magazine_reload_remaining[i] with i != slots.current,
/// k = 1 for every other. Count-up timers (arm.charge_ns, slots.spin_ns, look.laser_warmup_ns)
/// and projectiles are written as without the bit. deserializeWorldState reads v = 0 for w = 0,
/// else v = (w - T) / k. Independent of k_per_viewer (either may be set alone).
/// \pre with k_expiry_ticks: state.tick >= 0, every listed countdown >= 0 and
///   T + 2 * v <= INT64_MAX (a sim-produced state meets all three).
```

`deserializeWorldState`'s `@throws` list gains: "with k_expiry_ticks, a negative tick, a countdown whose written value is non-zero and at most T, or a half-rate countdown whose written value minus T is odd".

`src/unbound/server/game_host.hpp`, net-4's per-viewer paragraph: "every network snapshot carries `SnapshotSections::k_per_viewer | k_expiry_ticks`".

### Blast radius

| Header | Target | Dependents (of 1121) |
|---|---|---|
| `sync/serialization.hpp` (one enum value, Doxygen) | `//src/unbound/sync:serialization` | 113 |
| `server/game_host.hpp` (Doxygen) | `//src/unbound/server:game_host` | 43 |

- Size: 4 files (`serialization.hpp/.cpp`, `game_host.hpp/.cpp`), two modules (sync, server), about 40-60 coder turns. The serialization step comes first; the host step is one constant and a Doxygen sentence.

### Derived data

- Snapshot version, kernel hash, replays: unchanged ("Version and hash").
- Wire: every network snapshot now has `k_expiry_ticks`; a build before this plan cannot read it.
- STATUS "Netcode and prediction" (snapshots bullet: countdowns as expiry ticks): orchestrator.
- `PLAN-runway.md`: the "countdowns to deadlines" follow-up loses its wire motive (planner, done in this session).

## Acceptance criteria

- Without `k_expiry_ticks`, serialized bytes are as before (every existing sync, replay and kernel identity test passes unchanged).
- For masks `k_full | k_expiry_ticks`, `k_agents_only | k_deployables | k_expiry_ticks` and `k_full | k_per_viewer | k_expiry_ticks` (owner set): `deserializeWorldState(serializeWorldState(s, m, nullptr, owner))` re-serialized without the bit equals `s` re-serialized the same way (with `viewedBy` applied when `k_per_viewer` is set), for worlds whose countdowns are 0, running, and at the half-rate slots.
- Constant while running: let S be a world at tick t, with countdowns `v` of at least 10 ticks each in every listed field (agent, deployable, flag), and S' the same world at tick t + n·dt (n = 1, 7) with every listed countdown `v − n·dt` (k = 1) or `v − n·dt/2` (k = 2). Then every agent, deployable and flag record of `snapshotRecords(S, m)` equals that of `snapshotRecords(S', m)` for `m` with the bit, and they differ without it.
- An idle countdown stays constant too: the relation above holds with `v = 0` in both S and S' for every listed field.
- `GameHost`: every network snapshot has `k_per_viewer` and `k_expiry_ticks`; net-4's `GameHost` tests pass unchanged (decoded worlds are exact).
- Stress probe (`bazel-bin/tests/stress/stress_harness --clients 32 --duration 15 --map maps/drop.fpsmap`) before and after the host step, same machine; both summary lines quoted in that step's commit message. No bound (the stress clients' running countdowns are mostly the jump cooldown).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

`serializeWorldState` / `snapshotRecords` / `deserializeWorldState` with `k_expiry_ticks`. Compare worlds by serializing without the bit:
- Round trip classes: every listed countdown 0; each listed countdown alone non-zero (one case per field, a deployable mine, a turret, a dropped flag); the current slot and a non-current slot with cooldown and magazine reload running; `slots.current` at 0 and at 5; tick 0 with running countdowns; a countdown of exactly 1 ns (k = 1) and 1 ns at a half-rate slot (written T + 2).
- Constant-while-running relation of the acceptance criteria, with `n = 1` and `n = 7`, for agents, deployables and flags; also with `k_per_viewer` and an owner.
- A change of `slots.current` between S and S' (same countdown values otherwise) changes the agent record (the multiplier follows `current`); this is expected, not a defect.
- Count-up timers and projectiles: the same bytes with and without the bit.
- Malformed (each throws `std::runtime_error`; build by patching a valid encoding's tick or countdown field): tick −1 with the bit; a countdown field set to T (non-zero, not above T); a countdown field set to 1 when T > 1; a non-current slot's cooldown field set to T + 3.
- Undefined, do not test: negative countdowns or a negative tick in the state passed to the writer.

`SnapshotBaselines` (no code change; behaviour through the new bit): a raw snapshot with `k_per_viewer | k_expiry_ticks` decoded and remembered is a base against which a delta with the same bits decodes exactly.

Smoke: net-4's end-to-end `GameHost` smoke passes, and in it at least one applied snapshot has an agent with a running slot cooldown (the client's agent fires).

Do not test: exact delta sizes, the stress numbers, internal helpers.

## Playtest steps

- P-NET-26 Countdowns on a joined client: machine A runs `./play --host` on `drop` with `bots = 4`; machine B joins over the LAN. On A, as each suit in turn, fire each weapon until its magazine reloads, switch slots while recovering, throw the arm item twice, swing the melee, grapple, jump, and take a shock hit (overcharge). Watch A from B, then spectate A from a third client if one is at hand.
  - Correct: recoil, reload, switch, throw, melee and hook animations of A on B start and run as before; B's own HUD bars and cooldowns behave as before; a dropped flag's return timer on B matches A's.
  - Wrong: an animation on B restarts or jumps at each snapshot, a magazine reads full while A is reloading, or B's own cooldown bars stutter.

## Sequencing

1. `sync/serialization.hpp/.cpp`: `k_expiry_ticks`, the write and read rule for the listed countdowns, the decode checks, the Doxygen. Rebuilds the 113 dependents once; `bazel test //src/unbound/sync/... //src/unbound/replay/... //src/unbound/physics:kernel_identity_test` green before going on.
2. Before editing the host, run the stress probe in the worktree (step 1 changes no wire bytes, so this is the "before") and keep its summary line. Then `game_host.cpp` (`k_network_sections`) and `game_host.hpp` (Doxygen). Run the probe again; quote both lines in the commit message.

Runs alone or beside a plan that edits neither `src/unbound/sync/` nor `server/game_host.*`.

## Out of scope / follow-ups

The series after this plan:
1. Transport: independent datagrams instead of fragments (26-10-26-03), projectiles out of snapshots, compact game events (106 bytes each today), raw snapshot sizes. To plan.
2. Remote extrapolation with carried controls (`carry-remote-presentation.md`). To plan.
3. Optional, later: the sim-wide countdowns-to-deadlines refactor, for code clarity only (17 timer fields in the old count, about 220 files, `state:agent` has 497 dependents).

Candidates noticed, not planned: count-up timers as start ticks while ramping (small, short phases); shield regen as "value at tick plus regen since" once its rule is confirmed to be a pure function of the last damage tick.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Rates from `physics_world.cpp:1530-1540` and `stepMagazine`; `dt / 2` = 5 ms exactly; the exactness argument in "Rule".)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (`k_network_sections` and `SnapshotBaselines` are net-2/net-4 contracts, not yet on `main`.)
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry; the gain is shown by the constant-record relation, and the stress probe is quoted.)
- [x] Playtest and issue IDs are free or exist (P-NET-24 and 25 are net-2's and net-4's; P-NET-26 next); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time). The sim is untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
