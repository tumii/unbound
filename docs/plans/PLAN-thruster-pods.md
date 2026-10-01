# PLAN-thruster-pods: gimballed thruster pods (shoulder pods on the pack's top, staggered mains, boot pods)

Status: ready
High pair: yes. The plan changes a modelling data contract that render, animation and tests read (`ThrusterGeometry`, `ThrusterSide`, `k_max_thrusters`, the row inputs), adds a geometric clearance rule with a test over every suit, pod and direction, and replaces the nozzle meshes. Comparable to PLAN-movable-rig.
Backlog source: docs/backlog/shoulder-thruster-redesign.md. Quoted:
- "For light and medium armor, move thruster spheres (shall also get mesh-work done) on top of the backpack, basically mounted at the outmost corners such that they can fire in 180 degree hemisphere (their side, except forward down, i.e. in a backwards up motion they would still fire forward and the main thruster does the upwards work -- since it cannot fire forward that makes sense)."
- "the main thrusters model shall be the same as the shoulder ones, just sunken in deeper with less rotation range (cannot fire forwards, but all other directions, in pure sidewards mode, only the main thrusters on that side can fire, if there are more than two, the inner main thrusters may be further down -> lower backpack form may not be flat but coffin like)"
- "the heavy has the shoulder thruster pair on each side one on top of the back at the side, one on the side at the very top (i.e., they are diagonal over the backpack corner). the top one looks over the shoulder, the other not. Firing patterns need to be such that the flame does not grill the model."
- "Hint: if the weapon handling is violated by a small margin, we shall not hinder this plan but do a proper follow up on the arm/weapon stop setup once the model is finished."

Developer decisions in the planning session (2026-10-01), quoted where they set the geometry:
- Counts: "Keep 2x". The drawn pods stay twice the CSV `#thrusters` (4, 8, 16).
- Heavy mains: "pyramide is 2 v shapes, 4 closer to the body, 4 a bit raised, a bit more inwards, always 2 on the same height, raised set is the inwards one, so all can fire downwards, inner lower two are closer together then raised lower 2, so they are staggerd to, for visual clarity; i.e., from left to right from center you would have lower inner, raised inner, lower outer, raised outer, where the raised is always raised in both height from the ground and distance from the backpack".
- Medium mains: "for medium it is basically only the lower row, more a cut-off pyramide."
- Boots: "One riding the the chin [shin] behind, one riding the outer ankle (for heavy)". The medium keeps one boot pod per side, the shin one.
- Arm roots: the shoulder pods may overlap the medium carrier pair's roots and the heavy's utility and large arm roots. The weapon/arm-stop follow-up resolves this, not this plan.
- Heavy shoulder split: the top pod fires out and up (including forward over the shoulder and back), never down. The side ("flank") pod fires out, down, back and up, never forward.
- Pod motion: pods snap to this frame's aim. A slew rate is a follow-up.
- This supersedes the 2026-09-29 decision "no nozzle ... reaches behind [the pack's rear face]" (PLAN-weapon-stow-and-equip fix round 2) for the heavy's raised mains only. The developer: the raised set is "raised in ... distance from the backpack".

Concept sources:
- `csvs/unbound - numbers - armors.csv` row `,#thrusters,2,4,8`.
- `csvs/unbound - armors - public summary.csv` row "thrusters / general": "build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere".
- The same CSV's "thrusters / style" row: "thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."
- `docs/backlog/plate-redesign-first-pass.md`: "All thrusters will be movable parts (parallel/later plan) so the suit itself shall just provide the sockets." This plan is that one.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today every thruster is a recessed nozzle fixed in the pack or the shin, firing along the thrust no matter where that sends the flame. This plan turns each one into a pod: a ball with a bell, sitting in a socket, that turns its exhaust toward the thrust within a range of its own. The ranges are chosen so the shoulder pods do the horizontal work, the mains the lift, and no flame crosses the suit.

Physics does not change. The CSV thruster count still sets the jet acceleration. The point is that the suit reads as a physical machine, which is this game's core ("the game's core is more the physics than the sleek design", draft).

## Scope

In:
1. New pod layout per suit in `//unbound/modelling:suit`:
   - Light: 2 mains, 1 shoulder pod per side.
   - Medium: 4 mains in a cut-off V, 1 shoulder pod per side, 1 shin pod per side.
   - Heavy: 8 mains in two staggered V's, a top and a flank shoulder pod per side, a shin and an ankle pod per side.
   - Every pod has one flame, and the drawn total stays twice the CSV `#thrusters`.
2. A per-role exhaust range and aim rule (`thrusterAim`, `thrusterIdleAxis`) in `//src/unbound/animation:pose`. It replaces `thrusterFires`.
3. A pure rest-pose clearance check (`exhaustClearsBody`), and a test asserting that no firing pod's exhaust axis crosses a body part or another pod, for every suit, pod and sampled direction.
4. Mesh work in `render/suit_mesh`:
   - A pod mesh (faceted ball plus bell), drawn rigidly and turned to its exhaust.
   - Socket collars per carrying bone.
   - The pack and shin meshes lose their built-in nozzles.
5. `addThrusters` draws pods, sockets, outlet discs, one flame and the backfire per pod along each pod's own aim; `k_body` and `k_capsule` along the aim too.
6. A scene-viewer script for the art round.

Out (non-goals; follow-ups at the end):
- Any physics, net, config or key change.
- Moving the medium carrier pair roots, the heavy's utility or large arm roots, or the stowed guns.
- Reshaping the pack's primitive or mesh outline (the "coffin" pack body). The cut-off V lives in the pod positions and collars only.
- Pod slew or smoothing.
- Flame clearance against posed (aiming) arms, carrier arms, stowed or held weapons.
- 2D drawing (the 2D view draws no thrusters).
- Flame length or colour tuning.

## Current state

- `unbound/modelling/suit/thruster.hpp`: `ThrusterSide {k_none, k_left, k_right, k_down}` and `ThrusterGeometry {center, radius, flames, side}`.
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `k_max_thrusters = 10`.
  - `ThrusterFlames {back, shoulder, boot}`.
  - `derivedThrusters`: back row on the pack bottom, shoulder columns on the slanted side faces at mid-height, boots at the rear of the shin with ring flames.
  - `SuitGeometryInputs::flames`. Rows: light `{2,1,0}`, medium `{4,1,1}`, heavy `{4,2,4}`.
  - `thrustersHold` (static clauses: the flame sum is `2 * describe(type).thruster_count`) and `suitThrusters`.
