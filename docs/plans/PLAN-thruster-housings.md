# PLAN-thruster-housings: pods ride the drawn torso, and every pod gets a housing

Status: ready
High pair: yes (a new mesher, a changed clearance rule whose tables every pod's firing depends on, and the art critic as judge of "seamless")
Backlog source: none; developer request in the planning session 2026-10-03, quoted: "investigate the thruster pod placement: they seem to be not fixed to the frame, if you look third person and move the agent, they are not attached (like the backpack). Further, they shall all get a mesh housing (no chevrons, just a pure embedding (feet, bottom/main) or a pure holder (shoulder)) that carries them and seamlessly integrates with the suit"
Concept sources: `csvs/unbound - armors - public summary.csv` rows "thrusters / general: build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere", "thrusters / style: thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The thruster pods drift against the pack in third person: the body is posed from the aim's heading, the pods from the look yaw. Pods must move rigidly with the torso they are mounted on. Second, the pods stop looking glued on. Mains and boot pods sit half sunk in a recessed housing. Shoulder pods hang in a gimbal yoke. Every housing reaches into the suit part it is mounted on, matching the CSV's "build into armor". Housings are solid: a flame never starts inside one, and a flame axis never passes through one.

## Scope

- In:
  1. Attachment fix. `addThrusters` poses the pods on the torso of the `WeaponAim` that `addSuitBody` gets for the same agent. A new pure function `thrusterPodPoses` carries that decision.
  2. Housing solid. A signed-distance description of every pod's housing: embedded collars for `k_main`, `k_boot_shin`, `k_boot_ankle`, and yokes for `k_shoulder`, `k_shoulder_top`, `k_shoulder_flank`. The mains of a suit fuse into one pan.
  3. Clearance. `exhaustClearsBody` uses each pod's own-housing limit in place of the cup limit, and treats every housing as an obstacle on the flame axis. The clearance tables are rebuilt from that.
  4. Mesh. A deterministic surface-nets mesher. `buildThrusterHousing(suit, bone)` replaces `buildThrusterSockets`. Housings use the armour tone, and the orb's ball uses the undersuit tone. The shin armour notch shrinks to the housing collar.
- Out (non-goals, follow-ups):
  - No change to pod positions, counts, radii (`derivedThrusters`), idle axes, `thrusterAim`'s rule, `k_thruster_fire_cone`, flames, backfire, or any sim state. No kernel hash change.
  - No chevrons, plates or glow lines on housings, and no fillet into the mount (a hard crease where the housing enters the pack or shin is accepted).
  - Idle glow of the cut-outs (ISSUES "Plate-second-pass leftovers", taste item) is not part of this plan.
  - 2D backend: untouched (it poses at zero motion and has no pods).
  - Repositioning shoulder pods to clear the yoke's forward boss from chest or upper-arm geometry: if the art critic flags it, it becomes a follow-up, not a fix round.

## Current state

- `src/unbound/render/entity_effects.hpp/.cpp` `addThrusters(..., double view_yaw_rad, ..., BodyMotion const& motion, SuitModel, SuitMeshTable const&)` builds `torsoSkeletonPose(state, forward(view_yaw_rad), motion)`.
  `addSuitBody` poses the body, pack included (`bodyPartBones(k_backpack)` is `k_chest`), from `posedBodyPartPoses(state, aim, now, motion)`, which uses `torsoSkeletonPose(state, aim.frame, motion)`.
- `src/unbound/render/renderer3d_impl.cpp` (around lines 1336 and 1396): remote agents pass `atan2(remote_aim.frame)`, which is consistent with the body. The ego in first or third person passes `s.look_heading_yaw`; only the side view passes `atan2(ego_aim.frame)`.
  In third person the crosshair point is picked on the camera ray, and `weaponAim`'s frame is `normalize(target - eye)` ("third person: the mount follows the target direction, not the camera", `physics/weapon_pose.hpp`). So the body's heading and the pods' heading differ, and the gap changes as the agent moves. This is the reported bug.
  It is already on record as ISSUES "Body-motion leftovers" (f) ("`addThrusters` takes its heading from `view_yaw` while the body uses the aim's heading"), and in "Ski-board-visuals leftovers" (g) ("Viewer: front/side/open_side cameras draw pods on a torso turned 90°").
- Pods: `unbound/modelling/suit/suit_geometry.hpp` `derivedThrusters`, `thrusterBone` (pack pods `k_chest`; boot pods `k_left_shin`/`k_right_shin`), `ThrusterLayout`. Pod radius: light 35, medium 40, heavy 45 mm. Mains' centre spacing: `2r` (light, medium) and `4r/3` (heavy, alternating raised at the pack rear). Pod counts: light 4, medium 8, heavy 16.
- Orb and cup: `unbound/modelling/suit/thruster.hpp` holds `k_pod_outlet_radius_share` 0.6, `k_pod_outlet_depth_share` 0.55, and `k_pod_cup_inner_share` 1.05, `k_pod_cup_outer_share` 1.2, `k_pod_cup_half_angle` 45°.
  `src/unbound/render/suit_mesh.hpp` has `buildThrusterPod` (ball tone `k_primary`), `thrusterPodOutlet`, `buildThrusterSockets(suit, bone)`, and `podKeepOuts` (radius `2r`, the shin tube's notch).
  `renderer3d_impl.cpp` `buildSuitMeshUpload` fills `SuitMeshTable::socket_mesh[s][j]` for bones `{k_chest, k_left_shin, k_right_shin}`.
- Firing: `src/unbound/animation/thruster_firing.hpp/.cpp` (target `:thruster_firing`) holds `thrusterIdleAxis`, `exhaustClearsBody` (own-cup limit `45° + asin(0.6/1.05)` from `-idle`; other pods are spheres of `1.2 r'`), `buildThrusterClearance` and `thrusterAim`. The tables are built once per suit in `buildSuitMeshUpload`.
- STATUS: the suit-model paragraph ("Since PLAN-plate-redesign-second-pass ... pods are orbs with a glowing cut-out in socket cups") and "Gimballed thruster pods". PLAYTEST §GT, §GX.

## Design

### Decisions (developer, 2026-10-03)

- D1 Embedding depth: the orb's centre lies on the housing's lip plane, so half the ball shows.
- D2 Shoulder holder: a gimbal yoke, a U whose two arms hold the orb by bosses fore and aft.
- D3 Housings block: they are obstacles in the clearance check, and the firing range is whatever the geometry allows. No exception list.
- D4 An embedded pod's whole outlet disc stays in front of its lip plane, so its exhaust may tilt at most `atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share)` ≈ 42.5° off the housing axis. With the 60° aim cone the mains still fire for any wanted exhaust from straight down to about 12° above horizontal; they just tilt less than today.
- D5 The mains fuse into one housing (the pan). Every housing is a signed-distance solid meshed by surface nets. One technique serves the pan, the boot nacelles and the yokes.
- D6 (planner, engineering) Other housings are tested on the flame axis only, as the pod's own mount already is (PLAN-thruster-pods D7: "a flame may brush its own mount's armour"). A wide flame may brush a neighbour's lip, but never starts inside a housing and never has its axis inside one.
- D7 (planner, engineering) Tones: housings use `k_primary` (the armour colour, as plates do). The orb's ball moves to `k_undersuit`, so the orb reads as a part held by the housing. This closes the taste item "cups and orbs share a tone".

### Part A: the attachment fix (render only)

- `thrusterPodPoses` (new, `render/entity_effects.hpp`, pure) does everything `addThrusters` decides today: torso, demand, per-pod centre, axis and firing. The difference is that the torso is `torsoSkeletonPose(state, aim.frame, motion)`.
- `addThrusters` replaces `double view_yaw_rad` with `unbound::WeaponAim const& aim` and draws from `thrusterPodPoses`.
- `renderer3d_impl.cpp`: remote agents pass `remote_aim`; the ego passes `ego_aim` in every view mode. Delete `remote_yaw` and `ego_thruster_yaw`.

### Part B: the housing solid (`src/unbound/animation/thruster_housing.hpp` + `.cpp`, added to the existing `:thruster_firing` target)

The solid is defined in the body frame at rest. With `idle = thrusterIdleAxis(role, side)`, every bone's rest axes are the body frame's.

For pod `i` with centre `c`, radius `r` and `n = thrusterIdleAxis(role, side)`:

- Recess ball: `Q_i = { |p - c| < k_housing_recess_share * r }`.
- Embedded roles (`k_main`, `k_boot_shin`, `k_boot_ankle`), housing axis `h = n`:
  - Collar: the capped cylinder about the line `c + t h` of radius `k_housing_collar_share * r`, for `t` in `[-k_housing_collar_depth_share * r, 0]`.
  - Bridge: only when `o = thrusterOutsideOf(M, c) > 0`, where `M` is the `suitBody(suit)` part on the pod's bone (`bodyPartBones(kind, side).bone == thrusterBone(pod)`) with the smallest `thrusterOutsideOf(part, c)`.
    It is a capsule of radius `k_housing_bridge_share * r` from `c` to `q`. `q` is the point of `M`'s core closest to `c` (its segment for a capsule or cylinder, its centre point for a sphere or box), but no deeper than `o + k_housing_mount_overlap_share * r` from `c`. So the bridge ends inside the mount.
    Today only the heavy's ankle pods get one.
  - `E_i` = (collar ∪ bridge) ∩ `{ (p - c)·h <= 0 }` (nothing in front of the lip plane).
- Holder roles (`k_shoulder`, `k_shoulder_top`, `k_shoulder_flank`), pivot axis `a = (0, 1, 0)` (body forward):
  - Bosses at `b± = c ± k_yoke_reach_share * r * a`, radius `k_yoke_boss_share * r`.
  - Base points `q± = b± - k_yoke_base_share * r * n`.
  - `Y_i` = capsules `b+ q+`, `b- q-`, `q- q+` of radius `k_yoke_arm_share * r`, together with the two boss balls.
- The solid on bone `β`: `S_β = smoothUnion_{i on β}(E_i or Y_i)`, minus `∪_{j on β} Q_j`.
  The smooth union is the polynomial smooth-min `smin(d1, d2) = min(d1, d2) - h² k / 4` with `h = max(k - |d1 - d2|, 0) / k`, `k = k_housing_blend_share * r`, folded in suit order.
  The subtraction is `max(d, -dQ)`. The subtraction comes last, so no housing lies inside any recess.
- Bounds: the solid lies inside the union of axis-aligned boxes around each component, grown by the blend width. `exhaustClearsBody` adds these boxes to its `leavesForGood` bounds.

### Part C: clearance (`exhaustClearsBody`, changed)

This replaces the own-cup test. With `e = exhaust` and the pod's own housing:

- Embedded: false when `angle(e, h) > atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share)` (D4; the outlet disc's lowest rim would dip behind the lip plane).
- Holder: false when `angle(e, a) < θ_b`, or `angle(e, -a) < θ_b`, or `angle(e, -n) < k_yoke_base_half_angle + asin(k_pod_outlet_radius_share / k_housing_recess_share)`.
  Here `θ_b = atan(k_pod_outlet_radius_share / k_pod_outlet_depth_share) + asin(k_yoke_boss_share / k_yoke_reach_share)` ≈ 65°: the outlet rim's angular radius plus the boss's.
  The last term is today's cup rule, renamed, because the yoke base sits where the cup's pole was.
- Sampled test, per sample `p_k`, with every existing body-part rule unchanged:
  - Another pod's ball: `|p_k - c'| < r' + f_k + m`. Today's `1.2 r'` becomes `r'`, because the housing takes over the cup.
  - Housing, axis only (D6): `thrusterHousingDistance(suit, p_k, nullopt) < m`.
- `buildThrusterClearance` is unchanged in shape and is rebuilt from this rule.

### Part D: mesh

- `src/unbound/render/surface_nets.hpp/.cpp`, new target `//src/unbound/render:surface_nets` (deps `:entity_vertex` only), holds `buildSurfaceNets`.
- `suit_mesh` adds `buildThrusterHousing(suit, bone)`: surface nets over `thrusterHousingDistance(suit, ·, bone)` mapped into the bone's rest frame, the same frame and axes as `buildThrusterSockets` today. It deletes `buildThrusterSockets`.
  The cell is `k_housing_cell_mm` = 3 mm (engineering: about 12 cells per radius on the light's 35 mm pod). The grid is the solid's bounds grown by 2 cells.
- `podKeepOuts` radius becomes `k_housing_collar_share * r` (was `2r`), so the shin armour's notch meets the collar's rim.
- `buildThrusterPod`: the ball's tone becomes `k_undersuit`; the cut-out wall stays `k_primary`, the floor `k_secondary`.
- `entity_effects.hpp` `SuitMeshTable::socket_mesh` is renamed `housing_mesh` (same shape, same bones `{k_chest, k_left_shin, k_right_shin}`); `buildSuitMeshUpload` fills it from `buildThrusterHousing`.
- Delete `k_pod_cup_inner_share`, `k_pod_cup_outer_share` and `k_pod_cup_half_angle`.

### Numbers (all in `unbound/modelling/suit/thruster.hpp`, shares of the pod radius `r`; all are engineering choices from D1/D2 unless noted)

| Constant | Value | Reason |
|---|---|---|
| `k_housing_recess_share` | 1.05 | gap between orb and housing; today's `k_pod_cup_inner_share` |
| `k_housing_collar_share` | 1.5 | lip ring 0.45 r wide; the mains' twin at `2r` keeps 0.5 r of axis clearance |
| `k_housing_collar_depth_share` | 1.3 | encloses the recess (1.05 r) with a 0.25 r wall |
| `k_housing_bridge_share` | 0.9 | bridge just narrower than the orb |
| `k_housing_mount_overlap_share` | 0.3 | how far a bridge reaches into its mount (hides the crease) |
| `k_housing_blend_share` | 0.25 | smooth-union width; fuses the mains' collars into one pan |
| `k_yoke_reach_share` | 1.15 | boss centre from the orb centre along `a` |
| `k_yoke_boss_share` | 0.35 | boss radius; its surface sits 0.8 r out, outside the recess |
| `k_yoke_arm_share` | 0.3 | arm and base capsule radius |
| `k_yoke_base_share` | 1.2 | base behind the orb along `-n`, inside the pack for every shoulder role (centres are within `r` of the pack) |
| `k_yoke_base_half_angle` | 45° | the base's angular half width seen from `c` (`atan(1.15/1.2)` plus the arm); today's cup angle |
| `k_housing_cell_mm` (`render/suit_mesh.hpp`) | 3.0 | mesh resolution |
| tilt limit (derived, not a constant) | `atan(0.55/0.6)` ≈ 42.5° | D4 |

### Dependency edges

None new across modules:
- `animation:thruster_firing` gains files only.
- `render:surface_nets` is a new leaf on `:entity_vertex`.
- `render:suit_mesh` gains a dep on `:surface_nets` (inside the render package).

`MAP.md` gets the new target and the renamed table field.

### Public API sketch

```cpp
// unbound/modelling/suit/thruster.hpp -- constants above, each with a \brief naming its role and
// the share's base (the pod's ball radius r).

// src/unbound/animation/thruster_housing.hpp (target :thruster_firing)

/// \brief How a pod is carried: `k_embedded` (half sunk in a recessed collar on its mount) for
///   `k_main`, `k_boot_shin`, `k_boot_ankle`; `k_holder` (a gimbal yoke from the pack) for
///   `k_shoulder`, `k_shoulder_top`, `k_shoulder_flank`.
enum class ThrusterHousingKind : U8 { k_embedded, k_holder };

/// \brief The housing kind of `role` (see `ThrusterHousingKind`). Total over `ThrusterRole`.
[[nodiscard]] ThrusterHousingKind thrusterHousingKind(ThrusterRole role);

/// \brief Signed distance (mm, negative inside) of the body-frame point `p` from the housing
///   solid of `suit`'s pods at rest: every pod when `bone` is `nullopt`, else the pods whose
///   `thrusterBone` is `bone`.
/// \pre `suit` valid; `p` finite.
/// \detail The solid: per pod (centre `c`, radius `r`, `n = thrusterIdleAxis(role, side)`) the
///   embedded component (a collar about `c + t n`, `t` in `[-k_housing_collar_depth_share r, 0]`,
///   radius `k_housing_collar_share r`; plus, when the pod's centre is outside its mount, a bridge
///   capsule of radius `k_housing_bridge_share r` ending `k_housing_mount_overlap_share r` inside
///   the mount; all cut to `(p - c)·n <= 0`) or the yoke (bosses of radius `k_yoke_boss_share r`
///   at `c ± k_yoke_reach_share r (0, 1, 0)`, arms and base of radius `k_yoke_arm_share r` to
///   `k_yoke_base_share r` behind them along `-n`), smooth-unioned in suit order with width
///   `k_housing_blend_share r`, then every recess ball `|p - c_j| < k_housing_recess_share r_j` of
///   the same pod set removed. Consequences the tests may rely on: `> 0` (outside) for every
///   `p` within `k_housing_recess_share r` of a pod centre of the set; `> 0` for every `p` with
///   `(p - c)·n > 0` within `k_housing_collar_share r` of an embedded pod's axis line, unless
///   another component of the set is there (`< 0` on the lip ring of an isolated embedded pod,
///   e.g. at `c - 0.01 r n + 1.25 r u` for `u ⟂ n`); `< 0` at an isolated holder pod's boss
///   centres `c ± k_yoke_reach_share r (0, 1, 0)`; `> 0` farther than
///   `(k_housing_collar_share + k_housing_collar_depth_share + k_housing_blend_share) r` plus the
///   bridge length from every pod centre of the set. A Lipschitz bound, not an exact distance,
///   near blends: `|d(p) - d(q)| <= |p - q|` holds. Mirror-symmetric: `d` at `p` equals `d` at
///   `p` with `right` negated (with `bone` mapped to its mirror shin). Pure, deterministic.
[[nodiscard]] double thrusterHousingDistance(suit::SuitType suit, Vec3<double> const& p,
                                             std::optional<Bone> bone);

// src/unbound/animation/thruster_firing.hpp (changed contract; signature unchanged)

/// \brief Whether pod `index` of `suitThrusters(suit)`, exhausting along `exhaust` (body frame,
///   rest pose), fires without its flame of length `length` meeting the suit or a housing.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
/// \detail With `c`, `r` the pod's centre and radius, `n = thrusterIdleAxis(role, side)`:
///   - own housing, `thrusterHousingKind(role) == k_embedded`: false when the angle between
///     `exhaust` and `n` exceeds `atan(k_pod_outlet_depth_share / k_pod_outlet_radius_share)`
///     (the outlet disc would dip behind the lip plane);
///   - own housing, `k_holder`, `a = (0, 1, 0)`: false when the angle between `exhaust` and `a` or
///     `-a` is below `atan(k_pod_outlet_radius_share / k_pod_outlet_depth_share) +
///     asin(k_yoke_boss_share / k_yoke_reach_share)` (the bosses), or the angle to `-n` is below
///     `k_yoke_base_half_angle + asin(k_pod_outlet_radius_share / k_housing_recess_share)` (the
///     base).
///   Otherwise the samples `p_k`, flame radii `f_k` and margin `m` as before, false iff some
///   `p_k` is too close to: the pod's mount part (`< m`, axis only, unchanged); any other body
///   part (`< g(part) + f_k + m`, unchanged); another pod's ball (`|p_k - c'| < r' + f_k + m`);
///   a housing (`thrusterHousingDistance(suit, p_k, nullopt) < m`, axis only: a flame may brush a
///   housing's edge with its width). Pure, deterministic.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);

// src/unbound/render/surface_nets.hpp (target :surface_nets, deps :entity_vertex)

/// \brief The sampling grid: `cells[a]` cells of edge `cell_mm` along axis `a` from `min_mm`.
struct SurfaceNetsGrid {
    std::array<double, 3> min_mm{};
    double cell_mm = 1.0;
    std::array<int, 3> cells{};
};

/// \brief The zero set of `sdf` (negative inside) over `grid` as a triangle mesh, all vertices
///   `tone`.
/// \pre `grid.cell_mm > 0`; every `cells[a] >= 1`; `sdf` finite on the grid's corners. When
///   `sdf > 0` on every corner of the grid's boundary the mesh is closed; otherwise the surface
///   is cut open at the boundary (allowed, not an error).
/// \detail Surface nets: `sdf` is sampled once per grid corner; each cell whose corners change
///   sign gets one vertex at the mean of the linear zero crossings on its sign-changing edges;
///   each sign-changing grid edge gives one quad (two triangles, split on a fixed diagonal) over
///   the four cells around it, counter-clockwise seen from the positive side. Every vertex lies
///   in its cell; its normal is the unit central-difference gradient of `sdf` (step
///   `cell_mm / 2`; `(0, 0, 1)` where the gradient vanishes). No sign change: empty mesh. Every
///   geometric edge of a closed result has exactly two triangles. Deterministic: the same `sdf`
///   and grid give the same vertices and indices.
[[nodiscard]] EntityMeshData buildSurfaceNets(std::function<double(std::array<double, 3>)> const& sdf,
                                              SurfaceNetsGrid const& grid, MeshTone tone);

// src/unbound/render/suit_mesh.hpp

/// \brief Mesh resolution (mm) of `buildThrusterHousing`.
inline constexpr double k_housing_cell_mm = 3.0;

/// \brief The housing of every pod of `suitThrusters(suit)` whose `thrusterBone` is `bone`, in
///   that bone's rest frame (mesh axes `(right, up, forward)`, origin
///   `suitSkeleton(suit).joint[bone]`): `buildSurfaceNets` of `thrusterHousingDistance(suit, ·,
///   bone)` at `k_housing_cell_mm`, over the solid's bounds grown by two cells, tone `k_primary`.
///   Empty when no pod rides `bone`.
/// \pre `suit` valid.
/// \detail Closed, counter-clockwise from outside. Every vertex is at least
///   `k_housing_recess_share * r - 0.5 mm` from every pod centre on `bone` (no housing inside an
///   orb) and within `(k_housing_collar_share + k_housing_collar_depth_share +
///   k_housing_blend_share) r + 2 k_housing_cell_mm` plus the bridge length of some pod centre on
///   `bone`. For each embedded pod, at least one vertex lies inside its mount part
///   (`thrusterOutsideOf < 0`, the housing enters the suit), and for each holder pod at least one
///   vertex lies inside the `k_backpack` part. The left and right shin meshes mirror each other.
[[nodiscard]] EntityMeshData buildThrusterHousing(suit::SuitType suit, Bone bone);

/// \brief (changed) ... radius `k_housing_collar_share` times the pod's radius (was twice) ...
[[nodiscard]] std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone);

/// \brief (changed) ... the ball surface tone `k_undersuit` (was `k_primary`); the cut-out wall
///   `k_primary`, the floor `k_secondary`, unchanged ...
[[nodiscard]] EntityMeshData buildThrusterPod(float radius);

// src/unbound/render/entity_effects.hpp

/// \brief One pod as drawn: centre (mm, world), unit exhaust axis (world), whether it fires.
struct ThrusterPodPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    bool firing = false;
};

/// \brief Every pod of `state`'s suit as drawn, and the torso they ride.
struct ThrusterPodPoses {
    unbound::SkeletonPose torso;
    std::array<ThrusterPodPose, unbound::k_max_thrusters> pods{};
    std::size_t count = 0;
};

/// \brief The pods of `state` posed on the torso the body is drawn on.
/// \pre `aim.frame` unit; every field of `motion` finite; `debug` is `state`'s force breakdown of
///   the current tick; `clearance` is `buildThrusterClearance(state.suit_type, ...)`.
/// \detail `torso = torsoSkeletonPose(state, aim.frame, motion)`, the torso `posedBodyPartPoses(
///   state, aim, now, motion)` places every non-arm part on, so a pod rides its bone exactly as
///   the pack (on `k_chest`) and shins do. `count = suitThrusters(state.suit_type).size()`; pod
///   `i`: `center_mm = restPointOn(suit, torso, thrusterBone(spec), spec.center)` in mm;
///   `axis` and `firing` exactly as `addThrusters` decided them before this plan (demand from
///   `thrusterDemand(state, debug, torso.bones[k_right_foot].up)`, mapped into the bone's axes,
///   `thrusterAim`, the `exact_only` gate, `thrusterIdleAxis` when not firing, `boneDirection`
///   back to world). Consequence: each chest pod's centre, expressed in the posed `k_backpack`
///   part's frame (`frame_origin`, `frame_right`, `frame_forward`, `frame_up` of
///   `posedBodyPartPoses`), does not depend on `aim` or `motion` (within 1e-6 mm); each shin
///   pod's likewise in its `k_shin` part's frame. Pure.
[[nodiscard]] ThrusterPodPoses thrusterPodPoses(unbound::PlayerState const& state,
                                                unbound::PlayerDebugInfo const& debug,
                                                unbound::WeaponAim const& aim,
                                                unbound::BodyMotion const& motion,
                                                unbound::ThrusterClearance const& clearance);

/// \brief (changed) `view_yaw_rad` replaced by `aim`: draws `thrusterPodPoses(state, debug, aim,
///   motion, meshes.clearance[suit])`; in `k_mesh` each bone's housing
///   (`meshes.housing_mesh[suit][j]`, bones `k_chest`, `k_left_shin`, `k_right_shin`) on its
///   posed frame of `ThrusterPodPoses::torso`, then per pod the orb, the outlet disc, the flame and
///   the backfire as before. The caller passes the same `aim` and `motion` it passes to
///   `addSuitBody` for that agent.
/// \pre as before, with `aim.frame` unit instead of the yaw convention.
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                  unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor body_color,
                  SDL_FColor armor_color, SDL_FColor effect_color,
                  unbound::BodyMotion const& motion, SuitModel model, SuitMeshTable const& meshes);
```

## Acceptance criteria

1. Both `addThrusters` calls in `renderer3d_impl.cpp` pass the same `WeaponAim` and `BodyMotion` that the preceding `addSuitBody` call for that agent gets. No yaw is derived for thrusters anywhere.
2. `thrusterPodPoses`: for every suit, each chest pod's centre in the posed `k_backpack` frame and each shin pod's centre in its `k_shin` frame is the same for any two aims (different heading and pitch) and for zero vs. non-zero motion, within 1e-6 mm.
3. With the zero motion and an aim whose heading equals the old yaw, `thrusterPodPoses` reproduces the pre-plan centres and firing.
4. `thrusterHousingDistance` meets its listed consequences for every suit and every pod.
5. `exhaustClearsBody` applies the own-housing limits of Part C for every pod of every suit.
   In particular, no embedded pod fires more than 42.5° (`atan(0.55/0.6)`) off its idle axis, and no holder pod fires within the boss or base cones.
6. These smoke tests still pass with unchanged bodies: `ThrusterAimSmokeTest.JettingUpFiresEveryMainAndShoulderPodWithinTheCone`, `ExhaustingStraightDownFiresEveryMainAndShoulderPod` and `ExhaustingDownAndForwardFiresEveryMainAndShoulderPod`. In every suit, every main, `k_shoulder` and `k_shoulder_flank` pod still fires in those three cases.
7. In every suit, the innermost main pair (smallest `|center.right|`) fires exactly along `(0, 0, -1)`, because the cell of straight down is clear for it.
8. `buildSurfaceNets` meets its contract on analytic solids (sphere, box, two overlapping spheres).
9. `buildThrusterHousing` meets its contract for all 3 suits × `{k_chest, k_left_shin, k_right_shin}` (empty for the light's shins), and `buildThrusterSockets` and `k_pod_cup_*` are gone.
10. The orb's ball tone is `k_undersuit`; housings are `k_primary`; `podKeepOuts` radius is `k_housing_collar_share * r`.
11. Pictures (art critic, `tools/scene_viewer/scenes/thruster_pods_a.sh` at 1280×720 and 1920×1080, all three suits, plus `body_motion_b_ski_and_flight.sh`):
    - in every camera, including front, side and open_side, every pod sits on its pack corner, pack bottom or shin, with none floating or turned;
    - the mains of each suit read as one housing with half-sunk orbs;
    - each shoulder pod hangs in a yoke whose arms enter the pack;
    - no flame starts inside a housing;
    - no orb shows a housing surface through it;
    - no black gap between a housing and the pack or shin armour.
12. `scene_trace` and every sim test are unchanged; the kernel identity hash is unchanged.

## Test contract

- `thrusterPodPoses` (`render/entity_effects_test.cc`):
  - classes: each suit; aim headings 0, 90° and 225°; pitch 0 and ±60°; motion zero, then root pitch/roll and torso pitch non-zero, then stride and drop; demand idle, jetting and steadying.
  - Assert the rigid-ride property (criterion 2), equality with the pre-plan composition at zero motion (criterion 3), and `count` equal to `suitThrusters(suit).size()`.
  - Precondition violations (non-unit `aim.frame`) are undefined; do not test them.
- `thrusterHousingKind`: every `ThrusterRole` maps as stated.
- `thrusterHousingDistance`:
  - per suit and pod, the stated consequences: positive in the recess and in front of the lip, negative on an isolated pod's lip ring and at its bosses, positive far away;
  - the Lipschitz bound on random point pairs near the solid;
  - mirror symmetry;
  - `bone` filter: points near a shin pod are positive for `k_chest` and negative on the shin pod's lip ring for its shin;
  - the heavy ankle pods' bridge reaches inside their mount (a negative value at a point inside the mount on the segment from `c` to the shin axis).
- `exhaustClearsBody`:
  - embedded pods: an exhaust 1° inside the tilt limit can clear (assert for the innermost main straight down and at 40° outward), and 1° outside never clears.
  - holder pods: exhausts along `±a`, along `-n`, and 1° inside each cone's edge are false; straight down for `k_shoulder` and `k_shoulder_flank` passes the own-housing gate (it may still be blocked by the body only where the old rule blocked it: assert `thrusterAim(...).fires`, not exactness, for the flank).
  - a sample point placed inside another pod's collar fails (construct one by aiming a main toward its neighbour's collar).
- `buildThrusterClearance`: the existing table-shape tests stay; mirrored ties stay.
- `buildSurfaceNets` (`render/surface_nets_test.cc`):
  - sphere: every vertex within one cell of the radius, every normal points outward (`dot(normal, position - centre) > 0`), closed, counter-clockwise from outside;
  - box: vertices within one cell of the faces;
  - two overlapping spheres: one closed component;
  - `sdf > 0` everywhere gives an empty mesh;
  - the same input twice gives identical meshes;
  - a solid cut by the grid boundary is allowed and not closed (do not assert closure there).
- `buildThrusterHousing`: per suit and bone, the stated relations (recess distance, extent, enters the mount or pack, closed, tone, shin mirror, empty where no pod rides).
- `podKeepOuts`, `buildThrusterPod`: the changed radius share and the ball tone; the existing outlet relations stay.
- Smoke: `ThrusterAimSmokeTest` as in criterion 6, on real 3000 mm tables, plus criterion 7.
- Must not be tested:
  - exact vertex counts or positions;
  - the numeric values of `k_housing_*` and `k_yoke_*` (use them by name);
  - which non-innermost mains fire exactly;
  - the probe-found clear direction of any pod at a limit (ISSUES already flags that pin as brittle; delete it where the cup rule removal breaks it, see the memory note "tests enforce behavior").
  - Existing tests that pin the cup rule or `k_pod_cup_*`: rewrite them against the housing rule, do not keep them.

## Playtest steps

Settings: `./play --host`, `configs/default.graphics.cfg` defaults (`suit_model = mesh`, `body_motion = on`), 1920×1080.

1. For light, then medium, then heavy (loadout screen), press Z for third person.
   Strafe in a circle while sweeping the mouse left and right, then jet up and fly sideways.
   - Correct: every pod stays fixed to the pack and shins like the pack itself; the pods' glowing cut-outs turn with the thrust.
   - Wrong: pods slide around the body or lag the torso when you turn or the aim point changes distance.
   - Over-corrected: pods glued facing one way and never swivelling.
2. Same suits, standing, orbit the third-person camera close (wheel to dolly in).
   - Correct: mains sit half sunk in one smooth pan under the pack; boot pods sit in nacelles on the shins (heavy also at the outer ankles); shoulder pods hang in a fork whose arms grow out of the pack. Housings are in the armour colour and orbs darker.
   - Wrong: an orb floating in front of its housing, housing surface showing through an orb, a gap or black slit between housing and pack or shin armour.
   - Over-corrected: orbs buried so deep that the cut-out hides.
3. Jet straight up, then jet forward at full speed.
   - Correct: the inner mains fire straight down, the shoulder pods fire down, and the suit reads as jetting. Going forward, the mains tilt back noticeably less than before (D4), and no flame starts inside a housing.
   - Wrong: whole groups dark in the up case.
   - Over-corrected: flames passing through housings.
4. Spectate another player (Keypad 3, third person) doing the same. Pods must stay attached on remote suits too.

## Sequencing

1. Part A: `thrusterPodPoses`, the `addThrusters` signature, both callers, tests. Builds and lands alone (green); this is the reported bug.
2. `thruster.hpp`: add the `k_housing_*` and `k_yoke_*` constants (keep `k_pod_cup_*` for now).
3. `thruster_housing.hpp/.cpp` in `:thruster_firing` (BUILD srcs/hdrs), `thrusterHousingKind`, `thrusterHousingDistance`, tests. Nothing uses them yet; green.
4. `exhaustClearsBody` switches to Part C, and the tests that pinned the cup rule are rewritten in the same commit. Criteria 5–7 hold here. Green, but the drawn cups no longer match the clearance until step 6; that is acceptable mid-way, because it is presentation only.
5. `render:surface_nets` target, `buildSurfaceNets`, tests; `suit_mesh` BUILD dep added only in step 6.
6. `buildThrusterHousing` replaces `buildThrusterSockets`; `SuitMeshTable::housing_mesh`; `buildSuitMeshUpload`; `podKeepOuts` radius; ball tone; delete `k_pod_cup_*`; tests. Run `python3 scripts/unused_deps.py --check`.
7. Pictures (criterion 11), MAP.md, docs.

Step 1 touches only `entity_effects.*` and `renderer3d_impl.cpp`, which conflicts with any plan editing those files' thruster or body-drawing code. Steps 2–6 touch `thruster.hpp`, `thruster_firing.*`, `suit_mesh.*` and `renderer3d_impl.cpp` `buildSuitMeshUpload`, so they cannot run in parallel with another suit-model or thruster plan (e.g. a shoulder-thruster or plate pass from `docs/backlog/`).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`thruster_housing.cpp` includes `thruster_firing.hpp` for `thrusterIdleAxis`; `thruster_firing.cpp` includes `thruster_housing.hpp`; the headers do not include each other).
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; no sim state, no `stepWorld` change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
