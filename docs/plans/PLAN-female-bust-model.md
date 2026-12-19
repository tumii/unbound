# PLAN-female-bust-model: the breast form in the body model

Status: ready
Pair: low (a move of four declarations, no behaviour change, no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-19 ("Arm poses ... one shared skeleton and poses for both genders"), quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-8).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` (FB-7 merged, `f9add5150` or later). First of two plans (FB-8a); `PLAN-support-arm-pose` (FB-8b) builds on it.

## Goal

The held-arm model (`//src/unbound/animation:held_arm_model`) must check the left arm against the female breasts (FB-8b). Today the breast form lives in `//src/unbound/render:female_form`, and `animation` may not depend on `render` (`scripts/dependency_rules.txt` has `animation -> modelling`, no `animation -> render:*`). This plan moves the breast form into the body model, `//unbound/modelling`. Every result stays bit-identical.

## Scope

- In:
  - a new leaf `//unbound/modelling:female_bust` (`unbound/modelling/suit/female_bust.hpp` and `.cpp`) holding `EggForm`, `eggFormOutsideMm`, `k_bust_stature_share`, `bustSizeMm` and `bustForm`;
  - `render/female_form.hpp` and `.cpp` drop those declarations and definitions and re-export them into `render3d` with using-declarations, so no caller changes.
- Out:
  - The glute, flare and seat forms, `bustBlendMm`, `bustBounds`: they stay in render.
  - Any change of a value.

## Current state

- `src/unbound/render/female_form.hpp` (namespace `unbound::render3d`; `//src/unbound/render:female_form`, deps `:seat_form`, `//unbound/common:gender`, `:suit`, `:units`, `//unbound/modelling:female_body`, `//unbound/modelling:suit`):
  - `struct EggForm { std::array<double, 3> center{}; std::array<double, 3> radii{}; double radius_down = 0.0; }` (line 22);
  - `k_bust_stature_share = {0.0475, 0.055, 0.0625}` (line 29);
  - `eggFormOutsideMm(EggForm const&, double right, double forward, double up)` (line 61);
  - `bustForm(suit::SuitType)` (line 70).
- `src/unbound/render/female_form.cpp`:
  - `bustSizeMm(suit)` is file-local (line 32): `k_bust_stature_share[suit] * stature` of `genderProportions(suit, Gender::k_female)`;
  - `eggFormOutsideMm` is at line 81, `bustForm` at line 90.
  - `bustBlendMm`, `joinGrownEgg` and `bustBounds` use `bustSizeMm` and `bustForm`.
- Users, all in `src/unbound/render` and all through `render3d::`: `anatomy_mesh`, `core_muscle`, `mannequin_mesh`, `suit_mesh` and their tests, `female_form_test.cc`, `female_merc_armour_test.cc`, `female_deep_armour_test.cc`.
- Modelling convention: `namespace unbound { inline namespace modelling {`. `.cpp` files exist (`unbound/modelling/suit/anatomy.cpp`). `//unbound/modelling:female_body` (`suit/female_body.hpp`) provides `genderProportions`. `torsoHalfForwardAt` is in `suit/body_proportions.hpp` (`:suit`).

## Design

Move the code, unchanged, to `unbound/modelling/suit/female_bust.hpp` / `.cpp` in namespace `unbound` (inline `modelling`). `bustSizeMm` becomes public, because FB-8b's held-arm check and render's `bustBlendMm` both read it.

`render/female_form.hpp` includes `unbound/modelling/suit/female_bust.hpp` and, in `namespace unbound::render3d`, adds:
```cpp
using unbound::EggForm;
using unbound::eggFormOutsideMm;
using unbound::k_bust_stature_share;
using unbound::bustSizeMm;
using unbound::bustForm;
```
`female_form.cpp` drops its local `bustSizeMm` and the two moved definitions.

File comment of the new header: "The female body's breast form: a mirrored egg on the chest, body frame `(right, forward, up)` at rest, mm. Presentation only: render draws it, and the held-arm model keeps the support arm out of it; no sim rule reads it."

### Public API sketch

