# PLAN-backside-slid-orbs: drawn orbs, trunks, stilts and flames from the slid centre

Status: ready
Pair: normal (recommended: one function's centre rule and two Doxygen blocks in `render`; every clause is probe-backed; the look goes to the art critic as usual)
Order: after or beside `PLAN-backside-heel-orb-rule` (disjoint files). It is the render sub-plan (a) of `PLAN-backside-thruster-fields`. After it come the shoulder/waist-field and foot-art sub-plans, then `PLAN-backside-handover`.
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "if there is a blocker, there are two solutions: (...) animate fireing position outwards; same for main thruster cluster hitting "itself"".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions). No deviation or under-playtest file touches thruster fields. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The firing rule already fires a main orb from its slid position (`thrusterSlideMm`), clear of the stows, the pelvis and its own cluster. The drawn orb, its trunk or stilt and its flame still start at rest (ISSUE 26-11-25-18), so flames can cross another orb. This plan draws everything from the slid centre, as a pure function of the drawn axis. The orb slides as its axis slews, and the flame lights where the rule checked it.

## Scope

- In:
  1. `render::slewedThrusterPodPoses` sets each pod's `center_mm` to its rest centre plus the slide of its drawn axis. Everything `addThrusters` draws from `center_mm` follows: orb mesh, MERC stilt, CORE/DEEP trunk, bell, nozzle, rings, flame, backfire, trails.
  2. `thrusterRoots`' trunk and stilt contract (`src/unbound/render/thruster_root.hpp`) quantifies again over every allowed jet, each drawn to its slid centre, with the other orbs slid for the same exhaust.
  3. The heavy `k_main_rear` exception along `(1, -1, 1)` becomes permanent (developer): its "until" context goes.
  4. ISSUE 26-11-25-18 closes.
- Out:
  - MERC's pack cut-outs stay at the rest centres (developer: accept, the art critic judges). A slid orb may leave its cut-out empty while it fires.
  - The heel-orb rule and ISSUE 26-11-25-17: `PLAN-backside-heel-orb-rule`.
  - Leg animation (ISSUE 26-11-25-16).
  - Shoulder and waist fields: the next sub-plan.
  - Declined umbrella items (developer and planner):
    - a `\pre` on `thrusterJetSlideMm` for table rows without an orb or anchor. The tables are constants and `thruster_slide_test` pins the invariant; a `\pre` would put that burden on callers.
    - a header promise that a given main fires along a given jet at a given pose. `thrusterFiring`'s clauses and the empty strict field already give it at rest; posed, it depends on the tuck tables by design.
    - the `ρ`→`rho` renames in `suit_mesh.hpp` (doc only, a 1600-target rebuild for no behaviour; housekeeping).

## Current state

Cited from the code at 5bcfd84.

- `src/unbound/render/entity_effects.hpp`:
  - `ThrusterPodPose{center_mm, axis, firing, idle_axis, root_mm, root_tangent, arrival_reach_mm}`.
  - `thrusterPodPoses` (lines 392–426) places each orb at `restPointOn(...)`, its rest centre on the posed bone. It states that a chest orb's centre in the `k_backpack` part's frame does not depend on aim or motion.
  - `slewedThrusterPodPoses` (lines 433–447) turns each pod's axis through `resolveThrusterAims` and keeps `firing` only on pods that reached their axis. "`torso`, `count` and every other pod field are those of `poses`", so `center_mm` stays at rest.
  - `drawnThrusterPodPoses` composes the two. `addThrusters` draws from its result.
- `src/unbound/render/entity_effects.cpp:435-464`: `slewedThrusterPodPoses`. `aims[i].axis_in_bone` is the drawn axis in the pod's bone components (unit), and `frame` is the pod's bone frame.
- `src/unbound/animation/thruster_slew.hpp`: `resolveThrusterAims`, 900°/s, `on_target` when the axis equals the target.
- `unbound/modelling/suit/thruster_slide.hpp` (target `//unbound/modelling:thruster_slide`):
  - `thrusterSlideMm(suit, role, side, e)`: bone axes, any non-zero `e`, zero for every role without a row (heel, shoulder, waist).
  - `k_thruster_idle_axis = (0, −√2/2, −√2/2)` maps to the lattice point `(0, −1, −1)` alone, which has no row in any suit, so the idle slide is exactly zero.
- `src/unbound/animation/thruster_firing.hpp` `thrusterPodAllows`: a firing pod's flame was checked from `center + F(thrusterSlideMm(suit, role, side, b))`, `b` its bone components of the exhaust. That is the same slide this plan draws, because a firing pod's drawn axis is its target.
- `src/unbound/render/thruster_root.hpp:106-146`: the trunk sentence "At rest, for every pod but a heel pod, every jet direction `e` allowed by `thrusterForbiddenMask` whose slide `thrusterJetSlideMm(suit, role, side, k)` (...) is zero, and `k_thruster_idle_axis`:", then the trunk clauses.
  - The orb clause measures "from every other pod's centre", with the heavy `k_main_rear` `(1, -1, 1)` exception (2 mm, as found 1.48).
  - The stilt paragraph uses the frustum from `point` to `c`.
