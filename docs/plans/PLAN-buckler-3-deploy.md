# PLAN-buckler-3-deploy: raising the buckler, its energy and the free right hand

Status: ready
Pair: normal (sim rules in five physics phases; every decision written down, but a cold coder must thread them through the authored-action paths)
Backlog source: none. The developer asked for it in the planning session; the draft, verbatim:

> Create a plan to add a new melee weapon: the buckler:
> - while holding melee the buckler deploys (200ms setup time)
> - player model holds forward the left hand holding a shield projector (grip that unfolds a round shape (half orb) covering the fist pointing forward in shield = effect color)
> - while buckler is deployed, an additional half-orb shield is drawn in front of ego (view direction)
> - it acts like the normal body shield (taking damage), but drains the energy bar of the wielder instead of their health. The factor is 2 energy for blocking 1 damage (tuning factor, may be too strong) plus a passive drain of 20 e per second and blocking e regen while active

Decisions taken with the developer in planning: the right-hand gun keeps firing and the utility arm keeps throwing while the buckler is up; the left hand is busy (no wrist laser, no two-handed reload: a side-arm reload drops the buckler); a hit the buckler absorbs completely is not body damage (no `last_damage` reset, no `DamageEvent`); at 0 energy the buckler collapses and a new deploy needs a fresh press; in first person the ego's dome is a faint effect-colour tint with a brighter rim (plan 5).
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler,"no dmg, but absorbs frontal dmg at cost of energy""; guidance/unbound - weapons - public summary.csv row "buckler,energy-based shield that can absorb some frontal damage at the cost of energy"; guidance/unbound - numbers - armors.csv rows "energy,1000,2000,4000" and "energy-regen [per s],500,750,1000". No deviation or under-playtest file touches these rows (`under-playtest-dash-energy.md` is about the dash cost only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 3 of 5. Series: 1 wire (`PLAN-buckler-1-wire.md`) -> 2 row (`PLAN-buckler-2-row.md`) -> **3 deploy** (this) -> 4 block (`PLAN-buckler-4-block.md`) -> 5 visuals (`PLAN-buckler-5-visuals.md`, draft).

## Goal

Raising the buckler costs what the draft says: 20 energy per second and no energy regen while it is up, and it falls when the pool is empty. It leaves the right hand free, so a buckler player shoots behind the shield, while the left hand cannot point the laser or work a side-arm reload. Blocking itself is plan 4. This plan makes the stance and its energy budget right first, so plan 4 only adds the damage path.

## Scope

- In: `kinematics/buckler.hpp` `bucklerUp`; the buckler deploy gate (energy above 0, left hand not reloading) on the deciding, late and in-time melee paths; the buckler does not lock fire or the arm; the energy regen line skipped while it was up at the start of the tick; the passive drain; the buckler retracts at 0 energy and when the left hand starts a reload; `leftHandBusy` while it is up; the hand fire gate refuses a weapon that fires no rounds (closes ISSUE 26-11-05-07, which the free right hand makes reachable on every melee-slot fire while the buckler is up).
- Out: blocking damage (plan 4); any drawing (plan 5); a deploy or collapse sound (the swing cue plays, as for the lance); bots using the buckler; HUD indicators.

## Current state

