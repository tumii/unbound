# PLAN-landing-and-dash-balance: angle-shaped landings without a dead zone, one strong dash per suit

Status: ready
High pair: yes (two sim rules, kernel identity hash, many physics tests re-expressed)
Backlog source: `docs/backlog/playtesting-findings-10-01.md`:
- "revisit fall damage -> speed loss if often so high that the damage is prohibitive, re-formulate the speed conservation on non-perfect landings (its fine to crater at straight landings, not not at shallow angles. Better not have the 15 kph buffer, but have a function that is nonlinear in angle, punishing primarily really bad angles but that is else bandaid-free)"
- "change dashes for all classes to the proportion of the heavy (i.e., one strong dash; the regen should make the light keep more small dashes over the heavies fewer stronger ones)"

Concept sources:
- `csvs/unbound - movement.csv` row "direction + 2x jet,dash in that direction (short burst, less energy-efficient but more punch)".
- `csvs/unbound - numbers - armors.csv` row "energy/dash,300,800,3200". This plan departs from that row (D3); the developer updates the CSV himself.
- `csvs/unbound - core features.csv`: skiing and jetting at speed is the core of the Tribes lineage. A landing at speed must not be a damage trap.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-10-03, planning session):
- D1 A surface contact of an agent removes the share `σ⁴` of its kinetic energy, where `σ` is the sine of the approach angle to the surface (0 grazing, 1 head-on). The speed kept is `|v|·sqrt(1 − σ⁴)`. There is no dead zone ("the 15 kph buffer" is `k_impact_safe_speed`, 15 m/s).
- D2 Landing damage is the **square** of the removed energy, relative to a straight landing at `k_landing_lethal_speed`, times the suit's armor: `hp = floor(armor · (ΔE / v_L²)²)`, where `ΔE = |v|² − |v'|²` is per kg (twice the energy per kg). A straight landing at `v_L` (53 m/s, today's straight lethal speed is 52.4 m/s) empties a full armor, and every suit loses the same share. Hops and shallow landings cost next to nothing.

  | % armor lost | straight | 30° | 45° | 60° |
  |---|---|---|---|---|
  | 4.5 m/s (a jump) | 0.0 | | | |
  | 20 m/s | 2.0 | 0.0 | 0.1 | 0.6 |
  | 40 m/s | 33 | 0.1 | 2.0 | 10 |
  | 60 m/s | lethal | 0.6 | 10 | 52 |

  Today at 60 m/s: 30° 41 %, 45° 74 %, 60° lethal.
- D3 Every suit's dash costs 80 % of its energy pool, the heavy's proportion (3200 / 4000): light 800, medium 1600, heavy 3200. The developer updates the armors CSV row "energy/dash" to `800,1600,3200`. The overcharge stays "the regen time of the cost": light 1.6 s, medium 2.13 s, heavy 3.2 s. The impulse stays `k_dash_jet_efficiency` × the jetting the cost buys, so the light gets ~14.1 m/s, the medium ~18.8 m/s and the heavy ~32 m/s.

## Goal

Landing at speed on a slope you misjudged by a few degrees should keep you moving and cost almost nothing; only a truly bad angle or a straight drop from great height should hurt or kill. Today the normal-impulse model with a 15 m/s dead zone takes 41 % of a light's armor for a 60 m/s landing at 30°. That punishes exactly the skiing play TARGET puts first. The dash becomes one decisive burst per pool on every suit, and the faster regen of the light gives it more of them per minute.

## Scope

- In:
  1. A new agent surface-contact resolution (ground, slope, structure faces, map edge, pinch, ceiling) per D1, for both the ground and the wall variant.
  2. Landing damage per D2, replacing `impactHitpoints(mass, mass·Σ surfaceImpactSpeed)` in `step()`.
  3. `k_landing_lethal_speed` = 53 m/s and the alias `SpeedSquaredF64`.
  4. Dash costs per D3 in `k_suits`.
  5. Docs (`step()`'s impact paragraph, `impact_damage.hpp`), tests re-expressed as relations, kernel identity hash re-pinned, STATUS lines, PLAYTEST steps.
- Out (follow-ups):
  - Crash damage between two agents (`crashImpulse`, `impactHitpoints`, its 15 m/s dead zone): unchanged. Note it as a follow-up in ISSUES ("crash damage still has the dead zone").
  - Projectile bounces: `resolveImpactVelocity`/`resolveWallImpact` stay as they are for projectiles.
  - Retuning `k_dash_jet_efficiency`, regen, the jump, or the dash's gravity loss.
  - A HUD readout of landing damage.

## Current state

- `src/unbound/physics/physics_world.{hpp,cpp}`:
  - `resolveImpactVelocity(v, n[, bounce])` (`.cpp:110`): a 5 % bounce; the remaining inward energy goes `(1 − σ)` to the tangential motion and `σ` is dissipated.
  - `resolveWallImpact(v, n[, bounce])` (`.cpp:157`): the same on the horizontal part, z untouched.
  - In `step()` (`.cpp:960-975`) the lambdas `resolve_wall`/`resolve_impact` apply them to the agent and sum `surfaceImpactSpeed(before, after, n)` into `impact_speed`. `output.impact_hitpoints = held ? 0 : impactHitpoints(mass, mass·impact_speed)` (`.cpp:1941`). `stepWorld` applies it with `applyArmorDamage` (`world_step.cpp:169`).
  - The contract is in `physics_world.hpp:258-266` (the "PLAN-unify-force-damage" sentences of `step()`'s doc).
- `src/unbound/physics/impact_damage.hpp` (`:types`, header-only): `k_impact_safe_speed` = 15 m/s, `surfaceImpactSpeed`, `crashImpulse`, `impactHitpoints`. `impactHitpoints` stays for crashes (`physics_world.cpp:216-223`).
- Projectiles call `resolveImpactVelocity`/`resolveWallImpact` with their own restitution (`projectile.cpp`); untouched.
- `unbound/common/suit/suits.hpp` `k_suits`: energy 1000/2000/4000, regen 500/750/1000 per s, `dash_energy_cost` 300/800/3200. `src/unbound/physics/suit.hpp` `dashImpulse`, `dashOverchargeNs` derive from the cost. `render::dashMarkerFractions` derives the energy-bar marks from it. `game:loadout_stats` shows it in the loadout panel.
- Tests that use the old model: `impact_damage_test.cc`, `surface_impact_test.cc`, `force_damage_smoke_test.cc`, `physics_world_test.cc` ~4363, `game_server_test.cc` ~3423. Hop-chain tests that guard against speed farming on landings (PLAN-night10-ski-jump-exploit) are in `movement_test.cc` and `physics_world_test.cc`.
- STATUS: "Dash balance" (~1505), the PLAN-unify-force-damage section. ISSUES: none open for landings.

## Design

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| landing energy share removed | `σ⁴` | D1 | `landingKeptEnergyFraction` |
| `k_landing_lethal_speed` | 53 m/s | D2 (today's straight lethal 52.4 m/s, rounded) | `physics/impact_damage.hpp` |
| bounce | `k_impact_bounce_fraction` (5 %) | unchanged | `physics/constants.hpp` |
| dash cost light/medium/heavy | 800 / 1600 / 3200 | D3 (80 % of 1000/2000/4000) | `unbound/common/suit/suits.hpp` |

### Contact resolution (D1)

For an agent velocity `v` and a unit outward normal `n` with `w = −dot(v, n) > 0` (moving into the surface):
- `σ = clamp(w / |v|, 0, 1)` (1 for `|v|` ≤ 1e-9 m/s)
- the bounce `b = k_impact_bounce_fraction · σ · w`
- the tangential part `t = v + n·w`, and its unit direction `t̂` (zero when `|t|` ≤ 1e-9 m/s)
- the kept tangential speed `s = sqrt(max(0, |v|²·(1 − σ⁴) − b²))`
- the result `t̂·s + n·b`.

With `w ≤ 0` the velocity is returned unchanged. For the wall variant, apply this to `(v.x, v.y, 0)` with the horizontal normal and restore `v.z`; this mirrors `resolveWallImpact`.

Consequences:
- `|v'| ≤ |v|`.
- `|v'|² = |v|²(1 − σ⁴)` whenever that is at least `b²`.
- A grazing contact (σ → 0) keeps the speed.
- A head-on contact keeps only the bounce.

