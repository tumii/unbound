# PLAN-backside-heel-orb-rule: the heel orbs follow the leg rule in the mains' orb test

Status: ready
Pair: low (recommended: one constexpr predicate and two call sites in `animation`; every decision written down; no sim, wire or thread change)
Order: the next backside plan. Independent of the render sub-plan of `PLAN-backside-thruster-fields`, which is still being planned (disjoint files).
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "it is paramount that all thrusters fire at their directions (...) e.g., main to downward forward due to legs: legs shall be animated to point forward (out of scope, but flagged)".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions). No deviation or under-playtest file touches thruster fields. Presentation only: no simulation code reads a field of fire.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The medium's and heavy's mains go dark in a narrow band of exhaust directions just forward of straight down, although their fields allow it (ISSUE 26-11-25-17). The cause is the orb test of the firing rule: the 3 m column grazes the heel orbs on the feet. The developer's rule is that the legs are not a blocker for the mains' forward-and-down jets. The heel orbs ride the feet, so this plan extends the rule to them, through one shared predicate.

## Scope

- In:
  1. A new constexpr predicate `isThrusterOrbObstacle(role, other, exhaust)` in `src/unbound/animation/thruster_exhaust.hpp`, beside the leg rule.
  2. `thrusterPodAllows` and `thrusterFieldViolations` (`src/unbound/animation/thruster_firing.{hpp,cpp}`) skip an orb `j` whenever the predicate says it does not block.
  3. ISSUE 26-11-25-17 closes: the coder deletes the issue file and its one code link.
- Out:
  - Moving the legs (ISSUE 26-11-25-16, which now also covers the heel orbs).
  - The directions between jets where a main is blocked by a main of its own cluster (see Current state, probe rf-1b). They are not this issue's band and are not promised; on landing the orchestrator files them (Out of scope / follow-ups).
  - Drawing slid orbs and flames (the render sub-plan of `PLAN-backside-thruster-fields`).

## Current state

Cited from the code at 5bcfd84.

- `src/unbound/animation/thruster_exhaust.hpp` (target `//src/unbound/animation:thruster_exhaust`):
  - `isThrusterObstacle(kind)`, then `isThrusterObstacle(kind, role)`;
  - `isThrusterObstacle(kind, role, exhaust)` (lines 68–82): for a main role (`isMainThruster`), a leg part does not block an exhaust with `exhaust.y > 0 && exhaust.z < 0`. It carries `\todo ISSUE 26-11-25-16`.
  - The header already includes `thruster_placement.hpp` (`isMainThruster`, `isHeelThruster`) and `vec3.hpp`.
