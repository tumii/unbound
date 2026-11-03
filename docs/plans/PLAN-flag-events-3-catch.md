# PLAN-flag-events-3-catch: a flying flag can be caught, or intercepted by its own team

Status: ready (after PLAN-flag-events-1-origin merges, which defines `FlagEventOrigin::k_air` and its match-event `detail`; best after PLAN-flag-events-2-wording too, so the lines read "caught" and "intercepted" from the first catch)
Pair: normal (a new rule in the sim's flag touch pass; simulation behaviour and the kernel hash change, no wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-09-20-21 (a), as the developer turned it (planning session):
- "if the flag did not hit the ground it should read 'caught' the flag".
- Asked whether to add catching, which the game does not have: "Yes, add catching".
- "add intercept for a return mid air".
- A pass is a teammate's catch of the thrower's throw; it is part 4's highlight, not this plan.
Planner decision (engineering), recorded here: the agent that launched a flying flag cannot catch it for `k_flag_owner_catch_grace_ns` (250 ms) after the launch. Every launch starts at that agent's own position (the throw origin, the conc-dropped carrier, the blast or grapple pull's owner), so without the grace a thrower would re-catch its own throw on the launch tick. After the grace the owner may catch it like anyone: a flag pulled in by one's own grapple, or a throw straight up that falls back. Death, overcharge and shock drops need no grace (the owner is dead or overcharged), but it applies to them the same way.
Concept sources: `guidance/unbound - gametypes.csv`, roughball section, row ",passing & flag-drag,""while holding this unique-flag, you have zero energy, meaning you cannot jet/dash/regenerate shields etc. flag is only passable ""away"" from its current score point (current holder's opponent base)""" (the design names flag passing). Roughball's own pass rules are not in this plan. No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A thrown, dropped or blasted flag in flight can be taken by a player who reaches it:
- an enemy of the flag catches it and carries it ("caught");
- a player of the flag's own team intercepts it, which returns it home ("intercepted").

Throwing to a teammate becomes a real play, which is the base for the longest-pass highlight (part 4).

## Scope

- In:
  - `resolveFlagTouches`: GRAB and RETURN also take a `k_flying` flag the agent touches, unless the agent launched it less than `k_flag_owner_catch_grace_ns` ago. The flag's projectile is removed. The event carries `origin` k_air.
  - The constant `k_flag_owner_catch_grace_ns` in `physics/flag_step.hpp`.
  - Doxygen of `resolveFlagTouches` and the kernel identity hash.
- Out:
  - The pass highlight (part 4).
  - The arm's reach animation toward a flying flag (`animation/arm_pose.hpp` reads `flagHandleable`, which stays home/dropped only).
  - Roughball's pass-direction rule.
  - Catch sounds.
  - `flagHandleable` itself (unchanged).
  - Any wire change: `k_air` -> `detail` 2 is part 1's.

## Current state

- `src/unbound/physics/flag_step.hpp`/`.cpp` (`//src/unbound/physics:sim`, 182 dependents):
  - `resolveFlagTouches(next, events_out)`: per agent (armor > 0, no spawn hold, not overcharged), at most one action, first match wins.
    - CAPTURE: own `k_home` flag while carrying.
    - GRAB: an enemy flag with `flagHandleable` (`k_home` or `k_dropped`) and `flagTouches` -> `k_carried`, holder, the arm becomes `k_flag`, `items_ready = 1`, charge/cooldown/refill zeroed. It also appends a `FlagPresentationSample{index, position before}` and emits `k_grabbed`.
    - RETURN: own `k_dropped` flag -> `k_home` at the stand, `k_returned`.
    - The Doxygen says "A `k_flying` flag is never touched".
  - The flying flag is the projectile `flagProjectileId(flag_index, flag.live.launches)` in `next->projectiles`, created by `launchFlagProjectile(next, i, pole_base, velocity, owner, keep_return_timer)` with `spawn.owner = owner` and `spawn_timestamp = next->tick`.
  - Owners at each launch:
    - the thrower (`launchFlag`);
    - the dead or missing holder (`advanceFlags`);
    - the conc/in-place dropped carrier (`applyForcedFlagDrops`);
    - the overcharged carrier (`dropFlagsOfOverchargedCarriers`);
    - the blast's owner (`unearthPlantedFlags`);
    - the grapple puller (`grapple_step.cpp`).
  - `advanceFlags` mirrors a flying flag's `position` from its projectile (pole base = centre - radius in z) before `resolveFlagTouches` runs (`world_step.cpp`: drops, `advanceFlags`, `unearthPlantedFlags`, `resolveFlagTouches`).
  - The timer return (`decayReturnTimer`) erases the flag's projectile with `std::erase_if(*projectiles, … p.spawn.id == id)` before sending it home.