### Damage (D2)

`ΔE` for one contact is `|before|² − |after|²` (the wall variant: the horizontal part only, because z is untouched). A tick sums `ΔE` over every agent contact. Then `impact_hitpoints = held ? 0 : landingHitpoints(describe(suit).armor, ΣΔE)`.

`landingHitpoints(armor, e) = floor(armor · (e / k_landing_lethal_speed²)²)` for `e > 0`, else 0. The engine adds no cap: at `e ≥ v_L²` the result is at least `armor`, and `applyArmorDamage` removes what is left.

This departs from PLAN-unify-force-damage's "every blunt contact through κ" for surface landings only (developer D2). `step()`'s doc says so in one sentence.

### Dash (D3)

Only the three `dash_energy_cost` values change. Every derived value follows from the table: `dashImpulse`, `dashOverchargeNs`, `dashMarkerFractions` (one mark at 0.8 per suit) and the loadout panel. The table's validity rule `0 < cost ≤ energy` still holds. Update the comment beside each row: "armors CSV energy/dash, developer 2026-10-03: 80 % of the pool for every suit".

### Wire, kernel, threads

- No new state, so the snapshot format is unchanged.
- The kernel identity hash changes: the dash costs and the landing rule both move the scenario. Re-pin it once and name both changes and this plan in the commit message.
- Threads unchanged.

