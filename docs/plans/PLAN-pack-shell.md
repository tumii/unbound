# PLAN-pack-shell: a C-shaped pack shell in mesh mode (spine on the back, cowls over the mains, socket boss) and L-brackets that carry the shoulder orbs, cut clear of every allowed jet

Status: ready
High pair: yes (a CSG solid with a by-construction clearance promise against every allowed jet column, a contract change in the firing-clearance table that the firing rule reads, three suits' geometry; the two earlier pack plans, compact-pods mounts and pack-mounts, stopped on geometry)
Backlog source: none on disk. The two drafts are deleted from `docs/backlog/`; quoted from git:
- `git show c3fce32^:docs/backlog/re-re-model-simple-and-fast.md`: "backpacks: must be delimited by the thrusters, shall be shell around the lower thrusters, practically zero depth at the weapon stows and may be a bit thicker above to hold the utility arm's base/shoulder thrusters/hip thrusters => I would remove it completely until the thruster and arm re-re model and maybe just add it as a mesh (if you need a poly skeleton below, model it, ofc., but I guess it will be more c-shaped (seen from the side) then, then the flat thing it is now)"; "after that, the plan should continue with the remodelling plan (i.e., re-mesh and re-model auxilliary arms etc.)". The arm re-model has landed (tube arms, stows across the pack).
- `git show 5c6e87f^:docs/backlog/remodelling-prompt.md`, step 4b: "backpacks are integrated into the suit/armor as one mesh, no gap"; "for the shoulder/waist thrusters, we need a support struct/straight arm that goes from the backpack's edges ... to the pod positions".
- `docs/backlog/plate-redesign-second-pass-light-and-thrusters.md`: "the shoulder thrusters shall be positioned in the backpack remodel such that they can fire straight down, too (should be easier with flatter/more embedded pack)".
- Planning session 2026-10-20 with the developer (decisions D1-D7 below).
Concept sources:
- `guidance/unbound - armors - public summary.csv` row ",general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""": the pack is a slim shell built into the suit, not a jetpack box.
- Same file, row ",commonalities,""... all armors share the some visual features. these are: thrusters, 'skiing'-boots and the multi-functional 3rd arm(-array) ...""": the pack carries the thrusters and the arm's socket.
- `guidance/deviation-thruster-orb-pairs.md` (each CSV thruster drawn as a mirrored orb pair): unchanged, the plan moves no orb.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Developer decisions (2026-10-20)

- D1 **C-pack.** Seen from the side the pack is a C: a thin spine on the back (the stows lie in the C's mouth), an upper part that holds the utility arm's socket(s) and carries the shoulder orbs, and a lower lip of cowls over the front and top of the main orbs, below the stow floor.
- D2 **Positions frozen.** No change to `BodyProportions` (pack fields included), `bodyLandmarks`, the thruster layout, `stow_floor_up`, `k_tube_rows`, stow keys, arm roots or any searched row. Presentation only: no kernel hash change. The pack is fitted around what is there.
- D3 **The pack body blocks flames.** Spine, cowls and boss join the firing-clearance table as an obstacle, so no drawn flame passes through them. They are cut clear of every allowed jet column of every chest orb, so no allowed jet direction is lost; only the cells between jet directions may lose bits (logged). Developer: "factor in the small thrusters plan which already wants to address some defects that must be fixed" (`docs/backlog/small-thruster-update.md`: mains straight down, foot pods moved in, thicker shoes): this plan never removes a jet direction, so it never takes away "fire straight down" from any chest orb, and it touches no foot orb, boot or firing rule. That draft stays its own follow-up plan.
- D4 **Mesh mode only.** Body mode (`suit_model body`) keeps drawing no pack.
- D5 **L-brackets for the shoulder orbs.** A level arm leaves the orb inward (a forbidden direction, 90 degrees from every allowed one, so the strut never covers the orb's flame cut-out), then a post runs down to the pack's top corner. Brackets are not flame obstacles (like today's stalks); the shoulder stalks are no longer drawn.
- D6 **Heavy: the bracket clears the arm, the flame keeps a cut-out.** On the heavy the arm roots sit at x = ±230 mm, so the elbow moves outboard of the idle arm (x ≥ 290). Developer: "ensure that the thrust fires regardless (if possible a cutout for exactly the mm for downwards jet)". So every bracket is cut by a cylinder exactly one millimetre wider than the drawn flame along every allowed jet of every chest orb; the heavy's straight-down shoulder flame runs through a groove in its post. Firing is unchanged (brackets are not obstacles).
- D7 **Look.** A smooth surface (surface nets) in team primary (`k_primary`), no emissive, merged into the back with no visible gap; brackets and boss in the same tone.
- Same session: PLAN-armor-refit is superseded; the armour gets a new plan after this one.

## Goal

In mesh mode the suit gets its pack back as the CSV's "built into armor, no big backpack" shell: a thin spine on the back that the stowed guns lie on, cowls that half-sink the main orbs into its lower edge, a boss that seats the arm socket, and L-brackets that carry the shoulder orbs instead of the bare stalks that read as antennae.
The pack is cut clear of every allowed jet direction, so every flame a suit fires today it still fires, and no drawn flame passes through the pack body.

## Scope

- In:
  - Engineering constants in the modelling data leaf `unbound/modelling/suit/thruster_mount.hpp`.
  - New `//src/unbound/animation:pack_shell`: the spine part, the shoulder brackets, the pack body and bracket solids, the shell solid, its bounds.
  - `animation:thruster_firing`: `exhaustClearsPack`; the suit overload of `buildThrusterClearance` treats the pack body as an obstacle.
  - `render:mount_mesh`: `buildPackShellMesh`.
  - `render:suit_mesh`: the `k_backpack` base becomes the pack shell, the chest stalks except the shoulder ones, and the sockets.
  - The socket-burial test asserted on every suit; issue 26-10-11-03 closed.
  - Measured logs: blocked cells, arm, hanging arm guns, ready paths and tube rest ends against the pack, and build times.
  - A scene script for the pack; the stale `deep_plates_f_pack_bare.sh` deleted.
- Out (non-goals; follow-ups at the end):
  - Any position change (D2): stows closer to the back, thinner pack box, orbs, tube rows, arm roots.
  - Body-mode pack (D4).
  - Foot orbs, boots, shoes, "all mains fire straight down", the light's firing-down defect: `docs/backlog/small-thruster-update.md`.
  - The waist (heavy hip) orbs keep their stalks.
  - The main orbs' stalks stay as drawn today.
  - Armour of any kind; faceted pack plates (D7).
  - The firing rule itself (`thrusterFiring`) is not edited.

## Current state

- STATUS.md, rendering bullet: "No model draws the pack." `buildSuitMeshes` (`src/unbound/render/suit_mesh.hpp`) makes the `k_backpack` base from the stalks of every chest-borne orb pair (right then left, `buildTubeMesh`), then `buildArmSocketMesh` of every `armSockets(suit)` entry. The pack part (`k_backpack` of `suitBody(suit)`) stays the landmark the orbs, stows, tubes and arm roots are placed from.
- `src/unbound/animation/thruster_mount.hpp`: `ThrusterStalk`/`thrusterStalks` (shoulder `to` is the drawn shoulder joint centre), `ArmSocket`/`armSockets`/`armSocketOutsideMm`, `integratedPackPart` (the pack part with its front face moved forward by `δ`, buried in the chest), `packBlendMm`, `chestBaseOutsideMm`. Its header comment says mounts "are never obstacles of the firing rule".
- `unbound/modelling/suit/thruster_mount.hpp` (data leaf): `k_pack_blend_share`, `k_socket_*`.
- `src/unbound/animation/thruster_firing.hpp`:
  - `flameObstaclePart` (the column samples), `exhaustClearsBody` and `thrusterClearanceCellRepresentative`. A cell whose closure holds a jet direction is evaluated exactly along that jet direction.
  - Both `buildThrusterClearance` overloads; the suit overload today equals the span overload on `suitBody`/`suitThrusters` "bit for bit".
  - `isThrusterObstacle`: the landmark pack is an obstacle.
  - The 3D backend builds the table once per suit at start-up (`renderer3d_impl.cpp`, `render::k_thruster_flame_length_mm`).
- `unbound/modelling/suit/thruster_field.hpp`: `k_jet_directions` (26), `thrusterForbiddenMask(suit, role)`, `k_thruster_forbidden_cone`.
- `unbound/modelling/suit/thruster.hpp`: `k_thruster_pod_radius` (40), `k_pod_outlet_depth_share` (0.55), `k_pod_outlet_radius_share` (the drawn flame's outlet radius share), `k_thruster_exhaust_margin` (5), `k_thruster_stalk_radius_share` (0.5).
- `unbound/modelling/suit/thruster_placement.hpp`: `thrusterBone` (mains, `k_shoulder`, `k_waist` ride `k_chest`; foot roles ride the shins). `derivedThrusterLayout` puts the mains `c = R/2 + 5 + 5` behind `backpack_rear`; `stow_floor_up` (`derivedStowFloor`) is at or above every main orb's top.
- `unbound/modelling/suit/tube_arms.hpp`:
  - Stows lie across the pack, their pack-side face `k_stow_gap` (5 mm) behind `backpack_rear`.
  - Small stows sit `k_stow_gap` above `stow_floor_up`; medium stows sit below `min(backpack_top, root.up - segment_radius - 25) - k_stow_gap`-ish (rule in `tubeStowKey`).
  - Tube bases sit on the pack part's side edges.
- `src/unbound/render/mount_mesh.hpp` (`buildTubeMesh`, `buildArmSocketMesh`); `src/unbound/render/surface_nets.hpp` (`buildSurfaceNets`, `SurfaceNetsGrid`). `render:mount_mesh` does not yet depend on `render:surface_nets`.
- The light's H-harness straps (`buildSuitMeshes`, `k_chest`) end with the first chevron whose tip lies on `integratedPackPart`; with no pack drawn they end in mid-air on the back. The spine below is `integratedPackPart` lowered, so they disappear into it again; no strap change.
- Tests touching this: `src/unbound/animation/thruster_firing_test.cc` (suit overload equals span overload), `src/unbound/animation/thruster_mount_test.cc` (`ArmSocketsTest.EverySocketsBottomLiesStrictlyInsideTheDrawnYokeOrTheIntegratedPack`: heavy asserted, light/medium logged), `src/unbound/render/suit_mesh_test.cc` and `tests/render_sim/suit_mesh_step_world_test.cc` (the `k_backpack` base), `tests/render_sim/thruster_orbs_step_world_test.cc` (`StraightDownFiresEveryBottomMainExactlyAlongItAtRest`, must stay green unchanged).
- Issues: closes `low-26-10-11-03-arm-socket-outside-pack.md`; trims `low-26-10-05-01-thruster-pack-measured-residuals.md` (b) (its "mesh-mode pack shell inside out" and "pack ... past armour reach" clauses describe a removed solid); trims `nit-26-10-12-03-plain-suit-tool-leftovers.md` (b); item (c) of `low-26-10-10-03-thruster-relocation-look.md` (shoulder antennae) is judged by the art critic and the orchestrator trims it.

Orientation numbers, hand-derived from the rows (mm, body frame `(right, forward, up)`). The code is the reference and tests never pin these:

| | light | medium | heavy |
|---|---|---|---|
| pack part: bottom / top / rear face | 1010 / 1420 / -139 | 915 / 1570 / -169 | 1163 / 1720 / -213 |
| right main orbs (centre) | (50,-170,939) | (50,-200,1021), (120,-200,1091) | (50,-245,1101), (150,-245,1101), (220,-245,1171), rear (100,-350,1161) |
| stow floor | 1010 | 1131 | 1211 |
| right shoulder orb | (240,-180,1555) | (290,-225,1730) | (320,-270,1905) |
| arm roots | (0,-140,1465) | (0,-175,1615) | (±230,-150,1850) |

## Design

### Modules and dependency direction

- `unbound/modelling/suit/thruster_mount.hpp` (data leaf, `//unbound/modelling:suit`): four new constants. No new deps.
- New target `//src/unbound/animation:pack_shell` (`pack_shell.hpp`, `pack_shell.cpp`). Deps: `:thruster_mount`, `//unbound/common:{enum,fundamental_types,suit,units,vec3}`, `//unbound/modelling:{body_solid,frame_offset,suit}` (exactly what the code includes; the unused-deps gate decides). It must not depend on `:thruster_firing` (that target depends on it); it rebuilds a jet direction from `k_jet_directions` itself (`normalized(σ out, forward, up)`, the same expression as `thrusterJetDirection`).
- `//src/unbound/animation:thruster_firing` gains the dep `:pack_shell` (same package, no rule line).
- `//src/unbound/render:mount_mesh` gains `:surface_nets` and `//src/unbound/animation:pack_shell`. New rule line in `scripts/dependency_rules.txt` after `render:mount_mesh -> render:loft_mesh`: `render:mount_mesh -> render:surface_nets`, with a comment line `# The pack shell is meshed by surface nets (render/mount_mesh.hpp buildPackShellMesh).` (`render:mount_mesh -> animation` exists.)
- `//src/unbound/render:suit_mesh` uses `buildPackShellMesh` (edge `render:suit_mesh -> render:mount_mesh` exists).
- No change to physics, state, kinematics, net, app, shell; no config key, binding, wire or map format change. Mesh building stays at start-up; the clearance table stays built once per suit at start-up.

### Notation (used by the API sketch)

For a suit `s`:
- `P = suitGeometry(s).body_proportions`, `L = bodyLandmarks(P)`, `pods = suitThrusters(s)`, `R_i = pods[i].radius` in mm, `c_i` its centre (mm, body frame).
- `σ_i` the sign of `c_i.right`.
- **Chest orbs** are the `i` with `thrusterBone(pods[i]) == Bone::k_chest`; **chest mains** are the chest orbs whose role is one of `k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`.
- `t = k_pack_shell_mm`, `g = k_pack_orb_gap_mm`, `e = k_pack_carve_extra_mm`, `k_c = k_pack_clear_mm` (constants below).
- **Allowed jets** of orb `i`: the `k < k_jet_direction_count` whose bit is clear in `thrusterForbiddenMask(s, pods[i].role)`, with direction `d_ik = normalized(σ_i out, forward, up)` of `k_jet_directions[k]` (equals `thrusterJetDirection(k, pods[i].side)`).
- **Ray** `(i, k)`: the half line from `o_ik = c_i + d_ik * k_pod_outlet_depth_share * R_i` along `d_ik`.
- **Column radius** `ρc_i = k_pod_outlet_radius_share * R_i + k_thruster_exhaust_margin (mm) + e`; **flame radius** `ρf_i = k_pod_outlet_radius_share * R_i + e` (with `R_i` = 40: 26 and 21 mm).
- `smin_k(a, b) = min(a, b) - max(k - |a - b|, 0)^2 / (4 k)` (the polynomial smooth minimum `chestBaseOutsideMm` uses); a fold `smin_k(x_0, ..., x_n)` is left to right.
- `capsule(p; a, b, r)` = distance from `p` to segment `ab` minus `r`; `rbox(p; lo, hi, ρ)` = exact signed distance to the axis-aligned box `[lo, hi]` with edges rounded by `ρ` (the box shrunk by `ρ`, then grown by `ρ`).

### Constants (numbers and their sources)

In `unbound/modelling/suit/thruster_mount.hpp` (engineering choices, each with a Doxygen `\brief`):
- `k_pack_shell_mm = 8.0`: the shell's wall (cowl thickness above the cavity, boss margin), its overlap into neighbours and the smooth-union width. Engineering: about two armour plate thicknesses, thick enough to read at 3 m at 1280x720, thin enough that the spine-to-stow and cowl-to-stow gaps of D2 stay positive.
- `k_pack_orb_gap_mm = 3.0`: the visible gap between an orb and its cavity in a cowl (the orb swivels in place).
- `k_pack_carve_extra_mm = 1.0`: how much wider than the column (pack body) or the drawn flame (brackets) every cut is. The developer's "exactly the mm" for the flame groove.
- `k_pack_clear_mm = 5.0`: the brackets' clearance from the orb's silhouette and from the arm segments (the same 5 mm as `k_stow_gap` and `k_thruster_exhaust_margin`).

In `src/unbound/render/mount_mesh.hpp`:
- `k_pack_cell_mm = 6.0`: the surface-nets cell of the pack shell. Engineering: well below the thinnest feature (40 mm bracket posts, 8 mm walls get two to three cells across their rounding) and keeps the heavy's `k_backpack` base under `k_suit_mesh_vertex_max` (32000). If the heavy exceeds it, use 7.0 and report (stop condition 2).

Bracket radius: `k_thruster_stalk_radius_share * R_i` (20 mm), the stalks' radius, unchanged source.

### The solids

1. **Spine** `packSpinePart(s)`: `integratedPackPart(s)` with its bottom face lowered to `u_b = min(L.backpack_bottom, min over chest mains of c_i.up)`. The lowering `Δ = L.backpack_bottom - u_b` is rounded up to an even whole mm and applied as `a.up -= Δ/2`, `half_extents.up += Δ/2`; the top face, depth, `half_extents.right` and `taper_bottom_half_right` are unchanged. With `Δ = 0` (the medium) it is `integratedPackPart(s)`. The rear face stays `L.backpack_rear`, so every stow keeps its `k_stow_gap`.
2. **Cowl** of each chest main `i`, built for its right twin and mirrored: `rbox` with rounding `t/2` of
   - right `[c.r - (R + g + t), c.r + (R + g + t)]`;
   - forward `[c.f, S.a.forward]` (`S` the spine part: from the orb's centre plane forward to the spine's depth centre);
   - up `[c.u, min(c.u + R + g + t, suitGeometry(s).stow_floor_up)]`.
   It has no cowl when that up interval is shorter than `t`.
3. **Boss** of each `armSockets(s)` entry whose cup bottom `b = root + (0, k_socket_sink_mm, -k_socket_depth_share[0] j)` lies outside both the drawn `k_yoke` (`suitBody(s)`) and `integratedPackPart(s)` (the light's and medium's single root; the heavy's two roots get none). `j` is the socket's `joint_radius_mm` and `w = k_socket_radius_share[2] j + k_socket_radius_extra_mm[2] + t`. The boss is an `rbox` with rounding `t/2` of
   - right `[root.r - w, root.r + w]`;
   - forward `[root.f + k_socket_sink_mm - k_socket_radius_share[0] j - t, Y + t]`, with `Y = P.yoke_forward - P.yoke_half.forward - drawnInflation(k_yoke, P.inflation)` (the drawn yoke's back plane, so the boss is buried `t` into it);
   - up `[L.backpack_top, root.up - k_socket_depth_share[1] j]`.

   It covers the cup's bottom disk and fills the gap between the cup, the yoke and the spine's top. The root ball sits in the cup above it.
4. **Pack body**: `B(p) = max( smin_t(spine, cowls..., bosses...), max over chest orbs i of (R_i + g - |p - c_i|), max over chest orbs i and allowed jets k of (ρc_i - dist(p, ray_ik)) )`.
   - The terms, in order: the smooth union, every chest orb's cavity, and every allowed jet column cut away.
   - Fold order: spine, the cowls in pod order, the bosses in socket order.
   - Evaluated at `(|r|, f, u)`, so it is mirror-symmetric exactly.
5. **Bracket** of each `k_shoulder` orb `i` (`r_s = k_thruster_stalk_radius_share * R_i`):
   - `elbow = (σ_i x_e, c.f, c.u)` with `x_e = max(|c.r| - (R + r_s + k_c), x_arm)`;
   - `x_arm = max over armSockets entries with σ_i root.r > 0 of (|root.r| + a + r_s + k_c)`, where `a` is that arm's segment radius (`suitGeometry(s).arm.segment_radius` for the utility arm, `carriers.large_arm.segment_radius` for the large arm); `x_arm = 0` when there is none;
   - `foot = (σ_i (P.backpack_top_half_right - r_s), L.backpack_rear + 2 r_s, L.backpack_top - r_s)`, inside the spine near its top corner.

   Bracket solid: `max( smin_{r_s/2}(capsule(p; c_i, elbow, r_s), capsule(p; elbow, foot, r_s)), max over chest orbs j and allowed jets k of (ρf_j - dist(p, ray_jk)) )`. The level arm runs from the orb centre to the elbow, the post from the elbow to the foot, and every allowed jet's flame is cut away. The brackets solid is the `min` over the brackets, evaluated at `(|r|, f, u)`.
   - Light/medium: `x_e = |c.r| - 65` (the root is on the centre line).
   - Heavy: `x_e = 230 + 35 + 20 + 5 = 290`, 30 mm inboard of the orb's axis. The straight-down flame (20 mm at the outlet) runs through a 21 mm groove in the post.
6. **Shell** = `min(pack body, brackets)` (a hard union; the foot is buried in the spine).

Why the cuts never remove an allowed jet direction (D3):
- On every point of ray `(i, k)` the column term is `ρc_i`, so `B >= ρc_i = (column width + margin) + 1`. Every sample of `flameObstaclePart`'s rule along `d_ik` therefore clears the pack body.
- `thrusterClearanceCellRepresentative` evaluates every cell whose closure holds a jet direction exactly along it.
- So the pack changes only bits of cells between jet directions.

Cost bound for the implementation (free to choose, result must equal the definition):
- Only rays that come within their radius of the uncut ingredients' bounds need evaluating.
- `exhaustClearsPack` may skip samples outside `packShellBounds` grown by `f_k + margin`, as `flameObstaclePart` does.

### Drawing

- `buildPackShellMesh(s, chest_joint)`: surface nets of `packShellOutsideMm(s, ·)` over `packShellBounds(s)` grown by two cells on every side (rounded up to whole cells, centred on the bounds), cell `k_pack_cell_mm`, every vertex `k_primary`, in the chest bone's frame (the local `(x, y, z) = (right, up, forward)` convention of every suit mesh).
- `buildSuitMeshes`, `k_backpack` base, in this order:
  - `buildPackShellMesh(s, chest_joint)`;
  - for every pair `q` in table order whose orbs ride `k_chest` **and whose role is not `k_shoulder`**, the right then the left stalk (`buildTubeMesh`, unchanged);
  - `buildArmSocketMesh` of every socket (unchanged);
  - armour empty.

  The base layer is drawn in mesh mode with or without `--mesh-armor` (the pack is part of the suit, not armour). Mesh-mode debris draws the `k_backpack` base like any part. Body mode keeps skipping the pack part (`addSuitBody`, `addDebris` unchanged).
- `thrusterStalks` is unchanged (still one stalk per orb; `armor_fit` keep-outs read it).

### Public API sketch

`unbound/modelling/suit/thruster_mount.hpp` (add):

```cpp
/// \brief The pack shell's wall (mm): cowl thickness over an orb's cavity, boss margin round a
///   socket cup, the overlap into neighbouring solids and the smooth-union width of the pack body
///   (animation/pack_shell.hpp). Engineering.
inline constexpr double k_pack_shell_mm = 8.0;
/// \brief The gap (mm) between a chest orb's ball and its cavity in the pack body. Engineering.
inline constexpr double k_pack_orb_gap_mm = 3.0;
/// \brief How much wider (mm) than the exhaust column (pack body) or the drawn flame (brackets)
///   every cut through the pack is. Engineering.
inline constexpr double k_pack_carve_extra_mm = 1.0;
/// \brief The clearance (mm) a shoulder bracket keeps from its orb's silhouette and from an arm
///   segment beside it. Engineering.
inline constexpr double k_pack_clear_mm = 5.0;
```

`src/unbound/animation/pack_shell.hpp` (new; header comment: "The mesh-mode pack shell of a suit at rest in the body frame `(right, forward, up)`, mm, origin at the feet: a spine on the back, cowls over the chest mains, a boss under each exposed arm socket (together the pack body, a flame obstacle of `buildThrusterClearance`), and the brackets that carry the shoulder orbs (never obstacles). Every solid rides the chest bone. Pure; presentation only."):

```cpp
/// \brief The pack spine of `suit`: `integratedPackPart(suit)` with its bottom face lowered to
///   `u_b = min(L.backpack_bottom, min over the chest mains of their centre's up)` (`L =
///   bodyLandmarks(suitGeometry(suit).body_proportions)`; chest mains: orbs of
///   `suitThrusters(suit)` with `thrusterBone == Bone::k_chest` and a role `k_main_lower`,
///   `k_main_upper`, `k_main_lower_outer` or `k_main_rear`): with `Δ = L.backpack_bottom - u_b`
///   rounded up to an even whole millimetre, `a.up -= Δ / 2` and `half_extents.up += Δ / 2`; every
///   other field equal to `integratedPackPart(suit)`'s. So its top face, depth, rear face
///   (`L.backpack_rear`), top half width and bottom half width are the integrated pack's, and its
///   bottom face lies at or below every chest main's centre. Pure.
/// \pre `suit` valid.
[[nodiscard]] BodyPart packSpinePart(suit::SuitType suit);

/// \brief The bracket that carries shoulder orb `pod`: a level arm from `orb` (the orb centre) to
///   `elbow`, then a post from `elbow` to `foot`, both tubes of radius `radius_mm` (body frame,
///   mm, `(right, forward, up)`).
struct PackBracket {
    std::size_t pod = 0;
    std::array<double, 3> orb{};
    std::array<double, 3> elbow{};
    std::array<double, 3> foot{};
    double radius_mm = 0.0;
};

/// \brief One bracket per `k_shoulder` orb of `suitThrusters(suit)`, in that order. With `c` the
///   orb centre, `σ` the sign of `c.right`, `R` its radius, `r_s = k_thruster_stalk_radius_share *
///   R`, `P` the suit row's proportions and `L = bodyLandmarks(P)`: `pod` the orb's index, `orb =
///   c`, `radius_mm = r_s`, `elbow = (σ x_e, c.forward, c.up)` with `x_e = max(|c.right| - (R +
///   r_s + k_pack_clear_mm), x_arm)`, where `x_arm` is the largest `|root.right| + a + r_s +
///   k_pack_clear_mm` over the `armSockets(suit)` entries with `σ root.right > 0` (`a` that arm's
///   segment radius: `suitGeometry(suit).arm.segment_radius` for the first entry,
///   `carriers.large_arm.segment_radius` for the second), 0 when there is none; `foot = (σ
///   (P.backpack_top_half_right - r_s), L.backpack_rear + 2 r_s, L.backpack_top - r_s)`. So the
///   level arm leaves the orb straight inward at its height (a forbidden direction of the
///   `k_shoulder` field), the elbow stays at least `k_pack_clear_mm` beyond the orb's silhouette
///   where no arm root is on that side (light, medium) and at least `a + r_s + k_pack_clear_mm`
///   outboard of the arm root on that side (heavy), and the foot lies inside `packSpinePart`.
///   Mirror pairs give mirrored brackets (`right` negated, the rest equal). Pure.
/// \pre `suit` valid.
[[nodiscard]] std::vector<PackBracket> packBrackets(suit::SuitType suit);

/// \brief Signed value of the pack body of `suit` at body-frame point `(r, f, u)` (mm): negative
///   inside, positive outside, zero on the surface; a bound, not an exact distance, except on the
///   cut rays (below).
/// \pre `suit` valid.
/// \detail Evaluated at `(|r|, f, u)` (so `value(r) == value(-r)` exactly). With the notation of
///   PLAN-pack-shell §Notation (`t = k_pack_shell_mm`, `g = k_pack_orb_gap_mm`; chest orbs, chest
///   mains, allowed jets `d_ik`, rays from `o_ik = c_i + d_ik k_pod_outlet_depth_share R_i`,
///   `ρc_i = k_pod_outlet_radius_share R_i + k_thruster_exhaust_margin + k_pack_carve_extra_mm`):
///   `max(U, max_i (R_i + g - |p - c_i|), max_{i,k} (ρc_i - dist(p, ray_ik)))` over the chest orbs
///   `i` and their allowed jets `k` (bit clear in `thrusterForbiddenMask(suit, role_i)`), where `U`
///   is the left fold `smin_t` of: `bodyPartOutsideMm(packSpinePart(suit), p)`; per chest main in
///   pod order its cowl, the rounded box (rounding `t / 2`) right `[c.r - (R + g + t), c.r + (R +
///   g + t)]`, forward `[c.f, packSpinePart(suit).a.forward]`, up `[c.u, min(c.u + R + g + t,
///   suitGeometry(suit).stow_floor_up)]` (none when that up interval is shorter than `t`); per
///   `armSockets(suit)` entry whose cup bottom `root + (0, k_socket_sink_mm,
///   -k_socket_depth_share[0] j)` lies outside the drawn `k_yoke` and outside
///   `integratedPackPart(suit)`, its boss, the rounded box (rounding `t / 2`) right `[root.r - w,
///   root.r + w]` (`w = k_socket_radius_share[2] j + k_socket_radius_extra_mm[2] + t`), forward
///   `[root.f + k_socket_sink_mm - k_socket_radius_share[0] j - t, Y + t]` (`Y =
///   P.yoke_forward - P.yoke_half.forward - drawnInflation(k_yoke, P.inflation)`), up
///   `[L.backpack_top, root.up - k_socket_depth_share[1] j]`. Consequences the tests rely on:
///   every point at least 2 mm inside the drawn `k_backpack` part of `suitBody(suit)` is inside;
///   every point within `R_i + g` of a chest orb's centre is outside; on every ray of an allowed
///   jet of a chest orb the value is at least `ρc_i`; the cup bottom of every socket lies inside
///   the drawn `k_yoke`, `integratedPackPart(suit)` or this body; no point is inside unless it is
///   inside `packShellBounds(suit)`. Pure, deterministic.
[[nodiscard]] double packBodyOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief Signed value of the union of `packBrackets(suit)` at body-frame point `(r, f, u)` (mm):
///   negative inside, positive outside; a bound, not an exact distance.
/// \pre `suit` valid.
/// \detail Evaluated at `(|r|, f, u)`. Per bracket `b`: `max(smin_{b.radius_mm / 2}(capsule(p;
///   b.orb, b.elbow, b.radius_mm), capsule(p; b.elbow, b.foot, b.radius_mm)), max_{i,k} (ρf_i -
///   dist(p, ray_ik)))` over every chest orb `i` and its allowed jets `k` (`ρf_i =
///   k_pod_outlet_radius_share R_i + k_pack_carve_extra_mm`, one millimetre wider than the drawn
///   flame's outlet); the value is the minimum over the brackets (`+infinity` without brackets).
///   So no drawn flame along an allowed jet of a chest orb enters a bracket: on every such ray the
///   value is at least `ρf_i`. The elbow and the foot of every bracket are inside. Pure,
///   deterministic.
[[nodiscard]] double packBracketsOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief The drawn pack shell: `min(packBodyOutsideMm, packBracketsOutsideMm)` at `(r, f, u)`.
///   Pure. \pre `suit` valid.
[[nodiscard]] double packShellOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief An axis-aligned box in the body frame (mm): `low` <= `high` componentwise.
struct PackBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief Bounds of the uncut ingredients of the shell (spine, cowls, bosses, every bracket's two
///   tubes with their radius): no point outside it is inside `packShellOutsideMm`. Mirror
///   symmetric (`low[0] == -high[0]`). Pure. \pre `suit` valid.
[[nodiscard]] PackBounds packShellBounds(suit::SuitType suit);
```

`src/unbound/animation/thruster_firing.hpp` (add one function, change one contract):

```cpp
/// \brief Whether the exhaust of pod `index` of `suitThrusters(suit)` at rest along `exhaust`, of
///   length `length`, clears the pack body (animation/pack_shell.hpp): true iff every sample
///   `p_k` of `flameObstaclePart`'s rule (the same `a_k`, `p_k = c + exhaust *
///   (k_pod_outlet_depth_share r + a_k)`, `f_k = k_pod_outlet_radius_share r`) has
///   `packBodyOutsideMm(suit, p_k) >= f_k + k_thruster_clearance_margin_mm` (equality clears).
///   True for every allowed jet direction of every chest orb (the pack body is cut clear of
///   them), at any length. The implementation may skip samples outside `packShellBounds(suit)`
///   grown by `f_k + k_thruster_clearance_margin_mm`; the result is as if every sample were
///   tested. Pure, deterministic.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
[[nodiscard]] bool exhaustClearsPack(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

/// \brief The table of `suit`: `pods = suitThrusters(suit).size()`; bit `c` of `clear[i]` set iff
///   `exhaustClearsBody(suit, i, thrusterClearanceCellRepresentative(c), length)` and
///   `exhaustClearsPack(suit, i, thrusterClearanceCellRepresentative(c), length)`; entries at or
///   past `pods` have no bit set. So the table is the span overload's on `suitBody(suit)` and
///   `suitThrusters(suit)` with the pack body as one more obstacle: every bit set here is set
///   there, and for every orb, every cell whose representative is one of the orb's allowed jet
///   directions (`thrusterJetDirection(k, side)` with bit `k` clear in
///   `thrusterForbiddenMask(suit, role)`) has the span overload's bit exactly; only cells between
///   jet directions can lose a bit to the pack. (Rest of the existing text: lookups in tied cells,
///   mirror symmetry, built once per suit, deterministic.)
/// \pre `suit` valid; `length >= 0`.
[[nodiscard]] ThrusterClearance buildThrusterClearance(suit::SuitType suit, MilliMeterF64 length);
```

The span overload's Doxygen drops "The suit overload equals this with `suitBody(suit)` and `suitThrusters(suit)`, bit for bit" and says instead "The suit overload adds the pack body as an obstacle (see there)."
`thruster_mount.hpp`'s header comment changes "Mounts ... are never obstacles of the firing rule" to "Stalks and sockets are never obstacles of the firing rule; the pack body is (animation/pack_shell.hpp)".
`armSocketOutsideMm`'s Doxygen drops the "7.1 and 12.5 mm outside the pack, measured" clause and the `\todo ISSUE 26-10-11-03` link, and says: "on every suit the cup bottom lies inside the drawn `k_yoke`, `integratedPackPart(suit)` or the pack body (`packBodyOutsideMm`; the boss holds the light's and the medium's)".

`src/unbound/render/mount_mesh.hpp` (add):

```cpp
/// \brief The surface-nets cell edge (mm) of the pack shell mesh. Engineering: below the thinnest
///   feature, keeps the heavy's `k_backpack` base under `k_suit_mesh_vertex_max`.
inline constexpr double k_pack_cell_mm = 6.0;

/// \brief The pack shell of `suit` in the frame of the chest bone (rest joint `chest_joint`):
///   local `(x, y, z) = (right, up, forward)` of the body-frame point minus `chest_joint`, mm.
///   Surface nets (`buildSurfaceNets`) of `packShellOutsideMm(suit, ·)` over
///   `packShellBounds(suit)` grown by two cells on every side (rounded up to whole cells, centred
///   on the bounds), cell `k_pack_cell_mm`; every vertex `k_primary`, no `k_emissive` or
///   `k_secondary` vertex. Closed (every boundary corner of the grid is outside), non-empty,
///   deterministic; every vertex lies within one cell of the shell's zero set
///   (`|packShellOutsideMm| <= k_pack_cell_mm` at the vertex moved back to the body frame); unit
///   normals; at most `k_suit_mesh_vertex_max` vertices.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildPackShellMesh(suit::SuitType suit, FrameOffsetMm chest_joint);
```

`src/unbound/render/suit_mesh.hpp`, `buildSuitMeshes` Doxygen, the `k_backpack` bullet becomes:
"`k_backpack` (`M = thrusterStalks(suit)`, in the chest bone's frame): base `buildPackShellMesh(suit, chest_joint)` (render/mount_mesh.hpp, the pack shell: spine, cowls, socket boss, shoulder brackets), then, for every pair `q` in table order whose orbs ride `k_chest` and whose role is not `k_shoulder` (the brackets carry those), the right orb's then the left orb's stalk `buildTubeMesh(from, to, radius_mm)` (no emissive vertices), then `buildArmSocketMesh` of every `armSockets(suit)` entry; armour empty."
The clause "`k_backpack` has no envelope" stays. The sentence on smooth meshes adds "the pack shell". The `k_secondary`/`k_emissive` sentence stays true (the shell is `k_primary`).

## Acceptance criteria

- A1 Constants, `animation:pack_shell` and the two `thruster_firing` changes exist as sketched. `bazel build //...` is green and no edge outside the stated ones is added (dependency-graph check green, one new rule line).
- A2 For every suit, every chest orb and every allowed jet `k`, `exhaustClearsPack(suit, i, thrusterJetDirection(k, side), L)` is true for `L` = 0 and 3000 mm (the 3D backend's `render::k_thruster_flame_length_mm` is checked in `tests/render_sim`; an `animation` test must not include render).
- A3 For every suit, `buildThrusterClearance(suit, L)` is a subset of the span overload on `suitBody`/`suitThrusters`, and equal to it on every cell whose representative is an allowed jet direction of that orb (all 26-grid directions, so straight down for every main, shoulder and waist orb that allows it).
- A4 `StraightDownFiresEveryBottomMainExactlyAlongItAtRest` passes unchanged. No existing test that asserts a firing outcome along a jet direction changes its expectation.
- A5 Brackets: one per shoulder orb, by the rule.
  - Light and medium: `|orb.right| - |elbow.right| = R + r_s + k_pack_clear_mm`.
  - Heavy: `|elbow.right| = |root.right| + segment_radius + r_s + k_pack_clear_mm`, and `|elbow.right| < |orb.right|`.
  - The drawn shell's value is at least the flame radius plus `k_pack_carve_extra_mm` on every allowed-jet ray of every chest orb, so the heavy's straight-down shoulder flame passes through the post's groove.
- A6 On every suit, no stow solid of `armLayoutStows(suit)` (every stowable weapon, both slots) grown by `k_stow_gap - 1 mm` meets the pack shell (checked by sign on sampled points).
- A7 On every suit, every socket's cup bottom lies inside the drawn `k_yoke`, `integratedPackPart` or the pack body. The socket-burial test asserts it on all three suits. Issue 26-10-11-03 is deleted with its links (`thruster_mount.hpp` `\todo`, the test comment).
- A8 Mesh mode:
  - The `k_backpack` base is the pack shell, then the non-shoulder chest stalks, then the sockets.
  - At most `k_suit_mesh_vertex_max` vertices on every suit; the shell is all `k_primary`.
  - Body mode and the 2D view are unchanged.
  - First person draws no pack (`k_first_person_arms` scope unchanged).
- A9 No sim or layout change:
  - The kernel hash is unchanged, and the suit_geometry, thruster placement, tube and stow tests pass unmodified.
  - `git diff main -- unbound/` touches only `unbound/modelling/suit/thruster_mount.hpp`.
- A10 Measured, logged with `[measured]`, never asserted (one test target, see Test contract):
  - per suit and role, how many table bits the pack removes;
  - the minimum `packShellOutsideMm` minus segment radius over the resting utility arm (and the heavy's large arm), the hanging arm guns, the arm-gun ready paths (`tau` 0, 0.1, ..., 1 at pitch 0) and the free tube rest ends;
  - the wall time of `buildSuitMeshes(s)` and of `buildThrusterClearance(s, k_thruster_flame_length_mm)` per suit.
- A11 `tools/scene_viewer/scenes/pack_shell_a_views.sh` exists (Playtest §1 settings). `deep_plates_f_pack_bare.sh` is deleted, and item (b) of issue 26-10-12-03 with it.
- A12 Issue 26-10-05-01 (b): the clauses "mesh-mode pack shell inside out (...)" and "pack ... mm past armour reach (... moving)" are deleted (the solid they measured no longer exists). Every touched header's Doxygen describes the code as it is (no plan names).
- A13 Gates: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check`, `scripts/dependency-graph.sh --check` green.
- A14 Art: the art critic sees the pack shots (A11) at 1280x720. Blockers are a pack floating off the back, a stow or orb inside the shell, a flame drawn through the pack body, or holes or slivers that read as broken geometry. One fix round is allowed (see Stop conditions).

## Test contract

Never test: the constants' values, the orientation table's numbers, `k_pack_cell_mm`, vertex counts other than the bound, exact SDF values off the stated relations, timing.
Promise relations, not literals: "elbow 65 mm inboard" is `R + r_s + k_pack_clear_mm`, read from the headers.

`packSpinePart(suit)`:
- All three suits.
- Its top face, rear face (`a.forward - half_extents.forward == L.backpack_rear`), front face, `half_extents.right` and `taper_bottom_half_right` equal `integratedPackPart(suit)`'s.
- The bottom face (`a.up - half_extents.up`) is at or below `L.backpack_bottom` and at or below every chest main's centre up, and less than 2 mm below the smaller of the two.
- Medium boundary class: `Δ == 0` when no chest main lies below the pack bottom. The test derives this from the rows; it does not hard-code the suit.

`packBrackets(suit)`:
- Count equals the number of `k_shoulder` orbs (light 2, medium 2, heavy 2 by the role table: derive from `thrusterRoles`), in pod order, `pod` indices match.
- Mirror pairs mirrored; `orb == centre`, `radius_mm == k_thruster_stalk_radius_share * R`.
- `elbow.forward == orb.forward`, `elbow.up == orb.up`; `|elbow.right| < |orb.right|`.
- Elbow rule both branches: on suits with no side-root, the orb-silhouette relation; on a suit with a socket root on the orb's side, the arm relation (both computed from the public geometry).
- Foot relation from `bodyLandmarks`; the foot lies inside `packSpinePart(suit)` (`bodyPartOutsideMm < 0`).

`packBodyOutsideMm`:
- Classes:
  - (a) Points sampled at least 2 mm inside the drawn `k_backpack` part are inside.
  - (b) Points sampled on spheres of radius `R + g - 0.5` around every chest orb are outside.
  - (c) Points on every allowed-jet ray of every chest orb (from the outlet, every 10 mm to 3 m) have a value `>= ρc - 1e-9`.
  - (d) Mirror: `value(r) == value(-r)` exactly, on a sample grid.
  - (e) Points outside `packShellBounds` (grid just beyond each face) are outside.
  - (f) The cup bottom of every socket is inside the drawn `k_yoke`, `integratedPackPart` or the pack body (A7).
  - (g) Stows: points sampled on every face of every stow solid of `armLayoutStows(suit)` grown by `k_stow_gap - 1` are outside the shell (A6). Use `weaponBoxOutsideMm`/the stow solids from the public headers.
- Boundary: a point exactly on a ray's outlet.
- All three suits.

`packBracketsOutsideMm`:
- Elbow and foot inside.
- Every allowed-jet ray of every chest orb has a value `>= ρf - 1e-9`.
- Mirror.
- The heavy's straight-down shoulder ray passes within `elbow` reach (the groove class: the value on that ray stays `>= ρf` although the uncut post comes within `ρf` of the ray). The test computes the uncut capsule distance to show the class is exercised, and skips it with a message on a suit where it is not.

`packShellOutsideMm`:
- Equals `min` of the two at sample points.
- Points outside the bounds are outside.

`packShellBounds`:
- `low <= high`; mirror symmetric.
- Contains the spine part's box, every bracket's elbow and foot.

`exhaustClearsPack`:
- (a) True for every chest orb and every allowed jet, two lengths (0 and 3000 mm). Length 0 samples only the outlet.
- (b) False for a main orb along `(0, 1, 0)` (straight forward, into the spine; a forbidden direction is fine as input, there is no precondition on the field).
- (c) True for every foot orb along straight down (far from the pack).
- Precondition violations (non-unit exhaust, index out of range) are undefined; do not test.

`buildThrusterClearance(suit, length)`:
- Subset of the span overload.
- Equality on every cell whose representative is an allowed jet direction of that orb (A3).
- Deterministic (two calls equal).
- Mirror relation of the existing contract still holds.
- Replace the existing "suit overload equals span overload bit for bit" test with these.

`buildPackShellMesh(suit, chest_joint)`:
- Non-empty, every vertex `k_primary`.
- Every vertex within `k_pack_cell_mm` of the zero set (moved to the body frame by `chest_joint`).
- Unit normals, at most `k_suit_mesh_vertex_max` vertices.
- Positive enclosed volume (counter-clockwise from outside).
- Deterministic.
- All suits.

`buildSuitMeshes(suit)`, `k_backpack` part:
- The base starts with exactly `buildPackShellMesh(suit, chest_joint)`'s vertices (same order).
- Then the stalk tubes of the non-shoulder chest pairs, then the sockets.
- No vertex `k_emissive`; armour empty.
- Total within `k_suit_mesh_vertex_max`.
- Left/right mirror rules unchanged elsewhere.

Smoke scenario (extend `tests/render_sim/suit_mesh_step_world_test.cc`, one test per suit):
- Step a world with one agent of the suit at rest and pose it as the renderer does.
- Build the `SuitMeshTable` path the 3D backend uses (`buildSuitMeshes`).
- Check that the `k_backpack` draw of `suitMeshDraws(..., SuitMeshScope::k_whole, true)` carries more vertices than its stalks and sockets alone.
- With `buildThrusterClearance(suit, render::k_thruster_flame_length_mm)` and the rest check pose, a straight-down wanted exhaust fires every `k_main_lower` orb exactly along it (the existing coverage test's rule, on the pack-aware table).

Measured logs (A10), one coder-owned test file `tests/render_sim/pack_shell_measure_test.cc` (it needs render's `buildSuitMeshes` and animation's poses, which only `tests/render_sim` may combine; `[measured]` lines, no assertion beyond "it ran"):
- The bits the pack removes per suit and role.
- Arm clearances: resting utility arm via `armPose` on `armLayoutState(suit, 0)` with `armLayoutMotion(0)`; the heavy's `largeArmPose`; `armLayoutHang` per `armGunSet` gun; `armLayoutReady` at `tau` 0..1 step 0.1, pitch 0; each moved into the rest body frame through `armLayoutTorso(suit, 0)`'s chest bone.
- Tube rest ends (`tubeArm` rest_end, both slots and sides).
- `buildSuitMeshes` and `buildThrusterClearance` wall times.

The tester treats these as logs, not contract.

## Playtest steps

The orchestrator files these as P-REN steps.

1. Pack shape, each suit (light, medium, heavy), 1280x720.
   - Run `tools/scene_viewer/scenes/pack_shell_a_views.sh`, which loops over the suits and these views, at `--suit-model mesh --weapons melee,none,none,none,none,none --at 100 --size 1280x720`:
     - free body-frame cameras `--camera free --camera-frame body`: back `--camera-at 0,-2500,1300 --look-at 0,0,1300`; side `--camera-at 2500,-300,1300 --look-at 0,-300,1300`; three-quarter back `--camera-at 1800,-1800,1800 --look-at 0,-200,1300`;
     - the same three again with the suit's default loadout (`--weapons` omitted).
   - Then the model tab: `./play --configure`, model tab, each suit, default loadout, the back and side presets.
   - Correct:
     - one smooth team-colour shell on the back with no gap to the body, C-shaped from the side;
     - a boss under the arm socket at the top (light/medium);
     - a thin spine where the guns lie, the guns just behind it;
     - cowls half-covering the main orbs at the lower edge, the orbs visibly in their cavities;
     - each shoulder orb on an L-bracket from the pack's top corner (light/medium elbow beside the orb, heavy elbow just outboard of the arm root with a groove under the orb).
   - Wrong: the pack floating off the back; a stowed gun inside the shell; an orb inside a cowl; a bracket through the helmet or an arm at rest; holes or thin slivers.
   - Over-corrected: a thick slab or coffin pack, cowls hiding the orbs, brackets as thick as the arm.
2. Flames, each suit, `./play --host` on the testbed map, mesh mode (default), third person (`bind_toggle_view`, Z).
   - Jet straight up from standing, jet forward, back and sideways in the air.
   - Correct: every orb that lit before still lights (compare with `main` on the same inputs); no flame visibly passes through the spine, cowls or boss; the heavy's straight-down shoulder flame runs through the groove in its bracket.
   - Wrong: a main or shoulder orb dark on straight-up jet; a flame through the pack body.
3. Weapon switch, medium and heavy (`./play --host`, testbed, default loadout, weapon slots 1-4), third person.
   - Correct: guns leave and return to the stows without passing through the pack; tubes leave from the spine's sides.
   - Wrong: a gun or tube through the spine, a cowl or a bracket.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Constants in `unbound/modelling/suit/thruster_mount.hpp`. Builds alone.
2. `src/unbound/animation/pack_shell.{hpp,cpp}` and its `cc_library` in `src/unbound/animation/BUILD.bazel`. No user yet. A coder smoke test `pack_shell_smoke_test` checks the stated consequences (a)-(c) on one suit so the step is not dead code.
3. `thruster_firing`:
   - add `exhaustClearsPack` and the `:pack_shell` dep;
   - change the suit overload of `buildThrusterClearance`; update both Doxygen blocks;
   - in the same commit, replace the bit-for-bit test in `thruster_firing_test.cc` with the subset/equality relation;
   - run `//src/unbound/animation/...` and `//src/unbound/render:entity_effects_test`, `//tests/render_sim/...`.

   If a test asserting a firing outcome along a jet direction fails, stop (stop condition 1).
4. `render:mount_mesh`: `k_pack_cell_mm`, `buildPackShellMesh`, deps `:surface_nets` and `//src/unbound/animation:pack_shell`, the rule line in `scripts/dependency_rules.txt`. `scripts/dependency-graph.sh --check` green.
5. `render:suit_mesh`: the `k_backpack` base per §Drawing, its Doxygen, the expectations in `suit_mesh_test.cc` and `suit_mesh_step_world_test.cc` that pin the old base (stalks of every chest pair). Vertex bound checked (stop condition 2).
6. Socket burial asserted on all suits in `thruster_mount_test.cc` (the test may use `packBodyOutsideMm`; add the `:pack_shell` test dep). Delete `docs/issues/low-26-10-11-03-arm-socket-outside-pack.md` and its links; `armSocketOutsideMm` and header comment wording. Trim 26-10-05-01 (b) (A12).
7. `tests/render_sim/pack_shell_measure_test.cc` (A10, a `cc_test` in `tests/render_sim/BUILD.bazel` like its neighbours) and the smoke scenario.
8. `tools/scene_viewer/scenes/pack_shell_a_views.sh` (house style of the other scene scripts: usage comment with Correct/Wrong, output under `/tmp/unbound_sv/pack_shell/`), delete `deep_plates_f_pack_bare.sh`, remove item (b) from issue 26-10-12-03. Shoot the shots for the art critic.
9. Gates (A13).

Parallel: disjoint from PLAN-add-visibility (nameplates, `RenderAgent::info`). Both touch nothing in common except possibly `entity_effects_test.cc` if step 3 needs an expectation change there; rebase on whichever lands first. Not parallel with any plan that edits `thruster_firing`, `suit_mesh` or `mount_mesh`.

Stop conditions (stop, commit WIP, report to the orchestrator):
1. A3 or A4 fails: a jet-direction cell loses a bit, or a firing outcome along a jet direction changes. This is a construction bug or a wrong reading of the table. Do not tune around it.
2. The heavy's `k_backpack` base exceeds `k_suit_mesh_vertex_max` at `k_pack_cell_mm = 7.0`, or `buildSuitMeshes` of one suit takes over 1.0 s, or `buildThrusterClearance` of one suit over 0.5 s, on the dev machine. Report the measured numbers.
3. A6 fails (a stow meets the shell), or a tube base (`tubeArm(...).base`) lies inside a cowl. The rules above are wrong for a row; report the suit, solid and depth.
4. The art critic blocks after the one fix round.

## Open questions

None.

## Out of scope / follow-ups

- **Small-thruster plan** (`docs/backlog/small-thruster-update.md`): foot pods moved in with a triangular cut in the foot armour, thicker shoes on medium/heavy, every main fires straight down, the light's down-firing defect. A3 guarantees this plan removes no jet direction, so that plan starts from today's fields.
- **Armour re-plan** (replaces PLAN-armor-refit): tester pass on `armor_fit`/`DrapedChevron`, re-measured mail gaps on the plain undersuit, light harness and breast patch, medium mail and single chevron stack, heavy plates later. Its straps and mail now end at this spine.
- Stows closer to the back ("practically zero depth"): needs a thinner pack box, which moves stows, tube rows and the mains (D2 froze them).
- Main-orb stalks and the heavy's waist stalks inside cowls or brackets; swivel yokes.
- The heavy's large-arm and utility-arm ready paths against the brackets (measured here, A10).
- Issue 26-10-12-02 (a) (stowed disc box reads as a slab) is untouched; re-judge it with the pack drawn.
- Body-mode pack (D4).
- Parked branches unrelated to this plan (`worktree-agent-a5221ce7ec4ba9cdf` pack-mounts WIP, `worktree-agent-aafe7bf045ed5da98`, `worktree-agent-a2aa7e849b5fbe2c9`) hold nothing reusable; deleting them is the developer's call (modelling-chain run log O1).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`pack_shell` does not include `thruster_firing`).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim, state or wire change; kernel hash unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
