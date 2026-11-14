# PLAN-thruster-slew: thruster pods turn to their firing direction instead of snapping

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md "thrusters shall move/rotate smoothly (but quickly) to the fire positions rather than snapping" (runway piece VF-10 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: `docs/background/suit.md` "Shoulder pods face back and down at rest and swivel outward for sideways dodges."; `docs/background/core.md` "Thrusters. Short, thick trunks that swivel to vector thrust." No `guidance/` row or deviation is touched (`deviation-thruster-orb-pairs.md` concerns the orb count only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A pod's drawn axis follows its demand at once today, so on a thrust change every pod, trunk and flame jumps to its new pose within one frame.
Pods now turn at a fixed, quick rate from where they are to where they must point, and a pod lights only once it is aimed.
Presentation only: the simulation's thrust is untouched.

## Scope

- In:
  - A per-agent memory of every pod's drawn axis, kept in the 3D renderer beside the body-motion memory.
  - A pure slew step (`animation/thruster_slew.hpp`) and its use on the pod poses (`render/entity_effects`).
  - A pod draws its flame, backfire and firing dish only while its drawn axis has reached the firing rule's axis.
  - One canned scene.
  - Closes ISSUE 26-11-02-10; rewrites item (a) of ISSUE 26-10-01-16.
- Out:
  - Which orbs fire and along which axis (`thrusterFiring`, `darkPodAxis`): unchanged. That is runway piece VF-10b.
  - Where pods and roots sit (VF-08). The pack body following the mains (rest of ISSUE 26-10-01-16 (a)).
  - The 2D view, the `WorldState`, the wire, replays, `AgentPresentation`.
  - A config key.

## Current state

- `src/unbound/render/entity_effects.hpp` / `.cpp`:
  - `thrusterPodPoses(state, presentation, aim, motion, clearance)` returns `ThrusterPodPoses { torso, pods[k_max_thrusters], count }`; each `ThrusterPodPose` has `center_mm`, `axis` (unit, world), `firing`, `idle_axis`, `root_mm`, `root_tangent`. Pure and stateless. Pod `i` rides bone `thrusterBone(suitThrusters(suit)[i])`, frame `torso.bones[...]` (`right`, `forward`, `up`).
  - `addThrusters(entity_renderer, map, state, presentation, now, aim, body_color, armor_color, effect_color, motion, model, meshes)` computes those poses itself and draws, per pod, the body along `axis` and, when `firing`, the flame cone, the backfire sphere and the bright dish.
  - `/// \todo ISSUE 26-11-02-10 Thruster trunks flip in one step` sits above `thrusterPodPoses`.
- `src/unbound/animation/thruster_firing.hpp`: `thrusterFiring` decides axis and firing per orb; `/// \todo ISSUE 26-10-01-16 ...` sits above `exhaustClearsBody`; `thruster_firing_test.cc` line 42 names the same issue.
- `src/unbound/render/renderer3d_impl.cpp`: `m_body_motion_hold` (`BodyMotionHold`); `resolveBodyMotions(s)` resolves it at `s.pose_ns` before drawing; `pruneBodyMotionHold(m_body_motion_hold)` runs after `drawWorld` (about line 705). `render::addThrusters` is called at three places (about lines 1652, 1731, 1764): once per remote agent and at two places for the ego. Should both ego calls run in one frame, the second resolves at the same `pose_ns` and changes nothing.
- `src/unbound/animation/body_motion_drive.hpp` is the model for a presentation memory: `BodyMotionHoldEntry { ..., last_ns, seen }`, `BodyMotionHold = std::unordered_map<std::uint64_t, ...>` keyed by `agent_id`, snap on a missing entry, a backward `pose_ns` or a gap above `k_body_motion_snap_ns` (1 s), a second call at the same `pose_ns` changes nothing, `pruneBodyMotionHold` drops entries not seen since the last prune.
- `k_max_thrusters` and `thrusterBone` are in `unbound/modelling/suit/thruster_placement.hpp` (target `//unbound/modelling:suit`).
- Issues: `docs/issues/low-26-11-02-10-*.md` (trunks flip in one step; "easing needs per-agent pose state"), `docs/issues/low-26-10-01-16-thruster-aim-fixes.md` item (a) ("Pod aims snap between frames; add a slew rate. The 'coffin' pack body should follow the mains' V.").
- STATUS "Arms, animation, rig": pose rules live in `//src/unbound/animation`, 3D only; presentation poses must not change the kernel hash.

## Design

Two modules: `animation` (one new header-only leaf) and `render` (`entity_effects`, `renderer3d_impl`). Render thread only. No new package edge (`render -> animation` and `animation -> modelling` exist).

**Where the axis is remembered.** In the carrying bone's frame, as `(right, forward, up)` components. A pod therefore turns with its bone for free: the body turning, leaning or striding never makes a pod lag; only a change of the pod's own aim is slewed.

**The step.** Per pod and frame, with `t` the target axis in the bone frame and `a` the remembered one: `a` turns toward `t` along the great circle by at most `k_thruster_slew_rate_rad_s * elapsed`; when `t` is within that reach, `a` becomes `t` exactly.

**Firing.** A pod is drawn firing iff the firing rule says so and its drawn axis has reached the rule's axis this frame. So a flame is only ever drawn along an axis `thrusterFiring` chose (and checked clear). A pod under way is drawn dark.

**Snap** (axes set to their targets at once): no entry for the agent, a different pod count than remembered, `pose_ns` earlier than the last, or a gap above `k_thruster_slew_snap_ns`.

**Numbers.**

| Constant | Value | Source |
|---|---|---|
| `k_thruster_slew_rate_rad_s` | 900 degrees per second, in radians | engineering: a quarter turn in 100 ms, a full reversal in 200 ms, the idle axis to straight down (45 degrees) in 50 ms |
| `k_thruster_slew_snap_ns` | 1'000'000'000 | equal to `k_body_motion_snap_ns` |

At 60 frames per second one frame's reach is 15 degrees, so a target that drifts by less than that per frame (steady flight) is followed exactly and the pod stays lit.

### Public API sketch

`src/unbound/animation/thruster_slew.hpp` (target `//src/unbound/animation:thruster_slew`, header-only; deps `//unbound/common:vec3`, `//unbound/modelling:suit`):

```cpp
/// \brief How fast a pod's drawn axis turns toward its target, radians per second (900 degrees
///   per second). Engineering.
inline constexpr double k_thruster_slew_rate_rad_s = 900.0 * std::numbers::pi / 180.0;

/// \brief The longest presentation-time gap a pod's turn is continued over, ns (1 s); a longer
///   gap snaps to the target.
inline constexpr std::int64_t k_thruster_slew_snap_ns = 1'000'000'000;

/// \brief `from` turned toward `to` by at most `max_angle_rad`.
/// \pre `from` and `to` unit; `max_angle_rad >= 0`.
/// \detail With `g` the angle between them: `g <= max_angle_rad` returns `to` itself (bit for
///   bit). Otherwise the unit vector in the plane of `from` and `to` at `max_angle_rad` from
///   `from` and `g - max_angle_rad` from `to`. When `from` and `to` are opposite (their cross
///   product shorter than 1e-9) the plane is fixed by the axis `cross(from, e)`, `e` the
///   coordinate axis (x, then y, then z on ties) on which `from` has the smallest absolute
///   component, so the turn is deterministic. `max_angle_rad == 0` with `from != to` returns
///   `from` (within 1e-12). Pure.
[[nodiscard]] inline Vec3<double> slewedAxis(Vec3<double> const& from, Vec3<double> const& to,
                                             double max_angle_rad);

/// \brief One agent's pod memory: the drawn axis of each pod in its bone's `(right, forward,
///   up)` components, how many pods it holds, the pose time it was last resolved at, and whether
///   it was resolved since the last prune.
struct ThrusterAimHoldEntry {
    std::array<Vec3<double>, k_max_thrusters> axis_in_bone{};
    std::size_t count = 0;
    std::int64_t last_ns = 0;
    bool seen = false;
};

/// \brief The presentation-only pod memory of every drawn agent, keyed by `agent_id`. Lives in a
///   renderer, never in the simulation.
using ThrusterAimHold = std::unordered_map<std::uint64_t, ThrusterAimHoldEntry>;

/// \brief One pod's resolved aim: its drawn axis in bone components, and whether that axis is
///   the target.
struct ThrusterAim {
    Vec3<double> axis_in_bone;
    bool on_target = false;
};

/// \brief Advances `agent_id`'s entry of `hold` to `pose_ns` toward `targets_in_bone` and
///   returns every pod's aim.
/// \pre every target unit; `targets_in_bone.size() <= k_max_thrusters`.
/// \detail Snap: with no entry, `entry.count != targets_in_bone.size()`, `pose_ns <
///   entry.last_ns` or `pose_ns - entry.last_ns > k_thruster_slew_snap_ns`, every remembered axis
///   becomes its target. Otherwise pod `i`'s axis becomes `slewedAxis(axis, target_i,
///   k_thruster_slew_rate_rad_s * (pose_ns - entry.last_ns) * 1e-9)`. Then `count =
///   targets_in_bone.size()`, `last_ns = pose_ns`, `seen = true`. Result `i` (for `i < count`):
///   the remembered axis and `on_target` true iff it equals `target_i` component for component;
///   entries at or past `count` are value-initialised. A second call with the same `pose_ns` and
///   the same targets changes nothing and returns the same aims; with other targets it turns no
///   pod (the reach is 0) and reports `on_target` against the new targets. Entries of different
///   agents are independent.
[[nodiscard]] inline std::array<ThrusterAim, k_max_thrusters> resolveThrusterAims(
    ThrusterAimHold& hold, std::uint64_t agent_id, std::span<Vec3<double> const> targets_in_bone,
    std::int64_t pose_ns);

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark
///   on the rest. Call once per frame after the last suit is drawn.
inline void pruneThrusterAimHold(ThrusterAimHold& hold);
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief `poses` with every pod's axis slewed through `hold`, and `firing` kept only on pods
///   that have reached their axis.
/// \pre `poses` is `thrusterPodPoses(state, ...)` of this frame.
/// \detail For pod `i < poses.count`, with `F = poses.torso.bones[thrusterBone(suitThrusters(
///   state.spawn.suit_type)[i])]` and `t_i = (dot(F.right, A), dot(F.forward, A), dot(F.up, A))`,
///   `A = poses.pods[i].axis`: `aims = resolveThrusterAims(hold, state.spawn.agent_id, {t_i},
///   pose_ns)`. The result's pod `i` has `axis = poses.pods[i].axis` when `aims[i].on_target`,
///   else `F.right * a.x + F.forward * a.y + F.up * a.z` with `a = aims[i].axis_in_bone`, and
///   `firing = poses.pods[i].firing && aims[i].on_target`. `torso`, `count` and every other pod
///   field are those of `poses`. So a firing pod's axis is exactly the one `thrusterPodPoses`
///   gave it.
[[nodiscard]] ThrusterPodPoses slewedThrusterPodPoses(unbound::ThrusterAimHold& hold,
                                                      unbound::PlayerState const& state,
                                                      ThrusterPodPoses const& poses,
                                                      std::int64_t pose_ns);
```

`addThrusters` gains two trailing parameters, and its Doxygen's first sentence changes from "drawn from `P = thrusterPodPoses(...)`" to "drawn from `P = slewedThrusterPodPoses(aim_hold, state, thrusterPodPoses(state, presentation, aim, motion, meshes.clearance[suit]), pose_ns)`"; one sentence is added: "A pod still turning toward its axis is drawn dark: no flame, no backfire, the idle dish.":

```cpp
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                  unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor body_color,
                  SDL_FColor armor_color, SDL_FColor effect_color,
                  unbound::BodyMotion const& motion, SuitModel model, SuitMeshTable const& meshes,
                  unbound::ThrusterAimHold& aim_hold, std::int64_t pose_ns);
```

`thrusterPodPoses` keeps its signature and behaviour; its `\todo ISSUE 26-11-02-10` line is deleted.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 21 |
| `thruster_firing.hpp` (one `\todo` line reworded) | `//src/unbound/animation:thruster_firing` | 54 |
| `thruster_slew.hpp` (new) | `//src/unbound/animation:thruster_slew` | new leaf |

No header the whole tree includes. Expected size: 6 changed files (`entity_effects.hpp`, `.cpp`, `renderer3d_impl.cpp`, two BUILD files, `thruster_firing.hpp`), 2 new (`thruster_slew.hpp`, the scene), the issue files, two modules, about 50 coder turns.

### Derived data

None: no geometry, table, map, snapshot or kernel change. The clearance tables (`buildThrusterClearance`) are read as before.

## Acceptance criteria

1. `animation/thruster_slew.hpp` exists as target `:thruster_slew` with the declarations and Doxygen above.
2. `slewedThrusterPodPoses` exists as declared; `addThrusters` has the two new parameters and draws from its result.
3. `Renderer3d` (in `renderer3d_impl.cpp`) owns a `ThrusterAimHold`, passes it and `s.pose_ns` at all three `addThrusters` calls, and calls `pruneThrusterAimHold` beside `pruneBodyMotionHold`.
4. Nothing under `src/unbound/physics`, `unbound/state`, `unbound/kinematics`, `src/unbound/sync` or `src/unbound/net` changes; `k_kernel_identity_hash` is unchanged.
5. `docs/issues/low-26-11-02-10-*.md` is deleted with its `\todo` in `entity_effects.hpp`. In `docs/issues/low-26-10-01-16-thruster-aim-fixes.md` item (a) reads "Pack body does not follow the mains' V: the 'coffin' pack body should follow the mains' V." and the title becomes "Raised mains, test gaps"; the `\todo` in `thruster_firing.hpp` and the comment in `thruster_firing_test.cc` carry the new title.
6. `tools/scene_viewer/scenes/thruster_slew_a_reversal.sh` exists, is executable and follows "Sequencing" step 4.
7. `tools/run_tests.sh` passes.

## Test contract

`slewedAxis`:
- Classes: `from == to` (returns `to`); angle below, equal to and above `max_angle_rad` (below and equal: exactly `to`; above: a unit vector at `max_angle_rad` from `from`, coplanar with both, nearer `to` than `from` was); opposite vectors (a unit vector at `max_angle_rad` from `from`; the same result on a repeated call; for `from` along each coordinate axis); `max_angle_rad == 0` (returns `from` unless equal).
- Boundaries: one unit of angle inside and outside `max_angle_rad` (for example 1e-6 rad either side).
- Repeated steps of a fixed reach arrive at `to` in `ceil(angle / reach)` steps and stay there.
- Violated precondition (non-unit input, negative reach): undefined; not tested.

`resolveThrusterAims`:
- First call for an agent: every aim is its target, `on_target` true.
- A changed target after `elapsed`: the axis has turned by `rate * elapsed` (or reached the target when within reach); `on_target` is true exactly when it reached it.
- Same `pose_ns`, same targets, called twice: equal results, entry unchanged. Same `pose_ns`, new targets: axes unchanged.
- Snap classes: `pose_ns` earlier than the last; a gap one nanosecond above `k_thruster_slew_snap_ns` (snaps) and exactly at it (turns); a different target count.
- Two agents: advancing one leaves the other's entry untouched.
- Entries at or past the target count are value-initialised.

`pruneThrusterAimHold`: an entry resolved since the last prune stays (and its next call still turns rather than snaps); one not resolved is dropped (and its next call snaps).

`slewedThrusterPodPoses` (poses from `thrusterPodPoses` on a real `PlayerState`, as `tests/render_sim/thruster_orbs_step_world_test.cc` builds them):
- First frame: equal to the input poses.
- After a demand change (for example from not jetting to jetting up) within one frame's reach of none of the pods: every pod whose axis changed is `firing == false`, its axis a unit vector between the old and new axis; `center_mm`, `idle_axis`, `root_mm`, `root_tangent`, `torso` and `count` equal the input's.
- Stepping frames until settled: the result equals the input poses again, and every pod that fires in the input fires.
- A firing pod's axis always equals the input's axis for that pod.
- Jetting straight up, a different aim heading on the next frame leaves every pod `on_target`: the result equals the input poses (the pods ride their bones).

Smoke: through `stepWorld` (in `tests/render_sim`), an agent that starts jetting up: frame by frame at 10 ms, no pod fires before its axis equals `thrusterPodPoses`' axis, and within 250 ms of the change every pod `thrusterPodPoses` reports firing is firing.

Must not be tested: the rate's value, the snap gap's value, the number of frames a particular turn takes beyond the relation to `rate * elapsed`, any drawn primitive of `addThrusters`.

## Playtest steps

- P-REN-80 Thruster slew. `suit_model = mesh`, each faction once, third-person view; also run `tools/scene_viewer/scenes/thruster_slew_a_reversal.sh generated/sv/thruster-slew`.
  - Do: stand, tap jet; jet up then switch to jet down; strafe-jet left then right; dash.
  - Correct: pods and trunks swing to the new direction over a few frames; each flame appears when its pod points along it; in steady flight flames stay lit while the body turns and leans.
  - Wrong: a pod or trunk jumping between poses in one frame; a flame lit on a pod that is still turning; flames flickering off in steady flight.
  - Over-corrected: pods visibly lagging so the suit moves before any flame shows; say so with the manoeuvre (the rate is one number).

## Sequencing

Each step builds on its own.

1. `src/unbound/animation/thruster_slew.hpp` and its `cc_library` `thruster_slew` in `src/unbound/animation/BUILD.bazel`.
2. `entity_effects.hpp` / `.cpp`: `slewedThrusterPodPoses`; `addThrusters` with the two new parameters, drawing from the slewed poses; `:entity_effects` gains the dep `//src/unbound/animation:thruster_slew`. In the same step `renderer3d_impl.cpp`: the member `ThrusterAimHold m_thruster_aim_hold` beside `m_body_motion_hold`, the three calls passing it and `s.pose_ns`, `pruneThrusterAimHold(m_thruster_aim_hold)` beside `pruneBodyMotionHold`. (The signature and its three callers change together.) Existing tests that call `addThrusters` get a local `ThrusterAimHold` and a `pose_ns` so the tree builds; their expectations are the tester's.
3. Issues: delete `docs/issues/low-26-11-02-10-*.md` and its `\todo`; reword ISSUE 26-10-01-16 as criterion 5 says, in the file, `thruster_firing.hpp` and `thruster_firing_test.cc`.
4. `tools/scene_viewer/scenes/thruster_slew_a_reversal.sh`, in the form of `faction_d_thrusters.sh`. Per faction (`--ego-team` 0, 1, 2), a heavy from the side: `--map flat --spawn-xy 0,0 --suit heavy --camera side --distance 3000 --size 1280x720 --suit-model mesh --do "jet:800@0,thrust_z:u:400@0,thrust_z:d:400@400" --at 380,400,410,420,430,440,460,500,600` into `<out>/<faction>/`. Header comment: correct is trunks and pods at intermediate angles in the shots from 410 to about 600 with flames only on aimed pods; wrong is the jet-up pose at 400 and the complete jet-down pose at 410.

Parallel: disjoint from `PLAN-suit-exposure`. `PLAN-mesh-inspection` also edits `renderer3d_impl.cpp` (one call after `m_entity->begin`); the edits are in different functions.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none probed. The design draws flames only along axes the unchanged firing rule produced, so no new clearance premise arises; how the turn looks is P-REN-80's.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render and animation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
