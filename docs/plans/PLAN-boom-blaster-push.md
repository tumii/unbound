# PLAN-boom-blaster-push: the boom blaster pushes twice as hard

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-11.md ("boom blaster was judged too weak, increase push by 100% (yes, the damage increases, too, still not enough to one-shot a standing light (due to armor, right?) -> in game seldomly all projectiles hit, playtest will judge this)")
Concept sources: guidance/unbound - numbers - weapons.csv row "boom blaster,l,expanding fast shockwave,250,medium,medium,special,energy,heavy armor only, fades and grows with distance, exceptional knockback"; guidance/unbound - weapons - public summary.csv row "(large) boom blaster (special slowly expanding projectile of pure knockback, very loud)". Neither gives a number; guidance/deviation-armor-damage-reduction.md (1 / 2 / 4 per damage instance on armor, each shockwave part pays it once) applies unchanged.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Playtesters found the boom blaster's push too weak for "exceptional knockback". The wave's push doubles. Its damage doubles with it, because damage is the push's blunt part. The developer also doubles the shooter's recoil so the kick matches the wave. The playtest judges the result. The numbers below show that a full-health standing light still survives a point-blank hit with every part landing.

## Scope

- In: `weapon::k_shockwave_extensions` boom blaster row: `peak_impulse` 8'000'000 -> 16'000'000 kg·mm/s, `recoil_impulse` 2'000'000 -> 4'000'000 kg·mm/s (developer decisions, 2026-11-14).
- Out: radii, range, energy cost, part pattern, the damage rule (`bluntHitpoints`, κ = 1/16 hp per N·s), the readability issue 26-10-19-09, test gaps 26-10-29-07. No probe: the developer playtests the feel.

## Current state (code at `ca9018e`)

- `unbound/common/weapon/shockwave.hpp:38-46` (target `//unbound/common:weapon`): boom blaster `start_radius 150 mm, end_radius 2250 mm, range 35 m, peak_impulse 8'000'000 kg·mm/s (8000 N·s), recoil_impulse 2'000'000 kg·mm/s (2000 N·s), energy_cost 800`; 7 parts (`k_shockwave_pattern`). The struct doc: a part pushes a target it reaches at nominal distance `d` by `peak_impulse / pellets * (1 - d / range)`. `static_assert(everyShockwaveRowIsConsistent())` checks only signs, range = speed × lifetime and the gap-free radius, all independent of the two impulses.
- `src/unbound/physics/shockwave.hpp:77-114` `applyShockwavePushes`: each part pushes a target at most once, by `J / suit mass`, and deals `llround(bluntHitpoints(J))` through `applyFrontalDamage` (buckler, then shield, then armor). `src/unbound/physics/world_step.cpp:121-135`: recoil `recoil_impulse / shooter mass` along the centre part's launch direction.
- `unbound/game/damage.hpp:23` `k_hitpoints_per_newton_second = 0.0625`; `unbound/game/shield.hpp:13` `k_shield_max_hitpoints = 500`; `unbound/common/suit/suits.hpp`: light armor 500, mass 100 kg, reduction 1; medium 1500 / 300 kg / 2; heavy 3500 / 700 kg / 4.
- Tests read the row, never its literals (`boom_blaster_smoke_test.cc`, `shockwave_test.cc` both packages, `authored_actions_test.cc:2283`, `client_actions_smoke_test.cc:605`, `weapon_rating_test.cc:284`, `loadout_stats_test.cc:841`). `ratingApplies(k_boom_blaster)` is false (`unbound/game/weapon_rating.hpp:166`), so no rating band moves.
- `src/unbound/physics/kernel_identity_test.cc:92` places weapons by property; `isShotgun` (`pellets > 1`) can match the boom blaster's 7 parts for a heavy, so the kernel hash `k_kernel_identity_hash` (line 62) may move.

## Design

One file: the two numbers in the boom blaster row of `unbound/common/weapon/shockwave.hpp`. The `Shockwave` struct doc stays true as written.

Numbers (recomputed from the rule, not from a sample):
- Push per part at nominal distance `d`: `16000 / 7 · (1 − d / 35 m)` N·s, at most 2285.7 N·s. Damage per part `llround(J / 16)`, at most 143 hp (today 71).
- Every part landing at `d → 0` gives at most `7 · 143 = 1001` hp. On a full light the first 500 go to the shield. Parts 4–7 reach armor and each pays the reduction 1 (part 4 splits 71 shield / 72 armor). So armor loses at most `1001 − 500 − 4 = 497 < 500`: the light survives with at least 3 armor. For `d ≥ 1 m` the seven parts deal at most `7 · llround(142.86 · (1 − 1/35)) = 7 · 139 = 973` hp, so the margin grows by about 28 hp per metre. Medium (500 + 1500) and heavy (500 + 3500) are never close.
- Velocity change with all seven parts at `d → 0`: light 160 m/s, medium 53.3 m/s, heavy 22.9 m/s (today half). Crash or landing damage from that throw is not part of the bound; the playtest judges it.
- Recoil on the heavy (the only suit that carries it): `4000 / 700 = 5.71 m/s` (today 2.86 m/s).

