# PLAN-thruster-tentacles: thrusters rooted on the body

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-02.md, CORE armor: "Thruster tentacles shall originate from the lower back of the model (above the glutaeus)", "thruster tentacles on feet and shoulders were not added, there are floating thrusters everywhere => since now their trunks move, the fire directions should all be clear (model tentacles to leave body at a certain angle and leave thrusters on the opposite side (should be really just the end part of the short tentacles)) and have the tenacle between be modelled by a spline or similar with a certain stiffness so they always go away from their roots and form an organic bow.", "for shoulder thrusters and heavy arms, the bases of the tentacles may be close together on the shoulders"; DEEP armors: "same backpack and thruster antenae findings". Planning session: MERC's orbs stay where they are and get stilts from the body.
Concept sources: `guidance/unbound - armors - public summary.csv` row `general,"build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere"`; `guidance/deviation-thruster-orb-pairs.md` (each CSV thruster is a mirrored pair: the pod count stands); `docs/background/core.md` "Thrusters. Short, thick trunks that swivel to vector thrust."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Thrusters float today: each trunk sits inside the ball of the orb it replaced. Every thruster should visibly belong to the body. CORE and DEEP trunks grow from a root on the suit in an organic bow to a nozzle at their far end, opposite the flame; MERC's orbs stand on stilts. Flames and firing do not move, so no sim, wire or MERC orb position changes.

## Scope

- In: one root per pod on every suit, on the lower back above the glutes, the shoulders or the shin. `thrusterStalk` runs from root to nozzle by a cubic with stiffness. CORE's striped trunks and DEEP's antennae use it. Every MERC orb gets a stilt in the mesh model.
- Out:
  - moving a pod, the firing rule, forbidden jets, flame placement;
  - the arm roots, which stay put ("may be close together" is a permission);
  - cutting the pack and removing housings and wings (`PLAN-pack-ridge-cut`), so a mid-state shows trunks and stilts leaving through the old pack and housings, on purpose: nothing floats at any commit;
  - the `body` and `capsule` models, which keep plain orbs.

## Current state

- `unbound/modelling/suit/thruster_placement.hpp`: `derivedThrusterLayout`, `thrusterBone` (chest for mains, shoulder, waist; shin for the foot roles); `suitThrusters`. `k_thruster_stalk_radius_share`.
- `render/thruster_stalk.hpp`: `k_thruster_stalk_radius_mm` 25, `k_thruster_stalk_samples` 6, `ThrusterStalk`, `thrusterStalk(center, idle_axis, axis, orb_radius, outlet_depth, radius)`: socket at `c - r s`, nozzle at `c + z_o e`, control points `L / 3`. `thrusterAntenna`, `thrusterTentaclePath`.
- `render/entity_effects.hpp`: `ThrusterPodPose {center_mm, axis, firing, idle_axis}`, `thrusterPodPoses`, `addThrusters` with its per-style switch, `addThrusterStalkEnds` (socket sphere, bell, disc), `model == k_mesh` picks the faction's `thrusters`, else `k_orb`.
- `render/surface_hit.hpp`: `surfaceHit(outside, origin, direction, max_mm)`. `render/suit_mesh.hpp`: the `parts` overload onto `BodyPart`s. `suitBody(suit)` the drawn parts. `restPointOn(suit, torso, bone, point)` (animation).
- `suitGeometry(suit).stow_floor_up`: the top of the highest main orb, or the pack's bottom when that is higher. On the shipped rows: light 1010, medium 1131, heavy 1211 mm, all above `hip_up`.
- The first bone in the chain: `Bone::k_pelvis`.
- Issues: ISSUE 26-11-02-07 closes here. ISSUE 26-10-05-01 and ISSUE 26-10-10-03 do not depend on this.

## Design

Module touched: `render`. New leaf `render/thruster_root.{hpp,cpp}` (deps `:surface_hit`, `//unbound/modelling:suit`, `//unbound/modelling:body_solid`, `//unbound/modelling:frame_offset`, `//unbound/common:vec3`). `:entity_effects` depends on it. No new package edge. The casts go through `surfaceHit`'s `outside` overload with the least `bodyPartOutsideMm` over the named parts of `suitBody(suit)`: that value never exceeds the Euclidean distance, as the overload requires, and the leaf stays clear of `:suit_mesh`.

Roots, on the drawn parts at rest, body frame, once per suit, in `suitThrusters` order. `r = k_thruster_stalk_radius_mm`, `σ` the pod's side sign:

