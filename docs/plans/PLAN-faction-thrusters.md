# PLAN-faction-thrusters: CORE and DEEP thrusters on stalks

Status: ready
Pair: normal
Backlog source: developer brief of the faction series, quoted in full in `docs/plans/PLAN-faction-style-axis.md` ("Developer brief"); this plan implements:
> Thrusters:
> • CORE: thrusters are at the end of short tentacles (just a bit thicker than the flame). Always moving such that they "look" into the fireing direction, then curve to the socket on the suit
> • DEEP: like core but with the segmented antennae instead of the tentacles
> • MERC: Orbs as today, adding moving parts out of scope for now.
> • thrusters tentacle/antennae in effect color instead of player color (arms are in player color); but else the style is the same

Decisions taken with the developer (from the series plan): stalk bodies in the team (armour) colour, glowing lines and rings in the effect colour; the faction styles apply to the `mesh` suit model only.
Clarified by the developer after the first draft (binding, supersedes the series plan's "about two orb diameters"): the thrust exhaust positions stay exactly as they are today, so no new blocker of the flames appears and no layout, clearance or arm search has to be re-run. The flame therefore starts where it starts today; the stalk lives within the space today's orb occupies, from a socket at the back of that orb to a nozzle at today's outlet.
Concept sources: `docs/background/core.md` ("**Thrusters.** Short, thick trunks that swivel to vector thrust."), `docs/background/deep.md` ("**Thrusters.** Compact, built-in ports with secondary-coloured nozzles."), `docs/background/merc.md` ("**Thrusters.** Round pods with glowing cores"), `docs/background/suit.md` "Systems" (thruster glow: slight when idle, bright when firing) and "Colours" (secondary for thruster interiors and nozzles). `guidance/deviation-thruster-orb-pairs.md` (two orbs per CSV thruster) is untouched: one stalk per orb.
Depends on: `PLAN-faction-style-axis`, `PLAN-faction-arms-core` (`CubicSpan`, `sampleTube`, `addStripedTube`) and `PLAN-faction-arms-deep` (`telescopeTube`, `addTelescopingTube`). Last plan of the faction series.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE and DEEP thrusters become visibly alive while every flame stays exactly where it is today: each orb is replaced by a short, thick trunk (a striped tentacle for CORE, a ringed telescoping antenna for DEEP) that rises from a socket at the back of the old orb's place and bends so that its nozzle, sitting at today's outlet, faces the way the thruster blows. MERC keeps its orbs.
The thrusters then carry each faction's arm language (core.md: "Short, thick trunks that swivel to vector thrust"), and nothing the firing rule, the clearance tables or the arm layout searches established changes.

## Scope

- In:
  - `ThrusterPodPose` gains `idle_axis` (the pod's rest exhaust direction, world) filled by `thrusterPodPoses`.
  - A pure `thrusterStalk` (the stalk's Bezier span, socket and nozzle from a pod pose and the orb radius) and the stalk tuning constants.
  - `ThrusterStyle::k_tentacle_stalk` (CORE row) and `k_antenna_stalk` (DEEP row); `addThrusters` draws them in the `mesh` model: socket ball, stalk, nozzle bell, glowing nozzle disc; the flame, dash flame and backfire exactly as today (same outlet point, axis, radii).
  - A thruster scene script for the three factions.
- Out (non-goals and follow-ups):
  - Any change to `thrusterFiring`, the firing rule, the clearance tables, the exhaust columns, the orb layout, the pack shell and its housings, or the simulation; the flame's start point (today's `outlet_center`) and axis are unchanged for every style.
  - Longer stalks that carry the nozzle away from today's outlet (would need new exhaust clearance; a later plan if wanted).
  - Moving parts for MERC orbs; the `body`/`capsule` models; the 2D renderer.
  - Flame and plume look (ISSUE 26-09-05-00), flames through the suit's own limbs (ISSUE 26-09-28-05): both stay open and are not made worse (flames are unchanged).

## Current state

- `src/unbound/render/entity_effects.hpp/.cpp`:
  - `ThrusterPodPose{center_mm, axis, firing}`, `ThrusterPodPoses{torso, pods, count}`, `thrusterPodPoses` (cpp ~321): posed centres on their bones (`thrusterBone`: the foot roles ride the shins, the rest the chest), `thrusterFiring` axes and firing flags.
  - `addThrusters` (cpp ~357): per pod one `addRigidMesh(meshes.pod_mesh[suit], center, ...)` with forward `axis`, the emissive palette entry `scaledRgb(effect_color, k_thruster_dish_idle_scale)` dark / `lerpToWhite(effect_color, k_thruster_outlet_firing_whiten)` firing, glow `k_glow_peak_thruster_dish_idle` / `glowForAlpha(k_glow_thruster_outlet_firing, 1)`; a firing pod draws one translucent cone from `outlet_center = center + axis * thrusterPodOutlet(r).center.z` of base radius `thrusterFlameRadiusMm(spec.radius, 0, k_thruster_flame_length_mm)` and length `k_thruster_flame_length_mm` (dash: whitened, `k_thruster_dash_*`), then the backfire sphere from `clearanceAlong(map, outlet_center, axis, ...)`.
- `src/unbound/animation/thruster_firing.hpp`: `k_thruster_idle_axis` = `(0, -1/sqrt 2, -1/sqrt 2)` in the bone's `(right, forward, up)`; `thrusterFiring` rule 1: not lit, every orb `{F_i(k_thruster_idle_axis), false}`; lit, dark orbs follow the exhaust.
- `unbound/modelling/suit/thruster.hpp`: `k_thruster_pod_radius` 40 mm (Ø80), `k_pod_outlet_radius_share` 0.5 (the flame's base radius, 20 mm).
- After `PLAN-faction-arms-core` and `-arms-deep`: `tube_path.hpp` (`CubicSpan`, `sampleTube`, `telescopeTube`, `k_tentacle_*`, `k_telescope_*`), `addStripedTube`, `addTelescopingTube`; `faction_style.hpp` `ThrusterStyle{k_orb}`.
- Scene scripts `thruster_a_idle.sh`, `thruster_b_jet_up.sh`, `thruster_d_jet_down.sh`, `thruster_e_dash.sh`, `thruster_f_backfire.sh` (MERC, the default team).

## Design

- Dependency rules: `render` is listed per target in `scripts/dependency_rules.txt`, so every new edge between render targets this plan adds (each new `deps` entry of a render target, new leaves included) gets its own `render:<from> -> render:<to>` line there in the same step as the BUILD change; `scripts/dependency-graph.sh --check` (merge gate) fails otherwise.
- The stalk (decided; `c` the orb centre, `r` the orb radius `spec.radius`, `s` the pod's `idle_axis`, `e` its current `axis`):
  - socket `S = c - r s`: the back of today's orb ball, where it sits in its housing (the housing opening faces the rest exhaust `s`);
  - nozzle `N = c + z_o e`, `z_o = thrusterPodOutlet(r).center.z` (= `k_pod_outlet_depth_share r`, 22 mm on the shipped 40 mm orb): exactly today's `outlet_center`, so the flame, dash flame and backfire start where they start today;
  - curve: the cubic span `(S, S + s L/3, N - e L/3, N)`, `L = |N - S|`: it leaves the socket along the rest direction and arrives at the nozzle along `e`. All four control points lie within `r` of `c` (`|L/3 - r| <= r` and `|z_o - L/3| <= r` because `L <= r + z_o <= 2 r`), so the whole centre line lies inside today's orb ball (convex hull): the stalk occupies the orb's old place, and no exhaust column, clearance table or search sees anything new. At rest (`e = s`) the stalk is straight along `s`, `r + z_o` long (62 mm); jetting, it bends as the nozzle turns about the orb centre, as today's dish turned.
- Constants, in a new render leaf `src/unbound/render/thruster_stalk.hpp` (with `thrusterStalk`; deps `:tube_path`, `//unbound/common:vec3`; engineering, judged in pictures and the playtest):
  - `k_thruster_stalk_radius_mm = 25.0`: 1.25 times the flame's base radius (`k_pod_outlet_radius_share * k_thruster_pod_radius` = 20 mm), "just a bit thicker than the flame".
  - `k_thruster_stalk_samples = 6` (pieces of a stalk's path), `k_thruster_antenna_sleeves = 3`.
  - `k_thruster_nozzle_length_mm = 12.0` and `k_thruster_nozzle_mouth_share = 1.2` (the bell from the stalk radius to 1.2 times it over its length, ending at `N`; short so it stays near the old ball).
- `thrusterPodPoses` sets `pods[i].idle_axis = F.right a.x + F.forward a.y + F.up a.z` (`a = k_thruster_idle_axis`, `F` the posed bone frame it already builds as `inputs[i]`); so a pod's `axis` equals its `idle_axis` whenever the suit does not jet.
- `addThrusters`, `k_mesh`, `factionStyle(meshes.faction).thrusters`, an exhaustive `switch`: `k_orb` today's draw; `k_tentacle_stalk` and `k_antenna_stalk` per pod with `T = thrusterStalk(pod.center_mm, pod.idle_axis, pod.axis, spec.radius, thrusterPodOutlet(spec.radius).center.z, k_thruster_stalk_radius_mm)` and `P = sampleTube({T.curve}, k_thruster_stalk_samples, T.radius_mm, T.radius_mm)`:
  1. the socket: `addSphere(T.socket_mm, k_thruster_stalk_radius_mm, armor_color)` (the trunk's rounded root in the housing);
  2. the stalk: `k_tentacle_stalk` `addStripedTube(P, armor_color, effect_color, glowForAlpha(k_glow_tube_stripe, 1))`; `k_antenna_stalk` `addTelescopingTube(telescopeTube(P, k_thruster_antenna_sleeves), armor_color, effect_color, glowForAlpha(k_glow_tube_stripe, 1))`;
  3. the nozzle bell: `addOrientedFrustum(T.nozzle_mm - T.axis * k_thruster_nozzle_length_mm, T.nozzle_mm, T.radius_mm, k_thruster_nozzle_mouth_share * T.radius_mm, armor_color)`;
  4. the glowing disc: `addOrientedCylinder(T.nozzle_mm, T.axis, R_f, 1.0, dish_color, dish_glow)` with `R_f = thrusterFlameRadiusMm(spec.radius, 0, k_thruster_flame_length_mm)` and `dish_color`/`dish_glow` today's emissive entry and glow (dark: idle-scaled effect colour at `k_glow_peak_thruster_dish_idle`; firing: whitened at `glowForAlpha(k_glow_thruster_outlet_firing, 1)`);
  5. firing: today's flame cone, dash flame and backfire, unchanged (`outlet_center` is today's expression, which equals `T.nozzle_mm`).
  Lighting is never changed (as today). `body` and `capsule` draw today's orbs for every style.
- Colours as decided: socket, stalk body and bell `armor_color`; stripes / rings `effect_color`; nozzle disc and flame as today (effect colour).
- Interactions: none new by construction. Flames are drawn from today's outlet along today's axis; the stalk's centre line stays inside today's orb ball. Its surface reaches up to `k_thruster_stalk_radius_mm` past that line, so near the socket it may dip into the housing cup (hidden, as the orb's back is today); the test measures the largest distance of the sampled stalk surface from the orb centre and writes it into its description, no criterion pins it.
- New scene script `tools/scene_viewer/scenes/faction_d_thrusters.sh`: `thruster_a_idle.sh`, `thruster_b_jet_up.sh`, `thruster_d_jet_down.sh` and `thruster_e_dash.sh`'s setups (heavy, side at 3 m), once per `--ego-team 0, 1, 2`, plus a medium from the back at 3 m jetting forward. Header comment: correct = CORE striped trunks and DEEP ringed antennae in the orbs' places, straight along the rest direction at idle, nozzles turned along the jet with the trunk bending into them, every flame starting exactly where the MERC orb's flame starts; MERC orbs as before; wrong = flames starting anywhere else than in the MERC shot, trunks reaching visibly past the old orb's size, nozzles facing away from their flame.
- No config key, binding, wire or map change. No new edge outside the render package.

### Public API sketch

```cpp
// src/unbound/render/thruster_stalk.hpp (new leaf, target //src/unbound/render:thruster_stalk)
namespace unbound::render {

/// \brief A stalk's radius (mm): 1.25 x the flame's base radius (20 mm).
inline constexpr double k_thruster_stalk_radius_mm = 25.0;
/// \brief Pieces of a stalk's sampled path; sleeves of a DEEP antenna (engineering).
inline constexpr std::size_t k_thruster_stalk_samples = 6;
inline constexpr std::size_t k_thruster_antenna_sleeves = 3;
/// \brief The nozzle bell's length (mm) and its mouth radius as a share of the stalk radius
///   (engineering).
inline constexpr double k_thruster_nozzle_length_mm = 12.0;
inline constexpr double k_thruster_nozzle_mouth_share = 1.2;

/// \brief A thruster stalk: its curve from the socket to the nozzle, the socket's and the
///   nozzle's centres (world mm), its unit exhaust axis and the stalk radius.
struct ThrusterStalk {
    CubicSpan curve;
    Vec3<double> socket_mm{};
    Vec3<double> nozzle_mm{};
    Vec3<double> axis{};
    double radius_mm = 0.0;
};

/// \brief The stalk that replaces an orb of radius `orb_radius_mm` centred at `center_mm`, whose
///   rest exhaust direction is `idle_axis` and current exhaust axis `axis`.
/// \pre `idle_axis` and `axis` unit; `orb_radius_mm > 0`; `0 <= outlet_depth_mm < orb_radius_mm`;
///   `radius_mm > 0`; every input finite.
/// \detail With `c = center_mm`, `r = orb_radius_mm`, `s = idle_axis`, `e = axis`, `z_o =
///   outlet_depth_mm` (the caller passes `thrusterPodOutlet(r).center.z`, render/suit_mesh.hpp): `socket_mm = c - r s`, `nozzle_mm = c +
///   z_o e` (today's flame outlet for that axis), `L = |nozzle_mm - socket_mm|`, `curve =
///   (socket_mm, socket_mm + s L / 3, nozzle_mm - e L / 3, nozzle_mm)`, `axis = e`, `radius_mm =
///   radius_mm`. Consequences: every control point, hence every point of the curve, lies within
///   `r` of `c`; the curve leaves the socket along `s` and arrives at the nozzle along `e`; with
///   `e == s` the curve is the straight segment from `c - r s` to `c + z_o s`; the nozzle moves
///   continuously with `e` on the sphere of radius `z_o` about `c`. Pure, deterministic.
[[nodiscard]] ThrusterStalk thrusterStalk(Vec3<double> const& center_mm,
                                          Vec3<double> const& idle_axis, Vec3<double> const& axis,
                                          double orb_radius_mm, double outlet_depth_mm,
                                          double radius_mm);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/entity_effects.hpp (changed)

/// \brief One pod as drawn: centre (mm, world), unit exhaust axis (world), its unit rest exhaust
///   direction (world), whether it fires.
struct ThrusterPodPose {
    unbound::Vec3<double> center_mm;
    unbound::Vec3<double> axis;
    bool firing = false;
    unbound::Vec3<double> idle_axis;
};

/// \brief (thrusterPodPoses, \detail gains:) `pods[i].idle_axis = F.right a.x + F.forward a.y +
///   F.up a.z` with `a = k_thruster_idle_axis` (animation/thruster_firing.hpp) and `F =
///   torso.bones[B]`; unit; when the demand is not lit, `pods[i].axis == pods[i].idle_axis`.

/// \brief (addThrusters, \brief gains:) In `k_mesh` with `factionStyle(meshes.faction).thrusters`
///   `k_tentacle_stalk` or `k_antenna_stalk`, per pod, with `T = thrusterStalk(center_mm,
///   idle_axis, axis, spec.radius, thrusterPodOutlet(spec.radius).center.z,
///   k_thruster_stalk_radius_mm)`: a socket sphere of the stalk
///   radius at `T.socket_mm` in `armor_color`, the stalk along `sampleTube({T.curve},
///   k_thruster_stalk_samples, T.radius_mm, T.radius_mm)` (`addStripedTube` with stripes in
///   `effect_color`, or `addTelescopingTube(telescopeTube(..., k_thruster_antenna_sleeves))` with
///   rings in `effect_color`, both glowing `glowForAlpha(k_glow_tube_stripe, 1)`, bodies in
///   `armor_color`), the nozzle bell, the glowing nozzle disc in the dish's emissive colour and
///   glow, and, firing, the flame, dash flame and backfire exactly as for the orb (same outlet,
///   equal to `T.nozzle_mm`, same axis). No orb mesh. `k_orb`, `k_body` and `k_capsule` as before.
```

```cpp
// src/unbound/render/faction_style.hpp (changed)
/// \brief ... `k_tentacle_stalk`: a striped tentacle stalk to a turning nozzle (CORE);
///   `k_antenna_stalk`: a ringed telescoping antenna to a turning nozzle (DEEP).
enum class ThrusterStyle : std::uint8_t { k_orb, k_tentacle_stalk, k_antenna_stalk };
/// \brief ... rows: CORE `arms = k_tentacle`, `thrusters = k_tentacle_stalk`; DEEP `arms =
///   k_telescoping`, `aux_arms = k_telescoping`, `thrusters = k_antenna_stalk`; every other
///   field and row as `FactionStyle{}`.
```

### Blast radius

Static count from the BUILD files: `//src/unbound/render:thruster_stalk` (new; `entity_effects` and its 18 dependents), `//src/unbound/render:entity_effects` 18, `//src/unbound/render:faction_style` (the dependents of `suit_mesh` 24, `entity_effects` 18, `debris` 29, overlapping). `ThrusterPodPose` gains a trailing field with a value-initialised default, so designated initialisers in tests keep compiling. Expected size: 3 new files (`thruster_stalk.hpp/.cpp`, `thruster_stalk_test.cc`) plus the scene script, 6 changed (`render/BUILD.bazel`, `entity_effects.hpp/.cpp`, `entity_effects_test.cc`, `faction_style.hpp`, `faction_style_test.cc`); one module; about 50 coder turns.

## Acceptance criteria

- `thrusterStalk` behaves as its Doxygen states; in particular its nozzle is today's outlet point and its curve stays within the orb's radius of the orb centre.
- `thrusterPodPoses` fills `idle_axis` (unit) for every pod of every suit; not jetting, every pod's `axis` equals its `idle_axis`.
- `factionStyle(k_core).thrusters == k_tentacle_stalk`, `factionStyle(k_deep).thrusters == k_antenna_stalk`, MERC `k_orb`; every other field as before.
- In the mesh model CORE and DEEP agents draw socket, stalk, bell and nozzle disc in place of each orb; every flame, dash flame and backfire is drawn from the same point along the same axis as before this plan, for every style; which pods fire is unchanged (the firing rule is untouched); MERC agents and every `body`/`capsule` draw are unchanged.
- No file under `animation/`, `modelling/`, `tools/arm_layout/` or the clearance tables changes.
- `faction_d_thrusters.sh` runs; the art critic sees trunks in the orbs' places, nozzles turned along the jet, flames starting where the MERC orbs' flames start.
- `bazel build //...`, `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `thrusterStalk`: classes: `axis == idle_axis` (straight segment from `c - r s` to `c + z_o s`); `axis` orthogonal to `idle_axis`; `axis == -idle_axis`; an arbitrary pair; two orb radii. Relations for every class: `socket_mm == c - r idle_axis`; `nozzle_mm == c + outlet_depth_mm * axis` (1e-9), with `outlet_depth_mm` once 0, once the shipped orb's `thrusterPodOutlet(r).center.z` share, once just below `r`; `curve.control_mm[0] == socket_mm`, `[3] == nozzle_mm`; `unit(control[1] - control[0]) == idle_axis` and `unit(control[3] - control[2]) == axis` whenever those differences are non-zero; every control point and 64 sampled curve points within `r` of `c` (1e-9); `axis` and `radius_mm` returned unchanged; continuity (rotating `axis` by 1e-3 rad moves the nozzle by less than `r * 1e-2`). Precondition violations (non-unit axes, non-positive radii): undefined, not tested.
- `thrusterPodPoses`: for a standing, non-jetting agent of each suit, every pod's `idle_axis` is unit, equals `axis`, and is `k_thruster_idle_axis` expressed in its bone's posed frame (the chest frame for chest roles, the shin frame for foot roles); jetting up, `idle_axis` is unchanged while `axis` follows the firing rule. Measure, do not assert: the largest distance of the sampled stalk surface (centre line plus `k_thruster_stalk_radius_mm`) from its orb centre, per suit, at rest and jetting up (written into the test's description string).
- `factionStyle`: the three rows as stated.
- Smoke: `faction_d_thrusters.sh` through the scene viewer (art critic).
- Do not test: `addThrusters`'s draws (no draw sink, ISSUE 26-10-12-01), the tuning constants' values, the flame radii (unchanged code paths).

## Playtest steps

`P-REN-<NN>`:
1. `./play`, local match, team CORE, heavy; third person, `suit_model mesh`. Stand, then jet up, forward, sideways (dash) and down. Correct: each orb's place holds a short, thick striped trunk, straight along its rest direction at idle with a dimly glowing nozzle; jetting, each firing nozzle turns to face away from the motion with the trunk bending into it, and the flame leaves the nozzle at the same spot a MERC orb's flame would; the trunk is only a little thicker than the flame. Wrong: flames starting away from the nozzle or at a different spot than before; nozzles facing a different way than their flame; trunks snapping between poses or reaching well past the old orb's size. Over-corrected: trunks so bright they read as extra limbs from 20 m.
2. The same as DEEP: three-sleeve antennae with glowing rings in the effect colour.
3. The same in a free-for-all (MERC): orbs as before.
4. Compare one jet manoeuvre as MERC and as CORE side by side: the flames must start and point identically.

## Sequencing

1. `thruster_stalk.hpp/.cpp` + `cc_library` (deps `:tube_path`, `//unbound/common:vec3`) + `thruster_stalk_test.cc` + `cc_test` (green on its own).
2. `ThrusterPodPose::idle_axis` and `thrusterPodPoses` filling it; tests.
3. `faction_style.hpp`: the two values and rows, `faction_style_test.cc`; `entity_effects` gains the dep `:thruster_stalk` and the stalk branches of `addThrusters` in the same step.
4. `faction_d_thrusters.sh`.

Runs after `PLAN-faction-arms-deep`. Only `faction_style.hpp`/`_test.cc` are shared with other faction plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer's length; radius from the flame; the rest engineering).
- [x] No new dependency edge violates MAP.md; no include cycle (`thruster_stalk` over `tube_path` and `common:vec3`).
- [x] Blast radius filled in (static count); no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only; `thrusterFiring` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