- Physics reads only `describe(t).thruster_count` (`src/unbound/physics/suit.hpp` `thrustAccel`), never the table.
- `src/unbound/animation/thruster_firing.hpp` (in `:pose`): `thrusterFires(side, t, right)`. Its test is `thruster_firing_test.cc`.
- `src/unbound/render/suit_mesh.hpp`:
  - `NozzleShape`, `buildNozzle`, `nozzleOutlet` (kept).
  - `suitNozzle(suit, index)` (removed by this plan).
  - The pack mesh raises its lobes by the deepest nozzle (`packMesh`, `suit_mesh.cpp` ~718).
  - A shin carrying a boot nozzle narrows its plate arc, uses off-centre rings at `s0`/`s1`, and embeds the nozzle (`rightBootNozzle`, ~1003; `buildSuitMeshes` Doxygen, the "a shin carrying a boot nozzle" clause).
- `src/unbound/render/entity_effects.{hpp,cpp}`:
  - `addThrusters(...)` (~328): flames along `-thrust` for every thruster `thrusterFires` allows; ring flames when `flames > 1`.
  - Mesh model: an outlet disc from `suitNozzlesOf`/`nozzleDisc`.
  - `SuitMeshTable {part_mesh}`.
- `src/unbound/render/renderer3d_impl.cpp`: `buildSuitMeshUpload` (~151) and the two `addThrusters` calls (~1267, ~1325).
- Existing posed draw seam: `EntityRenderer::addRigidMesh(mesh_index, origin, right, up, forward, palette, glow)`.
- Bone frames: `BoneFrame`, `boneDirection` (`animation/skeleton_frame.hpp`). Thruster centres are placed with `restPointOn(suit, torso, bone, center)`.
- STATUS.md "What works today", the suit-mesh paragraph (PLAN-deep-plates; "the shoulder nozzles are open (ISSUES)", O8).
- ISSUES.md items this plan touches:
  - "Deep-plates leftovers" (b) "shoulder thrusters (O8): sideways portholes, flame through the pack wall, the heavy's two overlap": closed by this plan.
  - The same entry's (c) "the boot nozzle a separate puck behind": superseded; the boot pod is a deliberate pod now.
  - "Suit-body-model leftovers" (a): flames through the own limbs. Narrowed to posed arms only.
  - `docs/backlog/housekeeping.md` "decide shoulder thrusters": decided here.
- `src/unbound/animation/body_pose_test.cc` `TheHeavysArmRootJointClearsEveryShoulderNozzle` pins the clearance the developer has now waived. Delete it (step 1) and record the overlap (see "Write-back").

## Design

### Modules, files, dependency direction

- `//unbound/modelling:suit`: `suit/thruster.hpp` (data leaf) and `suit/suit_geometry.hpp` (layout, rows, static clauses, `thrusterBone`).
- `//src/unbound/animation:pose`: `thruster_firing.hpp` (header-only as today) gets the range rule and the clearance check. It already depends on `//unbound/modelling:suit` and `//src/unbound/core`.
- `//src/unbound/render`: `suit_mesh.{hpp,cpp}` (pod and socket builders, nozzles out of the part meshes), `entity_effects.{hpp,cpp}` (`addThrusters`, `SuitMeshTable`), `renderer3d_impl.cpp` (upload, call sites).
- `tools/scene_viewer/scenes/thruster_pods_a.sh` (new).
- No new dependency edge.
- Presentation only: nothing under `src/unbound/physics` changes. `stepWorld` is untouched.
- Threads: render thread only, as today.
- No config key, binding, wire or map-format change.

### The layout (modelling)

`ThrusterLayout` replaces `ThrusterFlames`. Rows, with `r = pod_radius`:

| suit | `main_pairs_per_set` | `raised_mains` | `shoulder_pods_per_side` | `boot_pods_per_side` | `pod_radius` | entries |
|---|---|---|---|---|---|---|
| light | 1 | false | 1 | 0 | 35 mm | 4 |
| medium | 2 | false | 1 | 1 | 40 mm | 8 |
| heavy | 2 | true | 2 | 2 | 45 mm | 16 |

Sources:
- The entry counts are `2 * describe(type).thruster_count` (CSV `#thrusters` 2/4/8; developer: "Keep 2x").
- `pod_radius` is an engineering choice: one pod model per suit, as the draft's "main thrusters model shall be the same as the shoulder ones".
  - Light keeps today's 35.
  - Medium 40 is the largest multiple of 5 for which the outer main (`3r` from the axis) stays inside the bottom face's half width 170.
  - Heavy 45 is the largest multiple of 5 for which the eight mains satisfy the pairwise clearance below with the heavy's pack depth.
- `k_max_thrusters` becomes 16.

`derivedThrusters(p, layout)`, with `L = bodyLandmarks(p)`, `W = backpack_half.right` (top half width), integer mm and `/` truncating. Entries come in mirror pairs, left first: entry `2q` is the left twin (side `k_left`) of entry `2q + 1` (side `k_right`, `right > 0`), and the left twin is `mirroredAcrossRight` of the right one. Right twins:

1. Mains (role `k_main`), `q = k` for `k = 0 .. m - 1`, with `m = main_pairs_per_set * (raised_mains ? 2 : 1)`:
   - `d = raised_mains ? 4r/3 : 2r` and `right = r + k * d`.
   - With `raised_mains`, odd `k` is in the raised set and `j = k / 2`. Otherwise every `k` is in the lower set and `j = k`.
   - Lower set: `forward = L.backpack_forward`, `up = L.backpack_bottom - (main_pairs_per_set - 1 - j) * (r / 2)`.
   - Raised set: `forward = L.backpack_rear`, `up` as the lower set's plus `r`.
   - Outcome on the heavy, from the axis outward: lower inner (bottom − r/2), raised inner (bottom + r/2, further back), lower outer (bottom), raised outer (bottom + r, further back). This is the developer's two V's.
   - Medium: inner at bottom − r/2, outer at bottom (the cut-off V). Light: one pair at the bottom.
   - No main's centre lies above `L.backpack_bottom` unless it is in the raised set, so a lower main's outward exhaust never passes through the pack.
2. Shoulders, one entry pair per pod:
   - `shoulder_pods_per_side == 1`: role `k_shoulder` at `(W, L.backpack_forward, L.backpack_top + r/2)`, on the top outer edge, mostly proud.
   - `== 2`: role `k_shoulder_top` at `(W - r, L.backpack_forward, L.backpack_top + r/2)`, then role `k_shoulder_flank` at `(W + r/2, L.backpack_forward, L.backpack_top - r)`. The two sit diagonally over the corner, top pair first.
3. Boots:
   - `boot_pods_per_side >= 1`: role `k_boot_shin` at `(hip_half_width, -leg_radius, (knee_up + ankle_up) / 2)`, on the shin's rear surface (today's place).
   - `== 2`: role `k_boot_ankle` at `(hip_half_width + max(leg_radius, foot_half.right) + r/2, 0, ankle_up + r)`, on the outer ankle, clear of the foot.
