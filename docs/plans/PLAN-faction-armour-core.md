# PLAN-faction-armour-core: CORE's grown muscle layers

Status: ready
Pair: normal
Backlog source: developer brief in the planning session of the faction series, quoted in `PLAN-faction-style-axis.md` ("Developer brief"); the part this plan implements:

> Armor plates:
> • CORE: no plates but muscle shapes with rough skin texture; only heavy has translucent plates (dome shaped)

Decision taken with the developer (recorded in `PLAN-faction-style-axis.md`): "CORE heavy: translucent dome plates at today's heavy shell sites (chest, shoulders, shins, boots, chin); CORE muscle layers on every class, thicker and fuller from light to heavy."
This plan delivers the muscles; the heavy's translucent domes are `PLAN-faction-armour-core-domes`, split off for size.
Concept sources: `docs/background/core.md` "Suit style": "**Grown, not built.**"; "**Surfaces.** Slick, almost wet and glistening. Hardly a sharp edge. Organic layered forms; armour merges seamlessly into the suit."; "**Armour.** Muscle-like grown layers on the undersuit, thicker for heavier classes."; `docs/art/core/core_medium_suit_draft.png` (the reference for surface: a muscled, glistening skin). `docs/background/suit.md` "Classes" (silhouette per class; "A heavier class adds armour to the lighter one"). No `guidance/` row covers suit art.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Prerequisites

