# PLAN-pack-mounts: the pack merged into the torso, every thruster orb mounted (pans, struts, rotating Y-yokes, bosses), arm sockets, and the light's harness, without ever blocking a flame

Status: superseded by docs/plans/PLAN-compact-pods.md (2026-10-06, developer-approved re-plan, segment 3). Was: blocked (2026-10-06, orchestrator D25: stop conditions 1 and 4 at step 2 -- the mount axis free cone of >= 30 deg (Q3) does not exist on the step-2 thruster fields for any pod; heavy/medium ankle boss longer than 2r. Needs a planner/developer redesign, options in the run log O13. WIP kept on branch worktree-agent-a5221ce7ec4ba9cdf in .claude/worktrees/agent-a5221ce7ec4ba9cdf (steps 1-2, tools/thruster_mount, pictures /tmp/unbound_sv/pack-mounts/r1/free_cones/).)
High pair: yes (a new flame-clearance model for static and moving mount solids, a deterministic search tool whose output is pasted into the suit data, and mesh changes on three bones; any error silently puts armour into flames the step 2 promises keep clear)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 4: Revisit the high model", item 4b (plan 3 of 4 of step 4; after PLAN-anatomy-mesh and PLAN-utility-arm-mesh, before PLAN-armor-refit)
Concept sources:
- `csvs/unbound - armors - public summary.csv` row ",general,""build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere""" (the pack is armour, the thrusters are built in).
- The same file, row ",style,""thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail.""" (the orbs and their glow are unchanged; mounts never cover a firing outlet).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, quoted (4b, the parts this plan delivers):
- "meshes where they are now, adapted to new shape and sizes BUT"
- "- backpacks are integrated into the suit/armor as one mesh, no gap."
- "- houseing of the thrusters must be re-meshed to allow the range of motion. For the main thrusters it could be almost only a pan in the armor, for the shoulder/waist thrusters, we need a support struct/straight arm that goes from the backpack's edges (lower mid sides) to the pod positions and provides a pan (for the blocked fireing positons and potentially the y-yoke to explain the swivel, but that should also rotate with the orb (as if the y's stem would be able to rotate)"
- "- light: chevron straps go to the breast belt and back to the backpack (H-form). Straps seemlesly integrate into the backpack"
- The medium scale mail and chevron items and the heavy plates are PLAN-armor-refit's and later.

Inherits PLAN-anatomy-mesh S1 to S6 and P1 to P5, and PLAN-utility-arm-mesh U1, U2 and M1 to M4. Steps 1 to 3 are done and frozen: orb positions, roles, forbidden sets, the fire rule, the clearance table, the pack box, the arm layout. This plan changes none of them.

## Developer decisions (planning sessions 2026-10-05)

- S3 The ankle orbs get a pan only, with no strut. Where the pan cannot reach its shin it gets a short solid boss (Design §Mounts), which is not a strut.
- S4 Each shoulder and hip strut starts on the pack's side edge at the point nearest its orb.
- K1 The light's breast belt is the crossbar of the H, and it also wraps round both flanks into the pack's sides. The two straps run from the belt up over the shoulders and down the back into the pack's top.
- K2 The integrated pack is armour: team colour (`k_primary`), blended smoothly into the torso. The pack's dorsal ridge is dropped here; PLAN-armor-refit decides whether to lay it again.
- K3 If an orb has no room for its pan or yoke (Design §Flame safety), the coder stops and reports the measured free cone per orb with pictures. The developer decides.