- After plans 1 and 2: `AgentMelee::deployed_at` (the latest hold-to-deploy commit's tick), `WeaponType::k_buckler` with `holdsToDeploy(k_buckler)` true, `unbound/game/buckler.hpp` (`k_buckler_setup`, `k_buckler_energy_per_hitpoint`, `k_buckler_drain_per_second`, `bucklerBlock`, `bucklerDrainSince`), and `speedLanceOut` keyed on the lance. The buckler deploys and retracts like the lance and locks the weapons while up.
- `src/unbound/physics/melee_step.cpp`: `melee_holds_to_deploy`; deciding commit on `melee_wants_to_swing && meleeGate(prev, decayed cooldown)`; late admission `!held && energy - *late_energy_spent >= energy_cost`; in-time admission `!held && meleeGate(withEnergy(...), cooldown after late swings)`; `new_melee_deployed = holds && (commits || (prev deployed && level))`; `locks_weapons = swing > 0 || deployed`.
- `src/unbound/physics/action_gate.hpp:51` `meleeGate(prev, decayed_melee_cooldown)` (cooldown <= 0 and START-of-tick energy >= `energy_cost`); only `melee_step.cpp` calls it. `FireGateInputs` (line 54) and `fireGate` (`action_gate.cpp:207`): no "fires rounds" input.
- `src/unbound/physics/hand_weapons.cpp` `takeFire`: the late path checks `weapon::projectile(w) != k_none`, the deciding and in-time paths call `fireGate(fire_gate)` without it (ISSUE 26-11-05-07, linked at `hand_weapons.hpp:146`). Reachable while the buckler is up with the melee slot current: the melee commit takes the press, nothing locks, the melee slot's cooldown can be 0.
- `src/unbound/physics/vitals_step.hpp` `stepEnergy`: step 3 adds regen unless `isOvercharged(prev)` or the wanted lock assist costs energy (`vitals_step.cpp:41`).
- `src/unbound/physics/physics_world.cpp` step(): `stepEnergy` (598) -> `new_energy`; `takeSlotSwitch`; `takeMelee` (606, pays swing costs out of `new_energy`); `decaySlotCooldowns`; `takeMagazines`; `takeFire`; `takeArm`; then `out` is assembled (`out.live.melee.*` at 690-694, the energy later in the same assembly).
- `unbound/kinematics/left_hand.hpp`: `leftHandBusy = speedLanceOut || swing > 0 || slotSwitchInProgress || leftHandReloading`, read by `laserWanted` (`kinematics/wrist_laser.hpp`). `leftHandReloading(state, now)`: the current slot's pistol with a magazine reload running, or the current slot's shotgun with its cooldown running (the break after every shot), never during a slot switch.
- `aimDirFromViewAngles` and the step's `now` as in plan 1. Energy pools 1000 / 2000 / 4000, regen 500 / 750 / 1000 per second (`suits.hpp`).
- KEYS.md line 28: melee "locks fire and throw for the swing; holds the speed lance out while held".

## Design

New leaf `unbound/kinematics/buckler.hpp`, target `//unbound/kinematics:buckler` (deps `//unbound/state:agent`, `//unbound/common:weapon`): `bucklerUp(state)`. Plan 4 adds the block predicates to the same header.

Sim rules, all in `//src/unbound/physics:sim`:

1. **Deploy gate** (`action_gate`): `bucklerDeployGate(prev, energy, now)` is true for every melee weapon but the buckler. For the buckler it is `energy > 0 && !leftHandReloading(prev, now)`. `meleeGate` gains `TickPoint now` and ANDs `bucklerDeployGate(prev, prev.live.vitals.energy, now)`. That covers the deciding and in-time paths, the in-time one through `withEnergy`. The late admission in `takeMelee` ANDs `bucklerDeployGate(prev, prev.live.vitals.energy - *late_energy_spent, now)`. One predicate serves every path, so the deciding and applied steps agree. A refused press is ignored, not queued (the existing rule).
2. **No weapon lock**: `locks_weapons = swing > 0 || (deployed && w != k_buckler)`. The arm reads the same flag, so throws stay free too.
3. **Regen block** (`stepEnergy` step 3): the regen line is also skipped when `bucklerUp(prev)`. The jet and lock drains are unchanged. The block reads the START-of-tick state, so the commit tick still regenerates, the tick on which `deployed` turns false does not, and the tick after it does.
4. **Passive drain** (step(), directly after `takeMelee`, before `decaySlotCooldowns`): when `melee.deployed`, the melee slot holds `k_buckler` and `melee.deployed_at` is set, with `e = now - *melee.deployed_at`: `new_energy = max(0, new_energy - (bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)))`. The commit tick drains 0. Over a raise of `T` seconds the total is `bucklerDrainSince(T)`, `20 * T` rounded down, for every suit. A late, back-dated commit is charged from the applying tick on; the lag ticks before it are not charged.
5. **Retract** (step(), once `out` is assembled): when `bucklerUp(out)` and (`out.live.vitals.energy == 0` or `leftHandReloading(out, now)`), set `out.live.melee.deployed = false`. `deployed_at` stays (plan 1). So the buckler falls on the tick the pool reaches 0 (drain, jets, a dash, the boom blaster's cost), on the tick a pistol magazine change starts, and on every shotgun shot (its break is a left-hand reload). A new raise needs a fresh press with the cooldown run out (700 ms from the last commit), energy above 0 and no reload running.
6. **Left hand busy**: `leftHandBusy` also returns true for `bucklerUp(state)`, so the wrist laser and its ballistic aim are off while the buckler is up (`laserWanted` reads it for every viewer). `//unbound/kinematics:left_hand` gains the dep `:buckler`.
7. **Fire gate** (ISSUE 26-11-05-07): `FireGateInputs::fires_rounds` (default true), set by `takeFire` to `weapon::projectile(w) != k_none` for the current slot's weapon. `fireGate` requires it. The deciding and in-time paths then refuse what the late path already refuses. Delete `docs/issues/low-26-11-05-07-hand-fire-gate-admits-the-melee-weapon.md` and the `\todo` on `takeFire`.

No new package edge (physics -> kinematics -> state/common exist). No wire change (`deployed_at` is from plan 1). Clients predict their own agent through the same `step()`, so no client mirror is needed. KEYS.md line 28 (orchestrator): "...; holds the speed lance out or the buckler up while held".

Numbers: setup, cost and drain from `game/buckler.hpp` (draft); cooldown from the row (plan 2). Drain against regen: a light suit regenerates 500 per second when lowered, so 20 per second costs it 1000 energy only after 50 s up; the regen block is the real cost. That is the draft's intent ("blocking e regen while active").

### Public API sketch

```cpp
// unbound/kinematics/buckler.hpp
// Whether an agent's buckler is up: the one definition the sim, the left-hand rule and the
// drawing share. Pure functions of the state.

/// \brief Whether `state`'s buckler is up: `state.live.melee.deployed` and the melee slot's
///   weapon is `k_buckler`. Setup included (see `bucklerBlocking` for when it blocks). False for
///   every other melee weapon, whatever `deployed` says. Pure.
[[nodiscard]] bool bucklerUp(PlayerState const& state);

// src/unbound/physics/action_gate.hpp
/// \brief The buckler's deploy gate: true when the melee slot's weapon is not `k_buckler`;
///   for the buckler, `energy > 0 && !leftHandReloading(prev, now)`
///   (kinematics/left_hand.hpp), with `energy` the START-of-tick pool less what this tick's late
///   actions already spent.
/// \detail ANDed into `meleeGate` and into `takeMelee`'s late admission, so a buckler is never
///   raised from an empty pool or during a side-arm magazine change or shotgun break. Pure.
[[nodiscard]] bool bucklerDeployGate(PlayerState const& prev, std::int32_t energy, TickPoint now);

/// \brief The melee gate: the melee cooldown, already decayed by this tick, is at or below 0, the
///   START-of-tick energy covers the melee weapon's `energy_cost` (0 for the blade), and
///   `bucklerDeployGate(prev, prev.live.vitals.energy, now)`.
[[nodiscard]] bool meleeGate(PlayerState const& prev, NanosecondI64 decayed_melee_cooldown,
                             TickPoint now);

struct FireGateInputs {
    // ... unchanged fields ...
    /// The slot's weapon fires rounds (`weapon::projectile(w) != k_none`); false for an empty
    /// slot and every melee weapon.
    bool fires_rounds = true;
};
/// \brief The fire gate: not melee-locked, not an overcharge-blocked arm slot, cooldown at or
///   below 0, railgun ammo, magazine can fire, spun up, the energy covering the shot, and the
///   weapon firing rounds (`fires_rounds`).
[[nodiscard]] bool fireGate(FireGateInputs const& inputs);

// src/unbound/physics/melee_step.hpp  (takeMelee's \detail gains)
///   Buckler: every commit path also needs `bucklerDeployGate` (through `meleeGate` on the deciding
///   and in-time paths; with the START-of-tick energy less `*late_energy_spent` on the late
///   path). `locks_weapons` is `swing > 0 || (deployed && w != k_buckler)`: a raised buckler
///   locks neither the hand's fire nor the arm.

// src/unbound/physics/vitals_step.hpp  (stepEnergy's step 3 gains)
///   ... regen is added unless `isOvercharged(prev)`, `bucklerUp(prev)` (kinematics/buckler.hpp)
///   or the lock cost of `lock_assist_wanted` is positive ...

// src/unbound/physics/physics_world.hpp  (step()'s \detail gains, in its phase list)
///   Buckler: after the melee phase, while the melee slot's `k_buckler` is deployed, the passive
///   drain `bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)` (game/buckler.hpp,
///   `e = now - deployed_at`) leaves the pool, floored at 0. After the step, a buckler that is up
///   retracts (`deployed` false) when the pool is 0 or `leftHandReloading(out, now)`.

// unbound/kinematics/left_hand.hpp
/// \brief Whether `state`'s left hand is busy at `now` and cannot point the wrist laser:
///   `speedLanceOut(state)` OR `bucklerUp(state)` OR `state.live.melee.swing_remaining_ns > 0` OR
///   `slotSwitchInProgress(state, now)` OR `leftHandReloading(state, now)`.
[[nodiscard]] inline bool leftHandBusy(PlayerState const& state, TickPoint now);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/kinematics/buckler.hpp` | `//unbound/kinematics:buckler` (new) | 0 before this plan |
| `unbound/kinematics/left_hand.hpp` | `//unbound/kinematics:left_hand` | 328 |
| `action_gate.hpp`, `melee_step.hpp`, `hand_weapons.hpp`, `vitals_step.hpp` | `//src/unbound/physics:sim` | 232 |
| `physics_world.hpp` (doc) | `//src/unbound/physics:types` | 240 |

`left_hand.hpp` is a one-line rule change plus a doc in its own commit. Size: 14 files (`kinematics/buckler.hpp`, `kinematics/BUILD.bazel`, `left_hand.hpp`, `action_gate.hpp/.cpp`, `melee_step.hpp/.cpp`, `hand_weapons.hpp/.cpp`, `vitals_step.hpp/.cpp`, `physics_world.hpp/.cpp`, `physics/BUILD.bazel`) plus the issue file and existing tests that call `meleeGate`. 2 modules (kinematics, physics), about 90 coder turns.

### Derived data

- Kernel identity hash: re-pin only if it moves (the fire-gate fix changes a tick only where the scenario fires with a no-round weapon current), with the reason in the commit message.
- Snapshot version: unchanged (no field added).
- STATUS weapons line, KEYS line 28, MAP `kinematics` list (orchestrator).

## Acceptance criteria

Each holds for light, medium and heavy alike.

- On every tick after the commit tick, while the buckler stays up and there are no jets, dashes or shots, the pool changes by exactly minus that tick's drain step of `bucklerDrainSince`, and never by the suit's regen. The commit tick itself still regenerates (step 3 reads `prev`).
- Regen resumes on the tick after the one on which `deployed` turns false.
- A melee press with the pool at 0, or while `leftHandReloading`, does not raise the buckler; with energy above 0, the cooldown run out and no reload running, it does.
- While the buckler is up, the current hand weapon fires on its own gate, and the arm throws on its own gate.
- The buckler retracts on the tick the pool reaches 0, on the tick a pistol magazine change starts, and on a shotgun shot.
- `leftHandBusy` is true while the buckler is up, so `laserWanted` is false.
- With the melee slot current and fire pressed or held, no `k_fire` action is recorded and no round spawns, buckler or sword (ISSUE 26-11-05-07 closed: its file and its `\todo` link are gone).
- `takeMelee`'s deciding, late and in-time paths refuse a buckler deploy on the same inputs (one predicate, `bucklerDeployGate`).
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `bucklerUp`: deployed buckler true; undeployed buckler false; deployed lance false; a sword state with `deployed` forced true false.
- `bucklerDeployGate`: non-buckler melee weapon true at energy 0; buckler at energy 0 false, at 1 true; buckler with the current pistol slot's `magazine_reload_remaining > 0` false; with the current shotgun slot's cooldown > 0 false; the same pistol timer on a non-current slot true; during a slot switch (`slotSwitchInProgress`) true.
- `meleeGate`: as before for the sword and the shock baton (their tests updated for `now`); a buckler with the cooldown out and energy 0 false.
- `takeMelee` (buckler): deciding press with energy 0 does not commit (`commits` false, `deployed` false, cooldown unchanged); with energy above 0 it commits and `locks_weapons` is false on the commit tick and on held ticks. A late action admitted with energy above 0 but refused when `prev.energy - *late_energy_spent` is 0. Lance and sword: `locks_weapons` unchanged from today.
- `fireGate`/`takeFire`: `fires_rounds` false refuses on the deciding and in-time paths; a current melee slot with fire pressed records no fire (`requested` false, `fired_weapon` `k_none`); a disc slot with the buckler up fires.
- `stepEnergy`: from a pool below full and not jetting, `bucklerUp(prev)` gives exactly the pool after the dash cost (no regen); the same state with the buckler down regenerates; jetting with the buckler up drains as jetting alone does.
- `leftHandBusy`: true for a raised buckler with nothing else busy; false for the lowered one.
- step() (through `stepWorld` on `testing::flatFloor`, one agent per suit, pool set to half its maximum):
  - Raise at T and hold for 300 ticks: the pool at T + n equals the pool at T minus `bucklerDrainSince(n ticks)`, for every n in 0..300. The same run without the buckler ends above its start.
  - Pool set so the drain empties it: on the first tick it reads 0, `deployed` is false; holding the key on does not raise it again; a fresh press once the pool is above 0 does.
  - Current pistol slot, buckler up, fire until the magazine is empty: the tick the reload starts, `deployed` is false.
  - Current shotgun slot, buckler up, one shot: `deployed` false that tick.
  - Current disc slot, buckler up, fire: a disc spawns and `deployed` stays true.
- Smoke: two agents on `testing::flatFloor`, one raises the buckler and fires its disc launcher at the other for 2 s while holding melee: discs spawn on their cooldown, after the commit tick the wielder's pool never rises, and the buckler stays up while the pool lasts. The target takes damage as usual (blocking is plan 4).
- Do not test: the drain, setup, cost or cooldown literals (read them from `game/buckler.hpp` and the row), the exact tick of a regen value, internal locals of step().

## Playtest steps

- `P-WPN-68` Buckler stance (`testbed`, `bots 1`, tdm, 3D; each suit; loadout melee Buckler, weapon 1 disc, side arm pistol):
  - Hold melee: the energy bar stops refilling and creeps down (2 % of the bar per second on the light, 1 % on the medium, 0.5 % on the heavy). Release: it refills again at once. Wrong: it keeps refilling while held, or drops fast.
  - Hold melee and fire the disc: discs leave as usual. Wrong: no fire while held (the lock from plan 2 left in).
  - Hold melee and press the laser key: no laser. Release melee: the laser warms up.
  - Hold melee, switch to the pistol and empty it: at the reload the buckler drops, and holding melee does not raise it again; press melee again once the reload ends. Shotgun: each shot drops it.
  - Jet with melee held until the bar is empty: the buckler drops at 0. Wrong: it stays up at 0 or comes back while the key is held.

## Sequencing

1. `kinematics/buckler.hpp` + BUILD target; `left_hand.hpp` `leftHandBusy` and its dep (own commit). `bazel build --config=quiet //...`.
2. `action_gate`: `bucklerDeployGate`, `meleeGate(…, now)`, `FireGateInputs::fires_rounds` and `fireGate`; `hand_weapons.cpp` sets `fires_rounds`; `melee_step` late admission, `meleeGate` calls and `locks_weapons`; existing `meleeGate`/`takeMelee` tests follow the new parameter; issue file and `\todo` removed. Build, `bazel test --config=quiet //src/unbound/physics/...`.
3. `vitals_step` regen block; step() drain and retract; `physics_world.hpp` doc. `tools/run_tests.sh`; re-pin the kernel hash only if it moved, naming why.

Needs plans 1 and 2 landed. Plan 4 needs this plan's `kinematics:buckler`. Disjoint from plans outside `physics:sim`, `kinematics:left_hand` and `kinematics/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry; the drain arithmetic is integer and checked against its own examples.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`kinematics:buckler` reaches no kinematics target; `left_hand` -> `buckler`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
