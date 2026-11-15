# PLAN-round-suit-parts: round suit parts sized by a turn and chord rule

Status: ready
Requires: `PLAN-core-head-mesh-quality`, `PLAN-mesh-quality-key` and `PLAN-helmet-style-split` merged.
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md "round shapes shall be round" (runway piece VF-04 of `PLAN-RUNWAY-visual-fidelity.md`, first part: the loft-built suit parts)
Concept sources: none; no `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Joint balls, robot-arm segments, thruster orbs, eye domes, mount tubes and flag poles are built with 16 or 24 segments round and 12 rings pole to pole, whatever their size, and read as polygons close up.
This plan sizes every smooth round suit part by one rule of `render/mesh_quality.hpp`: neighbouring segments turn at most 7.5 degrees at `high` and 5 degrees at `ultra`, relaxed on thin rods, tightened by the chord bound on large radii.
At `high` that is 48 segments round where today there are 24.

## Scope

- In:
  - `segmentsAround`, `bandsOverArc` and their constants in `render/mesh_quality.hpp`; `loftSegments` in `render/loft_mesh.hpp`.
  - Every smooth `buildLoft` call of `suit_mesh.cpp`, `arm_mesh.cpp`, `mount_mesh.cpp`, `flag_mesh.cpp` and `helmet_twin_domes.cpp`, and the thruster orb (`buildThrusterOrb`), sized by the rule at the build's quality.
  - `armMeshSet`, `buildArmSegmentMesh`, `buildArmBallMesh`, `buildThrusterOrb`, `buildFlagMesh`, `buildTubeMesh`, `buildArmSocketMesh` take a `render::MeshQuality`; `buildSuitMeshUpload` passes its level to all of them.
- Out (each a follow-up, see the end of this section):
  - Hard-edged parts: every `buildFacetedLoft` call (MERC and DEEP boots, the MERC flag), the shin greave and forearm hull (`buildTubeShell`, `k_tube_facets`, `k_forearm_hull_facets`), chevrons. MERC keeps flat faces by design. The developer wants DEEP's hard-edged parts to read as round shapes with hard segment edges; that is its own plan.
  - `k_core_dome_segments` / `k_core_dome_rings` (`render/core_muscle.hpp`, already 48 round), `k_merc_forearm_segments`, `merc_armour_mesh`'s `segments`.
  - Parts drawn per frame from `render/primitives` and `render/entity_effects` (skinned tubes, telescoping sleeves, stalks, capsules, projectiles).
  - Map structures (`render/structure_mesh`: `k_arc_segments`, `k_sphere_rings`).
  - The number of rings along a straight or conic tube (`k_loft_rings`, the arm segments' four rings, the flag arms' bend steps): they follow the profile, not the roundness.
- Follow-up plans, in this order: DEEP hard-edged parts; drawn primitives and tubes; structures (their radii are metres, so they need a cap or their own bound).

## Current state

After the three required plans: `render/mesh_quality.hpp` has `MeshQuality`, `meshChordErrorMm` (0.5 / 0.25), `meshCellScale` (1 / `sqrt(0.5)`), `segmentCount`; `buildSuitMeshes(suit, style, quality)` and `buildHelmetStyleMeshes(suit, style, quality)` exist; `buildSuitMeshUpload(quality)` (`render/renderer3d_impl.cpp`) passes its level to those two; the CORE dome loft `domeMesh` lives in `render/helmet_twin_domes.cpp`.

Read at `789fdfa`:
- `render/loft_mesh.hpp`: `buildLoft(rings, segments, tone)`: `rings.size() * segments + 2` vertices, ring `r`'s point `j` at `t = 2 pi j / segments` is vertex `r * segments + j`; `buildFacetedLoft` the hard-edged variant.
- `render/suit_mesh.hpp`: `k_loft_segments` 24, `k_loft_rings` 6, `k_suit_sphere_rings` 12, `k_pod_segments` 24, `k_pod_rings` 12, `k_pod_dish_rings` 4. `suit_mesh.cpp`: the joint ball (a sphere loft, "`k_suit_sphere_rings` rings of `k_loft_segments` points"), the smooth foot (`buildLoft(footRings(...), k_loft_segments, k_undersuit)`) and its skin variant (`phi = 2 pi j / k_loft_segments`), `buildThrusterOrb(float radius)` (its own vertex loops over `k_pod_segments`, `k_pod_rings`, `k_pod_dish_rings`; Doxygen at `suit_mesh.hpp` lines 153 to 167). `buildTubeMesh` and `buildArmSocketMesh` are called only from `suit_mesh.cpp`.
- `render/arm_mesh.hpp` / `.cpp`: `buildArmSegmentMesh(length_mm, radius_mm)`, `buildArmBallMesh(radius_mm)` (both `k_loft_segments`, the ball `k_suit_sphere_rings`), `armMeshSet(suit)`.
- `render/mount_mesh.cpp`: `k_tube_segments` 16 (`buildTubeMesh`), `k_socket_segments` 24 (`buildArmSocketMesh`).
- `render/flag_mesh.hpp` / `.cpp`: `k_flag_mesh_segments` 16; smooth lofts for the CORE and DEEP poles, arms and rods (rods with 6 segments); `buildFlagMesh(faction)`. The MERC flag is faceted.
- `render/helmet_style_mesh.hpp`: `k_dome_rings` 12, `k_dome_segments` 24; the dome is a `buildLoft` sphere whose end rings sit 5 degrees from the poles (`k_dome_pole_angle_rad`).
- Callers outside `render`'s builders: `renderer3d_impl.cpp` `buildSuitMeshUpload` (`armMeshSet`, `buildThrusterOrb`, `buildFlagMesh`); `tools/mesh_stats` (suit and helmet only).
- `k_loft_segments` is used in `suit_mesh.*` and `arm_mesh.*` and two tests; `k_suit_sphere_rings` in the same files and one test; no draw code indexes a mesh by these constants.

Probe `generated/probe/round-primitives-1/` (BASE `789fdfa`, both sanity lines passed, no fixes): every loft of every suit, arm set, orb and flag with its largest ring radius, counts and chord error today.

| Part | Largest radius (mm) | Segments / rings today | Chord error today (mm) |
|---|---|---|---|
| Largest ball per suit, light / medium / heavy | 67.4 / 79.3 / 101.1 | 24 / 12 | 0.58 / 0.68 / 0.87 |
| CORE smooth foot | 56.0 / 73.0 / 88.0 | 24 / 6 | 0.48 / 0.63 / 0.75 |
| Other joint balls | 27.3 to 57.1 | 24 / 12 | 0.23 to 0.49 |
| Arm balls and segments | 21.0 to 41.6 | 24 / 12, 4 or 2 | 0.18 to 0.36 |
| CORE eye domes (before `PLAN-core-head-mesh-quality` enlarges them) | 37.1 to 39.5 | 24 / 12 | 0.32 to 0.34 |
| Thruster orb (not a loft; radius from `suitThrusters`) | 40.0 | 24 / 12 + 4 | 0.34 (computed) |
| CORE / DEEP flag pole and DEEP sleeves | 28 to 40 | 16 / 2 | 0.54 to 0.77 |
| CORE flag arms | 28.0 | 16 / 11 | 0.54 |
| CORE flag rods | 4.0 | 6 / 2 | 0.54 |

The chord bound of 0.5 mm alone would leave most of these as they are or lower them (15 to 21 segments), although they read as polygons: what shows is the turn between neighbouring segments (15 degrees at 24 segments at any size). The developer accepted the turn bound below by number, without pictures.

## Design

One module, `render`, plus one call site file. No shader, sim, config or thread change.

**The rule** (in `mesh_quality.hpp`). For a circle of radius `r` (mm) at `quality`:

- `n_turn = ceil(360 / meshSegmentTurnDeg(quality))`: 48 at `high`, 72 at `ultra`.
- `n_facet = ceil(2 pi r / (k_mesh_facet_mm * meshCellScale(quality)))`: a segment need not be shorter than 3 mm at `high`, 2.1213 mm at `ultra`, so thin rods are not over-meshed.
- `n_chord = ceil(pi / acos(1 - e / r))` with `e = meshChordErrorMm(quality)`, taken as 0 when `r <= e`.
- `segmentsAround(r, quality) = max(n_chord, min(n_turn, max(k_mesh_min_segments, n_facet)))`, rounded up to a multiple of 4 (a ring then has points on both axes, so mirrored parts stay mirror-symmetric).

| Radius (mm) | `high` | `ultra` |
|---|---|---|
| 4 | 12 | 12 |
| 21 | 44 | 64 |
| 28 to 233 | 48 | 72 (up to 262) |
| 300 | 56 | 80 |

Recomputed: `r = 21`: `n_facet = ceil(131.95 / 3) = 44` at `high`, `ceil(131.95 / 2.1213) = 63`, rounded to 64, at `ultra`. `n_chord` exceeds 48 above `r = 233.5` (`1 - cos(pi / 48) = 0.002141`) and 72 above `r = 262.7`. `r = 300`: `n_chord = ceil(pi / acos(1 - 0.5 / 300)) = 55`, rounded to 56; at `ultra` `ceil(pi / acos(1 - 0.25 / 300)) = 77`, rounded to 80.

- `bandsOverArc(r, arc_rad, quality) = max(1, ceil(segmentsAround(r, quality) * arc_rad / (2 pi)))`: the bands along a meridian arc, so a band turns no more than a segment. A sphere pole to pole has `bandsOverArc(r, pi, quality)` bands (24 at `high` for `r >= 28`) and one ring more.

**Numbers** (engineering choices, all in `mesh_quality.hpp`): turn 7.5 / 5 degrees (the developer's decision; the CORE head's accepted 16 mm cells turn about 9 degrees at a 100 mm radius); `k_mesh_facet_mm` 3.0; `k_mesh_min_segments` 12.

**Application.** Every smooth loft takes its segment count from `loftSegments(rings, quality)` (the rule at the largest half axis of its rings). Rings along a meridian come from `bandsOverArc`:

| Builder | Segments round | Rings |
|---|---|---|
| Joint ball (`suit_mesh.cpp`), `buildArmBallMesh` | `segmentsAround(radius, q)` | `bandsOverArc(radius, pi, q) + 1`, polar angles evenly spaced as today |
| Smooth foot and its skin variant | `loftSegments(footRings, q)`; the skin's `phi = 2 pi j / segments` with the same count | `k_loft_rings`, unchanged |
| `buildArmSegmentMesh` | `loftSegments` | unchanged |
| `buildThrusterOrb` | `segmentsAround(radius, q)` for ball and dish | ball `bandsOverArc(radius, pi - acos(h), q)`, dish `bandsOverArc(k_pod_cut_radius_share * radius, rim_angle, q)`, where today's `k_pod_rings` and `k_pod_dish_rings` stand (`h` and `rim_angle` as in the function) |
| `buildTubeMesh`, `buildArmSocketMesh` | `loftSegments` | unchanged |
| CORE eye dome (`domeMesh`) | `segmentsAround(R, q)` | `bandsOverArc(R, pi - 2 * k_dome_pole_angle_rad, q) + 1` |
| `buildFlagMesh` CORE and DEEP smooth lofts (pole, arms, sleeves, rods) | `loftSegments` | unchanged |

- The constants `k_loft_segments`, `k_suit_sphere_rings`, `k_pod_segments`, `k_pod_rings`, `k_pod_dish_rings`, `k_dome_rings`, `k_dome_segments`, `k_tube_segments`, `k_socket_segments` are deleted. `k_flag_mesh_segments` stays only if a faceted flag part still reads it; otherwise it is deleted too.
- `buildFacetedLoft` calls and every part named in "Out" keep their counts.
- Inside `buildSuitMeshes` the quality reaches the joint ball, the foot and the two mount builders through whatever context the function already passes to its part builders.
- Dependency edges (new lines in `scripts/dependency_rules.txt`, beside the lines of the same left side): `render:loft_mesh -> render:mesh_quality`, `render:arm_mesh -> render:mesh_quality`, `render:mount_mesh -> render:mesh_quality`, `render:flag_mesh -> render:mesh_quality`. `render:suit_mesh`, `render:helmet_style_mesh` and `render:backend_3d` have theirs from the required plans.

**Cost at `high`.** A sphere loft goes from `2 * 24 * 11 + 48 = 576` to `2 * 48 * 24 + 96 = 2,400` triangles; at `ultra` `2 * 72 * 36 + 144 = 5,328`. A suit has four or five such balls per side set, the arm set three; the orb is one mesh drawn 4, 8 or 16 times (light, medium, heavy: probe `THRUSTER` rows). Suits have 68k to 207k triangles today (probe `TRIS` rows), so the rise is a few percent to about 15 %. The developer's draft states triangle count is not a concern.

### Public API sketch

`src/unbound/render/mesh_quality.hpp` (added; `<cmath>` functions are not `constexpr` in C++20, so these two are `inline`, not `constexpr`):

```cpp
/// \brief The largest turn (degrees) between neighbouring segments of a round part: 7.5 for
///   `k_high`, 5 for `k_ultra`.
[[nodiscard]] constexpr double meshSegmentTurnDeg(MeshQuality quality);