- `src/unbound/animation/thruster_firing.cpp`:
  - `thrusterPodAllows` (line 186) computes `b`, the pod's bone components of `v`. It returns false when `flameClearsOrb(center, r_index, v, length, slid(j), r_j)` fails for any `j != index`.
  - `thrusterFieldViolations` (line 272) pushes `{i, k, k_orb, j}` for every `j != i` whose `flameClearsOrb(center, r_i, d, length, slidCenter(suit, pods[j], d), r_j)` fails, with `d = thrusterJetDirection(k, side_i)` (body frame; at rest a chest pod's bone axes are the body axes).
- `src/unbound/animation/thruster_firing.hpp:214-223`: the Doxygen of `thrusterPodAllows`, with `\todo ISSUE 26-11-25-17` at line 223, the only code link of that issue. Lines 258–267: the Doxygen of `thrusterFieldViolations`.
- Probe rf-1 (`generated/probe/rf-1/`, BASE 5bcfd84) measured the band.
  - Sanity: its margin rule reproduced `thrusterPodAllows` on every direction (0 mismatches), and it reproduced the issue's band.
  - Chest-frame exhaust `(0, sin a, −cos a)`, a = 0..30°, refused although forbidden 0 and cell bit set:
    - medium `k_main_upper` at a = 5..11° (the band is wider than the issue says);
    - heavy `k_main_lower` 6..12°, `k_main_upper` 6..11°, `k_main_lower_outer` 7..11°, `k_main_rear` 12..15°;
    - the light: none.
  - Every refusal's blocker is a heel orb (`k_heel_outer` or `k_heel_inner`), worst −36.1 mm (medium upper at 8°).
- Probe rf-1b (`generated/probe/rf-1b/`, BASE 5bcfd84, rf-1's patch plus the rule) applied the rule.
  - Sanity: rf-1's rows reproduced.
  - With a heel orb ignored whenever `b.y > 0 && b.z < 0`, every main pod of every suit passes the whole sweep wherever its field and cell allow.
  - In a cone of forward-and-down directions at any azimuth (a = 1..40°, φ = −90..90° in 15° steps), the remaining refusals are all blocked by another main of the same cluster:
    - medium `k_main_upper` toward its inner side (φ 45..90° inward, a ≥ 11°, by `k_main_lower`, worst −23.8 mm);
    - heavy `k_main_upper` (φ 45..75° inward, a ≥ 22°, by `k_main_lower_outer`, −11.7 mm);
    - heavy `k_main_rear` (φ ±30..45°, a 33..40°, −15.3 mm).

  These lie between jets, not on them; the strict field at the 26 jets is empty.

## Design

All in `src/unbound/animation/`. No BUILD change: `thruster_firing` already depends on `thruster_exhaust`, and `thruster_exhaust` on `//unbound/modelling:thruster_layout`. No new edge.

- The predicate lives in `thruster_exhaust.hpp`, directly after `isThrusterObstacle(kind, role, exhaust)`, and uses the same sign test. The leg rule and the heel-orb rule are one rule and must read alike.
- `thrusterPodAllows`: in the loop over `j`, `if (!isThrusterOrbObstacle(specs[index].role, specs[j].role, b)) continue;` before the `flameClearsOrb` test. `b` is the pod's bone components of `v`, already computed.
- `thrusterFieldViolations`: the same skip, with `d` as the exhaust (`isThrusterOrbObstacle(pods[i].role, pods[j].role, d)`). At rest the strict field is empty today, so this changes no result. It keeps the two orb tests on one predicate.
- `\todo ISSUE 26-11-25-17` leaves `thrusterPodAllows`' Doxygen, and the coder deletes `docs/issues/low-26-11-25-17-medium-upper-mains-dark-band.md`.
- `isThrusterOrbObstacle` carries the existing legs link, `/// \todo ISSUE 26-11-25-16 Legs do not move forward for the mains' down-forward jets; flames pass the legs`, the same line as on the leg-rule overload.

### Public API sketch

`src/unbound/animation/thruster_exhaust.hpp`, after `isThrusterObstacle(kind, role, exhaust)`:

```cpp
/// \brief Whether the orb of role `other` blocks the exhaust of an orb of role `role` along
///   `exhaust` (`role`'s bone axes): true, except that for a main role (`isMainThruster(role)`) a
///   heel orb (`isHeelThruster(other)`) does not block an exhaust with `exhaust.y > 0` and
///   `exhaust.z < 0`. The heel orbs ride the feet, and the legs are not a blocker for the mains'
///   forward-and-down jets (`isThrusterObstacle(kind, role, exhaust)`, the same sign test).
///   Strict inequalities: `exhaust.y == 0` or `exhaust.z == 0` blocks. Every other pair (a heel or
///   shoulder or waist `role`, any non-heel `other`) blocks. Scale-invariant in `exhaust`. Pure,
///   constexpr.
/// \todo ISSUE 26-11-25-16 Legs do not move forward for the mains' down-forward jets; flames pass
/// the legs
[[nodiscard]] constexpr bool isThrusterOrbObstacle(ThrusterRole role, ThrusterRole other,
                                                   Vec3<double> const& exhaust);
```

`src/unbound/animation/thruster_firing.hpp`, `thrusterPodAllows`: the clause "and `flameClearsOrb(...)` for every `j != index`" becomes "and `flameClearsOrb(...)` for every `j != index` with `isThrusterOrbObstacle(role_index, role_j, b)` (thruster_exhaust.hpp; a heel orb does not block a main's forward-and-down exhaust)". The rest of the sentence is unchanged; the `\todo ISSUE 26-11-25-17` line goes.

`thrusterFieldViolations`: "and `{i, k, k_orb, j}` for every `j != i` with `isThrusterOrbObstacle(role_i, role_j, d)` and `!flameClearsOrb(...)`". The rest is unchanged.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `thruster_exhaust.hpp` (one constexpr function added) | `//src/unbound/animation:thruster_exhaust` | 75 of 1624 |
| `thruster_firing.hpp` (Doxygen only) | `//src/unbound/animation:thruster_firing` | 70 |

- Files: `thruster_exhaust.hpp`, `thruster_firing.hpp`, `thruster_firing.cpp`, and the deleted issue file.
- Module: `animation` only.
- About 15–30 coder turns.

### Derived data

None. No table, mesh, carve or disk data reads the orb test.
- `buildThrusterClearance` and `suitExhaustRays` do not call `flameClearsOrb`.
- The strict field (`suitThrusterFieldViolations`) stays empty.

## Acceptance criteria

1. `isThrusterOrbObstacle` exists in `thruster_exhaust.hpp`, constexpr, with the sketch's Doxygen.
2. `thrusterPodAllows` and `thrusterFieldViolations` skip `j` exactly when `!isThrusterOrbObstacle(...)` (`grep -n isThrusterOrbObstacle src/unbound/animation/thruster_firing.cpp` prints two lines). No second sign test is written in `thruster_firing.cpp`.
3. `grep -rn "26-11-25-17" src unbound tests docs/issues` prints nothing, and the issue file is gone.
4. `suitThrusterFieldViolations` is empty on every suit (the existing test, still green).
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`isThrusterOrbObstacle(role, other, exhaust)`, every pair of `ThrusterRole` values:
- `role` main, `other` heel: false for an exhaust with `y > 0 && z < 0` (e.g. `(0, 1, -1)`, `(1, 0.2, -3)`, and scaled by 0.01 and by 100); true for `y == 0` or `z == 0` (`(0, 0, -1)`, `(0, 1, 0)`), for `y < 0` or `z > 0` (`(0, -1, -1)`, `(0, 1, 1)`), and at one step inside each boundary (`y = 1e-9, z = -1` false; `y = -1e-9, z = -1` true).
- `role` main, `other` not heel: true for every sampled exhaust.
- `role` not main (shoulder, waist, heel): true for every `other` and exhaust.
- Usable in a `static_assert` (constexpr).

`thrusterPodAllows`, at rest (`restInputs`-style pods on the identity frame, the rest clearance table), for every suit and every main pod:
- Along `(0, sin a, −cos a)` for a = 0..30° in 1° steps, it returns true wherever `!thrusterForbidden(...)` and the clearance cell bit is set (the issue's band closed on every suit; probe rf-1b).
- It still returns false when a non-heel orb blocks. Show this on one constructed case: two pods placed so that one's column passes through the other's ball. Use a synthetic pod list built from `suitThrusters` rows with a moved centre, not a measured direction.
- A heel orb still blocks a main's exhaust that is not forward-and-down. Constructed case: a heel orb moved straight below a main, exhaust `(0, 0, -1)`, returns false.

`thrusterFieldViolations`: empty on every suit at `k_thruster_flame_length` (existing). One constructed case: a heel orb moved into a main's forward-and-down jet column produces no `k_orb` entry for that pair, while a main moved into the same column does.

Tests that pin the old rule change with it:
- `tests/render_sim/thruster_orbs_step_world_test.cc` (around line 212) asserts that every firing orb's flame clears every orb. It skips the pairs the predicate exempts.
- `thruster_firing_test`'s and `thruster_layout_check_test`'s `thrusterPodAllows` expectations are re-checked against the new clause.

Must not test the probe's margins or band limits as literals, or which heel orb blocks.

Smoke: through `thrusterFiring` at rest on the medium, with a lit demand whose exhaust is the chest-frame `(0, sin 8°, −cos 8°)`, both `k_main_upper` pods fire. Before the change they did not (rf-1: the worst angle).

## Playtest steps

P-REN-129 (the orchestrator files it; next free REN number at 5bcfd84):
- Medium suit, any faction, `suit_model = mesh`.
- Hover, then jet downward while easing forward a little, so the flames lean just forward of straight down.
- Correct: the two upper mains (at the waist, outside the lower pair) stay lit through the whole lean, together with the lower mains.
- Wrong: the upper mains flicker dark for a moment as the lean passes a few degrees forward.
- Flames visibly passing the heel orbs on the boots are expected (ISSUE 26-11-25-16).

## Sequencing

1. `thruster_exhaust.hpp`: `isThrusterOrbObstacle` with its Doxygen. Builds.
2. `thruster_firing.cpp`: the two skips. `thruster_firing.hpp`: the two Doxygen clauses; drop the `\todo ISSUE 26-11-25-17` line. Delete the issue file. Builds.
3. Run the merge-gate scripts; hand off.

No coder step touches tests or merges. Disjoint from the render sub-plan's files. Do not run in parallel with another plan that edits `thruster_firing.{hpp,cpp}` or `thruster_exhaust.hpp`.

On landing, the orchestrator:
- extends ISSUE 26-11-25-16's title and text to the heel orbs: "flames pass the legs and the heel orbs";
- files a low issue "Mains blocked between jets by their own cluster" (area animation; `thrusterPodAllows`) with rf-1b's three cases (medium `k_main_upper` inward by `k_main_lower`, heavy `k_main_upper` inward by `k_main_lower_outer`, heavy `k_main_rear` at φ ±30..45°), done when those directions fire or are shown unreachable in play;
- updates `docs/status/presentation.md`'s main-field sentence: the heel orbs, like the legs, do not block a main's forward-and-down exhaust.

## Out of scope / follow-ups

- Mains refused between jets by an orb of their own cluster (rf-1b cone). A slide interpolation or cell question; the issue above.
- Leg animation (ISSUE 26-11-25-16).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real precondition (any exhaust, scale-invariant).
- [x] Every number has a source (rf-1, rf-1b; BASE 5bcfd84; sanity passed in both).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The premise (heel orbs are the band's only blocker; the rule closes the sweep on every main) carries probe results.
- [x] P-REN-129 is the next free REN number; ISSUE 26-11-25-16 and -17 exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; one module.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
