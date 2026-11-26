# PLAN-backside-heavy-bends: the heavy's main trunks bend gently at rest

Status: ready
Pair: low (recommended: one field, one constant array and one inline function in `thruster_root.hpp`, three call sites, two Doxygen blocks; every number probe-checked against the whole suite including the `manual` targets; render only)
Order: the next backside plan, the last before `PLAN-backside-handover`.
Backlog source: docs/backlog/final-backside-redesign.md (the backside series), and ISSUE 26-11-16-01 (d) and ISSUE 26-11-24-18.
Concept sources: none (presentation geometry). No guidance row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

At rest the heavy's corner and rear main trunks bend tighter than their own radius (least bend radius 0.52 to 1.23 stalk radii). The cause is the arrival cap that keeps the heavy's upper mains out of the small stows when they point down.

The developer decided:
- the cap follows the trunk's axis: long (60 mm) when the orb points backward, as at rest; today's 35 mm when it points level-forward or forward;
- so the rest trunks curve gently, and the downward jets still clear the guns;
- ISSUE 26-11-24-18 (the heavy's eight trunks read as one bundle) is accepted as the heavy's look and closes. Probe hr-2 found no root layout on today's foot that separates them.

## Scope

- In:
  1. `ThrusterRoot::arrival_reach_long_mm` (new field), `k_root_arrival_reach_long_mm` (new, per suit: light 35, medium 35, heavy 60), and `thrusterArrivalReachMm(root, axis)` (new inline function) in `src/unbound/render/thruster_root.hpp`.
  2. `thrusterRoots` fills the new field (`thruster_root.cpp`): main pods `k_root_arrival_reach_long_mm[suit]`, the waist `k_root_arrival_reach_mm`, every other pod `+inf` (default).
  3. `ThrusterPodPose::arrival_reach_long_mm` (new field) in `src/unbound/render/entity_effects.hpp`. `thrusterPodPoses` copies it from the root. `slewedThrusterPodPoses` sets each pod's `arrival_reach_mm` from its drawn axis through `thrusterArrivalReachMm`.
  4. `thrusterRoots`' bend clause covers every suit: "every main trunk at `k_thruster_idle_axis` has a least radius of curvature of at least `k_thruster_stalk_radius_mm`".
  5. ISSUE 26-11-24-18 closes (developer: accepted). ISSUE 26-11-16-01 loses item (d); its item (c) (taste points) stays open.
- Out:
  - Moving any root, the slot rule or row spacing (hr-1, hr-2: no gain within the foot).
  - The light's and the medium's caps: they keep 35 everywhere (`long == short`).
  - Bends on non-rest jets: unchanged from today (hr-4: worst 0.35–0.42 stalk radii over the allowed jets, identical to the base run of hr-3), not promised.

## Current state

Cited from the code at 4afc127.

- `src/unbound/render/thruster_root.hpp`:
  - `k_root_arrival_reach_mm = 35.0` (lines 27–32, with `\todo ISSUE 26-11-16-01` at line 30);
  - `struct ThrusterRoot{bone, point, tangent, arrival_reach_mm = +inf}` (lines 44–50);
  - `thrusterRoots`' Doxygen: main pods have `arrival_reach_mm == k_root_arrival_reach_mm` (lines 66–67), the waist too (line 83–84), every other pod `+inf` (line 104). The trunk is `thrusterStalk(point, tangent, c, e, depth, r, arrival_reach_mm)` (line ~107). The bend clause reads "on the light and the medium every main trunk at `k_thruster_idle_axis` has a least radius of curvature of at least `k_thruster_stalk_radius_mm` (as found; not on the heavy)" (lines 137–138). `\todo ISSUE 26-11-24-18` sits at line 161.
- `src/unbound/render/thruster_root.cpp`:
  - the side-mirroring helper rebuilds a root with `.arrival_reach_mm = root.arrival_reach_mm` (line 58);
  - `waistRoot` sets `.arrival_reach_mm = k_root_arrival_reach_mm` (line 125), and so does `mainRoot` (line 185).
- `src/unbound/render/entity_effects.hpp`:
  - `ThrusterPodPose::arrival_reach_mm` (line 386);
  - `thrusterPodPoses`' Doxygen "`arrival_reach_mm = R.arrival_reach_mm`" (line 416);
  - `slewedThrusterPodPoses`' Doxygen ("`torso`, `count` and every other pod field are those of `poses`").
- `entity_effects.cpp`: `thrusterPodPoses` copies the root's cap (line 431). `thrusterPodStalk` passes `pod.arrival_reach_mm` to `thrusterStalk` (line 478). In `slewedThrusterPodPoses` a main pod's bone is the chest, which is also its root's bone, so `pod_aim.axis_in_bone` is the axis in the root bone's components.
- Probes, all under `generated/probe/`, BASE 4afc127:
  - hr-1: slot permutations; no gain.
  - hr-2: root spread, inner x and caps over 768 configurations. A 60 mm cap fixes the idle bends with every idle clearance holding; no layout separates the trunk silhouettes.
  - hr-3: a fixed 60 mm cap on the heavy mains. The whole suite passes, manual targets included, except that the heavy's upper mains, along straight down, forward-down and inward-forward-down, enter a stowed gun (16.96 mm against the 25 mm clause, 8 mm deep), and the rear mains straight down by 0.4 mm. Sanity: on the base, the heavy upper, outer and rear idle bends are 0.52 / 1.23 / 0.70.
  - hr-4: exactly this plan's rule. All 206 targets run; the four `manual` render targets pass (`pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test`, `suit_mesh_quality_test`).
    - Only two `entity_effects_test` pins fail: `SlewedThrusterPodPosesTest.KeepsEveryPodsArrivalReach` and `…EveryFieldButCentreAxisAndFiringIsTheInputs`, which assert the slewed pose keeps the input cap.
    - Heavy idle bends: `k_main_lower` 4.15, `k_main_upper` 1.06, `k_main_lower_outer` 3.16, `k_main_rear` 1.99 stalk radii.
    - Sanity: the idle rows equal hr-3's fixed-60 run; no light or medium trunk changed.
  - The tightest margins: the heavy `k_main_upper` idle bend at 1.06; the stow clearance at the rest axis about 1.0 mm (hr-2, the identity layout at 60).

## Design

All in `src/unbound/render/`. No BUILD change, no new edge.

### Public API sketch

`thruster_root.hpp`, beside `k_root_arrival_reach_mm`:

```cpp
/// \brief The longest arrival handle (mm) of a main trunk whose exhaust axis points backward, per
///   suit (light, medium, heavy): `thrusterArrivalReachMm` lengthens `k_root_arrival_reach_mm`
///   toward it as the axis turns backward, so the heavy's trunks curve gently at rest while a
///   trunk pointing down or forward keeps the short handle that keeps it out of the stows
///   (measured; the light and the medium keep the short handle everywhere).
inline constexpr std::array<double, 3> k_root_arrival_reach_long_mm{35.0, 35.0, 60.0};
```

`ThrusterRoot` gains, after `arrival_reach_mm`:

```cpp
    /// The arrival handle's cap (mm) for a backward-pointing exhaust: `+inf` but on a main or
    /// waist pod; equal to `arrival_reach_mm` but on the heavy's mains.
    double arrival_reach_long_mm = std::numeric_limits<double>::infinity();
```

After the struct:

```cpp
/// \brief The arrival cap (mm) of `root`'s trunk toward exhaust `axis` (the root bone's
///   `(right, forward, up)` components, any non-zero length): `arrival_reach_mm` when
///   `arrival_reach_long_mm` is not finite or equals it; otherwise `arrival_reach_mm + (long -
///   arrival_reach_mm) s` with `s = clamp(-sqrt(2) axis.y / |axis|, 0, 1)`. So the long cap from a
///   forward component of `-sqrt(2)/2 |axis|` backward (the rest axis `k_thruster_idle_axis`
///   included), the short cap at a forward component of 0 or more (straight down, level, forward),
///   linear in between. Continuous and scale-invariant in `axis`. Pure.
/// \pre `axis` non-zero.
[[nodiscard]] double thrusterArrivalReachMm(ThrusterRoot const& root, Vec3<double> const& axis);
```

It may be `inline` in the header or defined in `thruster_root.cpp`.

`thrusterRoots`' Doxygen:
- main pods: "`arrival_reach_mm == k_root_arrival_reach_mm`, `arrival_reach_long_mm == k_root_arrival_reach_long_mm[suit]`";
- the waist: "`arrival_reach_long_mm == arrival_reach_mm`";
- every other pod: both `+inf`.
- The trunk sentence: "`thrusterStalk(point, tangent, c, e, depth, r, thrusterArrivalReachMm(root, e))`". The trunk clauses then read that cap; hr-4 found them all holding.
- The bend clause becomes: "every main trunk at `k_thruster_idle_axis` has a least radius of curvature of at least `k_thruster_stalk_radius_mm` (as found: the heavy's `k_main_upper` 1.06 of it)".
- The `\todo ISSUE 26-11-24-18` line goes.

`k_root_arrival_reach_mm`'s `\todo ISSUE 26-11-16-01` stays (item (c) is open). Its `\brief` gains: "the short cap; see `k_root_arrival_reach_long_mm`".

`entity_effects.hpp`:
- `ThrusterPodPose` gains `double arrival_reach_long_mm = std::numeric_limits<double>::infinity();` with "the root's `arrival_reach_long_mm`".
- `thrusterPodPoses`' Doxygen: "`arrival_reach_mm = R.arrival_reach_mm`, `arrival_reach_long_mm = R.arrival_reach_long_mm`".
- `slewedThrusterPodPoses`' Doxygen adds: "`arrival_reach_mm = thrusterArrivalReachMm(r, aims[i].axis_in_bone)` with `r` the root caps of `poses.pods[i]` (`arrival_reach_mm`, `arrival_reach_long_mm`), so the trunk's arrival follows its drawn axis". The "every other pod field" sentence excludes `arrival_reach_mm`.

Implementation:
- `thruster_root.cpp`: the mirroring helper (line 58) copies `arrival_reach_long_mm`; `waistRoot` sets it to `k_root_arrival_reach_mm`; `mainRoot` sets it to `k_root_arrival_reach_long_mm[toUnderlying(suit)]`.
- `entity_effects.cpp`: `thrusterPodPoses` copies it (line 431). `slewedThrusterPodPoses`' second loop sets `result.pods[i].arrival_reach_mm` as documented. `thrusterPodStalk` stays as is (it reads the pose's `arrival_reach_mm`).

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `thruster_root.hpp` | `//src/unbound/render:thruster_root` | 27 of 1628 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |

- Files: those two headers, `thruster_root.cpp`, `entity_effects.cpp`, and the issue files.
- Module: `render`.
- About 20–40 coder turns.

### Derived data

None baked. The trunks are built per frame; the roots and the slide anchors are unchanged.

## Acceptance criteria

1. The new constant, field and function exist with the sketch's Doxygen. `thrusterRoots` fills the field as stated.
2. `slewedThrusterPodPoses` sets `arrival_reach_mm` from the drawn axis through `thrusterArrivalReachMm`. No second copy of the blend formula exists (`grep -rn "sqrt2" src/unbound/render/entity_effects.cpp` finds none for it).
3. `thrusterRoots`' bend clause covers every suit. `grep -rn "26-11-24-18" src unbound tests docs/issues` prints nothing.
4. `docs/issues/low-26-11-16-01-thruster-trunk-transition.md` no longer lists item (d), and its "Done when" names only the developer's ruling on (c). The orchestrator edits the issue; the coder only removes code links of closed issues.
5. `tools/run_tests.sh` (which runs the `manual` targets through `//:smoke`), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`thrusterArrivalReachMm`:
- returns `arrival_reach_mm` when `arrival_reach_long_mm` is `+inf` or equal to it, for any axis;
- the long cap for every axis whose forward component is at most `-sqrt(2)/2` of its length, including `k_thruster_idle_axis` and `(0, -1, 0)`;
- the short cap for every axis with forward component 0 or more (`(0, 0, -1)`, `(0, 1, -1)`, `(1, 0, 0)`);
- at forward share `-sqrt(2)/4` (half way), the mean of the two;
- scale-invariant (axis ×0.01, ×100);
- continuous (a 1e-6 step moves it by less than 1e-3 mm);
- `\pre` violation (zero axis) not tested.

`thrusterRoots`, every suit:
- main pods: `arrival_reach_long_mm == k_root_arrival_reach_long_mm[suit]`, `arrival_reach_mm == k_root_arrival_reach_mm`;
- the waist: equal caps;
- shoulders and heels: both `+inf`;
- left and right twins equal.

The bend clause on every suit's main trunks at the rest axis, built with `thrusterArrivalReachMm(root, k_thruster_idle_axis)`. The trunk tests' helpers build each trunk with `thrusterArrivalReachMm(root, axis)`.

`slewedThrusterPodPoses`: the two pins of hr-4 are rewritten.
- `arrival_reach_mm` equals `thrusterArrivalReachMm` of the input caps and the drawn axis in bone components.
- `arrival_reach_long_mm` and every other field but centre, axis, firing and `arrival_reach_mm` are the input's.
- On light and medium, `arrival_reach_mm` is unchanged by slewing.

Smoke: a heavy agent at rest (no jet): every main pod's drawn `arrival_reach_mm` is the long cap. While jetting straight up (exhaust straight down) and settled, every firing main pod's is the short cap.

Must not test 60 or 35 as literals (read the constants), or the measured bend values.

## Playtest steps

P-REN-133 (the orchestrator files it; next after P-REN-132):
- Heavy suit, CORE and DEEP, mesh. At rest, seen from behind and from the side.
  - Correct: the corner and rear main trunks curve smoothly into their orbs, with no kinks or tight elbows.
  - Wrong: a sharp elbow near an orb.
- Jet straight up, then dive forward.
  - Correct: the trunks reshape smoothly as the orbs turn, with no jump.
  - Wrong: a trunk visibly entering a stowed gun.

## Sequencing

1. `thruster_root.hpp`: the constant, field, function, Doxygen. `thruster_root.cpp`: the three sites. Builds.
2. `entity_effects.hpp`: the field and Doxygen. `entity_effects.cpp`: the copy and the slewed cap. Builds. The two slewed-pose pins fail until the tester's round.
3. Remove the `\todo ISSUE 26-11-24-18` line and delete `docs/issues/low-26-11-24-18-heavy-main-rows-unreadable.md`. Run the merge-gate scripts; hand off.

No coder step touches tests or merges. Not in parallel with another plan editing `thruster_root.*` or `entity_effects.*`.

On landing, the orchestrator:
- trims ISSUE 26-11-16-01 to item (c);
- updates `docs/status/presentation.md`'s trunk sentence: the heavy's main trunks lengthen their arrival when pointing backward, so they curve gently at rest;
- notes ISSUE 26-11-24-18 accepted (the bundle look).

## Out of scope / follow-ups

- A fan layout for the heavy (roots beyond today's foot), only if the developer reopens the bundle look.
- `PLAN-backside-handover`, next.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new declaration has `\brief`; `\pre` on the function.
- [x] Every number has a source: hr-3 and hr-4 (BASE 4afc127, sanity passed, the `manual` targets run); 60 from hr-2.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The premise carries hr-4's full-suite run of exactly this rule.
- [x] P-REN-133 follows P-REN-132; issues exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; one module.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
