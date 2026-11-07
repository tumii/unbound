# PLAN-damage-model-4b1-surface-contacts: landings, wall hits, crashes and round bounces through the contact rule

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning", and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 4). Measured on the probe branch `worktree-agent-a64e02b4157daf43d` (rounds 1-5, `tools/course_dims/probe_results/part4.txt`; this plan is round 3's variant A, contact rule without any ski turn).
Concept sources: none. The developer's rulings are in the handover:
- "The landing vs geometry stop should be homogenized";
- "splatting into a wall killing you half still matters";
- "everything goes contact rule";
- "Accept: falls hurt, rarely kill".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**First of three part 4b plans.**
- **4b1** (this): the contact rule for every agent surface contact, agent-agent crashes and round bounces.
- **4b2**: delete the old landing and impact rules and their unit tests (pure deletion).
- **4b3**: the ski approach field (round 5's R8′).

4b1 ships without any ski turn. Measured (round 3, variant A), that is green apart from the tests this plan retargets. Until 4b3 lands, skiers pay for steep landings like everyone else.

## Goal

Every two-body contact in the game follows one rule: J = μ(1 + e)w, with damage κ·μ(1 + e)·max(0, w − 15 m/s) to each body. Parts 1-3 brought blasts and direct hits onto it. This plan moves the rest:
- agent landings, wall hits and other surface contacts (terrain is infinite mass, e = 0.05);
- agent-agent crashes;
- rounds bouncing off terrain and structures (e = the round body's restitution).

Today's energy-redirecting landing rule, which is quartic and lethal at 53 m/s, and the per-body crash dead zone stop being used.

## Scope

- In:
  1. `resolveContactVelocity` (physics_world.hpp/.cpp), the velocity response against a fixed surface.
  2. `resolveBodyContacts` resolves every contact with it (e = `k_impact_bounce_fraction`) and reports `impact_demand` and `removed_normal_speed` instead of `removed_speed_squared`. It gains a `KilogramF64 mass` parameter.
  3. `step()`:
     - `AgentStepOutput::impact_hitpoints = held ? 0 : contactArmorHitpoints(contacts.impact_demand)`;
     - the ski lock's `attach_work_mm_s` reads `removed_normal_speed`.
  4. `resolveAgentCollisions`: both bodies take `contactArmorHitpoints(contactHitpoints(reducedMass(m_a, m_b), k_impact_bounce_fraction, w))`, w being the pre-exchange closing speed. `applyCrashDamage` takes hitpoints instead of an impulse.
  5. `projectile.cpp`'s `bounced`: `resolveContactVelocity(v, n, physics.restitution)` for walls and ground alike. The shockwave and rubber branches are unchanged.
  6. `impact_damage.hpp` gains `contactArmorHitpoints` and `surfaceLethalClosingSpeed`.
  7. Doxygen of every changed contract: `BodyContacts`, `resolveBodyContacts`, `step()` contacts paragraph, `resolveAgentCollisions`, `k_structure_wall_max_normal_z`, `k_impact_bounce_fraction`, the `impact_damage.hpp` file comment.
  8. Existing tests whose behaviour or API changed follow (coder), keeping their intent. The list is under "Sequencing".
  9. Close issue `low-26-10-03-02-landing-hitpoints-contract` (both items: the dead zone is the stated no-cost promise, and `contactArmorHitpoints` saturates). Delete its file and its `\todo` link on `landingHitpoints`.
- Out:
  - Deleting `resolveImpactVelocity`, `resolveWallImpact`, `resolveLandingVelocity`, `resolveLandingWallVelocity`, `landingKeptEnergyFraction`, `landingHitpoints`, `crashImpulse`, `impactHitpoints`, `k_landing_lethal_speed`, `k_impact_safe_speed` and their unit tests: that is 4b2. They stay compiled and tested but uncalled by the simulation.
  - Any ski turn: 4b3.
  - The tutorial map.
  - Issues `low-26-10-01-09` (dash overcharge), `low-26-09-23-00`, `low-26-09-23-03` and `low-26-10-28-02`. Their subjects are not this rule.

## Current state

Read on main at `fc451ff`. Physics is unchanged since `7ecd797`; part 5 only edited the `resolveMeleeHits` comment.

**`src/unbound/physics/body_contacts.hpp`** (target `:sim`)
- `BodyContacts{feet, velocity, removed_speed_squared, end_contact, bounds}`.
- `resolveBodyContacts(start_feet, velocity, volume, start_face, now, map, constraint, solids, rubber_patches)`. Its `\detail` "Landings" paragraph states the landing rules and the `removed_speed_squared` sum.

**`src/unbound/physics/body_contacts.cpp:40-58`**
- `resolve_wall` (`resolveLandingWallVelocity`, horizontal part) and `resolve_impact` (`resolveLandingVelocity`). Each adds `|before|² − |after|²`.
- `rubber_contact` is first in both.
- `resolve_against_face` chooses between them by `|n.z| < k_structure_wall_max_normal_z`.
- The map-edge, chord and circle clamps call `resolve_wall`.

**`src/unbound/physics/physics_world.cpp`**
- `resolveImpactVelocity` (121-166), `resolveWallImpact` (168-178), `resolveLandingVelocity` (180-202), `resolveLandingWallVelocity` (204-209).
- `applyCrashDamage` (around 258-282) applies `impactHitpoints(mass, impulse)`.
- `resolveAgentCollisions` computes `crashImpulse(...)` before `resolveBodyCollision` (around 357-364).
- `step()`:
  - calls `resolveBodyContacts(start_feet, new_v, volume, support.contact.face, …)` (about 646);
  - computes `impact_dv_mm_s = sqrt(removed_speed_squared)` into `attach_work_mm_s` while ski-locked (745-751);
  - sets `output.impact_hitpoints = held ? 0 : landingHitpoints(suit_row.armor, contacts.removed_speed_squared)` (867-868).

**Elsewhere**
- `src/unbound/physics/physics_world.hpp` (target `:types`): Doxygen of the four resolvers (277-334), `step()` (the "Contacts" sentence near 192-195), `resolveAgentCollisions` (near 425-450, "J = crashImpulse … impactHitpoints").
- `src/unbound/physics/impact_damage.hpp` (target `:types`): `k_impact_safe_speed`, `k_landing_lethal_speed` 53 m/s, `landingKeptEnergyFraction`, `landingHitpoints` (with `\todo ISSUE 26-10-01-09` and `\todo ISSUE 26-10-03-02`), `crashImpulse`, `impactHitpoints`.
- `src/unbound/physics/projectile.cpp:293-302`: `bounced` → `resolveWallImpact` / `resolveImpactVelocity` with `physics.restitution`.
- `src/unbound/physics/constants.hpp:25` `k_impact_bounce_fraction` 0.05 (its `\detail` describes the energy redistribution); `:37` `k_structure_wall_max_normal_z` 0.5 (its `\detail` names the landing resolvers).
- `unbound/game/contact.hpp`:
  - `k_contact_safe_speed` 15 m/s;
  - `reducedMass`;
  - `contactImpulse(μ, e, w)`;
  - `contactHitpoints(μ, e, w)` = κ·μ·(1 + e)·max(0, w − 15 m/s), unrounded.
- `src/unbound/physics/world_step.cpp:223-225` applies `impact_hitpoints` with `applyArmorDamage` (armor only, no reduction).
- Every suit has 5 armor hp per kg (`common/suit/suits.hpp`: 100 kg/500, 300/1500, 700/3500).

**Probe facts** (round 1 and round 3 variant A; floor/wall rows without ski are identical in rounds 1-5):
- Head-on (90°) floor, light, 20/30/40/50/60 m/s: armor lost 42/104/168/232/297 (8/21/34/46/59 %). Today: 13/57/171/405/dead.
- Wall head-on, light: 32/97/163/228/293. 30° floor at 60 m/s: 103 (21 %). No row dies.
- Variant A failures, all retargeted here:
  - `kernel_identity_test`;
  - `landing_test` `StraightLandingJustAboveLethalSpeedEmptiesTheArmor` and `ShallowLandingAtSixtyCostsLessThanTwoPercent`;
  - `physics_world_test` `ResolveAgentCollisionsTest.ACrashRemovesImpactHitpointsUnreducedForEverySuit` (light 279 vs the old 234);
  - `surface_impact_test` `FastStraightDropKillsThatTickAsAnEnvironmentSelfKill`;
  - `game_server_test` `FallDeathReadsEnvironmentAndCreditsNoKill`.
  - The tutorial pipe courses, caverns and ski tests pass.
- Lethal head-on closing speed: 15 + 5/(0.0625 · 1.05) = 91.19 m/s for every suit. The fall-death tests place their bodies at `1.3 × k_landing_lethal_speed` (68.9 m/s), which no longer kills.

## Design

### The rule

`resolveContactVelocity(v, n, e)`:
- with w = −v·n, v is unchanged when w ≤ 0;
- otherwise the result is v + n·(1 + e)·w.

The tangential part is kept and the normal part becomes e·w outward. This is `resolveBodyCollision` against an infinite mass.

**One rule for every surface:** agents (`resolveBodyContacts`, e = `k_impact_bounce_fraction`) and rounds (`bounced`, e = the body's restitution).
- The wall special case (horizontal part only) goes, because R1 never moves speed between components.
- A vertical wall (n.z = 0) leaves the vertical speed exactly as it was.
- A steep face with n.z ≠ 0 now takes the normal part of the vertical speed too. That is the physical rule; the probe's cavern and pipe tests pass with it.

**Contact demand.** For each resolved agent contact (rubber bounces excluded), add the closing speed w to `removed_normal_speed` and `contactHitpoints(mass, k_impact_bounce_fraction, w)` to `impact_demand`. The rule is applied in contact order, so a second contact the same tick sees the velocity after the first. `step()` rounds once per tick with `contactArmorHitpoints`.

**Crashes.**
- w = −dot(v_a − v_b, n) from the pre-exchange velocities;
- `hp = contactArmorHitpoints(contactHitpoints(reducedMass(m_a, m_b), k_impact_bounce_fraction, w))`;
- both bodies take `hp` through `applyCrashDamage(target, other, hp, …)`, which keeps its `damageLands` gate, event and yaw;
- the velocity exchange (`resolveBodyCollision`) and the push-apart are unchanged.

**Ski lock.** `attach_work_mm_s` reads `removed_normal_speed` in mm/s where it read √`removed_speed_squared`. It is the same quantity for a head-on contact: the normal speed the surfaces removed.

**New dependency.** `//src/unbound/physics:types` and `:sim` gain `//unbound/game:contact` where they include `contact.hpp`. Both already depend on `//unbound/game:damage`, which `:contact` depends on. physics → game is the existing direction (MAP).

### Public API sketch

```cpp
// src/unbound/physics/physics_world.hpp
/// \brief The contact rule's velocity response of a body meeting a fixed surface (infinite mass)
///   with unit outward normal `normal` and restitution `restitution`: with
///   w = −dot(velocity, normal), `velocity` unchanged when w <= 0, else
///   `velocity + normal · (1 + restitution) · w`.
/// \pre `normal` is a unit vector; 0 <= restitution <= 1. Violated: undefined.
/// \detail The tangential part (velocity minus its normal part) is unchanged; the result's normal
///   part is restitution · w away from the surface. |result| <= |velocity|. A horizontal normal
///   leaves velocity.z unchanged. Equals the velocity `resolveBodyCollision` gives a body against
///   an infinitely heavy one. Agents use it for every surface contact (resolveBodyContacts,
///   restitution k_impact_bounce_fraction), rounds for every terrain and structure bounce
///   (restitution = their body's). Pure.
[[nodiscard]] Vec3<Speed> resolveContactVelocity(Vec3<Speed> const& velocity,
                                                 Vec3<double> const& normal, double restitution);

// src/unbound/physics/impact_damage.hpp
/// \brief The whole armor hitpoints of an unrounded contact demand: 0 for demand <= 0, else
///   llround(demand), saturated at std::numeric_limits<std::int32_t>::max().
/// \detail Rounds half away from zero (as the direct-hit rule). The single rounding of a tick's
///   surface contacts and of a crash. Pure.
[[nodiscard]] std::int32_t contactArmorHitpoints(double demand);

/// \brief The closing speed at which one contact of a fresh `suit` with a fixed surface demands
///   exactly its armor: k_contact_safe_speed + armor / (k_hitpoints_per_newton_second · mass ·
///   (1 + restitution)), with armor and mass from suit::describe(suit).
/// \pre `suit` valid; 0 <= restitution <= 1.
/// \detail With every suit at 5 armor hp per kg this is the same speed for every suit (91.19 m/s
///   at restitution 0.05). A head-on contact closing faster empties a fresh armor; one at or
///   below k_contact_safe_speed costs nothing. Pure.
[[nodiscard]] Speed surfaceLethalClosingSpeed(suit::SuitType suit, double restitution);

// src/unbound/physics/body_contacts.hpp
struct BodyContacts {
    Vec3<Length> feet;
    Vec3<Speed> velocity;
    /// Unrounded armor hitpoints of this tick's surface contacts: the sum, over every contact
    /// resolved by resolveContactVelocity (a rubber bounce is not one), of
    /// contactHitpoints(mass, k_impact_bounce_fraction, w) with w that contact's closing speed
    /// against the velocity at that point of the tick. 0 when no contact closes faster than
    /// k_contact_safe_speed. >= 0.
    double impact_demand = 0.0;
    /// The sum of those contacts' closing speeds w (> 0 each). >= 0.
    Speed removed_normal_speed{};
    VolumeContact end_contact;
    PlayBoundsMm bounds;
};

/// (existing \brief and order unchanged)
/// \pre ...as today...; `mass > 0` (the body's suit mass).
/// \detail ... Contacts: every surface contact this tick (the map-edge walls and chord ends, a
///   structure, deployable or region-boundary face, the pinch clip, the ceiling and the ground)
///   sets the velocity to resolveContactVelocity(velocity, n, k_impact_bounce_fraction) and adds
///   to impact_demand and removed_normal_speed as documented on BodyContacts; a contact the
///   velocity does not close on (w <= 0) changes and adds nothing. ... (rest unchanged)
[[nodiscard]] BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet,
                                               Vec3<Speed> const& velocity, Capsule const& volume,
                                               KilogramF64 mass, std::optional<FaceId> start_face,
                                               TickPoint now, GameMap const& map,
                                               MovementConstraint const& constraint,
                                               std::span<StructurePrimitive const> solids,
                                               std::span<RubberPatch const> rubber_patches);
```

Contract sentences that change in `physics_world.hpp`:
- `step()`: "`AgentStepOutput::impact_hitpoints = contactArmorHitpoints(contacts.impact_demand)` (0 on a held tick)."
- `resolveAgentCollisions`: "w = −dot(v_a − v_b, n) from the pre-exchange velocities; each side X hit by O, when `damageLands(O, X)`, takes `applyArmorDamage(X, contactArmorHitpoints(contactHitpoints(reducedMass(m_a, m_b), k_impact_bounce_fraction, w)), now)`. Both bodies demand the same hitpoints, so the lighter loses the larger share of its armor. Nothing below `k_contact_safe_speed`." This replaces the `crashImpulse` / `impactHitpoints` sentences and the per-body dead zone sentence.
- `resolveImpactVelocity`, `resolveWallImpact`, `resolveLandingVelocity` and `resolveLandingWallVelocity` each get the line "Not called by the simulation." in place of their "Projectiles use it / step() uses it" sentences (4b2 deletes them).

### Blast radius

| Header | Target | Dependents (of 1217) |
|---|---|---|
| `src/unbound/physics/physics_world.hpp`, `impact_damage.hpp`, `constants.hpp` (comments) | `//src/unbound/physics:types` | 238 |
| `src/unbound/physics/body_contacts.hpp` | `//src/unbound/physics:sim` | 230 |

These are physics-internal headers. The game, common and state layers are untouched.

Expected size:
- 7 production files: `physics_world.hpp/.cpp`, `body_contacts.hpp/.cpp`, `impact_damage.hpp`, `constants.hpp`, `projectile.cpp`; plus `src/unbound/physics/BUILD.bazel`;
- 7 test files following the change: `landing_test.cc`, `physics_world_test.cc`, `surface_impact_test.cc`, `body_contacts_test.cc`, `kernel_identity_test.cc`, `src/unbound/server/game_server_test.cc`, and any caller of `resolveBodyContacts`;
- 2 modules (`physics`; `server` test only);
- about 90 coder turns.

The test follow-ups put it over a dozen files. They are one-line retargets each, and the production change cannot be split without leaving `main` red, so it stays one plan.

### Derived data

- **Kernel hash** (`kernel_identity_test.cc:50`): re-pin. The commit message states the old and new hash and the reason (the contact rule for surfaces and crashes).
- **Snapshot**: no state field changes. `attach_work_mm_s` keeps its type, and only its value source changes. No version bump.
- **Info page / panels**: no reader of the landing rule.
- **STATUS.md** "Damage" bullet ("armor only for landing, crash and surface damage; surface contacts go through `resolveLandingVelocity` and `physics/impact_damage.hpp`"): the orchestrator rewrites it on landing.
- **Tutorial map, course_dims**: unchanged. The pipe courses pass (variant A).
- **Margins the change moves**:
  - the fall-death tests need a closing speed above `surfaceLethalClosingSpeed`, so placed velocities rise from 68.9 to at least 1.05 × 91.19 m/s;
  - air drag caps free falls at about 81 (light), 99 (medium) and 107 m/s (heavy), so a plain fall kills only a medium or heavy near terminal speed. Accepted by the developer.

## Acceptance criteria

1. `resolveContactVelocity`, `contactArmorHitpoints` and `surfaceLethalClosingSpeed` exist as in the sketch.
2. `grep -n "resolveLandingVelocity\|resolveLandingWallVelocity\|resolveImpactVelocity\|resolveWallImpact\|landingHitpoints\|impactHitpoints\|crashImpulse\|removed_speed_squared" src/unbound/physics/*.cpp` finds them only in their own definitions in `physics_world.cpp`, never in `body_contacts.cpp`, `projectile.cpp` or `step()`/`resolveAgentCollisions`.
3. `BodyContacts` has `impact_demand` and `removed_normal_speed` and no `removed_speed_squared`. `resolveBodyContacts` takes `mass`.
4. The Doxygen sentences listed in Design read as written.
5. `bazel run -c opt //tools/course_dims:contact_probe` output is in the commit message of the behaviour commit. Its rows without ski for the light read, by `armor_lost`:
   - floor 90° at 20/30/40/50/60 m/s: 42/104/168/232/297;
   - wall 90°: 32/97/163/228/293;
   - floor 30° at 60 m/s: 103.

   These are the probe's round 1-5 values; the reviewer compares.
6. Issue file `docs/issues/low-26-10-03-02-landing-hitpoints-contract.md` is deleted, and `grep -rn "26-10-03-02" src unbound tools` finds nothing.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

**`resolveContactVelocity(v, n, e)`**
- Classes:
  - moving away (v·n > 0) and tangential (v·n = 0): unchanged, bit for bit;
  - approaching: the result's normal part = e·w outward and the tangential part is unchanged;
  - head-on: the result is n·e·w;
  - zero velocity: unchanged;
  - e = 0: the normal part is 0;
  - e = 1: mirror (|result| = |v|).
- Relations: |result| ≤ |v|. A horizontal n leaves z exactly unchanged.
- Bounds: w = ±1 mm/s around 0.
- Precondition violations (non-unit n, e outside [0, 1]): undefined, not tested.

**`contactArmorHitpoints(d)`**: d ≤ 0 → 0; 0.4999 → 0; 0.5 → 1; 1.5 → 2 (half away); 2.4999 → 2; 1e12 → INT32_MAX.

**`surfaceLethalClosingSpeed(suit, e)`**
- It is the same for every suit (within 1e-9 relative), because the suit rows hold 5 hp per kg; test it against the formula from `suit::describe`.
- It is > `k_contact_safe_speed`, and decreasing in e.
- `contactHitpoints(mass, e, result)` equals the suit's armor within 1e-9.

**`resolveBodyContacts`** (flat ground, no structures):
- A body moving straight down at closing w lands with `impact_demand == contactHitpoints(mass, k_impact_bounce_fraction, w)`, `removed_normal_speed == w` (1e-9 relative), and velocity z = +e·w.
- At w = 15 m/s − 1 mm/s the demand is 0; at 15 m/s + 1 mm/s it is > 0.
- A body sliding along the ground (v·n = 0) adds nothing.
- An oblique landing keeps its horizontal velocity exactly.
- A vertical wall leaves velocity.z unchanged.
- A rubber patch bounce adds nothing (as today).

**`step()` through `PhysicsWorld`**
- A body landing head on loses `contactArmorHitpoints(contactHitpoints(mass, e, w))`, with w the closing speed read from its state on the tick before contact (lesson: measure, do not assume). Allow ±1 hp for the mm/s rounding of the stored velocity.
- For every suit, a head-on landing at 1.01 × `surfaceLethalClosingSpeed` empties a fresh armor, and at 0.99 × it does not.
- At ≤ `k_contact_safe_speed` it costs nothing (closing the issue's no-cost promise).
- Every suit loses the same armor share for the same landing, within 1 % (5 hp/kg).

**Crashes** (`resolveAgentCollisions`)
- Both bodies lose the same hitpoints, `contactArmorHitpoints(contactHitpoints(reducedMass(m_a, m_b), e, w))`, with w from the pre-exchange velocities.
- Nothing at w ≤ 15 m/s.
- The lighter body loses the larger share of its armor.
- Friendly fire off: no damage, and the exchange still happens.

**Rounds**
- A bouncing round off flat ground keeps its horizontal velocity exactly, and its vertical becomes −restitution × its incoming vertical (within mm/s rounding).
- A wall bounce leaves z unchanged.

**Smoke**
- `GameServer`: a light placed 3 m above flat ground, moving down at 1.3 × `surfaceLethalClosingSpeed`, dies on landing: an environment death with no kill credit (the retargeted `FallDeathReadsEnvironmentAndCreditsNoKill`).
- Control: the same body at 0.9 × survives with armor > 0.

**Must not be tested**: armor at a given speed as a literal; the values of `k_impact_bounce_fraction` and κ; the lethal speed as a literal (use the function).

## Playtest steps

P-MOV-25 Landings and crashes by contact (`testbed`, 3D, light, then heavy):
- Jet straight up about 60 m and fall flat onto open ground, no ski: about a quarter of the armor gone, alive (about 33 m/s at touchdown).
  - Today: dead from about 53 m/s.
  - Wrong: dead.
  - Over-corrected: nothing lost.
- Jet hard into a building wall head on (HUD `speed_unit kmh`, about 150 km/h): about a third of the armor; at about 210 km/h a little over half ("splatting into a wall killing you half").
- Ski down a slope and land a jump at a shallow angle: armor loss only on hard steep landings. Expect steep landings to cost more than today until the ski field plan (4b3) lands. Report how harsh it feels.
- `bots 1`: crash into a standing heavy bot at about 40 m/s: you, the light, lose about 29 % armor and the heavy about 4 % (both take about 144 hp).
- Grenade launcher and ball: shells and balls bounce off the floor and walls with the same sideways speed and a lower rebound than before.
  - Wrong: they stick or skid to a halt.
  - Over-corrected: they bounce higher.

## Sequencing

1. `impact_damage.hpp`: `contactArmorHitpoints`, `surfaceLethalClosingSpeed` (and the `:types` BUILD dep on `//unbound/game:contact`). `physics_world.hpp/.cpp`: `resolveContactVelocity`. These are additive and nothing calls them yet. Run `tools/run_tests.sh`. Commit "physics: the contact rule's surface response and armor rounding".
2. One commit, because tests and hash couple:
   - `body_contacts.hpp/.cpp` (the `mass` parameter, the rule, the two sums) and every `resolveBodyContacts` caller;
   - `step()` (impact hitpoints, attach work);
   - `resolveAgentCollisions` / `applyCrashDamage`;
   - `projectile.cpp` `bounced`;
   - the Doxygen and constants comments;
   - the issue closure.

   The tests follow:
   - `body_contacts_test.cc` (API);
   - `landing_test.cc`: `lethalMs()` reads `surfaceLethalClosingSpeed`; `StraightLandingJustAboveLethalSpeedEmptiesTheArmor` keeps its intent; `ShallowLandingAtSixtyCostsLessThanTwoPercent` becomes "a 30° landing at 60 m/s costs the contact demand of its normal closing speed, within 1 hp";
   - `physics_world_test.cc` `ACrashRemovesImpactHitpointsUnreducedForEverySuit` (the demand from the contact rule);
   - `surface_impact_test.cc` `fatalDropMs()` = 1.3 × `surfaceLethalClosingSpeed`;
   - `game_server_test.cc` `FallDeathReadsEnvironmentAndCreditsNoKill` (the same);
   - the kernel hash.

   Run `tools/run_tests.sh`, the three gate scripts and the probe binary. Commit "physics: surfaces, crashes and round bounces through the contact rule", with the probe output in the body.

## Open questions

None.

## Out of scope / follow-ups

- **4b2** (pair low, next): delete the old rules (`resolveImpactVelocity` ×2, `resolveWallImpact` ×2, `resolveLandingVelocity`, `resolveLandingWallVelocity`, `landingKeptEnergyFraction`, `landingHitpoints`, `crashImpulse`, `impactHitpoints`, `k_landing_lethal_speed`, `k_impact_safe_speed`) and their unit tests (`impact_damage_test.cc`, the `ResolveLandingVelocityTest` / `ResolveLandingWallVelocityTest` / resolveImpactVelocity cases in `landing_test.cc` and `physics_world_test.cc`, comment references in the rubber and force-damage tests). Move the `\todo ISSUE 26-10-01-09` link to the dash code.
- **4b3**: the ski approach field (R8′ from probe round 5). It needs the heavy pipe-dash diagnosis first (`PLAN-damage-model-4-probe-6.md`).
- Orchestrator: narrow issue `low-26-10-01-09` (b) to the dash overcharge question. The armor half is decided by this rule: a dash into a wall costs the contact demand of its closing speed.