### Public API sketch

```cpp
// unbound/common/units.hpp (beside Speed)
/// \brief A squared speed in (m/s)^2: twice a kinetic energy per kilogram.
using SpeedSquaredF64 = mp_units::quantity<mp_units::pow<2>(mp_units::si::metre / mp_units::si::second), F64>;

// src/unbound/physics/impact_damage.hpp
/// \brief The speed of a straight (head-on) landing whose removed energy demands exactly a full
///   armor (developer 2026-10-03; today's straight lethal speed, 52.4 m/s, rounded).
inline constexpr Speed k_landing_lethal_speed = 53.0 * m / s;

/// \brief The share of an agent's kinetic energy a surface contact keeps: `1 - s^4` for the
///   approach sine `s` clamped to [0, 1].
/// \detail 1 at `s = 0` (grazing), 0 at `s = 1` (head-on); strictly decreasing on [0, 1]; above
///   0.93 for every `s <= sin(30 deg)` and below 0.44 for every `s >= sin(60 deg)`. Pure, constexpr.
[[nodiscard]] constexpr double landingKeptEnergyFraction(double impact_sin);

/// \brief Armor hitpoints the surface contacts of one tick demand from a suit with `armor`
///   whose contacts removed `removed` of squared speed in total (`sum of |before|^2 -
///   |after|^2`): `floor(armor * (removed / k_landing_lethal_speed^2)^2)`, 0 for `removed <= 0`.
/// \pre `armor >= 0`.
/// \detail Non-negative and non-decreasing in `removed`. `removed == k_landing_lethal_speed^2`
///   gives `armor` exactly. Halving `removed` quarters the result (before the floor). Two suits
///   with the same `removed` lose the same share of their own armor (before the floor). No dead
///   zone and no upper clamp. Pure.
[[nodiscard]] std::int32_t landingHitpoints(std::int32_t armor, SpeedSquaredF64 removed);

// src/unbound/physics/physics_world.hpp
/// \brief Resolves an agent's contact with a surface of unit outward normal `normal`
///   (PLAN-landing-and-dash-balance D1): with `w = -dot(velocity, normal)`, unchanged when
///   `w <= 0`; otherwise, with `s = clamp(w / |velocity|, 0, 1)` (1 for a speed below 1e-9 m/s),
///   the bounce `b = k_impact_bounce_fraction * s * w` along `normal` plus the tangential
///   direction (velocity minus its normal part, normalized; zero when that is shorter than
///   1e-9 m/s) times `sqrt(max(0, |velocity|^2 * landingKeptEnergyFraction(s) - b^2))`.
/// \pre `normal` is a unit vector.
/// \detail The speed never increases. Whenever `|velocity|^2 * landingKeptEnergyFraction(s)
///   >= b^2`, `|result|^2 == |velocity|^2 * landingKeptEnergyFraction(s)` (relative 1e-9). The
///   normal component of the result is `b` (>= 0, away from the surface). A grazing approach
///   keeps the tangential direction; a head-on approach keeps only the bounce. Projectiles do
///   not use it (resolveImpactVelocity). Pure.
Vec3<Speed> resolveLandingVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal);

