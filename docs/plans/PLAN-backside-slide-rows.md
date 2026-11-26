# PLAN-backside-slide-rows: role-neutral slide-table names and the own-cluster refusals on record

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md: "it is paramount that all thrusters fire at their directions (...) same for main thruster cluster hitting \"itself\", a slight tilting of the plane a main thruster cluster orbs are on should do the trick."
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions, `unbound/modelling/suit/thruster_field.hpp`). No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

- Give the slide table role-neutral names, now that the shoulder has rows in it too.
- Write into `thrusterPodAllows`' contract the main exhausts it refuses because an orb of the same cluster is in the flame, with how many and how deep. Probes rf-3 and rf-4 show that slide rows cannot remove those refusals without new ones. The issue stays open for the cure the backlog itself names, tilting the cluster's orb plane, which is the developer's call.

## Decided

- With the developer (earlier session): the rename is in scope. ISSUE 26-11-25-16 (legs for down-forward jets) is out.
- Planner, 2026-11-26 (developer away; rule fixed before probe rf-4): no slide row is added. The refusals are recorded as measured residuals in `thrusterPodAllows`' Doxygen. ISSUE 26-11-25-19 stays open with the probe's finding; the orchestrator rewrites it after the merge.

## Scope

- In:
  - Rename in `unbound/modelling/suit/thruster_slide.hpp` and every reference:
    - `MainJetSlide` → `JetSlide`;
    - `k_main_jet_slides` → `k_jet_slides`;
    - `MainSlideAnchor` → `TrunkSlideAnchor`;
    - `k_main_slide_anchors` → `k_trunk_slide_anchors`.
  - The measured own-cluster refusals, added to `thrusterPodAllows`' Doxygen (src/unbound/animation/thruster_firing.hpp).
- Out:
  - Any new or changed slide row.
  - Tilting the cluster plane (orb centres in `suitThrusters`): a layout change with its own relation tests, for the developer.
  - Renaming test suite names such as `TEST(MainJetSlides, ...)` (tester-owned strings; they may stay).
  - ISSUE 26-11-25-16.

## Current state

- `unbound/modelling/suit/thruster_slide.hpp` (header-only target `//unbound/modelling:thruster_slide`) defines:
  - `struct MainJetSlide`;
  - `inline constexpr std::array<MainJetSlide, 31> k_main_jet_slides` (main and shoulder rows);
  - `struct MainSlideAnchor`;
  - `inline constexpr std::array<MainSlideAnchor, 7> k_main_slide_anchors`.

  The identifiers appear 8 times in the header itself.
- Other references to rename, at bb79241:
  - `unbound/modelling/suit/thruster_field.hpp:60` (Doxygen of `k_main_field_exceptions`);
  - `unbound/modelling/suit/thruster_slide_test.cc` (34 lines);
  - `src/unbound/render/thruster_root_test.cc:1206` (the `TEST(ThrusterRoot, MainSlideAnchorsEqualTheRightTwinRoots)` body; keep the suite and test name);
  - `src/unbound/render/entity_effects_test.cc:1198`;
  - `src/unbound/animation/thruster_housing_test.cc:346`;
  - `docs/MAP.md:105` (orchestrator-owned; updated after the merge).
- `thrusterPodAllows` (thruster_firing.hpp, about line 226) refuses an exhaust when any obstacle orb, at its slid centre, sits in the flame column. It carries `\todo ISSUE 26-11-25-19`.

### Probes rf-3 and rf-4

rf-4 is at BASE bb79241, `generated/probe/rf-4/`, cumulative over rf-3.

Sanity:
- rf-3 reproduces rf-1b's cone counts exactly: medium `k_main_upper` 105 of 508; heavy `k_main_upper` 49 of 520; heavy `k_main_rear` 16 of 465; every other main 0.
- In rf-4 every `k_main_lower` and `k_main_lower_outer` pod has 0 own-cluster refusals, and the twins are equal.

Own-cluster refusals: directions within 45° of straight down (3240, every 5° of azimuth, every degree of tilt), open in the clearance table and inside the field, that `thrusterPodAllows` refuses while a main orb of the same suit is in the flame. Per twin pod:

| suit, role | refused | deepest (mm, flame column into the blocking orb) | at exhaust (right twin, body axes) | blocker |
|---|---|---|---|---|
| medium `k_main_upper` | 510 of 3240 | 34.5 | (0.664, 0.242, -0.707) | `k_main_lower` |
| heavy `k_main_upper` | 225 of 3240 | 17.7 | (0.664, 0.242, -0.707) | `k_main_lower_outer` |
| heavy `k_main_rear` | 56 of 3240 | 24.0 | (-0.354, 0.612, -0.707) | `k_main_lower_outer` |

Slide rows tried (one row per role, 5 mm steps to 200 mm; then pairs in 10 mm steps):
- Only jet (-1, 0, -1) clears a role: medium `k_main_upper` at 167 mm (today 67), heavy `k_main_upper` at 132 mm (today 77).
  - Medium: 28 new own-cluster refusals on the other pods, and 40 open directions lost.
  - Heavy: 12 new refusals and 84 open directions lost.
- No single row or pair clears the heavy's `k_main_rear`. Its best row (jet (0, 0, -1), 200 mm) leaves 8 refusals and adds 2 elsewhere.
- No pair passes for any role.

