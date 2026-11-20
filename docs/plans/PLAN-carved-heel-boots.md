# PLAN-carved-heel-boots: carve the medium and heavy boots around their heel orbs' firing cones

Status: ready
Pair: art-ultra
Backlog source: none (the developer's request in the planning session; follows the merged heel-thrusters change, ad732cd)
Concept sources:
- guidance/unbound - armors - public summary.csv rows "general: build into armor, no big backpack jetpack ..." and "style: thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."
- The developer's decisions in planning:
  - every heel orb stays embedded and the boot is cut ("prune the boot armor");
  - the cut is a cone around the orb's main directions, not every exhaust column: "carve a 50 degree cone from down-, back- and out-wards (and remove the concave parts or the union of the three cones, so a straight transition is also possible) from the 3 main direction ... (could be extended to 60 degree ...)", and then "Fire 55°, carve 60°";
  - "The other [boot] should never be inside these cones, and if so it is an animation issue": a boot is cut only by its own foot's heel orbs;
  - narrowing the firing field to 55° is a separate plan (see "Out of scope / follow-ups").

Owner of the plan: planner + developer.

## Goal

Each heel orb now sits partly inside its boot (merged at ad732cd). This plan cuts each medium and heavy boot so that:
- every heel orb turns in a socket of its own, with a 3 mm gap all round;
- every flame its orb fires within 60° of the orb's main directions leaves through a cut, not through the boot. The main directions are down, back and out for the outer heel orb, and down and back for the inner one.

The boots of every faction stay recognisably the same shoes. Only the heel and the rear of the sole are cut.

## Starting point

A first attempt of this plan stopped after its step 1, on branch `worktree-agent-ad0f954691dd70019` at d082af1:
- f751a65 added the `render/boot_form` leaf with the old column-based carve;
- d082af1 added its dependency rules.

The orchestrator chooses whether the coder resumes that branch or starts from `main`. Either way, the result must be the API below.
- On the branch: replace the carve functions and their parameters, drop the animation dependency, and fix the sign (Design).
- `boot_form.cpp`'s `bootSolidOutsideMm`, `bootRingAt`, `bootGrid`, the 27-shift search and `bootSkinRing` on that branch already match this plan. Probe `heel-cone-1` was built on those files.

## Scope

- In: the leaf `render/boot_form`, holding:
  - the boot solid as a signed function, with a round section and MERC's eight-sided section;
  - the carve: orb sockets and each heel orb's 60° hull cone grown by its exhaust column radius;
  - the "is this boot carved" test;
  - the surface-nets builder of a carved boot;
  - the CORE skin ring of a carved boot.
- In: `render/suit_mesh.cpp` builds the `k_foot` base of every suit and faction through it whenever the carve reaches the boot. On the shipped suits that is the medium and the heavy. A boot the carve does not reach keeps today's loft byte for byte; on the shipped suits that is the light.
- In: the `buildSuitMeshes` `k_foot` doc clauses for a carved boot.
- Out: boot armour. Only the heavy has foot armour or shell vertices (DEEP and MERC plates, the CORE dome). The medium has none (probe `heel-cone-1`). The heavy's armour lies at least 99 mm outside the carve on every faction, so it keeps its geometry.
- Out: the firing field. Until the follow-up narrows it, a heel orb can still fire toward the toe outside the 60° cone (down to 20° from a forbidden direction, `k_thruster_forbidden_cone`). Such a flame passes through the boot's front. That is expected and not a defect of this plan.
- Out: a flame of the other foot's heel orb passing through this boot. The developer's decision: an animation matter.
- Out: shins, ankle joints, orbs, flames, `suitExhaustRays` and the firing rule.

## Current state

- Boot base: `src/unbound/render/suit_mesh.cpp` `partMesh`, `case BodyPartKind::k_foot`, in the foot bone's frame. Local `(x, y, z) = (right, up, forward)` minus the joint, mm.
  - Box half sizes: the core `foot_half` grown by `context.foot_growth` (`bootGrowth`: medium 20 mm, heavy 30 mm). The centre is the core foot part's `a`.
  - Measured boxes (probe `heel-cone-1`):

    | Suit | Centre | Half sizes |
    |---|---|---|
    | medium | (0, -40, 90) | (73, 55, 165) |
    | heavy | (0, -42, 105) | (88, 68, 190) |

  - Base by style:

    | Faction | Style | Base |
    |---|---|---|
    | CORE | `skin_boot` | `footSkinMesh(..., k_undersuit, false)` |
    | DEEP | `round_boot` | `footSkinMesh(..., k_primary, true)`, capped |
    | MERC | otherwise | `footMesh`, `buildFacetedLoft`, 8 points per ring |

  - Rings come from `footRings` over the anonymous `k_foot_profile`: `{along, width, depth}` = `{0,.6,.75} {.1,.88,.95} {.35,.95,1} {.65,1,.7} {.88,.85,.5} {1,.5,.3}`.
  - On CORE (`grown`) the base is then retoned with `mailTone(k_undersuit, k_pos_z)`, followed by `bakeSkinRing(base, k_pos_z)` and `ringFootSkin(base)`. `ringFootSkin` assumes the loft's vertex layout.
- Heel orbs (right twins; `suitThrusters`, roles `k_heel_outer` and `k_heel_inner`, radius `k_thruster_pod_radius` 40 mm):

  | Suit | Orb | Centre (mm) |
  |---|---|---|
  | medium | outer | (151, -55, 50) |
  | heavy | outer | (188, -80, 60) |
  | heavy | inner | (52, -80, 60) |

  - Orbs and boot both ride the foot bone (`thrusterBone`). A carve built at rest in the bone frame therefore holds in every pose.
- Field: `thrusterForbiddenMask` (`unbound/modelling/suit/thruster_field.hpp`) and `thrusterForbidden` (`src/unbound/animation/thruster_exhaust.hpp`, 20° cones round forbidden jets). The flame follows the wanted exhaust continuously (`thrusterFiring` case 2). So today the outer heel orb fires as far forward as about 20° off straight forward. This is why the earlier column carve reached along 0.59 (medium) and 0.99 (heavy), at 16–42 s per build. Source: the coder's measurement, `.handover/probe_variants.txt` on the branch above.
- Exhaust column radius, as `suitExhaustRays` uses it: `k_pod_outlet_radius_share R + k_thruster_exhaust_margin + k_pack_carve_extra_mm` = 0.5 · 40 + 5 + 1 = 26 mm. The constants are in `unbound/modelling/suit/thruster.hpp` and `thruster_mount.hpp`. `k_pack_orb_gap_mm` = 3.
- Surface nets: `buildSurfaceNets` (`render/surface_nets.hpp`). The thruster housing (`render/mount_mesh.hpp`) already uses the same 27 third-cell shift search.
- `k_suit_mesh_vertex_max` = 32000 (`suit_mesh.hpp`).
- The armour clearance clause of `buildSuitMeshes` (armour vertex `exhaustCarveMm(suitExhaustRays(suit), v) <= 0` and outside every orb's gap) covers armour only. No existing clause requires a `k_foot` base vertex to lie outside a column.

## Design

- Leaf target `//src/unbound/render:boot_form` (`boot_form.hpp`, `boot_form.cpp`).
  - Deps: `//unbound/modelling:suit` (`ThrusterGeometry`, the column and gap constants), `//unbound/modelling:frame_offset`, `//unbound/common:units`, `//unbound/common:vec3`, `:surface_nets`, `:mesh_quality`, `:entity_vertex`.
  - No dependency on `animation`: the carve no longer reads `ExhaustRay`.
  - `scripts/dependency_rules.txt` carries:

    ```
    render:boot_form -> modelling
    render:boot_form -> render:entity_vertex
    render:boot_form -> render:mesh_quality
    render:boot_form -> render:surface_nets
    render:suit_mesh -> render:boot_form
    ```

    It carries no `render:boot_form -> animation` rule.
- `k_foot_profile` moves to `boot_form.hpp` as `k_boot_profile`, with the same values, and `suit_mesh.cpp` uses it.
- Heel cone, for a heel orb with centre `c` and radius `R`, and a body-frame point `q`:
  - `σ = +1` if `c.right > 0`, else `-1`;
  - `w = (σ (q.right - c.right), q.forward - c.forward, q.up - c.up)`, which is `q` in the orb's `(out, forward, up)` axes;
  - `P = (k_heel_outer ? max(w.out, 0) : 0, min(w.forward, 0), min(w.up, 0))`. This is the nearest point of the orb's main-direction hull: the octant spanned by out, back and down for the outer orb, and the quarter plane spanned by back and down for the inner orb. Both hulls are convex, which removes the concave parts between the single cones.
  - `h = |P|`, `ρ = |w - P|`, `θ = k_heel_carve_cone_deg` = 60;
  - `heelConeCarveMm = (h > 0 ? h sin θ - ρ cos θ : -ρ) + heelColumnRadiusMm(pod)`.
  - So the region is every point within one column radius of a direction at most 60° from the hull, starting at the orb's centre. It is unbounded; only the boot it is applied to matters.
- `bootCarveMm(pods, q)` = the max over `pods` of:
  - the socket `R + k_pack_orb_gap_mm - |q - c|`;
  - for a heel role, also `heelConeCarveMm`.

  It is `-infinity` with no pods.
- The caller passes only the boot's own heel orbs. `buildSuitMeshes` builds the right boot and mirrors it, so it passes the `k_right` entries of `suitThrusters(suit)` with role `k_heel_outer` or `k_heel_inner`.
- Carved solid: `value(p) = max(bootSolidOutsideMm(box, section, p), bootCarveMm(pods, body(p)))`.
  - `body(p) = (p[0] + joint.right, p[2] + joint.forward, p[1] + joint.up)`.
  - The sign: the earlier draft's `-carve` was a slip. Inside the carve the value is positive, so the point is outside the solid.
- Carved or not: a boot is carved iff some corner of `bootGrid(box, quality)` (unshifted) has `solid < 0` and `bootCarveMm > 0`.
  - Not carved: the base stays today's loft, byte for byte.
  - Carved: the base is the surface-nets mesh of `value`.
    - Grid: the box grown by two cells on every side, rounded up to whole cells.
    - Cell: `k_boot_cell_mm * meshCellScale(quality)`, with `k_boot_cell_mm` = 4.
    - Shift search: 27 third-cell shifts; first the unshifted grid, then the first shift with no folded triangle, else the one with the fewest.
    - Tone: the style's (CORE `k_undersuit`, DEEP and MERC `k_primary`).
    - Section: MERC `BootSection::k_octagon`, the others `k_round`.
- CORE's carved boot: `bootSkinRing(box, mesh)` replaces `ringFootSkin`, after `bakeSkinRing`, in the same CORE path.
- Plumbing: `PartContext` gains `std::vector<ThrusterGeometry> heel_pods`, which `buildSuitMeshes` fills once per call. `suit_mesh` takes no new dependency beyond `:boot_form`.
- Left boots stay the mirrored right twin (existing clause).
- Measured, probe `heel-cone-1` (`generated/probe/heel-cone-1/`, BASE eacb8d7 with the branch's step 1 and wiring applied; sanity lines passed: the analytic cone values, the light not carved, and sockets only reproducing the coder's 3.9 % / 0.18 and 2.2 % / 0.12):

  | Suit | Solid cut | Reach along (whole / upper half) | Foot base verts high / ultra | Open edges, folded triangles | Slowest `buildSuitMeshes` |
  |---|---|---|---|---|---|
  | medium | 8.8 % | 0.34 / 0.26 | ≤ 10100 / ≤ 20226 | 0, 0 at both sections and qualities | 1599 ms (MERC ultra) |
  | heavy | 4.8 % | 0.24 / 0.16 | ≤ 14428 / ≤ 29044 | 0, 0 at both sections and qualities | 1493 ms (DEEP ultra) |

  - Heavy armour plus shell, maximum carve over their vertices: MERC -99 mm, CORE -172 mm, DEEP -113 mm (all outside).
  - For comparison, a 50° cone reaches 0.25 (medium) and 0.17 (heavy), and a 60° cone without the column radius cuts no more than the sockets alone.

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

/// \brief The surface-nets cell (mm) of a carved boot at `k_high` (engineering: as the thruster
///   housing's).
inline constexpr double k_boot_cell_mm = 4.0;

/// \brief The half-angle (degrees) of a heel orb's carve cone about its main-direction hull
///   (developer's decision: the orb fires within 55°, plus 5° slack).
inline constexpr double k_heel_carve_cone_deg = 60.0;

/// \brief A boot box in its bone's mesh frame (mm, `(x, y, z) = (right, up, forward)`): centre and
///   half sizes; sole `center[1] - half[1]`, heel face `center[2] - half[2]`.
struct BootBox { std::array<double, 3> center; std::array<double, 3> half; };

/// \brief The boot's cross-section: the ring ellipse, or the convex octagon through its points at
///   `t = 2 pi j / 8` (`(A cos t, B sin t)` about the ring centre), the faceted boot.
enum class BootSection : std::uint8_t { k_round, k_octagon };

/// \brief One ring of a boot: semi-axes along `x` (`half_width`) and `y` (`half_height`), centre.
struct BootRing { double half_width; double half_height; std::array<double, 3> center; };

/// \brief The ring of `box` at share `along`: semi-axes `A = half[0] width(along)`, `B = half[1]
///   depth(along)`, centre `(center[0], sole + B, heel + 2 half[2] along)`, `width`/`depth` linear
///   between neighbouring `k_boot_profile` rings, `along` clamped to [0, 1]. Pure.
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

/// \brief The exhaust column radius (mm) of orb `pod`, as `suitExhaustRays` uses it:
///   `k_pod_outlet_radius_share R + k_thruster_exhaust_margin + k_pack_carve_extra_mm`, `R` the
///   orb's radius. Pure.
[[nodiscard]] double heelColumnRadiusMm(ThrusterGeometry const& pod);

/// \brief How far body-frame `q` (mm) lies inside heel orb `pod`'s carve cone: with `c` the orb's
///   centre, `σ = +1` when `c.right > 0` else `-1`, `w = (σ (q.right - c.right), q.forward -
///   c.forward, q.up - c.up)` (the orb's `(out, forward, up)` axes), `P = (o, min(w.forward, 0),
///   min(w.up, 0))` with `o = max(w.out, 0)` for `k_heel_outer` and `o = 0` for `k_heel_inner`,
///   `h = |P|`, `ρ = |w - P|`, `θ = k_heel_carve_cone_deg`: `(h > 0 ? h sin θ - ρ cos θ : -ρ) +
///   heelColumnRadiusMm(pod)`.
/// \detail `P` is the nearest point of the orb's main-direction hull: the octant of out, back and
///   down (outer) or the quarter plane of back and down (inner). So with offset `r =
///   heelColumnRadiusMm(pod)`: a point at distance `d` from `c` along a hull direction has value
///   `d sin θ + r`; along a direction exactly `θ` from the hull, `r`; along a direction with
///   no main component (`P = 0`, e.g. straight forward or straight up), `r - d`. Mirror: the left
///   twin's value at `q` with `right` negated equals the right twin's at `q`. Pure.
/// \pre `pod.role` is `k_heel_outer` or `k_heel_inner`.
[[nodiscard]] double heelConeCarveMm(ThrusterGeometry const& pod, Vec3<double> const& q);

/// \brief How far body-frame `q` (mm) lies inside the carve of `pods`: the max over `pods` of
///   the socket `R + k_pack_orb_gap_mm - |q - c|` (centre `c`, radius `R`, mm) and, for a pod of
///   role `k_heel_outer` or `k_heel_inner`, `heelConeCarveMm(pod, q)`. Positive inside;
///   `-infinity` with no pods. The caller passes the orbs that may cut the boot: on a suit, the
///   boot's own heel orbs. Pure.
[[nodiscard]] double bootCarveMm(std::span<ThrusterGeometry const> pods, Vec3<double> const& q);

/// \brief The surface-nets grid of `box` at `quality`, unshifted: cell `c = k_boot_cell_mm *
///   meshCellScale(quality)`, `min_mm = center - half - 2 c`, `cells[a] = ceil((2 half[a] + 4 c)
///   / c)`. Pure.
/// \pre every `half` component > 0.
[[nodiscard]] SurfaceNetsGrid bootGrid(BootBox const& box, render::MeshQuality quality);

/// \brief Whether the carve reaches the boot: some corner `p` of `bootGrid(box, quality)` has
///   `bootSolidOutsideMm(box, section, p) < 0` and `bootCarveMm(pods, body(p)) > 0`, with
///   `body(p) = (p[0] + joint.right, p[2] + joint.forward, p[1] + joint.up)`. False with no pods.
///   Pure, deterministic.
/// \pre every `half` component > 0.
[[nodiscard]] bool bootCarved(BootBox const& box, BootSection section, FrameOffsetMm joint,
                              std::span<ThrusterGeometry const> pods,
                              render::MeshQuality quality);

/// \brief The carved boot: surface nets (`buildSurfaceNets`) of `value(p) =
///   max(bootSolidOutsideMm(box, section, p), bootCarveMm(pods, body(p)))` over
///   `bootGrid(box, quality)`, the grid start moved back by one of 27 shifts (thirds of a cell
///   along x, y, z, x fastest, the unshifted grid first): the first whose mesh has no folded
///   triangle (a vertex normal at or past 90 degrees from its counter-clockwise face normal), else
///   the one with the fewest. Every vertex `tone`. Closed, non-empty when the carved solid is,
///   counter-clockwise from outside, unit normals; every vertex lies in a grid cell with a corner
///   where `value < 0` and one where `value >= 0`. No vertex lies closer to a pod's centre
///   than `R + k_pack_orb_gap_mm - cell` (cell at `quality`). Deterministic.
/// \pre every `half` component > 0. `bootCarved(...)` is expected (else the caller keeps its
///   loft); without it the result is the uncarved solid's mesh, still well formed.
[[nodiscard]] EntityMeshData buildCarvedBootMesh(BootBox const& box, BootSection section,
                                                 FrameOffsetMm joint,
                                                 std::span<ThrusterGeometry const> pods,
                                                 render::MeshQuality quality, MeshTone tone);

/// \brief The skin ring of a carved boot: for every vertex `(x, y, z)` of `mesh`, with `R =
///   bootRingAt(box, (z - heel) / (2 half[2]))`: `skin_ring = (cos phi, sin phi)`, `phi =
///   atan2((y - R.center[1]) / R.half_height, (x - R.center[0]) / R.half_width)`; every
///   `skin_girth_mm` the largest Ramanujan ellipse perimeter `pi (3 (A + B) - sqrt((3 A + B) (A +
///   3 B)))` of the box's six profile rings. Positions, normals, tones and `skin_t_mm` unchanged.
/// \pre every `half` component > 0.
void bootSkinRing(BootBox const& box, EntityMeshData& mesh);

}  // namespace unbound::render3d
```

The `buildSuitMeshes` doc's `k_foot` clauses (the base clauses of each armour style) each gain:

> When `bootCarved(box, section, joint, heel, quality)`, the base is instead `buildCarvedBootMesh` with the same arguments and the style's tone. Here `box` is the grown boot box of that clause, `section` is `k_octagon` for the faceted boot and `k_round` otherwise, and `heel` is the `k_right` entries of `suitThrusters(suit)` with role `k_heel_outer` or `k_heel_inner`. On CORE, `bootSkinRing` is applied instead of `ringFootSkin`. The ring-point, cap and sole clauses then do not apply to that base. It is closed, with unit normals, within `k_suit_mesh_vertex_max`, and every vertex lies at least `R + k_pack_orb_gap_mm - cell` from each of those orbs' centres. Otherwise the loft is unchanged. On the shipped suits the medium and heavy boots are carved and the light's are not.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/render:boot_form` | new (1: `suit_mesh`) | leaf |
| `//src/unbound/render:suit_mesh` | 38 | implementation, doc, one BUILD dep; no API change |

- Files: 2 new (`boot_form.hpp`, `boot_form.cpp`), 4 changed (`suit_mesh.cpp`, `suit_mesh.hpp` doc, `render/BUILD.bazel`, `scripts/dependency_rules.txt`). One module.
- Rough cost: 40–70 coder turns including art rounds; fewer when resuming the branch.

### Derived data

- None baked. Suit meshes are built at start-up per suit, style and quality.
- Start-up: the slowest measured `buildSuitMeshes` with carved boots is 1599 ms (medium MERC ultra), with the shift search included. The probe's timings are noisy. The coder states the heavy and medium `buildSuitMeshes` times before and after in the commit message.
- The CORE boot skin girth changes from the loft's polygon perimeter to the ellipse perimeter: a look change of a few percent, judged by the art critic.

## Acceptance criteria

1. On the light, every faction's `k_foot` base is byte-identical to today's (`bootCarved` false; asserted by `suit_mesh_test` comparing against the loft builders).
2. On the medium and heavy, `bootCarved` is true for the right boot on every faction and both qualities.
3. Every carved base, at `k_high` and `k_ultra`, on every faction, for both the medium and the heavy:
   - closed, with unit normals and at most `k_suit_mesh_vertex_max` vertices;
   - every vertex at least `R + k_pack_orb_gap_mm - cell` from every own heel orb's centre;
   - the left boot mirrors the right.
4. `NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity` and every other `suit_mesh_test` pass, apart from the boot base clauses the doc lifts for carved boots.
5. `boot_form` has no `animation` dependency. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` and `tools/run_tests.sh` are clean.
6. The art critic's verdict on the feet shots (P-REN-119) is recorded in the review.

## Test contract

- `bootRingAt`: `along` at each profile ring reproduces that ring's semi-axes and centre; halfway between two rings gives the mean; `along` < 0 and > 1 clamp.
- `bootSolidOutsideMm`, both sections:
  - ring points at `t = 2πj/8` have value 0 within 1e-9 at along 0, 0.35 and 1;
  - the ring centre at along 0.5 is negative;
  - a point 1 mm behind the heel face or past the toe face is positive;
  - the value is even in `x` about the centre;
  - `k_octagon`: the ellipse point at `t = π/8` is positive, and the midpoint of two neighbouring octagon points is 0 within 1e-9.
- `heelColumnRadiusMm`: equals `k_pod_outlet_radius_share R + k_thruster_exhaust_margin + k_pack_carve_extra_mm` for a pod of radius `R` (relation, not a literal).
- `heelConeCarveMm`, on a synthetic right outer heel pod (centre `c`, `r = heelColumnRadiusMm`):
  - at `c + d (0, 0, -1)`, `c + d (0, -1, 0)` and `c + d (1, 0, 0)`, for `d` = 100: `d sin θ + r` within 1e-9 (each main direction);
  - at `c + d (1, -1, -1)/√3` (inside the hull): `d sin θ + r`;
  - at `c + d` times a unit direction at `θ ± 1°` from straight down in the down–forward plane: above `r` at `θ - 1°` and below `r` at `θ + 1°`;
  - at `c + d (0, 1, 0)` and `c + d (0, 0, 1)`: `r - d`;
  - outward differs by role: at `c + d (1, 0, 0)` an inner heel pod gives `r - d` (its hull has no out direction, so `P = 0`), an outer heel pod `d sin θ + r`;
  - mirror: a left twin (centre `right` negated) at `q` with `right` negated equals the right twin's value at `q`.
  - Precondition violation: a non-heel role is undefined; do not test it.
- `bootCarveMm`:
  - no pods: `-inf`;
  - one non-heel pod: positive at its centre, 0 within 1e-9 at distance `R + k_pack_orb_gap_mm`, negative 1 mm beyond;
  - one heel pod: equals `max(socket, heelConeCarveMm)` at points inside and outside the cone;
  - two pods: the max of the two.
- `bootCarved`:
  - false with no pods, and with a heel pod 1 m from the box whose cone points away from it;
  - true with a heel pod centred on the box's heel-bottom-outer edge.
- `buildCarvedBootMesh`, on a synthetic box (half 70 × 55 × 160) with one right outer heel pod of radius 40 on the heel's rear-bottom-outer edge, both sections:
  - closed and non-empty, with unit normals;
  - no vertex closer to the pod centre than `R + k_pack_orb_gap_mm - cell`;
  - vertex count at most `k_suit_mesh_vertex_max` at both qualities;
  - equal output on two calls.
- `bootSkinRing`: every `skin_ring` is unit; a vertex on a ring's `+x` point has `phi` 0 within 1e-6; every girth is equal and positive.
- `buildSuitMeshes`: acceptance 1–3 on the shipped suits, all three factions, both qualities.
- Smoke: `buildSuitMeshes(k_heavy, style, k_ultra)` for each faction style. The right `k_foot` base is carved, closed, within the cap, and clears both heel orbs' sockets to within one cell. The heavy foot armour still passes the armour clearance clause.
- Do not test: `k_boot_cell_mm` or `k_heel_carve_cone_deg` values, vertex counts beyond the cap, which shift the search picks, the probe's reach or timing numbers, or whether a toe-ward flame (outside the cone) clears the boot.

## Playtest steps

- `P-REN-119` Carved heels, all factions:
  - Run `bazel build //tools/scene_viewer`, then `tools/scene_viewer/scenes/armor_feet_a_views.sh <out> --ego-team <n>` for teams 0 (MERC), 1 (CORE) and 2 (DEEP), each once with `--mesh-quality high` and once with `--mesh-quality ultra`.
  - Then `./play --host` as the medium and as the heavy. Jet back, down and sideways outward, and dash in each direction; walk. Watch the heels from the chase camera.
  - Correct:
    - each heel orb sits in a round socket in the heel corner with a thin even gap;
    - under and behind the heel, the boot falls away in one smooth bevel: no stepped grooves, and a straight transition between the down, back and out faces;
    - flames back, down and out leave without touching boot material;
    - the front two thirds of the boot are unchanged: MERC keeps its eight facets, and CORE's lattice skin runs round the boot without twisting;
    - the heavy's foot armour is unchanged.
  - Expected, not a defect, until the field follow-up lands: a heel flame aimed toward the toe, or nearly so, passes through the front of the boot; the other foot's heel flame may cross a boot in some strides.
  - Wrong: a flame within the back, down or out range passing through boot material; a jagged cut; a hole into the inside of the boot; MERC's boot reading as a rounded blob; CORE's skin twisting at the heel.
  - Over-corrected: the heel cut away so far that the boot reads as a sandal, or the socket gap wider than a finger.

## Sequencing

1. `boot_form.{hpp,cpp}`, its BUILD target and the dependency rules exactly as in Design, holding `k_boot_profile`, `bootRingAt`, the solid, `heelColumnRadiusMm`, `heelConeCarveMm`, `bootCarveMm`, the grid, `bootCarved`, the builder and `bootSkinRing`. `suit_mesh.cpp` uses `k_boot_profile` in place of its private `k_foot_profile`. Boots unchanged; tree green.
   - On the resumed branch: replace the column carve with the cone carve and drop the `rays` parameters. Remove the `//src/unbound/animation:thruster_housing` dep and the `render:boot_form -> animation` rule. Use `max(solid, carve)`.
2. `PartContext.heel_pods`, filled in `buildSuitMeshes`. In `partMesh` `k_foot`, use the carved builder when `bootCarved`. On CORE carved boots, use `bootSkinRing`. Update the `k_foot` doc clauses. Run `tools/run_tests.sh`.
   - The branch's `.handover/carved-heel-boots-step2-wiring.patch` is the column version of this step: drop its `thruster_firing` and `thruster_housing` deps and its `exhaust_rays` member.
3. Shoot `armor_feet_a_views.sh` for the three factions at both qualities into `generated/sv/carved-heel-boots/{before,after}/` for the art critic.

This plan cannot run in parallel with another plan that edits `render/suit_mesh.cpp`'s foot or skin code.

## Out of scope / follow-ups

- **Field and architecture plan** (developer's request, a plan of its own, to be drafted next):
  - narrow the heel orbs' continuous field to within 55° of their main-direction hull, so no heel flame can leave the 60° carve. All current lattice jets stay allowed: the one-main corners sit at 54.7°, so `thrusterForbiddenMask` is unchanged, and the rule lands in `thrusterForbidden` (`animation:thruster_exhaust`, 70 dependents);
  - investigate why a presentation-only thruster field and layout (`thruster_field.hpp`, `thruster.hpp`; no simulation file includes either) lives in `//unbound/modelling:suit`, which 573 of 1520 targets depend on, and move it into a target of its own.
- If the art critic finds MERC's edges too soft at `k_high`, a follow-up can give the octagon section its own smaller cell, within the vertex cap. The heavy ultra boot is at 29044 of 32000 vertices, so ultra has little room.
- The `k_heel_inner` exception in `suitExhaustRays` (no column for a rising cell) becomes unnecessary once the field follow-up narrows the field. Review it there.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: profile values and constants from code, boxes and every measured figure from probe `heel-cone-1` (BASE eacb8d7 with the branch's step 1 and wiring, sanity passed, one build-file fix that cannot move a number).
- [x] Current-state claims cited from suit_mesh.cpp/.hpp, thruster_exhaust.hpp, thruster_field.hpp, thruster_firing.hpp, thruster.hpp, thruster_mount.hpp and the branch's boot_form files read for this revision.
- [x] Derived data listed; nothing baked.
- [x] P-REN-119 is free; no "with tests" in coder steps.
- [x] `boot_form` is a leaf without the animation edge; blast radius one module.
- [x] Simulation untouched.
- [x] Acceptance holds for both suits, all factions, both qualities and both sections (probe rows).
- [x] Open questions empty.
