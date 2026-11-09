# PLAN-buckler-shot-drop: a shot or a throw drops the raised buckler

Status: ready
Pair: normal
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler balance: automatically disable when shooting; with normal redeploy delay after shot fired")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler,"no dmg, but absorbs frontal dmg at cost of energy""; guidance/unbound - weapons - public summary.csv row "buckler,energy-based shield that can absorb some frontal damage at the cost of energy". No `guidance/deviation-*.md` or `under-playtest-*.md` touches the buckler.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today a raised buckler lets its wielder fire every gun and throw every arm item while blocking frontal damage, so a wielder can turtle and shoot at once. From now on, every round fired and every arm release drops the buckler. Raising it again takes a fresh press once the buckler's normal 700 ms melee cooldown has run from that shot. Blocking and shooting become a choice, and the buckler stays a defensive tool, as the concept row ("no dmg, but absorbs frontal dmg") intends.

## Scope

- In: on every tick on which the agent's buckler is deployed and the agent fires a round or releases an arm item, the buckler retracts and the melee cooldown restarts at the buckler's cooldown. What counts:
  - any round `takeFire` fires, from any slot (hand slots and the arm-weapon slot), late or in time;
  - any arm release (`takeArm`'s `releases`: grenade, mine, protector or marker turret, flag);
  - a grapple cast (`launches_grapple`).
- In: the rule holds during the setup too (`bucklerUp`, not only `bucklerBlocking`), and on the commit tick itself.
- Out: auto re-raise while the key is held. Decided with the developer: the sim's press-only deploy rule stays.
- Out: any change to the speed lance, to swung melee weapons, or to the existing empty-pool and left-hand-reload retracts.
- Out: the melee toggle input option (PLAN-melee-toggle) and block feedback (PLAN-buckler-block-event and its follow-ups).
- Out: the info card, booth sign and browser lines (`game/loadout_stats.hpp`). See follow-ups.

## Current state

- `src/unbound/physics/melee_step.hpp` `takeMelee` returns `MeleeTick` (`deployed`, `deployed_at`, `cooldown`, `locks_weapons`, ...). A hold-to-deploy weapon commits only on a press edge (`melee_pressed`, or `fire_pressed` with the melee slot current) once the decayed cooldown is at or below 0. The level `melee_held || (fire_held && current_slot == k_melee)` only keeps it out. Its Doxygen says: "A held key never re-deploys by itself: the next deploy needs a new press after the cooldown." `locks_weapons` is false for a deployed buckler, so the hand fires and the arm throws under it.
- `meleeCooldown(w)` (`unbound/common/weapon/melee_table.hpp`) is `weapon::describe(meleeWeapon(w)).cooldown`. For `k_buckler` that is the 700 ms row in `unbound/common/weapon/weapons.hpp` (`.cooldown = 700'000'000 * ns`). A commit sets `cooldown = meleeCooldown(w)`. Every call first decays the cooldown by one tick, floored at 0.
- `src/unbound/physics/physics_world.cpp` `step()` runs, in order: `takeMelee` → the buckler drain (its `// ISSUE 26-11-07-02` comment) → `decaySlotCooldowns` → `takeMagazines` → `takeFire` (gets `melee.locks_weapons`) → `refillPouch` → `takeArm` (gets `melee.locks_weapons`). It writes `out.live.melee.{swing_remaining_ns, cooldown_remaining, swing_yaw, swing_pitch, deployed, deployed_at}` from `melee`. Then it retracts a buckler that is up (`deployed = false`, `deployed_at` kept) when `out.live.vitals.energy == 0 || leftHandReloading(out, now)`.
- `FireTick::fired_weapon` (`src/unbound/physics/hand_weapons.hpp`) is "The last weapon fired this tick (late or in time); `k_none` when none". `ArmStep::releases` (`src/unbound/physics/arm_step.hpp`) is "The thrown object leaves the hand this tick". `ArmStep::launches_grapple` is a late or in-time launch with `item == k_grapple`. Both are set on deciding and applied steps.
- The shotgun shot drops the buckler today only through `leftHandReloading` (`unbound/kinematics/left_hand.hpp`: the shotgun break after every shot). The pistol magazine change drops it the same way.
- Tests whose premise this plan reverses, in `src/unbound/physics/buckler_step_test.cc`:
  - `ADiscLauncherFiresUnderTheRaisedBucklerAndItStaysUp`;
  - `BucklerSmokeTest.DiscsFlyOnTheirCooldownThePoolOnlyFallsAndTheTargetIsHit`. Its `duel()` raises on tick 0 and presses fire every tick, and it asserts the buckler stays up while the pool is above 0.
- `docs/issues/nit-26-11-07-02-buckler-throw-and-late-drain-untested.md` item (a) ("The arm throws on its own gate while the buckler is up ... no test") becomes "a throw drops it". This plan's throw test covers it. Item (b) stays open.
- STATUS.md, weapons bullet: "while up the gun fires and the arm throws ... it drops at 0 energy, at a pistol magazine change and at every shotgun shot". PLAYTEST P-WPN-68: "Hold melee and fire the disc: discs leave as usual". The orchestrator rewrites both at merge.

## Design

- Module: `physics` only (`:sim` for the new function, `physics_world.cpp` for the call, the `physics_world.hpp` step() Doxygen). No new dependency edge.
- New pure function `bucklerAfterShot` in `melee_step.hpp`/`.cpp`, beside `takeMelee`, which owns `MeleeTick`.
- `step()` change. After `takeArm`, compute
  `MeleeTick const melee_out = bucklerAfterShot(melee, prev.spawn.loadout.weapons[k_melee], fire.fired_weapon != weapon::WeaponType::k_none || arm.releases || arm.launches_grapple);`
  and write every `out.live.melee.*` field from `melee_out` instead of `melee`. `takeFire` and `takeArm` keep receiving `melee.locks_weapons` (unchanged: the buckler locks nothing). The end-of-step retract (empty pool, reload) stays as it is and runs after.
- Timing. The drop and the cooldown take effect on the tick `step()` takes the shot or throw. For a late (back-dated) action that is the applying tick, with no back-dating by its lag. A late deploy press is admitted without a cooldown check (`takeMelee`'s late path), so client and server never disagree about a re-raise the client authored. Known and accepted: on the server, a late shot's drop lands its lag later than on the shooter's client.
- Energy. The tick's passive drain has already run when the drop happens, so the drop tick pays its drain. A drop never refunds or costs energy.
- Earliest re-raise. Write `C = meleeCooldown(k_buckler)` and `n = C / k_physics_tick` (70 ticks). If a shot drops the buckler on tick `T`, the decayed cooldown reaches 0 on tick `T + n`. So a press on tick `T + n` raises it and a press on tick `T + n - 1` is refused. It blocks again from tick `T + n + k_buckler_setup / k_physics_tick` (90 ticks, 900 ms after the shot). That is the cooldown on the drop tick; a running cooldown that is already longer is kept (the `max`).
- Numbers: `C` is the buckler's weapon-row cooldown (700 ms, `weapons.hpp`). The developer chose it as the "normal redeploy delay". No new constant.
- Snapshot, wire, config, keys: none. The rule reads and writes existing fields (`deployed`, `cooldown_remaining`).

### Public API sketch

```cpp
// src/unbound/physics/melee_step.hpp

/// \brief The melee after this tick's shots and throws: a raised buckler falls when its wielder
///   fires or throws.
/// \detail Returns `melee` unchanged unless all three hold: `melee_weapon == k_buckler`,
///   `melee.deployed`, and `shot_or_throw`. Then the result has `deployed == false` and
///   `cooldown == max(melee.cooldown, meleeCooldown(k_buckler))` (melee_table.hpp); every other
///   field (`deployed_at`, `swing`, `swing_yaw`, `swing_pitch`, `swings`, `commits`,
///   `locks_weapons`) is `melee`'s. A buckler that is not deployed, the speed lance, every swung
///   weapon and `shot_or_throw == false` leave `melee` as it is, cooldown included.
///   step() passes `melee_weapon = prev.spawn.loadout.weapons[k_melee]` and `shot_or_throw` as
///   follows: `takeFire` fired a round this tick (`fired_weapon != k_none`: any slot, the arm-weapon
///   slot included, late or in time), OR `takeArm` released an arm item (`releases`: a grenade,
///   mine, turret or flag leaves the hand), OR cast the grapple (`launches_grapple`). The cooldown
///   counts from the tick step() applies the shot, also for a late one. Since a deploy needs a
///   fresh press once the decayed cooldown is at or below 0 (`takeMelee`), a buckler dropped on
///   tick `T` can be raised by a press on tick `T + meleeCooldown(k_buckler) / k_physics_tick`
///   at the earliest; a held key never raises it again. Pure.
[[nodiscard]] MeleeTick bucklerAfterShot(MeleeTick const& melee, weapon::WeaponType melee_weapon,
                                         bool shot_or_throw);
```

Doxygen edits to existing declarations (wording the coder adapts, content fixed):
- `takeMelee`: after "step() retracts the buckler at an empty pool or a left-hand reload", add "and `bucklerAfterShot` retracts it on a tick its wielder fires or throws".
- `step()` in `physics_world.hpp`, Buckler paragraph: after the passive drain sentence, add "After `takeFire` and `takeArm`, `bucklerAfterShot` (melee_step.hpp) retracts a deployed buckler on a tick a round is fired or an arm item released or the grapple cast, and restarts the melee cooldown at `meleeCooldown(k_buckler)`; the drain of that tick is still paid."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/physics/melee_step.hpp` | `//src/unbound/physics:sim` | 241 |
| `src/unbound/physics/physics_world.hpp` (Doxygen only) | `//src/unbound/physics:types` | 249 |

Of 1263 targets in the tree. No tree-wide header. Size: 5 files: `melee_step.hpp`, `melee_step.cpp`, `physics_world.cpp`, `physics_world.hpp`, and `buckler_step_test.cc` (two tests rewritten). One module, about 40 coder turns.

### Derived data

- Kernel identity hash (`src/unbound/physics/kernel_identity_test.cc`): unchanged. The scenario never names `k_buckler`, so no buckler is ever deployed in it. If the hash moves, the change leaked beyond the buckler and is wrong.
- Snapshot version, wire, replays, hold tables, layouts, maps: none. No serialized field changes.

## Acceptance criteria

- `bucklerAfterShot` is declared in `src/unbound/physics/melee_step.hpp` with the Doxygen above. `step()` calls it after `takeArm` and writes `out.live.melee` from its result.
- For every suit: a deployed buckler is not deployed after a tick on which a hand weapon fires a round (`stepWorld`). The same holds for a single-shot weapon (disc launcher), an automatic one (chaingun, on the tick its first round leaves) and a side arm (pistol). On that tick `melee.cooldown_remaining == meleeCooldown(k_buckler)`.
- For every suit: a shot from the arm-weapon slot drops a deployed buckler, a grenade throw's release tick drops it, and so does a grapple cast.
- After a shot drop on tick `T`, holding the melee key never raises it again. A fresh press on tick `T + n - 1` (`n = meleeCooldown(k_buckler) / k_physics_tick`) is refused. A fresh press on tick `T + n` raises it, with `deployed_at` on that tick.
- A shot with the buckler down leaves `cooldown_remaining` as `takeMelee` decayed it. A shot with the speed lance's or a sword's melee in the slot changes nothing in `melee`.
- `deployed_at` after a shot drop equals its value before.
- `kernel_identity_test` passes with `k_kernel_identity_hash` unedited.
- The two tests named in "Current state" are rewritten to the new rule and listed in the coder's report.

## Test contract

`bucklerAfterShot(melee, w, shot_or_throw)`, pure, built from a hand-made `MeleeTick`:
- Classes:
  - `w == k_buckler`, `deployed`, shot: `deployed` false; cooldown = max(input, buckler cooldown), checked both with an input cooldown below and one above `meleeCooldown(k_buckler)`. All other fields equal the input.
  - `w == k_buckler`, `deployed`, no shot: identical to input.
  - `w == k_buckler`, not deployed, shot: identical to input (cooldown too).
  - `w` = `k_speed_lance` deployed with a shot, `k_sword` with a shot, `k_shock_baton`: identical to input.
- No precondition: every input is defined.

Through `stepWorld` (the entry point the app uses), on a flat floor, for every suit in `suit::k_suits`:
- Raise (melee press), then fire on a later tick:
  - disc launcher: drops on the fire tick, and the round exists that tick;
  - chaingun held: drops on the tick its first round leaves, not before;
  - pistol: drops on the first shot, before any magazine change.
- An arm-weapon loadout (`arm.item == ArmItem::k_weapon`, a weapon in the arm slot), arm slot current: raise, then fire. Drops on the fire tick.
- Raise, then throw a grenade (throw key held until the release): drops on the release tick, not on the commit tick. Grapple loadout: drops on the cast tick. This closes item (a) of ISSUE 26-11-07-02.
- Raise and fire on the same tick as the commit: not deployed after that tick.
- Re-raise timing after a drop on tick `T`, with `n` as above (a relation, not a literal):
  - melee held throughout, no new press: never deployed again;
  - a fresh press on `T + n - 1`: refused;
  - a fresh press on `T + n`: deployed.
- With the buckler down, a shot leaves `cooldown_remaining` at its decayed value (0 long after the last commit).
- Pool, disc launcher (no fire energy cost), standing, not jetting: on the drop tick the pool falls by exactly that tick's passive drain, `bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)` with `e = now - deployed_at`. Regen does not run that tick, because `prev` was up. The drop neither refunds nor costs.

Smoke scenario (rewrites `BucklerSmokeTest`). Setup: a medium wielder with a disc launcher, a heavy target 8 m ahead on the other team. Melee is held from tick 0 and pressed on tick 0. Fire is pressed every tick. Expected:
- the first disc leaves on the same tick as without the buckler;
- the buckler is down from that tick on, for the rest of the run;
- the pool, which only fell while the buckler was up, rises again after the drop (regen resumes);
- the target takes damage.

Do not test: the 700 ms or 70-tick literal (use `meleeCooldown(k_buckler)` and `k_physics_tick`), the drain amounts, internal ordering of `step()` beyond what the outputs show.

Tests the coder rewrites, listed in its report:
- `ADiscLauncherFiresUnderTheRaisedBucklerAndItStaysUp` becomes "fires and drops";
- `BucklerSmokeTest`, to the smoke above.

## Playtest steps

P-WPN-72 Buckler drops on fire (`./play`, `testbed`, `bots 1`, tdm, 3D; loadout melee Buckler, weapon 1 disc launcher, weapon 2 chaingun, side arm pistol, arm grenade; each suit).
- Hold melee (E), then click fire. Correct: the disc leaves, and the buckler (left fist out, dome) drops on that shot; the energy bar starts refilling.
- Keep E held. Correct: it stays down.
- Release E and press it again right away. Correct: nothing happens.
- Press again about a second later. Correct: it rises.
- Chaingun: raise, then hold fire. Correct: it drops when the first round leaves, not at spin-up.
- Grenade: raise, then throw. Correct: it drops when the grenade leaves the hand.
- Wrong: the buckler stays up while firing; it comes back while E is held; a press more than a second after the shot does nothing.
- Over-corrected: the buckler drops on a slot switch or a reload start with no shot (the pistol reload drop is old behaviour and still right).
- Judge for the developer: does 0.7 s plus the 0.2 s setup feel right as the redeploy delay after a shot?

## Sequencing

1. `melee_step.hpp`/`.cpp`: declare and define `bucklerAfterShot` with its Doxygen; extend `takeMelee`'s Doxygen. Builds, with no caller yet.
2. `physics_world.cpp`: call it after `takeArm` and write `out.live.melee` from the result. Extend the step() Doxygen in `physics_world.hpp`. Rewrite the two tests in `buckler_step_test.cc` to the new rule, keeping their intent where it still holds. `tools/run_tests.sh` green.

Disjoint from PLAN-melee-toggle (input, shell, config, app). Shares `src/unbound/physics/` with PLAN-buckler-block-event, but not its files (`buckler_block.*`, `projectile.*`, `explosion.*`, `shockwave.*`, `world_step.cpp`), so the two can run in parallel.

## Out of scope / follow-ups

- The buckler's info card, booth sign and browser panel (`game/loadout_stats.hpp` `k_buckler` lines, P-WPN-67) could add "drops when you fire or throw". That is a backlog item for the developer, not this plan.
- Auto re-raise while held was weighed and rejected. It would need a new `PlayerState` field (snapshot version and kernel hash) to tell a shot drop from an empty-pool drop.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (a pure rule on existing fields).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