- `unbound/kinematics/flag.hpp`: `flagHandleable(flag, team)` (home or dropped); `flagTouches(flag, agent_position)` (`k_flag_grab_radius_mm` 1.5 m, `k_flag_grab_half_height_mm` 3 m around the pole base).
- After part 1: `FlagEvent::origin` with `FlagEventOrigin::k_air` ("a k_grabbed (caught) or an agent's k_returned (intercepted) of a flag that was k_flying"), and `stepMatch` maps it to `detail` 2 on `k_flag_taken` and `k_flag_returned`. After part 2 the client reads those as "caught" and "intercepted".
- The kernel identity hash is in `src/unbound/physics/kernel_identity_test.cc`.

## Design

- Module: `physics` only (`flag_step.hpp`/`.cpp`, `kernel_identity_test.cc`). No new target or dependency edge.
- Sim invariants: the rule reads only `*next` (agents, flags, projectiles, tick). It is pure and deterministic, the same on server and predicting client. Time is compared as `TickPoint` differences (`next->tick - spawn_timestamp`), never as summed timestamps.
- Wire: none. The kernel identity hash changes.
- Numbers: `k_flag_owner_catch_grace_ns = 250 ms`. Engineering choice: a conc-dropped flag leaves its carrier at 8 m/s (`k_flag_conc_speed_mm_s`) and clears the 1.5 m grab radius in under 190 ms, and a throw is faster. A grapple-pulled flag reaches its puller well after 250 ms.

### Public API sketch

`src/unbound/physics/flag_step.hpp`:

```cpp
/// \brief How long after a flag's launch its launcher (the flying flag projectile's
///   `spawn.owner`) cannot catch or intercept it: every launch starts at the launcher's own
///   position, so without it a thrower would re-catch its own throw on the launch tick.
inline constexpr NanosecondI64 k_flag_owner_catch_grace_ns = 250'000'000 * ns;
```

`resolveFlagTouches` Doxygen. GRAB, RETURN and the "never touched" sentence become:

```cpp
///   (2) GRAB -- an agent with `armCanHandleFlag(arm_item)` touching (`flagTouches`) a flag of
///   another team (team 0 is another team to every flag) that is `k_home`, `k_dropped`, or
///   `k_flying` and catchable by it carries it: `k_carried`, `holder`, the arm becomes `k_flag`
///   (`arm_weapon` is untouched), `arm.items_ready = 1`, charge/cooldown/refill zeroed
///   (`k_grabbed`, origin k_stand / k_ground / k_air); (3) RETURN -- an agent with
///   `armCanHandleFlag(arm_item)` touching a flag of its own team that is `k_dropped`, or
///   `k_flying` and catchable by it, returns it home (`k_returned` with `agent` set, origin
///   k_ground / k_air). A `k_flying` flag is catchable by an agent unless that agent is its flying
///   projectile's `spawn.owner` and `next->tick - spawn_timestamp` is under
///   `k_flag_owner_catch_grace_ns`. Taking a `k_flying` flag (catch or intercept) first erases its
///   projectile (`flagProjectileId(flag index, flag.live.launches)`) from `next->projectiles`,
///   resets its velocity and return timer, and is otherwise the GRAB or RETURN above; a GRAB of it
///   also appends the FlagPresentationSample. A flying flag with no projectile (inconsistent
///   state) is taken the same way, with nothing erased.
```

Implementation (not API):
- In the GRAB loop replace `flagHandleable(flag, team)` with `flagHandleable(flag, team) || (flag.live.phase == FlagPhase::k_flying && catchable)`. Do the same in the RETURN loop.
- Use one file-local helper `bool flyingFlagCatchable(WorldState const& next, std::size_t flag_index, std::uint64_t agent_id)` that finds the projectile by id and applies the grace. The RETURN loop iterates by reference today: switch it to an index loop so the helper and the id are available.
- Set the event's `origin` from the phase before the change: k_stand for `k_home`, k_ground for `k_dropped`, k_air for `k_flying`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/physics/flag_step.hpp` | `//src/unbound/physics:sim` | 182 |

Size: 3 files (`flag_step.hpp`, `flag_step.cpp`, `kernel_identity_test.cc` for the hash), one module, about 35 coder turns.

