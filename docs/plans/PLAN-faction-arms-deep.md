# PLAN-faction-arms-deep: DEEP telescoping arms with glowing rings

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in full in `docs/plans/PLAN-faction-style-axis.md` ("Developer brief"); this plan implements:
> • DEEP: new design: extending segments with glowing rings where the conic segments meet. Can get very short (ring next to ring) or extend far. Size and form roughly like CORE

Decisions taken with the developer (from the series plan): arm bodies in the team (armour) colour, glowing rings in the player colour; the faction styles apply to the `mesh` suit model only; the DEEP design covers every robot arm of the suit: the utility arm, the heavy's large arm and the auxiliary tubes.
Concept sources: `docs/background/deep.md` "Suit style" ("**Arms.** Telescoping segments with real joints. The utility arm ends in a four-digit hand."; "Emissives sit in small status slits"; "Sharp corners and segments everywhere"); `docs/background/suit.md` "Systems" (utility and auxiliary arms). No `guidance/` row covers arm art.
Depends on: `PLAN-faction-style-axis` and `PLAN-faction-arms-core` (its `tube_path` leaf, `robotArmCurve`, `gripperMeshDraws` and the style switch in `addArm`/`addCarrierArms`). Followed by `PLAN-faction-thrusters`, which reuses `telescopeTube` and `addTelescopingTube` for DEEP's antenna stalks.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A DEEP suit's arms read as mining machinery: every robot arm (utility, large, auxiliary) is a chain of conic sleeves that telescope along the same curve CORE's tentacles follow, with a glowing ring wherever two sleeves meet. A folded or short arm compresses its sleeves until ring sits next to ring; a stretched arm spreads them.
DEEP's look then no longer borrows CORE's striped tubes or MERC's ball joints, and the three factions' arms read apart at a glance.

## Scope

- In:
  - `tube_path`: `telescopeTube` (a sampled path cut into equal-arc conic sleeves and the rings between them) and the telescope tuning constants.
  - `entity_effects`: `addTelescopingTube` (draws a `TelescopeTube`); `RobotArmStyle::k_telescoping` in `addArm` and `addCarrierArms`; `AuxArmStyle::k_telescoping` in `addTubeArms`, which takes the aux style as a new parameter.
  - The DEEP row of `factionStyle`: `arms = k_telescoping`, `aux_arms = k_telescoping`.
  - DEEP rows added to `faction_b_arms.sh`'s header comment (the script already shoots team 2) and a new tube-switch scene for all factions.
- Out (non-goals and follow-ups):
  - DEEP's four-digit hand and the gripper's look (ISSUE 26-09-30-01): the gripper draws as today.
  - Sleeves that slide in time (animated extension): the sleeve layout is a function of the current curve length only.
  - Any change to poses, tube curves, the arm layout search, the hold tables.
  - MERC auxiliary arms (stay `k_striped_tube`), the `body`/`capsule` models, the 2D renderer.

## Current state

- After `PLAN-faction-arms-core`: `src/unbound/render/tube_path.hpp` (`CubicSpan`, `cubicSpanPoint`, `knotSpline`, `TubeSample`, `sampleTube`, `tubeSampleAt`, `k_tentacle_samples_per_span`, `k_tentacle_tip_share`); `entity_effects.hpp` `RobotArmCurve`, `robotArmCurve`, `gripperMeshDraws`, `addStripedTube`; `addArm` and `addCarrierArms` switch on `factionStyle(meshes.faction).arms` (`k_jointed`, `k_tentacle`).
- `addTubeArms(renderer, state, presentation, aim, now, motion, model, armor_color, body_color)` (entity_effects.hpp ~628, cpp ~838): its one caller is `addCarrierArms`; draws each `tubeCurves(...)` curve (`TubeCurve{control_mm[4], radius_mm, base_flatten, slot, side, attached}`, animation/tube_switch.hpp) as today's striped tube.
- `faction_style.hpp`: `AuxArmStyle{k_striped_tube}`, `RobotArmStyle{k_jointed, k_tentacle}`.
- `entity_renderer.hpp`: `addOrientedFrustum`, `addOrientedCylinder` (with `glow`).
- Issues touched, not closed: ISSUE 26-10-19-03 (tubes read as rails; the DEEP tubes are a new look on the same curves), 26-10-12-01 (no draw sink).