- `src/unbound/render/BUILD.bazel`: `entity_effects` (line 4171) depends on `//unbound/modelling:thruster_layout`, not on `:thruster_slide`.
- ISSUE 26-11-25-18 has one code link: `src/unbound/render/thruster_root_test.cc:231` (a comment line).
- Probe rf-2 (`generated/probe/rf-2/`, BASE 5bcfd84) checked every trunk and stilt clause over every allowed jet, each drawn to its slid centre `c + thrusterJetSlideMm`, with the other orbs at `c_j + thrusterSlideMm(suit, role_j, side_j, e)`.
  - Trunks: all 46 `thruster_root_test` tests pass with the slid jets included, the heavy rear 2 mm exception included. Margins were not printed: pass or fail only.
  - Stilts, MERC, the 56 slid (pod, jet) pairs: the stilt leaves the pack by `s_e <= 0.391` (clause 1/2), the axis stays outside after it by at least 12.27 mm, stows clear by at least 4.09 mm (heavy `k_main_rear`, jets `(0,-1,1)` and `(1,1,0)`), other slid orbs by at least 31.08 mm, the helmet by at least 388 mm.
  - Sanity: the tests that never see a slid jet stayed green (`EveryStiltStartsInsideTheDrawnPack`, the idle pair overlap, idle curvature, lead-ins, root rules, anchors). The un-patched tree is green at 5bcfd84 (main-fields merge gate).
- Probe tf-6 (`generated/probe/tf-6/`, BASE ab22b22): the slid balls clear the drawn packs: CORE/DEEP ridge by at least 46 mm, MERC's pack by at least 0.4 mm (heavy `k_main_upper`) and 0.6 mm (medium `k_main_upper`). Unchanged since (main roots, orbs and packs as measured; the shoulder-waist arm rear cut acts near the arms only). The animation pack body, which reaches up to 13.1 mm into a slid ball, is not drawn.

## Design

All in `src/unbound/render/`.
- BUILD: add `//unbound/modelling:thruster_slide` to `entity_effects`' deps, an allowed `render -> modelling` edge.
- `thruster_root.hpp` changes Doxygen only. Its target needs no dep (`thruster_root_test` already has `:thruster_slide`).

### 1. The drawn centre (`entity_effects.cpp`, `slewedThrusterPodPoses`)

In the second loop, after the axis and `firing` lines, for every pod `i < poses.count`:

```cpp
unbound::Vec3<double> const s = unbound::thrusterSlideMm(
    state.spawn.suit_type, thrusters[i].role, thrusters[i].side, pod_aim.axis_in_bone);
result.pods[i].center_mm =
    poses.pods[i].center_mm + frame.right * s.x + frame.forward * s.y + frame.up * s.z;
```

- `pod_aim.axis_in_bone` is the drawn axis whether or not the pod is on target. On target it equals the target `t_i`, so a firing pod stands exactly where `thrusterPodAllows` checked its flame.
- Heel, shoulder and waist pods have no row, so they never move.
- A pod resting on the idle axis is not moved either: its slide is exactly zero.
- `root_mm`, `root_tangent` and `arrival_reach_mm` stay. The trunk or stilt runs from the fixed root to the moving centre, which is the drawn slide.

### 2. Render contract (`thruster_root.hpp`)

- The trunk sentence becomes: "At rest, for every pod but a heel pod, for `k_thruster_idle_axis` with the trunk to `c`, and for every jet `k` allowed by `thrusterForbiddenMask`, with `e = thrusterJetDirection(k, side)` and the trunk drawn to the slid centre `c' = c + thrusterJetSlideMm(suit, role, side, k)` (modelling/suit/thruster_slide.hpp; `c' = c` where the slide is zero), in place of `c`:".
- The orb clause's "from every other pod's centre" becomes "from every other pod's slid centre `c_j + thrusterSlideMm(suit, role_j, side_j, e)` (`c_j` at `k_thruster_idle_axis`)".
- The heavy `k_main_rear` exception text stays as is (it already reads as a fact, "as found: 1.48 mm"). The "until" context lived only in the umbrella plan and the issue, both closed here.
- The stilt paragraph gains, after "at rest on every suit:": "the same holds for the stilt to every allowed jet's slid centre `c'` in place of `c` (`S(s) = point + s (c' - point)`), with the other orbs at their slid centres for that jet's `e`;". Each stilt clause then reads `c'` and `c_j` slid as above. The waist `3/4` share and the 2 mm underside note stay.
- The paragraph's closing "The rest pose only; trunks on a posed body are not covered." stays.