### Derived data

- The kernel identity hash, updated in the same commit.
- Tests that pin "a flying flag passes through agents untouched" for the touch pass are rewritten to the new rule. The projectile passes' own rule, "a flag round passes through every agent capsule" (`resolveProjectileCollisions`), stays: the catch happens in the touch pass, not the projectile pass.

## Acceptance criteria

1. An enemy of the flag, touching a `k_flying` flag, carries it the same tick: the flag is `k_carried`, the flag's projectile is gone, and a `k_grabbed` with origin k_air is emitted.
2. A player of the flag's own team, touching it in flight, returns it home the same tick: the projectile is gone, `k_returned` with origin k_air.
3. The launcher cannot catch or intercept its own flag for 250 ms after the launch, and can from then on. Every other agent can from the launch tick.
4. Overcharged, spawn-held, dead or arm-locked agents (`!armCanHandleFlag`) never catch. A flag that lands first is picked up as before (origin k_ground).
5. `k_flag_owner_catch_grace_ns` holds for every launch kind: throw, conc drop, death drop, overcharge drop, unearth and grapple pull.
6. `k_kernel_identity_hash` matches. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`resolveFlagTouches` (fixture worlds; build a flying flag with `launchFlagProjectile`, then place agents and step `next->tick`):
- An enemy inside the grab volume of a flying flag launched by someone else: caught. Assert the phase, holder, arm item `k_flag`, the projectile absent, the event and its origin, and the presentation sample.
- A teammate of the flag: intercepted. Assert `k_home` at the stand, no projectile, the event and its origin.
- The launcher at tick + grace - one tick: not caught. At tick + grace: caught.
- Another agent at the launch tick: caught.
- Two agents touching on the same tick: the lower agent index acts (vector order); the other gets nothing.
- An agent outside the grab volume: nothing.
- An overcharged agent: nothing.
- A flag that is `k_dropped`: origin k_ground (regression).
- A `k_home` grab: origin k_stand (regression).

Smoke through `stepWorld` (ctf fixture map): agent A (team 1) carries team 2's flag and throws it toward teammate B, who stands in its path within its flight. Step until B holds it:
- B is the holder, and no flag projectile is left;
- the step's events contain `k_thrown` by A and then `k_grabbed` by B with origin k_air;
- `stepMatch` on that step announces `k_flag_taken` with detail 2.

Do not test: the grace's exact value beyond its boundary ticks, throw speeds, flight paths.

## Playtest steps

- Pass and intercept: `./play --host` plus two joiners, `game_mode = ctf`, map `drop`; host and joiner A on team 1, joiner B on team 2.
  - The host grabs team 2's flag and throws it at A from about 10 m: A catches it in the air. The log reads "<A> caught the flag", and A carries it on.
  - The host throws again, this time across B's path: B intercepts it, the log reads "<B> intercepted the flag", and the flag is back on team 2's stand.
  - Throw straight up and stand still: you catch your own flag as it falls.
  - Check the lines at 1280x720 and 1920x1080.
  - Wrong: the flag flying through a player who touches it, a thrower re-catching its own throw instantly, a caught flag still drawn flying.

## Sequencing

1. `flag_step.hpp` (constant, Doxygen) and `flag_step.cpp` (the catch in GRAB and RETURN, the helper, origin k_air). Update `k_kernel_identity_hash` to the value `kernel_identity_test` reports. Commit.

After `PLAN-flag-events-1-origin` (needs `FlagEventOrigin::k_air`). It shares `physics/flag_step.*` with part 1, so it runs after part 1 merges, never beside it.

## Out of scope / follow-ups

- Part 4: the longest-pass (hang time) highlight. A throw by A caught in the air by a teammate B other than A; hang time from the throw tick to the catch tick.
- The arm reaching toward a catchable flying flag (animation), if playtests miss it.

## Open questions

(none)

## Ready checklist (planner)

- [x] The changed function keeps `\brief`; the new constant has its source.
- [x] Every number has a source (grace from the conc speed and the grab radius).
- [x] Every "Current state" claim cited from code (`flag_step.cpp` GRAB/RETURN, every `launchFlagProjectile` call and its owner, `decayReturnTimer`'s erase, `world_step.cpp` order, `kinematics/flag.hpp`).
- [x] Derived data listed (kernel hash).
- [x] Playtest steps carry no IDs; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; 3 files, one module.
- [x] Simulation invariants hold (pure, affine time).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
