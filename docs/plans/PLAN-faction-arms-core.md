# PLAN-faction-arms-core: CORE tentacle arms

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in full in `docs/plans/PLAN-faction-style-axis.md` ("Developer brief"); this plan implements:
> Arm design:
> • CORE: like current aux arms: stretchy round tentacles with three glowing lines for all arms (positions of end effector remains exactly the same)
> • MERC: like current utility arm (cylinders and balls) aux arms out of scope for now.

Decisions taken with the developer (from the series plan): arm bodies in the team (armour) colour, glowing lines in the player colour; the faction styles apply to the `mesh` suit model only; MERC keeps its jointed arms and today's striped auxiliary tubes.
Concept sources: `docs/background/core.md` "Suit style" ("**Arms.** Tentacles. Very elastic: they extend and contract a long way and stay strong. Three-pronged grippers." and "**Bioluminescent stripes.** ... on an arm, every 120° around its circumference"); `docs/background/suit.md` "Systems" (utility arm, heavy back layout). No `guidance/` row covers arm art.
Depends on: `PLAN-faction-style-axis` (landed). Followed by `PLAN-faction-arms-deep` and `PLAN-faction-thrusters`, which reuse this plan's `tube_path` leaf and `addStripedTube`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A CORE suit's utility arm and, on the heavy, its large (heavy-weapon) arm are drawn as smooth round tentacles with three glowing stripes 120 degrees apart, the look today's auxiliary tubes already have, so a CORE fighter reads as grown and kraken-like at a glance.
The gripper sits exactly where it sits today, so every hold, throw, grab and clearance the arm layout search established still holds; only the chain between the pack and the gripper changes.
The curve and striped-tube helpers are the shared base the DEEP arms and the thruster stalks reuse.

## Scope

- In:
  - New render leaf `tube_path.hpp/.cpp`: a knot spline through points (`knotSpline`), cubic span evaluation, a sampled tube path with transported frames, radius taper and arc length (`sampleTube`), and a point on the path by arc length (`tubeSampleAt`).
  - `entity_effects`: `robotArmCurve` (the knots of the utility or large arm: today's joints, then the gripper hub), `gripperMeshDraws` (the gripper part of `armMeshDraws` alone), `addStripedTube` (a sampled path drawn as a round tube with three glowing stripes).
  - `RobotArmStyle::k_tentacle`; the CORE row of `factionStyle` uses it. `addArm` and `addCarrierArms` draw `k_tentacle` arms in the `mesh` model: a root collar, the striped tube along the curve, then the gripper's mesh draws as today.
  - A scene script with the arms of all three factions.
- Out (non-goals and follow-ups):
  - The gripper's own look (CORE's three prongs, ISSUE 26-09-30-01) and joint art (ISSUE 26-09-07-07): the gripper draws exactly as today.
  - The auxiliary tubes (CORE and MERC keep `AuxArmStyle::k_striped_tube`; ISSUE 26-10-19-03 stays open).
  - Any change to `armPose`, `largeArmPose`, the gripper poses, the arm layout search or the hold tables (animation and modelling untouched).
  - The `body` and `capsule` models, the 2D renderer.
  - A swept GPU mesh for tubes (ISSUE 26-10-19-03 (d)): this plan draws primitives, as `addTubeArms` does.

## Current state

- `src/unbound/render/entity_effects.hpp/.cpp`:
  - `addArm` (cpp ~600): in `k_mesh` one `addArmMeshDraws(armMeshDraws(..., RobotArm::k_utility), body_color, armor_color, effect_color)`; other models cylinders and spheres in the darkened player colour.
  - `addCarrierArms` (cpp ~969): side-arm harness, melee rail, `addTubeArms`, then the large arm; in `k_mesh` `addArmMeshDraws(armMeshDraws(..., RobotArm::k_large))`.
  - `armMeshDraws` (hpp ~177, cpp ~1291): for `A` the arm pose (`armPose` / `largeArmPose`) and `G` its gripper pose, in order the joint balls `A.joint[i]` (`i < n`), the segments (the last ending at `G.hub_center`), the hub ball, the gripper parts; each matched to an uploaded arm mesh by size, else a fallback primitive.
  - `addTubeArms` (cpp ~838): today's striped tubes: per piece a sphere and a cylinder (box where flattened) in `armor_color`, three stripe chains (sphere + cylinder, radius `ρ = π r / k_tube_draw_sides`) at angle `2πk/3`, offset `r + ρ/2`, in `body_color` glowing `glowForAlpha(k_glow_tube_stripe, 1)`; `tubeDrawSegments` (frames transported from world up).
