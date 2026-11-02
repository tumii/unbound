# PLAN-deep-optic-line: flatter helmet optics

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-02.md, DEEP armors, "helmet: angle of the eyes shall be flatter"
Concept sources: `docs/background/deep.md` "Helmet. No visor: a cluster of small round optics, like compound or spider eyes". No `guidance/` row or deviation touches the optics.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The DEEP optic lines fall at 45 degrees and read as a smile or a row of teeth. A flatter line reads as a compound eye. On the heavy the fifth optic moves below the line, which is the corrected picture ISSUE 26-10-21-14 asks for.

## Scope

- In: the optic line's rise per step falls from 23 mm to 12 mm, about 28 degrees; the heavy's fifth optic moves below the line.
- Out: the optic count, radius and seat; the `k_twin_domes` and `k_slit_visor` helmets (the MERC stitch constant `k_merc_stitch_right_mm` reads `k_eye_line_step`, which stays 23 mm, so it needs no edit).

## Current state

- `unbound/modelling/suit/body.hpp`: `k_eye_line_step = 23 mm` used both outward and up; `k_eye_inner_right = 16 mm`; `k_eye_corner_out = 21 mm`, `k_eye_corner_up = 2 mm`, with a `static_assert` that the two sum to the step; `buildEyeOrbs` lays out `m = min(n, 4)` optics on the line and, with `n == 5`, the corner optic.
- `render/suit_mesh.cpp` reads the lowest optic for the heavy's chin plate top (`y_t`), so the plates follow by themselves.
- `k_compound_optics` (DEEP) draws these optics in `mesh`; every faction's `body` model draws them too, so the flatter line shows there as well. That is accepted.
- ISSUE 26-10-21-14 stays open: (b) is settled by this plan's numbers, (a) wants the developer's judgement.

## Design

- One data edit in `modelling`. No sim code reads an eye orb, `eye_up` does not move, so `k_kernel_identity_hash` must not change: `physics/kernel_identity_test` failing means something else moved. Stop and report it.
- `buildEyeOrbs`: `s` splits into `s = k_eye_line_step` outward and `h = k_eye_line_rise` up. `u_0 = p.eye_up - ((m - 1) * h) / 2 + k_eye_cluster_lift`; a line optic has `right = -(k_eye_inner_right + (m - 1 - j) s)`, `up = u_0 + (m - 1 - j) h`. The corner optic has `right = -(k_eye_inner_right + k_eye_corner_out)`, `up = u_0 - k_eye_corner_down`.
- Numbers (engineering, from the draft's "flatter"):
  - `k_eye_line_rise = 12 mm`: `atan(12 / 23)`, about 27.6 degrees; neighbours about 25.9 mm apart.
  - `k_eye_corner_out = 22 mm`, `k_eye_corner_down = 14 mm` (replaces `k_eye_corner_up`): the fifth optic lies below the inner bottom one, about 26.1 mm from it and about 26.0 mm from the optic above it, so all three are one gap apart and the glow does not close it.

### Public API sketch

```cpp
// unbound/modelling/suit/body.hpp
/// \brief One step along an optic line outward (mm).
inline constexpr MilliMeterI32 k_eye_line_step = 23 * mm;
/// \brief One step along an optic line upward (mm): a line falls from its outer top optic to its
///   inner bottom one at `atan(k_eye_line_rise / k_eye_line_step)`, about 28 degrees.
inline constexpr MilliMeterI32 k_eye_line_rise = 12 * mm;
/// \brief How far (mm) the fifth optic of a side lies outward of that side's inner bottom optic.
inline constexpr MilliMeterI32 k_eye_corner_out = 22 * mm;
/// \brief How far (mm) the fifth optic lies below the inner bottom optic: it lies off the line,
///   under it, and no closer to either neighbour than the line's neighbours are to each other less
///   1 mm (static_asserted on the squared distances).
inline constexpr MilliMeterI32 k_eye_corner_down = 14 * mm;

/// \brief The helmet optics, unchanged in signature and preconditions.
/// \detail With `s = k_eye_line_step`, `h = k_eye_line_rise`, `m = min(n, 4)`, `u_0 = p.eye_up -
///   ((m - 1) * h) / 2 + k_eye_cluster_lift`: entries `j = 0 .. m - 1` lie on the line, `right =
///   -(k_eye_inner_right + (m - 1 - j) s)`, `up = u_0 + (m - 1 - j) h`; entry 0 the outer top
///   optic, entry `m - 1` the inner bottom one. With `n == 5`, entry 4 the corner optic: `right =
///   -(k_eye_inner_right + k_eye_corner_out)`, `up = u_0 - k_eye_corner_down`, the lowest optic.
///   Mirror, radius, `forward` and the consequences as today: every pair of optics at least `2 *
///   k_eye_orb_radius` apart; a larger `seat_inflation` moves every optic forward and keeps its
///   `right` and `up`. Pure, constexpr, integer arithmetic.
[[nodiscard]] constexpr EyeOrbs buildEyeOrbs(BodyProportions const& p, std::size_t eyes_per_side,
                                             MilliMeterI32 seat_inflation);
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `unbound/modelling/suit/body.hpp` | `//unbound/modelling:suit` | 371 of 1085 |

This is why the plan stands alone: a constants-and-one-function edit with no API change for callers. It rebuilds a third of the tree once; every caller stays source-compatible except the renamed `k_eye_corner_up`, which only `body.hpp` and tests read. Expected size: `body.hpp`, the test files that read the old constant, the scene comment; one module; about 20 coder turns.

## Acceptance criteria

- On every suit each line's slope `h / s` is `k_eye_line_rise / k_eye_line_step`, below 1.
- The heavy's corner optic is its lowest and stays at least `2 * k_eye_orb_radius` from every other optic; the light and medium have no corner optic.
- The heavy's chin plates still lie below the lowest optic by at least `k_eye_orb_radius` (the existing `k_head` clause).
- `kernel_identity_test` and every snapshot test pass untouched.
- `tools/run_tests.sh` passes; `check_docs_refs.py --check` passes.

## Test contract

- `buildEyeOrbs` for `n` in 3, 4, 5: line optics step `+s` outward and `+h` up between neighbours, by relation to the constants. `n == 5`: the corner optic's `up` is below every line optic's, its `right` between the first and second line optic's. Every pair at least `2 * k_eye_orb_radius` apart; left is right mirrored. The cluster's line stays centred on `eye_up` within integer truncation.
- Boundaries: `n` of 2 and 6, a negative `seat_inflation`: `count == 0`, as documented today.
- Smoke: `bazel-bin/tools/scene_viewer/scene_viewer --ego-team 2 --suit heavy --suit-model mesh --camera front --distance 1200 --at 100 --size 1280x720 --out generated/sv/deep-optic-line/heavy_front`, and the same for `--suit light`, `--suit medium`.
- Do not test: the degree value, the mm values of the constants.

## Playtest steps

- P-REN-44 `./play`, team DEEP, each suit, third person, front view at 1.2 m and 5 m. Correct: two compound-eye groups, the lines clearly flatter than 45 degrees, on the heavy a clear dark gap between every pair and the fifth optic visibly below the inner pair. Wrong: a grin, or a flat row of dots. Over-corrected: a straight bar reading as a visor. Judge ISSUE 26-10-21-14 (a) here.

## Sequencing

1. `body.hpp` and every test that reads the renamed constant, in one commit: it does not build split.

Touches no file of any other plan of this set, so it may run in parallel with all of them, but its rebuild invalidates their caches. Prefer running it first or last.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (the sim reads no optic).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