### 3. `entity_effects.hpp` Doxygen

`slewedThrusterPodPoses`' `\detail` sentence "`torso`, `count` and every other pod field are those of `poses`" becomes: "`center_mm = poses.pods[i].center_mm + F.right s.x + F.forward s.y + F.up s.z` with `s = thrusterSlideMm(suit, role_i, side_i, aims[i].axis_in_bone)` (modelling/suit/thruster_slide.hpp): the orb slides with its drawn axis, zero for a role without a row and on `k_thruster_idle_axis`; `torso`, `count` and every other pod field are those of `poses`. So a firing pod's axis is exactly the one `thrusterPodPoses` gave it, and its centre is the slid centre `thrusterPodAllows` checked its flame from."

`thrusterPodPoses`' consequence about the `k_backpack` frame stays: it describes the unslid poses.

### Public API sketch

No new declaration. Changed contract (Doxygen, `src/unbound/render/entity_effects.hpp`):

```cpp
/// \brief `poses` with every pod's axis slewed through `hold`, its centre slid with that axis,
///   and `firing` kept only on pods that have reached their axis.
/// \pre `poses` is `thrusterPodPoses(state, ...)` of this frame.
/// \detail For pod `i < poses.count`, with `F = poses.torso.bones[thrusterBone(suitThrusters(
///   state.spawn.suit_type)[i])]` and `t_i = (dot(F.right, A), dot(F.forward, A), dot(F.up, A))`,
///   `A = poses.pods[i].axis`: `aims = resolveThrusterAims(hold, state.spawn.agent_id, {t_i},
///   pose_ns)`. The result's pod `i` has `axis = poses.pods[i].axis` when `aims[i].on_target`,
///   else `F.right * a.x + F.forward * a.y + F.up * a.z` with `a = aims[i].axis_in_bone`;
///   `firing = poses.pods[i].firing && aims[i].on_target`; `center_mm = poses.pods[i].center_mm
///   + F.right s.x + F.forward s.y + F.up s.z` with `s = thrusterSlideMm(suit, role_i, side_i,
///   aims[i].axis_in_bone)` (modelling/suit/thruster_slide.hpp): the orb slides with its drawn
///   axis, by zero for a role without a row (heel, shoulder, waist) and on
///   `k_thruster_idle_axis`. `torso`, `count` and every other pod field are those of `poses`. So
///   a firing pod's axis is exactly the one `thrusterPodPoses` gave it, and its centre is the
///   slid centre `thrusterPodAllows` checked its flame from.
[[nodiscard]] ThrusterPodPoses slewedThrusterPodPoses(unbound::ThrusterAimHold& hold,
                                                      unbound::PlayerState const& state,
                                                      ThrusterPodPoses const& poses,
                                                      std::int64_t pose_ns);
```

`thrusterRoots` (`src/unbound/render/thruster_root.hpp`): the sentences of Design §2, verbatim.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `entity_effects.hpp` (Doxygen) | `//src/unbound/render:entity_effects` | 23 of 1624 |
| `thruster_root.hpp` (Doxygen) | `//src/unbound/render:thruster_root` | 27 |

- Coder files: `entity_effects.cpp`, `entity_effects.hpp`, `thruster_root.hpp`, `src/unbound/render/BUILD.bazel`, the issue file, and the one comment line in `thruster_root_test.cc`.
- Module: `render` only.
- About 20–40 coder turns.

### Derived data

None baked. No mesh, table or disk data depends on the drawn centre; pack and ridge meshes keep the rest cut-outs (developer). The drawn trunks are built per frame.

## Acceptance criteria

1. `slewedThrusterPodPoses` sets `center_mm` by the sketch's rule, and its Doxygen reads as the sketch.
2. `thruster_root.hpp`'s trunk sentence, orb clause and stilt paragraph read as Design §2.
3. `entity_effects` lists `//unbound/modelling:thruster_slide` in its deps.
4. `grep -rn "26-11-25-18" src unbound tests docs/issues` prints nothing.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`slewedThrusterPodPoses` (`entity_effects_test`, `tests/render_sim/thruster_slew_step_world_test.cc`):
- Every pod, every frame: `center_mm − poses.pods[i].center_mm` equals `F(thrusterSlideMm(suit, role_i, side_i, a_i))` within 1e-9, where `a_i` is the drawn axis in bone components (`dot(F.right, axis)`, …).
- Unlit demand, settled: every `center_mm` equals `poses.pods[i].center_mm` exactly (idle slide zero).
- Heel, shoulder and waist pods: `center_mm` always equals the input's.
- A firing pod's `center_mm` equals `poses.pods[i].center_mm + F(thrusterSlideMm(..., t_i))` (the target's slide).
- Mid-slew (axis not on target): the centre follows the drawn axis, not the target. For a pod whose start and target slides differ, the centre after one short frame differs from both.
- Every other field is unchanged against the existing tests.

`thrusterRoots` (`thruster_root_test`):
- `forEveryAllowedTrunk` and the jet loops include the slid jets, each trunk drawn to `c + thrusterJetSlideMm`.
- The orb clause measures other orbs at `c_j + thrusterSlideMm(suit, role_j, side_j, e)`, keeping the heavy `k_main_rear` `(1,-1,1)` 2 mm exception.
- `EveryTrunkOfEveryAllowedJetStaysAheadOfItsRootAtRest` and `EveryTrunkEndsOnItsBellsBackAndArrivesAlongTheAxis` use the slid centre.
- The stilt tests add the stilt to every slid jet's `c'` with the other orbs slid (rf-2 found every clause holding).

`tests/render_sim/thruster_orbs_step_world_test.cc`: its flame-clears-orb check reads the drawn centres (`drawnThrusterPodPoses`) instead of recomputing the slide.

Must not test slide distances as literals (read them through `thrusterSlideMm`), or rf-2's margins.

Smoke (through the app's entry point `drawnThrusterPodPoses`): a heavy agent stepped by `stepWorld` with its thruster demand lit along a world exhaust that the mains fire with a non-zero slide (back-up, e.g. diving forward and down). After the slew settles (more than 180° / 900°/s past the demand):
- every firing main's drawn `center_mm` equals its rest centre plus the bone-mapped `thrusterSlideMm` of its axis;
- at least one firing main stands more than 1 mm from its rest centre.

Afterwards, with the demand released and the slew settled, every centre is back at rest.

## Playtest steps

P-REN-130 (the orchestrator files it; next free REN number after `PLAN-backside-heel-orb-rule`'s P-REN-129, renumbered if that plan lands later):
1. Heavy suit, MERC, `suit_model = mesh`. From a hover, dive forward and down (jet with forward held and down).
   - Correct: the main orbs slide back along their stilts as they turn (the lower pair furthest, about 10 cm; the upper pair barely), and the flames light from the slid orbs, pointing back and up, with no flame through another orb. On release they slide home with the turn.
   - Wrong: flames from the rest positions, or an orb popping to its slid place without moving.
2. Medium suit, CORE. Jet up while backpedalling.
   - Correct: the two upper mains move a little outward and fire forward and down past the lower pair.
   - Expected: the empty MERC cut-out behind a slid orb (heavy MERC in step 1) is accepted for now. Note it if it reads as a hole rather than a dock.
3. Any suit at rest with no jet: the orbs sit exactly where they did before the change.

## Sequencing

1. `src/unbound/render/BUILD.bazel`: the `entity_effects` dep. `entity_effects.cpp`: the centre rule. `entity_effects.hpp`: the Doxygen. Builds.
2. `thruster_root.hpp`: Design §2's sentences. Builds (Doxygen only).
3. Delete `docs/issues/low-26-11-25-18-drawn-flames-from-rest-orbs.md` and the comment line `// ISSUE 26-11-25-18 ...` at `src/unbound/render/thruster_root_test.cc:231`. That is a comment only; the test itself is the tester's. Run the merge-gate scripts; hand off.

No coder step changes test logic or merges. Do not run in parallel with another plan that edits `entity_effects.{hpp,cpp}` or `thruster_root.hpp`. It may run in parallel with `PLAN-backside-heel-orb-rule` (`animation` files only).

On landing, the orchestrator:
- updates `docs/status/presentation.md`: "firing uses the slid centres while the drawn orbs and flames stay at rest (ISSUE 26-11-25-18)" becomes "the drawn orbs slide with their turning axis, and flames start from the slid orbs; MERC's pack cut-outs stay at rest";
- marks item (a) of `PLAN-backside-thruster-fields` done.

## Out of scope / follow-ups

- MERC cut-outs swept along the slide, only if the critic or the playtest finds the empty cut-out reads badly.
- Shoulder and waist fields (`PLAN-backside-thruster-fields` (b)), then the foot art (c), then `PLAN-backside-handover`.

## Open questions

None.

## Ready checklist (planner)

- [x] The changed contract has `\brief`, `\pre`, `\detail`; no new declaration.
- [x] Every number has a source (rf-2, tf-6; BASEs given; sanity passed or established by the merge gate).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise (every trunk and stilt clause at slid centres) carries probe rf-2.
- [x] P-REN-130 sequenced after P-REN-129; ISSUE 26-11-25-18 exists; no scene shots; no "with tests" in coder steps.
- [x] One new allowed edge inside `render -> modelling`; no cycle.
- [x] Blast radius filled in; one module.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
