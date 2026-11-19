# PLAN-carved-heel-boots: carve the medium and heavy boots around their heel orbs and flames

Status: ready (starts after `PLAN-heel-thrusters` has merged)
Pair: art-ultra
Backlog source: none (the developer's request in the planning session; see `PLAN-heel-thrusters`)
Concept sources:
- guidance/unbound - armors - public summary.csv rows "general: build into armor, no big backpack jetpack ..." and "style: thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."
- The developer's decision in planning: every direction of a heel orb's field fires, the orb stays embedded, and "prune the boot armor to enable this".

Owner of the plan: planner + developer.

## Goal

After `PLAN-heel-thrusters` the heel orbs sit partly inside the boot, and some of their flames start inside it. This plan cuts each medium and heavy boot so that:
- every heel orb turns in a socket of its own, with a small gap all round;
- every flame column it can fire leaves through a cut, not through the boot.

The boots of every faction stay recognisably the same shoes. Only the heel is cut.

## Scope

- In: a new leaf `render/boot_form` with:
  - the boot solid as a signed function (round section, and MERC's eight-sided section);
  - the carve (orb sockets and firable columns);
  - the "is this boot carved" test;
  - the surface-nets builder of a carved boot.
- In: `render/suit_mesh.cpp` builds the `k_foot` base of every suit and faction through it whenever the carve reaches the boot. That is the medium and the heavy after `PLAN-heel-thrusters`. A boot the carve does not reach keeps today's loft unchanged, which is the light.
- In: the CORE skin ring of a carved boot, laid out by angle on its own profile ring as `ringFootSkin` does for the loft.
- In: the `buildSuitMeshes` `k_foot` doc clauses for a carved boot.
- Out: boot armour, that is the DEEP and MERC shell plates and the CORE heavy dome. These sit at foot-profile along 0.35 and more, while the carve reaches at most 0.26 (probe `heel-orbs-2`), so they keep their geometry. The existing test `NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity` guards them.
- Out: the shins, ankle joints, orbs, flames and firing rule.

## Current state

- Boot base: `src/unbound/render/suit_mesh.cpp` `partMesh`, `case BodyPartKind::k_foot` (around line 1507), in the foot bone's frame (local `(x, y, z) = (right, up, forward)` minus the joint, mm).
  - The box half sizes are the core `foot_half` grown by `context.foot_growth` (`bootGrowth`: medium 20 mm, heavy 30 mm; centre = the core foot part's `a`).
  - Base by style:

    | Faction | Style | Base |
    |---|---|---|
    | CORE | `skin_boot` | `footSkinMesh(..., k_undersuit, false)`, a smooth uncapped loft |
    | DEEP | `round_boot` | `footSkinMesh(..., k_primary, true)`, a capped smooth loft with flat heel and toe discs |
    | MERC | otherwise | `footMesh`, `buildFacetedLoft` with `k_boot_segments = 8` points per ring |

  - Rings come from `footRings` over `k_foot_profile` (anonymous in suit_mesh.cpp: `{along, width, depth}` = `{0,.6,.75} {.1,.88,.95} {.35,.95,1} {.65,1,.7} {.88,.85,.5} {1,.5,.3}`).
    - Ring centre `(C.x, sole + H.y depth, rear + 2 H.z along)`, semi-axes `H.x width` and `H.y depth`.
    - Ring point `j` sits at `t = 2πj/S`: `+x` at `t = 0`, turning toward `+y` (`render/loft_mesh.hpp`).
  - On CORE (`grown`) the base is then retoned `mailTone(k_undersuit, k_pos_z)`, `bakeSkinRing(base, k_pos_z)` and `ringFootSkin(base)` (around line 2836). `ringFootSkin` assumes the loft's vertex layout.
- Surface nets: `buildSurfaceNets` (`render/surface_nets.hpp`). The thruster housing mesh (`render/mount_mesh.hpp` `buildThrusterHousingMesh`, cell `k_housing_cell_mm` = 4) already meshes a solid minus `exhaustCarveMm(suitExhaustRays(suit), ·)`, with the grid start chosen among 27 third-cell shifts (first with no folded triangle, else fewest).
- `exhaustCarveMm(rays, p)` (`animation/thruster_housing.hpp`) is positive inside a column. `suitExhaustRays(suit)` holds every firable column (radius = outlet + margin + `k_pack_carve_extra_mm`). `k_pack_orb_gap_mm` = 3 (`modelling/suit/thruster_mount.hpp`).
- `k_suit_mesh_vertex_max` = 32000 and `k_suit_mesh_envelope_tolerance_mm` = 0.5 (`suit_mesh.hpp`).
- Heel orbs after `PLAN-heel-thrusters` (right twins):

  | Suit | Orb | Centre (mm) |
  |---|---|---|
  | medium | outer | (151, -55, 50) |
  | heavy | outer | (188, -80, 60) |
  | heavy | inner | (52, -80, 60) |

  - Medium: 30 % of the orb's surface lies inside the mesh boot, and the carve reaches foot-profile along 0.26.
  - Heavy: 19 % inside, and the carve reaches along 0.18.
  - Source: probe `heel-orbs-2`, `generated/probe/heel-orbs-2/`, BASE 4d774ed, sanity lines passed. The probe interpolated the same rings and used the same 26 mm columns and 43 mm sockets.

## Design

- New target `//src/unbound/render:boot_form` (`boot_form.hpp`, `boot_form.cpp`), a leaf.
  - Deps: `//src/unbound/animation:thruster_housing` (ExhaustRay, `exhaustCarveMm`), `//unbound/modelling:suit` (`ThrusterGeometry`, `k_pack_orb_gap_mm`), `:surface_nets`, `:mesh_quality`, `:entity_vertex`, `//unbound/modelling:frame_offset`.
  - Render to animation and modelling edges already exist (`mount_mesh`), so no new module edge.
- `k_foot_profile` moves into `boot_form.hpp` as `k_boot_profile`, and `suit_mesh.cpp` uses it. Its values do not change.
- Carve, for a body-frame point `q`: `carve(q) = max(exhaustCarveMm(rays, q), max over pods (R_i + k_pack_orb_gap_mm - |q - c_i|))`.
  - Every orb is a socket, but only orbs whose sphere reaches the boot change anything.
  - The carved solid is `max(solid(p), -carve(q))`, with `q` the local point moved to the body frame (`q = (p.x + joint.right, p.z + joint.forward, p.y + joint.up)`).
- Carved or not: a boot is carved iff some corner of its grid (below, unshifted) has `solid < 0` and `carve > 0`.
  - Not carved: the base stays exactly today's loft, byte for byte.
  - Carved: the base is the surface-nets mesh of the carved solid:
    - the grid is the box `[C.x ± H.x] × [sole, sole + 2 H.y] × [rear, rear + 2 H.z]` grown by two cells on every side, rounded up to whole cells;
    - the cell is `k_boot_cell_mm * meshCellScale(quality)`, with `k_boot_cell_mm` = 4.0 (engineering: the housing's cell; the heavy at ultra is estimated from the boot's surface area at about 21k vertices, under the 32000 cap, not measured; if it goes over, the coder raises the cell at `k_ultra` only, to the smallest value that fits, and states it in the commit);
    - the grid start is moved by the housing's 27 third-cell shifts (unshifted first; first with no folded triangle, else fewest);
    - every vertex has the style's tone (CORE `k_undersuit`, DEEP and MERC `k_primary`);
    - MERC uses `BootSection::k_octagon`, the others `k_round`.
  - So MERC's carved boot keeps its eight flat facets. Its edges soften by up to about one cell. The developer accepted this by choosing the carve over trimmed fields.
- CORE's carved boot: `bootSkinRing(box, mesh)` replaces `ringFootSkin`.
  - For each vertex: `along` comes from its `z`, and `(A, B, y_c)` are the interpolated ring's semi-axes and centre height.
  - `phi = atan2((y - y_c) / B, (x - C.x) / A)` wrapped to `[0, 2π)`, the loft's `t`, and `skin_ring = (cos phi, sin phi)`.
  - `skin_girth_mm` = the largest Ramanujan ellipse perimeter of the six profile rings, on every vertex.
  - `bakeSkinRing` still runs first; the CORE path keeps its order with this one swap.
- Plumbing: `buildSuitMeshes` computes `suitExhaustRays(suit)` and `suitThrusters(suit)` once and hands them to `partMesh` through `PartContext`.
- Left boots stay the mirrored right twin (existing clause). The carve is mirror-symmetric because the rays and pods are.

### Public API sketch

```cpp
// src/unbound/render/boot_form.hpp
namespace unbound::render3d {

/// \brief One profile ring of the boot: `along` the share from the heel face (0) to the toe face
///   (1), `width` a share of the box's half width, `depth` the ring's full height as a share of
///   the box's full height.
struct BootProfileRing { double along; double width; double depth; };

/// \brief The boot's six profile rings, `along` strictly rising from 0 to 1.
inline constexpr std::array<BootProfileRing, 6> k_boot_profile{{
    {0.0, 0.6, 0.75}, {0.1, 0.88, 0.95}, {0.35, 0.95, 1.0},
    {0.65, 1.0, 0.7}, {0.88, 0.85, 0.5}, {1.0, 0.5, 0.3}}};

/// \brief A boot box in its bone's mesh frame (mm, `(x, y, z) = (right, up, forward)`): centre and
///   half sizes; sole `center[1] - half[1]`, heel face `center[2] - half[2]`.
struct BootBox { std::array<double, 3> center; std::array<double, 3> half; };

/// \brief The boot's cross-section: the ring ellipse, or the convex octagon through its points at
///   `t = 2 pi j / 8` (`(A cos t, B sin t)` about the ring centre), MERC's faceted boot.
enum class BootSection : std::uint8_t { k_round, k_octagon };

/// \brief The ring of `box` at share `along`: semi-axes `A = half[0] width(along)`, `B = half[1]
///   depth(along)`, centre `(center[0], sole + B, heel + 2 half[2] along)`, `width`/`depth` linear
///   between neighbouring `k_boot_profile` rings, `along` clamped to [0, 1].
struct BootRing { double half_width; double half_height; std::array<double, 3> center; };
[[nodiscard]] BootRing bootRingAt(BootBox const& box, double along);

/// \brief Signed value (mm; negative inside; a bound, not an exact distance) of the boot solid
///   at `p`: `max(section, heel_face, toe_face)` with `heel_face = heel - p[2]`, `toe_face =
///   p[2] - (heel + 2 half[2])`, and `section` the section's value in the plane of the ring at
///   `p`'s `along`: `k_round`: `(sqrt((dx/A)^2 + (dy/B)^2) - 1) min(A, B)`; `k_octagon`: the
///   largest signed distance to the octagon's eight edge lines (outward normals). So every ring
///   point at `t = 2 pi j / 8` of the ring at any `along` in [0, 1] has value 0 within 1e-9 for
///   both sections, the ring centre is inside, every point with `|dx| > A` at its `along` is
///   outside, and the value is even in `p[0] - center[0]`. Pure.
/// \pre every `half` component > 0.
[[nodiscard]] double bootSolidOutsideMm(BootBox const& box, BootSection section,
                                        std::array<double, 3> const& p);

/// \brief How far body-frame `q` (mm) lies inside the carve: `max(exhaustCarveMm(rays, q),
///   max_i (R_i + k_pack_orb_gap_mm - |q - c_i|))` over `pods` (centre `c_i`, radius `R_i`, mm).
///   Positive inside a column or a socket; `-infinity` with no rays and no pods. Pure.
/// \pre every ray's `direction` unit.
[[nodiscard]] double bootCarveMm(std::span<ExhaustRay const> rays,
                                 std::span<ThrusterGeometry const> pods, Vec3<double> const& q);

/// \brief The surface-nets grid of `box` at `quality`, unshifted: cell `k_boot_cell_mm *
///   meshCellScale(quality)`, the box grown by two cells on every side, rounded up to whole cells.
[[nodiscard]] SurfaceNetsGrid bootGrid(BootBox const& box, MeshQuality quality);

/// \brief Whether the carve reaches the boot: some corner `p` of `bootGrid(box, quality)` has
///   `bootSolidOutsideMm(box, section, p) < 0` and `bootCarveMm(rays, pods, body(p)) > 0`, with
///   `body(p) = (p[0] + joint.right, p[2] + joint.forward, p[1] + joint.up)`. False with no rays
///   and no pods. Pure, deterministic.
[[nodiscard]] bool bootCarved(BootBox const& box, BootSection section, FrameOffsetMm joint,
                              std::span<ExhaustRay const> rays,
                              std::span<ThrusterGeometry const> pods, MeshQuality quality);

/// \brief The carved boot: surface nets of `max(bootSolidOutsideMm(box, section, p),
///   -bootCarveMm(rays, pods, body(p)))` over `bootGrid(box, quality)`, the grid start moved by
///   one of 27 shifts (thirds of a cell along x, y, z, x fastest, the unshifted grid first): the
///   first whose mesh has no folded triangle, else the one with the fewest. Rays whose segment
///   misses the grid's box grown by their `radius_mm` are skipped. Every vertex `tone`. Closed,
///   non-empty (when the carved solid is non-empty), counter-clockwise from outside, unit
///   normals; every vertex `v` has `|value(v)| <= cell` (within one cell of the carved surface),
///   so `bootCarveMm(body(v)) <= cell` and `bootSolidOutsideMm(v) <= cell`. Deterministic.
/// \pre every `half` component > 0; every ray's `direction` unit; `bootCarved(...)` true (else
///   the caller keeps its loft; the result is still well formed).
[[nodiscard]] EntityMeshData buildCarvedBootMesh(BootBox const& box, BootSection section,
                                                 FrameOffsetMm joint,
                                                 std::span<ExhaustRay const> rays,
                                                 std::span<ThrusterGeometry const> pods,
                                                 MeshQuality quality, MeshTone tone);

/// \brief The CORE boot skin on a carved boot: for every vertex, with `R = bootRingAt(box,
///   (z - heel) / (2 half[2]))`: `skin_ring = (cos phi, sin phi)`, `phi = atan2((y - R.center[1])
///   / R.half_height, (x - R.center[0]) / R.half_width)` (the loft's ring angle `t`); every
///   `skin_girth_mm` the largest ellipse perimeter (Ramanujan) of the six profile rings.
///   Positions, normals and tones unchanged. Pure in the other fields.
void bootSkinRing(BootBox const& box, EntityMeshData& mesh);

/// \brief The surface-nets cell (mm) of a carved boot at `k_high` (engineering: as the housing's).
inline constexpr double k_boot_cell_mm = 4.0;

}  // namespace unbound::render3d
```

`buildSuitMeshes` doc, the `k_foot` clause gains:

> When `bootCarved(box, section, joint, suitExhaustRays(suit), suitThrusters(suit), quality)`, the base is `buildCarvedBootMesh` of the same box, the style's section and tone instead of the loft. On CORE `bootSkinRing` is used instead of `ringFootSkin`. The ring-point, cap-centre and drawn-foot clauses then hold within one boot cell, not exactly. Every base vertex then lies at most one cell inside the carve. Otherwise the loft is unchanged.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:boot_form` | new | leaf |
| `//src/unbound/render:suit_mesh` | 38 | implementation, doc and BUILD dep only, no API change |

- Expected size: 2 new files, 3 changed (`suit_mesh.cpp`, `suit_mesh.hpp` doc, `render/BUILD.bazel`), plus the doc line in STATUS by the orchestrator. One module.
- Rough cost: 40–70 coder turns, including the art rounds.

### Derived data

- None baked. Suit meshes are built at start-up per suit, style and quality.
- Start-up cost rises by the carved boots' surface nets: two suits × three factions × the shift search. The coder reports the measured `buildSuitMeshes` time for the heavy before and after in the commit message.
- The CORE boot skin girth changes from the loft's polygon perimeter to the ellipse perimeter. That is a look change within a few percent; the art critic judges it.

## Acceptance criteria

1. On the light, every faction's `k_foot` base is byte-identical to today's (`bootCarved` false).
2. On the medium and heavy, after `PLAN-heel-thrusters`, `bootCarved` is true for both boots on every faction.
3. Every carved base, at `k_high` and `k_ultra`, on every faction:
   - is closed, with unit normals and at most `k_suit_mesh_vertex_max` vertices;
   - every vertex has `bootCarveMm <= cell` and `bootSolidOutsideMm <= cell` (cell at that quality);
   - the left boot mirrors the right.
4. `NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity` and every other `suit_mesh_test` pass unchanged, apart from the boot clauses the doc relaxes for carved boots.
5. `tools/run_tests.sh` and the merge-gate scripts are clean.
6. The art critic's verdict on the feet shots (playtest step) is recorded in the review.

## Test contract

- `bootRingAt`:
  - `along` at each profile ring reproduces that ring's semi-axes and centre;
  - halfway between two rings gives the mean;
  - `along` < 0 and > 1 clamp.
- `bootSolidOutsideMm`, for both sections:
  - ring points at `t = 2πj/8` have value 0 within 1e-9 at along 0, 0.35 and 1;
  - the ring centre at along 0.5 is negative;
  - a point 1 mm behind the heel face or past the toe face is positive;
  - the value is even in `x` about the centre;
  - for `k_octagon`, the ellipse point at `t = π/8` is positive (outside the octagon's chord), and the midpoint of two neighbouring octagon points is 0 within 1e-9.
- `bootCarveMm`:
  - with no rays or pods it is `-inf`;
  - one pod: positive at its centre, 0 within 1e-9 at distance `R + k_pack_orb_gap_mm`, negative 1 mm beyond;
  - with one ray it equals `exhaustCarveMm` where no pod is near.
- `bootCarved`:
  - false with empty inputs and with a pod 1 m from the box;
  - true with a pod centred on the box's heel-bottom-outer edge.
- `buildCarvedBootMesh`, on a synthetic box (half 70 × 55 × 160) with one pod of radius 40 on the heel's rear-bottom-outer edge and one ray from it straight down:
  - closed and non-empty;
  - every vertex within one cell of the carved value;
  - no vertex closer to the pod centre than `R + gap - cell`;
  - equal output on two calls;
  - vertex count at most the cap at both qualities.
- `bootSkinRing`:
  - every vertex's `skin_ring` is unit;
  - a vertex on a ring's `+x` point has `phi` 0 within 1e-6;
  - every girth is equal and positive.
- `buildSuitMeshes`: acceptance 1–3 on the shipped suits, all three factions and both qualities.
- Smoke: `buildSuitMeshes(k_heavy, style, k_ultra)` for each faction style. The right `k_foot` base is carved, within the cap, and its vertices clear every heel orb's socket to within one cell.
- Do not test: `k_boot_cell_mm`'s value, vertex counts beyond the cap, which shift the search picks, or the probe's embedding shares.

## Playtest steps

- `P-REN-119` carved heels, all factions:
  - Run `tools/scene_viewer/scenes/armor_feet_a_views.sh <out> --ego-team <n>` for teams 0 (MERC), 1 (CORE) and 2 (DEEP), once with `--mesh-quality high` and once with `--mesh-quality ultra`.
  - Then `./play --host` as medium and heavy: jet in all directions and walk, looking at the heels from the chase camera.
  - Correct: each heel orb sits in a round socket in the heel corner, with a thin even gap. Flames leave through clean grooves under and beside the heel, never through boot material. The rest of the boot is unchanged: MERC keeps its eight facets and CORE its lattice skin running round the boot.
  - Wrong: a flame emerging through the boot surface; a jagged or stepped cut; a hole through to the inside of the boot; the MERC boot reading as a rounded blob; the CORE skin twisting at the heel.
  - Over-corrected: the heel cut away so far that the boot looks like a sandal, or the socket gap wider than a finger.

## Sequencing

1. Add `boot_form.{hpp,cpp}` and its BUILD target, with `k_boot_profile`, `bootRingAt`, the solid, the carve, the grid, `bootCarved`, the builder and `bootSkinRing`. Make `suit_mesh.cpp` use `k_boot_profile` instead of its private `k_foot_profile` (same values). The tree stays green and the boots are unchanged.
2. Plumb the rays and pods into `PartContext`. In `partMesh` `k_foot`, choose the carved builder when `bootCarved`, and use `bootSkinRing` on CORE carved boots. Update the `buildSuitMeshes` doc clause. Run `tools/run_tests.sh`.
3. Shoot `armor_feet_a_views.sh` for the three factions at both qualities into `generated/sv/carved-heel-boots/{before,after}/` for the art critic.

This plan cannot run in parallel with another plan that edits `render/suit_mesh.cpp`'s foot or skin code.

## Out of scope / follow-ups

- If the art critic finds the MERC edges too soft at `k_high`, a follow-up can give the octagon section its own smaller cell, within the vertex cap.
- Carving the shin or ankle for heel flames is not needed: probe `heel-orbs-2` placed the orbs so that no flame meets either.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (profile values copied from code; cell from the housing; carve reach and embedding from probe `heel-orbs-2`).
- [x] Current-state claims cited from suit_mesh.cpp, loft_mesh.hpp, surface_nets.hpp, thruster_housing.hpp, mount_mesh.hpp read for this plan.
- [x] Probe `heel-orbs-2` (BASE 4d774ed, sanity passed) for the carve's reach; derived data listed.
- [x] P-REN-119 is free; no "with tests" in coder steps.
- [x] No new module edge; `boot_form` is a leaf.
- [x] Blast radius filled; one module.
- [x] Simulation untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