/// \brief A segment of a round part need not be shorter than this (mm) at `k_high`; at another
///   level it is scaled by `meshCellScale`. Engineering.
inline constexpr double k_mesh_facet_mm = 3.0;

/// \brief The fewest segments `segmentsAround` returns. Engineering.
inline constexpr int k_mesh_min_segments = 12;

/// \brief How many segments a full circle of radius `radius_mm` gets at `quality`.
/// \pre `radius_mm > 0` and finite; `quality` a declared enumerator. For `radius_mm <= 0` or a
///   non-finite value the result is `k_mesh_min_segments`.
/// \detail With `n_turn = ceil(360 / meshSegmentTurnDeg(quality))`, `n_facet = ceil(2 pi
///   radius_mm / (k_mesh_facet_mm * meshCellScale(quality)))` and `n_chord = ceil(pi / acos(1 -
///   e / radius_mm))` for `e = meshChordErrorMm(quality) < radius_mm`, else 0: the result is
///   `max(n_chord, min(n_turn, max(k_mesh_min_segments, n_facet)))` rounded up to a multiple
///   of 4. So it is a multiple of 4, at least `k_mesh_min_segments`, never falls when
///   `radius_mm` grows, is never lower at `k_ultra` than at `k_high`, equals `n_turn` (48 at
///   `k_high`, 72 at `k_ultra`) for radii from 28 mm to 230 mm, and above that grows so the
///   chord error stays within `meshChordErrorMm(quality)`. Pure.
[[nodiscard]] inline int segmentsAround(double radius_mm, MeshQuality quality);