## Design

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- The curve: the same path CORE draws. Robot arms: `sampleTube(knotSpline(C.knots_mm), k_tentacle_samples_per_span, C.root_radius_mm, C.tip_radius_mm)` with `C = robotArmCurve(...)`. Auxiliary tubes: per `TubeCurve` `T`, `sampleTube({CubicSpan{T.control_mm}}, k_tube_draw_segments, T.radius_mm, T.radius_mm)` (round: the flattened base of the striped tube is not drawn for telescopes).
- Sleeves (decided): `N` sleeves of equal arc length `L / N` along the path (`L` its length), sleeve `k` a straight frustum from the path point at arc `kL/N` to the point at arc `(k+1)L/N`, starting at the path's radius there and narrowing to `k_telescope_cone_share` of it: each sleeve tapers and the next starts wider again, the step covered by the ring. A ring at every interior junction (`N - 1` rings): a short glowing cylinder about the path's tangent there, radius `k_telescope_ring_radius_share` of the path radius, half width `k_telescope_ring_half_width_share` of it. Equal spacing makes "ring next to ring" emerge on its own when the arm is short (`L / N` near the ring width) and wide gaps when it is long; when `L / N` is below the ring width the rings overlap (drawn as they fall, no clamping).
- Constants in `tube_path.hpp` (engineering, judged in pictures): `k_telescope_cone_share = 0.85`, `k_telescope_ring_radius_share = 1.15`, `k_telescope_ring_half_width_share = 0.2`, `k_telescope_utility_sleeves = 6`, `k_telescope_large_sleeves = 5`, `k_telescope_aux_sleeves = 5`.
- `entity_effects`:
  - `addTelescopingTube(renderer, tube, body_color, ring_color, ring_glow)`: each sleeve one `addOrientedFrustum` in `body_color`; each ring one `addOrientedCylinder` in `ring_color` glowing `ring_glow`.
  - `addArm` / `addCarrierArms`, `k_telescoping`: the collar sphere (as `k_tentacle`), `addTelescopingTube(telescopeTube(P, k_telescope_utility_sleeves / k_telescope_large_sleeves), armor_color, body_color, glowForAlpha(k_glow_tube_stripe, 1))`, then `gripperMeshDraws` as for `k_tentacle`.
  - `addTubeArms` gains `AuxArmStyle aux_style` (last parameter); `addCarrierArms` passes `factionStyle(meshes.faction).aux_arms`. In `k_mesh`: `k_striped_tube` today's draw; `k_telescoping`: per curve `addTelescopingTube(telescopeTube(P_T, k_telescope_aux_sleeves), armor_color, body_color, glowForAlpha(k_glow_tube_stripe, 1))`. In `k_body` and `k_capsule` today's draw for every style.
- `faction_style.hpp`: `RobotArmStyle` gains `k_telescoping`, `AuxArmStyle` gains `k_telescoping`; DEEP row `arms = k_telescoping`, `aux_arms = k_telescoping`. `SuitMeshStyle` unchanged (no mesh rebuild).
- Draw cost (measured, not promised): a utility arm 6 frustums + 5 rings + collar + gripper, far below the CORE tentacle; four aux tubes 4 x (5 + 4).
- New scene script `tools/scene_viewer/scenes/faction_c_tubes.sh`: `tubes_a_switch.sh`'s medium and heavy switch sequence, mesh model only, once per `--ego-team 0, 1, 2`, back and side cameras. Header comment: correct = DEEP tubes compress to stacked rings when folded at rest and spread while carrying a gun to the hand-over, rings at sleeve joints only, sleeves continuous along the curve; CORE and MERC tubes as before; wrong = sleeves detached from each other, rings floating off the tube, a telescope through the pack. Add DEEP's expected look to `faction_b_arms.sh`'s header.
- No config key, binding, wire or map change. No new edge.

### Public API sketch

