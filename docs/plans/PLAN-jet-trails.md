# PLAN-jet-trails: contrail-like trails behind every firing thruster

Status: ready
Pair: normal (developer decision; the developer judges the look in P-REN-103)
Backlog source: docs/backlog/add-jet-trails.md
Concept sources: guidance/unbound - armors - public summary.csv row `,style,"thrusters are permissive features, slightly glowing when inactive, brightly when active. all main thrusters leave a visible trail."` (no deviation file touches it; the plan gives every firing pod a trail, which includes every main pod, so the row holds)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every firing thruster pod leaves a trail in the world that stays where it was laid, the way a plane's contrail does: it starts at nothing, grows to its full width over the first 5 s while it thins, and is gone at 10 s.
Flight paths stay readable for a few seconds (who came from where), while a fresh trail is hard to spot from far away, as the draft asks.
It closes ISSUE 26-07-19-02 (smoke trail along the jet path).

## Scope

- In:
  - 3D backend only: one trail per firing pod (every role, every suit), laid at the pod's drawn centre whenever the pod's flame is drawn, for every agent with a body (the ego included, in every view mode and `self_view`, and agents culled by the view or followed by the camera).
  - Radius: grows linearly from 0 at age 0 to 750 mm at age 5 s, then stays at 750 mm. Alpha falls linearly from `k_jet_trail_start_alpha` at age 0 to 0 at age 10 s. No screen-space minimum width.
  - Colour: the agent's effect colour lerped 70 % toward white, stored per trail when it starts.
  - Each pod's trail is drawn at full alpha; overlapping trails of one suit stack (developer decision).
  - A capless translucent frustum draw on `EntityRenderer` for the segments.
  - One scene script for the art critic.
  - Closing ISSUE 26-07-19-02.
- Out (non-goals; do not add):
  - The 2D slice backend (it draws no pods; its ego trail `k_ego_trail_window_ns` stays as is).
  - Wind, drift, turbulence, noise or soft volumetric edges (a soft-edge shader is a follow-up).
  - A config key or binding to switch trails off, or any per-suit alpha scaling.
  - Any change to flames, backfire, projectile trails (`render/visuals.hpp` "Trails") or the sim.
  - Trails from dash flashes as a separate effect (a dash is the same firing pods, so it leaves the same trail).

## Current state

- Pods and firing: `src/unbound/render/entity_effects.hpp` `thrusterPodPoses` (the orbs posed on the drawn torso with the firing rule), `slewedThrusterPodPoses` (`firing` kept only on pods that reached their axis), `ThrusterPodPose` (`center_mm`, `axis`, `firing`, ...; `unbound::Vec3<double>` in mm, world), `ThrusterPodPoses` (`pods`, `count`). `addThrusters` (`entity_effects.cpp` line ~523) computes `poses = slewedThrusterPodPoses(aim_hold, state, thrusterPodPoses(state, presentation, aim, motion, meshes.clearance[suit_index][tuck_step]), pose_ns)` with `tuck_step = thrusterTuckStep(flightTuckOf(suit, motion))`, and draws a flame cone exactly for each pod with `pod.firing` (`if (!firing) continue;` before the flame). It returns `void`.
- `thrusterDemand(state, presentation, board_up).lit` is true exactly when `state.live.body.jetting` or `presentation.ski_lock_assisting`; `board_up` only changes the exhaust, not `lit` (its Doxygen, `entity_effects.hpp`).
- Pod counts: `unbound/modelling/suit/thruster_placement.hpp` `thrusterRoles`: light 2 pairs (main lower, shoulder), medium 4 pairs, heavy 8 pairs; orbs = 2 x pairs (`guidance/deviation-thruster-orb-pairs.md`), `k_max_thrusters = 16`.
- Callers of `addThrusters`: only `src/unbound/render/renderer3d_impl.cpp` `drawWorld`: the remote-agent loop (line ~1722; agents with `agentOutsideView` or `insideFollowCamera` `continue` before it and get no thruster draw), the ego in the non-first-person branch (~1801) and the ego in first person when `selfViewDraws(...).body_effects` (~1835). So today an agent outside the view, the followed agent and the ego in first person without body effects get no pod poses at all.
- `m_thruster_aim_hold` is pruned once per frame after `drawWorld` (`pruneThrusterAimHold`, `animation/thruster_slew.hpp`: drops entries not resolved this frame); `resolveThrusterAims` snaps when `pose_ns` goes backwards or jumps past `k_thruster_slew_snap_ns`.
- Lighting: `beginSuitLighting`/`endSuitLighting` in `renderer3d_impl.cpp`; `endSuitLighting()` sets `k_flat_entity_lighting`.
- Projectile trail history in the same renderer: `updateTrails` clears on `s.round_epoch` change (`m_round_epoch`), `clearTrails()` override clears on map change. `FrameScene::pose_ns` is the time every pose draws at (`renderer_api.hpp`).
- `EntityRenderer` (`render/entity_renderer.hpp`): translucent draws are depth-sorted by the model's translation (the draw's centre) and back-face culled. `addTranslucentOrientedCone` (6-argument frustum) uses the full unit cylinder mesh, end caps included, so consecutive segments would show a disc at every joint; `addOrientedFrustumSide` (opaque, `m_cylinder_side_meshes`) and `addTranslucentOrientedTube` (translucent, single radius, side range) exist. There is no translucent capless frustum. No headless seam for `EntityRenderer` (ISSUE 26-09-03-00).
- Culling: `render/view_cull.hpp` `sphereOutside(frustum, center_mm, radius_mm)`; `drawWorld` builds `view_frustum` (line ~1468); `:view_cull` is already a dep of `:backend_3d`.
- Scene viewer renders every 10 ms tick (`tools/scene_viewer/scene_viewer.cpp` tick loop calls `render_tick` per tick), so the renderer sees a continuous `pose_ns` and trails form in scene shots.
- ISSUE 26-07-19-02 (`docs/issues/low-26-07-19-02-smoke-trail.md`) asks for this; its only code link is the `\todo` above `k_thruster_flame_length_mm` in `src/unbound/render/entity_visual_tuning.hpp` (line 86).
- STATUS.md "Trails, shield flash and death debris (renderer-only ...) in `render/`" (line ~99); no jet trail exists.