/// \brief How many bands a meridian arc of `arc_rad` radians on a sphere of `radius_mm` gets at
///   `quality`: `max(1, ceil(segmentsAround(radius_mm, quality) * arc_rad / (2 pi)))`, so a band
///   turns no more than a segment does. Pure.
/// \pre `0 < arc_rad <= 2 pi`; `radius_mm` and `quality` as `segmentsAround`. For `arc_rad <= 0`
///   the result is 1.
[[nodiscard]] inline int bandsOverArc(double radius_mm, double arc_rad, MeshQuality quality);
```

`src/unbound/render/loft_mesh.hpp`:

```cpp
/// \brief The segment count a smooth loft through `rings` gets at `quality`:
///   `render::segmentsAround(r, quality)` with `r` the largest length of any ring's `axis_a` or
///   `axis_b`. Pure.
/// \pre `rings` not empty; otherwise the result is `render::k_mesh_min_segments`.
[[nodiscard]] int loftSegments(std::span<LoftRing const> rings, render::MeshQuality quality);
```

Changed signatures, each with `render::MeshQuality quality = render::MeshQuality::k_high` as the last parameter, `\pre` gaining "`quality` a declared enumerator", and every count in the Doxygen restated by the table in "Design":

```cpp
// arm_mesh.hpp
/// \brief ... `loftSegments(rings, quality)` points per ring ... (index formulas with that count)
[[nodiscard]] EntityMeshData buildArmSegmentMesh(double length_mm, double radius_mm,
                                                 render::MeshQuality quality = ...);
