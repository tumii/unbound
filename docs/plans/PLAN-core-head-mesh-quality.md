# PLAN-core-head-mesh-quality: the CORE head at a twentieth of its triangles, and a mesh quality level

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md "only add triangles where they add fidelity, do not over-mesh; head could maybe even be reduced anyway" and "two levels of triangle counts (high and ultra)" (runway piece VF-03 of `PLAN-RUNWAY-visual-fidelity.md`; follow-ups: the config key, and `PLAN-core-head-ultra-socket.md`, a draft)
Concept sources: `docs/background/core.md` "Helmet. Two orb-like visor domes and a ring of small tentacle-like sensors around the chin." No `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The CORE helmet shell is meshed at a uniform 3 mm cell because its two eye sockets (a recess with a 3 mm gap and a bevelled rim) need it: 60,828 / 82,908 / 112,436 triangles on light / medium / heavy, about half of the whole suit.
The developer chose a simpler shape for the `high` level: the head without sockets, each dome simply emerging from it, with no ring or rim, and the domes enlarged so the eyes look as wide as today. That is 1,876 / 2,652 / 3,704 triangles.
The plan also introduces the mesh quality level (`high`, `ultra`) as a parameter of the suit mesh builders, used first by this head.

## Scope

- In:
  - `render/mesh_quality.hpp`: the level, its tokens, and the scale rules builders size meshes with.
  - The `k_twin_domes` helmet: unsocketed shell at a quality-scaled cell; `helmetStyleOutsideMm` without sockets; larger domes.
  - `buildHelmetStyleMeshes` and `buildSuitMeshes` take a quality (default `k_high`); `tools/mesh_stats` gains `--quality`.
  - Closes ISSUE 26-11-01-08 and ISSUE 26-11-02-16.
- Out:
  - The recessed socket at `ultra`: `PLAN-core-head-ultra-socket.md` (draft). In this plan `ultra` only makes the same shell finer.
  - An eye ring or rim of any kind (the developer looked at a thick and a thin ring and chose none).
  - The `graphics` config key `mesh_quality` and its way from the config to the renderer's start-up build: a follow-up plan (it crosses `config`, `app` and `render`). Until then the game builds `k_high`.
  - Sizing the other builders by quality: runway piece VF-04. Here only the CORE shell reads the level.
  - The domes' own tessellation (`k_dome_rings`, `k_dome_segments`), mouth tentacles (VF-05), any other helmet style, distance levels.

## Current state

- `src/unbound/render/helmet_style_mesh.hpp` / `.cpp`:
  - `k_core_shell_cell_mm = 3.0` (with `// ISSUE 26-11-01-08 ...`), `k_core_socket_gap_mm = 3.0`, `k_core_socket_rim_mm = 8.25` (with `\todo ISSUE 26-11-02-16`), `k_core_dome_radius_share = 0.48`, `k_core_dome_proud_share = 0.5`, `k_core_dome_right_share = 0.85`.
  - Anonymous-namespace helpers: `coreHeadSolid(suit)`, `blendedOutsideMm(solid, q)` (`B`: the smooth minimum of the grown head ellipsoid and the lowered tapered chin), `domesOn(suit, solid)` (casts onto `B`; radius `R = k_core_dome_radius_share * helmet_half.right`; centre the hit point moved `R (1 - k_core_dome_proud_share)` against the hit normal), `socketOutsideMm` (`S`), `socketedOutsideMm` (the smooth maximum of `B` and `S`), `gridAround(solid, joint, cell)`, `domeMesh`, `twinDomeMeshes(suit)`.
  - `twinDomeMeshes`: `shell = buildSurfaceNets(socketed solid, gridAround(..., k_core_shell_cell_mm), k_primary)`, vertices where `S > B` retoned `k_undersuit`; `optics` the two dome lofts.
  - `helmetStyleOutsideMm(suit, style, right, forward, up)`: for `k_twin_domes` the socketed solid. Its only callers are in this file and its tests.
  - `coreHelmetDomes(suit)`: its Doxygen promises the two balls disjoint (centre distance above `2 R`) and each dome standing out of the shell; `buildHelmetStyleMeshes`' promises every optics vertex within `head_reach` of `head_center` and at least `k_stow_gap - 1 mm` from every stow.
