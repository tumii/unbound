# PLAN-backside-trunk-height: the ridge thruster roots stop following the small tube

Status: ready
Pair: low (two files in one module, one constant replaces one formula, no behaviour change; every value and Doxygen sentence is written below)
Backlog source: docs/backlog/final-backside-redesign.md (series: prerequisite of `PLAN-backside-tube-roots`, step 5 of 9): "the aux arms (...) The roots are vertically centered for the widest guns in the slots." Moving the tube roots must not move the main thruster roots, which today take their height from the small tube's root.
Concept sources: none (presentation geometry; no CSV row involved).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The main and waist thruster roots on the back (`render/thruster_root`) are cast at a height computed from the small slot's tube root. `PLAN-backside-tube-roots` raises those tube roots by 31 mm (light), 29 mm (medium) and 13 mm (heavy). With the coupling in place, that broke four trunk relation tests (probe tube-roots-3). This plan replaces the formula with the same heights as constants, so the trunks stay exactly where they are while the tubes move. `PLAN-backside-main-roots` later gives the main roots their own rule at the ridge's foot.

## Scope

- In: `k_ridge_root_up_mm` (per suit) replaces `k_root_tube_drop_mm` and the formula `u_r = T.base.up - T.radius - k_root_tube_drop_mm` in `thrusterRoots`' ridge rule. The values equal today's formula's results, so every root, knee and trunk stays bit-identical.
- Out: any change of a root, knee, orb or trunk; the tube rows (`PLAN-backside-tube-roots`); the main roots' new rule (`PLAN-backside-main-roots`).

## Current state

- `src/unbound/render/thruster_root.hpp:22-24`: `k_root_tube_drop_mm = 24.0` ("how far a ridge pod's root cast sits below the lower edge of the small slot's carrier tube"). Its only users: `thruster_root.cpp:170` and `thruster_root_test.cc:774` (`grep -rn k_root_tube_drop_mm src unbound tools tests`).
- `thruster_root.hpp:92-118` (`thrusterRoots` detail, ridge pods): "With `u_r = T.base.up - T.radius - k_root_tube_drop_mm`, `x_0 = spineRidgeHalfWidthMm(suit, u_r) + k_root_flank_gap_mm` (...)", `T` the right tube of `k_tube_rows[suit].slots[StowSlot::k_small]`; "So `floor < point.up < T.base.up - T.radius` on a lower-layer or flat root (an upper-layer root within `k_root_layer_mm` of that band)".
- `thruster_root.cpp:168-170` (`ridgeRoot`): `TubeArmGeometry const& tube = k_tube_rows[...].slots[k_small]->right_tube;` then `root_up_mm = plainMm(tube.base.up) - plainMm(tube.radius) - k_root_tube_drop_mm`. `tube` has no other use in `ridgeRoot`.
- Today's small rows (`unbound/modelling/suit/tube_arms.hpp` `k_tube_rows`): light `base.up` 1065, radius 14; medium 1186, 16; heavy 1280, 18. So `u_r` = 1027, 1146, 1238 mm.

## Design

One module (`src/unbound/render`), no new dependency edge (`thruster_root` keeps its `tube_arms` dep for `T` in the Doxygen clause and the stow solids).

### Public API sketch

`src/unbound/render/thruster_root.hpp`: delete `k_root_tube_drop_mm` and its `\brief`; add in its place:

```cpp
/// \brief The height (mm, body frame) the ridge pods' roots of each suit are cast at, indexed by
///   `suit::SuitType` (light, medium, heavy): between the stow floor and the small slot's tubes
///   (engineering; the trunk clauses of `thrusterRoots` are measured at these heights).
inline constexpr std::array<double, 3> k_ridge_root_up_mm{1027.0, 1146.0, 1238.0};
```

In `thrusterRoots`' `\detail`, the ridge-pod rule's "With `u_r = T.base.up - T.radius - k_root_tube_drop_mm`," becomes "With `u_r = k_ridge_root_up_mm[suit]`,". The sentence "So `floor < point.up < T.base.up - T.radius` on a lower-layer or flat root (an upper-layer root within `k_root_layer_mm` of that band)" becomes "On every shipped suit `floor < point.up < T.base.up - T.radius` on a lower-layer or flat root (an upper-layer root within `k_root_layer_mm` of that band), as found, not as a consequence of the rule". `T` keeps its definition (it still names the small tube for that clause). Every other sentence stays.

`thruster_root.cpp` `ridgeRoot`: delete the `tube` declaration; `double const root_up_mm = k_ridge_root_up_mm[toUnderlying(suit)];`. Add `#include <array>` to the header if it is missing.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/thruster_root.hpp` | `//src/unbound/render:thruster_root` | 25 |

Size: 2 source files, 1 module, about 8 coder turns.

### Derived data

None: every root, knee and trunk is unchanged (same `u_r` on every suit). Kernel hash, snapshot, tube rows, stows: untouched.

## Acceptance criteria

- `k_root_tube_drop_mm` no longer exists (`grep -rn k_root_tube_drop_mm src unbound tools tests` is empty after the tester's update); `k_ridge_root_up_mm == {1027, 1146, 1238}` in `thruster_root.hpp`.
- `thrusterRoots(suit)` returns the same roots as before on every suit (every `thruster_root_test` case passes; the lane test reads `u_r` from `k_ridge_root_up_mm`).
- `tools/run_tests.sh` and the three gates pass.

## Test contract

`thruster_root_test.cc`:
- `EachRidgeRootAndKneeLieInTheLaneTheirRankAndSideChoose`: `u_r = k_ridge_root_up_mm[suit]` instead of the tube formula; everything else as today.
- New: for every suit, `floor < k_ridge_root_up_mm[suit]` and `k_ridge_root_up_mm[suit] < T.base.up - T.radius` (`T` the small right tube), the band the header names.
- Must not be tested: the three values as literals beyond the header's own statement (the test derives the band from `suitGeometry` and `k_tube_rows`).

Smoke: `//src/unbound/render:thruster_root_test` and `//tests/render_sim:thruster_orbs_step_world_test` pass unchanged.

## Playtest steps

None (no visible change).

## Sequencing

1. `thruster_root.hpp` constant and Doxygen, `thruster_root.cpp` `ridgeRoot`, and the one use of the deleted constant in `thruster_root_test.cc:772-774` replaced by `double const u_r = k_ridge_root_up_mm[static_cast<std::size_t>(suit)];` (drop the then-unused `tube` there), so the tree compiles and every test passes. The new band test is the tester's.

Disjoint from every plan not touching `render/thruster_root`. `PLAN-backside-tube-roots` comes after it and needs it.

## Out of scope / follow-ups

- `PLAN-backside-tube-roots` (next), `PLAN-backside-main-roots` (the main roots' own rule replaces `k_ridge_root_up_mm` for the mains).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's formula on today's rows), recomputed: 1065 - 14 - 24 = 1027, 1186 - 16 - 24 = 1146, 1280 - 18 - 24 = 1238.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe: `generated/probe/tube-roots-4/` (BASE 9213af8) ran these constants under the new tube rows; `thruster_root_test` failed only in the lane test's tube-derived `u_r` (roots at 1028 / 1147 / 1231 and 1239 after the cast's normal move), every trunk clause passed.
- [x] No playtest needed; no issue touched; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