/// \brief ... a `buildLoft` of `bandsOverArc(radius_mm, pi, quality) + 1` rings of
///   `segmentsAround(radius_mm, quality)` points ...
[[nodiscard]] EntityMeshData buildArmBallMesh(double radius_mm, render::MeshQuality quality = ...);
/// \brief ... every segment and ball built at `quality`; blocks do not read it.
[[nodiscard]] ArmMeshSet armMeshSet(suit::SuitType suit, render::MeshQuality quality = ...);

// suit_mesh.hpp
/// \brief ... Ball surface: `S x B` with `S = segmentsAround(radius, quality)` and `B =
///   bandsOverArc(radius, pi - acos(h), quality)`, ring `i` at polar angle `acos(h) + (pi -
///   acos(h)) i / B` ...; dish: `S x D`, `D = bandsOverArc(k_pod_cut_radius_share * radius,
///   rim_angle, quality)` ... (all other sentences unchanged)
[[nodiscard]] EntityMeshData buildThrusterOrb(float radius, render::MeshQuality quality = ...);

// mount_mesh.hpp
[[nodiscard]] EntityMeshData buildTubeMesh(std::array<double, 3> const& from,
                                           std::array<double, 3> const& to, double radius_mm,
                                           FrameOffsetMm bone_joint,
                                           render::MeshQuality quality = ...);
