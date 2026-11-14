# PLAN-helmet-style-split: one source file per helmet style

Status: ready
Requires: `PLAN-core-head-mesh-quality` merged (it rewrites the `k_twin_domes` part of the file this plan moves).
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity.md "core heads", "merc heads" (runway `PLAN-RUNWAY-visual-fidelity.md`, VF-03: "splits `helmet_style_mesh.cpp` into one file per helmet style, so VF-05, VF-06 and VF-07 can run side by side")
Concept sources: none; no `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`src/unbound/render/helmet_style_mesh.cpp` holds the CORE head (`k_twin_domes`) and the MERC head (`k_slit_visor`) in one anonymous namespace.
The next head plans (CORE mouth tentacles, MERC head reshape) each rewrite one of them; in one file they cannot run side by side.
This plan moves each style into its own source file with no change of behaviour, of the public header or of the Bazel target.

## Scope

- In:
  - `helmet_twin_domes.hpp` / `.cpp` and `helmet_slit_visor.hpp` / `.cpp` as private files of the existing target `//src/unbound/render:helmet_style_mesh`; `helmet_style_mesh.cpp` keeps only the two dispatching functions.
  - The tests of `helmet_style_mesh_test.cc` moved into one test file per style (the tester's part, see "Test contract").
- Out:
  - Any change to a mesh, a constant, a Doxygen contract or `helmet_style_mesh.hpp`.
  - New Bazel library targets, new lines in `scripts/dependency_rules.txt`.
  - The DEEP helmet (`k_compound_optics`): it is built by `render/anatomy_mesh` (`buildHelmetShellMesh`, `helmetShellOutsideMm`) and only dispatched here.
  - Renaming or tidying the moved code.

## Current state

Read at `789fdfa`; names, not line numbers, are the reference, because `PLAN-core-head-mesh-quality` edits the file first (it deletes `socketOutsideMm` and `socketedOutsideMm` and gives `twinDomeMeshes` and `buildHelmetStyleMeshes` a `render::MeshQuality quality` parameter).

`src/unbound/render/helmet_style_mesh.cpp` (660 lines), namespace `unbound::render3d`:
- Anonymous namespace, shared: `using Point = std::array<double, 3>`.
- Anonymous namespace, CORE: constants `k_dome_cast_start_mm`, `k_dome_cast_reach_mm`, `k_dome_pole_angle_rad`; `pointOf`, `smoothMin`, `CoreHeadSolid`, `coreHeadSolid`, `blendedOutsideMm`, `domesOn`, `gridAround`, `domeMesh`, `twinDomeMeshes`.
- Anonymous namespace, MERC: constants `k_merc_face_start_half_mm`, `k_merc_weld_mm`, `k_merc_stitch_step_mm`; `dotOf`, `moved`, `crossOf`, `unitOf`, `directionAt`, `MercPlane`, `BodyFace`, `MercBlade`, `MercHelmetSolid`, `PolytopeExit`, `polytopeExit`, `mercFacets`, `rightBlade`, `mirroredBlade`, `mercHelmetSolid`, `planesOutsideMm`, `localOf`, `localFace`, `clippedFacet`, `weldedCorners`, `OpticsSample`, `opticsSample`, `addTriangle`, `addWall`, `addSlab`, `addStitch`, `slitVisorMeshes`.
- Public definitions: `mercStitchRights`, `coreHelmetDomes`, `helmetStyleOutsideMm`, `buildHelmetStyleMeshes`. The last two switch on the style: `k_compound_optics` calls `helmetShellOutsideMm` / `buildHelmetShellMesh` (`render/anatomy_mesh.hpp`); `k_slit_visor` calls `mercHelmetSolid` and `planesOutsideMm` / `slitVisorMeshes`; `k_twin_domes` calls the CORE helpers.
- Target `//src/unbound/render:helmet_style_mesh` (`render/BUILD.bazel`): `srcs = ["helmet_style_mesh.cpp"]`, `hdrs = ["helmet_style_mesh.hpp"]`, 33 dependents.
- `src/unbound/render/helmet_style_mesh_test.cc`: 1045 lines, 58 tests, one `cc_test` `helmet_style_mesh_test` (`size = "medium"`).

Which helper is used by which style was read from the order in the file, not traced call by call: the coder moves a helper that both styles call into the shared header below.

## Design

One module, `render`; one target. No behaviour change.

- `helmet_style_detail.hpp` (private): `Point` and every helper both styles call, as `inline` functions in namespace `unbound::render3d::helmet_detail`. If only `Point` is shared, the file holds only `Point`.
- `helmet_twin_domes.hpp` (private) declares, `helmet_twin_domes.cpp` defines: the CORE helpers (in that file's anonymous namespace), the two functions of the sketch, and the public `coreHelmetDomes`.
- `helmet_slit_visor.hpp` (private) declares, `helmet_slit_visor.cpp` defines: the MERC helpers (anonymous namespace), the two functions of the sketch, and the public `mercStitchRights`.
- `helmet_style_mesh.cpp` keeps `helmetStyleOutsideMm` and `buildHelmetStyleMeshes`, each a `switch` that calls `anatomy_mesh` for `k_compound_optics` and the `helmet_detail` function of the style otherwise.
- BUILD: the three private headers and the two new `.cpp` files join `srcs` of `:helmet_style_mesh`; `hdrs` and `deps` are unchanged. Private headers in `srcs` cannot be included from another target, which is intended.
- Each `.cpp` includes only what it uses; the include list of the old file is divided, not copied.
- Code is moved verbatim: same names, same Doxygen, same order within a style.

### Public API sketch

No public declaration changes. The private declarations (namespace `unbound::render3d::helmet_detail`):

```cpp
// helmet_twin_domes.hpp
/// \brief The `k_twin_domes` case of `buildHelmetStyleMeshes(suit, k_twin_domes, quality)`.
/// \pre `suit` valid; `quality` a declared enumerator.
[[nodiscard]] HelmetMeshes twinDomeMeshes(suit::SuitType suit, render::MeshQuality quality);

/// \brief The `k_twin_domes` case of `helmetStyleOutsideMm(suit, k_twin_domes, right, forward,
///   up)`.
/// \pre `suit` valid.
[[nodiscard]] double twinDomesOutsideMm(suit::SuitType suit, double right, double forward,
                                        double up);

// helmet_slit_visor.hpp
/// \brief The `k_slit_visor` case of `buildHelmetStyleMeshes`.
/// \pre `suit` valid.
[[nodiscard]] HelmetMeshes slitVisorMeshes(suit::SuitType suit);

/// \brief The `k_slit_visor` case of `helmetStyleOutsideMm(suit, k_slit_visor, right, forward,
///   up)`.
/// \pre `suit` valid.
[[nodiscard]] double slitVisorOutsideMm(suit::SuitType suit, double right, double forward,
                                        double up);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `helmet_style_mesh.hpp` | `//src/unbound/render:helmet_style_mesh` | 33, header not edited |

Expected size: 5 new files, 2 changed (`helmet_style_mesh.cpp`, `render/BUILD.bazel`), one module, about 25 coder turns. The tester adds two test files and shrinks one.

### Derived data

None: no mesh, constant or contract changes.

## Acceptance criteria

1. `helmet_style_mesh.hpp` is byte-identical to its state before the plan (`git diff` shows no change).
2. `helmet_style_mesh.cpp` contains no helper beyond the two dispatching functions; every CORE helper is in `helmet_twin_domes.cpp`, every MERC helper in `helmet_slit_visor.cpp`.
3. `render/BUILD.bazel`: `:helmet_style_mesh` has the same `hdrs`, `deps` and `visibility`; the new files are in its `srcs`; no new library target exists.
4. The coder's commits change no test file, and `//src/unbound/render:helmet_style_mesh_test` passes on them unchanged.
5. `bazel run //tools/mesh_stats` prints the same table on stdout before and after (the build times on stderr differ); the commit message of the last coder commit carries the `sha256sum` of both stdout outputs, equal.
6. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

No public function is added or changed, so no new behaviour is tested.
The tester moves the existing tests, without rewriting them, so that later head plans do not edit one shared test file:
- `helmet_twin_domes_test.cc`: every test that builds or queries `k_twin_domes` or `coreHelmetDomes`.
- `helmet_slit_visor_test.cc`: every test that builds or queries `k_slit_visor` or `mercStitchRights`.
- `helmet_style_mesh_test.cc` keeps the `k_compound_optics` tests and those that compare styles.
- One `cc_test` per file, deps as the existing test's, `size = "medium"`; helpers shared by the files go into one test-only header.
- The number of tests over the three files equals the number before (58 at `789fdfa`, or the count after `PLAN-core-head-mesh-quality`).

Smoke: none beyond the existing `buildSuitMeshes` tests, which build every head through the dispatcher.

Must not be tested: the private `helmet_detail` functions directly (they are reached through the public dispatcher); which file a helper lives in.

## Playtest steps

None. Nothing a player sees changes; criterion 5 covers the meshes.

## Sequencing

Each step builds on its own.

1. `helmet_style_detail.hpp`, `helmet_slit_visor.hpp` / `.cpp`: move the MERC code and `mercStitchRights`; `helmet_style_mesh.cpp` calls `helmet_detail::slitVisorMeshes` and `helmet_detail::slitVisorOutsideMm`; `srcs` gains the files.
2. `helmet_twin_domes.hpp` / `.cpp`: move the CORE code and `coreHelmetDomes`; `helmet_style_mesh.cpp` calls `helmet_detail::twinDomeMeshes` and `helmet_detail::twinDomesOutsideMm`; `srcs` gains the files.
3. Record the two `mesh_stats` checksums (run it at the commit before step 1 and after step 2) in the commit message, as criterion 5 says.

Parallel: nothing else may edit `helmet_style_mesh.*` while this runs. It does not touch `PLAN-mesh-quality-key`'s files.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No number in the plan besides file and test counts read from the tree.
- [x] "Current state" is cited from `helmet_style_mesh.cpp` and `render/BUILD.bazel` at `789fdfa`. Not established: which helpers both styles share (the Design gives the rule), and the file's exact content after `PLAN-core-head-mesh-quality`.
- [x] No geometric, manoeuvre or search premise; no probe.
- [x] No playtest step, no issue ID, no scene script; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle (private headers of one target).
- [x] Blast radius filled in; the shared header is not edited; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