No wire, snapshot, map or config change. The row is compiled in; the info and loadout pages read it.

### Public API sketch

No declaration changes. The changed row, with its existing doc:

```cpp
// unbound/common/weapon/shockwave.hpp, k_shockwave_extensions
{.key = WeaponType::k_boom_blaster,
 .value = {.start_radius = 150.0 * mm,
           .end_radius = 2'250.0 * mm,
           .range = 35'000.0 * mm,
           .peak_impulse = 16'000'000.0 * kg * mm / s,
           .recoil_impulse = 4'000'000.0 * kg * mm / s,
           .energy_cost = 800}},
```

### Blast radius

`unbound/common/weapon/shockwave.hpp` is in `//unbound/common:weapon`: 1002 dependent targets (the whole tree). One two-line edit, no API change. Expect one full rebuild; about 10 coder turns.

### Derived data

- Kernel hash (`src/unbound/physics/kernel_identity_test.cc:62`): in scope. If `kernel_identity_test` fails after the edit, update `k_kernel_identity_hash` in the same commit and say so in the commit message; if it passes, leave it. `k_ski_lock_identity_hash` (line 486) has no shooting and must not move.
- STATUS.md: no number of the boom blaster is quoted there (line 35 names the rule only); nothing to update beyond the orchestrator's usual line.
- Replays: old replays re-simulate with the new push (dev, unversioned; accepted).

## Acceptance criteria

- The boom blaster row reads `peak_impulse = 16'000'000.0 * kg * mm / s` and `recoil_impulse = 4'000'000.0 * kg * mm / s`; nothing else in the file changes.
- `tools/run_tests.sh` passes; `kernel_identity_test` passes with either the old hash or a new one updated in the same commit.

## Test contract

No new public function. The existing relation tests must pass unchanged: each part's damage equals `llround(bluntHitpoints(push))` less the reduction, the recoil equals `recoil_impulse / mass`, and the boom jump rises above the recoil alone (`boom_blaster_smoke_test.cc:362`). Must not test: the literal 16'000'000 or 4'000'000, or any damage number derived from them. If the tester adds anything, it is one relation test: a full-health standing light with every part landing at the shortest nominal distance keeps `armor > 0`. It holds by the bound above and stays true under retuning only while `7 · max part damage − shield − reductions < light armor`, so it is optional.

## Playtest steps

- P-WPN-77 Boom blaster push (heavy with the boom blaster, `./play --host`, `/force bot spawn 0 3`, flat ground on `drop`).
  - Correct: a light hit at 5–10 m is thrown clearly further than before, a heavy noticeably; the shooter's kick is about twice as strong (a steep boom jump goes higher); a standing full-health light hit point-blank survives the wave itself.
  - Wrong: no visible difference to before; the shooter launched off the map by its own shot on flat aim.
  - Over-corrected: a light dies to almost every hit from crash or landing damage after the throw; boom jumps that reach map-crossing heights. Judge whether the push now reads as "exceptional knockback".

## Sequencing

1. Edit the row; run `bazel test //src/unbound/physics:kernel_identity_test`; update its hash if it fails; then `tools/run_tests.sh`. One commit.

Touches only `shockwave.hpp` (and possibly the kernel test's hash); it can run beside any plan that does not edit those two files, but it invalidates the whole tree's build cache, so the orchestrator schedules it when no other coder is mid-build.

## Open questions

None.

## Ready checklist (planner)

- [x] No API change; the row's existing doc stays true.
- [x] Every number has a source (developer decisions; the bound recomputed from κ, the shield and the suit table).
- [x] Every "Current state" claim cited from code at `ca9018e`.
- [x] No geometric premise. The developer declined the probe (2026-11-14) and playtests the feel; the survival bound is closed form. Derived data listed (kernel hash).
- [x] P-WPN-77 is free (last P-WPN-76).
- [x] No dependency change.
- [x] Blast radius filled (1002, two-line edit).
- [x] Simulation invariants: a table constant; `stepWorld` stays pure.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
