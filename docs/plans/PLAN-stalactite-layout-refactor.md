# PLAN-stalactite-layout-refactor: gen_stalactite.py reads every map position and height from one Layout record

Status: ready (starts after PLAN-stalactite-improvements has landed)
Pair: normal
Backlog source: docs/backlog/map-improvements-stalactite.md (second paragraph, the scaled-down `ubd_stalactite_s`; this plan is its first, behaviour-preserving part)
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The draft asks for a scaled-down copy of the improved Stalactite map:
> Further, create a scaled down version of the improved map (stalactite_s) that has 2/3 of the width/length and height. The elements have the same size (so the gangways, ramps etc. have the same width, but the switchback has less turns), the central plateau is scaled down in size. The bowl keep the same size, just get fewer.

The generator hard-codes every position and height of the 900 m map in about a hundred literals spread over its functions. This plan moves them into one `Layout` record, so the next plan (PLAN-stalactite-small) can add a second layout without touching the construction code. The output stays byte-identical, so this step is safe to land on its own.

## Scope

- In: a frozen `Layout` dataclass in `maps/ubd_stalactite_source/gen_stalactite.py`, holding every map-specific value listed under Design. A `stalactite_layout()` returns today's values. Every function that reads such a value takes the layout as a parameter. `build(lay)` and `main()` run the one layout. The outputs are unchanged byte for byte.
- Out:
  - any second layout or any scaling formula (PLAN-stalactite-small);
  - any change to outputs, Contract numbers, guards or the summary line;
  - moving the generator, renaming files;
  - performance work.

## Current state

- `maps/ubd_stalactite_source/gen_stalactite.py`, as PLAN-stalactite-improvements leaves it: stdlib Python with module-level constants (`N`, `HALF`, `MID`, `OUTLINE_*`, `FLAG_Z`, `FLAG_Y`, `ROOF_M`, `RAMP_*`, `SERP_*`, `B1`, `B2`, `CLUSTER`, `GATES`, `CLIFF_*`, `EAST_CLIFF_S`, `SPAWN_RECTS`, `WEDGE_DEPTH_M`, `PLATEAU_SCALE`, …). Function bodies also hold literals, for example:
  - `paths()` gangway and chute vertices, `chute_z` / `chute_b` breakpoints, spur vertices;
  - `floor_plateau_and_pool` (105, 30, 3, 85, 162);
  - `serp_z` (280, 155, 8 strips, 50/140/90);
  - `bastion_h` (275, 5, 420, 28);
  - the 279 m patch in `floor_pre`;
  - `clearance()` (5/25/15 m, r ≤ 30);
  - `arms()`, `mediums()` (15 × 8 cells of 60 m from -450, 415/35 outline shrink, 30 m flag margin), `minors()` (41 × 21 cells of 22 m), `bowl_seeds()` (10 × 5 cells of 90 m from -450);
  - `ceiling_shape` (310, 60, 340, 190, 0.8) and `noise_weight` (25, 30, 95);
  - `crystal_specs` (every start position and z);
  - `ring_*` and `gates()` heights (105.7, 105, 111.5, 120.5, 104–122);
  - `cliffs()` heights, `manifest()` (box, zones, objectives, z spans, fade heights);
  - `sight_lines` / `in_box_plan` (31, 352, 370, 268, 280, 12 m lattice);
  - `floor_back_slope` bounding box, `wedge()` (430, 274, footprint search).
- `//maps:stalactite_gen_check_test` (`maps/BUILD.bazel`) runs the script with `--check`: it regenerates into memory and exits 1 naming the first output that differs from the checked-in file. This is the whole safety net for this plan.

## Design