## Design

Modules: `render` only (plus one scene script). New leaf `//src/unbound/render:jet_trail` (`jet_trail.hpp`, `jet_trail.cpp`), deps `//unbound/common:vec3` and `//third_party/sdl3` only: pure data and functions, no `EntityRenderer`, no camera. `:backend_3d` gains the dep `:jet_trail`. No new package edge, no edit to `scripts/dependency_rules.txt`.

Threads: the field lives on the render thread as a member of the 3D renderer (like `m_projectile_trails`); no worker.

Frame protocol in `renderer3d_impl.cpp` `drawWorld`:
1. Before the remote-agent loop: `render::beginJetTrailFrame(m_jet_trails, s.pose_ns)`.
2. Each drawn remote agent: `observeJetTrail(agent.state.spawn.agent_id, effect, render::addThrusters(...))` (the existing call, now returning its poses).
3. Each remote agent that takes the `insideFollowCamera` or the `agentOutsideView` branch: `observeUndrawnJetTrail(agent.state, agent.presentation, withBallisticTilt(s, agent.state, weaponAimOf(agent.state, s.aim_clamp)), motionOf(agent.state.spawn.agent_id), toFColor(agent.colors.effect), s.pose_ns)` before the `continue`.
4. Ego: where `addThrusters` is called for the ego, feed its return the same way with `s.ego.spawn.agent_id` and `player_effect_color`; when `s.ego_has_body` and neither ego call ran this frame (first person without `body_effects`), `observeUndrawnJetTrail(s.ego, s.ego_presentation, ego_aim, ego_motion, player_effect_color, s.pose_ns)`.
5. After `updateDebris`, a new profile phase `render.jet_trails`: `endSuitLighting()`, `render::finishJetTrailFrame(m_jet_trails)`, then for every `render::JetTrailSegment g` of `render::jetTrailSegments(m_jet_trails)`: skip it when `render3d::sphereOutside(view_frustum, mid, |end - start| / 2 + max(start_radius, end_radius))` with `mid = (start + end) / 2`; else `m_entity->addTranslucentFrustumSide(start, end, g.start_radius_mm, g.end_radius_mm, g.color)` (glow 0).
6. `clearTrails()` and the `round_epoch` branch of `updateTrails` also call `render::clearJetTrails(m_jet_trails)`.

Private helpers in the renderer (file-local behaviour, reviewed, not tested):
- `observeJetTrail(agent_id, effect, poses)`: builds one `JetPodSample{i, poses.pods[i].center_mm}` per `i < poses.count` with `poses.pods[i].firing`, calls `render::observeJetPods(m_jet_trails, agent_id, effect, samples)`.
- `observeUndrawnJetTrail(state, presentation, aim, motion, effect, pose_ns)`: returns at once unless `render::thrusterDemand(state, presentation, {0, 0, 1}).lit`; else `observeJetTrail(state.spawn.agent_id, effect, render::drawnThrusterPodPoses(state, presentation, aim, motion, meshesFor(state), m_thruster_aim_hold, pose_ns))`. So a culled agent costs a pose only while it jets.

