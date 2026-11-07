# PLAN-damage-model-4b2-delete-old-landing-rules: delete the replaced landing, wall and crash rules

Status: ready (runs after `PLAN-damage-model-4b3-ski-approach-field.md` has merged; both edit `physics_world.hpp/.cpp` and `constants.hpp`)
Pair: low (deletions and test retargets; no sim, wire or threading change; every decision written down)
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4: "Part 4 removes the quartic landing rule"). Follows 4b1 (merged `86a99e0`).
Concept sources: none. No behaviour changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

4b1 moved every surface contact, crash and round bounce onto `resolveContactVelocity` and the contact demand. The old energy-redirecting resolvers, the quartic landing damage and the per-body crash dead zone are still compiled, documented and unit-tested, but the simulation no longer calls them. This plan deletes them, their tests and the dead wall threshold, so the physics has one contact rule in code as well as in behaviour.

## Scope

- In, delete:
  1. `src/unbound/physics/physics_world.hpp/.cpp`: `resolveImpactVelocity` (both overloads), `resolveWallImpact` (both overloads), `resolveLandingVelocity` and `resolveLandingWallVelocity`, with their Doxygen.
  2. `src/unbound/physics/impact_damage.hpp`:
     - `k_impact_safe_speed`, `k_landing_lethal_speed`;
     - `landingKeptEnergyFraction`, `landingHitpoints`, `crashImpulse`, `impactHitpoints`.

     `contactArmorHitpoints` and `surfaceLethalClosingSpeed` stay. Rewrite the file comment to describe what remains: the contact demand's rounding and the lethal closing speed. Drop the includes nothing needs any more.
  3. `src/unbound/physics/constants.hpp`: `k_structure_wall_max_normal_z`, which has no reader.
  4. Any wall/slope classification left in `projectile.cpp` (or elsewhere in `src/unbound/physics/`) that only fed the old split. 4b1 removed `bounced`'s `wall` parameter, so a variable computed only for it goes as well.
  5. Tests of the deleted functions:
     - `impact_damage_test.cc`: the `CrashImpulseTest`, `ImpactHitpointsTest`, `LandingKeptEnergyFractionTest` and `LandingHitpointsTest` cases. The `ContactArmorHitpointsTest` and `SurfaceLethalClosingSpeedTest` cases stay.
     - `landing_test.cc`: the `ResolveLandingVelocityTest` and `ResolveLandingWallVelocityTest` cases, and the file comment's mention of them.
     - `physics_world_test.cc`: the `ResolveImpactVelocityTest` and `ResolveWallImpactTest` cases (about lines 853-1025).
  6. Tests that read a deleted constant follow, keeping their scenario speed exactly:
     - `physics_world_test.cc` `ClosingAtOrBelowSafeSpeedDamagesNoSuitPair` reads `k_contact_safe_speed` (the same 15 m/s) instead of `k_impact_safe_speed`.
     - `rubber_contact_test.cc` (`lethalMs()`, used as `0.7 * lethalMs()`), `rubber_round_test.cc:262` and `rubber_smoke_test.cc:117` (0.7 × 53 m/s) use a named local scenario speed of 37.1 m/s, with the comment "a hard landing, well below `surfaceLethalClosingSpeed`".
     - `force_damage_smoke_test.cc:198` uses 39.75 m/s (0.75 × 53), and its file comment (line 6) reads "between 0.3 and 0.6 of `surfaceLethalClosingSpeed`".
  7. Comments in tests that name a deleted resolver (`physics_world_test.cc` around 167, 1143, 1203, 1996) name `resolveContactVelocity` or the contact rule instead.
  8. Move the `\todo ISSUE 26-10-01-09 …` link from `landingHitpoints` (`impact_damage.hpp:81`) to the dash overcharge sentence in `src/unbound/physics/vitals_step.hpp` (around line 72, `dashOverchargeNs(...)`). The issue's open item is now the dash overcharge alone.