- `src/unbound/render/suit_mesh.hpp` / `.cpp`: `buildSuitMeshes(suit, style)`; its `k_head` base is `buildHelmetStyleMeshes(suit, style.helmet).shell` (`suit_mesh.cpp` about line 2777).
- Callers: `render/renderer3d_impl.cpp` `buildSuitMeshUpload()` (lines 218, 234), `tools/mesh_stats/mesh_stats.cpp` (lines 60, 73).
- `src/unbound/render/surface_nets.hpp`: `buildSurfaceNets(sdf, grid, tone)`; closed where the surface passes each cell as one sheet.
- `tools/mesh_stats`: `suitMeshStats(suit, faction)`, `mesh_stats [--faction f] [--suit s]`.
- Issues: `docs/issues/high-26-11-01-08-core-head-triangle-count.md`, `docs/issues/low-26-11-02-16-surface-nets-ambiguous-faces.md` (the socket rim opens the shell on ambiguous cells).

## Design

One module, `render`, plus `tools/mesh_stats`. No shader, sim, config or thread change.

**Quality rule.** A mesh that approximates a curve of radius `c` with chords of length `l` errs by about `l^2 / (8 c)`. A level is a chord-error bound; halving the bound scales lengths by `sqrt(1/2)`:

| Level | Chord error | Cell scale | Segment scale |
|---|---|---|---|
| `k_high` | 0.5 mm | 1 | 1 |
| `k_ultra` | 0.25 mm | `sqrt(0.5)` = 0.7071 | `sqrt(2)` = 1.4142 |

A builder states its `k_high` cell or segment count and applies the scale; `ultra` then costs about twice the triangles of a curved surface. This plan applies it to the CORE shell's cell only; `segmentCount` is declared here for VF-04.

**The head.**
- Shell: surface nets of `B` (the unsocketed solid) over `gridAround(solid, joint, cell)` with `cell = k_core_shell_cell_mm * meshCellScale(quality)`, every vertex `k_primary`. `k_core_shell_cell_mm` becomes 16.
- `helmetStyleOutsideMm(k_twin_domes)` becomes `B`. `socketOutsideMm`, `socketedOutsideMm`, `k_core_socket_gap_mm`, `k_core_socket_rim_mm` and the `S > B` retoning are deleted.
- The domes keep emerging through the shell: part of each ball is inside `B`, hidden.

**Eye size.** Today the socket bares the whole front of each dome, so the eye shows as a disc of radius `R`. Without the socket only the cap outside the shell shows: with the centre sunk `s = R (1 - proud) = 0.5 R`, a disc of radius `sqrt(R^2 - s^2) = 0.866 R`. To show a disc of today's `R` at the same sink depth the ball's radius becomes `R' = sqrt(R^2 + s^2) = 1.118 R`:

| Constant | Today | New | Rule |
|---|---|---|---|
| `k_core_dome_radius_share` | 0.48 | 0.537 | `0.48 * sqrt(1.25)`, three decimals |
| `k_core_dome_proud_share` | 0.5 | 0.553 | `1 - 0.5 * 0.48 / 0.537`: the same sink depth in mm |

- Each dome then stands `0.553 * 0.537 = 0.297` of `helmet_half.right` out of the shell, against `0.5 * 0.48 = 0.24` today: about 6 mm more on the medium.
- The larger balls must still keep `coreHelmetDomes`' and the optics' documented relations (the two balls disjoint; optics within `head_reach`; `k_stow_gap - 1 mm` from every stow). These margins were not probed. Rule if one fails at the new values: lower `k_core_dome_radius_share` in steps of 0.01 (recomputing `k_core_dome_proud_share = 1 - 0.24 / share`, three decimals) until all hold on every suit, and state the kept value and the relation that bound it in the constant's Doxygen.

**Other numbers.** `k_core_shell_cell_mm` 16: probe core-head-1, closed on all suits, smooth in the picture.