Planner decisions (engineering):
- Q1 **The step 2 promises must hold unchanged; mounts must not change a single firing.** No clearance bit, no strict-field result and no coverage result may change, in any mode. Mounts are mesh-mode geometry only (mid stays free orbs, S2), and they are kept out of every flame the fire rule can produce, not added as obstacles. Proven in Design §Flame safety.
- Q2 **Rigid mounts are checked in their bone's rest frame.** Every mount rides the bone of the orb it holds: `k_chest` for mains, shoulder and hip orbs; the shin for ankle orbs. The pack and the drawn body the step 2 checks use are rigid in the same frames.
- Q3 **The yoke is checked as it moves.** Its fork always lies in the plane through the orb's centre spanned by the strut axis `s` and the pivot axis `p ⊥ s, p ⊥ a`. So the only part of it a flame along the orb's axis `a` can meet is the region on `s` (the stem and the fork's apex). That is a cone condition around `s`, proven per orb by sampling.
- Q4 **Pan sizes come from a deterministic tool**, `tools/thruster_mount`, as orb positions did in PLAN-thruster-layout. The tool finds the largest pan per orb pair that keeps every flame clear and the result is pasted into `k_thruster_mount_rows`; tests verify the pasted rows. The check is too slow for start-up, about 4·10⁸ distance evaluations per suit.
- Q5 **One smooth torso surface for the pack, then overlap-joined mounts.**
  - The chest base mesh becomes the smooth union of the PLAN-anatomy-mesh chest undersuit and the pack, so there is no gap.
  - The pack's front is pushed 1 mm into the core chest. In mid it sits on the drawn back, a half-inflation outside the slimmer high undersuit.
  - Pans, struts, bosses and arm sockets are exact lofts appended to the pack slot's base mesh, their ends buried in the pack. Surface nets cannot resolve 6 to 10 mm shells at an affordable cell.

## Goal

The high-detail suit's thrusters stop being free-floating balls. Each orb now sits:
- in a pan of armour (mains and ankles);
- or in a pan on a strut from the pack, held by a Y-yoke whose stem turns with the orb (shoulder and hip).

The pack becomes part of the armour with no gap, the arm roots get sockets on it, and the light suit gets its harness. The step 2 promise that every allowed flame is clear, and every firing the step 2 rule produces, stay exactly as they are.

## Scope

- In:
  - Mount data (`thruster_mount.hpp`, the pasted pan rows) and the mount model (`animation:thruster_mount`): axes, anchors, pans, connectors, yokes, sockets, the flame-safety checks.
  - The tool `tools/thruster_mount` and the pasted rows.
  - The chest base as the smooth union of undersuit and pack, in armour tone where the pack dominates.
  - The pack slot's base as the mounts and arm sockets. The ankle pans and bosses appended to the shin base.
  - Yoke meshes, drawn per orb in mesh mode with the dynamic frame.
  - The light's back straps into the pack top and the belt's wrap into the pack sides (armour layer of `k_chest`).
  - Mounts against stows, hanging guns and settled drawn guns and arms: asserted. Mid-draw and human arms: measured.
  - Scene scripts `mounts_a` to `mounts_d` and the art round.
- Out (do not add):
  - Any orb position, role, forbidden set, cone, the fire rule, the clearance table, the pack box (`BodyProportions` pack fields), the arm layout, stows, guns.
  - Anything in mid or capsule mode (orbs stay free there).
  - The medium and heavy scale mail and chevrons, the dorsal ridge (PLAN-armor-refit).
  - Heavy plates. Small and medium carrier pairs (step 5).

## Current state

Read the merged code; names below are as the step 2 and 3 plans and PLAN-anatomy-mesh and PLAN-utility-arm-mesh define them.

- `unbound/modelling/suit/thruster.hpp`, `suit_geometry.hpp`:
  - `ThrusterRole {k_main_lower, k_main_upper, k_main_lower_outer, k_main_upper_outer, k_shoulder, k_hip, k_ankle_outer, k_ankle_inner}`;
  - `ThrusterGeometry {center, radius, side, role}`, `suitThrusters(suit)` (left/right pairs, entry `2q` left, `2q + 1` right), `thrusterBone` (ankles: their shin; every other role: `k_chest`);
  - `k_max_thruster_pairs = 8`; `k_pod_outlet_radius_share` 0.6, `k_pod_outlet_depth_share` 0.55.
- `unbound/modelling/suit/thruster_field.hpp`: `thrusterForbiddenMask(role)`, `thrusterJetDirection(k, side)`, the runtime `thrusterForbidden(role, side, b)` (within `k_thruster_forbidden_cone` 20° of a forbidden grid direction).
- `src/unbound/animation/thruster_firing.hpp/.cpp`:
  - `isThrusterObstacle`, `flameObstaclePart(parts, center, radius, exhaust, length)` (samples `a_k = min(10 k, length)`, flame radius `thrusterFlameRadiusMm(r, a_k, length)`, margin `k_thruster_clearance_margin_mm`), `flameClearsOrb`;
  - `buildThrusterClearance`, `thrusterClearanceCell`, `thrusterClearanceCellRepresentative(c)`, `thrusterFieldViolations`, `suitThrusterFieldViolations(suit, length)` (asserted empty, PLAN-thruster-layout B2, at the 3000 mm flame length the table is built with), `thrusterFiring`.
  - The exhaust test clears the full-inflation envelope (`envelopePart`, PLAN-mannequin-skeleton fix round 3).
- `:thruster_clearance` (`thruster_clearance.hpp`): the 13-per-edge cube-face cells and `ThrusterClearance::clear` per pod, held per suit in `SuitMeshTable::clearance`.
- `src/unbound/render/entity_effects.hpp/.cpp`: `thrusterPodPoses` (posed centres, bone axes, axis and firing per pod), `addThrusters` (one `buildThrusterOrb` mesh per pod in every mode).
- The pack: `k_backpack` part, a rounded tapered box on `k_chest`, never inflated (`backpack_bottom_up`, `backpack_bottom_half_right`, `backpack_top_half_right`, `backpack_half_forward`, `backpack_rounding`; `bodyLandmarks` `backpack_forward`, `backpack_rear`, `backpack_bottom`, `backpack_top`, `waist_back`), `backpackHalfRightAt`.
- Arm roots: `suitGeometry(t).arm.root` on the pack's top rear edge; the heavy's large arm root its mirror. Joint radius `segment_radius * k_arm_elbow_joint_radius_scale`.
- Arm and gun sampling: `animation:arm_layout` (`ArmLayout`, `armGunSet`, its solids and sampling, the hang and the settled drawn poses at `k_arm_layout_pitches`); the stow solids it uses.
- PLAN-anatomy-mesh:
  - `buildSuitMeshes` returns `SuitPartMeshes {base, armor}`; `undersuitOutsideMm`; `k_chest` base is the anatomy undersuit;
  - `k_backpack` base is today's cushion and front face, armour the dorsal ridge;
  - `k_chest` armour holds the light's straps and breast band (top runs, front runs, `strap_band_rows` rows of `n_c` columns on the front of the ellipse of half axes `hx'`, `hz'`; Doxygen of `buildSuitMeshes`).
- PLAN-utility-arm-mesh: the arm root is a dark ball; M4 hands the socket to this plan.
- STATUS "Gimballed thruster pods", the thruster-orbs and thruster-layout sections. ISSUES "Thruster-housings leftovers" (the deleted housings' taste notes), "Plate-second-pass leftovers" (c) (strap whiskers at the neck base).

## Design

### Frames and names

- Every mount is defined in the body frame at rest, `(right, forward, up)`, and drawn on its orb's bone (Q2).
- For pod `i`: `c` is its centre, `r` its radius, `σ` its side (`+1` right, `−1` left), `t = armorLayout(suit).plate_thickness`. A left pod's mount is the `mirroredAcrossRight` of its right twin's.
- `L` = the flame length of the clearance table (3000 mm, PLAN-thruster-layout B2), `m = k_thruster_clearance_margin_mm`.

### Mount kinds

- `k_yoked`: `k_shoulder`, `k_hip`. Pan, strut and Y-yoke.
- `k_pan_only`: the four main roles and both ankle roles. Pan, plus a boss where the pan does not reach its host.

### Axis and anchor per pod

- Host: the pack part for `k_yoked` and the mains; the drawn shin of the pod's side for the ankles.
- `k_yoked` anchor (S4):
  - `E_σ` is the pack's side edge, the segment from `(σ backpack_bottom_half_right, L.backpack_forward, L.backpack_bottom)` to `(σ backpack_top_half_right, L.backpack_forward, L.backpack_top)`;
  - `P` is the point of `E_σ` nearest `c`;
  - the anchor is `A = P − σ (w_s, 0, 0)`, buried one strut radius in the pack.
- `k_pan_only` anchor: `A = c − s (d + 2)`, where:
  - `d = bodyPartOutsideMm(host, c)` (positive: the centre is outside its host; static_asserted per pod);
  - `s = −∇` of `bodyPartOutsideMm(host, ·)` at `c` (central difference, step 0.5 mm, normalised).

  So `A` lies 2 mm inside the host on the nearest-point direction, which is exact because the host distances are exact Euclidean.
- Axis `s = unit(A − c)` for both kinds: from the orb toward its support.

### Shapes (per pod; all numbers engineering, knobs in Design §Tuning knobs)

- Gaps: `g1 = 3`, fork tube radius `w_f = 3`, `g2 = 3` (mm).
- Fork radius `R_f = r + g1 + w_f` (`k_yoked` only).
- Pan inner radius `R_p = r + g1 + 2 w_f + g2` (`k_yoked`) or `r + 6` (`k_pan_only`).
- **Pan:** the spherical shell zone `{x : R_p <= |x − c| <= R_p + t, angle(x − c, s) <= β}`.
  - `β` is the pod's pasted `pan_deg`.
  - Tones: `k_primary` shell, `k_emissive` rim face (the annulus at angle `β`; the glowing lip).
- **Connector:**
  - `k_yoked`, the strut: a tube of radius `w_s = r · 2 / 5` from `A` to the fork apex `c + s (R_f + w_f)`, through the pan (the overlap is hidden inside). Its last `R_p + t − R_f − w_f` inside the pan is the yoke's stem.
  - `k_pan_only`, the boss: only when `|A − c| > R_p + t − 2`, a tube of radius `w_b = r / 2` from `c + s (R_p + t / 2)` to `A`.
  - Both `k_primary`.
- **Yoke** (`k_yoked`, moving):
  - The fork is the half-ring of radius `R_f`, tube radius `w_f`, `{c + R_f (cos θ p + sin θ s) : θ ∈ [0, π]}`, plus two pivot balls of radius `3 w_f / 2` at `c ± R_f p`. Tone `k_undersuit`.
  - `p` follows the orb's posed axis `a`: `p = unit(cross(s, a))`. When `|cross(s, a)| < sin 5°`, `p = unit(cross(s, u_b))` with `u_b` the bone's `up`, or its `right` when `s` is within 5° of it.
  - The fork is rigid in the frame `(right = p, forward = s, up = cross(p, s))` about `c`.
- **Arm socket** (each arm root `R` on the pack: the utility arm, and on the heavy the large arm too):
  - With `j` the arm's joint radius, a closed loft about the chest's up axis through `R`, circles at `up − R.up` = `−1.1 j` (radius `0.6 j`), `−0.65 j` (radius `0.85 j`), `−0.3 j` (radius `0.954 j + 3`).
  - A cup under the root ball, `k_primary`, its bottom inside the pack (static_asserted).

### Pan sizes (Q4)

- `k_thruster_mount_rows[suit].pan_deg[q]` is per right-twin pair `q`, whole degrees, pasted from `tools/thruster_mount`.
- Each value is the largest `β ∈ [k_pan_min_deg, k_pan_max_deg] = [30, 90]` for which that pair's mounts (and the whole suit's, with the others at their found values, iterated to a fixed point in pair order) pass Design §Flame safety.
- No `β >= 30` passes for some pair: stop condition (K3).

### Flame safety (Q1, Q3)

Firing directions of pod `i`, `F_i`: for each clearance cell `c` with `clear[i]` set, the cell's representative and its four corner directions (in pod `i`'s bone frame), each dropped when `thrusterForbidden(role_i, side_i, ·)`.