- **Lower back** (every chest pod but `k_shoulder`, so mains and waist). Per side, sort the pods by `|center.right|`, ties by index, `n` of them, `i` from 0. Height `u_i = stow_floor_up - r - (i odd ? k_root_stagger_mm : 0)`: under the lowest stow, above the glutes, staggered so `n = 5` per side fits. Across `x_i = σ k_root_band_span (i + 1/2) / n W(u_i)`, `W(u)` the drawn pelvis's half width at height `u`. Cast from `(x_i, -1000, u_i)` along `+forward` onto the drawn `{k_pelvis, k_abdomen, both k_hip_joint}`. Bone `k_pelvis`.
- **Shoulder** (`k_shoulder`). `J` the drawn `k_shoulder_joint` on that side, `Y` the drawn yoke. Target `T = (σ k_root_shoulder_share |J.right|, Y.forward, Y.up)`. Cast from the pod's centre toward `T` onto the drawn `{k_yoke, k_chest}`. Bone `k_chest`. On the heavy this falls near the arm roots, as the draft allows.
- **Foot** (`k_foot_rear`, `k_foot_outer`). Cast from `c + (0, 0, k_root_foot_rise_mm)` straight toward the shin's axis at that height, onto the drawn `k_shin` of that side. Bone: that shin.

Every root: `point = hit - k_root_sink_mm n`, rounded to whole mm, so a muscle or plate never leaves a gap. `n` the hit's outward normal. With `w = unit(N_rest - point)`, `N_rest = c + z_o a_rest` the rest nozzle: `tangent = unit(n + w)` when `n · w >= 0`, else `n`. So the trunk leaves the body at half the angle between the surface normal and the way to its nozzle. `point` is a `FrameOffsetMm` because `restPointOn` takes one; `tangent` keeps its `(right, forward, up)` components, posed exactly as `idle_axis` is.

Trunk, in `thrusterStalk`, `R` root, `t` tangent, `N = c + z_o e`, `L = |N - R|`, `s = k_thruster_stiffness`: `curve = (R, R + s L t, N - s L e, N)`. So the curve leaves the root along `t` and reaches the nozzle along `e`: the thruster is the trunk's end, on the side opposite the flame, and the flame cannot run back along it. `s` below `cos 45°` keeps the bow going away from the root: every control point lies ahead of the root's plane at rest.

Radii: `sampleTube` from `k_thruster_root_share r` at the root to `r` at the tip. Samples `k_thruster_stalk_samples = 12`, for a longer bow. `thrusterTentaclePath`, the neck, the bell and the disc stay. The socket sphere, of the root radius, sits on the root.

MERC, `k_orb` in `k_mesh` only: from each pod's root a frustum to `center_mm`, `k_thruster_stilt_root_radius_mm` to `k_thruster_stilt_tip_radius_mm`, plus a sphere of the root radius on the root, in `armor_color`. The orb draws as today.

Numbers (engineering):
- `k_root_stagger_mm = 25`, `k_root_band_span = 0.9`, `k_root_shoulder_share = 0.75`, `k_root_foot_rise_mm = 90`, `k_root_sink_mm = 10`.
- `k_thruster_stiffness = 0.35`, `k_thruster_root_share = 1.3`.
- `k_thruster_stilt_root_radius_mm = 16`, `k_thruster_stilt_tip_radius_mm = 10`.

### Public API sketch

```cpp
// src/unbound/render/thruster_root.hpp
/// \brief Where a thruster grows from: the bone it rides, the point in the body frame at rest, a
///   little under the drawn surface, and the unit direction it leaves along, as components
///   `(right, forward, up)` of the bone's axes.
struct ThrusterRoot {
    Bone bone;
    FrameOffsetMm point{};
    Vec3<double> tangent{};
};

/// \brief One root per pod of `suitThrusters(suit)`, in that order.
/// \pre `suit` valid.
/// \detail Built once per suit from the drawn parts, whatever the faction. Rules:
///   - every chest pod but `k_shoulder`: `bone == k_pelvis`, `hip_up < point.up <= stow_floor_up`
///     (up to `k_root_sink_mm` along the normal); per side the roots' `|right|` rise strictly in
///     the order of the pods' `|right|`, so trunks do not cross at the root;
///   - `k_shoulder`: `bone == k_chest`, on the yoke or chest;
///   - foot roles: `bone` the pod's shin (`thrusterBone`), on that shin;
///   - left and right twins mirror exactly in `right`;
///   - `point` lies `k_root_sink_mm` inside the drawn surface along its normal, within 1 mm;
///   - `tangent` unit, turning less than 90 degrees from the outward normal, and `tangent · w >=
///     cos 45°`, `w` the unit direction from `point` to the pod's rest nozzle, whenever the normal
///     and `w` do not point apart.
///   A cast that misses is a programming error on a shipped suit, asserted by test. Thread safe,
///   deterministic.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);

