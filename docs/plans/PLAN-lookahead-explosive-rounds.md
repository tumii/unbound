# PLAN-lookahead-explosive-rounds: the sound look-ahead steps no bullets

Status: ready
Pair: low
Backlog source: `docs/reports/2026-12-10-performance-audit.md` item 4 (listen host and local play step the world four times per tick); `docs/plans/PLAN-RUNWAY-perf.md` piece P3.
Concept sources: none (sound timing on the authoritative paths; no game rule changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On local play and on the listen host, `produceAuthoritativeSounds` calls `lookAheadExplosions` every tick. That function steps a copy of the whole world `k_explosion_sound_lookahead_ticks` (3) times, so it can lead explosion sounds by up to 30 ms.
In a firefight almost every round aloft is a bullet. A bullet never explodes, yet it dominates the cost of the projectile pass.
Dropping the small, non-exploding rounds from the copy cuts the look-ahead to under a tenth of its cost. Explosions are predicted the same way except in one rare, already accepted case.

## Scope

- In:
  - `lookAheadExplosions` in `src/unbound/session/session_sounds.cpp` removes those rounds from its copy before stepping;
  - its Doxygen in `session_sounds.hpp` states the rule.
- Out:
  - The client's predicted path: its look-ahead is `RemoteProjectileReconstructor`'s, a different function (issue 26-12-11-68).
  - The look-ahead length.
  - The gate on an empty world.
  - Any change to `stepWorld`, the pair rules or `isSmall`.
  - Bench instrumentation: the bench does not run the look-ahead, and probe `lookahead-filter-1` already measured it.

## Current state

- `src/unbound/session/session_sounds.cpp:92` `lookAheadExplosions(WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks, std::unordered_set<std::uint64_t>* already_scheduled)`:
  - returns empty when `world.projectiles.empty()`;
  - otherwise it steps the copy `lookahead_ticks` times with `stepWorld(world, held_input, map, nullptr, &events)`;
  - each `events.explosions` entry whose `projectile_id` is new to `already_scheduled` becomes a `PredictedExplosion{id, offset, weapon, position}`.
- The caller is `produceAuthoritativeSounds` (`session_sounds.cpp:184`), on `host_session.cpp:494` and `local_session.cpp:780`:
  - it pushes the predictions as led `k_explosion` sounds;
  - `authoritativeEventSounds` (`sound_feed.cpp:271`) then skips each real explosion whose id is still in the set (`erase(...) > 0`) and sounds the rest at the real tick;
  - the set is pruned to the ids aloft.
  - The comment at :193 accepts a mispredicted lead: "a mispredicted lead (the projectile is later deflected and never detonates) still plays its pre-scheduled sound -- an accepted rare mistimed blip, never a sim effect".
- How a small round can reach an explosion in the copy (read for this plan):
  - **Shoot-down.** A small round striking an explosive round detonates it at the hit point (`src/unbound/physics/projectile.cpp:1190-1203`, `isSmall` against `hasExtension<weapon::Explosion>`).
  - **Mine kill.** A round hitting a deployable deals direct-impact hitpoints (`world_step.cpp:776-795`, `applyDeployableDamage`), and a mine at 0 hitpoints detonates in the mine chain (`world_step.cpp:973`). Its id is `deployableProjectileId(mine.spawn.id, 0)`.
  - No other path: two small rounds never interact (`projectile.cpp:1162`), and a small round has no explosion of its own unless its weapon's yield says so.
- `isSmall(weapon::ProjectileType)` (`src/unbound/physics/projectile.hpp:267`) holds for bullets and the rail slug. Its `\detail` already names the look-ahead lead.
- `projectileBody(ProjectileState const&)` is in `unbound/kinematics/projectile.hpp:38`. `yieldPropertiesForWeapon(weapon::WeaponType).has_explosion` is in `unbound/common/weapon/projectile_properties.hpp:39`; `world_step.cpp:898` uses the same gate to decide whether a despawn explodes.
- `//src/unbound/session:session_sounds` already depends on `//src/unbound/physics:types`, `//unbound/kinematics:projectile` and `//unbound/common:weapon`, so the BUILD file is unchanged.

### Probe results (BASE `8cd8f1a`)

Probe `lookahead-filter-1` (`probes/lookahead-filter-1/`) ran the production function and a copy with this filter side by side in `tools/bench`. Mean µs per tick:

| scenario | `sim.step_world` | look-ahead today | look-ahead filtered | ratio |
|---|---|---|---|---|
| `skatepark_firefight` run 1 | 1761 | 4755 | 356 | 0.075 |
| `skatepark_firefight` run 2 | 1624 | 4387 | 326 | 0.074 |
| `probe_mixed` (two disc gunners), run 1 | 854 | 2239 | 350 | 0.156 |
| `probe_mixed` (two disc gunners), run 2 | 868 | 2247 | 353 | 0.157 |

- Sanity passed: the probe's `sim.projectiles` matched earlier probes, today's look-ahead cost 2.7 × `sim.step_world`, and the runs were deterministic.
- The predictions were identical on every tick. Those scenarios predicted only 2-4 explosions, so this shows only that the filter does not break the common case.
- Probe `lookahead-filter-2` (`probes/lookahead-filter-2/`, discs fired at 40 m) also predicted only 4 explosions, with 0 mismatches.
- So the equivalence rests on the code reading above, not on a sample.

## Design

The filtered copy differs from today's in exactly the two paths above.
Both need a small round already aloft that hits an explosive round or a mine within the next 3 ticks.
Rounds fired inside the look-ahead are not in the copy today either: held input fires only the ego's. So both paths are of the same kind the code already accepts as a mispredicted lead. What changes is the sound only:

- **Shoot-down.** The disc's real explosion sounds unled at the real tick, at the right place. If the copy instead predicts the disc's own impact within the 3 ticks, that sound plays at the impact point, at most 2 ticks off. The real one is then deduplicated.
- **Mine kill.** The mine's explosion sounds unled, at the real tick and the right place.

Decision: accept both. The look-ahead exists to hide the sound thread's latency, and a 10-30 ms late blast in a firefight is inaudible next to that firefight.

Rule, after the existing empty gate (which stays on the unfiltered list, so agent-triggered mines keep their lead whenever anything is aloft, as today):

```cpp
std::erase_if(world.projectiles, [](ProjectileState const& p) {
    return isSmall(projectileBody(p)) && !yieldPropertiesForWeapon(p.spawn.weapon).has_explosion;
});
```

- `world` is already the by-value copy, so the caller's world is untouched.
- Add `#include "src/unbound/physics/projectile.hpp"` and `#include "unbound/common/weapon/projectile_properties.hpp"` to `session_sounds.cpp` if they are not reachable through its own includes (include what you use).
- Rewrite the comment at `session_sounds.cpp:193` so it names both mispredictions: a projectile that is later deflected, and a lead that misses a shoot-down or a mine kill by a round the copy omits.

### Public API sketch (`src/unbound/session/session_sounds.hpp`, Doxygen only; the signature is unchanged)

```cpp
/// \brief Steps a COPY of an authoritative world forward `lookahead_ticks` with held input
///   and returns the explosions it predicts, each tagged with the detonating projectile and
///   how far ahead it lands.
/// \detail `already_scheduled` dedups across ticks and against the authoritative play: an
///   id already present is skipped, a newly predicted one is inserted. Empty, and nothing
///   stepped, when `world` holds no projectiles. Otherwise the copy omits every round that is
///   small (`isSmall(projectileBody(p))`, physics/projectile.hpp) and has no explosion of its
///   own (`!yieldPropertiesForWeapon(p.spawn.weapon).has_explosion`) before stepping. Those rounds
///   cost most of a firefight's step but never explode, so the prediction equals that of the
///   same world without them: a shoot-down or a mine kill by such a round is not led (the real
///   blast then sounds at its own tick). The copy is discarded -- the caller's world is never
///   mutated. Pure (no clock/IO); the session wiring turns each ticks_ahead into a play_at_ns
///   and queues the sound.
/// \pre already_scheduled is non-null.
std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled);
```

### Blast radius

- Changed:
  - `session_sounds.cpp` (code and comment);
  - `session_sounds.hpp` (a Doxygen comment only).
- `rdeps(//..., //src/unbound/session:session_sounds)` is 24 targets: the session libraries `host_session`, `local_session` and `client_session`, two smoke tests and the binaries above them. The header edit is a comment, so they recompile but nothing changes for them.
- No wire, snapshot or kernel change. `kernel_identity_test` does not move, because `stepWorld` is untouched.
- Size: 2 files, 1 module, about 15-25 coder turns.

### Derived data

None: no hashes, versions, tables or baselines change.
The `skatepark_*` bench scenarios do not run the look-ahead, so the perf gate does not see this change.

## Acceptance criteria

- `lookAheadExplosions` erases small non-exploding rounds from its copy after the empty-world gate and before the first `stepWorld`. A reviewer reads this in `session_sounds.cpp`.
- The header's `\detail` matches the sketch.
- `session_sounds_test` holds the cases of the test contract and passes.
- `tools/run_tests.sh` passes. The kernel identity hashes are unchanged.

## Test contract

`src/unbound/session/session_sounds_test.cc`, `LookAheadExplosionsTest`. The fixtures there (`makeFlatMapLocal`, `worldWithImminentDisc`) are the base.
- Bullets only: a world whose only projectiles are bullets, for example a chaingun round and a pistol round at about 1 m height flying level. The result is empty and `already_scheduled` stays empty.
- Explosive rounds kept: `worldWithImminentDisc` plus a bullet far from the disc (say 50 m away, flying away from it) predicts exactly what `worldWithImminentDisc` alone predicts (same id, `ticks_ahead`, weapon and position).
- Omitted bullet changes nothing: `worldWithImminentDisc` plus a bullet aimed to strike the disc within the first look-ahead tick predicts exactly what the disc alone predicts.
  - To prove the case is meaningful, one `stepWorld` of that world with events shows the bullet does strike: an explosion with the disc's id at a position other than the disc-alone prediction's, or the bullet despawned with the disc.
  - If the geometry cannot be made to strike, drop this case and say so in the commit message. The bullets-only and kept cases still stand.
- Caller untouched: after a call on a world with a bullet, the caller's `world.projectiles` still holds the bullet, at its old position.
- The existing cases stay: empty world, imminent disc, already scheduled, caller's world not mutated.
- Do not test:
  - timings;
  - the look-ahead length;
  - which weapons count as bullets beyond one chaingun and one pistol round;
  - `produceAuthoritativeSounds`' queue order (unchanged).

## Playtest steps

None.
- The change alters sound timing only in the shoot-down and mine-kill cases. There a blast is at most 30 ms later than today, which is not audible against the firefight that causes it.
- The frame-time gain on the listen host shows in its `session.*` profile scopes, which belong to no gate.

## Sequencing

1. `session_sounds.cpp`: the filter, the includes and the rewritten comment at :193. `session_sounds.hpp`: the `\detail` from the sketch. One commit, which builds on its own.
2. `tools/run_tests.sh`, `python3 scripts/check_docs_refs.py --check`.

Parallel: disjoint from P1 (`physics/collision.cpp`), P2a and P2b (`tools/`, `render/gpu_*`).

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\detail`, `\pre`; the signature is unchanged.
- [x] Every behaviour claim cites the code read for this plan (`projectile.cpp:1162`, `:1190`, `world_step.cpp:776-795`, `:898`, `:973`, `sound_feed.cpp:271`).
- [x] Probe results with BASE, sanity and their limit (few explosions in the sample) stated; the equivalence argued from the code.
- [x] Blast radius counted (24 rdeps, comment-only header change).
- [x] Simulation invariants untouched: `stepWorld` unchanged; the copy is discarded.
- [x] No playtest step needed; reason stated.
- [x] Derived data: none.
- [x] Open questions empty.