- **Static check**, `thrusterMountStaticViolations(suit, rows)`:
  - for every pod `i` and `d ∈ F_i`, the flame samples of `flameObstaclePart`'s rule (`p_k`, `f_k`, margin `m`, length `L`);
  - must keep `outside >= f_k + m` from every static mount solid of every pod and from the chest base solid `chestBaseOutsideMm` (below);
  - a mount on another bone than pod `i`'s (ankle mounts against chest pods, chest mounts against ankle pods) is checked in the rest pose as the step 2 strict fields are;
  - also from each other pod's yoke bound, the ball of radius `R_f + 3 w_f / 2` about its centre.
  - One entry `(pod, direction index, mount owner, mount part)` per hit.
- **Yoke check**, `thrusterYokeViolations(suit)`: for every `k_yoked` pod `i` and `d ∈ F_i`, the yoke posed for `a = d` must keep `>= f_k + m` from every flame sample of `d`.
- Both must be empty for the pasted rows: A2.
- Consequence: the clearance table, `suitThrusterFieldViolations` and every `thrusterFiring` result are unchanged by construction. The tests assert them unchanged anyway: A3.

### Chest base (Q5, K2)

- `integratedPackPart(suit)`: the pack part with its front face moved forward by `drawnInflation(k_chest, inflation) + 1` mm; centre and `half_extents.forward` adjusted, the back face fixed.
- `chestBaseOutsideMm = smin(undersuitOutsideMm(chest), bodyPartOutsideMm(integratedPackPart), k_pack_blend)`, with `k_pack_blend = drawnInflation(k_chest, inflation)` (engineering: a fillet as deep as the half inflation).
- Mesh: surface nets over the union of the drawn chest's and the pack's bounds grown by two cells, cell `min(undersuitCellMm(chest), mannequinCellMm(pack part))`.
- Vertex tone: `k_primary` where the pack term is the smaller of the two arguments of `smin` at the vertex, else `k_undersuit`.
- The chest's anatomy contract of PLAN-anatomy-mesh A3 becomes: chest base ⊆ drawn chest ∪ integrated pack ∪ the fillet, with the fillet within `k_pack_blend / 4` of both.

