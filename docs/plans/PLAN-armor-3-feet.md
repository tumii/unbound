# PLAN-armor-3-feet: thicker boots, boot thrusters lowered onto the heel, a carved housing that joins each to its boot

Status: ready
Pair: normal (a modelling placement rule, a new animation solid with a carve proof, a render mesh, and boot geometry; presentation only)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md, D6 ("Thicker medium and heavy shoes", "Bridge the heavy boot pods").
- docs/backlog/small-thruster-update.md: "heavy/medium has tiny shoes, make thicker (armor plating => reads like extension of chin guards)"; "move back-of-foot thrusters further in, orb may clip plating but exhaust must be able to fire straight down and down to the sides (not forward down)".
- The developer's goals for the chapter: "thrusters are never blocked by the mesh, rather, the mesh has cutouts that exactly match the desired firing vectors of the thrusters"; "if we use the correct cutouts on the boots, the boot thrusters can come practically directly on the feet, minimizing the potential to block flames from above".
- Settled in planning (developer):
  - the foot orbs stay on the shin bone;
  - they keep their forward and outward positions, because the drawn foot is a flame obstacle and today's heel orb is already within 5 mm of the closest position that still fires straight down;
  - they are lowered by one orb radius onto the heel;
  - the medium and heavy boots grow;
  - a housing carved by the orb's exhaust joins each orb to its boot.
Concept sources:
- `guidance/unbound - armors - public summary.csv` row `,thrusters,general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere"`.
- The same file, row `,skiing-boots,general,"also build into armor, no distinct features when inactive"`.
- `guidance/deviation-thruster-orb-pairs.md` (mirrored pairs; unchanged).
- `docs/art/deep-core-armor-design-language.md` §1 "Secondary thrusters: Boot shafts".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Make the boot thrusters part of the boot.
- The medium's heel pair and the heavy's heel and outer pairs drop one orb radius to ankle height.
- Every boot grows by half the suit's inflation: the light a little, the medium and heavy visibly, the "thicker shoes" asked for.
- Each foot orb sits in a housing: a cup on the side the orb never fires toward, bridged into the ankle and carved by every exhaust the orb can fire at rest. Nothing floats, and no housing ever blocks a flame at rest.

The housing is the generic piece PLAN-armor-5-pack reuses for the shoulder and waist orbs.

## Scope

- In:
  - `derivedThrusterLayout`: the foot roles' `up` becomes `ankle_up` (was `ankle_up + R`).
  - New `animation/thruster_housing.hpp/.cpp` (a leaf): the exhaust column type and the carve value over columns (`exhaustCarveMm`), the housing of one orb (`thrusterHousing`) and its solid (`thrusterHousingOutsideMm`).
  - `suitExhaustRays` in `animation/thruster_firing.hpp`: the rest exhaust columns of every orb.
  - New `buildThrusterHousingMesh` in `render/mount_mesh.hpp` (surface nets).
  - `buildSuitMeshes`:
    - each foot-role orb's stalk tube in the shin's base is replaced by its housing mesh;
    - the `k_foot` boot is built on the core foot box grown by `drawnInflation(k_shin, inflation)` (half the inflation).
- Out:
  - Moving any orb's `right` or `forward`; any non-foot role.
  - The shin plates (PLAN-armor-4 rebuilds them around the lowered orbs; until then the existing raise rule and keep-outs follow the orbs, as they read `suitThrusters`).
  - The firing rule, the clearance table and the margins. The small-thruster-update draft's "all main thrusters shall fire straight downwards" and "light sometimes does not fire down" stay in that draft.
  - The pack shell (unchanged; it keeps its own carve).
  - Making housings flame obstacles (they are carved clear instead, like the brackets).

## Current state

- `unbound/modelling/suit/thruster_placement.hpp` `derivedThrusterLayout` (l.150-330):
  - `k_foot_rear = (hip_half_width, ⌊min(-(shin_radius.end + inflation / 2 + R), foot_forward - foot_half.forward - inflation - c)⌋₅, ankle_up + R)`;
  - `k_foot_outer = (x, f, ankle_up + R)`.
  - Medium: the heel orb at forward -125, up 155 (R = 40). The drawn heel is at -95; the visible boot (core box) heel is at -55 and its top at 110. So the orb floats about 70 mm behind the boot.
  - Medium has `k_foot_rear`; the heavy has both foot roles; the light none.
  - `thrusterBone`: the shin of the orb's side.