- Out:
  - Any behaviour change.
  - The ski approach field (4b3).
  - `k_impact_bounce_fraction` (still the agents' restitution).
  - Issue text edits (orchestrator).

## Current state

Read on main at `3f80d9e` (4b1 merged at `86a99e0`, kernel hash `0xb3dac865516e2a2f`). 4b3 adds `ski_approach.hpp` and three constants before this runs; the orchestrator adds a line-drift addendum.

**Production references**
- `physics_world.cpp:129-217`: the four resolvers' definitions, the only remaining production references besides their declarations.
- `physics_world.hpp:290-350`: their declarations and Doxygen, each saying "Not called by the simulation."
- `impact_damage.hpp`: 19 references (the six symbols, their Doxygen, the `\todo ISSUE 26-10-01-09` link at 81).
- `constants.hpp:34`: `k_structure_wall_max_normal_z`, whose Doxygen already says no response reads it.

**Test references**

| File | References | What |
|---|---|---|
| `impact_damage_test.cc` | 41 | 18 cases of the deleted functions (lines 41-227) |
| `landing_test.cc` | 15 | lines 22-180 |
| `physics_world_test.cc` | 19 | the resolver cases 853-1025; comments 167, 932, 998, 1143, 1203, 1996; `k_impact_safe_speed` at 4545 |
| `rubber_contact_test.cc:69`, `rubber_round_test.cc:262`, `rubber_smoke_test.cc:117` | 1 each | `0.7 × k_landing_lethal_speed` as a fall speed |
| `force_damage_smoke_test.cc:6,198` | 2 | `0.75 × k_landing_lethal_speed` |

**Other facts**
- Every remaining test passed on 4b1's merge with the old functions present. Deleting them changes no simulated result.
- `vitals_step.hpp:72` documents the dash overcharge (`dashOverchargeNs(prev.spawn.suit_type) − authored.lagOf(&dash)`).

## Design

Deletion only. No new code, no new dependency edge. Where a test kept a deleted constant as a scenario speed, it keeps the same absolute speed, so its outcome cannot change.

### Public API sketch

Deleted (no replacement needed; the sim already uses the replacements):

| Deleted | Replacement already in the sim |
|---|---|
| `resolveImpactVelocity(v, n)`, `resolveImpactVelocity(v, n, bounce)` | `resolveContactVelocity(v, n, restitution)` |
| `resolveWallImpact(v, n)`, `resolveWallImpact(v, n, bounce)` | `resolveContactVelocity` (a horizontal normal leaves z unchanged) |
| `resolveLandingVelocity(v, n)`, `resolveLandingWallVelocity(v, n)` | `resolveContactVelocity(v, n, k_impact_bounce_fraction)` |
| `landingKeptEnergyFraction`, `landingHitpoints` | `contactHitpoints` + `contactArmorHitpoints` |
| `crashImpulse`, `impactHitpoints` | `contactHitpoints(reducedMass(...), e, w)` + `contactArmorHitpoints` |
| `k_impact_safe_speed` | `k_contact_safe_speed` |
| `k_landing_lethal_speed` | `surfaceLethalClosingSpeed(suit, restitution)` |
| `k_structure_wall_max_normal_z` | none (unread) |

### Blast radius

| Header | Target | Dependents (of 1217) |
|---|---|---|
| `physics_world.hpp`, `impact_damage.hpp`, `constants.hpp` | `//src/unbound/physics:types` | 238 |
| `vitals_step.hpp` (comment link) | its physics target | within `:sim`, ≤ 230 |

One rebuild of the physics subtree.

Expected size:
- 6 production files: `physics_world.hpp/.cpp`, `impact_damage.hpp`, `constants.hpp`, `vitals_step.hpp`, and `projectile.cpp` if a leftover variable exists;
- 7 test files;
- one module;
- about 40 coder turns.

### Derived data

- None.
- `kernel_identity_test` passes without a re-pin (nothing simulated changes).
- STATUS.md: nothing to change, since 4b1 already rewrote the damage bullet.
- MAP.md: if its physics entry names `resolveLandingVelocity` or `impact_damage.hpp`'s landing rule, the orchestrator trims it.

## Acceptance criteria

1. `grep -rn "resolveImpactVelocity\|resolveWallImpact\|resolveLandingVelocity\|resolveLandingWallVelocity\|landingKeptEnergyFraction\|landingHitpoints\|crashImpulse\|impactHitpoints\|k_impact_safe_speed\|k_landing_lethal_speed\|k_structure_wall_max_normal_z" src unbound tools` finds nothing.
2. `impact_damage.hpp` declares `contactArmorHitpoints` and `surfaceLethalClosingSpeed` with unchanged Doxygen, and its file comment describes only those.
3. The rubber and force-damage tests use the scenario speeds named in Scope 6 (37.1 m/s and 39.75 m/s).
4. `grep -rn "ISSUE 26-10-01-09" src unbound` finds the link once, in `vitals_step.hpp`.
5. `kernel_identity_test` passes unchanged. No production change under `src/unbound/physics/` other than deletions, the file comment and the moved link.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- No new public function.
- The tester checks:
  - the retargeted tests keep their scenario (same absolute speeds, same assertions);
  - the remaining `impact_damage_test.cc` cases still cover `contactArmorHitpoints` and `surfaceLethalClosingSpeed`;
  - `resolveContactVelocity`'s existing tests (from 4b1) still cover every class the deleted resolver tests covered: away, tangential, head-on, oblique, horizontal normal leaves z, and speed never increases. Name any gap as a finding; do not re-add tests of deleted functions.
- Must not be tested: the deleted symbols.

## Playtest steps

None: nothing a player sees changes.

## Sequencing

1. One commit:
   - the production deletions (Scope 1-4) and the moved link (8);
   - the test deletions and retargets (5-7).

   Run `tools/run_tests.sh` and the three gate scripts. Commit "physics: delete the replaced landing, wall and crash rules".

Must not run beside 4b3.

## Open questions

None.

## Out of scope / follow-ups

- The dash overcharge decision (issue `low-26-10-01-09`, developer).
- Delete the probe branch `worktree-agent-a64e02b4157daf43d` after 4b3 (orchestrator).
- Then: delete `PLAN-damage-model-1-blasts.md` (trimmed to follow-ups) and `PLAN-damage-model-handover.md`, after carrying their open follow-ups into backlog or issues (orchestrator, with the developer).