- `src/unbound/animation/arm_pose.hpp`: `ArmPose{joint[4], segment_count, segment_radius}`; `large_arm_pose.hpp`: `LargeArmPose{joint[3], segment_radius, holding}`; `gripper_pose.hpp`: `GripperPose{hub_center, hub_radius, parts, count, grip}`, `utilityGripperPose`, `largeGripperPose`.
- `src/unbound/render/faction_style.hpp` (`PLAN-faction-style-axis`): `RobotArmStyle{k_jointed}`, every row `FactionStyle{}`; `SuitMeshTable::faction` is the faction of the table the renderer passes.
- `src/unbound/render/entity_renderer.hpp`: `addOrientedFrustum(start, end, start_r, end_r, color, glow)`, `addOrientedCylinder(center, axis, r, half_length, color, glow)`, `addSphere(center, r, color, glow)`.
- Issues touched, not closed: ISSUE 26-09-07-07, 26-09-30-01, 26-10-19-03, 26-10-12-01 (no draw sink: the draw helpers stay untested beyond their pure inputs).

## Design

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- New leaf `src/unbound/render/tube_path.hpp` + `tube_path.cpp`, target `//src/unbound/render:tube_path`, deps `//unbound/common:vec3` only. Namespace `unbound::render`. Pure geometry plus the tentacle tuning constants (engineering, judged in pictures):
  - `k_tentacle_samples_per_span = 8` (pieces per knot span; a utility arm has 3 spans, 24 pieces, like a 16-piece aux tube per similar length).
  - `k_tentacle_tip_share = 0.8` (the tip radius as a share of the root radius; the hub ball, `6/5 r`, covers the end).
- The curve (decided): a knot spline through the arm's own joints and the gripper hub, so it passes exactly through every point the arm layout search placed and cleared, deviates from the old straight segments by at most a third of a span's chord (`knotSpline` \detail), and ends on `G.hub_center`, the gripper's root: the gripper itself is unchanged. Knot tangents: the chord at each end, the neighbours' chord at interior knots (C1 in direction).
- `entity_effects` gains the dep `:tube_path` and:
  - `robotArmCurve(...)`: the knots and radii. Utility arm: `A.joint[0 .. n-1]` then `G.hub_center` (`n = A.segment_count`). Large arm: `joint[0]`, `joint[1]`, then the hub. Root radius `A.segment_radius`, tip radius `k_tentacle_tip_share` of it. `nullopt` for `k_large` on a suit without a large arm.
  - `gripperMeshDraws(...)`: `armMeshDraws`'s draws from the hub ball on (hub ball, then parts), with the same matching and fallback rules. Implement both through one internal routine so they cannot drift.
  - `addStripedTube(renderer, path, body_color, stripe_color, stripe_glow)`.
  - `addArm`, `k_mesh`, style `factionStyle(meshes.faction).arms`, an exhaustive `switch`: `k_jointed` today's draw; `k_tentacle`: with `C = robotArmCurve(..., k_utility)` and `P = sampleTube(knotSpline(C.knots_mm), k_tentacle_samples_per_span, C.root_radius_mm, C.tip_radius_mm)`: `addSphere(C.knots_mm.front(), C.root_radius_mm * k_arm_root_joint_radius_scale, armor_color)` (the collar on the pack), `addStripedTube(P, armor_color, body_color, glowForAlpha(k_glow_tube_stripe, 1))`, then `addArmMeshDraws(gripperMeshDraws(..., k_utility), body_color, armor_color, effect_color)`.
  - `addCarrierArms`, `k_mesh`, the large arm: the same with `RobotArm::k_large` (no change when the suit has no large arm).
  - The non-mesh models are untouched for every style.