[[nodiscard]] EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint,
                                                render::MeshQuality quality = ...);

// flag_mesh.hpp
/// \brief ... the smooth lofts of the CORE and DEEP flags have `loftSegments(rings, quality)`
///   points per ring; the MERC flag is the same mesh at every `quality`.
[[nodiscard]] EntityMeshData buildFlagMesh(render::Faction faction,
                                           render::MeshQuality quality = ...);
```

`buildSuitMeshes` (`suit_mesh.hpp`): the sentence "No other part reads `quality` yet" becomes "The joint balls, the smooth foot (base and skin), `buildTubeMesh` and `buildArmSocketMesh` are built at `quality` by `segmentsAround` / `loftSegments` / `bandsOverArc`; hard-edged parts and plates do not read it"; the joint-ball and foot sentences (lines 300, 624 to 627 at `789fdfa`) name those functions where they name `k_suit_sphere_rings` and `k_loft_segments`.

`buildHelmetStyleMeshes` (`helmet_style_mesh.hpp`): for `k_twin_domes`, "`optics`: ... the same mesh at every `quality`" becomes "`optics`: per dome a `buildLoft` sphere of `bandsOverArc(R, pi - 2 * 5 degrees, quality) + 1` rings of `segmentsAround(R, quality)` points, end rings 5 degrees from the poles"; the other sentences stay.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `loft_mesh.hpp` | `//src/unbound/render:loft_mesh` | 43 |
| `mount_mesh.hpp` | `//src/unbound/render:mount_mesh` | 40 |
| `helmet_style_mesh.hpp` | `//src/unbound/render:helmet_style_mesh` | 33 |
| `suit_mesh.hpp` | `//src/unbound/render:suit_mesh` | 31 |
| `arm_mesh.hpp` | `//src/unbound/render:arm_mesh` | 24 |
| `flag_mesh.hpp` | `//src/unbound/render:flag_mesh` | 14 |
| `mesh_quality.hpp` | `//src/unbound/render:mesh_quality` | leaf; after the required plans also `render:api` (194) |

All within `render`; every signature change is a defaulted parameter and `mesh_quality.hpp` only gains declarations, so no dependent has to change. Step 1 holds the two shared additions alone.
Expected size: 14 files (`mesh_quality.hpp`, `loft_mesh.hpp` / `.cpp`, `suit_mesh.hpp` / `.cpp`, `arm_mesh.hpp` / `.cpp`, `mount_mesh.hpp` / `.cpp`, `flag_mesh.hpp` / `.cpp`, `helmet_twin_domes.cpp`, `helmet_style_mesh.hpp`, `renderer3d_impl.cpp`) plus `render/BUILD.bazel` and the rules list; one module; about 90 coder turns. It is two files over the dozen; it stays one plan because every step is the same substitution inside one module and each step is green on its own.