Rendering: segments are capless translucent frustums between consecutive trail points, so one trail reads as one even skin with no disc at the joints. Back-face culling means a camera inside a trail does not see it (accepted: a contrail is invisible from within). Flat lighting, no glow, no bloom.

Numbers (all in `jet_trail.hpp`, not in `entity_visual_tuning.hpp`, which 70 targets include):

| Constant | Value | Source |
|---|---|---|
| `k_jet_trail_lifetime_ns` | 10'000'000'000 | draft: "cease to exist at 10s" |
| `k_jet_trail_growth_ns` | 5'000'000'000 | draft: "maximally visible at 5s", "expands (first half)" |
| `k_jet_trail_max_radius_mm` | 750.0 | developer decision (0.75 m) |
| `k_jet_trail_start_alpha` | 0.3f | engineering, tuned in P-REN-103 |
| `k_jet_trail_whiten` | 0.7f | developer decision: pale effect colour |
| `k_jet_trail_sample_interval_ns` | 100'000'000 | engineering: at most 102 segments per pod trail |
| `k_jet_trail_break_mm` | 25'000.0 | engineering: a pod jumping farther than this between two observations (respawn, snap correction, long hitch) starts a new trail |

Why this shape meets the draft: with `r(t) = R min(t/5 s, 1)` and `a(t) = A (1 - t/10 s)`, the product `r a` (screen coverage times opacity) is `R A (t/5)(1 - t/10)` on [0, 5 s], whose derivative `(R A / 5)(1 - t/5)` is zero only at 5 s, then `R A (1 - t/10)` falls linearly to 0 at 10 s. So the trail is invisible at 0 (radius 0, no pixel floor), most visible at 5 s (radius 750 mm, alpha 0.15), gone at 10 s, while its alpha ("density") falls the whole time, as the draft's contrail description says.

Per-pod full alpha: a suit's trails overlap within about half a second (pods are tens of cm apart, radius 750 mm by 5 s). At 5 s one trail is alpha 0.15; two overlapping (light, mains only) about 0.28; eight overlapping (heavy mains) about 0.73. This is the developer's choice; `k_jet_trail_start_alpha` is the one knob P-REN-103 tunes.

Draw budget: at most `k_jet_trail_lifetime_ns / k_jet_trail_sample_interval_ns + 2` = 102 segments per trail (points are at least 100 ms apart, the window holds at most 101 of them plus one older point kept so the oldest segment fades to 0, plus the live head segment). A heavy firing all 16 pods for 10 s is at most 1632 draws before culling; P-REN-103 reads `render.jet_trails` in the Profile window.

Wire, map, config, KEYS: none.

### Public API sketch

`src/unbound/render/jet_trail.hpp` (namespace `unbound::render`):

```cpp
/// \brief A jet trail's lifetime: a point is fully faded at this age.
inline constexpr std::int64_t k_jet_trail_lifetime_ns = 10'000'000'000;
/// \brief The age at which a jet trail reaches its full radius; half the lifetime.
inline constexpr std::int64_t k_jet_trail_growth_ns = k_jet_trail_lifetime_ns / 2;
/// \brief A jet trail's full radius in mm.
inline constexpr double k_jet_trail_max_radius_mm = 750.0;
/// \brief A jet trail point's alpha at age 0.
inline constexpr float k_jet_trail_start_alpha = 0.3f;
/// \brief How far a jet trail's colour is lerped from the effect colour toward white.
inline constexpr float k_jet_trail_whiten = 0.7f;
/// \brief The least time between two stored points of one trail.
inline constexpr std::int64_t k_jet_trail_sample_interval_ns = 100'000'000;
/// \brief A pod observed farther than this from its trail's head starts a new trail.
inline constexpr double k_jet_trail_break_mm = 25'000.0;

/// \brief The radius in mm of a jet trail point `age_ns` old: 0 for `age_ns <= 0`,
///   `k_jet_trail_max_radius_mm * age_ns / k_jet_trail_growth_ns` for `0 < age_ns <
///   k_jet_trail_growth_ns`, `k_jet_trail_max_radius_mm` from `k_jet_trail_growth_ns` on (also past
///   the lifetime). Pure, constexpr.
/// \detail No screen-space floor: the radius depends on age alone, so a young trail far away
///   covers less than a pixel.
[[nodiscard]] constexpr double jetTrailRadiusMm(std::int64_t age_ns);