### Pack slot and shin bases

- `k_backpack` base: the appended pan, connector and socket lofts of every chest-riding pod and arm root, right twin then left per pair, then the sockets. Every connector start (`A`) and every socket bottom lies inside the integrated pack.
- `k_shin` base: PLAN-anatomy-mesh's undersuit with that side's ankle pans and bosses appended.
- Today's cushion, front face and dorsal ridge are deleted (K2).

### Light harness (K1; armour layer of `k_chest`, light only: `strap_band_rows > 0`)

Today's top runs, front runs and band rows stay. Added after them:
- **Back runs**, one per side:
  - surface chevrons down the back at `x = ±x_s` on the inscribed ellipse's back point `z = −e hz'`, pointing down (`normal` the ellipse's there);
  - chevron `k`'s tip at `y = hy − A.scale_length − k p_s`, `k = 0, 1, …`;
  - the last is the first whose tip lies inside the integrated pack (buried; "seamlessly integrate").
- **Belt wrap:**
  - each band row continues past its outermost front column, column by column, along the same ellipse at the same arc spacing, around the flank toward the back;
  - each wrap column's `normal` is the ellipse's at its tip;
  - the row ends at the first column whose tip lies inside the integrated pack.
- Lips as the existing runs: all but the first chevron of each run `k_emissive`.
- Containment: every harness vertex lies inside `envelopePart(chest)` (within 0.5 mm) or inside the integrated pack, so flames clear it (the exhaust test clears the envelope).
- The static check includes the harness anyway.

### Arms, stows and guns against mounts

- Asserted, rest frame, using `animation:arm_layout`'s solids and sampling: no stow solid, no hanging gun of `armGunSet` (both sides on the heavy) and no settled drawn arm-gun pose or weapon-arm segment at `k_arm_layout_pitches` meets a static mount solid. The rail claws and the arm's own root socket are exempt (they hold the gun and the root).
- Measured and logged by the test, not asserted: the same over the ready (`k_arm_ready_pitches` × τ = ¼, ½, ¾), the item arm's keyframes, the human arms of the PLAN-mannequin-skeleton held set. The worst depth per suit goes into the run log and ISSUES at merge.

### Draw path

- `addThrusters`, `k_mesh` only: after each orb, its yoke (`k_yoked` pods) via `addRigidMesh(yoke_mesh[s][pair], c_posed, p, cross(p, s), s, suitMeshPalette(...), glowForAlpha(k_glow_suit_seam, 1))`.
  - `s` and the fallback axes are carried by the pod's bone.
  - `a` is the pod's drawn axis from `thrusterPodPoses` (firing or dark-following alike).
- `SuitMeshTable` gains `yoke_mesh[s][q]` (`std::optional<std::size_t>`, empty for `k_pan_only` pairs).
- Orbs, flames and mid/capsule draws are unchanged.

### Dependency edges

- `unbound/modelling/suit/thruster_mount.hpp` inside `//unbound/modelling:suit` (data: `ThrusterMountKind`, `thrusterMountKind`, `ThrusterMountRow`, `k_thruster_mount_rows`, constants).
- New `animation:thruster_mount` (`src/unbound/animation/thruster_mount.hpp/.cpp`) → `//unbound/modelling:suit`, `//unbound/modelling:body_solid`, `//unbound/modelling:anatomy` (for `undersuitOutsideMm`), `animation:thruster_firing`, `:thruster_clearance`, `animation:arm_layout` (test-only if only tests sample arms; else the target).
- New `render:mount_mesh` → `render:entity_vertex`, `render:suit_mesh` (lofts), `render:surface_nets`, `animation:thruster_mount`. `render:suit_mesh` → `render:mount_mesh` (chest, pack slot, shin bases). `render:entity_effects` → `render:mount_mesh` (yokes).
- `tools/thruster_mount` (binary + library, as `tools/thruster_layout`).
- Run `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check`.