- `faction_style.hpp`: `RobotArmStyle` gains `k_tentacle`; `factionStyle(k_core).arms = k_tentacle`; MERC and DEEP keep `k_jointed`. `faction_style_test.cc` changes its "every row is `FactionStyle{}`" case to the new rows. `SuitMeshStyle` is unchanged, so the mesh upload still builds one set per suit.
- Colours: tube body `armor_color` (the agent's resolved team colour), stripes `body_color` (the player colour), as the auxiliary tubes; the collar `armor_color`; the gripper as today (`suitMeshPalette`).
- Draw cost (measured, not promised): a utility tentacle is 24 frustums, 23 interior spheres, 2 end spheres and 3 x 24 stripe cylinders, about 120 primitives; the heavy's large arm about 80. The art critic's lineup and the bench (`tools/bench`) show whether it matters; ISSUE 26-10-19-03 (d) owns the swept-mesh follow-up.
- New scene script `tools/scene_viewer/scenes/faction_b_arms.sh`: per faction (`--ego-team 0`, `1`, `2`) a heavy with its default loadout from the back at 3 m at 200 ms (`carriers_a_heavy_back.sh`'s setup), a medium in the throw cycle from the side at 3 m (`arm_a_throw.sh`'s `--do`), and a light at idle from the side; 1280x720, mesh model. Header comment: correct = CORE arms one smooth round tube from the pack to the gripper with three glowing stripes following it, gripper and held items where MERC's are; wrong = kinks or gaps at the old joints, the tube missing the hub, stripes off the tube, a CORE arm through the helmet.
- No config key, binding, wire or map change. No new edge outside the render package.

### Public API sketch

```cpp
// src/unbound/render/tube_path.hpp
namespace unbound::render {

/// \brief Pieces per knot span of a tentacle's sampled path (engineering).
inline constexpr std::size_t k_tentacle_samples_per_span = 8;
/// \brief A tentacle's tip radius as a share of its root radius (engineering).
inline constexpr double k_tentacle_tip_share = 0.8;

/// \brief One cubic Bezier span: its four control points (world mm).
struct CubicSpan {
    std::array<Vec3<double>, 4> control_mm{};
};

/// \brief The point of `span` at parameter `t` (Bernstein form). `t` outside [0, 1] is
///   extrapolated by the same polynomial. Pure.
[[nodiscard]] Vec3<double> cubicSpanPoint(CubicSpan const& span, double t);

/// \brief The spline through `knots`, one span per consecutive pair.
/// \pre every knot finite.
/// \detail Knots closer than 1e-6 mm to the previous kept knot are dropped first; with fewer than
///   two left the result is empty. With the kept knots `K_0 .. K_m` (`m >= 1`), `d_i = |K_{i+1} -
///   K_i|` and the unit tangents `T_0 = unit(K_1 - K_0)`, `T_m = unit(K_m - K_{m-1})`, `T_i =
///   unit(K_{i+1} - K_{i-1})` for `0 < i < m` (when that difference is shorter than 1e-9 mm,
///   `unit(K_i - K_{i-1})`): span `i` is `(K_i, K_i + T_i d_i / 3, K_{i+1} - T_{i+1} d_i / 3,
///   K_{i+1})`. Consequences: `m` spans; span `i` starts on `K_i` and ends on `K_{i+1}`; at every
///   interior knot the two spans' tangent directions are equal (both `T_i`); two knots give the
///   straight segment; every point of span `i` lies within `d_i / 3` of the segment `K_i K_{i+1}`
///   (the curve lies in its control polygon's hull). Pure, deterministic.
[[nodiscard]] std::vector<CubicSpan> knotSpline(std::span<Vec3<double> const> knots);

/// \brief One sample of a tube along a curve: its centre, unit tangent, the transported unit
///   frame `normal`, `across` (`across = cross(tangent, normal)`), its radius and its arc length
///   from the path's start (chord sum).
struct TubeSample {
    Vec3<double> center_mm{};
    Vec3<double> tangent{};
    Vec3<double> normal{};
    Vec3<double> across{};
    double radius_mm = 0.0;
    double arc_mm = 0.0;
};

/// \brief `spans` sampled into a tube path, `samples_per_span` pieces per span.
/// \pre `samples_per_span >= 1`; `root_radius_mm >= 0`, `tip_radius_mm >= 0`; every control point
///   finite.
/// \detail Empty `spans`: empty result. Otherwise the points `cubicSpanPoint(span_s, j / n)` for
///   every span in order and `j = 0 .. n - 1` (`n = samples_per_span`), then the last span's end
///   point: `n * spans.size() + 1` samples, the first on the first span's start, the last on the
///   last span's end. `arc_mm`: 0 at the first, then the running sum of the distances between
///   consecutive centres; with `L` the last sample's `arc_mm`, `radius_mm = root + (tip - root)
///   arc / L` (`root` everywhere when `L == 0`). `tangent`: the unit chord to the next sample (the
///   last sample: from the previous one); a chord shorter than 1e-9 mm keeps the previous
///   sample's tangent (the first sample: world `+x`). `normal`: for the first sample world `+z`
///   made orthogonal to the tangent (world `+x` when that is shorter than 1e-6), for every later
///   sample the previous `normal` made orthogonal to this tangent (the previous `across` when
///   that is shorter than 1e-6), normalised; `across = cross(tangent, normal)`. Every frame is
///   orthonormal and right-handed. Pure, deterministic.
[[nodiscard]] std::vector<TubeSample> sampleTube(std::span<CubicSpan const> spans,
                                                 std::size_t samples_per_span,
                                                 double root_radius_mm, double tip_radius_mm);

/// \brief The sample of `path` at arc length `arc_mm`, clamped to `[0, L]` (`L` the last
///   sample's `arc_mm`): `center_mm` and `radius_mm` linear between the two samples around it,
///   `tangent`, `normal`, `across` those of the lower one, `arc_mm` the clamped arc. At a sample's
///   own arc it returns that sample.
/// \pre `path` non-empty, its `arc_mm` non-decreasing (as `sampleTube` makes it).
[[nodiscard]] TubeSample tubeSampleAt(std::span<TubeSample const> path, double arc_mm);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/entity_effects.hpp (new)

/// \brief The tentacle curve of a robot arm: the knots it passes through (world mm, root first,
///   the gripper hub last) and its root and tip radius.
struct RobotArmCurve {
    std::vector<unbound::Vec3<double>> knots_mm;
    double root_radius_mm = 0.0;
    double tip_radius_mm = 0.0;
};

/// \brief The tentacle curve of `arm` of `state`; nullopt for `k_large` on a suit without a
///   large arm (light, medium).
/// \pre as `armMeshDraws`.
/// \detail `k_utility`: `A = armPose(state, aim, now, flags, motion, presentation,
///   flag_presentation)`, `G = utilityGripperPose(...)` with the same arguments: knots
///   `A.joint[0 .. A.segment_count - 1]` then `G.hub_center` (`A.segment_count + 1` knots).
///   `k_large`: `A = largeArmPose(state, aim, now, motion, presentation)`, `G =
///   largeGripperPose(...)`: knots `A.joint[0]`, `A.joint[1]`, `G.hub_center`. Both: `root_radius_mm
///   = A.segment_radius` in mm, `tip_radius_mm = k_tentacle_tip_share * root_radius_mm`.
///   So the curve starts at the arm's root and ends at the hub `armMeshDraws` draws. Pure.
[[nodiscard]] std::optional<RobotArmCurve> robotArmCurve(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation,
    unbound::BodyMotion const& motion, RobotArm arm);

/// \brief The gripper's part of `armMeshDraws(same arguments)`: the hub ball at `G.hub_center`
///   of `G.hub_radius`, then `G.parts[0 .. G.count)`, matched and falling back exactly as there.
///   `draws` equals the matched draws `armMeshDraws` emits from the hub ball on, in the same
///   order; the fallback lists hold only gripper elements. All lists empty for `k_large` without
///   a large arm. Pure.
/// \pre as `armMeshDraws`.
[[nodiscard]] ArmMeshDraws gripperMeshDraws(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now,
    std::span<unbound::FlagState const> flags,
    std::span<unbound::FlagPresentation const> flag_presentation, unbound::BodyMotion const& motion,
    SuitMeshTable const& meshes, RobotArm arm);

/// \brief Draws `path` as a round tube with three glowing stripes. Nothing for fewer than two
///   samples.
/// \detail Body, in `body_color`: per consecutive sample pair `j, j + 1` one `addOrientedFrustum`
///   from centre `j` (radius `r_j`) to centre `j + 1` (radius `r_{j+1}`), skipped when shorter
///   than 1e-6 mm; a sphere of `r_j` at every sample (ends included) closes the joints.
///   Stripes, in `stripe_color` glowing `stripe_glow`: for `k = 0, 1, 2`, `θ = 2πk / 3`, the
///   points `c_j + across_j (r_j + ρ_j / 2) cos θ + normal_j (r_j + ρ_j / 2) sin θ` with `ρ_j =
///   π r_j / k_tube_draw_sides` (one tube side wide, as `addTubeArms`), one `addOrientedCylinder`
///   of radius `ρ_j` between consecutive points (no spheres). Lighting unchanged.
void addStripedTube(unbound::render3d::EntityRenderer& entity_renderer,
                    std::span<TubeSample const> path, SDL_FColor body_color,
                    SDL_FColor stripe_color, float stripe_glow);
```

`addArm`'s and `addCarrierArms`'s `\brief` gain one clause each, as in Design: "`k_mesh` with `factionStyle(meshes.faction).arms == k_tentacle`: the collar sphere, `addStripedTube` of the sampled `robotArmCurve`, then `gripperMeshDraws` as the `k_jointed` branch draws them".

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief ... `k_tentacle`: a round tube with three glowing stripes along a spline through the
///   arm's joints to the gripper hub (`addArm`, `addCarrierArms`).
enum class RobotArmStyle : std::uint8_t { k_jointed, k_tentacle };
/// \brief ... rows: CORE `arms = k_tentacle`; every other field and row as `FactionStyle{}`.
[[nodiscard]] constexpr FactionStyle factionStyle(Faction faction);
```

### Blast radius

Static count from the BUILD files (`python3 /home/claude/rdeps.py`, `bazel query` was unreachable from the planning session):

| Target | Dependents |
|---|---|
| `//src/unbound/render:tube_path` (new) | 0, then `entity_effects` and its 18 |
| `//src/unbound/render:entity_effects` | 18 |
| `//src/unbound/render:faction_style` | after `PLAN-faction-style-axis`: the dependents of `suit_mesh` (24), `entity_effects` (18) and `debris` (29), largely overlapping |

No widely included header changes (`entity_visual_tuning`, 52, and `glow_tuning`, 48, are only read; the new constants live in `tube_path.hpp`). Expected size: 3 new files (`tube_path.hpp/.cpp`, `tube_path_test.cc`) plus the scene script, 6 changed (`render/BUILD.bazel`, `entity_effects.hpp/.cpp`, `arm_mesh_draws_test.cc` or `entity_effects_test.cc` for the new pure functions, `faction_style.hpp`, `faction_style_test.cc`); one module; about 70 coder turns.

## Acceptance criteria

- `knotSpline`, `sampleTube`, `tubeSampleAt` behave as their Doxygen states.
- For every suit, at rest and through a throw cycle, a flag grab and the heavy's large-arm ready pose: `robotArmCurve`'s first knot is the arm's root joint and its last knot is the gripper hub `armMeshDraws` uses; the sampled path's first centre equals the first knot and its last centre the hub (1e-6 mm).
- `gripperMeshDraws(...).draws` equals the tail of `armMeshDraws(...).draws` from the hub ball on, for the utility and the large arm of every suit (the gripper is drawn exactly where and as before).
- `factionStyle(k_core).arms == k_tentacle`; MERC and DEEP rows unchanged; every other field unchanged.
- In the mesh model a CORE agent's utility arm and (heavy) large arm draw as the collar, the striped tube and the gripper; MERC and DEEP agents and every `body`/`capsule` draw are unchanged.
- `faction_b_arms.sh` runs; the art critic sees round CORE tentacles with three stripes ending in the unchanged gripper, MERC arms as before.
- `bazel build //...`, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `cubicSpanPoint`: `t = 0` and `t = 1` give the first and last control point; a span whose four controls are collinear and evenly spaced gives the linear interpolation at every `t`.
- `knotSpline`: classes: 0 or 1 knot (empty); 2 knots (one span, a straight segment: interior controls on the chord at one third and two thirds); 3 and 4 knots in a bent configuration; knots with a repeated point (dropped; the result equals the one without the repeat); all knots equal (empty). Relations: span count is kept knots minus one; span `i` starts on knot `i` and ends on knot `i + 1`; at each interior knot the end tangent of span `i - 1` (`c3 - c2`) and the start tangent of span `i` (`c1 - c0`) are parallel and point the same way; every sampled point of span `i` lies within `d_i / 3` of the chord segment. Do not pin control-point coordinates beyond these relations.
- `sampleTube`: empty spans (empty); one span with `n = 1` (two samples); several spans: sample count `n * spans + 1`; first and last centres on the spans' ends; `arc_mm` starts at 0 and never decreases, the last equals the sum of the chord lengths; radius at the first sample `root`, at the last `tip`, linear in arc; root equal to tip gives a constant radius; every frame orthonormal and right-handed (1e-9); a straight path keeps one frame along it; a path through a vertical tangent keeps a finite frame. Precondition violation `samples_per_span == 0`: undefined, not tested.
- `tubeSampleAt`: arc below 0 and above `L` clamp to the ends; a sample's own arc returns that sample; mid-way between two samples the centre and radius are the averages.
- `robotArmCurve`: on a light, medium and heavy at rest and in a throw (states built as `arm_mesh_draws_test.cc` builds them): knot count `segment_count + 1` (utility) and 3 (large, heavy only); `nullopt` for the large arm of the light and medium; first knot the pose's `joint[0]`, last knot the gripper pose's `hub_center`; `tip_radius_mm = k_tentacle_tip_share * root_radius_mm`.
- `gripperMeshDraws`: equals the suffix of `armMeshDraws` from the hub ball on (draw by draw: mesh index and frame), for both arms of every suit, and its fallbacks are the gripper's (none on the shipped suits, where every element matches).
- `factionStyle`: CORE `arms == k_tentacle`, the rest of every row `FactionStyle{}`'s.
- Smoke: `faction_b_arms.sh` through the scene viewer (the orchestrator's run, judged by the art critic).
- Do not test: `addStripedTube`'s draws (no draw sink, ISSUE 26-10-12-01), the tuning constants' values, the stripe offset.

## Playtest steps

`P-ARM-<NN>` (the orchestrator numbers them):
1. `./play`, local match, team CORE (team 1), heavy, default loadout; third person (`bind_toggle_view`), graphics `suit_model mesh`. Throw a grenade, grab the enemy flag, switch to the mortar and fire. Correct: the utility arm and the large arm are smooth round tubes from the pack to the gripper, three faint stripes running along them, the gripper and the held items exactly where a MERC suit's are; the arm bends where the old joints were without kinks. Wrong: visible straight segments or gaps, stripes detaching at bends, the tube ending short of or past the gripper, the arm passing through the helmet or the held gun. Over-corrected: arms so thick or glowing that they hide the held weapon.
2. The same as DEEP (team 2) and in a free-for-all (MERC): arms look as before this plan.
3. `self_view high`, first person, throw and grab: the CORE tentacle enters view as smoothly as the MERC arm did, no flicker of the stripes.

## Sequencing

1. `tube_path.hpp/.cpp` + `cc_library` + `tube_path_test.cc` + `cc_test` (green on its own).
2. `entity_effects`: dep `:tube_path`; `RobotArmCurve`, `robotArmCurve`, `gripperMeshDraws` (refactor `armMeshDraws` to share the gripper routine; existing tests stay green), `addStripedTube`; their tests.
3. `faction_style.hpp`: `k_tentacle`, the CORE row; update `faction_style_test.cc`; the `k_tentacle` branches in `addArm` and `addCarrierArms` in the same step (the exhaustive `switch` needs them).
4. `faction_b_arms.sh`.

Runs after `PLAN-faction-style-axis`. Disjoint from `PLAN-faction-skins`, the helmet and armour plans except for `faction_style.hpp`/`faction_style_test.cc` (one-line row edits; merge conflicts only). Must land before `PLAN-faction-arms-deep` and `PLAN-faction-thrusters`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering constants named as such; radii from the arm poses).
- [x] No new dependency edge violates MAP.md; no include cycle (`tube_path` is a leaf over `common:vec3`).
- [x] Blast radius filled in (static count); no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