/// \brief The alpha of a jet trail point `age_ns` old: `k_jet_trail_start_alpha` for `age_ns <= 0`,
///   `k_jet_trail_start_alpha * (1 - age_ns / k_jet_trail_lifetime_ns)` for `0 < age_ns <
///   k_jet_trail_lifetime_ns`, 0 from `k_jet_trail_lifetime_ns` on. Pure, constexpr.
/// \detail `jetTrailRadiusMm(t) * jetTrailAlpha(t)` is 0 at `t = 0`, strictly increasing on
///   `[0, k_jet_trail_growth_ns]`, strictly decreasing on `[k_jet_trail_growth_ns,
///   k_jet_trail_lifetime_ns]` and 0 from `k_jet_trail_lifetime_ns` on: the trail is most visible
///   at `k_jet_trail_growth_ns`.
[[nodiscard]] constexpr float jetTrailAlpha(std::int64_t age_ns);

/// \brief A jet trail's colour for an agent of effect colour `effect`: each of r, g, b is
///   `c + (1 - c) * k_jet_trail_whiten`, alpha 1. Pure.
/// \pre r, g, b of `effect` in [0, 1].
[[nodiscard]] SDL_FColor jetTrailColor(SDL_FColor effect);

/// \brief One stored or live point of a jet trail: world position (mm) and the frame time it was
///   observed at (ns, `FrameScene::pose_ns`).
struct JetTrailPoint {
    Vec3<double> position_mm;
    std::int64_t stamp_ns = 0;
};

/// \brief One pod's trail. `points` are in ascending `stamp_ns`, consecutive stamps at least
///   `k_jet_trail_sample_interval_ns` apart, never empty while the trail is in a field. `head` is
///   the pod's newest observation while the trail is open (its pod fired in the latest frame that
///   observed it) and `nullopt` once it is closed; an open trail's `head->stamp_ns >=
///   points.back().stamp_ns`. `color` is `jetTrailColor` of the effect colour it started with.
struct JetTrail {
    std::uint64_t agent_id = 0;
    std::size_t pod = 0;
    SDL_FColor color{};
    std::deque<JetTrailPoint> points;
    std::optional<JetTrailPoint> head;
    std::uint64_t seen_frame = 0;
};

/// \brief Every jet trail the renderer keeps, and the frame being observed.
struct JetTrailField {
    std::vector<JetTrail> trails;
    std::int64_t frame_ns = 0;
    std::uint64_t frame = 0;
};

/// \brief One firing pod this frame: its index in `suitThrusters(suit)` and its drawn centre (mm,
///   world).
struct JetPodSample {
    std::size_t pod = 0;
    Vec3<double> position_mm;
};

/// \brief One drawable piece of a trail: a frustum from `start_mm` (the older end) to `end_mm`,
///   each end's radius, and the trail's colour with alpha the mean of the two ends' alphas.
struct JetTrailSegment {
    Vec3<double> start_mm;
    Vec3<double> end_mm;
    double start_radius_mm = 0.0;
    double end_radius_mm = 0.0;
    SDL_FColor color{};
};

/// \brief Empties `field`: no trails, `frame_ns` and `frame` 0.
void clearJetTrails(JetTrailField& field);

/// \brief Starts observing the frame at `now_ns`: clears `field` first when `now_ns <
///   field.frame_ns` (time went backwards: a replay seek), then sets `frame_ns = now_ns` and
///   increments `frame`. Equal times (a paused game drawn again) keep every trail.
void beginJetTrailFrame(JetTrailField& field, std::int64_t now_ns);

/// \brief Records that the pods in `firing` of agent `agent_id` fire this frame, at
///   `field.frame_ns`. Pods of the agent not listed are not touched (they close in
///   `finishJetTrailFrame`).
/// \pre `beginJetTrailFrame` was called for this frame; each `pod` appears at most once in
///   `firing`.
/// \detail For each sample `s`, with `T` the open trail of `(agent_id, s.pod)` if any and `P =
///   {s.position_mm, field.frame_ns}`:
///   - no open `T`: a new trail `{agent_id, s.pod, jetTrailColor(effect), points {P}, head P}`
///     is appended to `field.trails`;
///   - `|s.position_mm - T.head->position_mm| > k_jet_trail_break_mm`: `T` is closed (as in
///     `finishJetTrailFrame`) and a new trail is started as above;
///   - otherwise `T.head = P`, and `P` is appended to `T.points` when `field.frame_ns -
///     T.points.back().stamp_ns >= k_jet_trail_sample_interval_ns`.
///   Every trail touched gets `seen_frame = field.frame`. A trail's colour never changes after it
///   starts.
void observeJetPods(JetTrailField& field, std::uint64_t agent_id, SDL_FColor effect,
                    std::span<JetPodSample const> firing);