```cpp
// src/unbound/render/tube_path.hpp (added)

/// \brief A telescope sleeve's end radius as a share of its start radius (engineering).
inline constexpr double k_telescope_cone_share = 0.85;
/// \brief A telescope ring's radius as a share of the path radius at its junction (engineering).
inline constexpr double k_telescope_ring_radius_share = 1.15;
/// \brief A telescope ring's half width along the path as a share of the path radius
///   (engineering).
inline constexpr double k_telescope_ring_half_width_share = 0.2;
/// \brief Sleeves of the utility arm, the large arm and an auxiliary tube (engineering).
inline constexpr std::size_t k_telescope_utility_sleeves = 6;
inline constexpr std::size_t k_telescope_large_sleeves = 5;
inline constexpr std::size_t k_telescope_aux_sleeves = 5;

/// \brief One sleeve: a straight frustum from `start_mm` (radius `start_radius_mm`) to `end_mm`
///   (radius `end_radius_mm`).
struct TelescopeSleeve {
    Vec3<double> start_mm{};
    Vec3<double> end_mm{};
    double start_radius_mm = 0.0;
    double end_radius_mm = 0.0;
};

/// \brief One ring: a short cylinder centred on `center_mm` about the unit `axis`.
struct TelescopeRing {
    Vec3<double> center_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
    double half_width_mm = 0.0;
};

/// \brief A telescoping tube: its sleeves root to tip and the rings between them.
struct TelescopeTube {
    std::vector<TelescopeSleeve> sleeves;
    std::vector<TelescopeRing> rings;
};

/// \brief `path` cut into `sleeve_count` sleeves of equal arc length with a ring at every
///   interior junction.
/// \pre `sleeve_count >= 1`; `path` as `sampleTube` makes it (non-decreasing `arc_mm`).
/// \detail Fewer than two samples or `L == 0` (`L` the last sample's `arc_mm`): empty. Otherwise
///   with `N = sleeve_count`, `a_k = k L / N` and `S_k = tubeSampleAt(path, a_k)`: sleeve `k`
///   (`k = 0 .. N - 1`) is `{S_k.center_mm, S_{k+1}.center_mm, S_k.radius_mm,
///   k_telescope_cone_share * S_k.radius_mm}`; ring `k` (`k = 1 .. N - 1`, `N - 1` rings in that
///   order) is `{S_k.center_mm, S_k.tangent, k_telescope_ring_radius_share * S_k.radius_mm,
///   k_telescope_ring_half_width_share * S_k.radius_mm}`. Consequences: the first sleeve starts
///   on the path's first centre and the last ends on its last centre; sleeve `k` ends where sleeve
///   `k + 1` starts, on ring `k + 1`'s centre; every sleeve's chord is at most `L / N`; each ring
///   is wider than both sleeve ends it covers; scaling `L` (same shape) scales the spacing, not
///   the count. Pure, deterministic.
[[nodiscard]] TelescopeTube telescopeTube(std::span<TubeSample const> path,
                                          std::size_t sleeve_count);
```

```cpp
// src/unbound/render/entity_effects.hpp (added / changed)

/// \brief Draws `tube`: each sleeve one `addOrientedFrustum` in `body_color` (skipped when its
///   ends are closer than 1e-6 mm), each ring one `addOrientedCylinder` of its radius and half
///   width about its axis in `ring_color` glowing `ring_glow`. Lighting unchanged.
void addTelescopingTube(unbound::render3d::EntityRenderer& entity_renderer,
                        TelescopeTube const& tube, SDL_FColor body_color, SDL_FColor ring_color,
                        float ring_glow);

/// \brief (addTubeArms, changed) ... `aux_style` picks the `k_mesh` draw: `k_striped_tube` the
///   striped tube above; `k_telescoping` per curve `T` `addTelescopingTube(telescopeTube(
///   sampleTube({CubicSpan{T.control_mm}}, k_tube_draw_segments, T.radius_mm, T.radius_mm),
///   k_telescope_aux_sleeves), armor_color, body_color, glowForAlpha(k_glow_tube_stripe, 1))`.
///   `k_body` and `k_capsule` ignore it.
void addTubeArms(unbound::render3d::EntityRenderer& entity_renderer,
                 unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                 unbound::WeaponAim const& aim, unbound::TickPoint now,
                 unbound::BodyMotion const& motion, SuitModel model, SDL_FColor armor_color,
                 SDL_FColor body_color, AuxArmStyle aux_style);
```

`addArm`'s and `addCarrierArms`'s `\brief` gain the `k_telescoping` clause (Design); `addCarrierArms` documents that it passes `factionStyle(meshes.faction).aux_arms` to `addTubeArms`.

```cpp
// src/unbound/render/faction_style.hpp (changed)
enum class RobotArmStyle : std::uint8_t { k_jointed, k_tentacle, k_telescoping };
enum class AuxArmStyle : std::uint8_t { k_striped_tube, k_telescoping };
/// \brief ... rows: CORE `arms = k_tentacle`; DEEP `arms = k_telescoping`, `aux_arms =
///   k_telescoping`; every other field and row as `FactionStyle{}`.
```

### Blast radius

Static count from the BUILD files: `//src/unbound/render:tube_path` (`entity_effects` and its 18 dependents), `//src/unbound/render:entity_effects` 18, `//src/unbound/render:faction_style` (the dependents of `suit_mesh` 24, `entity_effects` 18, `debris` 29, overlapping). `addTubeArms`' signature change has one caller (`addCarrierArms`, same file); no test calls it (`grep addTubeArms`). Expected size: 0 new C++ files, 1 new scene script, 7 changed (`tube_path.hpp/.cpp`, `tube_path_test.cc`, `entity_effects.hpp/.cpp`, `faction_style.hpp`, `faction_style_test.cc`) plus a header-comment edit of `faction_b_arms.sh`; one module; about 45 coder turns.

## Acceptance criteria

- `telescopeTube` behaves as its Doxygen states.
- `factionStyle(k_deep).arms == k_telescoping` and `.aux_arms == k_telescoping`; CORE and MERC rows unchanged.
- In the mesh model a DEEP agent's utility arm, large arm (heavy) and every auxiliary tube draw as sleeves and rings along the same curve CORE uses; the gripper draws exactly as `gripperMeshDraws` (unchanged position); CORE and MERC draws and every `body`/`capsule` draw are unchanged.
- `faction_b_arms.sh` and `faction_c_tubes.sh` run; the art critic sees DEEP telescopes compress to stacked rings on a folded tube and spread on a stretched one.
- `bazel build //...`, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `telescopeTube`: classes: empty path; one sample; a straight two-sample path; a curved multi-span path from `sampleTube(knotSpline(...))`; `sleeve_count` 1 (one sleeve, no ring) and several. Relations: sleeve count `N`, ring count `N - 1`; first sleeve start = first centre, last sleeve end = last centre; sleeve `k` end = sleeve `k + 1` start = ring `k + 1` centre (1e-9); on a straight path every sleeve's chord equals `L / N` and the rings are evenly spaced; scaling a straight path's length by 2 doubles the spacing and keeps the counts; each sleeve's end radius is `k_telescope_cone_share` of its start radius and smaller than its start; each ring's radius exceeds the start radius of the sleeve after it and the end radius of the sleeve before it; ring axes unit. A zero-length path (all samples on one point) gives empty. Precondition `sleeve_count == 0`: undefined, not tested.
- `factionStyle`: the DEEP row as stated, the rest unchanged.
- Smoke: `faction_c_tubes.sh` and `faction_b_arms.sh` through the scene viewer (art critic).
- Do not test: the draws of `addTelescopingTube` and `addTubeArms` (no draw sink, ISSUE 26-10-12-01), the tuning constants' values.

## Playtest steps

`P-ARM-<NN>`:
1. `./play`, local match, team DEEP (team 2), medium, default loadout; third person, `suit_model mesh`. Stand still, then switch weapons 1, 2, 1. Correct: the folded auxiliary tubes read as short stacks of glowing rings; while a tube carries a gun to the hand the sleeves spread evenly, rings at their joints; the utility arm is a telescope of six sleeves ending in the unchanged gripper. Wrong: sleeves visibly kinked apart or overlapping wildly at bends, rings floating off the tube, a ring flickering through the pack. Over-corrected: rings so bright or wide that the arm reads as a stack of discs from 20 m.
2. Heavy, DEEP: fire the mortar; the large arm telescopes from the pack to the gun.
3. The same as CORE and MERC: their arms and tubes unchanged by this plan.

## Sequencing

1. `tube_path`: constants, `TelescopeSleeve`, `TelescopeRing`, `TelescopeTube`, `telescopeTube` and tests (green on its own).
2. `entity_effects`: `addTelescopingTube`; `addTubeArms` gains `aux_style` with only the `k_striped_tube` branch in use (its caller passes `factionStyle(meshes.faction).aux_arms`).
3. `faction_style.hpp`: `k_telescoping` in both enums, the DEEP row, `faction_style_test.cc`; the `k_telescoping` branches in `addArm`, `addCarrierArms` and `addTubeArms` in the same step.
4. `faction_c_tubes.sh`; DEEP lines in `faction_b_arms.sh`'s header.

Runs after `PLAN-faction-arms-core`; before `PLAN-faction-thrusters`. Only `faction_style.hpp`/`_test.cc` are shared with the skin, helmet and armour plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (engineering constants named as such).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in (static count); no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