### Tuning knobs (art round; log every move; every move re-runs the tool and the checks)

- `g1`, `w_f`, `g2` within [2, 6] mm.
- `w_s` share 2/5 within [1/4, 1/2]; `w_b` share 1/2 within [1/3, 2/3].
- The pan-only gap 6 within [3, 10].
- `k_pan_max_deg` within [60, 120].
- The socket radii shares ±15 %.
- `k_pack_blend` within [½, 1] × `drawnInflation`.

### Scene shots (art critic; 720p only; `--suit-model mesh`; output `/tmp/unbound_sv/mounts/<script>/`)

| Script | What | Settings |
|---|---|---|
| `mounts_a_back.sh` | Pack merged in, pans, struts, yokes, sockets; per suit, back, side and three-quarter back | as `mannequin_a_lineup.sh` with `--camera back` and `side`, `--distance 3000`, no guns; once with `--mesh-armor off` |
| `mounts_b_firing.sh` | Yokes turning with firing and dark orbs: jet up, down, forward, back, left, right per suit | as `thruster_orbs_a_fields.sh` (PLAN-thruster-orbs), mesh |
| `mounts_c_harness.sh` | The light's H and belt wrap into the pack | light, front, side, back, `--distance 1500` |
| `mounts_d_arms.sh` | Hanging and drawn arm guns over the mounts | as `arm_layout_a_hang.sh` and `arm_layout_b_fire.sh`, mesh |

### Public API sketch