/// \brief Ends the frame: closes every open trail not observed this frame and drops what has
///   faded.
/// \detail Closing a trail appends its `head` to `points` when `head->stamp_ns >
///   points.back().stamp_ns`, then sets `head = nullopt`; a closed trail never reopens (the next
///   firing of its pod starts a new trail). Then, per trail, the front point is dropped while
///   `points.size() >= 2` and `field.frame_ns - points[1].stamp_ns >= k_jet_trail_lifetime_ns`
///   (so the oldest kept segment always fades to alpha 0 at its old end); a closed trail left with
///   fewer than 2 points is removed. So a closed trail is gone once its newest point is
///   `k_jet_trail_lifetime_ns` old.
void finishJetTrailFrame(JetTrailField& field);

/// \brief The drawable segments of `field` at `field.frame_ns`, trail by trail in `field.trails`
///   order, oldest segment first.
/// \detail Per trail: one segment per consecutive pair of `points` `(a, b)`, then, for an open
///   trail with `head->stamp_ns > points.back().stamp_ns`, one from `points.back()` to `*head`.
///   A segment from `a` to `b` has `start_mm = a.position_mm`, `end_mm = b.position_mm`,
///   radii `jetTrailRadiusMm(frame_ns - a.stamp_ns)` and `jetTrailRadiusMm(frame_ns -
///   b.stamp_ns)`, and `color` the trail's rgb with alpha `(jetTrailAlpha(frame_ns - a.stamp_ns) +
///   jetTrailAlpha(frame_ns - b.stamp_ns)) / 2`. A segment whose ends coincide, whose radii are
///   both 0 or whose alpha is 0 is left out, so every returned segment has `start_mm != end_mm`,
///   `max(start_radius_mm, end_radius_mm) > 0` and alpha > 0. A trail yields at most
///   `k_jet_trail_lifetime_ns / k_jet_trail_sample_interval_ns + 2` segments. Pure.
[[nodiscard]] std::vector<JetTrailSegment> jetTrailSegments(JetTrailField const& field);
```

`src/unbound/render/entity_renderer.hpp` (`unbound::render3d::EntityRenderer`), new member next to `addOrientedFrustumSide`:

```cpp
/// \brief `addOrientedFrustumSide`'s translucent twin (the jet trails' segments): the side wall of
///   the frustum from `start_mm` (radius `start_radius_mm`) to `end_mm` (radius `end_radius_mm`),
///   no end caps, submitted to the translucent pass (alpha-blended, back-face culled, depth-sorted
///   back to front by the midpoint). Same placement and ignore rules as `addOrientedFrustum`:
///   ignored when both radii are `<= 0` or `start_mm == end_mm`; callers pass radii `>= 0`.
/// \detail Draws the side range of the unit cylinder mesh of `roundLevel((start_mm + end_mm) / 2,
///   max(start_radius_mm, end_radius_mm))` (`m_cylinder_side_meshes`) with the per-ring radii of
///   `addOrientedFrustum`, so consecutive segments that share an end point and its radius read as
///   one skin with no disc at the joint.
void addTranslucentFrustumSide(Vec3 const& start_mm, Vec3 const& end_mm, double start_radius_mm,
                               double end_radius_mm, SDL_FColor const& color, float glow = 0.0f);
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief The pods `addThrusters` draws for `state` this frame, without drawing them:
///   `slewedThrusterPodPoses(aim_hold, state, thrusterPodPoses(state, presentation, aim, motion,
///   meshes.clearance[s][n]), pose_ns)` with `s = state.spawn.suit_type` as an index and `n =
///   thrusterTuckStep(flightTuckOf(state.spawn.suit_type, motion))`. Steps `aim_hold` exactly as
///   that call does.
/// \pre `aim.frame` unit; every field of `motion` finite; `meshes.clearance` filled (as for
///   `addThrusters`).
[[nodiscard]] ThrusterPodPoses drawnThrusterPodPoses(unbound::PlayerState const& state,
                                                     unbound::AgentPresentation const& presentation,
                                                     unbound::WeaponAim const& aim,
                                                     unbound::BodyMotion const& motion,
                                                     SuitMeshTable const& meshes,
                                                     unbound::ThrusterAimHold& aim_hold,
                                                     std::int64_t pose_ns);