// src/unbound/render/thruster_stalk.hpp
/// \brief How far a trunk's cubic handles reach, as a share of its span: small enough that a bow
///   goes away from its root, large enough to leave the root along its tangent (engineering).
inline constexpr double k_thruster_stiffness = 0.35;
/// \brief A trunk's radius at its root as a share of its stalk radius (engineering).
inline constexpr double k_thruster_root_share = 1.3;
/// \brief Pieces of a stalk's sampled path (engineering).
inline constexpr std::size_t k_thruster_stalk_samples = 12;
/// \brief A MERC stilt's radii (mm), at the root and at the orb (engineering).
inline constexpr double k_thruster_stilt_root_radius_mm = 16.0;
inline constexpr double k_thruster_stilt_tip_radius_mm = 10.0;

/// \brief A thruster stalk: its curve from the root to the nozzle, the root and the nozzle (world
///   mm), its unit exhaust axis and the tip radius.
struct ThrusterStalk {
    CubicSpan curve;
    Vec3<double> root_mm{};
    Vec3<double> nozzle_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
};

/// \brief The trunk from `root_mm`, leaving along `root_tangent`, to the outlet of the pod at
///   `center_mm` with exhaust `axis`.
/// \pre `root_tangent` and `axis` unit; `outlet_depth_mm >= 0`; `radius_mm > 0`; every input
///   finite. A root on the nozzle gives a curve of four equal points.
/// \detail `nozzle_mm = center_mm + outlet_depth_mm axis`, `L = |nozzle_mm - root_mm|`, `s =
///   k_thruster_stiffness`, `curve = (root_mm, root_mm + s L root_tangent, nozzle_mm - s L axis,
///   nozzle_mm)`. Consequences: the curve starts on the root along `root_tangent`; it ends on the
///   nozzle moving along `axis`, so the stalk arrives on the side opposite the flame; the nozzle
///   lies on the orb's outlet sphere exactly as an orb's does, so a flame starts where an orb's
///   flame starts; the nozzle moves continuously with `axis`. For `root_tangent == axis` along the
///   chord the curve is straight. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& root_mm,
                                          Vec3<double> const& root_tangent,
                                          Vec3<double> const& center_mm, Vec3<double> const& axis,
                                          double outlet_depth_mm, double radius_mm);

// src/unbound/render/entity_effects.hpp
/// \brief ThrusterPodPose gains `root_mm` and `root_tangent`: the pod's `thrusterRoots` entry on the
///   posed torso: `root_mm = restPointOn(suit, torso, root.bone, root.point)` in mm, `root_tangent =
///   F.right t.x + F.forward t.y + F.up t.z`, `F = torso.bones[root.bone]`, `t = root.tangent`,
///   unit. Every other field as today.
struct ThrusterPodPose;

/// \brief addThrusters, its pod bodies:
///   - `k_orb`: as today; with `model == k_mesh` also the stilt: a sphere of
///     `k_thruster_stilt_root_radius_mm` on `root_mm` and an oriented frustum from `root_mm` to
///     `center_mm`, radii `k_thruster_stilt_root_radius_mm` and `k_thruster_stilt_tip_radius_mm`, in
///     `armor_color`. `k_body` and `k_capsule` draw no stilt.
///   - `k_tentacle_stalk`, `k_antenna_stalk`: with `T = thrusterStalk(root_mm, root_tangent,
///     center_mm, axis, thrusterPodOutlet(spec.radius) depth, k_thruster_stalk_radius_mm)` and `Q =
///     sampleTube({T.curve}, k_thruster_stalk_samples, k_thruster_root_share T.radius_mm,
///     T.radius_mm)`: a socket sphere of `k_thruster_root_share T.radius_mm` at `T.root_mm`, the
///     stalk along `Q` as today, neck, bell and disc as today.
///   Every style fires alike: flames as today.
void addThrusters(...);
```

### Blast radius

| Header | Target | Dependents (`rdeps`) |
|---|---|---|
| `render/thruster_stalk.hpp` | `//src/unbound/render:thruster_stalk` | 20 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 18 |
| `render/thruster_root.hpp` | new leaf | about 19 |