/// \brief `resolveLandingVelocity` on the horizontal part of `velocity` against the horizontal
///   unit `wall_normal`, with `velocity.z` restored untouched (a wall never changes the fall).
/// \pre `wall_normal` is a unit vector with `z == 0`. Pure.
Vec3<Speed> resolveLandingWallVelocity(Vec3<Speed> const& velocity,
                                       Vec3<double> const& wall_normal);
```

`step()`'s doc (`physics_world.hpp` ~258) replaces the PLAN-unify-force-damage sentences with the following:

> Every agent surface contact this tick (the map-edge walls, a structure, deployable or region-boundary face, the pinch clip, the ceiling and the ground) resolves with `resolveLandingWallVelocity` (a wall: `|normal.z| < k_structure_wall_max_normal_z`, and the map edge) or `resolveLandingVelocity` (everything else). It adds `|before|² − |after|²` (the wall variant: horizontal parts) to a tick sum `E`, and `AgentStepOutput::impact_hitpoints = landingHitpoints(describe(suit).armor, E)`. The result is 0 on a tick with no contact and on every held tick. Nothing else contributes (the ski field's layer spring, edge or lock assist, friction, drag). Crashes between agents keep `crashImpulse`/`impactHitpoints`.

`surfaceImpactSpeed` and `k_impact_safe_speed` remain for the crash rule's documentation and tests only if still used. Delete `surfaceImpactSpeed` (and its tests) when no caller is left; `scripts/unused_deps.py --check` must stay clean.

## Acceptance criteria

1. `resolveLandingVelocity` and `resolveLandingWallVelocity` meet their Doxygen for every input class below.
2. `landingKeptEnergyFraction` and `landingHitpoints` meet their Doxygen.
3. In `step()`, a body of each suit landing on flat ground at the same speed and angle loses the same share of armor (within one hitpoint of rounding). A straight landing at `k_landing_lethal_speed` (+1 %) empties the full armor of every suit.
4. On flat ground at 60 m/s, a 30° landing costs less than 2 % armor on every suit, and a standing jump's landing costs 0. A 45° landing costs less than a 60° landing, which costs less than a straight one.
5. A landing never increases the speed: `|v_after| ≤ |v_before|` per contact, for every suit and angle.
6. The hop-chain guards from PLAN-night10-ski-jump-exploit still pass unchanged. If one fails, the coder stops and reports to the orchestrator; no retuning inside this plan.
7. A held body (`spawn_hold_remaining_ns > 0`) takes no landing damage.
8. Projectiles bounce exactly as before: every projectile test passes unchanged.
9. `suit::describe(t).dash_energy_cost * 5 == energy * 4` for every suit; the table validity check passes.
10. `dashMarkerFractions(t)` is one value per suit, equal to `dash_energy_cost / energy`.
11. Crash damage between agents is unchanged (its tests pass unchanged).
12. Kernel identity hash re-pinned once, with the reason in the commit message. `bazel test //...` and `//:smoke` are green, and `scripts/unused_deps.py --check` is clean.

## Test contract

- `resolveLandingVelocity`:
  - Input classes:
    - moving away from or along the surface (`w ≤ 0`): unchanged, bit for bit
    - grazing (σ ≤ 0.1): speed within 0.01 % of `|v|`, direction within 1° of the tangential direction
    - oblique (σ = sin 30°, sin 45°, sin 60°): `|v'|² = |v|²·landingKeptEnergyFraction(σ)` (1e-9 relative), normal component = `k_impact_bounce_fraction·σ·w`
    - head-on (σ = 1): only the bounce, along `n`
    - zero velocity: zero
  - Monotonic: at fixed `|v|`, `|v'|` falls as σ rises.
  - Speed never increases (a property sweep: 3 normals, 20 angles, 3 speeds).