```cpp
// unbound/modelling/suit/thruster_mount.hpp  (inside //unbound/modelling:suit)

/// \brief How an orb is mounted in mesh mode: `k_yoked` (pan, strut from the pack, Y-yoke) or
///   `k_pan_only` (pan, and a boss where the pan does not reach its host).
enum class ThrusterMountKind : U8 { k_yoked, k_pan_only };

/// \brief `k_yoked` for `k_shoulder` and `k_hip`; `k_pan_only` for every other role.
[[nodiscard]] constexpr ThrusterMountKind thrusterMountKind(ThrusterRole role);

inline constexpr U8 k_pan_min_deg = 30;
inline constexpr U8 k_pan_max_deg = 90;

/// \brief A suit's pasted pan sizes: `pan_deg[q]` the pan angular radius (whole degrees) of right
///   twin pair `q` (and its mirror), `tools/thruster_mount`'s output. Entries past the suit's pair
///   count are 0. Static_asserted: every used entry in `[k_pan_min_deg, k_pan_max_deg]`.
struct ThrusterMountRow { std::array<U8, k_max_thruster_pairs> pan_deg; };
inline constexpr std::array<ThrusterMountRow, k_suit_count> k_thruster_mount_rows{/* pasted */};

// src/unbound/animation/thruster_mount.hpp  (target animation:thruster_mount)

/// \brief One orb's mount at rest in the body frame (mm): the axis `s` (unit, from the orb
///   toward its support), the anchor `A` (inside its host), the pan (`pan_inner`, `pan_thickness`,
///   `pan_deg`), the connector (from `connector_start` to `connector_end`, radius
///   `connector_radius`; absent for a pan-only orb whose pan reaches its host), and for a `k_yoked`
///   orb the fork radius and tube radius.
struct ThrusterMount {
    ThrusterMountKind kind; std::size_t pod;
    std::array<double, 3> center, axis, anchor;
    double pan_inner_mm, pan_thickness_mm, pan_deg;
    std::optional<std::array<std::array<double, 3>, 2>> connector; double connector_radius_mm;
    double fork_radius_mm, fork_tube_mm;
};

/// \brief The mounts of every pod of `suitThrusters(suit)`, in pod order, per PLAN-pack-mounts
///   Design §Axis and anchor, §Shapes, with pan sizes from `rows` (default
///   `k_thruster_mount_rows[suit]`).
/// \detail Contracts: `axis` unit; `anchor` strictly inside its host (the pack part for chest
///   orbs, the drawn shin of the pod's side for ankle orbs); a `k_yoked` anchor lies within
///   `connector_radius` of the pack's side edge `E_σ` at the point of `E_σ` nearest the centre; a
///   pan-only anchor lies 2 mm inside the host along the host's nearest-point direction (within
///   1e-3); a left pod's mount is the right twin's mirrored across `right == 0`. Pure,
///   deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit);
[[nodiscard]] std::vector<ThrusterMount> thrusterMounts(suit::SuitType suit,
                                                        ThrusterMountRow const& rows);

/// \brief How far body-frame point `(r, f, u)` lies outside the static solids of `mount` (pan and
///   connector; the yoke is not static). Negative inside. Exact distance for the tube; the pan's
///   value is the exact distance to the spherical shell zone. Pure. \pre `mount` from
///   `thrusterMounts`.
[[nodiscard]] double mountOutsideMm(ThrusterMount const& mount, double r, double f, double u);

/// \brief The pivot axis of a yoke for orb axis `orb_axis`: `unit(cross(axis, orb_axis))`; when
///   that cross product is shorter than `sin 5 deg`, `unit(cross(axis, bone_up))`, or
///   `unit(cross(axis, bone_right))` when `axis` is within 5 degrees of `bone_up`. Unit and
///   orthogonal to `axis` in every case. Pure.
/// \pre `axis`, `orb_axis`, `bone_up`, `bone_right` unit; `bone_up ⊥ bone_right`.
[[nodiscard]] Vec3<double> yokePivotAxis(Vec3<double> const& axis, Vec3<double> const& orb_axis,
                                         Vec3<double> const& bone_up,
                                         Vec3<double> const& bone_right);

/// \brief The suit's integrated pack: the pack part with its front face moved forward by
///   `drawnInflation(k_chest, inflation) + 1` mm, back face fixed. \pre `suit` valid.
[[nodiscard]] BodyPart integratedPackPart(suit::SuitType suit);

/// \brief The mesh-mode chest-and-pack solid: `smin(undersuitOutsideMm(chest), bodyPartOutsideMm(
///   integratedPackPart), k)`, `k = drawnInflation(k_chest, inflation)`. Negative inside. Every
///   point inside the integrated pack or the chest undersuit is inside (`<= 0`). Pure.
/// \pre `suit` valid.
[[nodiscard]] double chestBaseOutsideMm(suit::SuitType suit, double r, double f, double u);

/// \brief One flame meeting a mount: firing pod, the index of its firing direction in `F_i`
///   (Design §Flame safety, in cell order, representative then corners), the pod whose mount is
///   met (or the chest base, `owner == npos`), and which part (`k_pan`, `k_connector`, `k_yoke`,
///   `k_socket`, `k_chest_base`, `k_harness`).
struct MountFlameViolation { std::size_t pod; std::size_t direction; std::size_t owner;
                             MountPart part; };

/// \brief Every flame of every pod along its firing directions `F_i` that comes within
///   `f_k + k_thruster_clearance_margin_mm` of a static mount solid, the chest base, the
///   harness or another pod's yoke bound (Design §Flame safety), at rest, flame length `length`.
///   Sorted. Pure, deterministic. \pre `suit` valid; `length > 0`.
[[nodiscard]] std::vector<MountFlameViolation> thrusterMountStaticViolations(
    suit::SuitType suit, ThrusterMountRow const& rows, Length length);

/// \brief Every `k_yoked` pod and firing direction `d` of `F_i` for which the yoke posed for orb
///   axis `d` comes within `f_k + k_thruster_clearance_margin_mm` of a flame sample along `d`.
///   Sorted. Pure. \pre as above.
[[nodiscard]] std::vector<MountFlameViolation> thrusterYokeViolations(suit::SuitType suit,
                                                                     Length length);

// src/unbound/render/mount_mesh.hpp  (target render:mount_mesh)

/// \brief The pan of `mount` in its bone's rest frame (the usual local `(x, y, z) = (right, up,
///   forward)` minus the bone's rest joint): the shell zone as a closed loft (outer and inner
///   spherical surfaces, the rim annulus), `k_primary` except the rim annulus `k_emissive`. Every
///   vertex lies within 1e-3 mm of the zone. \pre `mount` from `thrusterMounts`.
[[nodiscard]] EntityMeshData buildPanMesh(ThrusterMount const& mount, FrameOffsetMm bone_joint);

/// \brief A closed `k_primary` tube loft of `radius_mm` from `from` to `to` (body frame) in the bone
///   frame of `bone_joint`, with flat caps; every vertex within `radius_mm` (1e-3) of the segment.
/// \pre `from != to`; `radius_mm > 0`.
[[nodiscard]] EntityMeshData buildTubeMesh(std::array<double, 3> from, std::array<double, 3> to,
                                           double radius_mm, FrameOffsetMm bone_joint);

/// \brief The yoke of a `k_yoked` `mount` in its own frame (origin the orb centre, `x` = right =
///   the pivot axis, `z` = forward = the mount axis, `y` = up = `cross(x, z)` as the draw frame's
///   `up = cross(right, forward)`): the half-ring `{R_f (cos θ x + sin θ z)}`, `θ ∈ [0, π]`, as a tube of radius
///   `fork_tube_mm`, and two pivot balls of radius `1.5 fork_tube_mm` at `±R_f x`; `k_undersuit`.
///   Every vertex within `fork_tube_mm` (balls: `1.5 fork_tube_mm`) of that arc. \pre `k_yoked`.
[[nodiscard]] EntityMeshData buildYokeMesh(ThrusterMount const& mount);

/// \brief The arm socket under root `root` (body frame) for joint radius `joint_radius_mm`, in the
///   chest bone's rest frame: the closed loft of Design §Shapes, `k_primary`. \pre radius > 0.
[[nodiscard]] EntityMeshData buildArmSocketMesh(std::array<double, 3> root, double joint_radius_mm,
                                                FrameOffsetMm chest_joint);

// buildSuitMeshes (render/suit_mesh.hpp) contract changes:
//   k_chest base: surface nets of chestBaseOutsideMm, tones by smin dominance (Design §Chest base);
//   k_backpack base: pans, connectors (chest pods), sockets, appended in the documented order;
//   k_backpack armour: empty (ridge dropped, K2);
//   k_shin base: undersuit plus that side's ankle pans and bosses;
//   k_chest armour (light): plus the back runs and the belt wrap (Design §Light harness).
// SuitMeshTable: + std::array<std::array<std::optional<std::size_t>, k_max_thruster_pairs>,
//   k_suits> yoke_mesh;
// addThrusters (k_mesh): + the yoke per k_yoked pod on (origin c, right p, up cross(p, s),
//   forward s), p = yokePivotAxis(s_posed, axis_posed, bone_up, bone_right).

// tools/thruster_mount: `thruster_mount [--suit light|medium|heavy|all]` prints, per suit, the
//   pasted-form row `{pan_deg...}` and, per pair, the free cone (the largest β passing), or the
//   failing pair with its violations when no β >= k_pan_min_deg passes. Deterministic.
```

## Acceptance criteria

Each holds for every suit unless stated otherwise.

- A1 `thrusterMounts` follows its Doxygen. Every pod has a pan; `k_yoked` pods have a strut from the pack side edge (S4) and a yoke; ankle pods have no strut (S3).
- A2 `thrusterMountStaticViolations(suit, k_thruster_mount_rows[suit], L)` and `thrusterYokeViolations(suit, L)` are empty. Every pasted `pan_deg` is in `[k_pan_min_deg, k_pan_max_deg]` and equals `tools/thruster_mount`'s output.
- A3 Unchanged: `SuitMeshTable::clearance` bit for bit, `suitThrusterFieldViolations` (empty), PLAN-thruster-layout's coverage assertion, and `thrusterFiring` on its existing tests. No step 2 or 3 test is edited.
- A4 The chest base is one surface with no gap between pack and torso (lattice: every point between the integrated pack's front face and the undersuit, inside the pack's footprint, is inside `chestBaseOutsideMm`). The pack region is `k_primary`. No cushion, front face or ridge remains.
- A5 Every connector start and socket bottom lies inside the integrated pack. Every ankle pan or boss meets its drawn shin.
- A6 Light: back runs end buried in the pack; every belt row wraps to a column buried in the pack; every harness vertex is inside the envelope or the pack.
- A7 Mounts against stows, hanging guns and settled drawn arm guns and weapon-arm segments: no contact (Design §Arms). The measured set is logged.
- A8 Mesh mode draws each `k_yoked` orb's yoke with `yokePivotAxis`. Mid and capsule draws are unchanged. No sim value changes; `k_kernel_identity_hash` unchanged.
- A9 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` pass; the four scene scripts write 720p shots.

## Test contract

Never pin a pasted `pan_deg`, a gap, a radius share or a vertex count. Pin the documented rules and relations.

- `thrusterMountKind`: every role.
- `thrusterMounts`, per suit:
  - count = pods, order and kinds;
  - mirror symmetry;
  - `axis` unit and pointing at `anchor`;
  - anchors inside their hosts;
  - the `k_yoked` anchor rule (nearest point of `E_σ`, then inward);
  - the pan-only anchor rule (2 mm inside along the nearest-point direction, compared with a brute-force nearest point on the host at 1 mm resolution, within 2 mm);
  - a connector exists exactly as documented.
- `mountOutsideMm`: classes inside shell, on the inner and outer sphere (0 within 1e-9), past the rim angle, inside the tube, on the tube surface, far outside. Mirror invariance.
- `yokePivotAxis`:
  - unit and orthogonal to `axis` for: a generic `orb_axis`; `orb_axis` = `±axis` (fallback); `axis` = `bone_up` (second fallback).
  - Continuous in `orb_axis` away from the 5° fallback cone.
- `integratedPackPart` / `chestBaseOutsideMm`:
  - the back face is unchanged and the front moved by the documented amount;
  - points inside either term are inside;
  - the A4 gap lattice.
- `thrusterMountStaticViolations` / `thrusterYokeViolations`:
  - empty for the pasted rows (A2);
  - non-empty, naming that pair, for a row with one pair's `pan_deg` set one degree past the free cone the tool library reports for it (only for pairs whose free cone is below `k_pan_max_deg`, so the search stopped on a violation, not on the cap);
  - sorted; deterministic.
  - May be `size = "large"`.
- A3: the clearance table equals one rebuilt in the test; `suitThrusterFieldViolations` and the coverage test pass untouched.
- Tool: running the library on every suit reproduces `k_thruster_mount_rows`.
- `buildPanMesh`, `buildTubeMesh`, `buildYokeMesh`, `buildArmSocketMesh`: closed; tones as documented; every vertex within its documented solid (1e-3).
- `buildSuitMeshes` contract changes as listed: chest tones by dominance (a vertex well inside the pack's region is `k_primary`, one on the front of the chest `k_undersuit`); the pack slot's content and order; shins carry their pans; the light harness counts and burial (A6).
- A7: the asserted set empty; the measured set logged, only finite asserted.
- Draw: with a `SuitMeshTable` of made-up indices, the mesh-mode yoke draws for a standing jetting agent use frames with `forward` = the posed mount axis and `right` = `yokePivotAxis` of the drawn orb axis (exposed through a pure helper `thrusterYokeDraws(...)` mirroring `armMeshDraws`).
- Smoke (stepWorld): one agent per suit jets in the 26 directions and lands; every frame's yoke draws are finite and orthonormal.
- Must not be tested: pasted angles as numbers, gaps, shares, mesh counts, colours beyond the tone mapping.

## Playtest steps

Settings: `./play --host`, `testbed`, Esc → graphics → `suit_model = mesh`, third person (Z), side view (X); Light, Medium, Heavy in turn. 1280×720.

1. Standing, orbit behind each suit.
   - Correct:
     - The pack is one piece with the back armour (team colour), no gap, with dark-cupped sockets under the arm roots.
     - Each main orb sits in an armour pan under or beside the pack.
     - Each shoulder (and heavy hip) orb hangs on a strut from the pack's side edge, in a pan, held by a dark Y-fork.
     - Ankle orbs sit in pans on the shins.
     - The light wears an H: straps over the shoulders to the belt, the belt round the flanks into the pack sides, the straps down the back into the pack's top.
   - Wrong: floating pans or struts; a strut entering a shoulder; a visible gap between pack and back; harness ends hanging in the air.
2. Jet in every direction (WASD, space, crouch combinations) and look around.
   - Correct: every orb turns freely; the Y-forks turn with them; no flame ever passes through a pan, strut, fork, socket or the pack; the same orbs fire as in body mode.
   - Wrong: a flame entering armour; a fork snapping around while its orb fires (a snap of a dark orb pointing at its strut is accepted).
3. Draw and stow the arm gun at full up, level and full down (heavy: both arms).
   - Correct: guns and arms pass the struts and pans without touching them when settled; brief contact mid-draw is a known, measured item.
4. Switch to `suit_model = body`: free orbs as before, identical firing.

## Sequencing

1. **Data and model (green).** `thruster_mount.hpp` with a provisional row (`k_pan_min_deg` everywhere); `animation:thruster_mount` (`thrusterMounts`, `mountOutsideMm`, `yokePivotAxis`, `integratedPackPart`, `chestBaseOutsideMm`, the two violation functions); tests that do not depend on the pasted values.
2. **Tool and rows (green).** `tools/thruster_mount` (library + binary, tests); run it; paste `k_thruster_mount_rows`; A2 and the tool-reproduction test. A failing pair is stop condition (1).
3. **Meshes (green).** `render:mount_mesh` builders; `buildSuitMeshes` chest, pack slot and shin bases; cushion, front face and ridge deleted; tests.
4. **Harness (green).** Back runs and belt wrap; A6 tests.
5. **Yokes drawn (green).** `yoke_mesh` upload, `thrusterYokeDraws`, `addThrusters` mesh branch; smoke.
6. **Arms vs mounts (green).** A7 asserted and measured tests.
7. **Scene scripts and art round.** Knobs only; every knob move re-runs step 2.

Runs after PLAN-utility-arm-mesh. Cannot run in parallel with any plan touching `render/suit_mesh*`, `render/entity_effects*`, `render/renderer3d_impl.cpp`, `src/unbound/animation/thruster_*`, `unbound/modelling/suit/thruster*` or `armor.hpp`.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
- (1) K3: some pair has no `β >= k_pan_min_deg`, or a yoke fails at every knob value. Report per pod the free cone, the blocking flames and pictures from `mounts_a`/`mounts_b`.
- (2) A3 breaks: any clearance bit, strict field or coverage result changes.
- (3) A7's asserted set cannot be made empty with the knobs.
- (4) A pan-only orb's boss would have to be longer than `2 r` (it would be a strut, against S3).

## Out of scope / follow-ups

- PLAN-armor-refit: medium and heavy scale mail with no gaps, single-stack chevrons, every armour vertex inside the envelope, the dorsal ridge decision (K2), and the remaining plates on the new torso and pack.
- A fillet between pans or struts and the pack (here they are overlap-joined).
- Mid-detail mounts (S2).
- Mid-draw arm and gun contact with mounts, if the measured values matter in play.

## Open questions

None (developer approved 2026-10-05).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering gaps and shares as knobs; pasted pan sizes from the tool; `k_pan_min_deg`/`max` as planner bounds; the 3000 mm flame length and margin from step 2).
- [x] No new dependency edge violates MAP.md (animation → modelling; render → animation and modelling; tools → anything).
- [x] Simulation invariants hold: no sim change; firing is presentation and unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