- **Layout record.** `@dataclasses.dataclass(frozen=True) class Layout`.
  - One field per map-specific value: plan positions, plan extents, heights in metres, and counts tied to the extent (grid size `n` = 901, lattice counts and origins, serpentine strip count).
  - The output name `name` ("ubd_stalactite") and `out_dir` (the script's directory).
  - Tuples for vertex lists. Field names say the unit when not metres (`_mm`, `_deg`).
  - Derived values (`half = (n - 1) // 2`, `mid`) are computed properties or set in `stalactite_layout()`, never duplicated by hand.
  - **What stays a module constant:** values that are an element's own size or a shape rule, which PLAN-stalactite-small keeps at full size:
    - way half-widths and flank angles;
    - gangway lip and wall constants (`LIP_*`, `WALL_*`, `SPUR_M`);
    - stone, gate and lintel sizes;
    - cliff half-width, `CLIFF_BACK_M`, `CLIFF_END_M`;
    - crystal block sizes;
    - `BOWL_C`, the bowl depth of 25 m above the bowl floor's own base;
    - medium and minor radius and length rules;
    - ring wave and wide-gap constants;
    - back-slope angles and noise scales;
    - wedge depth;
    - noise salts;
    - colours;
    - guard bounds.
  - When a value is both (for example the bowl lattice pitch of 90 m, which stays 90 m but whose count follows the extent), the pitch stays a constant and the count and origin go into `Layout`.
- **Functions.** Every function that reads a Layout value takes `lay` as its first parameter.
  - Module-level caches that depend on the layout (`BOWL_CAND`, `BOWL_NOISE`, any `Noise` sized from the extent) are built from the layout once per `build(lay)` and passed on, for example in a small `Ctx` object made in `build`. They are never rebuilt per sample. Rebuilding per sample would multiply the run time.
  - `main()` calls `build(stalactite_layout())` and writes to or checks `lay.out_dir`.
- **Docstring.** The Contract and Construction text stays as it is: it describes `stalactite_layout()`. One added sentence says that every number of the Contract and Construction that is a position, extent or height of the map is a field of `Layout`, and that `stalactite_layout()` holds the values quoted here.
- **Runtime.** It stays within 10 % of the pre-refactor run time (about 40 s on the developer machine; measured by the coder before and after with `time python3 maps/ubd_stalactite_source/gen_stalactite.py --check`).

### Public API sketch

No C++ API. The script's interface does not change (`gen_stalactite.py [--check]`, same outputs, same summary line). The new internal surface PLAN-stalactite-small builds on:

```python
@dataclasses.dataclass(frozen=True)
class Layout:
    """Every map-specific position (m, map frame), extent, height (m) and extent-tied count of a
    Stalactite map; element sizes and shape rules stay module constants."""
    name: str
    n: int              # grid samples per side (901 for 900 m at 1 m)
    outline_half: float
    # ... one field per value listed in Current state


def stalactite_layout():
    """The 900 m ubd_stalactite layout: the values the module docstring's Contract quotes."""


def build(lay):
    """(outputs by file name, stats) for layout lay; outputs are written to or checked in lay.out_dir."""
```

### Blast radius

- No C++ change and no output change. Only `//maps:stalactite_gen_check_test` reruns; the baked map is identical, so nothing downstream rebuilds with different data.
- One changed file: `maps/ubd_stalactite_source/gen_stalactite.py`. One module.
- About 60 to 100 coder turns. The script is about 2000 lines; the work is mechanical, but every literal must be found.

### Derived data

None. The outputs are byte-identical by construction, and `--check` enforces it.

## Acceptance criteria

1. `bazel test //maps:stalactite_gen_check_test` passes, and the commit changes no file under `maps/` other than `gen_stalactite.py`.
2. `gen_stalactite.py` defines `Layout` (frozen dataclass), `stalactite_layout()` and `build(lay)`. No function body outside `stalactite_layout()` contains a numeric literal that is a map position, extent or height. Loop indices, unit conversions, element sizes and shape constants named under Design are allowed. The reviewer checks this by reading the diff.
3. No module-level constant from the list in Current state remains except as a `Layout` field or as an element-size constant named under Design.
4. The printed summary line is identical to the one before the refactor. The coder pastes both into the commit message.
5. The run time stays within 10 % of the pre-refactor time. Both `time` figures go in the commit message.

## Test contract

No new tests; the tester has nothing to add. The byte-identity check (`stalactite_gen_check_test`) is the contract. Do not add tests that pin `Layout` field values; they would duplicate the docstring Contract that `stalactite_map_test` already pins on the baked map.

## Playtest steps

None (identical map).

## Sequencing

1. Measure `time python3 maps/ubd_stalactite_source/gen_stalactite.py --check` on the unchanged tree; note the summary line.
2. Introduce `Layout` and `stalactite_layout()` with all fields. Then convert functions group by group, running `--check` after each group so the tree stays green:
   1. extent and outline;
   2. paths and ways;
   3. floor blocks;
   4. ceiling and stalactites;
   5. crystals;
   6. ring and gates;
   7. cliffs and wedge;
   8. manifest and sight lines.
   Commit after each green group, or once at the end; every intermediate commit must pass `--check`.
3. Measure again and put both times and both summary lines in the final commit message.

Depends on PLAN-stalactite-improvements (same file). Disjoint from all other plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (Python docstrings; no C++.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result. None: byte identity is checked by the existing gen check test.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (generator only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