- `resolveLandingWallVelocity`: z is preserved bit for bit; the horizontal part follows the rule above for a horizontal normal.
- `landingKeptEnergyFraction`: the endpoints 0 → 1 and 1 → 0; strictly decreasing; out-of-range inputs clamp (−0.5 → 1, 1.5 → 0); the two thresholds in its `\detail`.
- `landingHitpoints`:
  - Classes: `removed ≤ 0` → 0; `removed = v_L²` → `armor`; `removed = v_L²/2` → `floor(armor/4)`; `removed = 2·v_L²` → `4·armor`.
  - Monotonic. `armor = 0` → 0.
- `step()` (physics_world_test or a new `landing_test.cc` in `:sim` tests): criteria 3, 4, 5 and 7, built through the public `step()` on a flat map fixture. Use angle and speed classes as above, never pinned hitpoint literals.
- `force_damage_smoke_test`, `game_server_test` ~3423, `physics_world_test` ~4363 and `surface_impact_test`: re-express as landing relations (`landingHitpoints` of the measured squared-speed loss), or delete a case that only pinned the dead zone.
- Dash:
  - The relation in criterion 9.
  - `dashImpulse` strictly increasing light < medium < heavy at `up = 0`.
  - `dashOverchargeNs(t) == dash_energy_cost · 1e9 / regen` (the existing relation).
  - `dashMarkerFractions` per criterion 10.
- Must not be tested:
  - the 53 m/s literal or the 800/1600/3200 literals (use the relations)
  - exact post-landing speeds in m/s
  - the exponent as a number outside `landingKeptEnergyFraction`'s own tests.
- Smoke: `//:smoke`'s existing force-damage smoke. Each suit as a bot lands on flat ground at the same speed and angle and loses the same armor share. It is re-expressed so the landing is straight at a speed between 0.6 and 0.9 × `k_landing_lethal_speed` (it must lose armor, but not all of it).

## Playtest steps

- `./play --host`, `rolling_hills_1600x1600`, light suit.
  - Ski down a long slope to over 200 km/h, jet up, and land on a down-slope at a shallow angle.
    - Correct: speed is kept and armor drops at most a sliver.
    - Wrong: a chunk of armor gone.
  - Then fly straight up 150 m and fall straight down without jets.
    - Correct: you crater or nearly so.
    - Over-corrected: you survive a 150 m straight fall unharmed.
- Same with the heavy: the share lost must match the light's for the same landing.
- Standing hops, walking off a 2 m ledge, a 10 m drop: no visible armor change.
- Dash, each suit, full energy: one dash empties the bar to about a fifth. The light's bar is ready again in about 3.2 s (1.6 s overcharge plus 1.6 s regen). The heavy needs about 6.4 s.
  - Correct: the light dashes visibly more often but each dash is weaker than the heavy's.
  - Wrong: two dashes from one full bar.
- The developer updates the armors CSV row "energy/dash" to `800,1600,3200` (D3).

## Sequencing

1. `SpeedSquaredF64` alias. Builds alone.
2. `impact_damage.hpp`: `k_landing_lethal_speed`, `landingKeptEnergyFraction`, `landingHitpoints`, and their tests. Builds alone; nothing calls them yet.
3. `physics_world.{hpp,cpp}`: `resolveLandingVelocity`, `resolveLandingWallVelocity` and their tests. Not wired yet.
4. Wire them into `step()`'s two lambdas, sum `ΔE`, swap the hitpoint call, rewrite `step()`'s doc, and re-express or delete the old-model tests (criterion 6 checked here). Re-pin the kernel hash in this step if the dash step has not.
5. `suits.hpp` dash costs and the dash tests. Re-pin the kernel hash (one re-pin for both if steps 4 and 5 land together).
6. Delete `surfaceImpactSpeed` if it is unused, and run `scripts/unused_deps.py --check`.

Steps 1–3 are additive and green on their own. Step 4 changes behaviour and its tests together, so it is one commit.

Parallel safety: this plan changes `physics/` and the kernel hash. Do not run it in parallel with PLAN-ski-lock-lean-and-laser-range or PLAN-weapon-readiness. It can run in parallel with PLAN-spawn-loop-and-death-camera.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
