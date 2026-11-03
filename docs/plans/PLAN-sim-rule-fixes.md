# PLAN-sim-rule-fixes: overcharge refunds a cancelled throw, a round keeps its firing team

Status: ready (after PLAN-decisions-closeout merges; that plan rebuilds most of the tree, and this one changes the kernel hash)
Pair: normal (two small rule changes inside `step()` and the projectile damage gates, plus one Doxygen sentence on `stepMine`; simulation behaviour and the kernel hash change, no wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, verdicts recorded in docs/plans/PLAN-runway.md "Open-decisions review: verdicts", plan A.
Developer verdicts (planning session):
- 26-09-07-18 (d), throw cancelled by overcharge: "Refund the slot", i.e. the item goes back into the pouch and the cooldown is cleared.
- 26-10-07-00, owner team: "The team at firing, for both", i.e. a round in flight counts for the team it was fired with, for the damage gate and the midair mark alike.
- 26-09-07-18 (c), the placer walking out of its own mine: no special handling for the owner ("I'd prefer if there was no special handling for the owner"). The rule stays as it is:
  - The mine arms 3 s after landing (`k_mine_arm_delay_ns`), and a thrown mine lands 2–4 m away.
  - The capture radius is 0.8 × the 6 m grenade blast radius = 4.8 m.
  - So a placer who moves the remaining 0.8–2.8 m before arming is clear. A placer who lingers inside 4.8 m until it arms is tracked like anyone else, and walking out sets it off.
  - This plan only writes that into `stepMine`'s Doxygen.
Concept sources: `guidance/unbound - numbers - weapons.csv` rows ",makerturret  ,""(needs at least 3 gren slots)", ",protectorturret,"" (needs at least 5 gren slots)" (the rare arm items the refund protects) and ",mine,""hovers where you place it (also mid-air), explodes on proximity (friend and foe)""" (the placer is not special). No row covers round allegiance. No `guidance/deviation-*.md` or `under-playtest-*.md` touches these.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Two sim rules stop punishing the player for things the game did:
- A grenade, mine or turret throw that overcharge cancels mid-swing (a dash right after the release, a shock hit) is no longer lost: the item goes back into the pouch.
- A round in flight no longer changes sides when its shooter switches team, dies or leaves. The midair mark already used the firing team, and now the damage does too.

The mine's friend-and-foe trigger stays as it is, the placer included, and its Doxygen now says so.

## Scope

- In:
  - `step()`: a throw whose swing reaches its release on an overcharged tick refunds its item and clears the arm cooldown. New pure gate `armThrowRefunded` in `physics/action_gate.hpp`.
  - `stepMine` Doxygen only: the placer is tracked like anyone else, so it must leave the capture radius before the mine arms.
  - The projectile direct-hit damage gates (agent and deployable) read the round's `owner_team`. `teamOfAgent` goes, because it has no caller left.
  - Doxygen of each, the kernel identity hash, and closing issues 26-09-07-18 and 26-10-07-00.
- Out:
  - Grapple casts and flag throws (no refund: the grapple has no swing, and an overcharged carrier drops the flag anyway).
  - Any change to mine triggering (no owner rule, no arming change).
  - Melee and the speed lance (they already use the attacker's live team, and they are not rounds in flight).
  - Explosions and the shockwave, which already pass the round's `owner_team` (`explosion.cpp` `applyExplosionForce(… source_team …)`, `shockwave.cpp`).
  - Any wire or snapshot field.

## Current state

- `src/unbound/physics/physics_world.cpp` `step()`, the arm block:
  - The commit decrements `new_items_ready` (`arm_tick.launch` / late `k_arm_release`).
  - The release (the thrown object spawning) is `arm_releases_this_tick = armThrowGate(prev, stepped_arm_cooldown)`, plus the authored `k_arm_throw` admission `prev.live.arm.item != ArmItem::k_grapple && !overcharged`.
  - The comment above it says the decrement "is never refunded (sunk cost …)". `physics_world.hpp`'s `step()` Doxygen says the same ("the pouch/ mine-slot decrement already happened at that earlier commit tick and is never refunded").
  - The ISSUE link `// ISSUE 26-09-07-18 …` sits above the pouch-refill block. The refill is sequential: one item per `armReloadNs`, starting the tick the pouch is short.
- `src/unbound/physics/action_gate.hpp` `armThrowGate(prev, next_cooldown)`: "the throw swing reaches its release this tick: `prev`'s arm cooldown is above `armFireCooldownNs(item) - k_arm_throw_swing_ns` and `next_cooldown` (this tick's) is at or below it but still positive. The item is not the grapple, and the author is not overcharged at the START of the tick."
- `unbound/kinematics/agent_queries.hpp` `isOvercharged` carries `/// \todo ISSUE 26-09-07-18 …`.
- `src/unbound/physics/deployable_step.hpp` `stepMine(mine, agents, now, dt)`:
  - Every agent with `armor > 0` and no spawn hold counts, "the placer, their teammates and every enemy alike".
  - `ds` = the smallest surface distance over them. The rules are: 1 unarmed; 2 no agent; 3 contact (per agent, `<= k_mine_radius_mm`); 4 retreat after alert (`mine_alert && ds > mine_nearest_mm`); 5 alert when `ds <=` capture radius (`grenade blast radius * k_mine_arm_fraction_percent / 100`).
  - The mine arms after `k_mine_arm_delay_ns` (3 s, `unbound/game/deployable.hpp`).
  - The capture radius is `k_mine_arm_fraction_percent` (80) of the grenade blast radius (6 m, `unbound/common/weapon/explosion.hpp`): 4.8 m.
  - A thrown mine lands 2–4 m from the thrower (issue 26-09-07-18 (c)).
- `src/unbound/physics/projectile.cpp:916`: `damageLands(owner, teamOfAgent(*agents, owner), agent, friendly_fire)`. The DamageEvent's midair flag uses `(*projectiles)[i].spawn.owner_team`.
- `src/unbound/physics/world_step.cpp:516`: the projectile-on-deployable direct hit uses `teamOfAgent(next.agents, projectile.spawn.owner)`.
- `src/unbound/physics/physics_world.hpp:669-` `teamOfAgent(agents, agent_id)` ("0 … when no such agent is on the field -- a departed firer's shot still in flight hurts everyone"). Its only callers are the two above. `src/unbound/physics/world_state.hpp:224` describes the deployable gate with it.
- `ProjectileSpawn::owner_team` is set at spawn from the author's `spawn.team_id` (`projectile.cpp:1248`) and copied every step.
- `src/unbound/physics/projectile.hpp` `resolveProjectileCollisions` Doxygen ("Midair marking … The round's stored owner_team is used, so a pruned owner's round still sees its team") carries `/// \todo ISSUE 26-10-07-00 …`.
- The kernel identity hash is `k_kernel_identity_hash` in `src/unbound/physics/kernel_identity_test.cc` (STATUS "Kernel identity").

## Design

- Modules: `physics` (`action_gate`, `physics_world`, `deployable_step.hpp` comment, `projectile`, `world_step`, `world_state.hpp`) and `kinematics` (`agent_queries.hpp`, link removal only). No new target or dependency edge.
- Sim invariants: both rules are pure functions of `prev` / the step's own state, so client prediction and the server agree. No wall clock, RNG or I/O. Fixed point is unchanged (counts and ns).
- Wire and snapshot: unchanged (no field added). The kernel identity hash changes (sim behaviour), so update it. No snapshot version bump, and replays stay readable.
- Numbers: none new. The refund is "+1 item, capped at `armCapacity(suit, item)`", with the arm cooldown set to 0.

### Public API sketch

`src/unbound/physics/action_gate.hpp`:

```cpp
/// \brief The overcharge refund gate: the arm's throw swing reaches its release this tick (the
///   same crossing as armThrowGate: `prev`'s arm cooldown above `armFireCooldownNs(item) -
///   k_arm_throw_swing_ns`, `next_cooldown` at or below it and still positive), the item is
///   neither k_grapple nor k_flag, and isOvercharged(prev). Exactly the ticks on which
///   armThrowGate's crossing holds but its overcharge clause refuses the release, minus the flag.
///   Pure.
[[nodiscard]] bool armThrowRefunded(PlayerState const& prev, NanosecondI64 next_cooldown);
```

`src/unbound/physics/physics_world.hpp`, `step()` Doxygen. The overcharge sentence "…`AgentStepOutput::throw_released` is forced false even on the one tick a PRE-overcharge commit would otherwise have released its throw (…never refunded…)" becomes:

```cpp
///   … and `AgentStepOutput::throw_released` is forced false even on the one tick a
///   PRE-overcharge commit would otherwise have released its throw; on that tick
///   (armThrowRefunded(prev, this tick's arm cooldown)) the cancelled throw is refunded:
///   `arm.items_ready` = min(this tick's count + 1, armCapacity(suit, item)) and
///   `arm.cooldown_remaining` = 0, so no projectile, deployable or flag throw spawns, the item is
///   back in the pouch and the arm can commit a fresh charge as soon as overcharge ends. A
///   cancelled grapple cast or flag throw is never refunded. …
```

The `.cpp` comment above `arm_releases_this_tick` is rewritten the same way (no "sunk cost").

`unbound/kinematics/agent_queries.hpp` `isOvercharged`: only the `\todo ISSUE 26-09-07-18` line goes.

`src/unbound/physics/deployable_step.hpp` `stepMine` `\detail`: after "the placer, their teammates and every enemy alike.", insert one sentence (comment only, no behaviour change):

```cpp
///   The placer gets no grace: a placer still inside the capture radius when the mine arms
///   (`k_mine_arm_delay_ns` after it lands) is tracked like anyone else and sets the mine off by
///   walking out, so it has to leave before the mine arms.
```

`src/unbound/physics/projectile.hpp` `resolveProjectileCollisions`, the midair paragraph becomes:

```cpp
/// \detail Round allegiance. Every damage gate of a round (a direct agent hit here, a direct hit
///   on a deployable in stepWorld, and its explosion) and its midair mark use the round's stored
///   `spawn.owner_team`, the firer's team at firing: a round in flight keeps that team through
///   the firer's team switch, death or departure. Midair marking: … (rest unchanged, without
///   "The round's stored owner_team is used, so a pruned owner's round still sees its team.")
```

`src/unbound/physics/physics_world.hpp`: delete `teamOfAgent` and its Doxygen. `world_state.hpp:224`: "(`teamOfAgent(next.agents, owner)`, 0 once the owner has left)" becomes "(the round's `spawn.owner_team`)".

Implementation (not API):
- `projectile.cpp:916`: `damageLands(owner, (*projectiles)[i].spawn.owner_team, agent, friendly_fire)`.
- `world_step.cpp:516`: `damageLands(projectile.spawn.owner_team, deployable.spawn.team_id, next.rules.friendly_fire)`.
- `step()`: compute `bool const throw_refunded = armThrowRefunded(prev, stepped_arm_cooldown);` beside `arm_releases_this_tick`. When it holds, set `out.live.arm.items_ready` to `std::min<std::uint8_t>(new_items_ready + 1, full_capacity)` and `out.live.arm.cooldown_remaining` to 0, where they are written. `full_capacity` is the existing `armCapacity(prev.spawn.suit_type, prev.live.arm.item)` local.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/physics/physics_world.hpp`, `projectile.hpp`, `world_state.hpp` | `//src/unbound/physics:types` | 189 |
| `src/unbound/physics/action_gate.hpp`, `deployable_step.hpp` (comment only) | `//src/unbound/physics:sim` | 182 |
| `unbound/kinematics/agent_queries.hpp` (link only) | `//unbound/kinematics:agent_queries` | 198 |

These are the sim's own headers; a sim rule cannot avoid them. No header the whole tree includes is touched.

Size: 11 production files (`action_gate.hpp`/`.cpp`, `physics_world.hpp`/`.cpp`, `deployable_step.hpp`, `projectile.hpp`/`.cpp`, `world_step.cpp`, `world_state.hpp`, `agent_queries.hpp`, `kernel_identity_test.cc` for the hash), two modules, two issue files deleted. About 60 coder turns.

### Derived data

- The kernel identity hash (`k_kernel_identity_hash`) is rewritten in the step that changes it.
- Snapshot version, maps and replays are unchanged.
- Tests to rewrite to the new contract, never relax:
  - tests that pin a non-refunded cancelled throw;
  - tests that pin a departed or switched firer's round hurting its old teammates.

## Acceptance criteria

1. For every arm item other than the grapple and the flag (grenades of each payload, mines, marker and protector turrets) and every suit: a throw whose swing reaches its release on a tick that starts overcharged:
   - spawns nothing;
   - leaves `arm.items_ready` one higher than the commit left it, capped at `armCapacity`;
   - sets `arm.cooldown_remaining` to 0.
   The same throw on a tick that does not start overcharged releases as today.
2. A cancelled grapple cast or flag throw is not refunded.
3. `stepMine`'s behaviour is unchanged (its existing tests pass unmodified), and its Doxygen carries the no-grace sentence.
4. A round's direct hit on an agent or a deployable is gated by the round's `owner_team`. A firer who switched team after firing, died, or left the field does not change whom the round damages.
5. `teamOfAgent` no longer exists. `rg -n 'ISSUE (26-09-07-18|26-10-07-00)' src unbound` is empty and both issue files are deleted.
6. `k_kernel_identity_hash` matches the new kernel. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`armThrowRefunded(prev, next_cooldown)` (pure; build `PlayerState` directly):
- Crossing holds, overcharged, item grenade/mine/turret: true.
- Crossing holds, not overcharged: false.
- Overcharged, no crossing: false. Cover both sides: `prev` cooldown at or below the threshold, and `next_cooldown` above it.
- Boundaries: `next_cooldown` == threshold (crossing) versus threshold + 1 ns (no crossing); `next_cooldown` == 0 (no crossing, "still positive").
- Item k_grapple or k_flag, overcharged, crossing: false.

`step()` (physics tests with the existing agent fixtures):
- Commit a throw, then make the agent overcharged before the swing's release tick (e.g. set `overcharge_remaining_ns` between steps) and step through the release.
  - On the release tick `throw_released` is false, `items_ready` equals the pre-commit count (when no refill finished during the swing) and `cooldown_remaining` is 0.
  - When a refill finished during the swing, so the pouch is at capacity on the release tick, the refund leaves it at capacity.
- Without overcharge, the same sequence releases (`throw_released` true) and the count stays decremented.
- Grapple and flag: no refund.
- Smoke through `stepWorld`: a grenade throw cancelled by overcharge spawns no projectile and no FireEvent for the thrown item, and the agent can commit a new throw on the first tick after overcharge ends.

`stepMine`: pin the newly documented sentence. The owner standing 2 m from a mine through its arming tick, then moving away: alert, then `detonate`. The owner already outside the capture radius when the mine arms, then moving farther away: no alert, no `detonate`.

`resolveProjectileCollisions` and `stepWorld`:
- A round fired by team 1, whose owner is then moved to team 2 (or removed from `agents`) before the hit:
  - on a team-1 agent without friendly fire, no damage;
  - on a team-2 agent, damage lands;
  - the midair mark is unchanged.
- The same for a round hitting a team-1 deployable versus a team-2 one.
- Self-hits still land (the owner id equals the target id).

Do not test: `k_mine_arm_delay_ns`, `k_arm_throw_swing_ns`, capacities or reload values as numbers, the kernel hash value beyond the existing identity test.

## Playtest steps

- Mine escape: `./play` local on `testbed`, roam, a loadout with mines on the arm. Throw a mine at your feet and walk straight away at once: after the 3 s arming nothing happens.
  - Throw another, stand by it for 4 s, then walk away: it explodes (friend and foe, the placer included).
  - Judge whether 3 s is enough to get clear with each suit; if not, that is a tuning note for the developer, not a defect.
- Refund: same setup with the protector turret on the arm. Charge a throw, then release it and press dash in the same instant. The turret does not appear, the arm HUD still shows the turret ready, and after the dash's overcharge ends you can throw it at once.
  - Wrong: the turret count drops with nothing thrown, or the arm stays on cooldown.
- Round allegiance needs a mid-flight team switch, so tests cover it; there is no human step.

## Sequencing

Each step ends by updating `k_kernel_identity_hash` to the value `kernel_identity_test` reports, if the step changed it, so every commit is green.

1. `deployable_step.hpp`: the no-grace sentence (comment only, no hash change). Commit.
2. `action_gate.hpp`/`.cpp` (`armThrowRefunded`), then `physics_world.cpp` (the refund) and `physics_world.hpp` (Doxygen).
   - Remove `// ISSUE 26-09-07-18` in `physics_world.cpp` and the `\todo` in `agent_queries.hpp`.
   - Delete `docs/issues/low-26-09-07-18-weapon-rule-decisions.md`: (b) was decided "keep", (c) accepted with no owner handling, (d) done here. Commit.
3. `projectile.cpp`, `world_step.cpp` (`owner_team`); `projectile.hpp` and `world_state.hpp` Doxygen; delete `teamOfAgent`.
   - Remove the `\todo ISSUE 26-10-07-00` and delete its issue file. Commit.

Starts after `PLAN-decisions-closeout` merges (developer's order). It shares no file with `PLAN-oob-query-token` and may run beside it.

## Out of scope / follow-ups

- If the mine playtest finds 3 s too short to get clear on some suit, tune `k_mine_arm_delay_ns` or the throw distance. That is a tuning call for the developer, not this plan.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; preconditions are those of the existing functions.
- [x] No new numbers; every relation sourced from code read for this plan.
- [x] Every "Current state" claim cited from code (`physics_world.cpp` arm block, `action_gate.hpp`, `deployable_step.hpp`, `projectile.cpp:916`, `world_step.cpp:516`, `explosion.cpp`, `shockwave.cpp`, `physics_world.hpp` `teamOfAgent`).
- [x] Derived data listed (kernel hash).
- [x] Playtest steps carry no IDs; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; 12 production files, two modules.
- [x] Simulation invariants hold (`step()`/`stepMine` stay pure; fixed point untouched).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