```cpp
// unbound/modelling/suit/female_bust.hpp

/// \brief One mirrored egg form, the right one, body frame at rest (mm): an ellipsoid with
///   semi-axes `radii` (right, forward, up) whose vertical semi-axis below the centre is
///   `radius_down` instead of `radii[2]`. The left form is its mirror in `right`.
struct EggForm {
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
    double radius_down = 0.0;
};

/// \brief The breast size of a suit as a share of its stature (light, medium, heavy).
inline constexpr std::array<double, 3> k_bust_stature_share = {0.0475, 0.055, 0.0625};

/// \brief (moved verbatim from render/female_form.hpp: the same contract)
[[nodiscard]] double eggFormOutsideMm(EggForm const& form, double right, double forward, double up);

/// \brief The bust size `S = k_bust_stature_share[suit] * stature` of
///   `genderProportions(suit, Gender::k_female)` (mm). Pure.
/// \pre `suit` valid.
[[nodiscard]] double bustSizeMm(suit::SuitType suit);

/// \brief (moved verbatim from render/female_form.hpp: the same contract, `S = bustSizeMm(suit)`)
[[nodiscard]] EggForm bustForm(suit::SuitType suit);
```

The coder copies the full `\brief`, `\pre` and `\detail` text of `eggFormOutsideMm` and `bustForm` from `render/female_form.hpp` lines 54–70; "(moved verbatim)" above is shorthand for the plan only.

BUILD (`unbound/modelling/BUILD.bazel`), next to `:female_body`:
```
# The female breast form (presentation only): render draws it, the held-arm model clears it.
cc_library(
    name = "female_bust",
    srcs = ["suit/female_bust.cpp"],
    hdrs = ["suit/female_bust.hpp"],
    visibility = ["//visibility:public"],
    deps = [
        ":female_body",
        ":suit",
        "//unbound/common:gender",
        "//unbound/common:suit",
        "//unbound/common:units",
    ],
)
```
`//src/unbound/render:female_form` gains `"//unbound/modelling:female_bust"`. No `dependency_rules.txt` change: `render:female_form -> modelling` exists (line 1192), and modelling-internal edges are free.

### Blast radius

| target | dependents | change |
|---|---|---|
| `//src/unbound/render:female_form` (`female_form.hpp`) | 64 | declarations replaced by using-declarations; API unchanged |
| `//unbound/modelling:female_bust` | new | new leaf |

Files: `female_bust.hpp`, `female_bust.cpp`, `unbound/modelling/BUILD.bazel`, `female_form.hpp`, `female_form.cpp`, `src/unbound/render/BUILD.bazel`. Six files in two modules.

### Derived data

None. Every mesh is bit-identical.

## Acceptance criteria

1. `bustForm`, `eggFormOutsideMm`, `k_bust_stature_share` and `bustSizeMm` are declared in `unbound/modelling/suit/female_bust.hpp` and nowhere else (review).
2. Every existing render test passes unchanged (`tools/run_tests.sh`), so the meshes are unchanged.
3. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

**`bustSizeMm(suit)`**, every suit:
- equals `k_bust_stature_share[suit] * stature` of `genderProportions(suit, Gender::k_female)` within 1e-9;
- strictly increases from light to medium to heavy.

**`bustForm(suit)`** and **`eggFormOutsideMm`**: the existing tests in `female_form_test.cc` keep passing through `render3d::`. One new test target in modelling (`unbound/modelling/suit/female_bust_test.cc`; it may not depend on render, because modelling reaches only `common`):
- `eggFormOutsideMm(bustForm(suit), ·)` is 0 within 1e-9 at the right egg's apex `(c0, c1 + r1, c2)`, negative at its centre, and equal at `right` and `-right`;
- `bustForm(suit).radii` equal `(0.8 S, 0.75 S, 0.85 S)` with `S = bustSizeMm(suit)`, within 1e-9.

Do not test: the share values, which are constants.

**Smoke scenario.** `tools/run_tests.sh` passes. The female scenes `female_b/c/d` are unchanged; the critic need not run them.

## Playtest steps

None.

## Sequencing

1. Add `female_bust.hpp` / `.cpp` and the `:female_bust` target, copying the definitions. Render is untouched; the tree builds.
2. In `female_form.hpp` / `.cpp`: remove the moved declarations and definitions, include the new header, add the using-declarations, and add the BUILD dep.

Each step builds on its own.

## Out of scope / follow-ups

- FB-8b `PLAN-support-arm-pose` reads `bustForm` from the held-arm model.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\pre`.
- [x] No numbers changed (move only).
- [x] Current state cited from `female_form.hpp` / `.cpp` and the modelling BUILD read for this plan.
- [x] No geometric premise (a move).
- [x] Playtest: none.
- [x] No new dependency edge outside the allow-list.
- [x] Blast radius: one shared header (64 dependents), API-stable; 6 files.
- [x] Simulation invariants: no sim code.
- [x] Acceptance and tests cover the scope.
- [x] Open questions empty.