```

`addThrusters`: return type `void` becomes `ThrusterPodPoses` (no `[[nodiscard]]`), parameters unchanged. Its Doxygen gains: "Returns the poses it drew from, `drawnThrusterPodPoses` of its arguments (it calls that function once): pod `i`'s flame is drawn exactly when `pods[i].firing`." The body replaces its inline composition with that call.

### Blast radius

| Changed header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `render/jet_trail.hpp` (new) | `//src/unbound/render:jet_trail` | 0 now; `:backend_3d` and its test after |
| `render/entity_renderer.hpp` | `//src/unbound/render:entity_renderer` | 30 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |
| `render/renderer3d_impl.cpp` (source only) | `//src/unbound/render:backend_3d` | 12 |
| `render/entity_visual_tuning.hpp` (one `\todo` line removed) | `//src/unbound/render:entity_visual_tuning` | 70 |

No header the whole tree includes is touched (`//unbound/common:vec3` has 816 rdeps and is only used, not edited). The two shared render headers get additive changes in steps of their own; the 70-target comment edit is the last step.
Size: 10 changed or added files (`jet_trail.hpp`, `jet_trail.cpp`, `BUILD.bazel`, `entity_renderer.hpp`, `entity_renderer.cpp`, `entity_effects.hpp`, `entity_effects.cpp`, `renderer3d_impl.cpp`, `entity_visual_tuning.hpp`, the scene script) plus the deleted issue file; one module; about 60 to 90 coder turns.

### Derived data

None. No sim state, snapshot, wire format, kernel hash, map bake, hold table or layout changes; render-only. No relation test's inputs change (no body or placement number moves). STATUS.md's render line is the orchestrator's.

## Acceptance criteria

1. `//src/unbound/render:jet_trail` exists with exactly the deps `//unbound/common:vec3` and `//third_party/sdl3`, and declares everything in the API sketch with that Doxygen; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
2. `jetTrailRadiusMm` and `jetTrailAlpha` have no camera, distance or viewport parameter, and nothing in the jet trail path (leaf or renderer) calls `projectileTrailFloorRadiusMm`, `projectileTrailRadiusMm` or any other screen-space floor.
3. For every suit (light, medium, heavy), a pod leaves trail points exactly on the frames where `addThrusters` draws its flame, or would draw it (`drawnThrusterPodPoses(...).pods[i].firing`) when the agent is culled, followed or the ego in first person: `renderer3d_impl.cpp` feeds `observeJetPods` only from `addThrusters`' return or `drawnThrusterPodPoses`, filtered by `firing`.
4. `addThrusters` returns `drawnThrusterPodPoses` of its arguments and calls it exactly once; the three call sites in `renderer3d_impl.cpp` use the return.
5. `EntityRenderer::addTranslucentFrustumSide` records into the translucent list with `m_cylinder_side_meshes` and the per-ring radii, with `addOrientedFrustum`'s ignore rules.
6. `drawWorld` calls `beginJetTrailFrame` before the first observation and `finishJetTrailFrame` after the last one, draws the segments in phase `render.jet_trails` with flat lighting and no glow, skips segments by `sphereOutside` as in Design step 5, and `clearTrails()` and the round-epoch branch clear the field.
7. A culled agent that does not jet costs no pose: `observeUndrawnJetTrail` returns before `drawnThrusterPodPoses` unless `thrusterDemand(...).lit`.
8. `docs/issues/low-26-07-19-02-smoke-trail.md` is deleted and `grep -rn '26-07-19-02' src unbound tools docs` finds nothing.
9. `tools/scene_viewer/scenes/jet_trail_a_column.sh` exists as specified under "Playtest steps". For each of light, medium and heavy, its shots show what is listed there: thin and faint at 1500, widest at the bottom by 5000, fainter at 8000, nothing at 11600, and no discs at the joints in any shot (art critic).
10. `tools/run_tests.sh` passes.

## Test contract

Tests from `jet_trail.hpp` and `entity_effects.hpp` only. Do not pin `k_jet_trail_*` values; state relations in terms of the constants.

`jetTrailRadiusMm`:
- Classes: `age <= 0` (0, -1, a large negative) gives 0; `0 < age < k_jet_trail_growth_ns` gives a value strictly between 0 and `k_jet_trail_max_radius_mm`, linear (the value at half the growth time is half the max within 1e-9 relative); `age >= k_jet_trail_growth_ns` gives the max (at the growth time, one ns past it, at the lifetime and past it).
- Boundaries: `k_jet_trail_growth_ns - 1` below the max, `k_jet_trail_growth_ns` equal to it; 1 ns above 0.
- Monotone non-decreasing over a sweep of ages.