So no row set meets the rule (role cleared, no new refusal, no open direction lost). In play a refused orb only stays dark: the cluster's other orbs still fire along the exhaust.

## Design

- A pure rename, no behaviour change. Header-only data: the four identifiers keep their types, values and order.
- Doxygen of `TrunkSlideAnchor`: "Where a main role's trunk leaves the ridge at rest" stays (only main roles have anchors; the name says what it anchors, the trunk).
- `thrusterPodAllows` Doxygen: append a paragraph after the `\pre` line (before the `\todo`):

```cpp
/// \detail Measured residual (not a contract violation): within 45 degrees of straight down
///   some exhausts are refused because a main orb of the same cluster sits in the flame,
///   counted over 3240 directions (every 5 degrees of azimuth, every degree of tilt) per twin:
///   medium `k_main_upper` 510, deepest 34.5 mm into `k_main_lower`; heavy `k_main_upper` 225,
///   17.7 mm into `k_main_lower_outer`; heavy `k_main_rear` 56, 24.0 mm into
///   `k_main_lower_outer`. Every other main refuses none for this reason. No slide row of
///   `k_jet_slides` clears them without refusing others; the refused orb stays dark while the
///   cluster's other orbs fire.
```

### Public API sketch

The renamed declarations keep their Doxygen text, with the names replaced:

```cpp
/// \brief One non-zero slide: (unchanged text)
struct JetSlide { suit::SuitType suit; ThrusterRole role; JetDirection jet; I32 distance_mm; };

/// \brief Every non-zero slide, by suit, role, then jet index: (unchanged text)
inline constexpr std::array<JetSlide, 31> k_jet_slides{{ /* unchanged rows */ }};

/// \brief Where a main role's trunk leaves the ridge at rest: (unchanged text)
struct TrunkSlideAnchor { suit::SuitType suit; ThrusterRole role; FrameOffsetMm root; };

/// \brief The anchor of every main role of every suit, by suit then role.
inline constexpr std::array<TrunkSlideAnchor, 7> k_trunk_slide_anchors{{ /* unchanged rows */ }};
```

`thrusterJetSlideMm` and `thrusterSlideMm` keep their names and signatures. Their Doxygen names the new identifiers.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `unbound/modelling/suit/thruster_slide.hpp` | `//unbound/modelling:thruster_slide` | 81 |
| `unbound/modelling/suit/thruster_field.hpp` (Doxygen only) | `//unbound/modelling:thruster_field` | included by thruster_slide; same set |
| `src/unbound/animation/thruster_firing.hpp` (Doxygen only) | `//src/unbound/animation:thruster_firing` | 77 |

Size: 3 headers, plus 4 test files that reference the old names, which the coder must update to keep the build green (identifier references only, no assertion changes). That is 7 files, 2 modules (modelling, animation and its tests, render tests) and about 20 coder turns. The rename and the Doxygen paragraph share one rebuild if they go in back to back.

### Derived data

None: no row, anchor or orb changes, so no clearance table, thruster layout or relation-test margin moves.

## Acceptance criteria

1. `grep -rn 'MainJetSlide\|k_main_jet_slides\|MainSlideAnchor\|k_main_slide_anchors' src unbound tools` finds only test suite or test names (the first argument of `TEST(`), no identifier use.
2. `k_jet_slides` and `k_trunk_slide_anchors` hold the same rows in the same order as before (`git diff` shows only the renamed identifiers on those lines).
3. `thrusterPodAllows`' Doxygen carries the measured-residual paragraph from Design, and the `\todo ISSUE 26-11-25-19` line stays.
4. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` are green.

## Test contract

No behaviour changes, so the tester adds nothing. The existing `thruster_slide_test`, `thruster_root_test`, `thruster_housing_test`, `entity_effects_test` and `thruster_firing_test` must pass unchanged apart from the renamed identifiers. Do not add a test that pins the residual counts or depths (measured, not promised).

## Playtest steps

None new. The refused directions are an orb staying dark among firing ones; P-REN steps on the main fields already cover the look.

## Sequencing

1. **`modelling: role-neutral slide table names`.** Rename in thruster_slide.hpp and thruster_field.hpp, and update the identifier references in the four test files in the same commit, so the tree stays green.
2. **`animation: own-cluster refusals on record`.** Add the Doxygen paragraph in thruster_firing.hpp.

Independent of every other open plan; disjoint files.

After the merge the orchestrator:
- updates `docs/MAP.md:105`;
- rewrites ISSUE 26-11-25-19: slide rows cannot clear the refusals (probe rf-4, figures above). It stays open for tilting the cluster plane (backlog) or the developer's acceptance.

## Open questions

None.

## Ready checklist (planner)

- [x] Renamed declarations keep their Doxygen; no new function.
- [x] Every number from probe rf-4 (BASE bb79241) with its sanity line passed (rf-1b's counts reproduced exactly by rf-3).
- [x] Current state cited from files read at bb79241.
- [x] Derived data: none.
- [x] Issue ID exists; no playtest step; no "with tests" in coder steps (the test edits are mechanical renames that keep the build green).
- [x] No new dependency edge.
- [x] Blast radius filled in; under the size limit.
- [x] Presentation only.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