This plan is series item 6a; `PLAN-faction-armour-core-domes` is 6b.
Landed before this plan starts: `PLAN-faction-style-axis`, `PLAN-faction-skins`, `PLAN-faction-skins-merc-core` (CORE's `SkinStyle::k_rough_skin`, its coverage rule `skinOnSuit`, the full-colour CORE undersuit), `PLAN-faction-helmet-core`, `PLAN-faction-helmet-merc`, `PLAN-faction-armour-merc`. This plan edits `render/suit_mesh.cpp` after all of them and cannot run in parallel with any of them. `PLAN-faction-armour-core-domes` follows it.

## Goal

CORE suits stop wearing plates: their undersuit grows muscle forms (pectorals, abdominals, trapezius, deltoids, biceps and triceps, forearm, quadriceps, hamstrings, calves, glutes) that merge seamlessly into the skin and carry CORE's rough, glistening skin, fuller from light to heavy, so a CORE reads as grown and organic and its class still reads by bulk.

## Scope

- In:
  - `ArmourStyle::k_grown_muscle`, and CORE's row `factionStyle(k_core).mesh.armour = k_grown_muscle`.
  - A new render leaf with the muscle table, the class fullness, the CORE skin's signed distance (`coreSkinOutsideMm`) and its part mesh (`buildCoreSkinPartMesh`).
  - `buildSuitMeshes(suit, style)` with `style.armour == k_grown_muscle`: every `hasAnatomy` part's base is the muscled skin; every part's armour layer is empty.
- Out (non-goals and follow-ups):
  - The heavy's translucent domes (`PLAN-faction-armour-core-domes`); until it lands, the CORE heavy has no shells and reads heavy by bulk alone.
  - The skin pattern itself and its colour (`PLAN-faction-skins-merc-core`: CORE base vertices on `scaleMailCovers` parts take the rough skin by its tone rule, which this plan's base keeps).
  - CORE's bioluminescent stripes on the body (`core.md`: "On arms and armour, in multiples of three"): a later CORE plan.
  - The boot (today's faceted `k_primary` boot stays: a follow-up for an organic CORE foot), the pack shell, the joint balls, hands, helmet.
  - The `body` and `capsule` models.

## Current state

- `render/suit_mesh.cpp` `buildSuitMeshes`: for a `hasAnatomy` part, `meshes[i].base = buildUndersuitPartMesh(suit, i)`, then the skin tone loop (`skinOnSuit(style.skin, layout.scale_mail) && scaleMailCovers(kind)` → every base vertex `mailTone(k_undersuit, mailAxis(part, joint))`, after `PLAN-faction-skins-merc-core`); armour from `partMesh` (DEEP) or `mercPartArmour` (MERC, after `PLAN-faction-armour-merc`).
- `render/anatomy_mesh.hpp`: `buildUndersuitPartMesh(suit, i)` = surface nets of `undersuitOutsideMm(suit, i, ·)` (modelling/suit/anatomy.hpp) over the drawn part's bounds grown by two cells, cell `undersuitCellMm(suit, i)`; `k_undersuit_suit_triangle_max = 60000`.
- `unbound/modelling/suit/anatomy.hpp`: `hasAnatomy` (neck, yoke, chest, abdomen, pelvis, upper arm, forearm, thigh, shin), `anatomyHost(suit, i)`, `undersuitOutsideMm(suit, i, right, forward, up)` (body frame, negative inside, lies inside the drawn part).
- `render/surface_nets.hpp`: `buildSurfaceNets(sdf, grid, tone)`.
- `buildSuitMeshes`' `\detail`: the anatomy-base clause ("every vertex lies within `undersuitCellMm(suit, i)` of the drawn part"), the torso clearance clause (armour vertices outside firable columns, stow solids, orb cavities), the mirror rule, the vertex budget `k_suit_mesh_vertex_max = 32000` per part.
- Issues touching the area, not closed: ISSUE 26-10-06-01 (anatomy proportions and readability), 26-09-28-06 (undersuit colour role).

## Design

### Where the code goes

- New leaf `src/unbound/render/core_muscle.hpp/.cpp`, target `//src/unbound/render:core_muscle`, namespace `unbound::render3d`, deps `:anatomy_mesh` (`undersuitCellMm`), `:surface_nets`, `:entity_vertex`, `//unbound/modelling:anatomy`, `//unbound/modelling:suit`, `//unbound/common:suit`. Holds `CoreMuscle`, `k_core_muscles`, `k_core_muscle_fullness`, `k_core_muscle_blend_mm`, `k_core_skin_suit_triangle_max`, `coreMuscleApex`, `coreSkinOutsideMm`, `coreMuscleReachMm`, `buildCoreSkinPartMesh`.
- `render/suit_mesh.cpp`: with `style.armour == k_grown_muscle`, a `hasAnatomy` part's base is `buildCoreSkinPartMesh(suit, i)` instead of `buildUndersuitPartMesh(suit, i)` (the skin tone loop and the shin's housings follow as today), and every part's armour is empty (no `partMesh` armour, no chin shell, no boot shell). Every non-anatomy base (joints, helmet, boot, pack, jaw, hand, ankle) as today.
- New edges in `scripts/dependency_rules.txt`: `render:core_muscle -> render:anatomy_mesh`, `render:core_muscle -> render:surface_nets`, `render:core_muscle -> render:entity_vertex`, `render:core_muscle -> modelling`, `render:suit_mesh -> render:core_muscle`.
- Why in the base and not an armour layer: `core.md` asks for armour that "merges seamlessly into the suit"; one surface-nets solid of skin and muscle has no seam, an overlaid muscle mesh would intersect the skin with a visible crease and z-fighting. Consequence: the muscles draw also with `mesh_armor` off (only the skin pattern goes then, by `PLAN-faction-skins`' rule).

### The muscle model

Every muscle is an ellipsoid fused onto the host part's undersuit by a smooth minimum. All shapes are relative to the part's anatomy host (`anatomyHost(suit, i)`), so they scale with every suit's proportions; the class adds fullness.

- Fullness `F` per suit, `k_core_muscle_fullness = {0.5, 0.75, 1.0}` (light, medium, heavy; engineering: the light lean, the heavy full, strictly increasing as `core.md` asks).
- Limb muscle (host a capsule or cone: `a`, `b`, `u = unit(b - a)`, `L`, `r(s)` the radius at along-share `s`): `dir` the muscle's unit direction (given in model axes `(x, y, z) = (right, up, forward)` of the bone frame, then made orthogonal to `u`), apex `P = a + s L u + (1 + F bulge) r(s) dir`, centre `C = P - depth r(s) dir`, radii `along L` along `u`, `depth r(s)` along `dir`, `width r(s)` along `cross(u, dir)`.
- Torso muscle (host a rounded, tapered box: centre `c`, half sizes `hx(y)`, `hy`, `hz`): `dir` one of `+z` (front), `-z` (back), `+y` (top); `h_d` the half size along `dir`; the face point `Q = c + (x hx(y_c), y hy, z hz)` with the two face coordinates from `pos` (`(x, y)` for `±z`, `(x, z)` for `+y`) and the `dir` coordinate `±1`; apex `P = Q + F bulge h_d dir`; centre `C = P - depth h_d dir`; radii `depth h_d` along `dir` and `rx`, `ry` times the face's two half sizes along the face's two axes (x before y before z).
- Ellipsoid distance (a lower bound, as `surfaceHit` and surface nets need): `m(p) = (|D⁻¹ R (p - C)| - 1) min(radii)` (`R` the rotation into the ellipsoid's axes, `D` the radii).
- Skin: `S(p) = smin(U(p), min_k m_k(p), k_core_muscle_blend_mm)` with `U = undersuitOutsideMm(suit, i, ·)` and `smin(f, g, k) = min(f, g) - max(k - |f - g|, 0)² / (4 k)` (anatomy.hpp's smooth minimum). `k_core_muscle_blend_mm = 12` (engineering: a muscle flows into the skin without a crease at every suit's limb radius). Every point inside the plain undersuit is inside the skin (`smin <= min`).
- Mirror: muscles are given for the right side and the centre; a centre part's muscle with `x != 0` (or a `pos.x != 0`) has a mirrored twin at `-x`, listed explicitly in the table; left parts are the right twins' mirror (the existing rule).

The table `k_core_muscles` (shares; engineering, tuned by the art critic within the relations the tests pin):

| Part | Muscle | Anchor | `pos` / `s` | `dir` | `bulge` | `depth` | radii |
|---|---|---|---|---|---|---|---|
| chest | pectoral ×2 | box | `(±0.45, 0.25)` | `+z` | 0.15 | 0.35 | `rx 0.42, ry 0.32` |
| abdomen | rectus ×6 | box | `x ±0.22`, `y` 0.55 / 0.05 / -0.45 | `+z` | 0.10 | 0.25 | `rx 0.2, ry 0.22` |
| abdomen | oblique ×2 | box | `(±0.75, 0.0)` | `+z` | 0.08 | 0.3 | `rx 0.22, ry 0.6` |
| yoke | trapezius ×2 | box | `(±0.5, -0.2)` (x, z) | `+y` | 0.25 | 0.5 | `rx 0.45, rz 0.5` |
| pelvis | gluteus ×2 | box | `(±0.45, -0.1)` | `-z` | 0.15 | 0.35 | `rx 0.4, ry 0.45` |
| upper arm | deltoid | limb | `s 0.12` | `+x` | 0.30 | 0.55 | `along 0.22, width 1.0` |
| upper arm | biceps | limb | `s 0.5` | `+z` | 0.25 | 0.45 | `along 0.3, width 0.7` |
| upper arm | triceps | limb | `s 0.45` | `-z` | 0.25 | 0.45 | `along 0.32, width 0.75` |
| forearm | extensor | limb | `s 0.25` | `+x` | 0.20 | 0.45 | `along 0.25, width 0.8` |
| thigh | quadriceps | limb | `s 0.45` | `+z` | 0.18 | 0.4 | `along 0.35, width 0.6` |
| thigh | vastus lateralis | limb | `s 0.5` | `(0.6, 0, 1)` | 0.18 | 0.45 | `along 0.3, width 0.7` |
| thigh | vastus medialis | limb | `s 0.78` | `(-0.6, 0, 1)` | 0.15 | 0.45 | `along 0.18, width 0.6` |
| thigh | hamstring | limb | `s 0.5` | `-z` | 0.15 | 0.45 | `along 0.35, width 0.8` |
| shin | calf | limb | `s 0.3` | `-z` | 0.25 | 0.5 | `along 0.25, width 0.85` |

(`k_neck` has no muscle; its base is the plain undersuit through the same function with no muscles, so `buildCoreSkinPartMesh` equals the undersuit within one cell there.)

### Mesh

`buildCoreSkinPartMesh(suit, i)`: surface nets of `S` (moved into the bone's rest frame as `buildUndersuitPartMesh` does) over the drawn part's bounds grown by `coreMuscleReachMm(suit, kind) + 2` cells on every side (whole cells, centred), cell `undersuitCellMm(suit, i)`, tone `k_undersuit`. Budget: the bases of every `hasAnatomy` part of one CORE suit together at most `k_core_skin_suit_triangle_max = 72000` triangles (engineering: today's 60000 plus a fifth for the added surface; if a shipped suit exceeds it, the coder lowers no muscle but reports the count to the orchestrator as a blocker).

### Contracts kept per style

`buildSuitMeshes`' `\detail` gains a `k_grown_muscle` block; every clause not about armour or anatomy bases holds unchanged:

- Armour empty for every part.
- Anatomy base: every vertex within `coreMuscleReachMm(suit, kind) + undersuitCellMm(suit, i)` outside the drawn part `suitBody(suit)[i]` (the plain clause with the muscles' reach added); tones as the skin rule makes them.
- Clearance at rest, the torso and arm clauses' functions applied to the base: every `k_chest`, `k_abdomen`, `k_pelvis`, `k_yoke`, `k_thigh` base vertex with `U > undersuitCellMm(suit, i)` (a muscle's vertex, not plain skin) lies outside every firable column, at least `k_stow_gap - 1 mm` from every stow solid and outside every orb cavity; every such `k_upper_arm`, `k_forearm`, `k_shin` vertex the stow and orb clauses (columns measured, not promised, as today's arm clause). Where a shipped suit violates one, the coder lowers that muscle's `bulge` (for every suit, so the class order holds) in steps of 0.02 until it holds, and the table in the header carries the shipped value. Nothing else changes to make a clause hold.
- Mirror, determinism, unit normals, winding, `k_suit_mesh_vertex_max` per part: unchanged.

### Startup

One more body-mesh set per suit at start-up (CORE's style differs from DEEP's and MERC's): nine more anatomy surface-nets builds of today's size. The coder measures the start-up build time of `buildSuitMeshUpload` before and after (one line in the merge summary); no budget is set by this plan.

### Public API sketch

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief The armour layer a suit mesh draws. ... `k_grown_muscle`: no plates; the undersuit
///   of every anatomy part is grown into muscle forms (`buildCoreSkinPartMesh`,
///   render/core_muscle.hpp).
enum class ArmourStyle : std::uint8_t { k_scale_plates, k_faceted_plates, k_grown_muscle };
// factionStyle(k_core).mesh.armour == k_grown_muscle; the DEEP and MERC rows unchanged.
```

```cpp
// src/unbound/render/core_muscle.hpp
namespace unbound::render3d {

/// \brief How a muscle is anchored on its host: on a limb (capsule or cone) or on a torso box.
enum class MuscleAnchor : std::uint8_t { k_limb, k_box };

/// \brief One muscle of the CORE skin (see the plan's muscle model): its part kind, anchor,
///   position (`along` for a limb; two face coordinates for a box), unit direction `dir` in model
///   axes `(x, y, z) = (right, up, forward)`, apex height `bulge` and centre depth `depth` as
///   shares of the host's radius (limb) or half size along `dir` (box), and its two other radii
///   as shares.
struct CoreMuscle {
    BodyPartKind kind;
    MuscleAnchor anchor;
    std::array<float, 2> position;  ///< limb: {along share, 0}; box: the face coordinates
    std::array<float, 3> dir;
    float bulge;
    float depth;
    std::array<float, 2> radii;     ///< limb: {along share of L, width share of r}; box: face shares
};

/// \brief Every CORE muscle, right side and centre (centre pairs listed twice, mirrored): the 23
///   rows of the plan's table, in its order; `dir` as listed (normalised in the table, so
///   `(0.6, 0, 1)` is stored as its unit vector).
/// \detail Static_asserted: every `kind` is `hasAnatomy` and not `k_neck`; every `dir` unit
///   (1e-3) and, for a box anchor, one of `+z`, `-z`, `+y`; `0 < bulge < depth`; every radius share
///   positive; every box muscle with a non-zero `x` face coordinate has a twin with it negated.
inline constexpr std::array<CoreMuscle, 23> k_core_muscles{/* the plan's table */};

/// \brief Per `SuitType`, the share of each muscle's `bulge` a suit grows: light 0.5, medium
///   0.75, heavy 1.0 (strictly increasing, static_asserted).
inline constexpr std::array<float, 3> k_core_muscle_fullness = {0.5f, 0.75f, 1.0f};

/// \brief The smooth-minimum blend (mm) that fuses a muscle into the skin.
inline constexpr double k_core_muscle_blend_mm = 12.0;

/// \brief The triangle budget of one CORE suit's anatomy bases together.
inline constexpr std::size_t k_core_skin_suit_triangle_max = 72000;

/// \brief Muscle `muscle`'s apex on part `part_index` of `suit` in the body frame (mm, `(right,
///   forward, up)`) and its unit direction there: the plan's apex `P` with fullness
///   `k_core_muscle_fullness[suit]`. Pure.
/// \pre `suit` valid; `suitCoreBody(suit)[part_index].kind == muscle.kind`, on the right side or
///   the centre.
[[nodiscard]] std::pair<std::array<double, 3>, std::array<double, 3>> coreMuscleApex(
    suit::SuitType suit, std::size_t part_index, CoreMuscle const& muscle);

/// \brief How far body-frame point `(right, forward, up)` (mm) lies outside the CORE skin of part
///   `part_index` of `suit`: `smin(undersuitOutsideMm(suit, part_index, ·), min over the part's
///   muscles of the ellipsoid bound m, k_core_muscle_blend_mm)` (a left part uses its right
///   twin's muscles mirrored in `x`). Negative inside; never above the Euclidean distance to its
///   zero set. Every point inside the plain undersuit is inside. Pure.
/// \pre `suit` valid; `hasAnatomy(suitCoreBody(suit)[part_index].kind)`.
[[nodiscard]] double coreSkinOutsideMm(suit::SuitType suit, std::size_t part_index, double right,
                                       double forward, double up);

/// \brief How far (mm) `suit`'s CORE skin of a part of `kind` reaches past the plain undersuit:
///   the largest `F bulge h` over the kind's muscles (`h` the host's radius at the muscle or its
///   half size along `dir`, `F` the suit's fullness) plus `k_core_muscle_blend_mm / 4`; 0 for a
///   kind with no muscle. Pure.
/// \pre `suit` valid.
[[nodiscard]] float coreMuscleReachMm(suit::SuitType suit, BodyPartKind kind);

/// \brief Part `part_index`'s CORE skin in its bone's rest frame: surface nets of
///   `coreSkinOutsideMm(suit, part_index, ·)` over the drawn part's bounds grown by
///   `coreMuscleReachMm` and two cells, cell `undersuitCellMm(suit, part_index)`. Every vertex
///   `k_undersuit`. Closed, non-empty, deterministic; every vertex within one cell of the skin's
///   surface (`|coreSkinOutsideMm| <= undersuitCellMm` at it).
/// \pre as `coreSkinOutsideMm`.
[[nodiscard]] EntityMeshData buildCoreSkinPartMesh(suit::SuitType suit, std::size_t part_index);

}  // namespace unbound::render3d
```

```cpp
// src/unbound/render/suit_mesh.hpp (buildSuitMeshes \detail gains the k_grown_muscle block of
// "Contracts kept per style" above.)
```

### Blast radius

Static count from the BUILD files (`bazel query` could not reach the registry in planning):

| Target | Dependents |
|---|---|
| `//src/unbound/render:core_muscle` (new) | 0 today; after: `suit_mesh` and its 24 |
| `//src/unbound/render:suit_mesh` | 24 |
| `//src/unbound/render:faction_style` | at most 71 (the union of `suit_mesh`'s, `entity_effects`' and `debris`' dependents) |

No header the whole tree includes is touched. Expected size: 3 new files (`core_muscle.hpp/.cpp`, `core_muscle_test.cc`), 6 changed (`render/BUILD.bazel`, `scripts/dependency_rules.txt`, `faction_style.hpp`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`), one module; about 90 coder turns.

## Acceptance criteria

- `factionStyle(k_core).mesh.armour == k_grown_muscle`; the DEEP and MERC rows and their meshes unchanged.
- `buildSuitMeshes(suit, <CORE style>)`: every part's armour empty; every `hasAnatomy` base is `buildCoreSkinPartMesh(suit, i)` (plus the shin's housings as today), carrying the skin tones of `PLAN-faction-skins-merc-core`'s rule.
- Every `k_grown_muscle` clause holds on every suit (budget, envelope, clearance, mirror); any lowered `bulge` is in the shipped table.
- At every muscle's apex the skin bulges out of the plain undersuit, and the bulge grows strictly from light to medium to heavy.
- In `faction_a_lineup.sh` (5 m front, side, back; 50 m front) the CORE row shows smooth muscle forms in the slate-blue rough skin, no plate, no crease or seam where a muscle meets the skin; the light lean, the medium fuller, the heavy bulky; at 50 m the three told apart by bulk; no muscle through the pack, a stowed gun or a thruster orb.
- The merge gate passes.

## Test contract

- `k_core_muscles` / `k_core_muscle_fullness` (`core_muscle_test.cc`): the static_asserted relations hold (the header's `static_assert`s are the test; add a run-time loop only for the twin rule if it is not static_asserted).
- `coreMuscleApex`, `coreSkinOutsideMm`, every suit, every muscle on its right or centre part: the apex lies inside or on the skin (`coreSkinOutsideMm(apex) <= 0`) and the point `apex + (k_core_muscle_blend_mm / 4 + 1) dir` outside; the apex lies outside the plain undersuit (`undersuitOutsideMm(apex) > 0`); the apex's height over the plain undersuit along `dir` grows strictly light < medium < heavy. Every point sampled inside the plain undersuit (the part's centre, points on its axis) is inside the skin. A left part's value at a point equals the right twin's at the mirrored point (1e-9).
- `coreMuscleReachMm`: 0 for kinds without a muscle (`k_neck`, every non-anatomy kind); positive for the others; strictly increasing light to heavy for each kind with a muscle.
- `buildCoreSkinPartMesh`, every suit, every anatomy part: non-empty, closed, every vertex `k_undersuit`, every vertex within one cell of the skin; the triangle sum per suit at most `k_core_skin_suit_triangle_max`; deterministic.
- `buildSuitMeshes(suit, <CORE style>)` (`suit_mesh_test.cc`): armour empty for every part; anatomy bases within the stated reach of the drawn part; the clearance block (reuse today's torso and arm clearance helpers, applied to the base vertices with `U > cell`); mirror rule; the skin tone rule (every base vertex of a `scaleMailCovers` part a mail tone, by `skinOnSuit`).
- Smoke: `faction_a_lineup.sh`.
- Do not test: the table's numbers, the fullness values, the blend radius, triangle counts beyond the budget, the start-up time.

## Playtest steps

- CORE body (`suit_model = mesh`; local play on team 1 or bots on team 1 in all three suits; at 2, 10 and 50 m, front, side, back). Correct: an organic, muscled, glistening slate-blue body with no plates; muscles blend into the skin without seams; the light lean, the medium athletic, the heavy bulky; classes told apart by bulk at 50 m. Wrong: muscles reading as lumps or tumours, creases where they meet the skin, holes or shading spikes in the mesh, the light looking as bulky as the heavy. Over-corrected: a bodybuilder caricature (`suit.md`: "No superhero proportions").
- First person (`self_view` med and high, on team 1): forearm and biceps forms visible, nothing filling the view.

## Sequencing

1. `core_muscle.hpp/.cpp` (table, fullness, blend, `coreMuscleApex`, `coreSkinOutsideMm`, `coreMuscleReachMm`, `buildCoreSkinPartMesh`), BUILD target, `dependency_rules.txt` edges, `core_muscle_test.cc`. Green on its own.
2. `ArmourStyle::k_grown_muscle` (CORE's row unchanged yet); the `buildSuitMeshes` branch (dep `:core_muscle`); the `\detail` block; `suit_mesh_test.cc` tests calling the style directly. Bulge trimming happens here.
3. Flip CORE's row to `k_grown_muscle`; measure start-up; art shots.

Strictly in order; no step runs in parallel with another plan that edits `suit_mesh.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (brief, decision, background docs, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; new render edges listed for `dependency_rules.txt`; no include cycle.
- [x] Blast radius filled in (static count); the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