All in the render subtree; nothing in `modelling`, which has 371 dependents. Expected size: `thruster_root.{hpp,cpp}` and test (new), `thruster_stalk.{hpp,cpp}` and test, `entity_effects.{hpp,cpp}` and test, `render/BUILD.bazel`, the comment of `tools/scene_viewer/scenes/faction_d_thrusters.sh`: 11 files; one module; about 120 coder turns.

## Acceptance criteria

- `suitThrusters(suit).size() == thrusterRoots(suit).size()` on every suit.
- Every root satisfies its role's rule above, on every suit.
- On every suit, for the rest pose and for each allowed jet of every pod, the trunk's samples stay ahead of the root: `(p - root) · tangent > 0` past the first sample.
- On every suit at rest no trunk sample's centre lies deeper than its radius plus `k_root_sink_mm` inside the drawn body.
- The nozzle and the flame's base equal today's for every faction: `center_mm + outlet_depth axis`.
- Every MERC pod in `k_mesh` draws its stilt; `k_body` and `k_capsule` draw none.
- `kernel_identity_test` is untouched, no snapshot version changes.
- The firing outcome of `thrusterFiring` is unchanged for the same inputs.

## Test contract

- `thrusterRoots`: each rule above on each suit, through public data (`suitGeometry`, `suitBody`, `bodyPartOutsideMm`): lower-back height band, side order, bone per role, mirror, sink within 1 mm, tangent unit and its two angle relations. Assert relations; catalogue no mm.
- `thrusterStalk`: `curve` by the formula; first control point the root, last the nozzle. Input classes: `axis` equal to the tangent; `axis` opposite the tangent; `axis` at 90 degrees; the root on the nozzle (four equal points, no NaN). The nozzle at `outlet_depth_mm` from `center_mm` along `axis`; continuity: a small turn of `axis` moves the nozzle by a small distance.
- `thrusterAntenna`, `thrusterTentaclePath`: their tests stand, on paths of the new shape.
- `thrusterPodPoses`: `root_mm` follows its bone: fixed in the bone's frame whatever `aim` and `motion`; `root_tangent` unit; every other field equal to before.
- `addThrusters` via `EntityRenderer`'s test seam as `entity_effects_test` does today: per style, draw counts for a stilt, no stilt outside `k_mesh`.
- Smoke: `tools/scene_viewer/scenes/faction_d_thrusters.sh generated/sv/thruster-tentacles/thrusters`.
- Do not test: the engineering constants' values, the bow's look.

## Playtest steps

- P-REN-52 `./play`, team CORE, each suit, third person from behind and the side at 3 m, standing. Correct: main trunks leave the lower back in a band above the glutes and bow out to their nozzles, shoulder trunks grow from the shoulder line, foot trunks from the lower shin; nothing floats. Wrong: a nozzle with no trunk, a trunk starting in the air or leaving through the thigh. Over-corrected: trunks so long they read as extra arms from 20 m.
- P-REN-53 Same, jet up, down, forward, sideways, dash; `suit_model mesh`. Correct: the end of each trunk swings to face its fire, the trunk following in one smooth bow; the flame leaves the trunk's end, away from it; flames start where the MERC orbs' start. Wrong: a trunk snapping between poses, a flame running along its own trunk, a fold or kink.
- P-REN-54 Repeat with team DEEP: ringed antennae, same roots, rings unbroken around the bow.
- P-REN-55 Team MERC, heavy then light, from behind at 3 m: every orb on a straight thin stilt from the body, orbs where they were. Wrong: a stilt through an orb's dish on the rest pose. Over-corrected: stilts reading as scaffolding at 20 m.
- The orchestrator rewrites P-REN-09 and P-REN-40 on landing.

## Sequencing

1. `thruster_root` leaf, BUILD, test. Builds alone, no caller.
2. `thruster_stalk`: new signature and `addThrusters` for CORE and DEEP, `ThrusterPodPose`, `thrusterPodPoses`, tests. One commit: signature and caller do not build split.
3. MERC stilts in `addThrusters`, tests.

Runs before `PLAN-pack-ridge-cut`. Shares `entity_effects.*` with `PLAN-core-domes-and-feet`, so those run serially. Disjoint from the DEEP plate plans, `PLAN-deep-optic-line` and `PLAN-funnel-panel-polish`.

## Out of scope / follow-ups

- Moving pods nearer the body, if the trunks read too long (the developer chose to keep positions).
- ISSUE 26-11-02-07: delete it and its `\todo` here. Stripe leftovers on a bow, if any, go in a new issue. The mains' firing rule still treats the old pack as an obstacle: harmless, see `PLAN-pack-ridge-cut`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only; pods, firing and flames unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