`jetTrailAlpha`:
- `age <= 0` gives `k_jet_trail_start_alpha`; `0 < age < lifetime` strictly between 0 and the start alpha and strictly decreasing; `age >= lifetime` gives 0 (`lifetime - 1` above 0, `lifetime` 0).
- Visibility relation: `jetTrailRadiusMm(t) * jetTrailAlpha(t)` sampled every 100 ms over `[0, lifetime]` is maximal at `k_jet_trail_growth_ns`, strictly increasing before it and strictly decreasing after it up to the lifetime, and 0 at 0 and at the lifetime.

`jetTrailColor`: black gives rgb `k_jet_trail_whiten` each; white stays white; each channel lies between the input channel and 1 and preserves the channel order of the input; alpha 1 for any input alpha.

`beginJetTrailFrame` / `observeJetPods` / `finishJetTrailFrame` / `jetTrailSegments` (drive frames with explicit times):
- One pod firing for 1 s at 60 frames per second from rest along a straight line: one trail; consecutive stored stamps at least `k_jet_trail_sample_interval_ns` apart; the head is the latest position; segments are non-empty, the newest segment's end is the latest position with radius 0.
- A pod that stops firing (not listed for a frame): after `finishJetTrailFrame` its trail is closed, its last point is the last observed position; when it fires again a second trail starts (two trails for that pod).
- An agent not observed at all in a frame: its open trails close.
- Break: two observations more than `k_jet_trail_break_mm` apart give two trails; exactly `k_jet_trail_break_mm` apart keep one (one mm inside and outside the boundary).
- Several pods of one agent and two agents: trails are separate per `(agent_id, pod)`.
- Colour: a trail keeps the colour it started with when later observations pass another effect colour; a new trail takes the new one.
- Expiry: a trail closed at time `t` is gone after a `finishJetTrailFrame` at `t + k_jet_trail_lifetime_ns` and present (with at least one segment of alpha > 0) one frame before it.
- Continuous firing for twice the lifetime: every trail yields at most `k_jet_trail_lifetime_ns / k_jet_trail_sample_interval_ns + 2` segments. After every `finishJetTrailFrame`, each trail with at least 2 points has `field.frame_ns - points[1].stamp_ns < k_jet_trail_lifetime_ns`.
- Time backwards: `beginJetTrailFrame` with a smaller time empties the field; the same time again keeps it (a paused redraw); a pod observed on two frames with the same time adds no stored point.
- Segment invariants over every scenario: `start_mm != end_mm`, max radius > 0, alpha in (0, `k_jet_trail_start_alpha`], each radius `jetTrailRadiusMm` of its end's age, start older than end.
- A pod hovering in place (same position every frame): no segment of zero length is returned.
- `clearJetTrails` empties the field.
- Precondition violations (a pod listed twice in one `observeJetPods` call; no `beginJetTrailFrame`): undefined, not tested.