4. Every radius is `r`. Entries past `thrusterEntries(layout)` are zero (`{}`).

`thrusterBone(g)`: `k_chest` for `k_main` and every shoulder role. For `k_boot_shin` and `k_boot_ankle`: `k_left_shin` when `g.center.right < 0`, else `k_right_shin`. This is the one place the boot-shin choice lives (closes the "lives in two places" note in the deep-plates leftovers).

Static clauses (`thrustersHold`, rewritten; the coder adapts `k_suit_geometries`' Doxygen list):
- `thruster_entries == thrusterEntries(layout) <= k_max_thrusters`, and it equals `2 * describe(type).thruster_count`. Entries past it are zero.
- Mirror pairs as above, with equal role and radius; every right twin has `right > 0`; every radius equals `pod_radius > 0`.
- The order is: mains, then shoulders, then boots.
- Any two entries' centres are at least the sum of their radii apart (squared, `I64`).
- Lower mains have `forward == backpack_forward` and `up <= backpack_bottom`. Raised mains have `forward == backpack_rear`.
- Boot centres have `ankle_up < up < knee_up`.

### Ranges and aim (animation, presentation)

Every vector here is a direction in the carrying bone's own axes, `(x, y, z) = (right, forward, up)`, as `boneDirection` reads them. `σ = -1` for `k_left` and `+1` for `k_right`. For the wanted exhaust `w` (unit), the pod's outward component is `o = σ w.x`, with `f = w.y` and `u = w.z`. The allowed set per role (the draft's ranges):

| role | allowed exhaust | idle axis |
|---|---|---|
| `k_main` | `f <= 0`; `(o, u)` in the wedge from straight down `(0, -1)` to out-and-down `(cos δ, -sin δ)`, `δ = k_main_min_down_tilt` | `(0, 0, -1)` |
| `k_shoulder` | `o >= 0` and not (`f > 0` and `u < 0`) | `(σ, 0, 0)` |
| `k_shoulder_top` | `o >= 0`, `u >= 0` | `(0, 0, 1)` |
| `k_shoulder_flank` | `o >= 0`, `f <= 0` | `(σ, 0, 0)` |
| `k_boot_shin` | `o >= 0`; `(f, u)` in the wedge from straight back `(-1, 0)` to back-and-down `(-sin γ, -cos γ)`, `γ = k_boot_shin_back_tilt` | `(0, -sin γ, -cos γ)` |
| `k_boot_ankle` | `o >= 0`, `u <= 0` | `(0, 0, -1)` |

Constants, engineering choices that live in `thruster_firing.hpp`:
- `k_main_min_down_tilt = 45°`: a lower inner main's out-and-down flame passes under the lower outer main, which is only r/2 higher.
- `k_boot_shin_back_tilt = 20°`: the shin pod's flame clears the heel.
- `k_thruster_min_fire_cos = 0.25`: a pod fires only if its aim pushes within about 75° of the thrust.

`thrusterAim(role, side, w)` clamps to the nearest allowed direction, as a closed form:
- Half-space limits clamp their component to 0 (for example `o' = max(o, 0)`; `f' = min(f, 0)`).
- The `k_shoulder` carve sets `u' = 0` exactly when `f > 0 && u < 0`. This is the draft's "in a backwards up motion they would still fire forward".
- A wedge projects the 2-vector onto the wedge: unchanged if inside; else onto the boundary ray `b` with the larger `dot(p, b)` as `max(0, dot(p, b)) * b`.
- The clamped vector `a'` is mapped back with `x = σ o'`.
- If `|a'| < 1e-9`, the result is `{thrusterIdleAxis(role, side), false}`.
- Otherwise `e = a' / |a'|` and the pod fires iff `dot(e, w) >= k_thruster_min_fire_cos`. The result is `{e, true}` when it fires and `{thrusterIdleAxis(role, side), false}` when it does not.

Worked cases the tests pin (body axes; "thrust" is `-w`):
- Thrust up (`w = (0,0,-1)`):
  - Mains, `k_shoulder`, flank and ankle pods fire straight down.
  - Shin pods fire down and back at `γ`.
  - `k_shoulder_top` does not fire.
- Thrust toward `+right` (`w = (1,0,0)`):
  - No `k_left` pod fires.
  - Every `k_right` pod fires: mains out and down at `δ`, the rest straight out.
- Thrust back and up (`w = (0, 1, -1)/√2`):
  - Mains fire straight down.
  - `k_shoulder` and `k_shoulder_top` fire straight forward.
  - Flank pods fire straight down.
- Thrust forward (`w = (0,-1,0)`): every pod fires straight back.
- Thrust down (`w = (0,0,1)`):
  - Mains and boot pods do not fire.
  - Every shoulder role (`k_shoulder`, `k_shoulder_top`, `k_shoulder_flank`) fires straight up.

`exhaustClearsBody(suit, index, exhaust, length)` checks the rest pose, in the body frame. At rest every bone's axes are the body frame's, so `exhaust` is used as a body-frame direction.
- Sample points: `p_k = c + exhaust * (radius + 10 mm * k)` for `k = 0, 1, …` while `10 mm * k <= length`, where `c` and `radius` are the pod's.
- It returns false iff some `p_k` lies more than 1 mm inside:
  - any part of `suitBody(suit)` (a sphere; a capsule or cylinder about `a`–`b`; an axis-aligned box of `half_extents` about `a`, narrowed for a part with `taper_bottom_half_right > 0` to `backpackHalfRightAt` at that height, as the suit-mesh envelope does);
  - or any other entry of `suitThrusters(suit)` (a sphere of its radius).
- The pod itself is not checked.
- If the coder finds the clearance test fails for some suit, pod and direction, first raise `δ` (up to 60°) or `γ` (up to 40°) in 5° steps. If a failure remains, stop and report it to the orchestrator as a planner question. Do not move pods.

### Meshes (render)

- **`buildThrusterPod(radius)`**, in the pod frame: local `(x, y, z)` with `+z` the exhaust axis, drawn so that `z` lands on the world exhaust.
  - The ball is `buildFacetedLoft` of `k_loft_rings` rings on the sphere of `radius` about the origin, along `z` (ring `i` at `z = radius * cos(θ_i)` with radius `radius * sin(θ_i)`, `θ_i = π (i + 1) / (k_loft_rings + 1)`), 8 segments, `k_primary`.
  - Then the bell: `buildNozzle({center (0, 0, 1.5 radius), axis (0, 0, 1), radius 0.7 radius, depth 0.6 radius, segments 8, k_primary ring, k_secondary floor})`.
  - `thrusterPodOutlet(radius)` is that bell's `nozzleOutlet`: centre `(0, 0, 0.9 radius)`, radius `0.525 radius`, outside the ball.
- **`buildThrusterSockets(suit, bone)`**: for every entry `i` of `suitThrusters(suit)` with `thrusterBone == bone`, in suit order, append `buildNozzle` in that bone's rest frame (as `buildSuitMeshes`: local `(right, up, forward)` minus the bone's rest joint):
  - `axis = n`, the pod's idle axis converted to mesh axes;
  - `center = c + n * s * radius` (mesh axes), with `s = 0` for `k_main` ("sunken in deeper": the collar reaches the pod's equator) and `s = -1/2` otherwise;
  - `radius = 1.25 * pod radius`, `depth = pod radius`, `segments = 8`, both tones `k_primary`.
  - No socket for any other bone: an empty mesh.
  - Sockets are separate meshes, so they are not bound by the part-envelope rule.
- **`buildSuitMeshes`**:
  - The pack has no nozzle: the lobes' bottom and side insets become 0.
  - Shins have no nozzle housing; every shin loft ring is centred (the `s0`/`s1` off-centre rings go).
  - On a shin that carries any pod, the band's arc is narrowed by today's bisection, so no plate reaches within 0.02 rad of the sampled points of that shin's socket mesh and of the pods' spheres.
  - The pack has no `k_secondary` vertex, and neither does any shin.
  - `suitNozzle`, `rightBootNozzle` and the nozzle-specific clauses go.
- **Upload** (`renderer3d_impl.cpp` `buildSuitMeshUpload`): after a suit's parts, append `buildThrusterPod(pod radius of that suit)` and the sockets for `k_chest`, `k_left_shin` and `k_right_shin`. `SuitMeshTable` gains `pod_mesh[suit]` and `socket_mesh[suit][0..2]` (chest, left shin, right shin).
- **`addThrusters`**, per entry `i`, with `F = torso.bones[thrusterBone]`:
  - The centre is `restPointOn(suit, torso, bone, center)`.
  - The wanted world exhaust is `-normalized(debug.thrust_accel)`, or straight down below `k_thruster_min_thrust_mm_per_s2` (as today).
  - It is converted into F's axes, aimed with `thrusterAim`, and mapped back with `boneDirection(F, ·)`.
  - The axis is the aim's exhaust while `state.body.jetting && aim.fires`, else the idle axis.
  - Mesh model: sockets once per bone (`addRigidMesh` on the bone's posed frame, as `addBodyPartMesh`); the pod mesh via `addRigidMesh` at the centre with `forward` = the world axis and `right`/`up` any orthonormal completion; the outlet disc at `thrusterPodOutlet` along the axis (glow as today).
  - `k_body` and `k_capsule`: the sphere and outlet sphere as today, offset along the axis.
  - Firing: one flame cone from the outlet along the axis (the `flames > 1` ring code goes), plus the backfire cast along the axis. The dash look is unchanged.
  - The new parameter is `SuitMeshTable const& meshes`. Both call sites pass the renderer's table.

### Public API sketch

```cpp
// unbound/modelling/suit/thruster.hpp  (data leaf)

/// \brief The side of the suit's mirror plane a thruster sits on: `k_left` has `center.right < 0`,
///   `k_right` has `center.right > 0`.
enum class ThrusterSide : U8 { k_left, k_right };

/// \brief What a thruster is, which sets where it sits (`derivedThrusters`) and where it may
///   aim (`thrusterAim`, animation/thruster_firing.hpp): a main on the pack's bottom; a
///   shoulder pod on the pack's top outer edge (light, medium); the heavy's top and flank
///   shoulder pods diagonally over the pack's top corner; a boot pod on the shin's rear or
///   on the outer ankle.
enum class ThrusterRole : U8 {
    k_main, k_shoulder, k_shoulder_top, k_shoulder_flank, k_boot_shin, k_boot_ankle
};

/// \brief One thruster pod: `center` in the body frame (origin at the feet; `right`/`forward`
///   along the horizontal heading, `up` world up), ball `radius`, `side`, `role`. Every pod
///   draws one flame.
struct ThrusterGeometry {
    FrameOffsetMm center;
    MilliMeterI32 radius;
    ThrusterSide side;
    ThrusterRole role;
    constexpr bool operator==(ThrusterGeometry const&) const = default;
};
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief Capacity of `SuitGeometry::thrusters`; `thruster_entries` says how many are used.
inline constexpr std::size_t k_max_thrusters = 16;

/// \brief The pod layout of one suit (see `derivedThrusters`): `main_pairs_per_set` mirror
///   pairs of mains per set, a second (raised) set iff `raised_mains`, 1 or 2 shoulder pods
///   and 0, 1 or 2 boot pods per side, one ball radius for all.
struct ThrusterLayout {
    U8 main_pairs_per_set;
    bool raised_mains;
    U8 shoulder_pods_per_side;
    U8 boot_pods_per_side;
    MilliMeterI32 pod_radius;
};

/// \brief Number of pods `layout` gives: `2 * (main_pairs_per_set * (raised_mains ? 2 : 1) +
///   shoulder_pods_per_side + boot_pods_per_side)`.
[[nodiscard]] constexpr U8 thrusterEntries(ThrusterLayout layout);

/// \brief The pods derived from `p` and `layout`, in mirror pairs (entry `2q` the left twin,
///   `2q + 1` the right; the left is `mirroredAcrossRight` of the right; same role and
///   radius): mains, then shoulders, then boots. Pure integer arithmetic (`/` truncates).
/// \pre `main_pairs_per_set >= 1`; `shoulder_pods_per_side` is 1 or 2; `boot_pods_per_side`
///   is 0, 1 or 2; `pod_radius > 0`; `thrusterEntries(layout) <= k_max_thrusters`. Anything
///   else is undefined.
/// \detail With `L = bodyLandmarks(p)`, `r = pod_radius`, `W = backpack_half.right`, the right
///   twins are:
///   - Mains (`k_main`), `k = 0 .. m - 1`, `m = main_pairs_per_set * (raised_mains ? 2 : 1)`:
///     `d = raised_mains ? 4 * r / 3 : 2 * r`, `right = r + k * d`; with `raised_mains` odd `k`
///     is raised and `j = k / 2`, otherwise every `k` is lower and `j = k`; lower:
///     `forward = L.backpack_forward`, `up = L.backpack_bottom - (main_pairs_per_set - 1 - j) *
///     (r / 2)`; raised: `forward = L.backpack_rear`, `up` the lower formula plus `r`.
///   - Shoulders: 1 per side: `k_shoulder` at `(W, L.backpack_forward, L.backpack_top + r / 2)`;
///     2 per side: `k_shoulder_top` at `(W - r, L.backpack_forward, L.backpack_top + r / 2)`,
///     then `k_shoulder_flank` at `(W + r / 2, L.backpack_forward, L.backpack_top - r)`.
///   - Boots: at least 1 per side: `k_boot_shin` at `(hip_half_width, -leg_radius, (knee_up +
///     ankle_up) / 2)`; 2: then `k_boot_ankle` at `(hip_half_width + max(leg_radius,
///     foot_half.right) + r / 2, 0, ankle_up + r)`.
///   Every radius is `r`; every entry past `thrusterEntries(layout)` is `{}`.
[[nodiscard]] constexpr std::array<ThrusterGeometry, k_max_thrusters> derivedThrusters(
    BodyProportions const& p, ThrusterLayout layout);

/// \brief The bone that carries `g`: `k_chest` for `k_main`, `k_shoulder`, `k_shoulder_top`,
///   `k_shoulder_flank`; for `k_boot_shin` and `k_boot_ankle` `k_left_shin` when
///   `g.center.right < 0`, else `k_right_shin`.
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g);

// SuitGeometryInputs: `ThrusterFlames flames` becomes `ThrusterLayout thrusters`; rows light
// {1, false, 1, 0, 35 mm}, medium {2, false, 1, 1, 40 mm}, heavy {2, true, 2, 2, 45 mm}.
// makeSuitGeometry: `thrusters = derivedThrusters(body_proportions, in.thrusters)`,
// `thruster_entries = thrusterEntries(in.thrusters)`.

/// \brief The first `suitGeometry(t).thruster_entries` pods in `derivedThrusters` order: light
///   4 (2 mains, 2 shoulder), medium 8 (4 mains, 2 shoulder, 2 shin), heavy 16 (8 mains, 2 top,
///   2 flank, 2 shin, 2 ankle); always `2 * describe(t).thruster_count`.
/// \pre as `suitGeometry`.
/// \detail Per suit (static_asserted on `k_suit_geometries`): the size relation above; mirror
///   pairs; every radius the row's `pod_radius`; any two pods' centres at least the sum of their
///   radii apart; lower mains at `forward == backpack_forward` and `up <= backpack_bottom`,
///   raised mains at `forward == backpack_rear`; boot pods strictly between `ankle_up` and
///   `knee_up`.
[[nodiscard]] constexpr std::span<ThrusterGeometry const> suitThrusters(suit::SuitType t);
```

```cpp
// src/unbound/animation/thruster_firing.hpp  (header-only, in :pose; replaces thrusterFires)

/// \brief A main's out-and-down limit: its exhaust leans out at most to this angle below the
///   horizontal (engineering: a lower inner main's flame passes under the lower outer main).
inline constexpr DegreeI32 k_main_min_down_tilt = 45 * deg;
/// \brief A shin pod's exhaust leans back from straight down by at least this angle
///   (engineering: the flame clears the heel).
inline constexpr DegreeI32 k_boot_shin_back_tilt = 20 * deg;
/// \brief A pod fires only when its aimed exhaust and the wanted exhaust have at least this
///   cosine (engineering: about 75 degrees).
inline constexpr double k_thruster_min_fire_cos = 0.25;

/// \brief Where a pod points and whether it fires. `exhaust` is unit, in the carrying bone's
///   axes `(x, y, z) = (right, forward, up)` (as `boneDirection`).
struct ThrusterAim {
    Vec3<double> exhaust;
    bool fires;
};

/// \brief The direction a pod of `role` on `side` points while it does not fire, in its bone's
///   axes, with `σ = -1` for `k_left` and `+1` for `k_right`: `k_main` and `k_boot_ankle`
///   `(0, 0, -1)`; `k_shoulder` and `k_shoulder_flank` `(σ, 0, 0)`; `k_shoulder_top`
///   `(0, 0, 1)`; `k_boot_shin` `(0, -sin γ, -cos γ)` with `γ = k_boot_shin_back_tilt`. Unit;
///   always inside the role's allowed set (`thrusterAim` of it returns it and fires).
[[nodiscard]] Vec3<double> thrusterIdleAxis(ThrusterRole role, ThrusterSide side);

/// \brief The aim of a pod of `role` on `side` for the wanted exhaust `wanted` (the negated
///   thrust direction), both in the carrying bone's axes.
/// \pre `wanted` unit. A non-unit or zero `wanted` gives an unspecified result.
/// \detail With `σ` as `thrusterIdleAxis`, `o = σ wanted.x`, `f = wanted.y`, `u = wanted.z`:
///   - `k_main`: `f' = min(f, 0)`; `(o, u)` projected onto the wedge between `(0, -1)` and
///     `(cos δ, -sin δ)`, `δ = k_main_min_down_tilt`.
///   - `k_shoulder`: `o' = max(o, 0)`; `u' = 0` when `f > 0 && u < 0`, else `u`; `f' = f`.
///   - `k_shoulder_top`: `o' = max(o, 0)`, `u' = max(u, 0)`, `f' = f`.
///   - `k_shoulder_flank`: `o' = max(o, 0)`, `f' = min(f, 0)`, `u' = u`.
///   - `k_boot_shin`: `o' = max(o, 0)`; `(f, u)` projected onto the wedge between `(-1, 0)` and
///     `(-sin γ, -cos γ)`.
///   - `k_boot_ankle`: `o' = max(o, 0)`, `u' = min(u, 0)`, `f' = f`.
///   A wedge projection leaves a 2-vector inside the wedge unchanged and otherwise maps it to
///   `max(0, dot(p, b)) * b` for the boundary ray `b` with the larger `dot(p, b)`. With `a' =
///   (σ o', f', u')`: if `|a'| < 1e-9` the result is `{thrusterIdleAxis(role, side), false}`;
///   otherwise `e = a' / |a'|` and the result is `{e, true}` when `dot(e, wanted) >=
///   k_thruster_min_fire_cos`, else `{thrusterIdleAxis(role, side), false}`. So a `wanted`
///   inside the role's set returns itself and fires. Mirror symmetry: the result for `k_left`
///   and `wanted` is the result for `k_right` and `wanted` with `x` negated, its `exhaust` with
///   `x` negated. Pure.
[[nodiscard]] ThrusterAim thrusterAim(ThrusterRole role, ThrusterSide side,
                                      Vec3<double> const& wanted);

/// \brief Whether pod `index` of `suitThrusters(suit)`, exhausting along `exhaust` (body frame,
///   rest pose), keeps its flame axis out of the suit: false iff a sample point `c + exhaust *
///   (radius + 10 mm * k)`, `k = 0, 1, …` while `10 mm * k <= length` (`c`, `radius` the pod's),
///   lies more than 1 mm inside a part of `suitBody(suit)` or inside another pod's sphere by
///   more than 1 mm.
/// \pre `suit` valid; `index < suitThrusters(suit).size()`; `exhaust` unit; `length >= 0`.
/// \detail A sphere part by its centre `a` and radius; a capsule by the segment `a`–`b` grown by
///   the radius; a cylinder by the segment's slab and the radius; a box by `a` and
///   `half_extents` (axis-aligned in the body frame), its `right` half width at height `up`
///   replaced by `backpackHalfRightAt(proportions, up)` when `taper_bottom_half_right > 0`. The
///   pod's own sphere is not tested. Pure.
[[nodiscard]] bool exhaustClearsBody(suit::SuitType suit, std::size_t index,
                                     Vec3<double> const& exhaust, MilliMeterF64 length);
```

```cpp
// src/unbound/render/suit_mesh.hpp   (suitNozzle removed; NozzleShape, buildNozzle,
// nozzleOutlet kept)

/// \brief A thruster pod of ball radius `radius` (mm) in its own frame, `+z` the exhaust: a
///   hard-edged ball (`buildFacetedLoft` of `k_loft_rings` rings on the sphere about the
///   origin along `z`, ring `i` at `z = radius cos θ_i` of radius `radius sin θ_i`, `θ_i =
///   π (i + 1) / (k_loft_rings + 1)`, 8 segments, `k_primary`), then `buildNozzle({(0, 0, 1.5
///   radius), (0, 0, 1), 0.7 radius, 0.6 radius, 8, k_primary, k_secondary})`.
/// \pre `radius > 0`; otherwise the mesh is empty.
/// \detail Every vertex lies within `1.7 * radius` of the origin and at `z <= 1.5 * radius`;
///   `k_secondary` vertices exactly on the bell's floor, all at `z = 0.9 * radius`, outside the
///   ball; hard-edged; closed per solid; counter-clockwise seen from outside. Deterministic.
[[nodiscard]] EntityMeshData buildThrusterPod(float radius);

/// \brief The glowing outlet of `buildThrusterPod(radius)`: the bell's `nozzleOutlet`, centre
///   `(0, 0, 0.9 radius)`, radius `0.525 radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief The socket collars of every pod of `suitThrusters(suit)` whose `thrusterBone` is
///   `bone`, in suit order, in that bone's rest frame (mesh axes `(right, up, forward)`, origin
///   on `suitSkeleton(suit).joint[bone]`): per pod, `buildNozzle` with `axis` its
///   `thrusterIdleAxis` in mesh axes, `center` the pod's centre moved along `axis` by `s *
///   radius` (`s = 0` for `k_main`, `-0.5` otherwise), `radius = 1.25 *` the pod's radius,
///   `depth` the pod's radius, 8 segments, both tones `k_primary`. Empty when no pod rides
///   `bone`.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone);

// buildSuitMeshes Doxygen changes: the pack has no nozzle (no `k_secondary`; lobes no longer
// raised or set in by nozzles); a shin's loft rings are all centred; on a shin with a pod
// (`thrusterBone`) the band's arc is narrowed (bisection as today) so no plate comes within
// 0.02 rad of that shin's `buildThrusterSockets` vertices or its pods' spheres; no shin has
// a `k_secondary` vertex; the "thrusters:" clause is deleted.
```

```cpp
// src/unbound/render/entity_effects.hpp

/// \brief ... `part_mesh` as today; `pod_mesh[s]` the `buildThrusterPod` of suit `s`'s pod
///   radius; `socket_mesh[s]` the `buildThrusterSockets` of `k_chest`, `k_left_shin`,
///   `k_right_shin`, in that order.
struct SuitMeshTable {
    static constexpr std::size_t k_suits = static_cast<std::size_t>(unbound::suit::SuitType::k_count);
    std::array<std::array<std::size_t, unbound::k_body_part_max>, k_suits> part_mesh{};
    std::array<std::size_t, k_suits> pod_mesh{};
    std::array<std::array<std::size_t, 3>, k_suits> socket_mesh{};
};

/// \brief Thruster pods (`suitThrusters`; `thrusterAim`, animation/thruster_firing.hpp). Per
///   pod: the bone `thrusterBone` of the torso skeleton (`torsoSkeletonPose(state, heading of
///   view_yaw_rad, motion)`), the centre `restPointOn` of its body-frame centre; the wanted
///   exhaust `-normalized(debug.thrust_accel)` (straight down below
///   `k_thruster_min_thrust_mm_per_s2`) in that bone's axes, aimed with `thrusterAim`; the drawn
///   axis is the aim's exhaust while `state.body.jetting && aim.fires`, else
///   `thrusterIdleAxis`, both mapped with `boneDirection`. `k_mesh`: each bone's sockets
///   (`meshes.socket_mesh`) once on its posed frame; the pod mesh at the centre with forward
///   the axis; an outlet disc at `thrusterPodOutlet` (opaque, whitened and glowing while
///   firing; translucent at the idle alpha otherwise). `k_body`, `k_capsule`: the body sphere
///   and outlet sphere as before, offset along the axis. A firing pod draws exactly one flame
///   cone from its outlet along the axis (brighter and fatter during the dash flash) and the
///   backfire from `world::clearanceAlong` along the axis. Lighting as before.
/// \pre as before.
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                  unbound::TickPoint now, double view_yaw_rad, SDL_FColor body_color,
                  SDL_FColor effect_color, unbound::BodyMotion const& motion, SuitModel model,
                  SuitMeshTable const& meshes);
```

## Acceptance criteria

1. `suitThrusters(t).size() == 2 * describe(t).thruster_count` for light, medium and heavy (4, 8, 16). Each suit's roles are:
   - light: 2 `k_main`, 2 `k_shoulder`;
   - medium: 4 `k_main`, 2 `k_shoulder`, 2 `k_boot_shin`;
   - heavy: 8 `k_main`, 2 `k_shoulder_top`, 2 `k_shoulder_flank`, 2 `k_boot_shin`, 2 `k_boot_ankle`.
2. Every row satisfies the static clauses under "The layout" (`thrustersHold` static_asserted); `derivedThrusters` follows its Doxygen for every row.
3. `thrusterAim` follows its Doxygen for every role and both sides, including the five worked cases in "Ranges and aim" and the mirror symmetry.
4. For every suit, every pod `i` and every direction `w` of the 124 normalised non-zero vectors of `{-2, -1, 0, 1, 2}^3`: when `thrusterAim(role_i, side_i, w).fires`, `exhaustClearsBody(suit, i, that exhaust, 3000 mm)` is true. The idle axis of every pod also clears.
5. `thrusterFires`, `suitNozzle`, `ThrusterFlames`, `ThrusterGeometry::flames`, `ThrusterSide::k_none` and `k_down` no longer exist; no code reads a flame count.
6. `buildThrusterPod`, `thrusterPodOutlet` and `buildThrusterSockets` follow their Doxygen. `buildSuitMeshes` follows its amended Doxygen for all three suits: the pack and the shins have no `k_secondary` vertex, and no shin plate comes near a socket.
7. With the mesh model, at 1280x720 and 1920x1080 (scene viewer, `thruster_pods_a.sh`), for each suit:
   - every pod is a ball with a bell, in a collar, on the pack's top outer edges (light and medium), diagonally over the pack's top corners (heavy), under the pack, and on the shins and outer ankles (where the suit has them);
   - no glowing outlet is hidden inside a ball;
   - in each shot, each firing pod's flame leaves its bell along the bell's axis.
8. In those shots no flame passes through the suit's own pack, torso, head, legs or another pod. Flames passing posed arms or weapons are allowed (out of scope).
9. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` pass. `TheHeavysArmRootJointClearsEveryShoulderNozzle` is deleted (developer waiver, 2026-10-01).

## Test contract

Never pin `pod_radius` values, the three angle constants, `k_thruster_min_fire_cos`, mesh vertex counts beyond the documented formulas, colours or glow levels. Name relations ("the outer main's `right` exceeds the inner's"; "fires iff the cosine is at least `k_thruster_min_fire_cos`"), not literals.

- **`thrusterEntries`**: the formula across every layout class: raised or not; 1 or 2 shoulder pods; 0, 1 or 2 boot pods. Out-of-precondition layouts are undefined; do not test them.
- **`derivedThrusters`**:
  - For each row's inputs and for a synthetic layout per class (`{1,false,1,0}`, `{2,false,1,1}`, `{2,true,2,2}`, `{3,false,1,0}` with an arbitrary valid `BodyProportions`, e.g. a row's):
    - mirror pairs, order and roles;
    - every coordinate equals its Doxygen formula;
    - zero tail.
  - Relations:
    - raised mains are behind and above their lower neighbours;
    - mains' `right` strictly increases with `k`;
    - within the lower set, outer `up` is greater than inner `up` when `main_pairs_per_set > 1`;
    - the heavy-style flank pod is outside and below the top pod.
- **`thrusterBone`**: every role on both sides.
- **`suitThrusters`**:
  - size and role multiset per suit (criterion 1);
  - the size equals `2 * describe(t).thruster_count` (relation, not 4/8/16);
  - pairwise sphere clearance;
  - boot heights.
- **`thrusterIdleAxis`**: unit; mirror relation; `thrusterAim(role, side, idle)` returns `{idle, true}` for every role and side.
- **`thrusterAim`**:
  - Classes per role:
    - (a) `wanted` inside the allowed set: returns `wanted`, fires;
    - (b) outside but with a positive projection whose cosine is at least `k_thruster_min_fire_cos`: the projection, normalised, fires;
    - (c) a projection with a cosine below it: idle axis, does not fire;
    - (d) zero projection (e.g. `k_shoulder` with `wanted = (-σ, 0, 0)`; `k_main` with `wanted = (0, 0, 1)`): idle axis, does not fire.
  - Boundaries:
    - half-space boundaries (`f = 0`, `u = 0`, `o = 0`) count as inside;
    - the `k_shoulder` carve applies only when strictly `f > 0 && u < 0`;
    - wedge boundary rays are inside;
    - a cosine exactly equal to `k_thruster_min_fire_cos` fires. Construct it from the constant; do not hard-code 0.25.
  - The five worked cases.
  - Mirror symmetry for random unit vectors (fixed seed).
  - Non-unit or zero `wanted`: undefined; do not test.
- **`exhaustClearsBody`**:
  - true for a main exhausting straight down;
  - false for a main exhausting straight forward (into the pack and the torso);
  - false when another pod lies on the axis. Pick a pair from `suitThrusters` with a relation, e.g. the heavy's lower outer main exhausting toward the raised outer main's centre;
  - `length = 0` checks the outlet point only.
  - Precondition violations: undefined; do not test.
  - Criterion 4 as one test over all suits, pods and the 124 directions.
- **`buildThrusterPod` / `thrusterPodOutlet`**:
  - the vertex bounds;
  - `k_secondary` only on the floor plane, outside the ball;
  - hard-edged normals;
  - non-positive radius gives an empty mesh;
  - the outlet relation to the bell's `nozzleOutlet`.
- **`buildThrusterSockets`**:
  - empty for `k_head` and for the shins of the light;
  - for `k_chest`, one collar per pack pod: `k_primary` only; each collar's rim centre at the documented point in the bone's rest frame.
- **`buildSuitMeshes`**:
  - no `k_secondary` on the pack or the shins;
  - shin rings centred;
  - no shin plate within the documented angular margin of the shin's sockets and pods;
  - the existing envelope, closure and mirror clauses still hold.
- **Smoke** (in `animation`, `size = "medium"`):
  - For each suit, run `stepWorld` from a spawned airborne state for 20 ticks with jet held and `move_back` plus `thrust_z = up`.
  - Take the last tick's `PlayerDebugInfo::thrust_accel`.
  - Convert `-normalized(thrust_accel)` into the chest bone's axes of `torsoSkeletonPose(state, heading, {})`.
  - Assert:
    - every `k_main` fires with `exhaust.z < 0` and `exhaust.y <= 0`;
    - every `k_shoulder` / `k_shoulder_top` that fires has `exhaust.y > 0`;
    - `exhaustClearsBody` holds for every firing pod.
  - This exercises sim → debug thrust → presentation rule, the path `addThrusters` uses.
- **Not testable here**: `addThrusters` draws (no draw seam) and the upload table. Criteria 7 and 8 are judged in the art round and the playtest.

## Playtest steps

Settings:
- `./play`, graphics `suit_model = mesh` (default) and `body_motion` default; third person (Z) on port 1.
- A local roam map; each suit in turn via the loadout.

Steps:
1. **Idle, standing.** Pods glow faintly and point at their rest:
   - mains down;
   - light/medium shoulder pods sideways;
   - heavy top pods up and flank pods sideways;
   - shin pods down and slightly back;
   - ankle pods down.
   Wrong: a pod inside the pack or floating off it; a collar with no pod. Over-corrected: pods so proud they read as bolted-on balls rather than seated in collars.
2. **Jet straight up** (hold right mouse, no direction). All mains, light/medium shoulder pods, heavy flank pods and boot pods fire downward; heavy top pods stay dark.
   - Wrong: any flame through the pack, legs or another pod; a top pod firing.
   - Over-corrected: shin flames tilted back so far they read as horizontal.
3. **Jet + A, then jet + D** (sideways). Only the pods on the side away from the travel direction fire; mains fire out and down.
   - Wrong: both sides fire, or a flame crosses under the pack to the other side.
4. **Jet + S** (hold right mouse and S): back and up. Shoulder pods (heavy: top pods) fire forward over the shoulders; mains fire down.
   - Wrong: the shoulder flames through the shoulder caps or helmet; mains firing forward.
5. **Jet + W** (forward). Every pod fires backward.
   - Wrong: a lower main's flame through a raised main (heavy).
6. **Ski + jet down** (Space or Down). Mains and boots dark; shoulder pods (all heavy shoulder pods) fire upward.
7. **Snap.** Change direction keys quickly while jetting. Pods jump between aims (accepted; the slew follow-up exists). Note how distracting it is for that follow-up.
8. **Weapon handling (record, do not fail).** Cycle every weapon slot and throw once per suit. Note every place a pod overlaps a carrier arm, the utility or large arm, or a stowed weapon. These feed the arm/weapon-stop follow-up.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. **Modelling data plus a mechanical consumer update.**
   - `thruster.hpp` (new enums, struct); `suit_geometry.hpp` (`k_max_thrusters`, `ThrusterLayout`, `thrusterEntries`, `derivedThrusters`, `thrusterBone`, rows, `thrustersHold`, Doxygen).
   - Update `suit_geometry_test.cc` to the new contract. Delete `body_pose_test.cc`'s `TheHeavysArmRootJointClearsEveryShoulderNozzle`, and delete `suit_geometry_test.cc`'s `NoBackOrShoulderNozzleReachesBehindThePacksRearFace` (superseded decision).
   - Keep the tree compiling with the smallest interim edits:
     - `thrusterFires` keyed on role (mains always; the shoulder roles by side as today's left/right; the boot roles as today's `k_down`);
     - `suitNozzle` axis keyed on role (`k_main` down; shoulder roles the pack side normal of their side; boot roles back);
     - `entity_effects.cpp` bone choice via `thrusterBone` and one flame per pod;
     - pack and shin code switched from `side` to `role`.
   - Nozzle mesh tests that fail on the new positions are deleted in this step: step 3 replaces them.
2. **Animation rule.**
   - Replace `thrusterFires` with `thrusterIdleAxis`, `thrusterAim` and `exhaustClearsBody` plus the three constants, in `thruster_firing.hpp`.
   - Rewrite `thruster_firing_test.cc`: classes, worked cases, clearance criterion 4, the smoke test. Add `:pose`, `//unbound/modelling:suit`, `//src/unbound/physics` (smoke) and `//unbound/common/suit` deps only as used.
   - `entity_effects.cpp` calls `thrusterAim` in place of `thrusterFires` (flames along the aim; meshes still the interim nozzles).
   - If criterion 4 fails, apply the tilt rule in "Ranges and aim" or stop and report.
3. **Meshes.**
   - `buildThrusterPod`, `thrusterPodOutlet`, `buildThrusterSockets`.
   - `buildSuitMeshes` without nozzles (pack insets 0, shin rings centred, arc narrowing against sockets and pods).
   - Delete `suitNozzle` and its tests; add the tests in the test contract.
   - Not yet drawn.
4. **Drawing.**
   - `SuitMeshTable` fields; `buildSuitMeshUpload` appends pods and sockets.
   - `addThrusters` per the Doxygen, with the new `meshes` parameter at both call sites.
   - Remove `suitNozzlesOf`/`nozzleDisc` (replaced by the pod outlet) and `k_thruster_flame_ring_radius_scale`.
5. **Scene viewer.**
   - Add `tools/scene_viewer/scenes/thruster_pods_a.sh`: for `suit` in light medium heavy, sizes `1280x720` and `1920x1080`, cameras `back`, `side` and `top`, distance 3000, `--at 300`, and these `--do` actions, each held 800 ms from 0 (e.g. `--do "jet:800@0,move:b:800@0,thrust_z:u:800@0"`):
     - `jet:800@0` (up);
     - `jet:800@0,move:l:800@0`;
     - `jet:800@0,move:b:800@0,thrust_z:u:800@0`;
     - `jet:800@0,move:f:800@0`;
     - `jet:800@0,thrust_z:d:800@0`;
     - idle (no `--do`, `--at 100`).
   - Output `<out>/<suit>_<size>_<case>/<camera>/`.
   - Retire `deep_plates_e_thrusters.sh` and `thruster_c_jet_left.sh`, which describe the old nozzles. The other `thruster_*.sh` scripts stay (they only set actions).
   - Art round(s) on criteria 7 and 8.

Parallel:
- With PLAN-weapon-warmup and PLAN-respawn-flow: yes. Weapon-warmup touches other functions in `entity_effects.cpp`; rebase is mechanical.
- Not in parallel with PLAN-large-weapon-rail (it edits `suit_geometry.hpp` carriers and `entity_effects.cpp` grippers, and the heavy's pack top). Run this plan after it.
- Not in parallel with the plate redesign (`docs/backlog/plate-redesign-first-pass.md`) or PLAN-deep-heavy-shell (all three rewrite `suit_mesh.cpp`'s pack and shins). This plan goes first: the plate redesign then only has to keep the sockets free ("the suit itself shall just provide the sockets").

## Write-back (for the orchestrator on landing)

STATUS:
- The pod layout and rule replace the nozzle paragraph.

ISSUES:
- Close "Deep-plates leftovers" (b) and (c); close the "boot-shin choice lives in two places" note.
- Narrow "Suit-body-model leftovers" (a) to "flames vs posed arms and weapons".
- New entry, the weapon/arm-stop follow-up:
  - shoulder pods overlap the medium carrier pair's roots (medium, heavy) and the heavy's utility and large arm roots;
  - the heavy's raised mains reach behind the pack's rear face, where the stowed guns lie;
  - medium lower outer mains come within a few mm of the small pair roots.
- New entries, follow-ups:
  - pod slew rate;
  - the "coffin" pack body that follows the mains' V;
  - flame clearance against posed arms.

MAP:
- `thruster_firing.hpp` contents; `suit/thruster.hpp` roles.

PLAYTEST:
- The steps above.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (CSV row, developer decision 2026-10-01, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (`thrusterBone` lives in `suit_geometry.hpp`, which already names `Bone`).
- [x] Simulation invariants hold: no simulation file changes; the rule is presentation, pure, double, in animation.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