- `unbound/modelling/suit/thruster_field.hpp`: `k_foot_rear` forbids `f == 1 || (f == 0 && o == -1) || (0, 0, 1)` (13 allowed: back, down, outward); `k_foot_outer` forbids `o == -1 || u == 1` (11 allowed).
- `src/unbound/animation/thruster_mount.hpp`: `thrusterStalks` gives each orb a stalk from its centre to an anchor; the foot roles anchor on the shin axis at the orb's height. Mounts are never obstacles.
- `src/unbound/animation/thruster_firing.hpp`:
  - `exhaustClearsBody(suit, i, exhaust, length)`;
  - `k_thruster_idle_axis` (down-back);
  - `buildThrusterClearance`: one bit per cell, evaluated along each cell's representative.
- `src/unbound/animation/thruster_exhaust.hpp`: `thrusterJetDirection(k, side)`, `thrusterCellOpen`, `thrusterClearanceCellRepresentative`, `k_thruster_clearance_cells` (6 x 13^2, in `thruster_clearance.hpp`).
- `src/unbound/animation/pack_shell.hpp`:
  - the pack body carves its solid with the same kind of rays (allowed jets plus the open cells' representatives that clear the body);
  - the brackets carve with a "flat start at the outlet" cylinder (`packBracketsOutsideMm`). This plan's carve follows the brackets' form.
- Constants in `unbound/modelling/suit/thruster_mount.hpp`: `k_pack_shell_mm` 8, `k_pack_orb_gap_mm` 3, `k_pack_carve_extra_mm` 1. In `thruster.hpp`: `k_thruster_pod_radius` 40, `k_pod_outlet_radius_share` 0.5, `k_pod_outlet_depth_share` 0.55, `k_thruster_exhaust_margin` 5, `k_thruster_flame_length` 3000, `k_thruster_stalk_radius_share` 0.5.
- `src/unbound/render/mount_mesh.hpp`: `buildTubeMesh`, `buildArmSocketMesh`, `buildPackShellMesh` (surface nets, `k_pack_cell_mm` 6).
- `src/unbound/render/surface_nets.hpp`: `buildSurfaceNets(sdf, grid, tone)`.
- `src/unbound/render/suit_mesh.cpp`:
  - `footMesh(center, half)` (l.222): a `buildFacetedLoft` of `k_boot_segments` 8 points per ring through `k_foot_profile`'s elliptic rings inscribed in the box;
  - the shin base appends each shin-riding orb's stalk tube (l.1430-1443);
  - `buildSuitMeshes`' `k_foot` and `k_shin` clauses (`suit_mesh.hpp`).
- Issues this plan closes: `docs/issues/low-26-10-05-00-joint-ball-and-pod-gaps.md` item (b), the first half ("heavy boot shin pods hang off the drawn shin with no bridge"). Item (b)'s second half (heavy pack front 10 mm behind the chest) and item (a) stay: the orchestrator edits the file.

## Design

### Placement (modelling, constexpr)

In `derivedThrusterLayout`, `k_foot_rear`'s and `k_foot_outer`'s `up` become `ankle_up`.
Every `right` and `forward` rule stays.
The rule's Doxygen sentence "every `up` differs from ... `ankle_up` (the feet) by a multiple of 5" stays true (the difference is 0).
This moves only presentation (orbs, flames, mounts); the sim reads no orb. The kernel hash must not change.

Why the exhausts still clear (the coder checks it with the existing layout tests): every allowed foot exhaust points back, down or outward.
- For the heel orb, the forward bound of its rule keeps every column `c` (exhaust radius plus margin plus slack) behind the drawn heel, at any height.
- For the outer orb, its outward bound keeps its columns outboard of the drawn foot.
Lowering changes neither bound.

### Exhaust rays and carve

Two homes, so no cycle forms (`thruster_firing` already depends on `pack_shell`, and PLAN-armor-5's pack wings need the housing solid below `thruster_firing`):
- New target `animation:thruster_housing` (`thruster_housing.hpp/.cpp`), a leaf. It holds `ExhaustRay`, `exhaustCarveMm`, the housing constants, `ThrusterHousing`, `thrusterHousing` and `thrusterHousingOutsideMm`. Deps: `:thruster_exhaust`, `:thruster_mount`, `//unbound/modelling:suit`, `//unbound/common:vec3`, `//unbound/common:units`, `//unbound/common:suit`. It must not depend on `:thruster_firing` or `:pack_shell`.
- `suitExhaustRays` is declared in `animation/thruster_firing.hpp` (it reads the clearance table). `:thruster_firing` gains the dep `:thruster_housing` (for `ExhaustRay`).

`suitExhaustRays(suit)`: with `T = buildThrusterClearance(suit, k_thruster_flame_length)` (the table the 3D backend fires with), for every orb `i` of `suitThrusters(suit)` (centre `c_i`, radius `R_i`, in the body frame at rest), one ray per direction `d` of the set:
- every allowed jet `thrusterJetDirection(k, side_i)` (bit `k` clear in `thrusterForbiddenMask(suit, role_i)`);
- every cell representative `e = thrusterClearanceCellRepresentative(c)` with `thrusterCellOpen(suit, role_i, side_i, c)` and bit `c` of `T.clear[i]` set, that is not already one of the jets.

Each ray has `origin = c_i + d * k_pod_outlet_depth_share * R_i`, `direction = d`, `length = k_thruster_flame_length`, `radius_mm = k_pod_outlet_radius_share * R_i + k_thruster_exhaust_margin + k_pack_carve_extra_mm` and `pod = i`.
These are the directions the firing rule can fire the orb along at rest: a cell is fired only when it is open for the role and its table bit is set, and the bit is evaluated along the representative. They already clear the drawn body and the pack body, so carving them out of a solid never cuts where no flame fires.

`exhaustCarveMm(rays, p)`: `max` over the rays of `radius_mm - cyl(p, ray)`. `cyl` is the distance from `p` to the ray's line where `p` lies between the plane through `origin` normal to `direction` and the plane `length` further, and `+infinity` otherwise. Positive inside some exhaust column; `-infinity` without rays.

### The housing of one orb

`thrusterHousing(suit, pod)`, all in the body frame at rest:
- `center = c` and `ball_radius_mm = R` of the orb;
- `anchor = thrusterStalks(suit)[pod].to`;
- `bridge_radius_mm = k_housing_bridge_share * R`;
- `cup_axis`: the unit sum of the orb's forbidden jet directions `thrusterJetDirection(k, side)` over the set bits `k` of `thrusterForbiddenMask(suit, role)` (the side the orb never fires toward). Heel orb: mostly forward; outer orb: inward and up.

`thrusterHousingOutsideMm(housing, rays, p)` with `t = k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `n = cup_axis`, `h = k_housing_lip_share * R`:
- `cup(p) = max(|p - c| - (R + g + t), -((p - c) . n) - h)`: the ball shell's half toward `n`, reaching `h` past the centre plane toward the exhaust side;
- `bridge(p) = capsule(c, anchor, bridge_radius_mm)`;
- value `= max(smin_t(cup, bridge), R + g - |p - c|, exhaustCarveMm(rays, p))`: the union, hollowed by the orb's cavity and cut by every ray.

Consequences (the contract the tests pin):
- every point within `R + g` of `c` is outside;
- every point on a ray (strictly inside its column, between its planes) is outside;
- every point at most `t / 2` from `anchor` toward the orb that the rays and the cavity leave alone is inside;
- `smin_t` may grow the union by at most `t / 4` past its terms.

Numbers (engineering):
- `k_housing_lip_share = 0.25`: the cup's rim reaches a quarter radius past the orb's centre plane, so the orb sits deep in it.
- `k_housing_bridge_share = 0.6`: a bridge thicker than today's stalks (0.5), so it reads as armour.
- `t`, `g` and the carve's extra are the pack shell's, so housings and cowls read alike.

### Housing mesh (`render/mount_mesh.hpp`)

`buildThrusterHousingMesh(suit, pod, bone_joint)`:
- surface nets of `thrusterHousingOutsideMm(thrusterHousing(suit, pod), rays, ·)`;
- `rays` = the entries of `suitExhaustRays(suit)` whose column can reach the housing's bounds (a ray whose segment lies farther than `radius_mm` from the bounds box is skipped; it cannot change the value);
- grid: the bounds box of the ball `R + g + t` and the bridge capsule, grown by `t / 4 + 2` cells on every side, cell `k_housing_cell_mm = 4`;
- local frame `(x, y, z) = (right, up, forward)` of the body-frame point minus `bone_joint`;
- every vertex `k_primary`.

The grid's boundary corners are all outside (by its growth), so the mesh is closed.

### Boot

`footMesh` is built on the core foot box with half sizes grown by `γ = drawnInflation(k_shin, P.inflation)` (10 / 20 / 30 mm), centre kept.
The profile and the 8-point faceted loft are unchanged, so the boot keeps its shape, scaled out.
Every boot vertex lies inside the drawn foot (`suitBody(suit)`'s `k_foot`, grown by the full inflation) by construction: the rings are inscribed in the grown box, which lies `inflation - γ` inside the drawn box's faces.

### `buildSuitMeshes`

- `k_shin` base: the undersuit, then, for each orb riding this shin's bone, its stalk tube if its role is not a foot role, else `buildThrusterHousingMesh(suit, pod, shin_joint)`. On shipped suits every shin orb is a foot role, so no shin stalk is left.
- `k_foot`: the grown boot.
- The rest unchanged. Left twins mirror as today.

### Public API sketch

```cpp
// src/unbound/animation/thruster_housing.hpp
// Exhaust columns, the carve over them, and the housing that joins an orb to the armour it
// rides: a cup on the orb's forbidden side and a bridge to its anchor, hollowed by the orb and
// cut by every column. Body frame (right, forward, up), mm. Pure; presentation only; never read
// by the simulation; housings are never flame obstacles. The rest columns of a suit are
// `suitExhaustRays` (thruster_firing.hpp).

/// \brief One rest exhaust column: from `origin` along unit `direction` for `length` mm, of
///   radius `radius_mm`, of orb `pod` (index into `suitThrusters`).
struct ExhaustRay {
    Vec3<double> origin{};
    Vec3<double> direction{};
    double length = 0.0;
    double radius_mm = 0.0;
    std::size_t pod = 0;
};

// (declared in src/unbound/animation/thruster_firing.hpp)
/// \brief Every rest exhaust column of `suit` the firing rule can fire: with `T =
///   buildThrusterClearance(suit, k_thruster_flame_length)`, per orb `i` of `suitThrusters(suit)`
///   in order, one ray per allowed jet direction (`thrusterJetDirection(k, side_i)`, bit `k` clear
///   in `thrusterForbiddenMask(suit, role_i)`), in `k` order, then one per cell `c` in index order
///   with `thrusterCellOpen(suit, role_i, side_i, c)` and bit `c` of `T.clear[i]` set, along `e =
///   thrusterClearanceCellRepresentative(c)`, skipping an `e` equal to one of the orb's jets.
///   `origin = c_i + d k_pod_outlet_depth_share R_i`, `length = k_thruster_flame_length`,
///   `radius_mm = k_pod_outlet_radius_share R_i + k_thruster_exhaust_margin +
///   k_pack_carve_extra_mm`. A mirror pair's rays are mirrored (`right` negated) in the same order.
///   Deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ExhaustRay> suitExhaustRays(suit::SuitType suit);

/// \brief How far `p` lies inside the deepest of `rays`' columns: `max` over `rays` of
///   `radius_mm - cyl(p, ray)`, with `cyl` the distance from `p` to the ray's line when `p` lies
///   between the plane through `origin` normal to `direction` and the plane `length` further
///   (both included), `+infinity` otherwise. Positive inside a column, `-infinity` for no rays.
///   Pure.
/// \pre every ray's `direction` unit.
[[nodiscard]] double exhaustCarveMm(std::span<ExhaustRay const> rays, Vec3<double> const& p);

/// \brief The share of an orb's radius its housing's cup reaches past the orb's centre plane
///   toward the exhaust side (engineering).
inline constexpr double k_housing_lip_share = 0.25;
/// \brief The radius of a housing's bridge as a share of the orb's radius (engineering).
inline constexpr double k_housing_bridge_share = 0.6;

/// \brief The housing of one orb at rest (body frame, mm).
struct ThrusterHousing {
    std::size_t pod = 0;
    Vec3<double> center{};
    double ball_radius_mm = 0.0;
    Vec3<double> cup_axis{};
    Vec3<double> anchor{};
    double bridge_radius_mm = 0.0;
};

/// \brief The housing of orb `pod` of `suitThrusters(suit)`: `center` and `ball_radius_mm` the
///   orb's; `anchor = thrusterStalks(suit)[pod].to` (strictly inside the drawn body);
///   `bridge_radius_mm = k_housing_bridge_share * ball_radius_mm`; `cup_axis` the unit sum of
///   `thrusterJetDirection(k, side)` over the set bits `k` of `thrusterForbiddenMask(suit,
///   role)`. A mirror pair's housings are mirrored. Pure.
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`; the role forbids at least one jet
///   direction whose sum is non-zero (true for every role).
[[nodiscard]] ThrusterHousing thrusterHousing(suit::SuitType suit, std::size_t pod);

/// \brief Signed value (mm; negative inside; a bound, not an exact distance) of `housing`'s
///   solid cut by `rays`.
/// \pre `housing.cup_axis` unit; `ball_radius_mm > 0`; `bridge_radius_mm >= 0`; every ray's
///   `direction` unit.
/// \detail With `c`, `R`, `n` the housing's centre, ball radius and cup axis, `t =
///   k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `h = k_housing_lip_share R`: `cup(p) = max(|p - c|
///   - (R + g + t), -((p - c) . n) - h)`; `bridge(p) = |p - seg(c, anchor)| - bridge_radius_mm`;
///   value `= max(smin_t(cup(p), bridge(p)), R + g - |p - c|, exhaustCarveMm(rays, p))` with
///   `smin_k(a, b) = min(a, b) - max(k - |a - b|, 0)^2 / (4k)`; with `bridge_radius_mm == 0`
///   the bridge term is `+infinity` (a cup alone, as the pack's wings use it). So:
///   - every point within `R + g` of `c` is outside;
///   - every point where `exhaustCarveMm(rays, p) > 0` is outside;
///   - where neither applies, every point with `cup(p) <= 0` or `bridge(p) <= 0` is inside;
///   - no point with `min(cup(p), bridge(p)) > t / 4` is inside.
///   Pure, deterministic.
[[nodiscard]] double thrusterHousingOutsideMm(ThrusterHousing const& housing,
                                              std::span<ExhaustRay const> rays,
                                              Vec3<double> const& p);

// src/unbound/render/mount_mesh.hpp

/// \brief The surface-nets cell edge (mm) of a thruster housing mesh (engineering: half the
///   shell wall `k_pack_shell_mm`).
inline constexpr double k_housing_cell_mm = 4.0;

/// \brief The housing of orb `pod` of `suit` (`thrusterHousing`) in the frame of the bone whose
///   rest joint is `bone_joint`: local `(x, y, z) = (right, up, forward)` of the body-frame point
///   minus `bone_joint`, mm. Surface nets (`buildSurfaceNets`) of `thrusterHousingOutsideMm(
///   thrusterHousing(suit, pod), rays, ·)`, `rays` the entries of `suitExhaustRays(suit)` that can
///   reach the grid (skipping the others cannot change the value), over the bounds of the ball
///   `R + k_pack_orb_gap_mm + k_pack_shell_mm` about the centre and the bridge capsule, grown by
///   `k_pack_shell_mm / 4` and two cells on every side, cell `k_housing_cell_mm`. Every vertex
///   `k_primary`. Closed, non-empty, counter-clockwise seen from outside, unit normals,
///   deterministic; every vertex within one cell of the solid's zero set; no vertex within `R +
///   k_pack_orb_gap_mm - k_housing_cell_mm` of the orb's centre; no vertex where
///   `exhaustCarveMm(rays, v) > k_housing_cell_mm` (v moved back to the body frame).
/// \pre `suit` valid; `pod < suitThrusters(suit).size()`.
[[nodiscard]] EntityMeshData buildThrusterHousingMesh(suit::SuitType suit, std::size_t pod,
                                                      FrameOffsetMm bone_joint);

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes' \detail:
//   - `k_shin`: "... base the undersuit followed by, for each orb riding this shin's bone, in suit
//     order, `buildThrusterHousingMesh(suit, pod, shin_joint)` when its role is `k_foot_rear` or
//     `k_foot_outer`, else its stalk's `buildTubeMesh`";
//   - `k_foot`: "... a closed `buildFacetedLoft` boot shell (8 points per ring) through rings
//     inscribed in the core foot box with half sizes grown by `drawnInflation(k_shin,
//     inflation)`, running along local `forward` from its rear face to its front face, its lowest
//     vertices on its bottom face (the flat sole); every vertex inside the drawn foot part of
//     `suitBody(suit)` (`bodyPartOutsideMm <= 0`)". The `k_foot` envelope exceedance sentence is
//     re-measured.

// unbound/modelling/suit/thruster_placement.hpp, derivedThrusterLayout's \detail:
//   `k_foot_rear = (hip_half_width, ⌊min(...)⌋₅, ankle_up)`; `k_foot_outer = (x, f, ankle_up)`.
//   (The orb's centre at the ankle joint's height.)
```

## Acceptance criteria

1. The medium's and heavy's foot orbs sit at `ankle_up`, with `right` and `forward` unchanged. No other orb moves.
2. The kernel identity hash is unchanged.
3. Every existing thruster layout, field and clearance test passes, updated only where it pins the foot orbs' old height.
4. For every suit, every foot orb and every ray of `suitExhaustRays(suit)`: no vertex of the orb's housing mesh lies more than `k_housing_cell_mm` inside any column (`exhaustCarveMm <= k_housing_cell_mm` at every vertex). This holds on all three suits that have the role: the heavy's two pairs, the medium's one.
5. Each housing mesh is closed and non-empty, and holds the orb's cavity (no vertex within `R + g - k_housing_cell_mm` of the centre).
6. Each housing's bridge anchor lies inside the drawn body; the housing mesh touches or overlaps the boot or the shin undersuit (no gap): some housing vertex lies inside the drawn shin, ankle or foot part.
7. Every boot vertex lies inside the drawn foot. The boot's half sizes grow from light to medium to heavy.
8. No `k_foot_rear` / `k_foot_outer` stalk tube is drawn in mesh mode.
9. `buildSuitMeshes` per suit stays under 1 s on the development machine (log it in the coder report; the light, medium and heavy figures before and after).
10. All gates are green.

## Test contract

`suitExhaustRays`:
- for each suit, per orb, the count equals the allowed jets plus the open cells with their table bit set, less the cells whose representative is a jet;
- every ray other than a jet ray clears the drawn body and the pack body (`exhaustClearsBody` and `exhaustClearsPack` along it are true);
- every ray has a unit direction, the documented origin, length and radius;
- mirror pairs give mirrored rays;
- an orb's allowed jets all appear;
- no ray of an orb points in a direction `thrusterForbidden` forbids;
- determinism.

`exhaustCarveMm`:
- empty span gives `-infinity`;
- a point on a ray's axis between its planes gives `radius_mm`;
- a point at distance `radius_mm + 1` from the axis gives `-1`;
- a point behind the origin plane or past the far plane is unaffected (`-infinity` for one ray);
- the max over two rays.

`thrusterHousing`:
- for each suit and each orb of every role (the rule is general): centre and radius equal the orb's;
- the anchor equals the stalk's `to` and lies inside the drawn body;
- `cup_axis` is unit, and its dot with every forbidden jet direction's sum is positive;
- a mirror pair's housings are mirrored.

`thrusterHousingOutsideMm`:
- the four consequences of its `\detail`, sampled for every foot orb of the medium and heavy:
  - the cavity is outside;
  - sampled points on every own and foreign ray (inside the column) are outside;
  - points of the cup and the bridge clear of cavity and rays are inside;
  - points `t / 4 + 1` beyond both terms are outside.

`buildThrusterHousingMesh`: criteria 4 and 5, unit normals, the `k_primary` tone, determinism.

`derivedThrusterLayout`: the foot roles' centres follow the rule (existing formula test updated); every other role unchanged.

`buildSuitMeshes`:
- criterion 7 (boot inside the drawn foot, growing with the suit);
- criterion 8 (no foot-role stalk tube; the shin base is the undersuit followed by the housings, in suit order);
- left = mirrored right;
- determinism;
- the vertex cap.

Smoke: `tests/render_sim/` stepping each suit through a jetting run (an existing smoke that drives `thrusterFiring`; add the housings' rays if a smoke there builds meshes). At least one firing frame per suit runs with the new layout and every flame stays finite. `scene_viewer_smoke_test` mesh shots pass.

Do not test: the housing's look, mesh vertex counts beyond the cap, exact tuning shares, the build time as an assertion.

## Playtest steps

P-REN-24 (new, feet).
Script `tools/scene_viewer/scenes/armor_feet_a_views.sh`, written by the coder in the existing scripts' style. Each suit is shot with `--suit <suit> --suit-model mesh --weapons melee,none,none,none,none,none --camera free --camera-frame body --at 100 --size 1280x720` and one of these views (`--camera-at` and `--look-at` are `right,forward,up` in mm, as `pack_shell_a_views.sh` uses them):
- "heel" (`--camera-at 600,-900,300 --look-at 100,0,120`);
- "side" (`--camera-at 1200,0,250 --look-at 100,0,150`);
- "front" (`--camera-at 300,1200,300 --look-at 100,0,150`).
Then each suit jetting straight down: `bazel-bin/tools/scene_viewer/scene_viewer --out /tmp/unbound_sv/armor_feet/<suit>_jet/<camera> --suit <suit> --suit-model mesh --camera <back|side> --distance 3000 --size 1280x720 --do "jet:800@0" --at 300`.
- Correct:
  - the boots read as solid armoured shoes, the medium's and heavy's clearly thicker than the light's;
  - each heel orb sits low at the heel inside a team-coloured cup that grows out of the ankle and boot;
  - the heavy's outer orb sits in a cup on the outer side of the foot;
  - the flames fire straight down and out without touching a housing or a boot.
- Wrong: an orb floating behind the heel; a gap between housing and boot; a flame passing through a housing; a housing covering the orb's glowing dish.
- Over-corrected: a housing swallowing the whole orb; clown shoes (boot wider than the drawn foot); a housing as large as the boot.

## Sequencing

1. `thruster_placement.hpp`: the foot roles' `up`. Update the layout tests that pin the old height. Build, run tests (kernel hash unchanged). One commit.
2. `animation:thruster_housing` (new leaf target, header, source), then `suitExhaustRays` in `thruster_firing` with the new dep. Builds alone; nothing uses it yet. One commit.
3. `mount_mesh`: `buildThrusterHousingMesh` and the BUILD deps on `//src/unbound/animation:thruster_housing` and `:thruster_firing`. One commit.
4. `suit_mesh`: the shin base housings and the grown boot; the `buildSuitMeshes` Doxygen; the suit_mesh tests that pin the stalk or the old boot size; the scene script. One commit; the visible change.
5. Tester pass.

It runs after PLAN-armor-2-mail-shader (shared `suit_mesh.*`). It must merge before PLAN-armor-4-shins.

Hand-over notes for the orchestrator: issue 26-10-05-00 (b) first half is closed; P-REN-24 is new; MAP's animation thrusters line gains `thruster_housing.hpp` (rest exhaust rays, carve, orb housings).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (pack-shell constants reused; two engineering shares; the boot growth is the drawn layer's half inflation).
- [x] No new dependency edge violates MAP.md; no include cycle (animation internal; `render:mount_mesh -> animation` exists).
- [x] Simulation invariants in GUIDELINES.md hold (orbs are presentation; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
