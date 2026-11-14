# PLAN-merc-head-brow: a rounder MERC head with a brow edge that ends in ear stumps

Status: ready
Requires: `PLAN-helmet-style-split` merged (the MERC head then lives in `helmet_slit_visor.cpp`). Independent of `PLAN-round-suit-parts` and `PLAN-core-mouth-tentacles` (other files).
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md "merc heads: ROUNDer with a deliberate stealth-like edge above the eye slits; elf-ears become part of the shape of the head, extending the line above the slits to the sides as short angled stumps; vertical slits shall become a bit more prominent (longer, not thicker)" (runway piece VF-07 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: `docs/background/merc.md` "Helmet. A smooth, faceted dome with one narrow glowing slit visor."; `docs/art/merc/merc_medium_suit_draft.png`. No `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The MERC head is a 52-plane solid with two long thin blades behind the temples; close up it reads as a coarse lump with fins stuck on.
This plan makes the dome finer (still flat facets, MERC's language), adds one deliberate sharp edge above the slit that sweeps back and ends in two short ear stumps (one continuous line, the stumps part of the head), and lengthens the stitch marks on the slit.

## Scope

- In:
  - The dome `P`: the same support-plane construction with 20 azimuths and 11 elevation rings instead of 10 and 5.
  - The brow lens `L`: one convex solid whose sharp rim is the brow edge and the two ear stumps; it replaces the blades.
  - Stitch marks 18 mm high instead of 10 (same width).
  - The public accessor `mercBrowLens` and the contracts of `helmetStyleOutsideMm` and `buildHelmetStyleMeshes` for `k_slit_visor`.
  - ISSUE 26-11-02-00 closed (the blades it is about are gone; see "Current state").
- Out:
  - Smooth normals on the MERC head: it stays faceted (developer's decision: MERC keeps flat faces and angles).
  - The slit's height, reach and colour; the stitch positions (`mercStitchRights`).
  - The CORE and DEEP heads, the MERC body plates (VF-09), any `MeshQuality` dependence (the MERC head is the same mesh at every quality).
  - `docs/background/merc.md` (human-owned; the developer updates the canon).
  - The arm layout (`animation/arm_layout`).

## Current state

Read at `7b2514c`. After `PLAN-helmet-style-split` the code below sits in `src/unbound/render/helmet_slit_visor.cpp` (private file of `//src/unbound/render:helmet_style_mesh`) with the same names; `helmet_style_mesh.cpp` keeps the dispatcher.

- `mercFacets(suit)`: plane normals straight up, straight down and `d(a, e)` for `e` in 60, 30, 0, -30, -60 degrees and `a = 360 k / k_merc_helmet_azimuths` (10); each plane's offset is the support of `buildHelmetShellMesh(suit)`'s vertices and their mirror images (`render/anatomy_mesh.hpp`, head bone's rest frame, local `(x, y, z) = (right, up, forward)`).
- `rightBlade`, `mirroredBlade`, `MercBlade`: a triangular prism from two points on `P` (azimuth 100 degrees) to a tip at `k_merc_blade_reach_share` (1.75) of `head_reach` behind the head; `mercHelmetSolid(suit)` caches `{facets, blades}` per suit in a function-local static.
- `helmetStyleOutsideMm(suit, k_slit_visor, ·)` is `min(P, blade+, blade-)`. Outside `helmet_style_mesh.cpp` and its test nothing calls it for `k_slit_visor` (`grep -rn helmetStyleOutsideMm src unbound tools`).
- `slitVisorMeshes(suit)`: `shell` = `P`'s clipped, welded faces, then the blades' faces, through `buildFacetedSolid`; `optics` = the slit slab and one up and one down stitch triangle per `mercStitchRights(suit)`, each sample `opticsSample` (the exit of a ray from `P`, moved `k_merc_optics_proud_mm` along the exit facet's normal).
- Constants in `helmet_style_mesh.hpp`: `k_merc_helmet_azimuths` 10, six `k_merc_blade_*`, `k_merc_stitch_height_mm` 10, `k_merc_slit_half_height_mm` 6, `k_merc_stitch_half_width_mm` 6, `k_merc_optics_proud_mm` 1.5. The `k_merc_blade_*` constants are named only in that header, its `.cpp` and `helmet_style_mesh_test.cc`.
- Head sizes (probe `merc-head-1`): `head_center` is 5 mm above `eye_up` on every suit; `head_reach` 130 / 155 / 180 mm (light / medium / heavy); today's `P` leaves the eye height 110.3 / 128.9 / 151.2 mm in front of `head_center` and 90.9 / 110.1 / 131.6 mm to the side.
- `docs/issues/low-26-11-02-00-merc-blades-unchecked-against-arms.md`: the blades reach past the sphere the arm layout keeps the idle arm off (`head_reach + r + k_arm_head_margin_mm`, `animation/arm_layout.hpp`, 20 mm); it also notes that the chin clause "less than 5 mm deeper" has no test. Code link: `// ISSUE 26-11-02-00` above `k_merc_blade_reach_share`.
- Pictures of today's head: `generated/sv/fidelity-sheet/merc_*/head_*/100.png` (scene `tools/scene_viewer/scenes/fidelity_sheet.sh`).

## Design

One module (`render`), one target (`:helmet_style_mesh`). No new dependency edge. No sim, wire, config or threading change.

The `k_slit_visor` solid becomes `min(P, L)`:

- **`P`, the dome.** `mercFacets` unchanged except for its direction set: `k_merc_helmet_azimuths` 20 and the rings `k_merc_helmet_elevations_deg` (75 to -75 in steps of 15). The old directions are a subset of the new ones, so the new `P` lies inside the old one and every clearance the old `P` kept (stows, `head_reach`, the chin against the chest) still holds. 222 planes.
- **`L`, the brow lens.** A double pyramid over a planar convex rim of 12 points, built as `mercBrowLens` documents. Only its rim region stands out of `P`: in front it is a knife edge 7.7 mm proud and about 7 mm thick where it leaves the dome, 30 to 37 mm above the eye line; it sweeps straight back from the brow's end (azimuth 60 degrees) to the ear tip (azimuth 120 degrees), which stands 36 to 39 mm out of the dome; behind the ears the rim runs inside the dome and shows nothing. The rim plane rises toward the back by 10 degrees, so the ear tips sit 63 to 75 mm above the eye line. The blades and every `k_merc_blade_*` constant are deleted.
- **Stitches.** `k_merc_stitch_height_mm` 18. An up stitch then ends 24 mm above the eye line, 6 to 8 mm clear of the lens's underside (probe). On the light its tip passes from the level facet onto the 15 degree ring (the level facet ends 21 mm above the eye line on the centre line); `opticsSample` already follows whichever facet the ray leaves through.
- **Mesh.** `shell`: `P`'s faces as today, then the lens's 24 triangles, one `buildFacetedSolid` call, every vertex `k_primary`, flat normals. The lens's hidden inner parts stay in the mesh, as the blades' roots did. `optics`: as today.
- **Cache.** `MercHelmetSolid` holds `facets` and the lens (rim, apexes, 24 planes) instead of the blades; still built once per suit.

Numbers (engineering, all in `helmet_style_mesh.hpp`; chosen by probe `merc-head-1`, see "Probe"):

| Constant | Value | Meaning |
|---|---|---|
| `k_merc_helmet_azimuths` | 20 | was 10 |
| `k_merc_helmet_elevations_deg` | 75, 60, 45, 30, 15, 0, -15, -30, -45, -60, -75 | new, `std::array<double, 11>` |
| `k_merc_brow_rise_mm` | 32 | the rim's front height over `eye_up` |
| `k_merc_brow_overhang_mm` | 8 | how far the brow points stand out of `P` along their azimuth |
| `k_merc_brow_half_angle_deg` | 60 | the brow runs to this azimuth each way |
| `k_merc_brow_step_deg` | 15 | azimuth between brow points |
| `k_merc_ear_azimuth_deg` | 120 | the ear tip's azimuth |
| `k_merc_ear_length_mm` | 30 | how far the ear tip stands out of `P` along its azimuth |
| `k_merc_brow_tilt_deg` | 10 | the rim plane's rise toward the back |
| `k_merc_brow_back_inset_mm` | 25 | how far the rear rim point lies inside `P` |
| `k_merc_brow_apex_up_mm` | 40 | upper apex over the rim plane |
| `k_merc_brow_apex_down_mm` | 60 | lower apex under the rim plane |
| `k_merc_stitch_height_mm` | 18 | was 10 |

The art coder may tune the brow and ear constants while every relation of the API sketch holds (convex rim, tip within `head_reach + 10 mm`, rear point and apexes inside the dome, stitches outside the lens); the table is the starting point the probe verified.

### Probe

`generated/probe/merc-head-1/` (BASE `7b2514c`, sanity passed, no fixes): the construction above over 48 parameter rows per suit. The row of the table (rise 32, overhang 8, ear 30 at 120 degrees, tilt 10), light / medium / heavy:

| Quantity | Light | Medium | Heavy |
|---|---|---|---|
| Lens convex (every rim point and apex behind all 24 planes) | yes | yes | yes |
| Smallest turn at a rim corner (sine; positive = convex) | 0.219 | 0.229 | 0.249 |
| Front rim point outside `P` | 7.7 mm | 7.7 | 7.7 |
| Ear tip outside `P` | 36.4 mm | 37.8 | 39.4 |
| Rear rim point outside `P` | -11.0 mm | -11.4 | -8.7 |
| Ear tip beyond the `head_reach` sphere | 7.1 mm | 2.7 | -0.1 |
| Nearest stow solid to the lens | 492 mm | 353 | 385 |
| Up stitch apex (18 mm stitch) outside the lens | 6.0 mm | 8.3 | 7.9 |
| Lens covers the dome's front, above the eye line | 29.8 to 37.0 mm | 30.2 to 36.5 | 30.8 to 36.0 |
| Ear tip above the eye line | 63 mm | 69 | 75 |

Also measured: the new `P` lies inside the old one (largest old-`P` value on the new surface 0.0000 mm), and every vertex of `buildHelmetShellMesh` lies inside or on both.
An ear of 40 mm fails the reach bound on the light (12.5 to 17.4 mm beyond), which is why the ear is 30 mm; rows without tilt leave the ears level with the brow.
Not probed: how the head looks. That is the art coder's and art-critic's loop on the head sheets.

### Public API sketch

`src/unbound/render/helmet_style_mesh.hpp` (namespace `unbound::render3d`). The constants of the table carry a one-line `\brief` each with "Engineering (tuned in playtest)", as the existing ones do.

```cpp
/// \brief The brow lens of `suit`'s `k_slit_visor` helmet: its rim and its two apexes, body frame
///   `(right, forward, up)`, mm.
struct MercBrowLens {
    /// Rim points: azimuths 0, 15, 30, 45, 60 (the brow), `k_merc_ear_azimuth_deg` (the right ear
    /// tip), 180 (the rear point), then the mirror images in `right` of the ear tip and of the
    /// brow points at 60, 45, 30, 15: 12 points, clockwise seen from above.
    std::array<std::array<double, 3>, 12> rim{};
    std::array<double, 3> apex_up{};
    std::array<double, 3> apex_down{};
};

/// \brief The brow lens of `suit`. Pure, deterministic; built once per suit.
/// \pre `suit` valid.
/// \detail With `P` the dome (see `helmetStyleOutsideMm`), `O = (0, head_center.forward, eye_up +
///   k_merc_brow_rise_mm)`, `d(a) = (sin a, cos a, 0)` and `E(a)` the point where the ray from `O`
///   along `d(a)` leaves `P`: the right-side rim points are `E(a) + k_merc_brow_overhang_mm d(a)`
///   for `a = 0, k_merc_brow_step_deg, ..., k_merc_brow_half_angle_deg`, `E(a) +
///   k_merc_ear_length_mm d(a)` for `a = k_merc_ear_azimuth_deg`, and `E(180) -
///   k_merc_brow_back_inset_mm d(180)`. Then every point's `up` is set to `eye_up +
///   k_merc_brow_rise_mm + tan(k_merc_brow_tilt_deg) (F.forward - forward)`, `F` the point at `a =
///   0`, so the rim lies in one plane that contains the `right` axis direction and rises toward
///   the back. `M` is the point of that plane at `(0, head_center.forward)`, `n = (0, sin tilt, cos
///   tilt)` its unit normal: `apex_up = M + k_merc_brow_apex_up_mm n`, `apex_down = M -
///   k_merc_brow_apex_down_mm n`. The lens `L` is the convex hull of the rim and the two apexes:
///   24 triangles, each a rim edge with one apex.
///   Held on every shipped suit: the rim is mirror-symmetric in `right` (1e-9) and strictly convex
///   in plan (every corner turns the same way); every rim point and both apexes lie behind or on
///   all 24 face planes (1e-6); the brow points and both ear tips lie outside `P` and on the
///   helmet's surface (`helmetStyleOutsideMm` within 1e-6 of 0 there); the rear point and both
///   apexes lie inside the helmet (`helmetStyleOutsideMm < 0`); every rim point lies within
///   `head_reach + 10 mm` of `head_center` (`bodyLandmarks`); each ear tip is the rim point
///   farthest from the centre line and lies above every brow point.
[[nodiscard]] MercBrowLens mercBrowLens(suit::SuitType suit);
```

Changed Doxygen (the `k_slit_visor` parts only; the other styles' text stays):

```cpp
/// \detail ... `k_slit_visor`: `min(P, L)`. `P(q) = max over the facet normals n of (n · q -
///   h(n))`; the facet normals are `d(a, e) = (sin a cos e, cos a cos e, sin e)` for `e` in
///   `k_merc_helmet_elevations_deg` and `a = 360 k / k_merc_helmet_azimuths` degrees, plus
///   straight up and straight down; `h(n)` is the largest `n · v` over the vertices `v` of
///   `buildHelmetShellMesh(suit)` in the body frame and their mirror images in `right`. `L(q)` is
///   the largest signed distance of `q` to the 24 face planes of `mercBrowLens(suit)`.
///   Consequences: every vertex of `buildHelmetShellMesh(suit)` lies inside or on `P` (within
///   1e-3 mm); the value is mirror-symmetric in `right`. The solid is built once per suit. Pure.
[[nodiscard]] double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style,
                                          double right, double forward, double up);

/// \detail ... `k_slit_visor` (the same meshes at every `quality`): `shell` the faces of `P`
///   (each plane's polygon clipped by the others, faces with fewer than 3 corners dropped, equal
///   corners welded so neighbouring faces share them exactly) followed by the 24 triangles of
///   `mercBrowLens(suit)` (rim edge by rim edge, upper apex before lower), all through
///   `buildFacetedSolid`, every vertex `k_primary`, flat normals; no shell vertex lies outside
///   the solid (`helmetStyleOutsideMm <= 1e-3`). `optics` the slit slab followed by one pair of
///   stitch slabs (up triangle, then down triangle) per entry of `mercStitchRights(suit)` in
///   order, all through `buildFacetedSolid` as single triangles, every vertex `k_emissive`, flat
///   normals. The slit: heights `eye_up ± k_merc_slit_half_height_mm`, azimuths
///   `±k_merc_slit_half_angle_deg` in steps of `k_merc_cast_step_deg`, each sample where the
///   horizontal ray from `(0, head_center.forward, height)` along `(sin a, cos a, 0)` leaves `P`.
///   A stitch at `right = x`: the triangle of base half width `k_merc_stitch_half_width_mm` on
///   the slit's edge and height `k_merc_stitch_height_mm` away from the slit, at most 4 mm
///   between grid points, each point the front of `P` at its `(right, up)`. Each slab's outer
///   face is its samples moved `k_merc_optics_proud_mm` along the normal of the facet they lie
///   on, its inner face the samples themselves. So every optics vertex lies between 0 and
///   `k_merc_optics_proud_mm` outside the helmet (`helmetStyleOutsideMm`, 1e-3): none is covered
///   by the lens. The slit's vertices have `up` within `k_merc_slit_half_height_mm +
///   k_merc_optics_proud_mm` of `eye_up`, every stitch's vertices within
///   `k_merc_slit_half_height_mm + k_merc_stitch_height_mm + k_merc_optics_proud_mm` of `eye_up`
///   and within `k_merc_stitch_half_width_mm + k_merc_optics_proud_mm` of its `right`. Both
///   meshes: mirror-symmetric in `right` (1e-3 mm), closed, counter-clockwise seen from outside.
///   Clearance (body frame, at rest): every optics vertex and every shell vertex above the jaw's
///   top face (`up >= chin_up + 2 jaw_half.up`) lies within `head_reach + 10 mm` of `head_center`,
///   and every shell vertex there that is not a lens vertex within `head_reach`. Every point of
///   the shell's and the optics' surfaces, edges and faces included, lies at least `k_stow_gap -
///   1 mm` from every stow solid of `armLayoutStows(suit)`. Below the jaw's top face the shell is
///   not held to `head_reach`; its chin enters the core `k_chest` or `k_yoke` part grown by
///   `inflation` on every suit, less than 5 mm deeper than the `k_compound_optics` shell.
///   Deterministic.
[[nodiscard]] HelmetMeshes buildHelmetStyleMeshes(
    suit::SuitType suit, render::HelmetStyle style,
    render::MeshQuality quality = render::MeshQuality::k_high);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `helmet_style_mesh.hpp` | `//src/unbound/render:helmet_style_mesh` | 38 |

The header is the head's contract, so it is edited; no signature that another target calls changes (`mercBrowLens` is new, the blade constants have no user outside the test).
Expected size: 3 changed files (`helmet_style_mesh.hpp`, `helmet_slit_visor.cpp`, `helmet_slit_visor.hpp` only if the private declarations change), one issue file deleted, one module, about 60 coder turns including the picture rounds.

### Derived data

- `mesh_stats` output: the MERC head's triangle count rises from 208 (expected under 1,000; not a contract).
- No hold table, layout, baked map, kernel hash, snapshot version or sim value reads the MERC head: `helmetStyleOutsideMm(k_slit_visor)` has no caller outside this target and its test; the arm layout and the hold clearances read `modelling`'s `k_head` and `k_jaw` parts and `head_reach`.
- Tests that name the deleted `k_merc_blade_*` constants or the old stitch bounds (in `helmet_slit_visor_test.cc` after the split) are the tester's to replace.

## Acceptance criteria

1. `helmet_style_mesh.hpp` holds the constants of the table with those starting values or tuned ones, no `k_merc_blade_*` constant, and the Doxygen of the sketch; `grep -rn k_merc_blade src unbound tools` finds nothing.
2. `mercBrowLens(suit)` keeps every "Held on every shipped suit" relation of its Doxygen, on the light, the medium and the heavy.
3. `helmetStyleOutsideMm(suit, k_slit_visor, ·)` is `min(P, L)` as documented; no blade code is left in `helmet_slit_visor.cpp`.
4. For each suit, `buildHelmetStyleMeshes(suit, k_slit_visor)` keeps every clause of the sketch: closed, mirror-symmetric, the lens's triangles after `P`'s faces, every optics vertex between 0 and `k_merc_optics_proud_mm` outside the helmet, the reach and stow clearances.
5. `docs/issues/low-26-11-02-00-merc-blades-unchecked-against-arms.md` and the `// ISSUE 26-11-02-00` comment are deleted; `python3 scripts/check_docs_refs.py --check` passes.
6. The head sheets of `tools/scene_viewer/scenes/fidelity_sheet.sh` for `merc_light`, `merc_medium` and `merc_heavy` (`head_shaded`, `head_clay`, `front_*`, `side_*`) are rebuilt under `generated/sv/` and the art-critic's verdict on them is recorded in the review: the dome reads as round with facets, one edge runs above the slit from ear to ear, the ears read as part of the head, the stitches are longer than in the before pictures (`generated/sv/fidelity-sheet/merc_*/`).
7. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`mercBrowLens(suit)`, each suit:
- Shape: 12 rim points in the documented order; mirror pairs (index `k` and `12 - k` for `k = 1 .. 5`) equal with `right` negated; points 0 and 6 on the centre plane.
- Planar and tilted: every rim point's `up` follows the documented line in `forward` (1e-6); the rear point is the highest, the front point the lowest.
- Convex: every plan corner turns the same way; every rim point and apex behind all 24 planes built from the documented triangles.
- Against the helmet: brow points and ear tips on the surface (`helmetStyleOutsideMm` within 1e-6 of 0); the rear point and both apexes inside; a point 1 mm outward of a brow point along its azimuth outside.
- Reach: every rim point within `head_reach + 10 mm` of `head_center`; the ear tips are the two points farthest from the centre line.

`helmetStyleOutsideMm(suit, k_slit_visor, ·)`, each suit:
- Mirror symmetry at sampled points; negative at `head_center`; positive 1 mm beyond an ear tip along its azimuth.
- Every vertex of `buildHelmetShellMesh(suit)` inside or on it (1e-3).
- Lower bound: at sampled outside points the value does not exceed the distance to the nearest shell vertex of `buildHelmetStyleMeshes` (the existing property, kept).

`buildHelmetStyleMeshes(suit, k_slit_visor)`, each suit:
- Closed, counter-clockwise, mirror-symmetric, tones as documented, the same at `k_high` and `k_ultra`.
- Optics vertices between 0 and `k_merc_optics_proud_mm` outside the helmet; the `up` and `right` bounds of slit and stitches; the stitch count per `mercStitchRights`.
- Clearances: reach (`head_reach` for the dome above the jaw, `head_reach + 10 mm` with the lens), stows over surface samples, and the chin clause ("less than 5 mm deeper than the `k_compound_optics` shell", which had no test).
- A stitch's vertices span more height than the slit's (the relation, not 18).

Smoke: `buildSuitMeshes` for MERC on each suit builds a `k_head` base equal to the helmet's shell (the existing smoke, kept), and `mesh_stats --faction merc` prints a head row for each suit.

Must not be tested: the constants' values; the triangle count; the plane count of `P`; where exactly a facet edge lies; private helpers (`mercFacets`, `MercHelmetSolid`).

## Playtest steps

- **P-REN-86 MERC head.** Run `tools/scene_viewer/scenes/fidelity_sheet.sh` (outside the sandbox) and open the `merc_*` head, front and side shots; then in game, a free-for-all match (everyone is MERC), spectate a light, a medium and a heavy from 2 m and from 15 m.
  - Correct: a faceted but round dome; one sharp line above the slit that runs back into two short ear stumps, visible in profile and from the front; stitches clearly longer than wide; at 15 m the ears still break the silhouette.
  - Wrong: the edge reads as a hat brim or a ring around the whole head; the ears look stuck on or vanish at 15 m; a stitch disappears under the brow.
  - Over-corrected: the dome is so fine it reads as a smooth ball and no longer as MERC plating.

## Sequencing

1. `helmet_style_mesh.hpp`: add the new constants, `MercBrowLens`, `mercBrowLens`, the changed Doxygen; set `k_merc_helmet_azimuths` and `k_merc_stitch_height_mm`; delete the `k_merc_blade_*` constants and the ISSUE comment. `helmet_slit_visor.cpp`: the direction set in `mercFacets`; the lens in place of the blades in `MercHelmetSolid`, `mercHelmetSolid`, the outside function and `slitVisorMeshes`; `mercBrowLens` defined there. One commit: the header and the source cannot build apart. The MERC head tests that name `k_merc_blade_*` do not compile after this step until the tester replaces them; nothing else is affected.
2. Delete the issue file.
3. Picture rounds: rebuild the sheets, tune the brow and ear constants within the relations if the pictures ask for it.

Parallel: can run beside `PLAN-round-suit-parts` and `PLAN-core-mouth-tentacles` (they do not touch `helmet_slit_visor.cpp`; both edit `helmet_style_mesh.hpp` only if they add constants, so the orchestrator merges this one's header edit first or resolves the trivial conflict).

## Out of scope / follow-ups

- If a later plan wants the arm layout to keep held guns off the ears, it measures against `mercBrowLens`; today nothing measures held guns against any head.
- MERC body plates (VF-09).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe `merc-head-1`, row quoted) and the criteria were recomputed from it: tip bound 10 mm against 7.1 / 2.7 / -0.1; stitch 6 + 18 = 24 mm against the lens's lower edge at 29.8 mm or more.
- [x] "Current state" is cited from `helmet_style_mesh.cpp` / `.hpp` at `7b2514c`, the issue file and the probe. Not established: the file's exact content after `PLAN-helmet-style-split` (names are the reference).
- [x] The geometric premise carries a probe with a passed sanity line. Not established: the look (criterion 6 and P-REN-86), and the exact triangle count.
- [x] P-REN-86 is free (`PLAYTEST.md` ends at P-REN-82; 83 to 85 are taken by plans not yet merged); ISSUE 26-11-02-00 exists; no scene script is added; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