**Probe results** (`generated/probe/core-head-1/`, BASE `616e648`, no fixes; sanity: the rest of each suit's triangle total is unchanged). Shell edges not shared by exactly two triangles: 0 on every suit at every cell. Shell triangles (no ring):

| Cell | Light / medium / heavy |
|---|---|
| 3 mm (today, socketed) | 60,828 / 82,908 / 112,436 |
| 8 mm | 7,624 / 10,728 / 14,904 |
| 10 mm | 4,928 / 6,920 / 9,484 |
| 12 mm | 3,392 / 4,728 / 6,616 |
| 14 mm | 2,496 / 3,468 / 4,848 |
| 16 mm | 1,876 / 2,652 / 3,704 |

Pictures of the CORE medium head: today `generated/sv/fidelity-sheet/core_medium/head_shaded/100.png`; the prototype without ring at 16 mm `generated/sv/core-head-proto/noring16/100.png` (binary `generated/probe/core-head-2/scene_viewer`, domes at today's size). `ultra` (cell 11.3 mm) lies between the probed 10 and 12 mm rows. Not pictured: the enlarged domes, the light and heavy heads.

### Public API sketch

`src/unbound/render/mesh_quality.hpp` (target `:mesh_quality`, no deps; namespace `unbound::render`):

```cpp
/// \brief How finely the generated meshes are built: `k_high` (the default) or `k_ultra` (about
///   twice the triangles on curved surfaces). The `graphics` config's `mesh_quality` tokens are
///   "high" | "ultra", in this order.
enum class MeshQuality : std::uint8_t { k_high, k_ultra };

/// \brief "high" -> k_high, "ultra" -> k_ultra; anything else (case-sensitive, untrimmed,
///   including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<MeshQuality> meshQualityFromToken(std::string_view token);

/// \brief The token of `quality`; inverse of `meshQualityFromToken`. An out-of-range value yields
///   "high". Pure.
[[nodiscard]] constexpr std::string_view meshQualityToken(MeshQuality quality);

/// \brief The largest distance (mm) a mesh of `quality` may leave between a chord and the curve
///   it approximates: 0.5 for `k_high`, 0.25 for `k_ultra`. The two scales below follow from it.
[[nodiscard]] constexpr double meshChordErrorMm(MeshQuality quality);

/// \brief The factor on a builder's `k_high` cell or step length: `sqrt(meshChordErrorMm(quality)
///   / meshChordErrorMm(k_high))`: 1 for `k_high`, `sqrt(0.5)` for `k_ultra`. Pure.
[[nodiscard]] constexpr double meshCellScale(MeshQuality quality);

/// \brief A builder's `k_high` segment count `high_count` at `quality`: `ceil(high_count /
///   meshCellScale(quality))`, so `high_count` for `k_high` and about 1.414 times it, rounded up,
///   for `k_ultra`. Pure.
/// \pre `high_count >= 1`.
[[nodiscard]] constexpr int segmentCount(int high_count, MeshQuality quality);
```

`src/unbound/render/helmet_style_mesh.hpp` (the `k_twin_domes` parts of the Doxygen are rewritten; the other styles' text stays):

```cpp
/// \brief A `k_twin_domes` dome's radius as a share of `helmet_half.right`: sized so the cap
///   standing out of the unsocketed shell is as wide as a ball of 0.48 of it. Engineering.
inline constexpr double k_core_dome_radius_share = 0.537;
/// \brief How far a dome stands out of the shell, as a share of its radius: its centre lies
///   0.24 `helmet_half.right` inside the shell. Engineering.
inline constexpr double k_core_dome_proud_share = 0.553;
/// \brief The surface-nets cell (mm) of the `k_twin_domes` shell at `MeshQuality::k_high`.
inline constexpr double k_core_shell_cell_mm = 16.0;

/// \brief ... (unchanged first sentences) ...
/// \detail ... `k_twin_domes`: `B = smin(E, J', 2 jaw_rounding)` (as before: the grown head
///   ellipsoid and the grown, lowered, tapered jaw box). The domes are not part of it: a dome
///   stands partly inside `B` and partly outside. The chin relations to the `k_compound_optics`
///   shell stand as before. ...
[[nodiscard]] double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style,
                                          double right, double forward, double up);

/// \brief The helmet of `suit` in `style` at `quality`.
/// \pre `suit` valid; `style` and `quality` declared enumerators.
/// \detail `k_compound_optics` and `k_slit_visor`: as before, the same mesh at every `quality`.
///   `k_twin_domes`: `shell` the surface nets of `helmetStyleOutsideMm(suit, k_twin_domes, ·)`
///   over the bounds of the grown head ellipsoid and the grown lowered jaw box, grown by two
///   cells, cell `k_core_shell_cell_mm * meshCellScale(quality)`; every vertex `k_primary`;
///   normals the distance function's gradient; every vertex within one cell of the zero set;
///   closed (every edge shared by exactly two triangles) on every suit at both qualities;
///   mirror-symmetric in `x` within one cell. `optics`: as before, for the domes of
///   `coreHelmetDomes(suit)`; the same mesh at every `quality`. Each dome's sphere meets the
///   shell: its centre is inside the solid and its outward pole outside. Clearance: as before.
///   Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(
    suit::SuitType suit, render::HelmetStyle style,
    render::MeshQuality quality = render::MeshQuality::k_high);
```

`coreHelmetDomes`' Doxygen keeps its relations; its radius and sink sentences follow the two constants.

`src/unbound/render/suit_mesh.hpp`: `buildSuitMeshes(suit, style, render::MeshQuality quality = render::MeshQuality::k_high)`; its `\pre` gains `quality`; its `k_head` sentence reads "base `buildHelmetStyleMeshes(suit, style.helmet, quality).shell`"; one sentence is added: "No other part reads `quality` yet."

`tools/mesh_stats/mesh_stats.hpp`: `suitMeshStats(suit, faction, render::MeshQuality quality = render::MeshQuality::k_high)` ("builds both mesh sets at `quality`"). Binary: `--quality high|ultra` (default high); an unknown value exits 2 like the other flags.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `helmet_style_mesh.hpp` | `//src/unbound/render:helmet_style_mesh` | 33 |
| `suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 31 |
| `mesh_quality.hpp` (new) | `//src/unbound/render:mesh_quality` | new leaf |

Both signature changes add a defaulted parameter, so no caller has to change. Expected size: 6 changed files, 1 new, two issue files deleted with their links, `render` plus `tools/mesh_stats`, about 50 coder turns.

### Derived data

- Start-up mesh build: the CORE head's grid shrinks from 3 mm to 16 mm cells (about 150 times fewer distance samples).
- Relation tests of the helmet (`helmet_style_mesh_test.cc`: closure, clearance to stows and `head_reach`, dome disjointness, symmetry, the socket tone, `helmetStyleOutsideMm`'s socket consequences) change with the contract or bind the new dome size; margins unprobed, handled by the rule in "Design".
- Anything placed from `coreHelmetDomes` (the optics draw) follows the new size by itself.
- Scene and info-page pictures of CORE heads are stale; out of scope.
- Kernel hash, snapshot, maps: untouched.

## Acceptance criteria

1. `render/mesh_quality.hpp` exists as target `:mesh_quality` with the declarations above.
2. `buildHelmetStyleMeshes`, `buildSuitMeshes` and `suitMeshStats` take the defaulted quality; `buildSuitMeshUpload()` and every other existing caller compile unchanged.
3. `bazel run //tools/mesh_stats -- --faction core` shows CORE `head` rows of at most 4,000 triangles on every suit; `-- --faction core --quality ultra` shows more triangles than `high` on every suit and fewer than 10,000.
4. The `k_twin_domes` shell is built as its Doxygen says, with no ring, rim or socket; `socketOutsideMm`, `socketedOutsideMm`, `k_core_socket_gap_mm`, `k_core_socket_rim_mm` and the `S > B` retoning are gone; `helmetStyleOutsideMm(k_twin_domes)` is `B`.
5. `k_core_dome_radius_share` and `k_core_dome_proud_share` have the values of "Design", or the lowered pair its rule gives, with the binding relation named in the Doxygen; `k_core_dome_proud_share == 1 - 0.24 / k_core_dome_radius_share` within 0.001.
6. `docs/issues/high-26-11-01-08-core-head-triangle-count.md` and `docs/issues/low-26-11-02-16-surface-nets-ambiguous-faces.md` are deleted with every code link to them. If the second issue names loci outside the CORE head, it is kept and only its CORE-head links go; say so in the commit message.
7. The pictures `tools/scene_viewer/scenes/fidelity_sheet.sh <out> core` writes show, in every `head_*` shot of every suit, a smooth head with two domes seated in it and no hole, crease, ring or loose triangle.
8. `tools/run_tests.sh` passes.

## Test contract

`meshQualityFromToken` / `meshQualityToken`: both tokens round-trip; `""`, "High", "ultra " and an unknown word give nullopt; an out-of-range value gives "high".

`meshChordErrorMm`, `meshCellScale`, `segmentCount`: `k_ultra`'s chord error is below `k_high`'s; the cell scale is 1 at `k_high`, below 1 at `k_ultra`, and equals the square root of the chord-error ratio; `segmentCount(n, k_high) == n`; `segmentCount(n, k_ultra) >= n` and equals `ceil(n / meshCellScale(k_ultra))` for several `n` including 1.

`buildHelmetStyleMeshes(k_twin_domes)`, for each suit and both qualities:
- The shell: every edge shared by exactly two triangles; every vertex `k_primary` and within one cell (the quality's) of the zero set of `helmetStyleOutsideMm`; unit normals; mirror symmetry in `x` within one cell.
- `optics` as before; the same at both qualities.
- `k_ultra` has more shell triangles than `k_high`.
- The other two styles give identical meshes at both qualities.

`helmetStyleOutsideMm(k_twin_domes)`: negative at the head centre; positive well outside; negative at each dome's centre and positive at its outward pole (centre plus radius along the solid's gradient there); equal to the smooth minimum of the two documented parts at sample points (no socket term).

`coreHelmetDomes`: its documented relations (disjoint balls, mirror pair, each standing out of the shell) on every suit; the cap outside the shell is at least as wide as a ball of 0.48 `helmet_half.right` would be (the cap's rim radius, measured where the dome's sphere meets the solid's zero set, is at least `0.47 helmet_half.right`).

`buildSuitMeshes`: the `k_head` base equals `buildHelmetStyleMeshes(...).shell` at the same quality; every other part is identical at both qualities.

`suitMeshStats` / `mesh_stats`: the default equals `k_high`; `--quality ultra` parses; a bad value exits 2; for CORE the `k_ultra` total exceeds the `k_high` total, for MERC and DEEP the two are equal.

Smoke: `buildSuitMeshes` for the CORE medium at `k_high`: the head base is non-empty and its triangle count is below a twentieth of the suit's total.

Must not be tested: the cell and share numbers themselves; any triangle count beyond the relations above; pixels.

## Playtest steps

- P-REN-82 CORE head. `suit_model = mesh`, a CORE agent of each suit, third person and a close spectator view; and `tools/scene_viewer/scenes/fidelity_sheet.sh generated/sv/core-head core`.
  - Correct: a smooth head with two glowing domes seated in it, the eyes as wide as before; no faceting at arm's length; head debris looks the same.
  - Wrong: eyes clearly smaller than before; a dome that looks stuck on or bulging far out; a dome touching the other or a stowed gun; visible facets on the crown or chin.
  - If you miss the recessed socket, that is `PLAN-core-head-ultra-socket.md`.

## Sequencing

Each step builds on its own.
`scripts/dependency_rules.txt` lists `render` edges per target: every step that adds a dep on `:mesh_quality` adds its line there in the same commit (`render:helmet_style_mesh -> render:mesh_quality`, `render:suit_mesh -> render:mesh_quality`, `tools/mesh_stats -> render:mesh_quality`), beside the existing lines of the same left side.

1. `render/mesh_quality.hpp` and its `cc_library`.
2. `helmet_style_mesh.hpp` / `.cpp`: the constants, `twinDomeMeshes(suit, quality)` without sockets, `helmetStyleOutsideMm`'s `k_twin_domes` branch as `B`, removal of the socket helpers, the defaulted parameter of `buildHelmetStyleMeshes`; `:helmet_style_mesh` gains the dep `:mesh_quality`. Run the helmet tests; apply the dome-size rule of "Design" if a documented dome relation fails. Existing tests of the removed socket behaviour are deleted or adjusted only as far as the tree needs to build and stay green; the new expectations are the tester's.
3. `suit_mesh.hpp` / `.cpp`: the defaulted parameter of `buildSuitMeshes`, passed to the head; `:suit_mesh` gains the dep `:mesh_quality`.
4. `tools/mesh_stats`: the parameter and `--quality`.
5. Issues: delete the two files and their code links as criterion 6 says.

Parallel: `PLAN-ground-lean` and the terrain plans touch other modules. No other plan may edit `helmet_style_mesh.*` meanwhile.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. Not established: whether ISSUE 26-11-02-16 names loci beyond the CORE head (criterion 6 covers both cases).
- [x] Geometric premises carry a probe result (`generated/probe/core-head-1/`, `core-head-2/`, sanity passed, no fixes) and pictures. Not probed: the enlarged domes (their look, and their margins to `head_reach`, the stows and each other; "Design" gives the coder a rule), `k_ultra`'s exact cell (between two probed cells), the light and heavy head in pictures.
- [x] Playtest and issue IDs are free or exist; no scene script added; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; signature changes are defaulted; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render and tools only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