`drawnThrusterPodPoses` (fixture: `entity_effects_test.cc`'s `madeUpSuitMeshTable` with filled clearance tables, one jetting state per suit):
- Equals `slewedThrusterPodPoses(hold_copy, state, thrusterPodPoses(state, presentation, aim, motion, meshes.clearance[s][n]), pose_ns)` on a copy of the same hold, pod by pod (`center_mm`, `axis`, `firing`) and `count`, for each suit; and leaves `aim_hold` equal to that copy afterwards.
- A non-jetting state (`thrusterDemand(...).lit` false) has no firing pod.

Smoke scenario (leaf, as the renderer uses it): per suit, take a jetting `PlayerState` and step 2 s of frames at 60 Hz, each frame `beginJetTrailFrame`, `observeJetPods` with the firing pods of `drawnThrusterPodPoses` while moving the state's position up 20 mm per frame, `finishJetTrailFrame`; then stop jetting and keep stepping to 12.1 s. Assert: at 2 s there is one trail per firing pod (at least one per suit); at 7 s the segments include one whose larger radius is `k_jet_trail_max_radius_mm`; after 12.1 s the field is empty.

Not tested: `EntityRenderer::addTranslucentFrustumSide` and `renderer3d_impl.cpp` wiring (no headless seam, ISSUE 26-09-03-00; the reviewer checks criteria 3 to 7 and the art critic the scene); the constant values; the trail's look.

## Playtest steps

The orchestrator files these as P-REN-103.

- P-REN-103 Jet trails (local `./play`, 1280x720, `suit_model = mesh`, third person, an open map such as `rolling_hills_1600x1600`):
  - Medium suit: jet up and forward for about 2 s, land, turn round. Correct: a pale tube in your effect colour's tint along the path you jetted, thin and faint at the end where you stopped, widest and most visible where you were about 5 s earlier, gone 10 s after you stopped; it stays where it was laid and does not follow you. Wrong: a constant-width line; a trail visible as a crisp line from the first moment; discs or rings at regular steps along the tube; a trail that moves with the suit; a trail that pops away instead of fading.
  - `/force bot spawn 1 4 h` and watch the bots jet from about 200 m. Correct: a fresh trail is hard to see at that range, an older stretch reads clearly. Over-corrected: at 5 s old a trail cannot be seen from 50 m (raise `k_jet_trail_start_alpha`), or the heavy's merged trail reads as an opaque white wall (lower it).
  - First person (`self_view` none and med): look down while jetting straight up: your own trail starts below you at no width and widens downward; it never covers the view.
  - F3 with 8 heavy bots jetting (`/force bot spawn 1 8 h`): note `render.jet_trails` in the Profile window; correct is a fraction of `render.agents`.

Scene for the art critic (coder adds it): `tools/scene_viewer/scenes/jet_trail_a_column.sh`, in the form of `stack_a_back_clearance_jet.sh` (default `out="${1:-/tmp/unbound_sv/jet_trail_a_column}"`). It runs once per suit into `"$out/<suit>"` with `--suit <suit> --size 1280x720 --do "jet:1500@0,thrust_z:u:1500@0" --camera free --camera-frame world --camera-at <C> --look-at <L> --at 1500,3000,5000,8000,11600`. The camera per suit:

| Suit | `<C>` | `<L>` |
|---|---|---|
| light | `25000,0,11364` | `0,0,11364` |
| medium | `20000,0,7437` | `0,0,7437` |
| heavy | `20000,0,5261` | `0,0,5261` |

Source: probe jet-trails-1 (`generated/probe/jet-trails-1/`, BASE `14318b0`, scene_trace of this exact `--do` per suit; sanity line passed: ticks 10 ms apart; no prober fixes). The spawn is at (0, 0, 1000). x and y stay 0 for the whole 10 s, so the column is vertical. Apex: light 21727 mm at 2.5 s, medium 13874 at 2.5 s, heavy 9523 at 2.0 s. The burn ends when energy runs out or the key is released: light at about 1.0 s (z about 9767), medium and heavy at 1.5 s (z about 9978 and 7724). The camera follows the rule fixed before the run: `D = max(20000, 0.65 H / tan 29.5 deg)` rounded up to 5000, at height `z0 + H/2`. That keeps the ground and the apex in frame. The trail column, from z 1000 to at most about 10000, lies well inside each frame (vertical half-extent `D * 0.5625`: 14062 mm for the light, 11250 mm for the others). The suit falls back down its own column and lands by 4.75 s.
What each shot must show, for every suit:
- 1500 ms: a thin, faint column, at most 225 mm in radius.
- 3000 ms: a wider column, widest at the bottom.
- 5000 ms: the most visible shot; the bottom of the column (about 4-5 s old) is near its 750 mm radius.
- 8000 ms: the full width, clearly fainter.
- 11600 ms: no trail at all (every trail closed by 1.5 s, so all are gone by 11.5 s).

## Sequencing

1. Add `:jet_trail` (`jet_trail.hpp`, `jet_trail.cpp`, `cc_library` in `src/unbound/render/BUILD.bazel` with the two deps). Builds alone; no users yet.
2. Add `EntityRenderer::addTranslucentFrustumSide` (`entity_renderer.hpp`, `entity_renderer.cpp`). Additive; 30 rdeps rebuild once.
3. Add `drawnThrusterPodPoses` and make `addThrusters` return it (`entity_effects.hpp`, `entity_effects.cpp`). The existing call sites still compile ignoring the return.
4. Wire `renderer3d_impl.cpp` (Design frame protocol, the two private helpers, member `m_jet_trails`) and add `:jet_trail` to `:backend_3d`'s deps.
5. Add `tools/scene_viewer/scenes/jet_trail_a_column.sh` (executable).
6. Close ISSUE 26-07-19-02: delete `docs/issues/low-26-07-19-02-smoke-trail.md` and the `\todo ISSUE 26-07-19-02` line in `entity_visual_tuning.hpp` (70 rdeps; last).

Each step leaves the tree building. Steps 3 and 4 touch `entity_effects.{hpp,cpp}` and `renderer3d_impl.cpp`, which PLAN-thruster-root-thick, PLAN-thruster-trunk-join and PLAN-pack-tuck-carve also edit (`addThrusters` body and Doxygen): do not run this plan in parallel with those; steps 1 and 2 are disjoint from them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## Out of scope / follow-ups

- Soft volumetric edges (a fragment fade toward the silhouette) if the hard tube edge reads too solid in P-REN-103.
- A graphics key to switch jet trails off or cap their count, if `render.jet_trails` proves costly in P-REN-103.
- Jet trails in the 2D slice view.