### Derived data

- Uploaded mesh sizes and start-up build time rise slightly (lofts are cheap; no distance sampling).
- Tests that read the deleted constants (`k_loft_segments` in two test files, `k_suit_sphere_rings` in one) or fix a loft's vertex count: they follow the new contract; the coder changes them only as far as the tree needs to build and stay green.
- Relation tests of the touched parts (closure, tones, the orb's "every vertex within `r`", the dome clearances to stows and `head_reach`): a finer mesh of the same surface stays inside the same sphere, so no margin moves. Not measured.
- Scene and info-page pictures showing these parts are stale; out of scope.
- Kernel hash, snapshot version, maps, replays: untouched.

## Acceptance criteria

1. `mesh_quality.hpp` and `loft_mesh.hpp` have the declarations of the sketch; `segmentsAround` gives the values of the table in "Design" for radii 4, 21, 28, 100, 233 and 300 mm at both levels.
2. No smooth `buildLoft` call in `suit_mesh.cpp`, `arm_mesh.cpp`, `mount_mesh.cpp`, `flag_mesh.cpp` or `helmet_twin_domes.cpp` passes a literal or a constant as its segment count: each passes `loftSegments` or `segmentsAround` at the build's quality.
3. The nine constants named in "Design" are gone from the tree (`grep -rw` finds none of them in `src` or `tools`).
4. Every `buildFacetedLoft` call, `k_tube_facets`, `k_forearm_hull_facets`, `k_core_dome_segments`, `k_core_dome_rings` and `k_merc_forearm_segments` are unchanged in the diff.
5. `buildSuitMeshUpload` passes its quality to `armMeshSet`, `buildThrusterOrb` and `buildFlagMesh` as well as to the two suit builders.
6. For each suit and each faction, `bazel run //tools/mesh_stats` shows no part row with fewer triangles than before the plan, and `-- --quality ultra` shows a total above the `high` total.
7. The pictures `tools/scene_viewer/scenes/fidelity_sheet.sh <out>` writes for all three factions show, in the shaded and clay views of every suit, no visible polygon outline on joint balls, eye domes and (CORE) feet at the 3 m shots, and none on the head shot's domes.
8. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

`meshSegmentTurnDeg`: lower at `k_ultra` than at `k_high`.

`segmentsAround(r, q)`, both levels:
- Classes: thin (`r` of a few mm: the result is `k_mesh_min_segments`), middle (28 to 230 mm: `ceil(360 / meshSegmentTurnDeg(q))`), large (above 300 mm: more than that).
- Relations over a sweep of radii (for example 1 mm to 2 m in steps of a few percent): a multiple of 4; at least `k_mesh_min_segments`; never falls as `r` grows; `k_ultra >= k_high`; for radii of 28 mm and more the chord error `r (1 - cos(pi / n))` is at most `meshChordErrorMm(q)`; the turn `360 / n` is at most `meshSegmentTurnDeg(q)` wherever the segment length `2 r sin(pi / n)` exceeds `k_mesh_facet_mm * meshCellScale(q)` by more than 5 %.
- Violations: `r = 0`, negative, NaN and infinity give `k_mesh_min_segments`.

`bandsOverArc`: 1 for a tiny arc and for `arc_rad <= 0`; equals `segmentsAround / 2` for `arc_rad = pi` when that is whole; never falls as the arc or the radius grows; `bands * 2 pi / arc_rad >= segmentsAround` within one band.

`loftSegments`: equals `segmentsAround` of the largest half axis for rings of mixed radii and for an ellipse (the longer axis counts); an empty span gives `k_mesh_min_segments`.

Builders, for both levels (and each suit or faction where they take one): the mesh is closed and wound outward as before; vertex and triangle counts follow `buildLoft`'s formula with the documented counts; `k_ultra` has more triangles than `k_high` for every smooth round part; `buildArmBallMesh` and `buildThrusterOrb` vertices lie within the radius as documented; the MERC flag is identical at both levels; `armMeshSet` blocks are identical at both levels; the default argument equals `k_high`.

`buildSuitMeshes`, `buildHelmetStyleMeshes`: the existing relations at both levels; the `k_twin_domes` optics differ between the levels; hard-edged parts (a MERC or DEEP foot base) are identical at both levels.

Smoke: `armMeshSet`, `buildThrusterOrb(suitThrusters(suit).front().radius)` and `buildFlagMesh` for every suit and faction at `k_high`, as `buildSuitMeshUpload` calls them: non-empty and closed.

Must not be tested: 48, 72, 7.5, 5, 3.0 or 12 as literals outside the classes above (use the functions and constants); any triangle total; pixels.

## Playtest steps

- P-REN-84 Round suit parts. `suit_model = mesh`; one agent of each faction and suit, third person and a close spectator view; and `tools/scene_viewer/scenes/fidelity_sheet.sh generated/sv/round-parts`.
  - Correct: shoulder, elbow, hip and knee balls, robot-arm joints and segments, thruster orbs, CORE eyes and CORE / DEEP flag poles have a smooth outline at arm's length; MERC plates and boots are as angular as before.
  - Wrong: a ball or orb with visible corners; a part that changed shape or size; a seam or dark line where a ball meets a limb that was not there before; a frame-rate drop with 16 heavies in view.
  - Over-corrected: MERC parts or DEEP boots turned round (they are a later plan).
  - With `mesh_quality = ultra` and a relaunch: the same picture, no visible difference expected at normal distances.

## Sequencing

Each step builds on its own and leaves the tree green.

1. `mesh_quality.hpp`: `meshSegmentTurnDeg`, the two constants, `segmentsAround`, `bandsOverArc`. `loft_mesh.hpp` / `.cpp`: `loftSegments`; `:loft_mesh` gains the dep `:mesh_quality`; the rules line.
2. `arm_mesh.hpp` / `.cpp`: the three functions; dep and rules line.
3. `mount_mesh.hpp` / `.cpp`: the two functions; dep and rules line.
4. `suit_mesh.hpp` / `.cpp`: joint ball, smooth foot and skin foot, `buildThrusterOrb`, quality passed to the mount builders; delete the five `suit_mesh.hpp` constants once nothing reads them (`arm_mesh` no longer does after step 2).
5. `helmet_twin_domes.cpp`, `helmet_style_mesh.hpp`: the dome; delete `k_dome_rings`, `k_dome_segments`.
6. `flag_mesh.hpp` / `.cpp`: the smooth lofts; dep and rules line.
7. `renderer3d_impl.cpp`: pass the quality to `armMeshSet`, `buildThrusterOrb`, `buildFlagMesh`; its Doxygen.
8. Fidelity sheets for the art review (run outside the sandbox).

Parallel: not with any plan that edits `suit_mesh.*`, `arm_mesh.*`, `mount_mesh.*`, `flag_mesh.*` or `helmet_twin_domes.cpp` (the CORE tentacle plan must come after step 5 or wait for the merge). The MERC head plan (`helmet_slit_visor.cpp`) can run beside it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer decision or engineering choice) and the table was recomputed from the rule.
- [x] "Current state" is cited from the code at `789fdfa` and the probe. Not established: the files' exact content after the three required plans; how `buildSuitMeshes` hands context to its part builders (the Design leaves the route to the coder).
- [x] Probe `generated/probe/round-primitives-1/`, BASE `789fdfa`, sanity passed, no fixes. Not probed: how 48 segments look (accepted by number by the developer), the triangle totals after the change, start-up time, frame rate with many heavies.
- [x] P-REN-84 is free (82 and 83 are taken by ready plans); no issue ID named; no scene script added; no "with tests" in coder steps.
- [x] New edges listed for `scripts/dependency_rules.txt`; all inside `render`; no cycle (`mesh_quality` is a leaf).
- [x] Blast radius filled in; shared additions are step 1; size is two files over the limit, reason stated.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
